#include "dw3_mp_protocol.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static int json_integer_value(const char *json, size_t len, const char *key, int64_t *out) {
    char needle[48];
    size_t key_len, i;
    if (json == NULL || key == NULL || out == NULL) return 0;
    key_len = strlen(key);
    if (key_len + 3 >= sizeof(needle)) return 0;
    needle[0] = '"';
    memcpy(needle + 1, key, key_len);
    needle[key_len + 1] = '"';
    needle[key_len + 2] = '\0';
    for (i = 0; i + key_len + 2 < len; i++) {
        size_t p;
        char number[32];
        char *end;
        long long value;
        size_t start, n;
        if (memcmp(json + i, needle, key_len + 2) != 0) continue;
        p = i + key_len + 2;
        while (p < len && (json[p] == ' ' || json[p] == '\t' || json[p] == '\r' || json[p] == '\n')) p++;
        if (p >= len || json[p++] != ':') continue;
        while (p < len && (json[p] == ' ' || json[p] == '\t' || json[p] == '\r' || json[p] == '\n')) p++;
        start = p;
        if (p < len && json[p] == '-') p++;
        while (p < len && json[p] >= '0' && json[p] <= '9') p++;
        n = p - start;
        if (n == 0 || n >= sizeof(number)) return 0;
        if (p < len && json[p] != ',' && json[p] != '}' && json[p] != ' ' && json[p] != '\t' &&
            json[p] != '\r' && json[p] != '\n') return 0;
        memcpy(number, json + start, n);
        number[n] = '\0';
        value = strtoll(number, &end, 10);
        if (*end != '\0') return 0;
        *out = (int64_t)value;
        return 1;
    }
    return 0;
}

static int json_u32_value(const char *json, size_t len, const char *key, uint32_t *out) {
    int64_t value;
    if (!json_integer_value(json, len, key, &value) || value < 0 || value > UINT32_MAX) return 0;
    *out = (uint32_t)value;
    return 1;
}

static int json_bool_value(const char *json, size_t len, const char *key, int *out) {
    char needle[48];
    size_t key_len, i;
    if (json == NULL || key == NULL || out == NULL) return 0;
    key_len = strlen(key);
    if (key_len + 3 >= sizeof(needle)) return 0;
    needle[0] = '"';
    memcpy(needle + 1, key, key_len);
    needle[key_len + 1] = '"';
    needle[key_len + 2] = '\0';
    for (i = 0; i + key_len + 2 < len; i++) {
        size_t p;
        if (memcmp(json + i, needle, key_len + 2) != 0) continue;
        p = i + key_len + 2;
        while (p < len && (json[p] == ' ' || json[p] == '\t' || json[p] == '\r' || json[p] == '\n')) p++;
        if (p >= len || json[p++] != ':') continue;
        while (p < len && (json[p] == ' ' || json[p] == '\t' || json[p] == '\r' || json[p] == '\n')) p++;
        if (p + 4 <= len && memcmp(json + p, "true", 4) == 0) {
            p += 4;
            *out = 1;
        } else if (p + 5 <= len && memcmp(json + p, "false", 5) == 0) {
            p += 5;
            *out = 0;
        } else {
            return 0;
        }
        if (p < len && json[p] != ',' && json[p] != '}' && json[p] != ' ' && json[p] != '\t' &&
            json[p] != '\r' && json[p] != '\n') return 0;
        return 1;
    }
    return 0;
}

static int json_i32_value(const char *json, size_t len, const char *key, int32_t *out) {
    int64_t value;
    if (!json_integer_value(json, len, key, &value) || value < INT32_MIN || value > INT32_MAX) return 0;
    *out = (int32_t)value;
    return 1;
}

static const char *phase_name(Dw3MpRaidPhase phase) {
    switch (phase) {
    case DW3_MP_PHASE_FIELD: return "field";
    case DW3_MP_PHASE_BATTLE: return "battle";
    case DW3_MP_PHASE_TRANSITION: return "transition";
    case DW3_MP_PHASE_SAFE: return "safe";
    default: return NULL;
    }
}

static Dw3MpRaidPhase phase_value(const char *phase) {
    if (strcmp(phase, "field") == 0) return DW3_MP_PHASE_FIELD;
    if (strcmp(phase, "battle") == 0) return DW3_MP_PHASE_BATTLE;
    if (strcmp(phase, "transition") == 0) return DW3_MP_PHASE_TRANSITION;
    if (strcmp(phase, "safe") == 0) return DW3_MP_PHASE_SAFE;
    return DW3_MP_PHASE_INVALID;
}

int dw3_mp_auth_frame(const char *role, char *out, size_t out_size) {
    int written;
    if (out == NULL || out_size == 0 || role == NULL ||
        (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0)) return -1;
    written = snprintf(out, out_size,
                       "{\"type\":\"auth\",\"protocolVersion\":%d,\"role\":\"%s\"}",
                       DW3_MP_PROTOCOL_VERSION, role);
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
    if (strcmp(type, "match.ready") == 0) {
        value = json_string_value(frame, frame_len, "peerRole", role, sizeof(role));
        if (value == NULL || (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0)) return -1;
        out->kind = DW3_MP_CONTROL_MATCH_READY;
        memcpy(out->role, role, strlen(role) + 1);
        return 0;
    }
    if (strcmp(type, "match.waiting") == 0) {
        out->kind = DW3_MP_CONTROL_MATCH_WAITING;
        return 0;
    }
    if (strcmp(type, "match.peer_disconnected") == 0) {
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
        if (strlen(type) >= sizeof(out->raid_type)) return -1;
        memcpy(out->raid_type, type, strlen(type) + 1);
        if (strcmp(type, "raid.input") == 0) {
            int32_t direction;
            if (!json_u32_value(frame, frame_len, "frame", &out->frame) ||
                !json_i32_value(frame, frame_len, "dir", &direction) || direction < 0 || direction > 15) return -1;
            out->direction = direction;
        } else if (strcmp(type, "raid.pose") == 0 || strcmp(type, "raid.target") == 0) {
            if (!json_u32_value(frame, frame_len, "frame", &out->frame) ||
                !json_i32_value(frame, frame_len, "map", &out->map) ||
                !json_i32_value(frame, frame_len, "x", &out->x) ||
                !json_i32_value(frame, frame_len, "y", &out->y) ||
                !json_i32_value(frame, frame_len, "direction", &out->direction) ||
                out->map < 0 || out->x < 0 || out->x > 32767 || out->y < 0 || out->y > 32767 ||
                out->direction < 0 || out->direction > 8) return -1;
            if (strcmp(type, "raid.pose") == 0)
                out->has_ack = json_u32_value(frame, frame_len, "ack", &out->ack);
            out->has_moving = json_bool_value(frame, frame_len, "moving", &out->moving);
            out->has_actor_step = json_i32_value(frame, frame_len, "step", &out->actor_step);
            if (out->has_actor_step && (out->actor_step < 1 || out->actor_step > 3)) return -1;
            if (strcmp(type, "raid.target") == 0 &&
                (!json_i32_value(frame, frame_len, "actor", &out->actor_id) ||
                 (out->actor_id != 1 && out->actor_id != 2 && out->actor_id != 0x6A &&
                  out->actor_id != 0x146 && out->actor_id != 0x147)))
                return -1;
        } else if (strcmp(type, "raid.state") == 0) {
            char phase[24];
            if (!json_u32_value(frame, frame_len, "frame", &out->frame) ||
                !json_i32_value(frame, frame_len, "map", &out->map) || out->map < 0 ||
                json_string_value(frame, frame_len, "phase", phase, sizeof(phase)) == NULL ||
                (out->phase = phase_value(phase)) == DW3_MP_PHASE_INVALID) return -1;
        } else {
            return -1;
        }
        out->kind = DW3_MP_CONTROL_RAID_MESSAGE;
        out->raid_json = frame;
        out->raid_json_len = frame_len;
        return 0;
    }
    return -1;
}

int dw3_mp_pose_frame(const Dw3MpPose *pose, char *out, size_t out_size) {
    int written;
    int actor_step;
    if (pose == NULL || out == NULL || out_size == 0 || pose->map < 0 || pose->x < 0 || pose->y < 0 ||
        pose->x > 32767 || pose->y > 32767 || pose->direction < 0 || pose->direction > 8) return -1;
    actor_step = pose->actor_step;
    if (actor_step < 1 || actor_step > 3) actor_step = pose->moving ? 3 : 1;
    written = snprintf(out, out_size,
                       "{\"type\":\"raid.pose\",\"frame\":%u,\"map\":%d,\"x\":%d,\"y\":%d,\"direction\":%d,\"ack\":%u,\"moving\":%s,\"step\":%d}",
                       pose->frame, pose->map, pose->x, pose->y, pose->direction, pose->ack,
                       pose->moving ? "true" : "false", actor_step);
    return written > 0 && (size_t)written < out_size ? written : -1;
}

int dw3_mp_target_pose_frame(const Dw3MpPose *pose, char *out, size_t out_size) {
    int written;
    int actor_step;
    if (pose == NULL || out == NULL || out_size == 0 || pose->map < 0 || pose->x < 0 || pose->y < 0 ||
        pose->x > 32767 || pose->y > 32767 || pose->direction < 0 || pose->direction > 8 ||
        (pose->actor_id != 1 && pose->actor_id != 2 && pose->actor_id != 0x6A &&
         pose->actor_id != 0x146 && pose->actor_id != 0x147)) return -1;
    actor_step = pose->actor_step;
    if (actor_step < 1 || actor_step > 3) actor_step = pose->moving ? 2 : 1;
    written = snprintf(out, out_size,
                       "{\"type\":\"raid.target\",\"frame\":%u,\"map\":%d,\"x\":%d,\"y\":%d,\"direction\":%d,\"actor\":%d,\"moving\":%s,\"step\":%d}",
                       pose->frame, pose->map, pose->x, pose->y, pose->direction, pose->actor_id,
                       pose->moving ? "true" : "false", actor_step);
    return written > 0 && (size_t)written < out_size ? written : -1;
}

int dw3_mp_input_frame(uint32_t frame, int32_t direction, char *out, size_t out_size) {
    int written;
    if (out == NULL || out_size == 0 || direction < 0 || direction > 15) return -1;
    written = snprintf(out, out_size, "{\"type\":\"raid.input\",\"frame\":%u,\"dir\":%d}", frame, direction);
    return written > 0 && (size_t)written < out_size ? written : -1;
}

int dw3_mp_state_frame(uint32_t frame, int32_t map, Dw3MpRaidPhase phase, char *out, size_t out_size) {
    int written;
    const char *name = phase_name(phase);
    if (out == NULL || out_size == 0 || map < 0 || name == NULL) return -1;
    written = snprintf(out, out_size, "{\"type\":\"raid.state\",\"frame\":%u,\"map\":%d,\"phase\":\"%s\"}",
                       frame, map, name);
    return written > 0 && (size_t)written < out_size ? written : -1;
}
