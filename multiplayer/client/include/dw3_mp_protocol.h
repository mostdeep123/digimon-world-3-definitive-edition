#ifndef DW3_MP_PROTOCOL_H
#define DW3_MP_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#define DW3_MP_PROTOCOL_VERSION 1
#define DW3_MP_TOKEN_MAX 64
#define DW3_MP_ROLE_MAX 16
#define DW3_MP_FRAME_MAX (8 * 1024)

typedef enum Dw3MpControlKind {
    DW3_MP_CONTROL_INVALID = 0,
    DW3_MP_CONTROL_AUTH_OK,
    DW3_MP_CONTROL_MATCH_READY,
    DW3_MP_CONTROL_MATCH_WAITING,
    DW3_MP_CONTROL_PEER_DISCONNECTED,
    DW3_MP_CONTROL_ERROR,
    DW3_MP_CONTROL_RAID_MESSAGE
} Dw3MpControlKind;

typedef enum Dw3MpRaidPhase {
    DW3_MP_PHASE_INVALID = 0,
    DW3_MP_PHASE_FIELD,
    DW3_MP_PHASE_BATTLE,
    DW3_MP_PHASE_TRANSITION,
    DW3_MP_PHASE_SAFE
} Dw3MpRaidPhase;

typedef struct Dw3MpControl {
    Dw3MpControlKind kind;
    char role[DW3_MP_ROLE_MAX];
    char raid_type[16];
    char code[64];
    uint32_t frame;
    int32_t map;
    int32_t x;
    int32_t y;
    int32_t direction;
    int32_t actor_id;
    uint32_t ack;
    int has_ack;
    int moving;
    int has_moving;
    int32_t actor_step;
    int has_actor_step;
    Dw3MpRaidPhase phase;
    const char *raid_json;
    size_t raid_json_len;
} Dw3MpControl;

typedef struct Dw3MpPose {
    uint32_t frame;
    int32_t map;
    int32_t x;
    int32_t y;
    int32_t direction;
    int32_t actor_id;
    uint32_t ack;
    int has_ack;
    int moving;
    int has_moving;
    int32_t actor_step;
    int has_actor_step;
    uint64_t received_ms; /* Local monotonic receive time; never serialized. */
} Dw3MpPose;

/* Build the first text frame sent to /ws/raid for automatic matchmaking. */
int dw3_mp_auth_frame(const char *role, char *out, size_t out_size);

/* Parse server control frames and validated raid.* envelopes. raid_json points into `frame`. */
int dw3_mp_parse_frame(const char *frame, size_t frame_len, Dw3MpControl *out);

/* Build the first field snapshot. The server relays it unchanged to the peer. */
int dw3_mp_pose_frame(const Dw3MpPose *pose, char *out, size_t out_size);

/* Send the Defender's field avatar pose to the Raider client. */
int dw3_mp_target_pose_frame(const Dw3MpPose *pose, char *out, size_t out_size);

/* Build the Raider client's movement input. `direction` uses FIELDSTG's 0..15 pad-direction index. */
int dw3_mp_input_frame(uint32_t frame, int32_t direction, char *out, size_t out_size);

/* Build target lifecycle state so the Raider client can hide/rejoin its visual proxy. */
int dw3_mp_state_frame(uint32_t frame, int32_t map, Dw3MpRaidPhase phase, char *out, size_t out_size);

#endif
