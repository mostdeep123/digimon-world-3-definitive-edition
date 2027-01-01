#ifndef DW3_MP_PROTOCOL_H
#define DW3_MP_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#define DW3_MP_PROTOCOL_VERSION 2
#define DW3_MP_TOKEN_MAX 65 /* 64 hex characters plus NUL */
#define DW3_MP_ROLE_MAX 16
#define DW3_MP_FRAME_MAX (8 * 1024)

typedef enum Dw3MpControlKind {
    DW3_MP_CONTROL_INVALID = 0,
    DW3_MP_CONTROL_AUTH_OK,
    DW3_MP_CONTROL_MATCH_READY,
    DW3_MP_CONTROL_MATCH_RESUMED,
    DW3_MP_CONTROL_MATCH_WAITING,
    DW3_MP_CONTROL_PEER_DISCONNECTED,
    DW3_MP_CONTROL_TRANSPORT_DISCONNECTED,
    DW3_MP_CONTROL_ERROR,
    DW3_MP_CONTROL_RAID_MESSAGE,
    DW3_MP_CONTROL_RAID_BATTLE_MESSAGE
} Dw3MpControlKind;

typedef enum Dw3MpRaidPhase {
    DW3_MP_PHASE_INVALID = 0,
    DW3_MP_PHASE_FIELD,
    DW3_MP_PHASE_BATTLE,
    DW3_MP_PHASE_TRANSITION,
    DW3_MP_PHASE_SAFE
} Dw3MpRaidPhase;

typedef enum Dw3MpBattleMessageKind {
    DW3_MP_BATTLE_MESSAGE_NONE = 0,
    DW3_MP_BATTLE_MESSAGE_OFFER,
    DW3_MP_BATTLE_MESSAGE_ROSTER,
    DW3_MP_BATTLE_MESSAGE_READY,
    DW3_MP_BATTLE_MESSAGE_TURN,
    DW3_MP_BATTLE_MESSAGE_COMMAND,
    DW3_MP_BATTLE_MESSAGE_COMMIT,
    DW3_MP_BATTLE_MESSAGE_COMMIT_ACK,
    DW3_MP_BATTLE_MESSAGE_RESULT,
    DW3_MP_BATTLE_MESSAGE_ABORT,
    DW3_MP_BATTLE_MESSAGE_TIMER,
    DW3_MP_BATTLE_MESSAGE_TIMEOUT,
    DW3_MP_BATTLE_MESSAGE_KO_ACK
} Dw3MpBattleMessageKind;

#define DW3_MP_BATTLE_PARTY_MAX 3
#define DW3_MP_BATTLE_STAT_COUNT 6
#define DW3_MP_BATTLE_RESIST_COUNT 7
#define DW3_MP_BATTLE_PENALTY_COUNT 3
#define DW3_MP_BATTLE_TECHNIQUE_COUNT 6
#define DW3_MP_BATTLE_EQUIPMENT_COUNT 6
#define DW3_MP_BATTLE_MEMBER_VALUE_COUNT 29
#define DW3_MP_BATTLE_RUNTIME_VALUE_COUNT 19
#define DW3_MP_BATTLE_STATUS_EVENT_COUNT 6
#define DW3_MP_BATTLE_STATUS_EVENT_VALUE_COUNT 7

typedef struct Dw3MpBattleMember {
    int32_t species;
    int32_t base_species;
    int32_t level;
    int32_t hp;
    int32_t max_hp;
    int32_t mp;
    int32_t max_mp;
    int32_t stats[DW3_MP_BATTLE_STAT_COUNT];
    int32_t resists[DW3_MP_BATTLE_RESIST_COUNT];
    int32_t penalties[DW3_MP_BATTLE_PENALTY_COUNT];
    int32_t techniques[DW3_MP_BATTLE_TECHNIQUE_COUNT];
    int32_t equipment[DW3_MP_BATTLE_EQUIPMENT_COUNT];
} Dw3MpBattleMember;

typedef struct Dw3MpBattleRoster {
    uint32_t battle_id;
    uint32_t sequence;
    char role[DW3_MP_ROLE_MAX];
    uint32_t count;
    Dw3MpBattleMember members[DW3_MP_BATTLE_PARTY_MAX];
} Dw3MpBattleRoster;

/* FIGHTSTG state that the Defender commits after an action has resolved. The two
 * teams are serialized in role order (Defender first, Raider second), not in
 * local screen-side order. */
typedef struct Dw3MpBattleRuntimeMember {
    int32_t species;
    int32_t base_species;
    int32_t hp;
    int32_t max_hp;
    int32_t mp;
    int32_t max_mp;
    int32_t status;
    int32_t modifiers[4];
    int32_t power_up;
    int32_t blasted;
    int32_t boosted;
    int32_t turns;
    int32_t item;
    int32_t paralysis_power;
    int32_t sleep_power;
    int32_t confusion_power;
    /* Timers for poison, paralysis, confusion, sleep, and the two seals.
     * Poison also carries its tick power; -1 means that event is not queued. */
    int32_t status_event_delays[DW3_MP_BATTLE_STATUS_EVENT_COUNT];
    int32_t poison_power;
} Dw3MpBattleRuntimeMember;

typedef struct Dw3MpBattleCommit {
    uint32_t battle_id;
    uint32_t sequence;
    /* Stable for one runtime snapshot, including transport retries. */
    uint32_t commit_id;
    uint32_t turn_id;
    char role[DW3_MP_ROLE_MAX];
    int32_t current[2];
    int32_t passive_type;
    int32_t passive_role; /* 0: Defender, 1: Raider */
    int32_t passive_member;
    int32_t passive_context; /* 0: gear regen, 0xBD: technique regen */
    uint32_t passive_serial;
    int32_t passive_amount;
    int32_t damage_total;  /* Effective HP removed from the active target during this action result. */
    int32_t damage_role;   /* 0: Defender, 1: Raider. */
    int32_t damage_member;
    /* Signed HP change per role/member: positive heals, negative damage. */
    int32_t hp_delta[2][DW3_MP_BATTLE_PARTY_MAX];
    int hp_deltas_present;
    /* Absolute remaining HP of the active Defender and Raider combatants. */
    int32_t remaining_hp[2];
    int remaining_hp_present;
    int status_events_present;
    Dw3MpBattleRuntimeMember members[2][DW3_MP_BATTLE_PARTY_MAX];
} Dw3MpBattleCommit;

typedef struct Dw3MpControl {
    Dw3MpControlKind kind;
    char role[DW3_MP_ROLE_MAX];
    char resume_token[DW3_MP_TOKEN_MAX];
    int32_t udp_port;
    int32_t grace_seconds;
    int has_grace_seconds;
    int32_t reason;
    char raid_type[32];
    Dw3MpBattleMessageKind battle_kind;
    uint32_t battle_id;
    uint32_t sequence;
    uint32_t commit_id;
    uint32_t turn_id;
    int32_t turn_seconds_remaining;
    int has_turn_timer;
    int32_t member;
    int32_t command;
    int32_t arg;
    int32_t arg2;
    int32_t team_tech;
    Dw3MpBattleRoster battle_roster;
    Dw3MpBattleCommit battle_commit;
    char winner_role[DW3_MP_ROLE_MAX];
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
int dw3_mp_auth_frame(const char *role, const char *resume_token, char *out, size_t out_size);

/* Parse server control frames and validated raid.* envelopes. raid_json points into `frame`. */
int dw3_mp_parse_frame(const char *frame, size_t frame_len, Dw3MpControl *out);

/* Build the first field snapshot. The server relays it unchanged to the peer. */
int dw3_mp_pose_frame(const Dw3MpPose *pose, char *out, size_t out_size);

/* Send the Defender's field avatar pose to the Raider client. */
int dw3_mp_target_pose_frame(const Dw3MpPose *pose, char *out, size_t out_size);

/* Build the Raider client's movement input. `direction` uses FIELDSTG's 0..15 pad-direction index. */
int dw3_mp_input_frame(uint32_t frame, int32_t direction, char *out, size_t out_size);

/* Raider acceptance of a queued Defender match offer. This low-rate control stays on TCP. */
int dw3_mp_join_frame(char *out, size_t out_size);

/* Build target lifecycle state so the Raider client can hide/rejoin its visual proxy. */
int dw3_mp_state_frame(uint32_t frame, int32_t map, Dw3MpRaidPhase phase, char *out, size_t out_size);

/* Battle setup frames. The roster contains a read-only snapshot of up to three party members. */
int dw3_mp_battle_offer_frame(uint32_t battle_id, uint32_t sequence, int32_t map,
                              char *out, size_t out_size);
int dw3_mp_battle_roster_frame(const Dw3MpBattleRoster *roster, char *out, size_t out_size);
int dw3_mp_battle_ready_frame(uint32_t battle_id, uint32_t sequence, const char *role,
                              char *out, size_t out_size);
int dw3_mp_battle_turn_frame(uint32_t battle_id, uint32_t sequence, uint32_t turn_id,
                             const char *owner_role, int32_t member, char *out, size_t out_size);
int dw3_mp_battle_command_frame(uint32_t battle_id, uint32_t sequence, uint32_t turn_id,
                                const char *role, int32_t member, int32_t command,
                                int32_t arg, int32_t arg2, int32_t team_tech,
                                char *out, size_t out_size);
int dw3_mp_battle_commit_frame(const Dw3MpBattleCommit *commit, char *out, size_t out_size);
int dw3_mp_battle_commit_ack_frame(uint32_t battle_id, uint32_t sequence, uint32_t commit_id,
                                  uint32_t turn_id, const char *role, char *out, size_t out_size);
int dw3_mp_battle_ko_ack_frame(uint32_t battle_id, uint32_t sequence, uint32_t turn_id,
                               const char *role, int32_t member, char *out, size_t out_size);
int dw3_mp_battle_result_frame(uint32_t battle_id, uint32_t sequence, const char *winner_role,
                               char *out, size_t out_size);
int dw3_mp_battle_abort_frame(uint32_t battle_id, uint32_t sequence, const char *role, int32_t reason,
                              char *out, size_t out_size);

#endif
