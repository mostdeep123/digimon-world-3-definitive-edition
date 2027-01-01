#include "dw3_mp_protocol.h"

#include <limits.h>
#include <stdio.h>
#include <stdarg.h>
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

static int json_i32_array_value(const char *json, size_t len, const char *key,
                                int32_t *out, size_t count) {
    char needle[16];
    size_t key_len, i, p, parsed;
    if (json == NULL || key == NULL || out == NULL || count == 0) return 0;
    key_len = strlen(key);
    if (key_len + 3 >= sizeof(needle)) return 0;
    needle[0] = '"';
    memcpy(needle + 1, key, key_len);
    needle[key_len + 1] = '"';
    needle[key_len + 2] = '\0';
    for (i = 0; i + key_len + 2 < len; i++) {
        if (memcmp(json + i, needle, key_len + 2) != 0) continue;
        p = i + key_len + 2;
        while (p < len && (json[p] == ' ' || json[p] == '\t' || json[p] == '\r' || json[p] == '\n')) p++;
        if (p >= len || json[p++] != ':') continue;
        while (p < len && (json[p] == ' ' || json[p] == '\t' || json[p] == '\r' || json[p] == '\n')) p++;
        if (p >= len || json[p++] != '[') return 0;
        for (parsed = 0; parsed < count; parsed++) {
            size_t start;
            char number[32];
            char *end;
            long long value;
            while (p < len && (json[p] == ' ' || json[p] == '\t' || json[p] == '\r' || json[p] == '\n')) p++;
            start = p;
            if (p < len && json[p] == '-') p++;
            while (p < len && json[p] >= '0' && json[p] <= '9') p++;
            if (p == start || (p == start + 1 && json[start] == '-') || p - start >= sizeof(number)) return 0;
            if (p >= len || (parsed + 1 < count ? json[p] != ',' : json[p] != ']')) return 0;
            memcpy(number, json + start, p - start);
            number[p - start] = '\0';
            value = strtoll(number, &end, 10);
            if (*end != '\0' || value < INT32_MIN || value > INT32_MAX) return 0;
            out[parsed] = (int32_t)value;
            if (parsed + 1 < count) p++;
        }
        return 1;
    }
    return 0;
}

static int json_key_present(const char *json, size_t len, const char *key) {
    char needle[48];
    size_t key_len, i;
    if (json == NULL || key == NULL) return 0;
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
        if (p < len && json[p] == ':') return 1;
    }
    return 0;
}

static void battle_member_values(const Dw3MpBattleMember *member, int32_t values[DW3_MP_BATTLE_MEMBER_VALUE_COUNT]) {
    size_t i, at = 0;
    values[at++] = member->species;
    values[at++] = member->base_species;
    values[at++] = member->level;
    values[at++] = member->hp;
    values[at++] = member->max_hp;
    values[at++] = member->mp;
    values[at++] = member->max_mp;
    for (i = 0; i < DW3_MP_BATTLE_STAT_COUNT; i++) values[at++] = member->stats[i];
    for (i = 0; i < DW3_MP_BATTLE_RESIST_COUNT; i++) values[at++] = member->resists[i];
    for (i = 0; i < DW3_MP_BATTLE_PENALTY_COUNT; i++) values[at++] = member->penalties[i];
    for (i = 0; i < DW3_MP_BATTLE_TECHNIQUE_COUNT; i++) values[at++] = member->techniques[i];
}

static int battle_member_from_values(const int32_t values[DW3_MP_BATTLE_MEMBER_VALUE_COUNT], Dw3MpBattleMember *member) {
    size_t i, at = 0;
    if (member == NULL || values == NULL || values[0] <= 0 || values[0] > 65535 ||
        values[1] < 0 || values[1] > 65535 || values[2] < 1 || values[2] > 99 ||
        values[3] < 0 || values[3] > 9999 || values[4] < 1 || values[4] > 9999 ||
        values[3] > values[4] || values[5] < 0 || values[5] > 9999 ||
        values[6] < 1 || values[6] > 9999 || values[5] > values[6]) return 0;
    memset(member, 0, sizeof(*member));
    member->species = values[at++];
    member->base_species = values[at] != 0 ? values[at] : values[0];
    at++;
    member->level = values[at++];
    member->hp = values[at++];
    member->max_hp = values[at++];
    member->mp = values[at++];
    member->max_mp = values[at++];
    for (i = 0; i < DW3_MP_BATTLE_STAT_COUNT; i++) {
        if (values[at] < -9999 || values[at] > 9999) return 0;
        member->stats[i] = values[at++];
    }
    for (i = 0; i < DW3_MP_BATTLE_RESIST_COUNT; i++) {
        if (values[at] < -9999 || values[at] > 9999) return 0;
        member->resists[i] = values[at++];
    }
    for (i = 0; i < DW3_MP_BATTLE_PENALTY_COUNT; i++) {
        if (values[at] < -9999 || values[at] > 9999) return 0;
        member->penalties[i] = values[at++];
    }
    for (i = 0; i < DW3_MP_BATTLE_TECHNIQUE_COUNT; i++) {
        if (values[at] < 0 || values[at] > 65535) return 0;
        member->techniques[i] = values[at++];
    }
    return at == DW3_MP_BATTLE_MEMBER_VALUE_COUNT;
}

static void battle_runtime_member_values(const Dw3MpBattleRuntimeMember *member,
                                         int32_t values[DW3_MP_BATTLE_RUNTIME_VALUE_COUNT]) {
    size_t i, at = 0;
    values[at++] = member->species;
    values[at++] = member->base_species;
    values[at++] = member->hp;
    values[at++] = member->max_hp;
    values[at++] = member->mp;
    values[at++] = member->max_mp;
    values[at++] = member->status;
    for (i = 0; i < 4; i++) values[at++] = member->modifiers[i];
    values[at++] = member->power_up;
    values[at++] = member->blasted;
    values[at++] = member->boosted;
    values[at++] = member->turns;
    values[at++] = member->item;
    values[at++] = member->paralysis_power;
    values[at++] = member->sleep_power;
    values[at++] = member->confusion_power;
}

static int battle_runtime_member_from_values(const int32_t values[DW3_MP_BATTLE_RUNTIME_VALUE_COUNT],
                                            Dw3MpBattleRuntimeMember *member) {
    size_t i, at = 0;
    if (member == NULL || values == NULL || values[0] < 0 || values[0] > 65535 ||
        values[1] < 0 || values[1] > 65535 ||
        values[2] < 0 || values[2] > 9999 || values[3] < 0 || values[3] > 9999 ||
        values[2] > values[3] || values[4] < 0 || values[4] > 9999 ||
        values[5] < 0 || values[5] > 9999 || values[4] > values[5] ||
        values[6] < 0 || values[6] > 255 || values[11] < 0 || values[11] > 32767 ||
        values[12] < 0 || values[12] > 1 || values[13] < 0 || values[13] > 1 ||
        values[14] < 0 || values[14] > 32767 || values[15] < -1 || values[15] > 32767 ||
        values[16] < 0 || values[16] > 255 || values[17] < 0 || values[17] > 255 ||
        values[18] < 0 || values[18] > 255) return 0;
    memset(member, 0, sizeof(*member));
    member->species = values[at++];
    member->base_species = values[at++];
    member->hp = values[at++];
    member->max_hp = values[at++];
    member->mp = values[at++];
    member->max_mp = values[at++];
    member->status = values[at++];
    for (i = 0; i < 4; i++) {
        if (values[at] < -9999 || values[at] > 9999) return 0;
        member->modifiers[i] = values[at++];
    }
    if (values[at] < 0 || values[at] > 32767) return 0;
    member->power_up = values[at++];
    member->blasted = values[at++];
    member->boosted = values[at++];
    member->turns = values[at++];
    member->item = values[at++];
    member->paralysis_power = values[at++];
    member->sleep_power = values[at++];
    member->confusion_power = values[at++];
    return 1;
}

static void battle_status_event_values(const Dw3MpBattleRuntimeMember *member,
                                       int32_t values[DW3_MP_BATTLE_STATUS_EVENT_VALUE_COUNT]) {
    size_t i;
    values[0] = member->status_event_delays[0];
    values[1] = member->poison_power;
    for (i = 1; i < DW3_MP_BATTLE_STATUS_EVENT_COUNT; i++)
        values[i + 1] = member->status_event_delays[i];
}

static int battle_status_event_values_valid(const int32_t values[DW3_MP_BATTLE_STATUS_EVENT_VALUE_COUNT]) {
    size_t i;
    if (values[0] < -1 || values[0] > 32767 || values[1] < 0 || values[1] > 9999 ||
        (values[0] < 0 && values[1] != 0)) return 0;
    for (i = 2; i < DW3_MP_BATTLE_STATUS_EVENT_VALUE_COUNT; i++)
        if (values[i] < -1 || values[i] > 32767) return 0;
    return 1;
}

static void battle_status_event_values_apply(const int32_t values[DW3_MP_BATTLE_STATUS_EVENT_VALUE_COUNT],
                                             Dw3MpBattleRuntimeMember *member) {
    size_t i;
    member->status_event_delays[0] = values[0];
    member->poison_power = values[1];
    for (i = 1; i < DW3_MP_BATTLE_STATUS_EVENT_COUNT; i++)
        member->status_event_delays[i] = values[i + 1];
}

static int battle_appendf(char *out, size_t out_size, size_t *used, const char *format, ...) {
    int written;
    va_list args;
    if (out == NULL || used == NULL || *used >= out_size) return 0;
    va_start(args, format);
    written = vsnprintf(out + *used, out_size - *used, format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= out_size - *used) return 0;
    *used += (size_t)written;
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

int dw3_mp_auth_frame(const char *role, const char *resume_token, char *out, size_t out_size) {
    int written;
    size_t i;
    if (out == NULL || out_size == 0 || role == NULL ||
        (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0)) return -1;
    if (resume_token != NULL && resume_token[0] != '\0') {
        if (strlen(resume_token) != DW3_MP_TOKEN_MAX - 1) return -1;
        for (i = 0; i < DW3_MP_TOKEN_MAX - 1; i++) {
            if (!((resume_token[i] >= '0' && resume_token[i] <= '9') ||
                  (resume_token[i] >= 'A' && resume_token[i] <= 'F') ||
                  (resume_token[i] >= 'a' && resume_token[i] <= 'f'))) return -1;
        }
        written = snprintf(out, out_size,
                           "{\"type\":\"auth\",\"protocolVersion\":%d,\"role\":\"%s\",\"resumeToken\":\"%s\"}",
                           DW3_MP_PROTOCOL_VERSION, role, resume_token);
    } else {
        written = snprintf(out, out_size,
                           "{\"type\":\"auth\",\"protocolVersion\":%d,\"role\":\"%s\"}",
                           DW3_MP_PROTOCOL_VERSION, role);
    }
    return written > 0 && (size_t)written < out_size ? written : -1;
}

int dw3_mp_parse_frame(const char *frame, size_t frame_len, Dw3MpControl *out) {
    char type[48];
    char role[DW3_MP_ROLE_MAX];
    char code[64];
    const char *value;
    int64_t protocol_version;

    if (frame == NULL || out == NULL || frame_len == 0 || frame_len > DW3_MP_FRAME_MAX) return -1;
    memset(out, 0, sizeof(*out));
    value = json_string_value(frame, frame_len, "type", type, sizeof(type));
    if (value == NULL) return -1;

    if (strcmp(type, "auth.ok") == 0) {
        value = json_string_value(frame, frame_len, "role", role, sizeof(role));
        if (value == NULL || (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0) ||
            !json_integer_value(frame, frame_len, "protocolVersion", &protocol_version) ||
            protocol_version != DW3_MP_PROTOCOL_VERSION) return -1;
        out->kind = DW3_MP_CONTROL_AUTH_OK;
        memcpy(out->role, role, strlen(role) + 1);
        return 0;
    }
    if (strcmp(type, "match.ready") == 0 || strcmp(type, "match.resumed") == 0) {
        char token[DW3_MP_TOKEN_MAX];
        size_t i;
        value = json_string_value(frame, frame_len, "peerRole", role, sizeof(role));
        if (value == NULL || (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0)) return -1;
        out->kind = strcmp(type, "match.ready") == 0 ? DW3_MP_CONTROL_MATCH_READY : DW3_MP_CONTROL_MATCH_RESUMED;
        memcpy(out->role, role, strlen(role) + 1);
        if (!json_i32_value(frame, frame_len, "udpPort", &out->udp_port) ||
            out->udp_port < 1 || out->udp_port > 65535) return -1;
        if (out->kind == DW3_MP_CONTROL_MATCH_READY) {
            if (json_string_value(frame, frame_len, "resumeToken", token, sizeof(token)) == NULL ||
                strlen(token) != DW3_MP_TOKEN_MAX - 1) return -1;
            for (i = 0; i < DW3_MP_TOKEN_MAX - 1; i++) {
                if (!((token[i] >= '0' && token[i] <= '9') || (token[i] >= 'A' && token[i] <= 'F') ||
                      (token[i] >= 'a' && token[i] <= 'f'))) return -1;
            }
            memcpy(out->resume_token, token, sizeof(token));
        }
        return 0;
    }
    if (strcmp(type, "match.waiting") == 0) {
        out->kind = DW3_MP_CONTROL_MATCH_WAITING;
        return 0;
    }
    if (strcmp(type, "match.peer_disconnected") == 0) {
        out->kind = DW3_MP_CONTROL_PEER_DISCONNECTED;
        out->has_grace_seconds = json_i32_value(frame, frame_len, "graceSeconds", &out->grace_seconds);
        if (out->has_grace_seconds && (out->grace_seconds < 0 || out->grace_seconds > 60)) return -1;
        return 0;
    }
    if (strcmp(type, "transport.disconnected") == 0) {
        out->kind = DW3_MP_CONTROL_TRANSPORT_DISCONNECTED;
        return 0;
    }
    if (strcmp(type, "error") == 0) {
        value = json_string_value(frame, frame_len, "code", code, sizeof(code));
        if (value == NULL) return -1;
        out->kind = DW3_MP_CONTROL_ERROR;
        memcpy(out->code, code, strlen(code) + 1);
        return 0;
    }
    if (strncmp(type, "raid.battle.", 12) == 0) {
        uint32_t count;
        size_t i;
        if (strlen(type) >= sizeof(out->raid_type) ||
            !json_u32_value(frame, frame_len, "battleId", &out->battle_id) || out->battle_id == 0 ||
            !json_u32_value(frame, frame_len, "sequence", &out->sequence) || out->sequence == 0) return -1;
        memcpy(out->raid_type, type, strlen(type) + 1);
        if (strcmp(type, "raid.battle.offer") == 0) {
            out->battle_kind = DW3_MP_BATTLE_MESSAGE_OFFER;
            if (!json_i32_value(frame, frame_len, "map", &out->map) || out->map < 0) return -1;
        } else if (strcmp(type, "raid.battle.roster") == 0) {
            Dw3MpBattleRoster *roster = &out->battle_roster;
            static const char *const roster_keys[DW3_MP_BATTLE_PARTY_MAX] = {"p0", "p1", "p2"};
            static const char *const equipment_keys[DW3_MP_BATTLE_PARTY_MAX] = {"g0", "g1", "g2"};
            if (json_string_value(frame, frame_len, "role", role, sizeof(role)) == NULL ||
                (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0) ||
                !json_u32_value(frame, frame_len, "count", &count) || count == 0 ||
                count > DW3_MP_BATTLE_PARTY_MAX) return -1;
            out->battle_kind = DW3_MP_BATTLE_MESSAGE_ROSTER;
            roster->battle_id = out->battle_id;
            roster->sequence = out->sequence;
            roster->count = count;
            memcpy(roster->role, role, strlen(role) + 1);
            for (i = 0; i < count; i++) {
                int32_t values[DW3_MP_BATTLE_MEMBER_VALUE_COUNT];
                if (!json_i32_array_value(frame, frame_len, roster_keys[i], values, DW3_MP_BATTLE_MEMBER_VALUE_COUNT) ||
                    !battle_member_from_values(values, &roster->members[i])) return -1;
                /* Equipment was added as an optional v2 roster extension so existing
                 * relays need no schema change. Older peers omit gN; new peers still
                 * accept their roster but have no remote passive gear to mirror. */
                if (json_key_present(frame, frame_len, equipment_keys[i])) {
                    int32_t equipment[DW3_MP_BATTLE_EQUIPMENT_COUNT];
                    size_t slot;
                    if (!json_i32_array_value(frame, frame_len, equipment_keys[i], equipment,
                                              DW3_MP_BATTLE_EQUIPMENT_COUNT)) return -1;
                    for (slot = 0; slot < DW3_MP_BATTLE_EQUIPMENT_COUNT; slot++) {
                        if (equipment[slot] < 0 || equipment[slot] > 402) return -1;
                        roster->members[i].equipment[slot] = equipment[slot];
                    }
                }
            }
        } else if (strcmp(type, "raid.battle.ready") == 0) {
            out->battle_kind = DW3_MP_BATTLE_MESSAGE_READY;
            if (json_string_value(frame, frame_len, "role", role, sizeof(role)) == NULL ||
                (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0)) return -1;
            memcpy(out->role, role, strlen(role) + 1);
        } else if (strcmp(type, "raid.battle.turn") == 0) {
            out->battle_kind = DW3_MP_BATTLE_MESSAGE_TURN;
            if (!json_u32_value(frame, frame_len, "turnId", &out->turn_id) || out->turn_id == 0 ||
                json_string_value(frame, frame_len, "ownerRole", role, sizeof(role)) == NULL ||
                (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0) ||
                !json_i32_value(frame, frame_len, "member", &out->member) ||
                out->member < 0 || out->member >= DW3_MP_BATTLE_PARTY_MAX) return -1;
            memcpy(out->role, role, strlen(role) + 1);
        } else if (strcmp(type, "raid.battle.timer") == 0) {
            out->battle_kind = DW3_MP_BATTLE_MESSAGE_TIMER;
            if (!json_u32_value(frame, frame_len, "turnId", &out->turn_id) || out->turn_id == 0 ||
                json_string_value(frame, frame_len, "ownerRole", role, sizeof(role)) == NULL ||
                (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0) ||
                !json_i32_value(frame, frame_len, "remainingSeconds", &out->turn_seconds_remaining) ||
                out->turn_seconds_remaining < 0 || out->turn_seconds_remaining > 30 ||
                !json_bool_value(frame, frame_len, "active", &out->has_turn_timer)) return -1;
            memcpy(out->role, role, strlen(role) + 1);
        } else if (strcmp(type, "raid.battle.timeout") == 0) {
            out->battle_kind = DW3_MP_BATTLE_MESSAGE_TIMEOUT;
            if (!json_u32_value(frame, frame_len, "turnId", &out->turn_id) || out->turn_id == 0 ||
                json_string_value(frame, frame_len, "ownerRole", role, sizeof(role)) == NULL ||
                (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0)) return -1;
            memcpy(out->role, role, strlen(role) + 1);
        } else if (strcmp(type, "raid.battle.command") == 0) {
            out->battle_kind = DW3_MP_BATTLE_MESSAGE_COMMAND;
            if (!json_u32_value(frame, frame_len, "turnId", &out->turn_id) || out->turn_id == 0 ||
                json_string_value(frame, frame_len, "role", role, sizeof(role)) == NULL ||
                (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0) ||
                !json_i32_value(frame, frame_len, "member", &out->member) ||
                !json_i32_value(frame, frame_len, "command", &out->command) ||
                !json_i32_value(frame, frame_len, "arg", &out->arg) ||
                !json_i32_value(frame, frame_len, "arg2", &out->arg2) ||
                !json_i32_value(frame, frame_len, "teamTech", &out->team_tech) ||
                out->member < 0 || out->member >= DW3_MP_BATTLE_PARTY_MAX ||
                out->command < 0 || out->command > 7 || out->arg < 0 || out->arg > 65535 ||
                out->arg2 < 0 || out->arg2 > 65535 || out->team_tech < 0 || out->team_tech > 65535)
                return -1;
            memcpy(out->role, role, strlen(role) + 1);
        } else if (strcmp(type, "raid.battle.commit") == 0) {
            Dw3MpBattleCommit *commit = &out->battle_commit;
            int32_t current[2];
            int32_t passive_type = 0;
            int32_t passive_role = 0;
            int32_t passive_member = 0;
            int32_t passive_context = 0;
            int32_t passive_amount = 0;
            int32_t damage_total = 0;
            int32_t damage_role = 0;
            int32_t damage_member = 0;
            int32_t hp_deltas[2 * DW3_MP_BATTLE_PARTY_MAX] = {0};
            int32_t remaining_hp[2] = {0};
            int hp_deltas_present = 0;
            int remaining_hp_present = 0;
            uint32_t passive_serial = 0;
            uint32_t commit_id = 0;
            static const char *const commit_keys[6] = {"p0", "p1", "p2", "p3", "p4", "p5"};
            static const char *const status_keys[6] = {"a0", "a1", "a2", "a3", "a4", "a5"};
            int status_extension_present = 0;
            if (json_string_value(frame, frame_len, "role", role, sizeof(role)) == NULL ||
                (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0) ||
                !json_u32_value(frame, frame_len, "commitId", &commit_id) || commit_id == 0 ||
                !json_u32_value(frame, frame_len, "turnId", &commit->turn_id) || commit->turn_id == 0 ||
                !json_i32_array_value(frame, frame_len, "current", current, 2) ||
                current[0] < 0 || current[0] >= DW3_MP_BATTLE_PARTY_MAX ||
                current[1] < 0 || current[1] >= DW3_MP_BATTLE_PARTY_MAX) return -1;
            out->battle_kind = DW3_MP_BATTLE_MESSAGE_COMMIT;
            commit->battle_id = out->battle_id;
            commit->sequence = out->sequence;
            commit->commit_id = commit_id;
            memcpy(commit->role, role, strlen(role) + 1);
            commit->current[0] = current[0];
            commit->current[1] = current[1];
            if (json_key_present(frame, frame_len, "passiveType") ||
                json_key_present(frame, frame_len, "passiveRole") ||
                json_key_present(frame, frame_len, "passiveMember") ||
                json_key_present(frame, frame_len, "passiveContext") ||
                json_key_present(frame, frame_len, "passiveSerial") ||
                json_key_present(frame, frame_len, "passiveAmount")) {
                if (!json_i32_value(frame, frame_len, "passiveType", &passive_type) ||
                    !json_i32_value(frame, frame_len, "passiveRole", &passive_role) ||
                    !json_i32_value(frame, frame_len, "passiveMember", &passive_member) ||
                    (json_key_present(frame, frame_len, "passiveContext") &&
                     !json_i32_value(frame, frame_len, "passiveContext", &passive_context)) ||
                    !json_u32_value(frame, frame_len, "passiveSerial", &passive_serial) ||
                    !json_i32_value(frame, frame_len, "passiveAmount", &passive_amount) ||
                    (passive_type != 0 && passive_type != 6) ||
                    (passive_type == 0 && (passive_role != 0 || passive_member != 0 ||
                                           passive_context != 0 || passive_serial != 0 ||
                                           passive_amount != 0)) ||
                    (passive_type != 0 && (passive_role < 0 || passive_role > 1 ||
                                           passive_member < 0 || passive_member >= DW3_MP_BATTLE_PARTY_MAX ||
                                           (passive_context != 0 && passive_context != 0xBD) ||
                                           passive_serial == 0 || passive_amount < 0 || passive_amount > 9999)))
                    return -1;
            }
            commit->passive_type = passive_type;
            commit->passive_role = passive_role;
            commit->passive_member = passive_member;
            commit->passive_context = passive_context;
            commit->passive_serial = passive_serial;
            commit->passive_amount = passive_amount;
            if (json_key_present(frame, frame_len, "damageTotal") ||
                json_key_present(frame, frame_len, "damageRole") ||
                json_key_present(frame, frame_len, "damageMember")) {
                if (!json_i32_value(frame, frame_len, "damageTotal", &damage_total) ||
                    !json_i32_value(frame, frame_len, "damageRole", &damage_role) ||
                    !json_i32_value(frame, frame_len, "damageMember", &damage_member) ||
                    damage_total < 0 || damage_total > 9999 || damage_role < 0 || damage_role > 1 ||
                    damage_member < 0 || damage_member >= DW3_MP_BATTLE_PARTY_MAX) return -1;
            }
            commit->damage_total = damage_total;
            commit->damage_role = damage_role;
            commit->damage_member = damage_member;
            if (json_key_present(frame, frame_len, "hpDeltas")) {
                if (!json_i32_array_value(frame, frame_len, "hpDeltas", hp_deltas,
                                          2 * DW3_MP_BATTLE_PARTY_MAX)) return -1;
                for (i = 0; i < 2 * DW3_MP_BATTLE_PARTY_MAX; i++) {
                    if (hp_deltas[i] < -9999 || hp_deltas[i] > 9999) return -1;
                    commit->hp_delta[i / DW3_MP_BATTLE_PARTY_MAX][i % DW3_MP_BATTLE_PARTY_MAX] =
                        hp_deltas[i];
                }
                hp_deltas_present = 1;
            }
            commit->hp_deltas_present = hp_deltas_present;
            if (json_key_present(frame, frame_len, "remainingHp")) {
                if (!json_i32_array_value(frame, frame_len, "remainingHp", remaining_hp, 2) ||
                    remaining_hp[0] < 0 || remaining_hp[0] > 9999 ||
                    remaining_hp[1] < 0 || remaining_hp[1] > 9999) return -1;
                remaining_hp_present = 1;
            }
            for (i = 0; i < 6; i++) {
                int32_t values[DW3_MP_BATTLE_RUNTIME_VALUE_COUNT];
                if (!json_i32_array_value(frame, frame_len, commit_keys[i], values, DW3_MP_BATTLE_RUNTIME_VALUE_COUNT) ||
                    !battle_runtime_member_from_values(values, &commit->members[i / 3][i % 3])) return -1;
                if (json_key_present(frame, frame_len, status_keys[i])) status_extension_present = 1;
            }
            for (i = 0; i < 2; i++) {
                int32_t snapshot_hp = commit->members[i][commit->current[i]].hp;
                if (remaining_hp_present && remaining_hp[i] != snapshot_hp) return -1;
                /* Older peers omit remainingHp; their full member snapshot is still authoritative. */
                commit->remaining_hp[i] = remaining_hp_present ? remaining_hp[i] : snapshot_hp;
            }
            commit->remaining_hp_present = 1;
            if (status_extension_present) {
                commit->status_events_present = 1;
                for (i = 0; i < 6; i++) {
                    int32_t values[DW3_MP_BATTLE_STATUS_EVENT_VALUE_COUNT];
                    if (!json_i32_array_value(frame, frame_len, status_keys[i], values,
                                              DW3_MP_BATTLE_STATUS_EVENT_VALUE_COUNT) ||
                        !battle_status_event_values_valid(values)) return -1;
                    battle_status_event_values_apply(values, &commit->members[i / 3][i % 3]);
                }
            }
        } else if (strcmp(type, "raid.battle.commit.ack") == 0) {
            out->battle_kind = DW3_MP_BATTLE_MESSAGE_COMMIT_ACK;
            if (!json_u32_value(frame, frame_len, "commitId", &out->commit_id) || out->commit_id == 0 ||
                !json_u32_value(frame, frame_len, "turnId", &out->turn_id) || out->turn_id == 0 ||
                json_string_value(frame, frame_len, "role", role, sizeof(role)) == NULL ||
                (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0)) return -1;
            memcpy(out->role, role, strlen(role) + 1);
        } else if (strcmp(type, "raid.battle.ko.ack") == 0) {
            out->battle_kind = DW3_MP_BATTLE_MESSAGE_KO_ACK;
            if (!json_u32_value(frame, frame_len, "turnId", &out->turn_id) || out->turn_id == 0 ||
                json_string_value(frame, frame_len, "role", role, sizeof(role)) == NULL ||
                (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0) ||
                !json_i32_value(frame, frame_len, "member", &out->member) ||
                out->member < 0 || out->member >= DW3_MP_BATTLE_PARTY_MAX) return -1;
            memcpy(out->role, role, strlen(role) + 1);
        } else if (strcmp(type, "raid.battle.result") == 0) {
            out->battle_kind = DW3_MP_BATTLE_MESSAGE_RESULT;
            if (json_string_value(frame, frame_len, "winnerRole", out->winner_role,
                                  sizeof(out->winner_role)) == NULL ||
                (strcmp(out->winner_role, "defender") != 0 && strcmp(out->winner_role, "raider") != 0)) return -1;
        }
        else if (strcmp(type, "raid.battle.abort") == 0) {
            out->battle_kind = DW3_MP_BATTLE_MESSAGE_ABORT;
            if (!json_i32_value(frame, frame_len, "reason", &out->reason) || out->reason < 1 || out->reason > 5)
                return -1;
        } else return -1;
        out->kind = DW3_MP_CONTROL_RAID_BATTLE_MESSAGE;
        out->raid_json = frame;
        out->raid_json_len = frame_len;
        return 0;
    }
    if (strncmp(type, "raid.", 5) == 0) {
        if (strlen(type) >= sizeof(out->raid_type)) return -1;
        memcpy(out->raid_type, type, strlen(type) + 1);
        if (strcmp(type, "raid.join") == 0) {
            /* No payload fields: this is only the Raider's explicit join confirmation. */
        } else if (strcmp(type, "raid.input") == 0) {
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

int dw3_mp_join_frame(char *out, size_t out_size) {
    int written;
    if (out == NULL || out_size == 0) return -1;
    written = snprintf(out, out_size, "{\"type\":\"raid.join\"}");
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


int dw3_mp_battle_offer_frame(uint32_t battle_id, uint32_t sequence, int32_t map,
                              char *out, size_t out_size) {
    int written;
    if (out == NULL || out_size == 0 || battle_id == 0 || sequence == 0 || map < 0) return -1;
    written = snprintf(out, out_size,
                       "{\"type\":\"raid.battle.offer\",\"battleId\":%u,\"sequence\":%u,\"map\":%d}",
                       battle_id, sequence, map);
    return written > 0 && (size_t)written < out_size && (size_t)written <= DW3_MP_FRAME_MAX ? written : -1;
}

int dw3_mp_battle_roster_frame(const Dw3MpBattleRoster *roster, char *out, size_t out_size) {
    size_t used = 0, i, j;
    if (roster == NULL || out == NULL || out_size == 0 || roster->battle_id == 0 || roster->sequence == 0 ||
        roster->count == 0 || roster->count > DW3_MP_BATTLE_PARTY_MAX ||
        (strcmp(roster->role, "defender") != 0 && strcmp(roster->role, "raider") != 0)) return -1;
    out[0] = '\0';
    if (!battle_appendf(out, out_size, &used,
                        "{\"type\":\"raid.battle.roster\",\"battleId\":%u,\"sequence\":%u,\"role\":\"%s\",\"count\":%u",
                        roster->battle_id, roster->sequence, roster->role, roster->count)) return -1;
    for (i = 0; i < roster->count; i++) {
        int32_t values[DW3_MP_BATTLE_MEMBER_VALUE_COUNT];
        Dw3MpBattleMember checked;
        static const char *const roster_keys[DW3_MP_BATTLE_PARTY_MAX] = {"p0", "p1", "p2"};
        static const char *const equipment_keys[DW3_MP_BATTLE_PARTY_MAX] = {"g0", "g1", "g2"};
        size_t slot;
        battle_member_values(&roster->members[i], values);
        if (!battle_member_from_values(values, &checked)) return -1;
        if (!battle_appendf(out, out_size, &used, ",\"%s\":[", roster_keys[i])) return -1;
        for (j = 0; j < DW3_MP_BATTLE_MEMBER_VALUE_COUNT; j++) {
            if (!battle_appendf(out, out_size, &used, "%s%d", j == 0 ? "" : ",", values[j])) return -1;
        }
        if (!battle_appendf(out, out_size, &used, "]")) return -1;
        if (!battle_appendf(out, out_size, &used, ",\"%s\":[", equipment_keys[i])) return -1;
        for (slot = 0; slot < DW3_MP_BATTLE_EQUIPMENT_COUNT; slot++) {
            if (roster->members[i].equipment[slot] < 0 || roster->members[i].equipment[slot] > 402 ||
                !battle_appendf(out, out_size, &used, "%s%d", slot == 0 ? "" : ",",
                                roster->members[i].equipment[slot])) return -1;
        }
        if (!battle_appendf(out, out_size, &used, "]")) return -1;
    }
    if (!battle_appendf(out, out_size, &used, "}") || used > DW3_MP_FRAME_MAX) return -1;
    return (int)used;
}

int dw3_mp_battle_ready_frame(uint32_t battle_id, uint32_t sequence, const char *role,
                              char *out, size_t out_size) {
    int written;
    if (out == NULL || out_size == 0 || battle_id == 0 || sequence == 0 || role == NULL ||
        (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0)) return -1;
    written = snprintf(out, out_size,
                       "{\"type\":\"raid.battle.ready\",\"battleId\":%u,\"sequence\":%u,\"role\":\"%s\"}",
                       battle_id, sequence, role);
    return written > 0 && (size_t)written < out_size && (size_t)written <= DW3_MP_FRAME_MAX ? written : -1;
}


int dw3_mp_battle_turn_frame(uint32_t battle_id, uint32_t sequence, uint32_t turn_id,
                             const char *owner_role, int32_t member, char *out, size_t out_size) {
    int written;
    if (out == NULL || out_size == 0 || battle_id == 0 || sequence == 0 || turn_id == 0 ||
        owner_role == NULL || (strcmp(owner_role, "defender") != 0 && strcmp(owner_role, "raider") != 0) ||
        member < 0 || member >= DW3_MP_BATTLE_PARTY_MAX) return -1;
    written = snprintf(out, out_size,
                       "{\"type\":\"raid.battle.turn\",\"battleId\":%u,\"sequence\":%u,\"turnId\":%u,\"ownerRole\":\"%s\",\"member\":%d}",
                       battle_id, sequence, turn_id, owner_role, member);
    return written > 0 && (size_t)written < out_size && (size_t)written <= DW3_MP_FRAME_MAX ? written : -1;
}

int dw3_mp_battle_command_frame(uint32_t battle_id, uint32_t sequence, uint32_t turn_id,
                                const char *role, int32_t member, int32_t command,
                                int32_t arg, int32_t arg2, int32_t team_tech,
                                char *out, size_t out_size) {
    int written;
    if (out == NULL || out_size == 0 || battle_id == 0 || sequence == 0 || turn_id == 0 || role == NULL ||
        (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0) ||
        member < 0 || member >= DW3_MP_BATTLE_PARTY_MAX || command < 0 || command > 7 ||
        arg < 0 || arg > 65535 || arg2 < 0 || arg2 > 65535 || team_tech < 0 || team_tech > 65535) return -1;
    written = snprintf(out, out_size,
                       "{\"type\":\"raid.battle.command\",\"battleId\":%u,\"sequence\":%u,\"turnId\":%u,\"role\":\"%s\",\"member\":%d,\"command\":%d,\"arg\":%d,\"arg2\":%d,\"teamTech\":%d}",
                       battle_id, sequence, turn_id, role, member, command, arg, arg2, team_tech);
    return written > 0 && (size_t)written < out_size && (size_t)written <= DW3_MP_FRAME_MAX ? written : -1;
}

int dw3_mp_battle_commit_frame(const Dw3MpBattleCommit *commit, char *out, size_t out_size) {
    static const char *const commit_keys[6] = {"p0", "p1", "p2", "p3", "p4", "p5"};
    static const char *const status_keys[6] = {"a0", "a1", "a2", "a3", "a4", "a5"};
    size_t used = 0;
    int written;
    int side, member;
    int32_t remaining_hp[2];
    if (commit == NULL || out == NULL || out_size == 0 || commit->battle_id == 0 ||
        commit->sequence == 0 || commit->commit_id == 0 || commit->turn_id == 0 ||
        (strcmp(commit->role, "defender") != 0 && strcmp(commit->role, "raider") != 0) ||
        commit->current[0] < 0 || commit->current[0] >= DW3_MP_BATTLE_PARTY_MAX ||
        commit->current[1] < 0 || commit->current[1] >= DW3_MP_BATTLE_PARTY_MAX ||
        (commit->passive_type != 0 && commit->passive_type != 6) ||
        (commit->passive_type == 0 && (commit->passive_role != 0 || commit->passive_member != 0 ||
                                       commit->passive_context != 0 || commit->passive_serial != 0 ||
                                       commit->passive_amount != 0)) ||
        (commit->passive_type != 0 && (commit->passive_role < 0 || commit->passive_role > 1 ||
                                       commit->passive_member < 0 ||
                                       commit->passive_member >= DW3_MP_BATTLE_PARTY_MAX ||
                                       (commit->passive_context != 0 && commit->passive_context != 0xBD) ||
                                       commit->passive_serial == 0 || commit->passive_amount < 0 ||
                                       commit->passive_amount > 9999)) ||
        commit->damage_total < 0 || commit->damage_total > 9999 ||
        commit->damage_role < 0 || commit->damage_role > 1 ||
        commit->damage_member < 0 || commit->damage_member >= DW3_MP_BATTLE_PARTY_MAX) return -1;
    for (side = 0; side < 2; side++) {
        remaining_hp[side] = commit->members[side][commit->current[side]].hp;
        if (remaining_hp[side] < 0 || remaining_hp[side] > 9999) return -1;
    }
    for (side = 0; side < 2; side++)
        for (member = 0; member < DW3_MP_BATTLE_PARTY_MAX; member++)
            if (commit->hp_delta[side][member] < -9999 ||
                commit->hp_delta[side][member] > 9999) return -1;
    written = snprintf(out, out_size,
                       "{\"type\":\"raid.battle.commit\",\"battleId\":%u,\"sequence\":%u,\"commitId\":%u,\"turnId\":%u,\"role\":\"%s\",\"current\":[%d,%d],\"passiveType\":%d,\"passiveRole\":%d,\"passiveMember\":%d,\"passiveContext\":%d,\"passiveSerial\":%u,\"passiveAmount\":%d,\"damageTotal\":%d,\"damageRole\":%d,\"damageMember\":%d,\"hpDeltas\":[%d,%d,%d,%d,%d,%d],\"remainingHp\":[%d,%d]",
                       commit->battle_id, commit->sequence, commit->commit_id, commit->turn_id, commit->role,
                       commit->current[0], commit->current[1], commit->passive_type,
                       commit->passive_role, commit->passive_member, commit->passive_context,
                       commit->passive_serial, commit->passive_amount,
                       commit->damage_total, commit->damage_role, commit->damage_member,
                       commit->hp_delta[0][0], commit->hp_delta[0][1], commit->hp_delta[0][2],
                       commit->hp_delta[1][0], commit->hp_delta[1][1], commit->hp_delta[1][2],
                       remaining_hp[0], remaining_hp[1]);
    if (written <= 0 || (size_t)written >= out_size) return -1;
    used = (size_t)written;
    for (side = 0; side < 2; side++) {
        for (member = 0; member < DW3_MP_BATTLE_PARTY_MAX; member++) {
            int32_t values[DW3_MP_BATTLE_RUNTIME_VALUE_COUNT];
            size_t i;
            battle_runtime_member_values(&commit->members[side][member], values);
            written = snprintf(out + used, out_size - used, ",\"%s\":[",
                               commit_keys[side * DW3_MP_BATTLE_PARTY_MAX + member]);
            if (written <= 0 || (size_t)written >= out_size - used) return -1;
            used += (size_t)written;
            for (i = 0; i < DW3_MP_BATTLE_RUNTIME_VALUE_COUNT; i++) {
                written = snprintf(out + used, out_size - used, "%s%d", i == 0 ? "" : ",", values[i]);
                if (written <= 0 || (size_t)written >= out_size - used) return -1;
                used += (size_t)written;
            }
            written = snprintf(out + used, out_size - used, "]");
            if (written <= 0 || (size_t)written >= out_size - used) return -1;
            used += (size_t)written;
            if (commit->status_events_present) {
                int32_t status_values[DW3_MP_BATTLE_STATUS_EVENT_VALUE_COUNT];
                battle_status_event_values(&commit->members[side][member], status_values);
                if (!battle_status_event_values_valid(status_values)) return -1;
                written = snprintf(out + used, out_size - used, ",\"%s\":[", status_keys[side * 3 + member]);
                if (written <= 0 || (size_t)written >= out_size - used) return -1;
                used += (size_t)written;
                for (i = 0; i < DW3_MP_BATTLE_STATUS_EVENT_VALUE_COUNT; i++) {
                    written = snprintf(out + used, out_size - used, "%s%d", i == 0 ? "" : ",",
                                       status_values[i]);
                    if (written <= 0 || (size_t)written >= out_size - used) return -1;
                    used += (size_t)written;
                }
                written = snprintf(out + used, out_size - used, "]");
                if (written <= 0 || (size_t)written >= out_size - used) return -1;
                used += (size_t)written;
            }
        }
    }
    written = snprintf(out + used, out_size - used, "}");
    if (written <= 0 || (size_t)written >= out_size - used) return -1;
    used += (size_t)written;
    return used <= DW3_MP_FRAME_MAX ? (int)used : -1;
}

int dw3_mp_battle_result_frame(uint32_t battle_id, uint32_t sequence, const char *winner_role,
                               char *out, size_t out_size) {
    int written;
    if (out == NULL || out_size == 0 || battle_id == 0 || sequence == 0 || winner_role == NULL ||
        (strcmp(winner_role, "defender") != 0 && strcmp(winner_role, "raider") != 0)) return -1;
    written = snprintf(out, out_size,
                       "{\"type\":\"raid.battle.result\",\"battleId\":%u,\"sequence\":%u,\"winnerRole\":\"%s\"}",
                       battle_id, sequence, winner_role);
    return written > 0 && (size_t)written < out_size && (size_t)written <= DW3_MP_FRAME_MAX ? written : -1;
}

int dw3_mp_battle_commit_ack_frame(uint32_t battle_id, uint32_t sequence, uint32_t commit_id,
                                  uint32_t turn_id, const char *role, char *out, size_t out_size) {
    int written;
    if (out == NULL || out_size == 0 || battle_id == 0 || sequence == 0 || commit_id == 0 || turn_id == 0 ||
        role == NULL || (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0)) return -1;
    written = snprintf(out, out_size,
                       "{\"type\":\"raid.battle.commit.ack\",\"battleId\":%u,\"sequence\":%u,\"commitId\":%u,\"turnId\":%u,\"role\":\"%s\"}",
                       battle_id, sequence, commit_id, turn_id, role);
    return written > 0 && (size_t)written < out_size && (size_t)written <= DW3_MP_FRAME_MAX ? written : -1;
}

int dw3_mp_battle_ko_ack_frame(uint32_t battle_id, uint32_t sequence, uint32_t turn_id,
                               const char *role, int32_t member, char *out, size_t out_size) {
    int written;
    if (out == NULL || out_size == 0 || battle_id == 0 || sequence == 0 || turn_id == 0 ||
        role == NULL || (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0) ||
        member < 0 || member >= DW3_MP_BATTLE_PARTY_MAX) return -1;
    written = snprintf(out, out_size,
                       "{\"type\":\"raid.battle.ko.ack\",\"battleId\":%u,\"sequence\":%u,\"turnId\":%u,\"role\":\"%s\",\"member\":%d}",
                       battle_id, sequence, turn_id, role, member);
    return written > 0 && (size_t)written < out_size && (size_t)written <= DW3_MP_FRAME_MAX ? written : -1;
}

int dw3_mp_battle_abort_frame(uint32_t battle_id, uint32_t sequence, const char *role, int32_t reason,
                              char *out, size_t out_size) {
    int written;
    if (out == NULL || out_size == 0 || battle_id == 0 || sequence == 0 || role == NULL ||
        (strcmp(role, "defender") != 0 && strcmp(role, "raider") != 0) || reason < 1 || reason > 5) return -1;
    written = snprintf(out, out_size,
                       "{\"type\":\"raid.battle.abort\",\"battleId\":%u,\"sequence\":%u,\"role\":\"%s\",\"reason\":%d}",
                       battle_id, sequence, role, reason);
    return written > 0 && (size_t)written < out_size && (size_t)written <= DW3_MP_FRAME_MAX ? written : -1;
}
