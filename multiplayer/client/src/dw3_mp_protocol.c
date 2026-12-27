#include "dw3_mp_protocol.h"

#include <stdio.h>
#include <string.h>

static int token_is_base64url(const char *token) {
    size_t i, n;
    if (token == NULL) return 0;
    n = strlen(token);
    if (n < 32 || n > DW3_MP_TOKEN_MAX) return 0;
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)token[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_')) {
            return 0;
        }
    }
    return 1;
}

static const char *json_string_value(const char *json, size_t len, const char *key, char *out, size_t out_size) {
    char needle[48];
    size_t key_len, i;

    if (out_size == 0 || key == NULL) return NULL;
    out[0] = '\0';
    key_len = strlen(key);
    if (key_len + 3 >= sizeof(needle)) return NULL;
    needle[0] = '"';
    memcpy(needle + 1, key, key_len);
    needle[key_len + 1] = '"';
    needle[key_len + 2] = '\0';

    for (i = 0; i + key_len + 2 < len; i++) {
        size_t p, start, n;
        if (memcmp(json + i, needle, key_len + 2) != 0) continue;
        p = i + key_len + 2;
        while (p < len && (json[p] == ' ' || json[p] == '\t' || json[p] == '\r' || json[p] == '\n')) p++;
        if (p >= len || json[p++] != ':') continue;
        while (p < len && (json[p] == ' ' || json[p] == '\t' || json[p] == '\r' || json[p] == '\n')) p++;
        if (p >= len || json[p++] != '"') continue;
        start = p;
        while (p < len && json[p] != '"') {
            if ((unsigned char)json[p] < 0x20 || json[p] == '\\') return NULL;
            p++;
        }
        if (p >= len) return NULL;
        n = p - start;
        if (n >= out_size) return NULL;
        memcpy(out, json + start, n);
        out[n] = '\0';
        return out;
    }
    return NULL;
}

int dw3_mp_auth_frame(const char *token, char *out, size_t out_size) {
    int written;
    if (out == NULL || out_size == 0 || !token_is_base64url(token)) return -1;
    written = snprintf(out, out_size,
                       "{\"type\":\"auth\",\"protocolVersion\":%d,\"token\":\"%s\"}",
                       DW3_MP_PROTOCOL_VERSION, token);
    return written > 0 && (size_t)written < out_size ? written : -1;
}

int dw3_mp_parse_frame(const char *frame, size_t frame_len, Dw3MpControl *out) {
    char type[48];
    char role[DW3_MP_ROLE_MAX];
    char code[64];
    const char *value;

    if (frame == NULL || out == NULL || frame_len == 0 || frame_len > DW3_MP_FRAME_MAX) return -1;
    memset(out, 0, sizeof(*out));
    value = json_string_value(frame, frame_len, "type", type, sizeof(type));
    if (value == NULL) return -1;

    if (strcmp(type, "auth.ok") == 0) {
        value = json_string_value(frame, frame_len, "role", role, sizeof(role));
        if (value == NULL || (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0)) return -1;
        out->kind = DW3_MP_CONTROL_AUTH_OK;
        memcpy(out->role, role, strlen(role) + 1);
        return 0;
    }
    if (strcmp(type, "room.ready") == 0) {
        value = json_string_value(frame, frame_len, "peerRole", role, sizeof(role));
        if (value == NULL || (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0)) return -1;
        out->kind = DW3_MP_CONTROL_ROOM_READY;
        memcpy(out->role, role, strlen(role) + 1);
        return 0;
    }
    if (strcmp(type, "room.waiting") == 0) {
        out->kind = DW3_MP_CONTROL_ROOM_WAITING;
        return 0;
    }
    if (strcmp(type, "room.peer_disconnected") == 0) {
        out->kind = DW3_MP_CONTROL_PEER_DISCONNECTED;
        return 0;
    }
    if (strcmp(type, "error") == 0) {
        value = json_string_value(frame, frame_len, "code", code, sizeof(code));
        if (value == NULL) return -1;
        out->kind = DW3_MP_CONTROL_ERROR;
        memcpy(out->code, code, strlen(code) + 1);
        return 0;
    }
    if (strncmp(type, "raid.", 5) == 0) {
        out->kind = DW3_MP_CONTROL_RAID_MESSAGE;
        out->raid_json = frame;
        out->raid_json_len = frame_len;
        return 0;
    }
    return -1;
}

int dw3_mp_pose_frame(const Dw3MpPose *pose, char *out, size_t out_size) {
    int written;
    if (pose == NULL || out == NULL || out_size == 0 || pose->direction < 0 || pose->direction > 3) return -1;
    written = snprintf(out, out_size,
                       "{\"type\":\"raid.pose\",\"frame\":%u,\"map\":%d,\"x\":%d,\"y\":%d,\"direction\":%d}",
                       pose->frame, pose->map, pose->x, pose->y, pose->direction);
    return written > 0 && (size_t)written < out_size ? written : -1;
}
