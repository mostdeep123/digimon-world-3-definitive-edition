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
    DW3_MP_CONTROL_ROOM_READY,
    DW3_MP_CONTROL_ROOM_WAITING,
    DW3_MP_CONTROL_PEER_DISCONNECTED,
    DW3_MP_CONTROL_ERROR,
    DW3_MP_CONTROL_RAID_MESSAGE
} Dw3MpControlKind;

typedef struct Dw3MpControl {
    Dw3MpControlKind kind;
    char role[DW3_MP_ROLE_MAX];
    char code[64];
    const char *raid_json;
    size_t raid_json_len;
} Dw3MpControl;

typedef struct Dw3MpPose {
    uint32_t frame;
    int32_t map;
    int32_t x;
    int32_t y;
    int32_t direction;
} Dw3MpPose;

/* Build the first text frame sent to /ws/raid/{roomCode}. `out` is NUL terminated. */
int dw3_mp_auth_frame(const char *token, char *out, size_t out_size);

/* Parse server control frames and validated raid.* envelopes. raid_json points into `frame`. */
int dw3_mp_parse_frame(const char *frame, size_t frame_len, Dw3MpControl *out);

/* Build the first field snapshot. The server relays it unchanged to the peer. */
int dw3_mp_pose_frame(const Dw3MpPose *pose, char *out, size_t out_size);

#endif
