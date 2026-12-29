#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>

#include "../include/dw3_mp_protocol.h"
#include "../include/dw3_mp_transport.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MP_QUEUE_CAP = 32, MP_MOVEMENT_QUEUE_CAP = 8, MP_TEXT_CAP = DW3_MP_FRAME_MAX + 1 };
static SRWLOCK queue_lock = SRWLOCK_INIT;
static CONDITION_VARIABLE queue_ready = CONDITION_VARIABLE_INIT;
static char incoming[MP_QUEUE_CAP][MP_TEXT_CAP];
static char outgoing[MP_QUEUE_CAP][MP_TEXT_CAP];
static char movement_outgoing[MP_MOVEMENT_QUEUE_CAP][MP_TEXT_CAP];
static unsigned in_head, in_count, out_head, out_count, movement_head, movement_count;
static HANDLE worker;
static HINTERNET active_ws;
static volatile LONG stopping;

static int queue_put(char queue[MP_QUEUE_CAP][MP_TEXT_CAP], unsigned *head, unsigned *count, const char *text) {
    unsigned tail;
    size_t n = strlen(text);
    if (n == 0 || n >= MP_TEXT_CAP) return 0;
    AcquireSRWLockExclusive(&queue_lock);
    if (*count == MP_QUEUE_CAP) {
        ReleaseSRWLockExclusive(&queue_lock);
        return 0;
    }
    tail = (*head + *count) % MP_QUEUE_CAP;
    memcpy(queue[tail], text, n + 1);
    (*count)++;
    WakeAllConditionVariable(&queue_ready);
    ReleaseSRWLockExclusive(&queue_lock);
    return 1;
}

static int queue_take(char queue[MP_QUEUE_CAP][MP_TEXT_CAP], unsigned *head, unsigned *count,
                      char *out, size_t out_size, DWORD wait_ms) {
    AcquireSRWLockExclusive(&queue_lock);
    while (*count == 0 && InterlockedCompareExchange(&stopping, 0, 0) == 0) {
        if (!SleepConditionVariableSRW(&queue_ready, &queue_lock, wait_ms, 0)) break;
    }
    if (*count == 0) {
        ReleaseSRWLockExclusive(&queue_lock);
        return 0;
    }
    size_t n = strlen(queue[*head]);
    if (n + 1 > out_size) {
        *head = (*head + 1) % MP_QUEUE_CAP;
        (*count)--;
        ReleaseSRWLockExclusive(&queue_lock);
        return -1;
    }
    memcpy(out, queue[*head], n + 1);
    *head = (*head + 1) % MP_QUEUE_CAP;
    (*count)--;
    ReleaseSRWLockExclusive(&queue_lock);
    return (int)n;
}

static int movement_queue_put_latest(const char *text) {
    unsigned tail;
    size_t n = strlen(text);
    if (n == 0 || n >= MP_TEXT_CAP) return 0;
    AcquireSRWLockExclusive(&queue_lock);
    if (movement_count == MP_MOVEMENT_QUEUE_CAP) {
        movement_head = (movement_head + 1) % MP_MOVEMENT_QUEUE_CAP;
        movement_count--;
    }
    tail = (movement_head + movement_count) % MP_MOVEMENT_QUEUE_CAP;
    memcpy(movement_outgoing[tail], text, n + 1);
    movement_count++;
    WakeAllConditionVariable(&queue_ready);
    ReleaseSRWLockExclusive(&queue_lock);
    return 1;
}

static int queue_take_outgoing(char *out, size_t out_size, DWORD wait_ms) {
    unsigned *head, *count;
    char (*queue)[MP_TEXT_CAP];
    size_t n;

    AcquireSRWLockExclusive(&queue_lock);
    while (out_count == 0 && movement_count == 0 &&
           InterlockedCompareExchange(&stopping, 0, 0) == 0) {
        if (!SleepConditionVariableSRW(&queue_ready, &queue_lock, wait_ms, 0)) break;
    }
    if (out_count > 0) {
        queue = outgoing;
        head = &out_head;
        count = &out_count;
    } else if (movement_count > 0) {
        queue = movement_outgoing;
        head = &movement_head;
        count = &movement_count;
    } else {
        ReleaseSRWLockExclusive(&queue_lock);
        return 0;
    }
    n = strlen(queue[*head]);
    if (n + 1 > out_size) {
        *head = (*head + 1) % (queue == outgoing ? MP_QUEUE_CAP : MP_MOVEMENT_QUEUE_CAP);
        (*count)--;
        ReleaseSRWLockExclusive(&queue_lock);
        return -1;
    }
    memcpy(out, queue[*head], n + 1);
    *head = (*head + 1) % (queue == outgoing ? MP_QUEUE_CAP : MP_MOVEMENT_QUEUE_CAP);
    (*count)--;
    ReleaseSRWLockExclusive(&queue_lock);
    return (int)n;
}

static int utf8_to_wide(const char *src, wchar_t *dst, size_t dst_count) {
    int n;
    if (src == NULL || dst == NULL || dst_count == 0) return 0;
    n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, src, -1, dst, (int)dst_count);
    return n > 0;
}

static DWORD WINAPI receiver_main(void *unused) {
    char frame[MP_TEXT_CAP];
    size_t used = 0;
    (void)unused;
    while (InterlockedCompareExchange(&stopping, 0, 0) == 0 && active_ws != NULL) {
        char chunk[2048];
        DWORD got = 0;
        WINHTTP_WEB_SOCKET_BUFFER_TYPE type;
        DWORD err = WinHttpWebSocketReceive(active_ws, chunk, sizeof(chunk), &got, &type);
        if (err != NO_ERROR) break;
        if (type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) break;
        if (type != WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE &&
            type != WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) break;
        if (used + got >= sizeof(frame)) break;
        memcpy(frame + used, chunk, got);
        used += got;
        if (type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) {
            frame[used] = '\0';
            if (strcmp(frame, "{\"type\":\"server.heartbeat\"}") != 0 &&
                strcmp(frame, "{\"type\":\"raid.heartbeat\"}") != 0)
                queue_put(incoming, &in_head, &in_count, frame);
            used = 0;
        }
    }
    if (InterlockedExchange(&stopping, 1) == 0)
        queue_put(incoming, &in_head, &in_count, "{\"type\":\"transport.disconnected\"}");
    WakeAllConditionVariable(&queue_ready);
    return 0;
}

static DWORD WINAPI worker_main(void *arg) {
    wchar_t url[2048], host[512], path[1024], role[32];
    URL_COMPONENTS parts;
    HINTERNET session = NULL, connection = NULL, request = NULL;
    HANDLE receiver = NULL;
    DWORD flags = 0;
    char auth[256], message[MP_TEXT_CAP], request_url[1808];
    int secure;
    ULONGLONG last_heartbeat_ms;
    const char *combined = (const char *)arg;
    const char *role_end = strchr(combined, '\n');
    const char *token_end;
    char role_text[32], token_text[DW3_MP_TOKEN_MAX];
    /* The immutable worker argument is "role\nresume-token\nurl". */
    if (role_end == NULL || (size_t)(role_end - combined) >= sizeof(role_text)) goto done;
    token_end = strchr(role_end + 1, '\n');
    if (token_end == NULL || (size_t)(token_end - role_end - 1) >= sizeof(token_text)) goto done;
    memcpy(role_text, combined, (size_t)(role_end - combined));
    role_text[role_end - combined] = '\0';
    memcpy(token_text, role_end + 1, (size_t)(token_end - role_end - 1));
    token_text[token_end - role_end - 1] = '\0';
    const char *ws_url = token_end + 1;
    if (_strnicmp(ws_url, "wss://", 6) == 0) {
        secure = 1;
        if (strlen(ws_url + 6) + 9 >= sizeof(request_url)) goto done;
        snprintf(request_url, sizeof(request_url), "https://%s", ws_url + 6);
    } else if (_strnicmp(ws_url, "ws://", 5) == 0) {
        secure = 0;
        if (strlen(ws_url + 5) + 8 >= sizeof(request_url)) goto done;
        snprintf(request_url, sizeof(request_url), "http://%s", ws_url + 5);
    } else goto done;
    if (!utf8_to_wide(role_text, role, sizeof(role) / sizeof(role[0])) ||
        !utf8_to_wide(request_url, url, sizeof(url) / sizeof(url[0]))) goto done;
    memset(&parts, 0, sizeof(parts));
    parts.dwStructSize = sizeof(parts);
    parts.lpszHostName = host;
    parts.dwHostNameLength = sizeof(host) / sizeof(host[0]);
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = sizeof(path) / sizeof(path[0]);
    if (!WinHttpCrackUrl(url, 0, 0, &parts) ||
        parts.nScheme != (secure ? INTERNET_SCHEME_HTTPS : INTERNET_SCHEME_HTTP) ||
        parts.dwHostNameLength >= sizeof(host) / sizeof(host[0]) ||
        parts.dwUrlPathLength >= sizeof(path) / sizeof(path[0])) goto done;
    host[parts.dwHostNameLength] = L'\0';
    path[parts.dwUrlPathLength] = L'\0';
    if (secure) flags = WINHTTP_FLAG_SECURE;
    session = WinHttpOpen(L"DW3 Multiplayer Prototype/1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                          WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == NULL) goto done;
    /* Movement is relayed over UDP, so a healthy field WebSocket may have no text data
       for more than ten seconds. Keep its blocking receive alive until the peer closes. */
    if (!WinHttpSetTimeouts(session, 5000, 5000, 10000, 0)) goto done;
    connection = WinHttpConnect(session, host, parts.nPort, 0);
    if (connection == NULL) goto done;
    request = WinHttpOpenRequest(connection, L"GET", path, NULL, WINHTTP_NO_REFERER,
                                 WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (request == NULL || !WinHttpSetOption(request, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, NULL, 0) ||
        !WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request, NULL)) goto done;
    active_ws = WinHttpWebSocketCompleteUpgrade(request, 0);
    if (active_ws == NULL) goto done;
    WinHttpCloseHandle(request);
    request = NULL;

    if (dw3_mp_auth_frame(role_text, token_text, auth, sizeof(auth)) < 0 ||
        WinHttpWebSocketSend(active_ws, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
                             auth, (DWORD)strlen(auth)) != NO_ERROR) goto done;
    receiver = CreateThread(NULL, 0, receiver_main, NULL, 0, NULL);
    if (receiver == NULL) goto done;
    last_heartbeat_ms = GetTickCount64();
    while (InterlockedCompareExchange(&stopping, 0, 0) == 0) {
        int n = queue_take_outgoing(message, sizeof(message), 250);
        if (n > 0 && WinHttpWebSocketSend(active_ws, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
                                          message, (DWORD)n) != NO_ERROR) break;
        if (n <= 0 && GetTickCount64() - last_heartbeat_ms >= 3000) {
            static const char heartbeat[] = "{\"type\":\"raid.heartbeat\"}";
            if (WinHttpWebSocketSend(active_ws, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
                                     (PVOID)heartbeat, (DWORD)(sizeof(heartbeat) - 1)) != NO_ERROR) break;
            last_heartbeat_ms = GetTickCount64();
        }
    }

done:
    InterlockedExchange(&stopping, 1);
    WakeAllConditionVariable(&queue_ready);
    if (active_ws != NULL) {
        HINTERNET closing_ws = active_ws;
        active_ws = NULL;
        WinHttpWebSocketClose(closing_ws, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, NULL, 0);
        WinHttpCloseHandle(closing_ws);
    }
    if (receiver != NULL) {
        WaitForSingleObject(receiver, 3000);
        CloseHandle(receiver);
    }
    if (request != NULL) WinHttpCloseHandle(request);
    if (connection != NULL) WinHttpCloseHandle(connection);
    if (session != NULL) WinHttpCloseHandle(session);
    free(arg);
    return 0;
}

int dw3_mp_transport_start(const char *url, const char *role, const char *resume_token) {
    size_t role_len, token_len, url_len;
    char *arg;
    if (url == NULL || role == NULL || (strcmp(role, "defender") && strcmp(role, "raider"))) return 0;
    if (worker != NULL) {
        DWORD previous_state = WaitForSingleObject(worker, 0);
        if (previous_state == WAIT_TIMEOUT) return 0;
        if (previous_state != WAIT_OBJECT_0) return 0;
        CloseHandle(worker);
        worker = NULL;
    }
    role_len = strlen(role);
    token_len = resume_token != NULL ? strlen(resume_token) : 0;
    url_len = strlen(url);
    if (token_len >= DW3_MP_TOKEN_MAX || url_len < 12 || url_len > 1800 ||
        role_len + token_len + url_len + 3 > 2048) return 0;
    arg = malloc(role_len + token_len + url_len + 3);
    if (arg == NULL) return 0;
    memcpy(arg, role, role_len);
    arg[role_len] = '\n';
    if (token_len > 0) memcpy(arg + role_len + 1, resume_token, token_len);
    arg[role_len + token_len + 1] = '\n';
    memcpy(arg + role_len + token_len + 2, url, url_len + 1);
    InterlockedExchange(&stopping, 0);
    in_head = in_count = out_head = out_count = movement_head = movement_count = 0;
    worker = CreateThread(NULL, 0, worker_main, arg, 0, NULL);
    if (worker == NULL) { free(arg); return 0; }
    return 1;
}

void dw3_mp_transport_stop(void) {
    HINTERNET closing_ws;
    dw3_mp_transport_udp_stop();
    InterlockedExchange(&stopping, 1);
    WakeAllConditionVariable(&queue_ready);
    closing_ws = active_ws;
    active_ws = NULL;
    if (closing_ws != NULL) WinHttpCloseHandle(closing_ws);
    if (worker != NULL) {
        if (WaitForSingleObject(worker, 3000) == WAIT_OBJECT_0) {
            CloseHandle(worker);
            worker = NULL;
        }
    }
}

int dw3_mp_transport_send(const char *frame) {
    if (frame == NULL || InterlockedCompareExchange(&stopping, 0, 0) != 0) return 0;
    return queue_put(outgoing, &out_head, &out_count, frame);
}

int dw3_mp_transport_poll(char *out, size_t out_size) {
    int n;
    if (out == NULL || out_size == 0) return 0;
    n = queue_take(incoming, &in_head, &in_count, out, out_size, 0);
    if (n != 0) return n;
    return dw3_mp_transport_udp_poll(out, out_size);
}

int dw3_mp_transport_send_movement(const char *frame) {
    if (dw3_mp_transport_udp_send(frame)) return 1;
    if (frame == NULL || InterlockedCompareExchange(&stopping, 0, 0) != 0) return 0;
    return movement_queue_put_latest(frame);
}
