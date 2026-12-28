#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include "../include/dw3_mp_protocol.h"
#include "../include/dw3_mp_transport.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { UDP_QUEUE_CAP = 32, UDP_TEXT_CAP = 1201 };
typedef struct UdpStartArgs {
    char url[1900];
    char role[16];
    char token[DW3_MP_TOKEN_MAX];
    int port;
} UdpStartArgs;

static SRWLOCK udp_queue_lock = SRWLOCK_INIT;
static char udp_incoming[UDP_QUEUE_CAP][UDP_TEXT_CAP];
static char udp_outgoing[UDP_QUEUE_CAP][UDP_TEXT_CAP];
static unsigned udp_in_head, udp_in_count, udp_out_head, udp_out_count;
static HANDLE udp_worker;
static volatile LONG udp_stopping;
static volatile LONG udp_ready;

static int udp_queue_put(char queue[UDP_QUEUE_CAP][UDP_TEXT_CAP], unsigned *head, unsigned *count,
                         const char *text, int drop_oldest) {
    size_t n = strlen(text);
    unsigned tail;
    if (n == 0 || n >= UDP_TEXT_CAP) return 0;
    AcquireSRWLockExclusive(&udp_queue_lock);
    if (*count == UDP_QUEUE_CAP) {
        if (!drop_oldest) {
            ReleaseSRWLockExclusive(&udp_queue_lock);
            return 0;
        }
        *head = (*head + 1) % UDP_QUEUE_CAP;
        (*count)--;
    }
    tail = (*head + *count) % UDP_QUEUE_CAP;
    memcpy(queue[tail], text, n + 1);
    (*count)++;
    ReleaseSRWLockExclusive(&udp_queue_lock);
    return 1;
}

static int udp_queue_take(char queue[UDP_QUEUE_CAP][UDP_TEXT_CAP], unsigned *head, unsigned *count,
                          char *out, size_t out_size) {
    size_t n;
    AcquireSRWLockExclusive(&udp_queue_lock);
    if (*count == 0) {
        ReleaseSRWLockExclusive(&udp_queue_lock);
        return 0;
    }
    n = strlen(queue[*head]);
    if (n + 1 > out_size) {
        *head = (*head + 1) % UDP_QUEUE_CAP;
        (*count)--;
        ReleaseSRWLockExclusive(&udp_queue_lock);
        return -1;
    }
    memcpy(out, queue[*head], n + 1);
    *head = (*head + 1) % UDP_QUEUE_CAP;
    (*count)--;
    ReleaseSRWLockExclusive(&udp_queue_lock);
    return (int)n;
}

static int udp_parse_host(const char *url, char *host, size_t host_size) {
    const char *authority = strstr(url, "://");
    const char *start, *end;
    size_t len;
    if (authority == NULL) return 0;
    start = authority + 3;
    if (*start == '[') {
        start++;
        end = strchr(start, ']');
    } else {
        end = strpbrk(start, ":/?#");
        if (end == NULL) end = start + strlen(start);
    }
    if (end == NULL || end <= start) return 0;
    len = (size_t)(end - start);
    if (len >= host_size) return 0;
    memcpy(host, start, len);
    host[len] = '\0';
    return 1;
}

static DWORD WINAPI udp_worker_main(void *opaque) {
    UdpStartArgs *args = (UdpStartArgs *)opaque;
    WSADATA wsa;
    struct addrinfo hints, *addresses = NULL, *address;
    SOCKET socket_fd = INVALID_SOCKET;
    char host[512], service[16], bind_message[160], confirm_message[160], fallback_message[160];
    DWORD last_bind = 0, last_ack = 0, last_confirm = 0;
    int awaiting_ready = 0;
    u_long nonblocking = 1;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0 || !udp_parse_host(args->url, host, sizeof(host))) goto done;
    snprintf(service, sizeof(service), "%d", args->port);
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;
    if (getaddrinfo(host, service, &hints, &addresses) != 0) goto done;
    for (address = addresses; address != NULL; address = address->ai_next) {
        socket_fd = socket(address->ai_family, address->ai_socktype, address->ai_protocol);
        if (socket_fd == INVALID_SOCKET) continue;
        if (connect(socket_fd, address->ai_addr, (int)address->ai_addrlen) == 0) break;
        closesocket(socket_fd);
        socket_fd = INVALID_SOCKET;
    }
    freeaddrinfo(addresses);
    addresses = NULL;
    if (socket_fd == INVALID_SOCKET || ioctlsocket(socket_fd, FIONBIO, &nonblocking) != 0) goto done;
    snprintf(bind_message, sizeof(bind_message), "DW3MPU1 BIND %s %s", args->role, args->token);
    snprintf(confirm_message, sizeof(confirm_message), "DW3MPU1 CONFIRM %s %s", args->role, args->token);
    snprintf(fallback_message, sizeof(fallback_message), "DW3MPU1 FALLBACK %s %s", args->role, args->token);

    while (InterlockedCompareExchange(&udp_stopping, 0, 0) == 0) {
        DWORD now = GetTickCount();
        char outgoing[UDP_TEXT_CAP];
        int n;
        if (now - last_bind >= 1000) {
            (void)send(socket_fd, bind_message, (int)strlen(bind_message), 0);
            last_bind = now;
        }
        if (InterlockedCompareExchange(&udp_ready, 0, 0) != 0) {
            n = udp_queue_take(udp_outgoing, &udp_out_head, &udp_out_count, outgoing, sizeof(outgoing));
            if (n > 0 && send(socket_fd, outgoing, n, 0) == SOCKET_ERROR) {
                int error = WSAGetLastError();
                if (error != WSAEWOULDBLOCK) InterlockedExchange(&udp_ready, 0);
            }
        }
        {
            fd_set read_set;
            struct timeval timeout;
            FD_ZERO(&read_set);
            FD_SET(socket_fd, &read_set);
            timeout.tv_sec = 0;
            timeout.tv_usec = 10000;
            if (select(0, &read_set, NULL, NULL, &timeout) > 0 && FD_ISSET(socket_fd, &read_set)) {
                char packet[UDP_TEXT_CAP];
                int received = recv(socket_fd, packet, UDP_TEXT_CAP - 1, 0);
                if (received > 0 && received < UDP_TEXT_CAP) {
                    packet[received] = '\0';
                    if (strcmp(packet, "DW3MPU1 ACK") == 0) {
                        (void)send(socket_fd, confirm_message, (int)strlen(confirm_message), 0);
                        last_confirm = GetTickCount();
                        awaiting_ready = 1;
                    } else if (strcmp(packet, "DW3MPU1 READY") == 0) {
                        last_ack = GetTickCount();
                        awaiting_ready = 0;
                        InterlockedExchange(&udp_ready, 1);
                    } else {
                        (void)udp_queue_put(udp_incoming, &udp_in_head, &udp_in_count, packet, 1);
                    }
                }
            }
        }
        now = GetTickCount();
        if (awaiting_ready && now - last_confirm > 1000) {
            (void)send(socket_fd, fallback_message, (int)strlen(fallback_message), 0);
            awaiting_ready = 0;
            InterlockedExchange(&udp_ready, 0);
            last_bind = now;
            AcquireSRWLockExclusive(&udp_queue_lock);
            udp_out_head = udp_out_count = 0;
            ReleaseSRWLockExclusive(&udp_queue_lock);
        }
        if (InterlockedCompareExchange(&udp_ready, 0, 0) != 0 && now - last_ack > 3500) {
            (void)send(socket_fd, fallback_message, (int)strlen(fallback_message), 0);
            InterlockedExchange(&udp_ready, 0);
            last_bind = now;
            AcquireSRWLockExclusive(&udp_queue_lock);
            udp_out_head = udp_out_count = 0;
            ReleaseSRWLockExclusive(&udp_queue_lock);
        }
    }

done:
    InterlockedExchange(&udp_ready, 0);
    if (socket_fd != INVALID_SOCKET) closesocket(socket_fd);
    if (addresses != NULL) freeaddrinfo(addresses);
    WSACleanup();
    free(args);
    return 0;
}

int dw3_mp_transport_udp_start(const char *url, const char *role, const char *token, int port) {
    UdpStartArgs *args;
    if (url == NULL || role == NULL || token == NULL || port < 1 || port > 65535 ||
        (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0) ||
        strlen(url) >= 1900 || strlen(token) != DW3_MP_TOKEN_MAX - 1) return 0;
    dw3_mp_transport_udp_stop();
    args = (UdpStartArgs *)calloc(1, sizeof(*args));
    if (args == NULL) return 0;
    snprintf(args->url, sizeof(args->url), "%s", url);
    snprintf(args->role, sizeof(args->role), "%s", role);
    snprintf(args->token, sizeof(args->token), "%s", token);
    args->port = port;
    InterlockedExchange(&udp_stopping, 0);
    InterlockedExchange(&udp_ready, 0);
    AcquireSRWLockExclusive(&udp_queue_lock);
    udp_in_head = udp_in_count = udp_out_head = udp_out_count = 0;
    ReleaseSRWLockExclusive(&udp_queue_lock);
    udp_worker = CreateThread(NULL, 0, udp_worker_main, args, 0, NULL);
    if (udp_worker == NULL) {
        free(args);
        return 0;
    }
    return 1;
}

void dw3_mp_transport_udp_stop(void) {
    InterlockedExchange(&udp_stopping, 1);
    if (udp_worker != NULL) {
        WaitForSingleObject(udp_worker, INFINITE);
        CloseHandle(udp_worker);
        udp_worker = NULL;
    }
    InterlockedExchange(&udp_ready, 0);
}

int dw3_mp_transport_udp_send(const char *frame) {
    if (frame == NULL || InterlockedCompareExchange(&udp_ready, 0, 0) == 0 ||
        InterlockedCompareExchange(&udp_stopping, 0, 0) != 0) return 0;
    return udp_queue_put(udp_outgoing, &udp_out_head, &udp_out_count, frame, 1);
}

int dw3_mp_transport_udp_ready(void) {
    return InterlockedCompareExchange(&udp_ready, 0, 0) != 0;
}

int dw3_mp_transport_udp_poll(char *out, size_t out_size) {
    if (out == NULL || out_size == 0) return 0;
    return udp_queue_take(udp_incoming, &udp_in_head, &udp_in_count, out, out_size);
}
