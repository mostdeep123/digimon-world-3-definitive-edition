/* Host-port AI Raider. The raider is a separate field actor: Local Ghost tracks stay visual-only. */
#include <stdlib.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL.h>

#include "common.h"
#include "cdload.h"
#include "fieldstg.h"
#include "fightstg.h"
#include "gamestate.h"
#include "message.h"
#include "heap.h"
#include "pad.h"
#include "records.h"
#include "savestate.h"

#include "definitive.h"
#include "port_runtime.h"
#include "port_harness.h"
#include "port_button.h"
#include "dw3_mp_protocol.h"

#define MULTIPLAYER_DEBUG_KIMERAMON_MARKER 0x424B4D31 /* "BKM1" in an unused GamestateDigimon word */
#define MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_MARKER 0x42495031 /* "BIP1" */
#define MULTIPLAYER_DEBUG_KIMERAMON_ROSTER_MARKER 0xBEEF
#define MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ROSTER_MARKER 0xBEF0
#if defined(__ANDROID__) || defined(_WIN32)
#define DW3_EMBEDDED_MP_SERVER_URL "ws://38.47.176.12:7443/ws/raid"
#endif
#if defined(_WIN32) || defined(__ANDROID__)
#define MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ENABLED
#endif
#include "dw3_mp_transport.h"

extern FieldstgActor *fieldstg_actor_create(s32 id, s32 type, s32 vram, FieldstgPlacedActor *placed);
extern int fightstg_events_force_regen_now(u8 side, s32 member, s32 context);
extern void fightstg_events_add_party_turn(s32 delay);
extern void fightstg_events_add_enemy_turn(s32 delay);
extern s32 def_party_turn_delay(s32 delay);
extern void object_set_step(Object *obj, s32 value);
#ifdef PC_PORT
extern void message_window_update(MessageWindow *obj);
#endif
extern void fieldstg_actor_set_move(FieldstgActor *actor, s32 pad_dir);
extern void def_multiplayer_raider_replay_input(void *actor, s32 direction);
extern s32 fieldstg_pad_dirs[];
extern void fieldstg_start_battle(s32 battle);
static void raider_remote_control(FieldstgActor *actor);
extern s32 port_inn_save_screen(s32 map);
extern int dw3_velvet_in_room(void);
extern void port_log(const char *fmt, ...);
typedef struct RaiderActorBox {
    s32 x0;
    s32 x1;
    s32 y0;
    s32 y1;
} RaiderActorBox;
extern s32 fieldstg_actor_boxes_frame;
extern RaiderActorBox fieldstg_actor_boxes[20];
extern s32 fieldstg_actor_box_count;
extern s32 fightstg_events_peek_next(s32 *side, s32 *member, s32 *context);

#define RAIDER_MAP_UNUSED (-1)
#define RAIDER_INTERVAL_SECONDS 300 /* Red Phantom spawn cadence on Windows and Android: 5 minutes */
#define RAIDER_PATH_SIDE 64
#define RAIDER_PATH_CELLS (RAIDER_PATH_SIDE * RAIDER_PATH_SIDE)
#define RAIDER_PATH_CELL_PIXELS 8
#define RAIDER_PATH_REFRESH_TICKS 10
#define RAIDER_TARGET_REPATH_PIXELS 32
#define RAIDER_ROUTE_TRAIL_SIZE 64
#define RAIDER_BLOCKED_CELLS 8
/* Battle 1 is only the engine bootstrap record; raider_battle_flag is the real
 * discriminator and the sentinel below is used after setup. */
#define RAIDER_BATTLE 1
#define RAIDER_BATTLE_SENTINEL 0x7FFE
#define RAIDER_BATTLE_STAGE 17
#define RAIDER_BATTLE_MUSIC 0x60880000
#define RAIDER_POOL_SIZE 15
#define RAIDER_VRAM_SCAN_LIMIT 4
#define PLAYER_RAIDER_VRAM_SCAN_LIMIT 20

static int raider_battle_flag;
static u32 raider_rng_state = 0xA341316Cu;
static int player_raider_session;
static s32 player_raider_pad_dir;
static s32 player_raider_input_ticks;
static int multiplayer_boot_checked;
static int multiplayer_started;
static int multiplayer_matched;
static int multiplayer_join_offer_pending;
static int multiplayer_join_accepted;
static s32 multiplayer_remote_state_map = RAIDER_MAP_UNUSED;
static char multiplayer_resume_token[DW3_MP_TOKEN_MAX];
static char multiplayer_server_url[256];
static int multiplayer_udp_ready_logged;
static int multiplayer_udp_fallback_logged;
static Uint64 multiplayer_udp_started_ms;
static int multiplayer_battle_engine_active;
/* Preserve the role-specific map route after the field transport closes. The
 * battle result may still be draining through WFIGHTMN after multiplayer_stop(). */
static int multiplayer_battle_result_route_pending;
static int multiplayer_battle_result_route_defender = 1;
static s32 multiplayer_battle_result_route_map = RAIDER_MAP_UNUSED;
static int multiplayer_battle_result_route_authoritative_result_valid;
static int multiplayer_battle_result_route_authoritative_result;
static int multiplayer_battle_setup;
static int multiplayer_battle_active;
static int multiplayer_battle_suspended;
static int multiplayer_battle_peer_disconnected;
static int multiplayer_field_peer_disconnect_cleanup_pending;
static int multiplayer_defender_safe_cancel_pending;
static int multiplayer_defender_safe_requeue_blocked;
static int multiplayer_battle_disconnect_deferred;
static int multiplayer_battle_abort_pending;
static int multiplayer_battle_disconnect_expired;
static int multiplayer_battle_abort_event_queued;
static int multiplayer_battle_close_pending;
static int multiplayer_pause_hotkey_locked;
static int multiplayer_saved_pause_action = -1;
static Uint64 multiplayer_battle_grace_deadline_ms;
static Uint64 multiplayer_battle_close_deadline_ms;
static int multiplayer_battle_input_locked;
static MessageWindow *multiplayer_battle_wait_notice;
static MessageWindow *multiplayer_battle_turn_timer_notice;
static int multiplayer_battle_wait_notice_state = -1;
static int multiplayer_battle_turn_timer_active;
static int multiplayer_battle_turn_timer_last_displayed = -1;
static Uint64 multiplayer_battle_turn_timer_deadline_ms;
static int multiplayer_battle_turn_timeout_pending;
static int multiplayer_battle_turn_timeout_owner_defender;
static uint32_t multiplayer_battle_turn_timeout_id;
static int multiplayer_battle_timeout_waiting_next_turn;
static void multiplayer_battle_input_lock(int enabled);
static void multiplayer_battle_clear_commit_transfer(void);
static s32 (*multiplayer_saved_get_pressed)(s32 port);
static s32 (*multiplayer_saved_get_held)(s32 port);
static s32 (*multiplayer_saved_get_repeat)(s32 port);
static uint32_t multiplayer_battle_id;
static uint32_t multiplayer_battle_sequence;
static s32 multiplayer_battle_contact_map = RAIDER_MAP_UNUSED;
static uint32_t multiplayer_battle_send_sequence;
static uint32_t multiplayer_battle_receive_sequence;
static int multiplayer_battle_offer_sent;
static int multiplayer_battle_offer_received;
static int multiplayer_battle_local_roster_sent;
static int multiplayer_battle_remote_roster_received;
static int multiplayer_battle_local_ready_sent;
static int multiplayer_battle_peer_ready_received;
static int multiplayer_battle_handshake_complete;
static int multiplayer_battle_roster_capture_failed_logged;
static int multiplayer_battle_send_failure_logged;
static int multiplayer_battle_field_starting;
static Uint64 multiplayer_battle_setup_deadline_ms;
static Uint64 multiplayer_battle_setup_started_ms;
static Dw3MpBattleRoster multiplayer_battle_local_roster;
static Dw3MpBattleRoster multiplayer_battle_remote_roster;
static uint32_t multiplayer_battle_turn_id;
static uint32_t multiplayer_battle_last_turn_sequence;
static s32 multiplayer_battle_pending_turn_member;
static int multiplayer_battle_pending_turn;
static int multiplayer_battle_pending_command;
static int multiplayer_battle_pending_command_arg;
static int multiplayer_battle_pending_command_arg2;
static int multiplayer_battle_pending_command_team_tech;
static int multiplayer_battle_local_forced_switch_open;
static int multiplayer_battle_forced_switch_sent;
static int multiplayer_battle_waiting_for_forced_switch;
static int multiplayer_battle_pending_forced_switch;
static int multiplayer_battle_pending_forced_switch_from;
static int multiplayer_battle_pending_forced_switch_member;
static int multiplayer_battle_pending_forced_switch_species;
static int multiplayer_battle_waiting_for_forced_switch_commit;
static int multiplayer_battle_pending_turn_defender;
static int multiplayer_battle_turn_owner_defender;
static int multiplayer_battle_local_command_sent;
static int multiplayer_battle_turn_dirty;
static int multiplayer_battle_hold_hp_display;
static int multiplayer_battle_hp_bar_sync_pending;
static int multiplayer_battle_hp_bar_force_snap_pending;
static int multiplayer_battle_commit_publish_started;
static int multiplayer_battle_commit_hp_bar_applied;
static uint32_t multiplayer_battle_hp_bar_confirmed_commit_id;
static unsigned int multiplayer_battle_hp_bar_confirmed_mask;
static unsigned int multiplayer_battle_hp_bar_callback_count;
static int multiplayer_battle_hp_bar_actual_member[2];
static int multiplayer_battle_hp_bar_actual_hp[2];
static int multiplayer_battle_hp_bar_actual_moving[2];
static Uint64 multiplayer_battle_commit_hp_bar_deadline_ms;
static int multiplayer_battle_defender_override_commit;
static int multiplayer_battle_passive_waiting_commit;
static uint32_t multiplayer_battle_passive_completed[2][DW3_MP_BATTLE_PARTY_MAX][2];
static int multiplayer_battle_outgoing_passive_type;
static int multiplayer_battle_outgoing_passive_role;
static int multiplayer_battle_outgoing_passive_member;
static int multiplayer_battle_outgoing_passive_context;
static uint32_t multiplayer_battle_outgoing_passive_serial;
static int multiplayer_battle_outgoing_passive_amount;
static int multiplayer_battle_pending_commit;
static int multiplayer_battle_waiting_commit;
static int multiplayer_battle_waiting_for_next_turn;
static int multiplayer_battle_waiting_for_commit_ack;
static int multiplayer_battle_commit_ack_received;
static uint32_t multiplayer_battle_commit_id_counter;
static uint32_t multiplayer_battle_waiting_commit_id;
static uint32_t multiplayer_battle_pending_commit_ack_id;
static uint32_t multiplayer_battle_ko_completed_turn_id;
static int multiplayer_battle_ko_completed_member_mask;
static int multiplayer_battle_ko_enqueue_wait_mask;
static int32_t multiplayer_battle_hp_baseline[2][DW3_MP_BATTLE_PARTY_MAX];
static int32_t multiplayer_battle_hp_baseline_current[2];
static uint32_t multiplayer_battle_hp_baseline_turn;
static int multiplayer_battle_hp_baseline_valid;
/* Aggregate effective damage produced by the local turn owner's resolved attack.
 * Keep this separate from HP deltas: auto-heal and other passives can change the
 * final HP without changing the attack's actual damage output. */
static int32_t multiplayer_battle_action_damage_total;
static int32_t multiplayer_battle_action_damage_role;
static int32_t multiplayer_battle_action_damage_member;
static uint32_t multiplayer_battle_action_damage_turn;
static int multiplayer_battle_action_damage_valid;
static int multiplayer_battle_action_damage_ambiguous;
static void multiplayer_battle_ack_hp_baseline(const Dw3MpBattleCommit *commit);
static int multiplayer_battle_commit_snapshot_equal(const Dw3MpBattleCommit *left,
                                                       const Dw3MpBattleCommit *right) {
    Dw3MpBattleCommit left_snapshot;
    Dw3MpBattleCommit right_snapshot;
    if (left == NULL || right == NULL) return 0;
    left_snapshot = *left;
    right_snapshot = *right;
    /* Retries use a fresh transport sequence but carry the same runtime snapshot. */
    left_snapshot.sequence = 0;
    right_snapshot.sequence = 0;
    return memcmp(&left_snapshot, &right_snapshot, sizeof(left_snapshot)) == 0;
}

static uint32_t multiplayer_battle_commit_ack_turn_id;
static uint32_t multiplayer_battle_last_commit_ack_turn_id;
static Dw3MpBattleCommit multiplayer_battle_last_applied_commit;
static int multiplayer_battle_last_applied_commit_valid;
static int multiplayer_battle_pending_commit_ack;
static uint32_t multiplayer_battle_pending_commit_ack_turn_id;
static Uint64 multiplayer_battle_commit_transfer_deadline_ms;
static Uint64 multiplayer_battle_commit_retry_ms;
static int multiplayer_battle_commit_queue_failure_logged;
static int multiplayer_battle_pending_ko_message_mask;
static int multiplayer_battle_outgoing_ko_event_mask;
static uint32_t multiplayer_battle_outgoing_ko_turn_id;
static int multiplayer_battle_outgoing_ko_ack_ready_mask;
static int multiplayer_battle_outgoing_ko_ack_sent_mask;
static Uint64 multiplayer_battle_outgoing_ko_ack_retry_ms;
static int multiplayer_battle_waiting_peer_ko_mask;
static int multiplayer_battle_peer_ko_acknowledged_mask;
static uint32_t multiplayer_battle_waiting_peer_ko_turn_id;
static Uint64 multiplayer_battle_peer_ko_deadline_ms;
static int multiplayer_battle_dual_ko_order_logged;
static int multiplayer_battle_result_pending;
static int multiplayer_battle_winner_defender;
static int multiplayer_battle_waiting_result_logged;
static int multiplayer_battle_pending_outgoing_turn;
static int multiplayer_battle_outgoing_turn_defender;
static int multiplayer_battle_outgoing_turn_member;
static uint32_t multiplayer_battle_outgoing_turn_id;
static int multiplayer_battle_result_sent;
static Dw3MpBattleCommit multiplayer_battle_commit;
#if defined(_WIN32)
static int multiplayer_debug_kimeramon_active;
static int multiplayer_debug_kimeramon_battle_slot = -1;
static int multiplayer_debug_kimeramon_party_index = -1;
static int multiplayer_debug_kimeramon_name_id = -1;
static int multiplayer_debug_kimeramon_camera_species;
static RecordsDigimon multiplayer_debug_kimeramon_player_record;
#endif
#if defined(MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ENABLED)
static int multiplayer_debug_bk_imperialdramon_pm_active;
static int multiplayer_debug_bk_imperialdramon_pm_battle_slot = -1;
static int multiplayer_debug_bk_imperialdramon_pm_party_index = -1;
static int multiplayer_debug_bk_imperialdramon_pm_name_id = -1;
static int multiplayer_debug_bk_imperialdramon_pm_camera_species;
static RecordsDigimon multiplayer_debug_bk_imperialdramon_pm_player_record;
#endif
static int multiplayer_role_defender = 1;
static int multiplayer_role_known = 1;
static Uint64 multiplayer_retry_after_ms;
static uint32_t multiplayer_frame;
static uint32_t multiplayer_next_input_sequence = 1;
static uint32_t multiplayer_latest_input_sequence;
static s32 multiplayer_latest_input_direction;
#define MULTIPLAYER_INPUT_HISTORY_SIZE 64
#define MULTIPLAYER_TARGET_MAX_PREDICTION_LEAD_MS 120
#define MULTIPLAYER_TARGET_HISTORY_SIZE 8
#define MULTIPLAYER_TARGET_MAX_EXTRAPOLATION_MS 180
#define MULTIPLAYER_TARGET_STALE_MS 300
#define MULTIPLAYER_TARGET_SMOOTHING_RATE 720
#define MULTIPLAYER_TARGET_MAX_STEP 24
#define MULTIPLAYER_TRANSITION_LOADING_BOOST_TIMEOUT_MS 15000
#define MULTIPLAYER_RAIDER_VISUAL_LOW_LATENCY_MAX_OFFSET 16
#define MULTIPLAYER_RAIDER_VISUAL_MAX_OFFSET 64
#define MULTIPLAYER_RAIDER_VISUAL_BASE_LEAD 8
#define MULTIPLAYER_RAIDER_VISUAL_PIXELS_PER_PENDING_FRAME 2
#define MULTIPLAYER_RAIDER_VISUAL_LEAD_START_GAP 72
#define MULTIPLAYER_RAIDER_VISUAL_LEAD_END_GAP 24
#define MULTIPLAYER_RAIDER_VISUAL_INPUT_TAIL_MAX 4
#define MULTIPLAYER_RAIDER_VISUAL_SMOOTHING_RATE 360
static struct {
    uint32_t sequence;
    Uint64 sent_ms;
    s32 input_map;
    s32 direction;
    s32 predicted_map;
    int valid;
    int rtt_pending;
    int predicted_valid;
} multiplayer_input_history[MULTIPLAYER_INPUT_HISTORY_SIZE];
static uint32_t multiplayer_rtt_ms;
static int multiplayer_have_rtt;
static int multiplayer_rtt_logged;
static uint32_t multiplayer_last_input_sequence;
static int multiplayer_have_input_sequence;
static Uint64 multiplayer_last_authority_diag_ms;
static uint32_t multiplayer_last_prediction_sequence;
static s32 multiplayer_prediction_map = RAIDER_MAP_UNUSED;
/* TCP control and UDP movement can arrive in either order. Track their sequence numbers
 * per message type so a newer UDP pose cannot discard the initial TCP map state. */
static uint32_t multiplayer_last_remote_input_frame;
static uint32_t multiplayer_last_remote_state_frame;
static uint32_t multiplayer_last_remote_pose_frame;
static uint32_t multiplayer_last_remote_target_frame;
static int multiplayer_have_remote_input_frame;
static int multiplayer_have_remote_state_frame;
static int multiplayer_have_remote_pose_frame;
static int multiplayer_have_remote_target_frame;
static Dw3MpRaidPhase multiplayer_remote_phase = DW3_MP_PHASE_FIELD;
static Dw3MpPose multiplayer_remote_pose;
static int multiplayer_remote_pose_valid;
static int multiplayer_remote_spawn_sync_pending;
static Dw3MpPose multiplayer_remote_pose_history[MULTIPLAYER_TARGET_HISTORY_SIZE];
static int multiplayer_remote_pose_history_head;
static int multiplayer_remote_pose_history_count;
static Uint64 multiplayer_last_raider_prediction_diag_ms;
static Dw3MpPose multiplayer_remote_target_pose;
static Dw3MpPose multiplayer_remote_target_history[MULTIPLAYER_TARGET_HISTORY_SIZE];
static int multiplayer_remote_target_history_head;
static int multiplayer_remote_target_history_count;
static Uint64 multiplayer_remote_target_last_motion_ms;
static Uint64 multiplayer_remote_target_last_render_ms;
static uint32_t multiplayer_remote_target_render_fraction;
static s32 multiplayer_raider_visual_x;
static s32 multiplayer_raider_visual_y;
static s32 multiplayer_raider_visual_map = RAIDER_MAP_UNUSED;
static s32 multiplayer_raider_visual_render_cap = MULTIPLAYER_RAIDER_VISUAL_BASE_LEAD;
static int multiplayer_raider_visual_valid;
static Uint64 multiplayer_raider_visual_last_ms;
static uint32_t multiplayer_raider_visual_fraction;
static int multiplayer_remote_target_pose_valid;
static int multiplayer_remote_target_pose_logged;
static Uint64 multiplayer_last_target_diag_ms;
static s32 multiplayer_remote_rejoin_map = RAIDER_MAP_UNUSED;
static s32 multiplayer_remote_rejoin_requested_map = RAIDER_MAP_UNUSED;
static int multiplayer_remote_rejoin_pose_ready;
static int multiplayer_transition_loading_boost_active;
static Uint64 multiplayer_transition_loading_boost_started_ms;
static s32 multiplayer_raider_origin_map = RAIDER_MAP_UNUSED;
static s32 multiplayer_raider_origin_x;
static s32 multiplayer_raider_origin_y;
static s32 multiplayer_raider_origin_direction;
static int multiplayer_raider_origin_valid;
static int multiplayer_raider_origin_return_pending;
static int multiplayer_raider_origin_return_requested;
static int multiplayer_raider_return_as_defender;
static FieldstgActor *multiplayer_remote_target_actor;
static s32 multiplayer_remote_target_actor_map = RAIDER_MAP_UNUSED;
static struct {
    FieldstgActor *actor;
    s32 map;
    void (*control)();
    s32 speed;
    int active;
} multiplayer_local_raider_avatar;
static s32 multiplayer_last_state_map = RAIDER_MAP_UNUSED;
static Dw3MpRaidPhase multiplayer_last_state = DW3_MP_PHASE_INVALID;

static uint32_t multiplayer_target_prediction_lead_ms(void);

static void multiplayer_remote_pose_history_clear(void) {
    multiplayer_remote_pose_history_head = 0;
    multiplayer_remote_pose_history_count = 0;
}

static void multiplayer_remote_pose_history_push(const Dw3MpPose *pose) {
    int last;
    if (pose == NULL) return;
    if (multiplayer_remote_pose_history_count > 0) {
        last = (multiplayer_remote_pose_history_head + multiplayer_remote_pose_history_count - 1) %
               MULTIPLAYER_TARGET_HISTORY_SIZE;
        if (multiplayer_remote_pose_history[last].map != pose->map) {
            multiplayer_remote_pose_history_clear();
        }
    }
    if (multiplayer_remote_pose_history_count == MULTIPLAYER_TARGET_HISTORY_SIZE) {
        multiplayer_remote_pose_history_head = (multiplayer_remote_pose_history_head + 1) %
                                               MULTIPLAYER_TARGET_HISTORY_SIZE;
        multiplayer_remote_pose_history_count--;
    }
    last = (multiplayer_remote_pose_history_head + multiplayer_remote_pose_history_count) %
           MULTIPLAYER_TARGET_HISTORY_SIZE;
    multiplayer_remote_pose_history[last] = *pose;
    multiplayer_remote_pose_history_count++;
}

static int multiplayer_remote_pose_sample(s32 map, Uint64 now_ms, s32 *x, s32 *y) {
    const Dw3MpPose *newest = NULL, *velocity_origin = NULL;
    Uint64 render_ms = now_ms + multiplayer_target_prediction_lead_ms();
    Uint64 project_ms;
    int i;
    for (i = 0; i < multiplayer_remote_pose_history_count; i++) {
        int index = (multiplayer_remote_pose_history_head + i) % MULTIPLAYER_TARGET_HISTORY_SIZE;
        const Dw3MpPose *sample = &multiplayer_remote_pose_history[index];
        if (sample->map == map) newest = sample;
    }
    if (newest == NULL) return 0;
    *x = newest->x;
    *y = newest->y;
    if (now_ms - newest->received_ms > MULTIPLAYER_TARGET_STALE_MS ||
        render_ms <= newest->received_ms) return 1;
    project_ms = render_ms - newest->received_ms;
    if (project_ms > MULTIPLAYER_TARGET_MAX_EXTRAPOLATION_MS)
        project_ms = MULTIPLAYER_TARGET_MAX_EXTRAPOLATION_MS;
    for (i = multiplayer_remote_pose_history_count - 2; i >= 0; i--) {
        int index = (multiplayer_remote_pose_history_head + i) % MULTIPLAYER_TARGET_HISTORY_SIZE;
        const Dw3MpPose *sample = &multiplayer_remote_pose_history[index];
        if (sample->map != map || sample->received_ms >= newest->received_ms) continue;
        if (newest->received_ms - sample->received_ms > MULTIPLAYER_TARGET_STALE_MS) break;
        if (sample->x != newest->x || sample->y != newest->y) {
            velocity_origin = sample;
            break;
        }
    }
    if (velocity_origin != NULL) {
        Uint64 span = newest->received_ms - velocity_origin->received_ms;
        if (span > 0 && (!newest->has_actor_step || newest->actor_step == 2 || newest->actor_step == 3) &&
            (!newest->has_moving || newest->moving)) {
            s32 vx = (s32)(((int64_t)(newest->x - velocity_origin->x) * 1000) / (int64_t)span);
            s32 vy = (s32)(((int64_t)(newest->y - velocity_origin->y) * 1000) / (int64_t)span);
            if (vx > 250) vx = 250;
            if (vx < -250) vx = -250;
            if (vy > 250) vy = 250;
            if (vy < -250) vy = -250;
            *x += (s32)(((int64_t)vx * (int64_t)project_ms) / 1000);
            *y += (s32)(((int64_t)vy * (int64_t)project_ms) / 1000);
        }
    }
    if (*x < 0) *x = 0;
    if (*x > 32767) *x = 32767;
    if (*y < 0) *y = 0;
    if (*y > 32767) *y = 32767;
    return 1;
}

static void multiplayer_input_history_prediction_clear(void) {
    size_t i;
    for (i = 0; i < MULTIPLAYER_INPUT_HISTORY_SIZE; i++) {
        multiplayer_input_history[i].predicted_valid = 0;
        multiplayer_input_history[i].predicted_map = RAIDER_MAP_UNUSED;
    }
    multiplayer_last_prediction_sequence = 0;
    multiplayer_prediction_map = RAIDER_MAP_UNUSED;
}

static void multiplayer_input_history_clear(void) {
    memset(multiplayer_input_history, 0, sizeof(multiplayer_input_history));
    multiplayer_latest_input_direction = 0;
    multiplayer_rtt_ms = 0;
    multiplayer_have_rtt = 0;
    multiplayer_rtt_logged = 0;
    multiplayer_input_history_prediction_clear();
}

static void multiplayer_input_history_record(uint32_t sequence, Uint64 sent_ms, s32 map, s32 direction) {
    size_t index = sequence % MULTIPLAYER_INPUT_HISTORY_SIZE;
    multiplayer_input_history[index].sequence = sequence;
    multiplayer_input_history[index].sent_ms = sent_ms;
    multiplayer_input_history[index].input_map = map;
    multiplayer_input_history[index].direction = direction;
    multiplayer_input_history[index].predicted_map = RAIDER_MAP_UNUSED;
    multiplayer_input_history[index].predicted_valid = 0;
    multiplayer_input_history[index].rtt_pending = 1;
    multiplayer_input_history[index].valid = 1;
}

static uint32_t multiplayer_target_prediction_lead_ms(void) {
    uint32_t lead_ms;
    if (!multiplayer_have_rtt) return 0;
    lead_ms = multiplayer_rtt_ms / 2;
    if (lead_ms > MULTIPLAYER_TARGET_MAX_PREDICTION_LEAD_MS)
        lead_ms = MULTIPLAYER_TARGET_MAX_PREDICTION_LEAD_MS;
    return lead_ms;
}

static void multiplayer_input_history_ack(uint32_t sequence, Uint64 now_ms) {
    size_t index = sequence % MULTIPLAYER_INPUT_HISTORY_SIZE;
    Uint64 sample_ms;
    if (!multiplayer_input_history[index].valid ||
        multiplayer_input_history[index].sequence != sequence ||
        !multiplayer_input_history[index].rtt_pending) return;
    sample_ms = now_ms - multiplayer_input_history[index].sent_ms;
    multiplayer_input_history[index].rtt_pending = 0;
    if (sample_ms > 2000) return;
    if (!multiplayer_have_rtt) {
        multiplayer_rtt_ms = (uint32_t)sample_ms;
        multiplayer_have_rtt = 1;
    } else {
        multiplayer_rtt_ms = (multiplayer_rtt_ms * 7 + (uint32_t)sample_ms) / 8;
    }
    if (!multiplayer_rtt_logged) {
        port_log("multiplayer: measured input RTT %u ms; target prediction lead %u ms",
                 multiplayer_rtt_ms, multiplayer_target_prediction_lead_ms());
        multiplayer_rtt_logged = 1;
    }
}

static void multiplayer_remote_target_render_reset(void) {
    multiplayer_remote_target_last_render_ms = 0;
    multiplayer_remote_target_render_fraction = 0;
}

static void multiplayer_remote_target_history_clear(void) {
    multiplayer_remote_target_history_head = 0;
    multiplayer_remote_target_history_count = 0;
    multiplayer_remote_target_last_motion_ms = 0;
    multiplayer_remote_target_render_reset();
}

static void multiplayer_remote_target_history_push(const Dw3MpPose *pose) {
    int last;
    if (pose == NULL) return;
    if (multiplayer_remote_target_history_count > 0) {
        last = (multiplayer_remote_target_history_head + multiplayer_remote_target_history_count - 1) %
               MULTIPLAYER_TARGET_HISTORY_SIZE;
        if (multiplayer_remote_target_history[last].map != pose->map) {
            multiplayer_remote_target_history_clear();
        } else if (multiplayer_remote_target_history[last].x != pose->x ||
                   multiplayer_remote_target_history[last].y != pose->y) {
            multiplayer_remote_target_last_motion_ms = pose->received_ms;
        }
    }
    if (multiplayer_remote_target_history_count == 0)
        multiplayer_remote_target_last_motion_ms = pose->received_ms;
    if (multiplayer_remote_target_history_count == MULTIPLAYER_TARGET_HISTORY_SIZE) {
        multiplayer_remote_target_history_head = (multiplayer_remote_target_history_head + 1) %
                                                 MULTIPLAYER_TARGET_HISTORY_SIZE;
        multiplayer_remote_target_history_count--;
    }
    last = (multiplayer_remote_target_history_head + multiplayer_remote_target_history_count) %
           MULTIPLAYER_TARGET_HISTORY_SIZE;
    multiplayer_remote_target_history[last] = *pose;
    multiplayer_remote_target_history_count++;
}

static int multiplayer_remote_target_sample(s32 map, Uint64 now_ms, s32 *x, s32 *y) {
    const Dw3MpPose *newest = NULL, *velocity_origin = NULL;
    Uint64 render_ms = now_ms + multiplayer_target_prediction_lead_ms();
    Uint64 project_ms;
    int i;
    for (i = 0; i < multiplayer_remote_target_history_count; i++) {
        int index = (multiplayer_remote_target_history_head + i) % MULTIPLAYER_TARGET_HISTORY_SIZE;
        const Dw3MpPose *sample = &multiplayer_remote_target_history[index];
        if (sample->map == map) newest = sample;
    }
    if (newest == NULL) return 0;
    *x = newest->x;
    *y = newest->y;
    if (now_ms - newest->received_ms > MULTIPLAYER_TARGET_STALE_MS ||
        render_ms <= newest->received_ms) return 1;
    project_ms = render_ms - newest->received_ms;
    if (project_ms > MULTIPLAYER_TARGET_MAX_EXTRAPOLATION_MS)
        project_ms = MULTIPLAYER_TARGET_MAX_EXTRAPOLATION_MS;
    for (i = multiplayer_remote_target_history_count - 2; i >= 0; i--) {
        int index = (multiplayer_remote_target_history_head + i) % MULTIPLAYER_TARGET_HISTORY_SIZE;
        const Dw3MpPose *sample = &multiplayer_remote_target_history[index];
        if (sample->map != map || sample->received_ms >= newest->received_ms) continue;
        if (newest->received_ms - sample->received_ms > MULTIPLAYER_TARGET_STALE_MS) break;
        if (sample->x != newest->x || sample->y != newest->y) {
            velocity_origin = sample;
            break;
        }
    }
    if (velocity_origin != NULL) {
        Uint64 span = newest->received_ms - velocity_origin->received_ms;
        if (span > 0 && (!newest->has_actor_step || newest->actor_step == 2 || newest->actor_step == 3) &&
            (!newest->has_moving || newest->moving)) {
            s32 vx = (s32)(((int64_t)(newest->x - velocity_origin->x) * 1000) / (int64_t)span);
            s32 vy = (s32)(((int64_t)(newest->y - velocity_origin->y) * 1000) / (int64_t)span);
            if (vx > 250) vx = 250;
            if (vx < -250) vx = -250;
            if (vy > 250) vy = 250;
            if (vy < -250) vy = -250;
            *x += (s32)(((int64_t)vx * (int64_t)project_ms) / 1000);
            *y += (s32)(((int64_t)vy * (int64_t)project_ms) / 1000);
        }
    }
    return 1;
}

static int multiplayer_remote_target_is_moving(Uint64 now_ms) {
    if (!multiplayer_remote_target_pose_valid ||
        now_ms - multiplayer_remote_target_pose.received_ms > MULTIPLAYER_TARGET_STALE_MS) return 0;
    if (multiplayer_remote_target_pose.has_actor_step)
        return multiplayer_remote_target_pose.actor_step == 2 || multiplayer_remote_target_pose.actor_step == 3;
    if (multiplayer_remote_target_pose.has_moving) return multiplayer_remote_target_pose.moving != 0;
    return multiplayer_remote_target_last_motion_ms != 0 &&
           now_ms - multiplayer_remote_target_last_motion_ms <= 180;
}

static u32 raider_random_next(void) {
    raider_rng_state ^= raider_rng_state << 13;
    raider_rng_state ^= raider_rng_state >> 17;
    raider_rng_state ^= raider_rng_state << 5;
    return raider_rng_state;
}

FightstgEnemyRecord *def_raider_record(s32 id) {
    static FightstgEnemyRecord record;
    FightstgEnemyRecord *recs = (FightstgEnemyRecord *)cdload_module.files.get_file(0x1CF);
    RecordsDigimon *form;
    s32 i;

    if (!raider_battle_flag || recs == NULL ||
        (form = def_form_record(id)) == NULL) {
        return NULL;
    }
    for (i = 0; recs[i].id != 0; i++) {
        if (recs[i].id == 382) {
            record = recs[i];
            record.id = (s16)id;
            record.name = form->name_id;
            record.type = form->type;
            record.item = 0;
            return &record;
        }
    }
    return NULL;
}

s32 def_raider_camera_model(s32 id) {
    return id == 381 && raider_battle_flag ? 382 : id;
}

static MessageWindow *ai_raider_notice;
static s32 ai_raider_notice_ticks;
static MessageWindow *player_raider_notice;
static s32 player_raider_notice_ticks;
static int player_raider_notice_blue;
static int player_raider_notice_connecting;
static int player_raider_notice_join_prompt;
static int player_raider_role_notice_active;
static char player_raider_invite_label[64];
static int raider_rush_float_in_progress;
static s16 raider_pool[RAIDER_POOL_SIZE];
static s32 raider_pool_count;

/* Galacticmon is a scripted finale opponent, not a valid random Raider form.
 * Keep all three records out of the pool, including when one is in the party. */
static int raider_is_galacticmon(s32 id) {
    return id == 442 || id == 466 || id == 467;
}

/* A compact dark-focused encounter pool. 381 is the dark Imperialdramon Paladin
 * reskin; its battle record is synthesized from 382 by def_raider_record(). */
static const s16 raider_dark_roster[] = {
    381, 382, 383, 444, 312, 37, 223, 217,
    170, 244, 302, 365, 236, 247,
};

static void raider_pool_add(s32 id) {
    s32 i;
    if (id <= 0 || raider_is_galacticmon(id)) return;
    for (i = 0; i < raider_pool_count; i++) {
        if (raider_pool[i] == id) return;
    }
    if (raider_pool_count < RAIDER_POOL_SIZE) {
        raider_pool[raider_pool_count++] = (s16)id;
    }
}

static void raider_pool_build(void) {
    FightstgEnemyRecord *recs = (FightstgEnemyRecord *)cdload_module.files.get_file(0x1CF);
    s32 i, j;

    raider_pool_count = 0;
    /* Keep the pool deliberately dark-focused instead of allowing every enemy record.
     * 381 uses 382's battle record through def_raider_record(). */
    for (i = 0; i < (s32)(sizeof(raider_dark_roster) / sizeof(raider_dark_roster[0])); i++) {
        s32 id = raider_dark_roster[i];
        int available = 0;
        if (recs != NULL) {
            for (j = 0; recs[j].id != 0; j++) {
                if (recs[j].id == (id == 381 ? 382 : id)) {
                    available = 1;
                    break;
                }
            }
        }
        if (available) raider_pool_add(id);
    }
    port_log("raider: built dark roster %d entries (Armageddemon, Diaboromon, Black forms, Ghoulmon; Mummymon excluded)",
             raider_pool_count);
}

/* Pick uniformly from unused roster entries so every Red Ghost species has the same chance. */
static s32 raider_pick_random(const s16 *rolled, s32 rolled_count) {
    s32 i, j, available = 0, pick;
    for (i = 0; i < raider_pool_count; i++) {
        int used = 0;
        for (j = 0; j < rolled_count; j++) {
            if (rolled[j] == raider_pool[i]) { used = 1; break; }
        }
        if (!used) available++;
    }
    if (available <= 0) return 0;
    pick = (s32)(raider_random_next() % (u32)available);
    for (i = 0; i < raider_pool_count; i++) {
        int used = 0;
        for (j = 0; j < rolled_count; j++) {
            if (rolled[j] == raider_pool[i]) { used = 1; break; }
        }
        if (used) continue;
        if (pick-- == 0) return i;
    }
    return 0;
}

static void raider_indicator_draw_box(MessageWindow *notice, int blue, s32 x, s32 y, s32 w, s32 h) {
    GfxLayer *layer = gfx_module.funcs.get_layer(0x1004);
    POLY_F4 *p;
    u8 panel_r = blue ? 8 : 72;
    u8 panel_g = blue ? 20 : 8;
    u8 panel_b = blue ? 72 : 16;
    u8 edge_r = blue ? 64 : 255;
    u8 edge_g = blue ? 160 : 48;
    u8 edge_b = blue ? 255 : 56;
    if (notice == NULL || layer == NULL) return;
    if (notice == player_raider_notice &&
        (player_raider_notice_join_prompt || player_raider_role_notice_active))
        y = 198;
    /* Role-specific panel; invitations sit along the lower edge of the 320x240 game view. */
    p = gfx_module.funcs.get_packet();
    setPolyF4(p); setSemiTrans(p, 1); setRGB0(p, panel_r, panel_g, panel_b);
    setXY4(p, x, y, x+w, y, x, y+h, x+w, y+h);
    addPrim(layer->get_ot_entry(layer, 1), p); p++;
    setPolyF4(p); setRGB0(p, edge_r, edge_g, edge_b);
    setXY4(p, x, y, x+w, y, x, y+2, x+w, y+2);
    addPrim(layer->get_ot_entry(layer, 1), p); p++;
    setPolyF4(p); setRGB0(p, edge_r, edge_g, edge_b);
    setXY4(p, x, y+h-2, x+w, y+h-2, x, y+h, x+w, y+h);
    addPrim(layer->get_ot_entry(layer, 1), p); p++;
    setPolyF4(p); setRGB0(p, edge_r, edge_g, edge_b);
    setXY4(p, x, y, x+2, y, x, y+h, x+2, y+h);
    addPrim(layer->get_ot_entry(layer, 1), p); p++;
    setPolyF4(p); setRGB0(p, edge_r, edge_g, edge_b);
    setXY4(p, x+w-2, y, x+w, y, x+w-2, y+h, x+w, y+h);
    addPrim(layer->get_ot_entry(layer, 1), p); p++;
    gfx_module.funcs.set_packet(p);
}

static void raider_indicator_draw(MessageWindow *notice, int blue) {
    const s32 w = 256, h = 36;
    s32 x = (320 - w) / 2;
    s32 y = (240 - h) / 2;
    if (notice == player_raider_notice &&
        (player_raider_notice_join_prompt || player_raider_role_notice_active))
        y = 198;
    raider_indicator_draw_box(notice, blue, x, y, w, h);
}

static void raider_ascii_to_glyph(const char *s, u8 *out, s32 cap) {
    s32 n = 0;
    while (*s != '\0' && n + 3 < cap) {
        u8 c = (u8)*s++;
        if (c == ' ') { out[n++] = 1; out[n++] = 1; }
        else if (c >= '0' && c <= '9') out[n++] = (u8)(4 + c - '0');
        else if (c >= 'A' && c <= 'Z') out[n++] = (u8)(0x0E + c - 'A');
        else if (c >= 'a' && c <= 'z') out[n++] = (u8)(0x28 + c - 'a');
        else if (c == '!') { out[n++] = 1; out[n++] = 0x08; }
        else if (c == ':') { out[n++] = 1; out[n++] = 0x07; }
        else if (c == '-') { out[n++] = 1; out[n++] = 0x0D; }
    }
    out[n] = 0;
}

static void raider_notice_open_variant(MessageWindow **notice, s32 *ticks, const char *label, int blue) {
    static u8 red_text[64];
    static u8 blue_text[64];
    u8 *text = blue ? blue_text : red_text;
    raider_ascii_to_glyph(label, text, 64);
    *notice = message_create_window(0x1004, 1, 0xA0, 0x22);
    if (*notice != NULL) {
        (*notice)->set_ot_depth(*notice, 0);
        (*notice)->set_text(*notice, text, -1);
        /* `set_center` controls the transform pivot; measure the glyph run and move its right
         * anchor so the actual text, rather than the pivot, is centered in the panel. */
        (*notice)->measure(*notice, 1);
        (*notice)->set_pos(*notice, (s16)(160 + (*notice)->measured_width / 2), 120);
        (*notice)->set_palette(*notice, 1);
        (*notice)->set_center(*notice, 0, 0);
        (*notice)->set_semi_trans(*notice, 1);
        *ticks = records_60hz ? 240 : 200;
        if (notice == &player_raider_notice) player_raider_notice_blue = blue;
    }
}

static void raider_notice_open_bottom(MessageWindow **notice, s32 *ticks, const char *label) {
    static u8 text[64];
    raider_ascii_to_glyph(label, text, sizeof(text));
    *notice = message_create_window(0x1004, 1, 0x130, 0x22);
    if (*notice == NULL) return;
    (*notice)->set_ot_depth(*notice, 0);
    (*notice)->set_text(*notice, text, -1);
    (*notice)->measure(*notice, 1);
    (*notice)->set_pos(*notice, (s16)(160 + (*notice)->measured_width / 2), 220);
    (*notice)->set_palette(*notice, 1);
    (*notice)->set_center(*notice, 0, 0);
    (*notice)->set_semi_trans(*notice, 1);
    *ticks = 0; /* The Raider invitation stays until accepted or the match disconnects. */
}

static void raider_notice_open(MessageWindow **notice, s32 *ticks) {
    raider_notice_open_variant(notice, ticks, "RED GHOST APPROACH", 0);
}

/* Field message windows live in a map heap. Their static Raider handles can outlive that heap
 * when a battle or teleport replaces it, including a transition back to the same map ID. Check
 * the allocator block and expected update callback before calling heap run/stop dispatch. */
static int raider_message_window_is_live(const MessageWindow *notice) {
    if (notice == NULL) return 0;
#ifdef PC_PORT
    return object_is_live(&notice->base) &&
        notice->base.update == (void (*)())message_window_update;
#else
    return 1;
#endif
}

static void raider_notice_stop(MessageWindow **notice) {
    MessageWindow *window;
    if (notice == NULL || *notice == NULL) return;
    window = *notice;
    *notice = NULL;
    if (!raider_message_window_is_live(window)) {
        port_log("raider: discarded stale message-window handle before stop");
        return;
    }
    heap_objects.stop((Object *)window);
}

static MessageWindow *raider_notice_run(MessageWindow **notice) {
    if (notice == NULL || *notice == NULL) return NULL;
    if (!raider_message_window_is_live(*notice)) {
        *notice = NULL;
        port_log("raider: discarded stale message-window handle before update");
        return NULL;
    }
    *notice = (MessageWindow *)heap_objects.try_run((Object *)*notice);
    if (*notice != NULL && !raider_message_window_is_live(*notice)) {
        *notice = NULL;
        port_log("raider: discarded invalid message-window handle after update");
    }
    return *notice;
}

static void multiplayer_battle_wait_notice_open(void) {
    static u8 text[64];
    raider_ascii_to_glyph("PLEASE WAIT", text, sizeof(text));
    multiplayer_battle_wait_notice = message_create_window(0x1004, 1, 0xA0, 0x22);
    if (multiplayer_battle_wait_notice == NULL) return;
    multiplayer_battle_wait_notice->set_ot_depth(multiplayer_battle_wait_notice, 0);
    multiplayer_battle_wait_notice->set_text(multiplayer_battle_wait_notice, text, -1);
    multiplayer_battle_wait_notice->measure(multiplayer_battle_wait_notice, 1);
    multiplayer_battle_wait_notice->set_palette(multiplayer_battle_wait_notice, 1);
    multiplayer_battle_wait_notice->set_center(multiplayer_battle_wait_notice, 0, 0);
    multiplayer_battle_wait_notice->set_semi_trans(multiplayer_battle_wait_notice, 1);
}

static void multiplayer_battle_wait_notice_draw(void) {
    GfxLayer *layer;
    GfxRect view;
    s32 margin = 12;
    s32 panel_height = 34;
    s32 panel_width;
    s32 x;
    s32 y;
    if (!raider_message_window_is_live(multiplayer_battle_wait_notice)) return;
    layer = gfx_module.funcs.get_layer(0x1004);
    if (layer == NULL) return;
    /* gfx_get_view_rect expands its result for PC widescreen field culling. This HUD is drawn
     * inside the battle layer, so anchor it to that layer's actual clip instead. */
    view.x = layer->env.clip.x - layer->draw_x + (layer->scroll_x >> 8);
    view.y = layer->env.clip.y - layer->draw_y + (layer->scroll_y >> 8);
    view.w = layer->env.clip.w;
    view.h = layer->env.clip.h;
    if (view.w <= 0 || view.h <= 0) return;
    if (panel_height > view.h - 2 * margin) panel_height = view.h - 2 * margin;
    panel_width = multiplayer_battle_wait_notice->measured_width + 24;
    if (panel_width > view.w - 2 * margin) panel_width = view.w - 2 * margin;
    if (panel_width <= 0 || panel_height <= 0) return;
    x = view.x + view.w - margin - panel_width;
    y = view.y + view.h - margin - panel_height;
    multiplayer_battle_wait_notice->set_pos(multiplayer_battle_wait_notice,
        (s16)(x + panel_width - 12), (s16)(y + panel_height / 2));
    raider_indicator_draw_box(multiplayer_battle_wait_notice, 1, x, y, panel_width, panel_height);
}

static void multiplayer_battle_turn_timer_notice_update(void) {
    GfxLayer *layer;
    GfxRect view;
    char ascii_text[8];
    u8 text[8];
    int seconds;
    int panel_width;
    int panel_height = 25;
    int x;
    int y;
    Uint64 now_ms;

    if (!multiplayer_battle_engine_active || !multiplayer_battle_active ||
        multiplayer_battle_suspended || !multiplayer_battle_turn_timer_active) {
        if (multiplayer_battle_turn_timer_notice != NULL)
            raider_notice_stop(&multiplayer_battle_turn_timer_notice);
        multiplayer_battle_turn_timer_last_displayed = -1;
        return;
    }
    now_ms = SDL_GetTicks();
    seconds = multiplayer_battle_turn_timer_deadline_ms > now_ms
        ? (int)((multiplayer_battle_turn_timer_deadline_ms - now_ms + 999) / 1000) : 0;
    if (seconds > 30) seconds = 30;
    if (seconds != multiplayer_battle_turn_timer_last_displayed || multiplayer_battle_turn_timer_notice == NULL) {
        snprintf(ascii_text, sizeof(ascii_text), "%02d", seconds);
        raider_ascii_to_glyph(ascii_text, text, sizeof(text));
        if (multiplayer_battle_turn_timer_notice == NULL) {
            multiplayer_battle_turn_timer_notice = message_create_window(0x1004, 1, 0xA0, 0x22);
            if (multiplayer_battle_turn_timer_notice == NULL) return;
            multiplayer_battle_turn_timer_notice->set_ot_depth(multiplayer_battle_turn_timer_notice, 0);
            multiplayer_battle_turn_timer_notice->set_palette(multiplayer_battle_turn_timer_notice, 1);
            multiplayer_battle_turn_timer_notice->set_center(multiplayer_battle_turn_timer_notice, 0, 0);
            multiplayer_battle_turn_timer_notice->set_semi_trans(multiplayer_battle_turn_timer_notice, 1);
        }
        multiplayer_battle_turn_timer_notice->set_text(multiplayer_battle_turn_timer_notice, text, -1);
        multiplayer_battle_turn_timer_notice->measure(multiplayer_battle_turn_timer_notice, 1);
        multiplayer_battle_turn_timer_last_displayed = seconds;
    }
    if (!raider_message_window_is_live(multiplayer_battle_turn_timer_notice)) return;
    layer = gfx_module.funcs.get_layer(0x1004);
    if (layer == NULL) return;
    view.x = layer->env.clip.x - layer->draw_x + (layer->scroll_x >> 8);
    view.y = layer->env.clip.y - layer->draw_y + (layer->scroll_y >> 8);
    view.w = layer->env.clip.w;
    view.h = layer->env.clip.h;
    if (view.w <= 0 || view.h < panel_height) return;
    panel_width = multiplayer_battle_turn_timer_notice->measured_width + 16;
    if (panel_width > view.w - 8) panel_width = view.w - 8;
    if (panel_width <= 0) return;
    x = view.x + (view.w - panel_width) / 2;
    /* Keep the timer centered below the two top health bars. */
    y = view.y + (view.h / 4);
    if (y + panel_height > view.y + view.h - 4) y = view.y + view.h - panel_height - 4;
    multiplayer_battle_turn_timer_notice->set_pos(multiplayer_battle_turn_timer_notice,
        (s16)(x + (panel_width + multiplayer_battle_turn_timer_notice->measured_width) / 2),
        (s16)(y + panel_height / 2));
    raider_indicator_draw_box(multiplayer_battle_turn_timer_notice, 1, x, y, panel_width, panel_height);
    raider_notice_run(&multiplayer_battle_turn_timer_notice);
}

static int multiplayer_battle_waiting_for_authoritative_turn(void) {
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active) return 0;
    if (multiplayer_battle_suspended || multiplayer_battle_waiting_commit ||
        multiplayer_battle_waiting_for_next_turn || multiplayer_battle_waiting_for_commit_ack ||
        multiplayer_battle_pending_commit_ack || multiplayer_battle_pending_outgoing_turn ||
        multiplayer_battle_pending_turn || multiplayer_battle_local_command_sent ||
        multiplayer_battle_turn_id == 0)
        return 1;
    return multiplayer_battle_turn_owner_defender != multiplayer_role_defender;
}

/* The active turn owner is authoritative for that action: it shows and commits
 * its local result. The other client holds its bars until that snapshot is
 * applied; the receiver ACK still gates the next event and turn. */
int def_multiplayer_battle_hold_hp_display(void) {
    return multiplayer_battle_engine_active && multiplayer_battle_active &&
        multiplayer_battle_hold_hp_display &&
        multiplayer_battle_turn_owner_defender != multiplayer_role_defender;
}

int def_multiplayer_battle_consume_hp_bar_sync(void) {
    int pending = multiplayer_battle_hp_bar_sync_pending;
    int force_snap = multiplayer_battle_hp_bar_force_snap_pending;
    multiplayer_battle_hp_bar_sync_pending = 0;
    multiplayer_battle_hp_bar_force_snap_pending = 0;
    return force_snap ? 2 : pending;
}

void def_multiplayer_battle_hp_bars_updated(int member0, int hp0, int moving0,
                                            int member1, int hp1, int moving1) {
    int screen_member[2] = {member0, member1};
    int screen_hp[2] = {hp0, hp1};
    int screen_moving[2] = {moving0, moving1};
    unsigned int confirmed_mask = 0;
    int role;
    if (!multiplayer_battle_pending_commit_ack || multiplayer_battle_commit_hp_bar_applied) return;
    /* Read the active commit here, on the same frame that the HUD reports its
     * bars. A cached token in FightstgHud can lag behind a replacement HUD or
     * an ACK retry and leave both clients waiting forever. */
    multiplayer_battle_hp_bar_confirmed_commit_id = multiplayer_battle_pending_commit_ack_id;
    multiplayer_battle_hp_bar_callback_count++;
    for (role = 0; role < 2; role++) {
        int screen_side = multiplayer_role_defender ? role : 1 - role;
        multiplayer_battle_hp_bar_actual_member[screen_side] = screen_member[screen_side];
        multiplayer_battle_hp_bar_actual_hp[screen_side] = screen_hp[screen_side];
        multiplayer_battle_hp_bar_actual_moving[screen_side] = screen_moving[screen_side];
        if (screen_member[screen_side] == multiplayer_battle_last_applied_commit.current[role] &&
            screen_hp[screen_side] == multiplayer_battle_last_applied_commit.remaining_hp[role] &&
            !screen_moving[screen_side])
            confirmed_mask |= 1u << role;
    }
    multiplayer_battle_hp_bar_confirmed_mask = confirmed_mask;
    if (confirmed_mask != 0x3u) return;
    multiplayer_battle_commit_hp_bar_applied = 1;
    multiplayer_battle_commit_hp_bar_deadline_ms = 0;
    port_log("multiplayer: HUD confirmed both authoritative HP bars for commitId=%u before commit ACK turn=%u remainingHp(defender)=%d remainingHp(raider)=%d",
             multiplayer_battle_pending_commit_ack_id, multiplayer_battle_pending_commit_ack_turn_id,
             multiplayer_battle_last_applied_commit.remaining_hp[0],
             multiplayer_battle_last_applied_commit.remaining_hp[1]);
}

/* A knockout on either side must be allowed to finish its message, forced
 * replacement, or battle-end flow. In particular, the winner's local view of the
 * opponent's final KO still needs input to advance the KO message before it can
 * publish the result. */
static int multiplayer_battle_ko_resolution_active(void) {
    int side;

    if (!multiplayer_battle_engine_active || !multiplayer_battle_active) return 0;
    for (side = 0; side < 2; side++) {
        int member_index = fightstg_battle.state.current[side];
        int event_side = side << 4;
        if (member_index < 0 || member_index >= DW3_MP_BATTLE_PARTY_MAX ||
            fightstg_battle.state.members[side][member_index].hp > 0) continue;
        if (fightstg_events.taken < 0 || fightstg_events.taken >= 99) continue;
        /* Only hide PLEASE WAIT while the KO message itself is on screen.
         * A queued KO can be blocked behind a peer commit or forced switch;
         * treating that as active hides both the wait banner and command UI. */
        if (fightstg_events.taken_type == 0x14 &&
            fightstg_events.events[fightstg_events.taken].args[0] == event_side &&
            fightstg_events.events[fightstg_events.taken].args[1] == member_index) {
            /* remove_member clears type but preserves args while the KO handler runs. */
            return 1;
        }
    }
    return 0;
}

static int multiplayer_battle_terminal_result_ready(void) {
    return multiplayer_battle_engine_active && multiplayer_battle_active &&
        multiplayer_battle_result_pending &&
        (!multiplayer_role_defender || multiplayer_battle_result_sent);
}

static int multiplayer_battle_local_waiting_for_turn(void) {
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active) return 0;
    if (multiplayer_battle_suspended) return 1;
    /* A final result ends turn ownership. Release controller input so both sides can
     * dismiss the result/KO flow and reach their role-specific map transition. */
    if (multiplayer_battle_terminal_result_ready()) return 0;
    if (multiplayer_battle_waiting_result_logged) return 1;
    /* A knocked-out local member must be able to choose its required replacement even
     * when the opponent owned the action that caused the knockout. */
    if (multiplayer_battle_local_forced_switch_open) return 0;
    if (multiplayer_battle_waiting_for_forced_switch || multiplayer_battle_pending_forced_switch ||
        multiplayer_battle_waiting_for_forced_switch_commit) return 1;
    if (multiplayer_battle_ko_resolution_active()) return 0;
    return multiplayer_battle_waiting_for_authoritative_turn();
}

/* Input remains locked throughout a local action's animation/commit, but its owner should see the action play without
 * a duplicate wait banner. The other client keeps PLEASE WAIT until ownership actually transfers back. */
static int multiplayer_battle_should_show_wait_notice(void) {
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active) return 0;
    if (multiplayer_battle_suspended) return 1;
    if (multiplayer_battle_terminal_result_ready()) return 0;
    if (multiplayer_battle_waiting_result_logged) return 1;
    if (multiplayer_battle_local_forced_switch_open) return 0;
    if (multiplayer_battle_waiting_for_forced_switch || multiplayer_battle_pending_forced_switch ||
        multiplayer_battle_waiting_for_forced_switch_commit) return 1;
    if (multiplayer_battle_ko_resolution_active()) return 0;
    if (multiplayer_battle_turn_id == 0) return 1;
    if (multiplayer_battle_turn_owner_defender != multiplayer_role_defender) return 1;
    /* Hide PLEASE WAIT while the active player's animation is playing. Once that action
     * reaches the event boundary, show it during the commit/ACK barrier instead of leaving
     * the active client's command area blank while the peer catches up. */
    return multiplayer_battle_waiting_commit || multiplayer_battle_waiting_for_commit_ack ||
        multiplayer_battle_pending_commit_ack;
}

int def_multiplayer_battle_waiting_for_turn(void) {
    return multiplayer_battle_local_waiting_for_turn();
}

int def_multiplayer_battle_waiting_for_authoritative_turn(void) {
    return multiplayer_battle_waiting_for_authoritative_turn();
}

static void multiplayer_battle_wait_notice_update(void) {
    int input_locked;
    int show_wait;
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active) return;
    input_locked = multiplayer_battle_local_waiting_for_turn();
    show_wait = multiplayer_battle_should_show_wait_notice();
    multiplayer_battle_input_lock(input_locked);
    if (multiplayer_battle_wait_notice_state != show_wait) {
        port_log("multiplayer: PLEASE WAIT %s role=%s owner=%s turn=%u input_locked=%d suspended=%d",
                 show_wait ? "shown" : "hidden", multiplayer_role_defender ? "defender" : "raider",
                 multiplayer_battle_turn_owner_defender ? "defender" : "raider",
                 multiplayer_battle_turn_id, input_locked, multiplayer_battle_suspended);
        multiplayer_battle_wait_notice_state = show_wait;
    }
    if (!show_wait) {
        if (multiplayer_battle_wait_notice != NULL) {
            raider_notice_stop(&multiplayer_battle_wait_notice);
        }
        return;
    }
    if (multiplayer_battle_wait_notice == NULL) multiplayer_battle_wait_notice_open();
    if (multiplayer_battle_wait_notice != NULL) {
        multiplayer_battle_wait_notice_draw();
        raider_notice_run(&multiplayer_battle_wait_notice);
    }
}

typedef struct RaiderState {
    FieldstgPlacedActor placed;
    FieldstgActor *actor;
    FieldstgActor *target;
    s32 map;
    s32 age_ticks;
    s32 interval_ticks;
    s32 chase_delay_ticks;
    s32 path_refresh_ticks;
    s32 waypoint_x;
    s32 waypoint_y;
    s32 waypoint_valid;
    s32 waypoint_target_x;
    s32 waypoint_target_y;
    s32 waypoint_stuck_ticks;
    s32 waypoint_last_x;
    s32 waypoint_last_y;
    s32 waypoint_last_distance;
    s32 waypoint_axis;
    s32 active;
    s32 spawned_once;
    s32 map_rejoin_pending;
    s32 inn_suppressed;
    s32 battle_paused;
} RaiderState;

/* The network-controlled Red Ghost is deliberately a separate field actor/state. The local AI Raider may be active
 * at the same time, so its cooldown, pointers, and battle/transition state must never be reused here. */
typedef struct PlayerRaiderState {
    FieldstgPlacedActor placed;
    FieldstgActor *actor;
    FieldstgActor *target;
    s32 map;
    s32 age_ticks;
    s32 chase_delay_ticks;
    s32 active;
    s32 map_rejoin_pending;
    s32 inn_suppressed;
    s32 battle_paused;
} PlayerRaiderState;

static RaiderState raider = { .map = RAIDER_MAP_UNUSED };
static PlayerRaiderState player_raider = { .map = RAIDER_MAP_UNUSED };
static void player_raider_remove_actor(void);
static void player_raider_disarm_for_contact_battle(void);
static void player_raider_end_session(s32 map);
static void raider_suppress_for_player_raider(s32 map);
static void multiplayer_field_disconnect_cleanup(const char *reason);
static void multiplayer_forget_field_proxy_after_battle_disconnect(void);
static void multiplayer_battle_sync_remote_model(void);
static void multiplayer_role_notice_show(s32 map);
static s32 raider_state_probe_count;
static s32 raider_run_probe_count;
static s32 raider_path_probe_count;
static s32 raider_collision_probe_count;

static void multiplayer_transition_loading_boost_set(int enabled) {
    int value = enabled != 0;
    if (!value) {
        if (!multiplayer_transition_loading_boost_active) return;
        multiplayer_transition_loading_boost_active = 0;
        multiplayer_transition_loading_boost_started_ms = 0;
        port_multiplayer_loading_boost(0);
        port_log("multiplayer: transition loading boost ended");
        return;
    }
    if (multiplayer_transition_loading_boost_active || !multiplayer_matched) return;
    multiplayer_transition_loading_boost_active = 1;
    multiplayer_transition_loading_boost_started_ms = SDL_GetTicks();
    port_multiplayer_loading_boost(1);
    port_log("multiplayer: transition loading boost started (4x CD reads)");
}

static void multiplayer_transition_loading_boost_update(void) {
    if (!multiplayer_transition_loading_boost_active ||
        SDL_GetTicks() - multiplayer_transition_loading_boost_started_ms <
            MULTIPLAYER_TRANSITION_LOADING_BOOST_TIMEOUT_MS) return;
    port_log("multiplayer: transition loading boost timed out");
    multiplayer_transition_loading_boost_set(0);
}

static s32 multiplayer_battle_no_input(s32 port) {
    (void)port;
    return 0;
}

static void multiplayer_battle_input_lock(int enabled) {
    if (enabled) {
        if (multiplayer_battle_input_locked) return;
        multiplayer_saved_get_pressed = pad_state.get_pressed;
        multiplayer_saved_get_held = pad_state.get_held;
        multiplayer_saved_get_repeat = pad_state.get_repeat;
        pad_state.get_pressed = multiplayer_battle_no_input;
        pad_state.get_held = multiplayer_battle_no_input;
        pad_state.get_repeat = multiplayer_battle_no_input;
        multiplayer_battle_input_locked = 1;
#ifdef PC_PORT
        port_bm_clear();
#endif
        return;
    }
    if (!multiplayer_battle_input_locked) return;
    pad_state.get_pressed = multiplayer_saved_get_pressed;
    pad_state.get_held = multiplayer_saved_get_held;
    pad_state.get_repeat = multiplayer_saved_get_repeat;
    multiplayer_saved_get_pressed = NULL;
    multiplayer_saved_get_held = NULL;
    multiplayer_saved_get_repeat = NULL;
    multiplayer_battle_input_locked = 0;
}

static void multiplayer_pause_hotkey_lock(int locked) {
    int value = locked != 0;
    if (value) {
        if (multiplayer_pause_hotkey_locked) return;
        multiplayer_saved_pause_action = port_action_pause;
        port_action_pause = -1;
        multiplayer_pause_hotkey_locked = 1;
        port_log("multiplayer: pause hotkey disabled for matched session");
        return;
    }
    if (!multiplayer_pause_hotkey_locked) return;
    port_action_pause = multiplayer_saved_pause_action;
    multiplayer_saved_pause_action = -1;
    multiplayer_pause_hotkey_locked = 0;
    port_log("multiplayer: pause hotkey restored after matched session");
}

static void multiplayer_battle_handshake_reset(void) {
    multiplayer_battle_setup = 0;
    multiplayer_battle_handshake_complete = 0;
    multiplayer_battle_offer_sent = 0;
    multiplayer_battle_offer_received = 0;
    multiplayer_battle_local_roster_sent = 0;
    multiplayer_battle_remote_roster_received = 0;
    multiplayer_battle_local_ready_sent = 0;
    multiplayer_battle_peer_ready_received = 0;
    multiplayer_battle_send_sequence = 0;
    multiplayer_battle_receive_sequence = 0;
    multiplayer_battle_roster_capture_failed_logged = 0;
    multiplayer_battle_send_failure_logged = 0;
    multiplayer_battle_setup_deadline_ms = 0;
    multiplayer_battle_setup_started_ms = 0;
    multiplayer_battle_id = 0;
    multiplayer_battle_sequence = 0;
    multiplayer_battle_contact_map = RAIDER_MAP_UNUSED;
    multiplayer_battle_turn_id = 0;
    multiplayer_battle_wait_notice_state = -1;
    if (multiplayer_battle_turn_timer_notice != NULL)
        raider_notice_stop(&multiplayer_battle_turn_timer_notice);
    multiplayer_battle_turn_timer_active = 0;
    multiplayer_battle_turn_timer_last_displayed = -1;
    multiplayer_battle_turn_timer_deadline_ms = 0;
    multiplayer_battle_turn_timeout_pending = 0;
    multiplayer_battle_turn_timeout_owner_defender = 0;
    multiplayer_battle_turn_timeout_id = 0;
    multiplayer_battle_timeout_waiting_next_turn = 0;
    multiplayer_battle_last_turn_sequence = 0;
    multiplayer_battle_pending_turn_member = 0;
    multiplayer_battle_pending_turn = 0;
    multiplayer_battle_pending_command = 0;
    multiplayer_battle_pending_command_arg = 0;
    multiplayer_battle_pending_command_arg2 = 0;
    multiplayer_battle_pending_command_team_tech = 0;
    multiplayer_battle_local_forced_switch_open = 0;
    multiplayer_battle_forced_switch_sent = 0;
    multiplayer_battle_waiting_for_forced_switch = 0;
    multiplayer_battle_pending_forced_switch = 0;
    multiplayer_battle_pending_forced_switch_from = 0;
    multiplayer_battle_pending_forced_switch_member = 0;
    multiplayer_battle_pending_forced_switch_species = 0;
    multiplayer_battle_waiting_for_forced_switch_commit = 0;
    multiplayer_battle_pending_turn_defender = 0;
    multiplayer_battle_turn_owner_defender = 0;
    multiplayer_battle_local_command_sent = 0;
    multiplayer_battle_turn_dirty = 0;
    multiplayer_battle_hold_hp_display = 0;
    multiplayer_battle_hp_bar_sync_pending = 0;
    multiplayer_battle_hp_bar_force_snap_pending = 0;
    multiplayer_battle_commit_publish_started = 0;
    multiplayer_battle_commit_hp_bar_applied = 0;
    multiplayer_battle_commit_hp_bar_deadline_ms = 0;
    multiplayer_battle_defender_override_commit = 0;
    multiplayer_battle_passive_waiting_commit = 0;
    memset(multiplayer_battle_passive_completed, 0, sizeof(multiplayer_battle_passive_completed));
    multiplayer_battle_outgoing_passive_type = 0;
    multiplayer_battle_outgoing_passive_role = 0;
    multiplayer_battle_outgoing_passive_member = 0;
    multiplayer_battle_outgoing_passive_context = 0;
    multiplayer_battle_outgoing_passive_serial = 0;
    multiplayer_battle_outgoing_passive_amount = 0;
    multiplayer_battle_pending_commit = 0;
    multiplayer_battle_waiting_commit = 0;
    multiplayer_battle_waiting_for_next_turn = 0;
    multiplayer_battle_waiting_for_commit_ack = 0;
    multiplayer_battle_commit_ack_received = 0;
    multiplayer_battle_commit_ack_turn_id = 0;
    multiplayer_battle_commit_id_counter = 0;
    multiplayer_battle_waiting_commit_id = 0;
    multiplayer_battle_pending_commit_ack_id = 0;
    multiplayer_battle_ko_completed_turn_id = 0;
    multiplayer_battle_ko_completed_member_mask = 0;
    multiplayer_battle_ko_enqueue_wait_mask = 0;
    multiplayer_battle_last_commit_ack_turn_id = 0;
    memset(&multiplayer_battle_last_applied_commit, 0, sizeof(multiplayer_battle_last_applied_commit));
    multiplayer_battle_last_applied_commit_valid = 0;
    multiplayer_battle_pending_commit_ack = 0;
    multiplayer_battle_pending_commit_ack_turn_id = 0;
    multiplayer_battle_commit_transfer_deadline_ms = 0;
    multiplayer_battle_commit_retry_ms = 0;
    multiplayer_battle_commit_queue_failure_logged = 0;
    memset(multiplayer_battle_hp_baseline, 0, sizeof(multiplayer_battle_hp_baseline));
    memset(multiplayer_battle_hp_baseline_current, 0, sizeof(multiplayer_battle_hp_baseline_current));
    multiplayer_battle_hp_baseline_turn = 0;
    multiplayer_battle_hp_baseline_valid = 0;
    multiplayer_battle_action_damage_total = 0;
    multiplayer_battle_action_damage_role = -1;
    multiplayer_battle_action_damage_member = -1;
    multiplayer_battle_action_damage_turn = 0;
    multiplayer_battle_action_damage_valid = 0;
    multiplayer_battle_action_damage_ambiguous = 0;
    multiplayer_battle_pending_ko_message_mask = 0;
    multiplayer_battle_outgoing_ko_event_mask = 0;
    multiplayer_battle_outgoing_ko_turn_id = 0;
    multiplayer_battle_outgoing_ko_ack_ready_mask = 0;
    multiplayer_battle_outgoing_ko_ack_sent_mask = 0;
    multiplayer_battle_outgoing_ko_ack_retry_ms = 0;
    multiplayer_battle_waiting_peer_ko_mask = 0;
    multiplayer_battle_peer_ko_acknowledged_mask = 0;
    multiplayer_battle_waiting_peer_ko_turn_id = 0;
    multiplayer_battle_peer_ko_deadline_ms = 0;
    multiplayer_battle_dual_ko_order_logged = 0;
    multiplayer_battle_disconnect_deferred = 0;
    multiplayer_battle_result_pending = 0;
    multiplayer_battle_winner_defender = 0;
    multiplayer_battle_waiting_result_logged = 0;
    multiplayer_battle_pending_outgoing_turn = 0;
    multiplayer_battle_outgoing_turn_defender = 0;
    multiplayer_battle_outgoing_turn_member = 0;
    multiplayer_battle_outgoing_turn_id = 0;
    multiplayer_battle_result_sent = 0;
    memset(&multiplayer_battle_commit, 0, sizeof(multiplayer_battle_commit));
    memset(&multiplayer_battle_local_roster, 0, sizeof(multiplayer_battle_local_roster));
    memset(&multiplayer_battle_remote_roster, 0, sizeof(multiplayer_battle_remote_roster));
}

static void multiplayer_stop(void) {
    int was_started = multiplayer_started;
    multiplayer_battle_input_lock(0);
    multiplayer_pause_hotkey_lock(0);
    multiplayer_transition_loading_boost_set(0);
    port_multiplayer_speed_lock(0);
    if (multiplayer_started) dw3_mp_transport_stop();
    multiplayer_started = 0;
    multiplayer_matched = 0;
    multiplayer_join_offer_pending = 0;
    multiplayer_join_accepted = 0;
    multiplayer_remote_state_map = RAIDER_MAP_UNUSED;
    player_raider_invite_label[0] = '\0';
    player_raider_notice_join_prompt = 0;
    multiplayer_boot_checked = 0;
    multiplayer_retry_after_ms = SDL_GetTicks() + (was_started ? 2000 : 0);
    multiplayer_resume_token[0] = '\0';
    multiplayer_battle_engine_active = 0;
    multiplayer_battle_handshake_reset();
    multiplayer_battle_active = 0;
    multiplayer_battle_suspended = 0;
    multiplayer_battle_abort_pending = 0;
    multiplayer_battle_disconnect_expired = 0;
    multiplayer_battle_abort_event_queued = 0;
    multiplayer_battle_close_pending = 0;
    multiplayer_battle_grace_deadline_ms = 0;
    multiplayer_battle_close_deadline_ms = 0;
    def_raider_remote_session(0);
}

static void multiplayer_send_state(s32 map, Dw3MpRaidPhase phase) {
    char frame[160];
    if (!multiplayer_started || !multiplayer_matched || !multiplayer_role_defender) return;
    if (phase == DW3_MP_PHASE_TRANSITION) multiplayer_transition_loading_boost_set(1);
    else multiplayer_transition_loading_boost_set(0);
    if (multiplayer_last_state_map == map && multiplayer_last_state == phase) return;
    if (dw3_mp_state_frame(multiplayer_frame++, map < 0 ? 0 : map, phase, frame, sizeof(frame)) >= 0 &&
        dw3_mp_transport_send(frame)) {
        /* Don't suppress retries when the transport queue is temporarily unavailable. */
        multiplayer_last_state_map = map;
        multiplayer_last_state = phase;
    }
}

static uint32_t multiplayer_battle_next_send_sequence(void) {
    uint32_t sequence = multiplayer_battle_send_sequence + 1;
    return sequence != 0 ? sequence : 1;
}

static void multiplayer_battle_note_sent(uint32_t sequence) {
    multiplayer_battle_send_sequence = sequence;
    if ((int32_t)(sequence - multiplayer_battle_sequence) > 0)
        multiplayer_battle_sequence = sequence;
}

static int multiplayer_battle_send_setup_frame(const char *kind, const char *frame) {
    if (dw3_mp_transport_send(frame)) return 1;
    if (!multiplayer_battle_send_failure_logged) {
        port_log("multiplayer: TCP queue rejected PvP %s battle=%u; will retry while setup is active",
                 kind, multiplayer_battle_id);
        multiplayer_battle_send_failure_logged = 1;
    }
    return 0;
}

static void multiplayer_battle_begin_setup(uint32_t battle_id, s32 contact_map,
                                             int received_offer, uint32_t offer_sequence) {
    multiplayer_battle_handshake_reset();
    multiplayer_battle_setup = 1;
    multiplayer_battle_id = battle_id;
    multiplayer_battle_contact_map = contact_map;
    multiplayer_battle_offer_received = received_offer;
    multiplayer_battle_receive_sequence = received_offer ? offer_sequence : 0;
    multiplayer_battle_sequence = offer_sequence;
    multiplayer_battle_setup_started_ms = SDL_GetTicks();
    multiplayer_battle_setup_deadline_ms = multiplayer_battle_setup_started_ms + 10000;
    if (!received_offer && multiplayer_battle_id == 0) {
        multiplayer_battle_id = (uint32_t)SDL_GetTicks() ^
            (multiplayer_frame * 0x9E3779B9u) ^ raider_rng_state;
        if (multiplayer_battle_id == 0) multiplayer_battle_id = 1;
    }
    player_raider_pad_dir = 0;
    player_raider_input_ticks = 0;
    player_raider.battle_paused = 1;
    if (player_raider_notice != NULL) raider_notice_stop(&player_raider_notice);
    player_raider_notice = NULL;
    player_raider_notice_ticks = 0;
    player_raider_notice_blue = 0;
    player_raider_notice_join_prompt = 0;
    player_raider_role_notice_active = 0;
    player_raider_invite_label[0] = '\0';
    multiplayer_battle_input_lock(1);
}

int def_multiplayer_battle_debug_prepare_digilab(void) {
#if defined(_WIN32)
    static const unsigned char kimeramon_name[] = {
        0x0F, 0x32, 0x01, 0x01, 0x18, 0x30, 0x34, 0x2C, 0x39, 0x28, 0x34, 0x36, 0x35, 0x00
    };
    static const unsigned char imperialdramon_pm_name[] = {
        0x0F, 0x32, 0x01, 0x01, 0x16, 0x34, 0x37, 0x2C, 0x39, 0x30, 0x28, 0x33,
        0x2B, 0x39, 0x28, 0x34, 0x36, 0x35, 0x01, 0x01, 0x1D, 0x1A, 0x00
    };
    s32 i;
    int has_kimeramon = 0;
    int has_imperialdramon_pm = 0;

    /* These are PvP-only Windows debug partners. Do not alter an offline save. */
    if (!multiplayer_started) return 0;

    /* The player's save has eight fixed partner records (three active and five held
     * in the Digi-Lab). Use only an unjoined partner record; never replace a joined
     * partner or change the active party while registering this PvP test Digimon. */
    for (i = 0; i < 8; i++) {
        if ((u32)gamestate_data.digimon[i].unk_000 == MULTIPLAYER_DEBUG_KIMERAMON_MARKER) {
            multiplayer_debug_kimeramon_party_index = i;
            has_kimeramon = 1;
            break;
        }
    }
    if (!has_kimeramon) {
        for (i = 0; i < 8; i++) {
            GamestateDigimon *dg = &gamestate_data.digimon[i];
            if (dg->joined != 0) continue;

            dg->unk_000 = (s32)MULTIPLAYER_DEBUG_KIMERAMON_MARKER;
            dg->joined = i + 3;
            dg->shown_form = 0;
            memset(dg->record.name, 0, sizeof(dg->record.name));
            memcpy(dg->record.name, kimeramon_name, sizeof(kimeramon_name));
            dg->record.stats.values[0] = 50;
            dg->record.stats.values[2] = 4200;
            dg->record.stats.values[3] = 4200;
            dg->record.stats.values[4] = 1200;
            dg->record.stats.values[5] = 1200;
            memset(dg->record.chosen_forms, 0, sizeof(dg->record.chosen_forms));
            multiplayer_debug_kimeramon_party_index = i;
            has_kimeramon = 1;
            port_log("multiplayer debug: added Bk Kimeramon to Digi-Lab reserve using partner record=%d",
                     i + 1);
            break;
        }
    }
    for (i = 0; i < 8; i++) {
        if ((u32)gamestate_data.digimon[i].unk_000 ==
            MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_MARKER) {
            multiplayer_debug_bk_imperialdramon_pm_party_index = i;
            has_imperialdramon_pm = 1;
            break;
        }
    }
    if (!has_imperialdramon_pm) {
        for (i = 0; i < 8; i++) {
            GamestateDigimon *dg = &gamestate_data.digimon[i];
            if (dg->joined != 0) continue;

            dg->unk_000 = (s32)MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_MARKER;
            dg->joined = i + 3;
            dg->shown_form = 0;
            memset(dg->record.name, 0, sizeof(dg->record.name));
            memcpy(dg->record.name, imperialdramon_pm_name, sizeof(imperialdramon_pm_name));
            dg->record.stats.values[0] = 50;
            dg->record.stats.values[2] = 4200;
            dg->record.stats.values[3] = 4200;
            dg->record.stats.values[4] = 1200;
            dg->record.stats.values[5] = 1200;
            memset(dg->record.chosen_forms, 0, sizeof(dg->record.chosen_forms));
            multiplayer_debug_bk_imperialdramon_pm_party_index = i;
            has_imperialdramon_pm = 1;
            port_log("multiplayer debug: added Bk Imperialdramon PM to Digi-Lab reserve using partner record=%d",
                     i + 1);
            break;
        }
    }
    if (!has_kimeramon) port_log("multiplayer debug: no unjoined partner slot available for Bk Kimeramon in Digi-Lab");
    if (!has_imperialdramon_pm)
        port_log("multiplayer debug: no unjoined partner slot available for Bk Imperialdramon PM in Digi-Lab");
    return has_kimeramon || has_imperialdramon_pm;
#elif defined(__ANDROID__)
    static const unsigned char imperialdramon_pm_name[] = {
        0x0F, 0x32, 0x01, 0x01, 0x16, 0x34, 0x37, 0x2C, 0x39, 0x30, 0x28, 0x33,
        0x2B, 0x39, 0x28, 0x34, 0x36, 0x35, 0x01, 0x01, 0x1D, 0x1A, 0x00
    };
    s32 i;
    int has_imperialdramon_pm = 0;

    /* Android exposes only the Bk Imperialdramon PM PvP debug partner. */
    if (!multiplayer_started) return 0;
    for (i = 0; i < 8; i++) {
        if ((u32)gamestate_data.digimon[i].unk_000 ==
            MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_MARKER) {
            multiplayer_debug_bk_imperialdramon_pm_party_index = i;
            has_imperialdramon_pm = 1;
            break;
        }
    }
    if (!has_imperialdramon_pm) {
        for (i = 0; i < 8; i++) {
            GamestateDigimon *dg = &gamestate_data.digimon[i];
            if (dg->joined != 0) continue;

            dg->unk_000 = (s32)MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_MARKER;
            dg->joined = i + 3;
            dg->shown_form = 0;
            memset(dg->record.name, 0, sizeof(dg->record.name));
            memcpy(dg->record.name, imperialdramon_pm_name, sizeof(imperialdramon_pm_name));
            dg->record.stats.values[0] = 50;
            dg->record.stats.values[2] = 4200;
            dg->record.stats.values[3] = 4200;
            dg->record.stats.values[4] = 1200;
            dg->record.stats.values[5] = 1200;
            memset(dg->record.chosen_forms, 0, sizeof(dg->record.chosen_forms));
            multiplayer_debug_bk_imperialdramon_pm_party_index = i;
            has_imperialdramon_pm = 1;
            port_log("multiplayer debug: added Bk Imperialdramon PM to Digi-Lab reserve using partner record=%d",
                     i + 1);
            break;
        }
    }
    if (!has_imperialdramon_pm)
        port_log("multiplayer debug: no unjoined partner slot available for Bk Imperialdramon PM in Digi-Lab");
    return has_imperialdramon_pm;
#endif
    return 0;
}

static int multiplayer_debug_kimeramon_is_party_index(s32 party_index) {
#if defined(_WIN32)
    return party_index >= 0 && party_index < 8 &&
        (u32)gamestate_data.digimon[party_index].unk_000 == MULTIPLAYER_DEBUG_KIMERAMON_MARKER;
#else
    (void)party_index;
    return 0;
#endif
}

static int multiplayer_debug_bk_imperialdramon_pm_is_party_index(s32 party_index) {
#if defined(MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ENABLED)
    return party_index >= 0 && party_index < 8 &&
        (u32)gamestate_data.digimon[party_index].unk_000 ==
            MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_MARKER;
#else
    (void)party_index;
    return 0;
#endif
}

static int multiplayer_battle_capture_local_roster(Dw3MpBattleRoster *roster) {
    GamestateStats stats;
    s16 chosen_forms[4];
    s32 slot;
#if defined(_WIN32)
    s32 debug_battle_slot = -1, debug_party_index = -1;
#endif
#if defined(MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ENABLED)
    s32 debug_pm_battle_slot = -1, debug_pm_party_index = -1;
#endif

    if (roster == NULL || gamestate_data.funcs.get_party_member == NULL ||
        gamestate_data.funcs.get_stats == NULL)
        return 0;
    memset(roster, 0, sizeof(*roster));
#if defined(_WIN32)
    multiplayer_debug_kimeramon_active = 0;
    multiplayer_debug_kimeramon_battle_slot = -1;
    multiplayer_debug_kimeramon_name_id = -1;
    multiplayer_debug_kimeramon_camera_species = 0;
#endif
#if defined(MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ENABLED)
    multiplayer_debug_bk_imperialdramon_pm_active = 0;
    multiplayer_debug_bk_imperialdramon_pm_battle_slot = -1;
    multiplayer_debug_bk_imperialdramon_pm_name_id = -1;
    multiplayer_debug_bk_imperialdramon_pm_camera_species = 0;
#endif
    roster->battle_id = multiplayer_battle_id;
    memcpy(roster->role, multiplayer_role_defender ? "defender" : "raider",
           multiplayer_role_defender ? sizeof("defender") : sizeof("raider"));

    for (slot = 0; slot < DW3_MP_BATTLE_PARTY_MAX; slot++) {
        Dw3MpBattleMember *member;
        RecordsDigimon *record;
        RecordsDigimon *battle_form;
        s32 party_id = gamestate_data.funcs.get_party_member(slot);
        s32 battle_species;
        size_t i;

        if (party_id < 0) continue;
        if (party_id >= (s32)(sizeof(gamestate_data.digimon) / sizeof(gamestate_data.digimon[0])))
            return 0;
        if (multiplayer_debug_kimeramon_is_party_index(party_id)) {
#if defined(_WIN32)
            debug_battle_slot = roster->count;
            debug_party_index = party_id;
#endif
        }
        if (multiplayer_debug_bk_imperialdramon_pm_is_party_index(party_id)) {
#if defined(MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ENABLED)
            debug_pm_battle_slot = roster->count;
            debug_pm_party_index = party_id;
#endif
        }
        record = &records_digimon[party_id];
        if (record->id == 0) return 0;

        member = &roster->members[roster->count];
        memset(member, 0, sizeof(*member));
        gamestate_data.funcs.get_stats(party_id, &stats);
        member->base_species = record->id;
        battle_species = record->id;
        if (slot == 0 && !def_blast_heated(party_id) &&
            gamestate_data.funcs.get_chosen_forms(party_id, chosen_forms) > 0 &&
            gamestate_data.digimon[party_id].shown_form != 0)
            battle_species = gamestate_data.digimon[party_id].shown_form;
        member->species = battle_species;
        member->level = stats.values[0];
        member->hp = stats.values[2];
        member->max_hp = stats.values[3];
        member->mp = stats.values[4];
        member->max_mp = stats.values[5];
        if (member->level < 1 || member->level > 99 || member->hp < 0 ||
            member->max_hp < 1 || member->hp > member->max_hp || member->mp < 0 ||
            member->max_mp < 1 || member->mp > member->max_mp)
            return 0;
        battle_form = records_get_digimon_func(battle_species);
        if (battle_form != NULL && battle_species != record->id) {
            for (i = 0; i < 5; i++) stats.stats[i] += battle_form->stats[i];
            for (i = 0; i < DW3_MP_BATTLE_RESIST_COUNT; i++) stats.resists[i] += battle_form->resists[i];
        }
        for (i = 0; i < DW3_MP_BATTLE_STAT_COUNT; i++)
            member->stats[i] = stats.stats[i];
        for (i = 0; i < DW3_MP_BATTLE_RESIST_COUNT; i++)
            member->resists[i] = stats.resists[i];
        for (i = 0; i < DW3_MP_BATTLE_PENALTY_COUNT; i++)
            member->penalties[i] = stats.penalties[i];
        for (i = 0; i < DW3_MP_BATTLE_EQUIPMENT_COUNT; i++)
            member->equipment[i] = gamestate_data.funcs.get_record(party_id)->equipment[i];

        /* FIELDSTG starts every party member in its base form. In that form the
         * existing FIGHTSTG technique menu exposes its signature technique. */
        member->techniques[0] = (battle_form != NULL ? battle_form->techniques[6] : record->techniques[6]) & 0x1FFF;
        roster->count++;
    }
#if defined(_WIN32)
    if (debug_battle_slot >= 0) {
        FightstgEnemyRecord *records = (FightstgEnemyRecord *)cdload_module.files.get_file(0x1CF);
        FightstgEnemyRecord *kimeramon = NULL;
        FightstgEnemyRecord *armageddemon = NULL;
        s32 i;
        if (records == NULL) return 0;
        for (i = 0; records[i].id != 0; i++) {
            if (records[i].id == 237) kimeramon = &records[i];
            if (records[i].id == 382) armageddemon = &records[i];
        }
        if (kimeramon == NULL || armageddemon == NULL || armageddemon->tech <= 0 ||
            armageddemon->tech >= 0x200) return 0;
        {
            Dw3MpBattleMember *debug_member = &roster->members[debug_battle_slot];
            RecordsDigimon *source_record = &records_digimon[debug_party_index];
            s32 stat;
            multiplayer_debug_kimeramon_camera_species = debug_member->species;
            debug_member->species = 237;
            debug_member->base_species = 237;
            for (stat = 0; stat < 5; stat++) debug_member->stats[stat] = armageddemon->stats[stat];
            for (stat = 0; stat < DW3_MP_BATTLE_RESIST_COUNT; stat++)
                debug_member->resists[stat] = armageddemon->resists[stat];
            debug_member->techniques[0] = armageddemon->tech & 0x1FFF;
            debug_member->techniques[DW3_MP_BATTLE_TECHNIQUE_COUNT - 1] = 0xBEEF; /* debug marker */

            /* Reuse the replaced partner's growth metadata, with Bk Kimeramon's
             * battle stats and Armageddemon's player-side technique record. */
            multiplayer_debug_kimeramon_player_record = *source_record;
            multiplayer_debug_kimeramon_player_record.id = 237;
            multiplayer_debug_kimeramon_player_record.name_id = (u8)kimeramon->name;
            multiplayer_debug_kimeramon_player_record.type = armageddemon->type;
            for (stat = 0; stat < 5; stat++)
                multiplayer_debug_kimeramon_player_record.stats[stat] = armageddemon->stats[stat];
            for (stat = 0; stat < 7; stat++)
                multiplayer_debug_kimeramon_player_record.resists[stat] = armageddemon->resists[stat];
            multiplayer_debug_kimeramon_player_record.techniques[0] = armageddemon->tech & 0x1FFF;
            multiplayer_debug_kimeramon_player_record.techniques[6] = armageddemon->tech & 0x1FFF;

            multiplayer_debug_kimeramon_active = 1;
            multiplayer_debug_kimeramon_battle_slot = debug_battle_slot;
            multiplayer_debug_kimeramon_party_index = debug_party_index;
            multiplayer_debug_kimeramon_name_id = kimeramon->name;
            port_log("multiplayer debug: loaded Digi-Lab Bk Kimeramon partner slot=%d battle_slot=%d",
                     debug_party_index + 1, debug_battle_slot + 1);
        }
    }
#endif
#if defined(MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ENABLED)
    if (debug_pm_battle_slot >= 0) {
        FightstgEnemyRecord *records =
            (FightstgEnemyRecord *)cdload_module.files.get_file(0x1CF);
        FightstgEnemyRecord *imperialdramon_pm = NULL;
        RecordsDigimon *pm_form = records_get_digimon_func(381);
        s32 i;
        if (records == NULL || pm_form == NULL) return 0;
        for (i = 0; records[i].id != 0; i++) {
            if (records[i].id == 382) {
                imperialdramon_pm = &records[i];
                break;
            }
        }
        if (imperialdramon_pm == NULL) return 0;
        {
            Dw3MpBattleMember *debug_member = &roster->members[debug_pm_battle_slot];
            RecordsDigimon *source_record = &records_digimon[debug_pm_party_index];
            s32 stat;
            /* Keep the partner's playable camera preset before changing its battle model, like Bk Kimeramon. */
            multiplayer_debug_bk_imperialdramon_pm_camera_species = debug_member->species;
            debug_member->species = 381;
            debug_member->base_species = 381;
            for (stat = 0; stat < 5; stat++)
                debug_member->stats[stat] = imperialdramon_pm->stats[stat];
            for (stat = 0; stat < DW3_MP_BATTLE_RESIST_COUNT; stat++)
                debug_member->resists[stat] = imperialdramon_pm->resists[stat];
            debug_member->techniques[0] = 0x66; /* Omega Blade becomes Chaos Blade in PvP. */
            debug_member->techniques[DW3_MP_BATTLE_TECHNIQUE_COUNT - 1] =
                MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ROSTER_MARKER;

            multiplayer_debug_bk_imperialdramon_pm_player_record = *source_record;
            multiplayer_debug_bk_imperialdramon_pm_player_record.id = 381;
            multiplayer_debug_bk_imperialdramon_pm_player_record.name_id = pm_form->name_id;
            multiplayer_debug_bk_imperialdramon_pm_player_record.type = imperialdramon_pm->type;
            for (stat = 0; stat < 5; stat++)
                multiplayer_debug_bk_imperialdramon_pm_player_record.stats[stat] =
                    imperialdramon_pm->stats[stat];
            for (stat = 0; stat < 7; stat++)
                multiplayer_debug_bk_imperialdramon_pm_player_record.resists[stat] =
                    imperialdramon_pm->resists[stat];
            multiplayer_debug_bk_imperialdramon_pm_player_record.techniques[0] = 0x66;
            multiplayer_debug_bk_imperialdramon_pm_player_record.techniques[6] = 0x66;

            multiplayer_debug_bk_imperialdramon_pm_active = 1;
            multiplayer_debug_bk_imperialdramon_pm_battle_slot = debug_pm_battle_slot;
            multiplayer_debug_bk_imperialdramon_pm_party_index = debug_pm_party_index;
            multiplayer_debug_bk_imperialdramon_pm_name_id = pm_form->name_id;
            port_log("multiplayer debug: loaded Bk Imperialdramon PM into player battle slot=%d; Digi-Lab partner record=%d",
                     debug_pm_battle_slot + 1, debug_pm_party_index + 1);
        }
    }
#endif
    return roster->count > 0;
}

static void multiplayer_battle_send_offer(s32 map) {
    char frame[160];
    uint32_t sequence;
    uint32_t battle_id;

    if (!multiplayer_role_defender || multiplayer_battle_offer_sent || !multiplayer_started ||
        !multiplayer_matched || !multiplayer_battle_setup) return;
    sequence = multiplayer_battle_next_send_sequence();
    battle_id = multiplayer_battle_id;
    if (battle_id == 0) {
        battle_id = (uint32_t)SDL_GetTicks() ^ (multiplayer_frame * 0x9E3779B9u) ^ raider_rng_state;
        if (battle_id == 0) battle_id = 1;
        multiplayer_battle_id = battle_id;
    }
    if (dw3_mp_battle_offer_frame(battle_id, sequence, map < 0 ? 0 : map,
                                  frame, sizeof(frame)) >= 0 &&
        multiplayer_battle_send_setup_frame("offer", frame)) {
        multiplayer_battle_offer_sent = 1;
        multiplayer_battle_note_sent(sequence);
        port_log("multiplayer: sent PvP contact offer battle=%u map=0x%X", battle_id, map);
    }
}

static void multiplayer_battle_send_roster(void) {
    Dw3MpBattleRoster roster;
    char frame[DW3_MP_FRAME_MAX + 1];
    uint32_t sequence;

    if (!multiplayer_battle_setup || multiplayer_battle_local_roster_sent ||
        (!multiplayer_battle_offer_sent && !multiplayer_battle_offer_received)) return;
    if (!multiplayer_battle_capture_local_roster(&roster)) {
        if (!multiplayer_battle_roster_capture_failed_logged) {
            port_log("multiplayer: cannot capture local party for PvP roster; setup will time out safely");
            multiplayer_battle_roster_capture_failed_logged = 1;
        }
        return;
    }
    sequence = multiplayer_battle_next_send_sequence();
    roster.sequence = sequence;
    if (dw3_mp_battle_roster_frame(&roster, frame, sizeof(frame)) < 0 ||
        !multiplayer_battle_send_setup_frame("roster", frame)) return;
    multiplayer_battle_local_roster = roster;
    multiplayer_battle_local_roster_sent = 1;
    multiplayer_battle_note_sent(sequence);
    port_log("multiplayer: sent PvP roster battle=%u role=%s count=%u species=%d,%d,%d",
             roster.battle_id, roster.role, roster.count,
             roster.members[0].species, roster.members[1].species, roster.members[2].species);
}

static void multiplayer_battle_send_ready(void) {
    char frame[160];
    const char *role = multiplayer_role_defender ? "defender" : "raider";
    uint32_t sequence;

    if (!multiplayer_battle_setup || multiplayer_battle_local_ready_sent ||
        !multiplayer_battle_local_roster_sent || !multiplayer_battle_remote_roster_received) return;
    sequence = multiplayer_battle_next_send_sequence();
    if (dw3_mp_battle_ready_frame(multiplayer_battle_id, sequence, role,
                                  frame, sizeof(frame)) < 0 ||
        !multiplayer_battle_send_setup_frame("READY", frame)) return;
    multiplayer_battle_local_ready_sent = 1;
    multiplayer_battle_note_sent(sequence);
    port_log("multiplayer: sent PvP READY battle=%u role=%s", multiplayer_battle_id, role);
}

static void multiplayer_battle_cancel_setup(const char *reason) {
    uint32_t battle_id = multiplayer_battle_id;
    Uint64 elapsed_ms = multiplayer_battle_setup_started_ms != 0
        ? SDL_GetTicks() - multiplayer_battle_setup_started_ms : 0;

    if (multiplayer_battle_engine_active ||
        (!multiplayer_battle_setup && !multiplayer_battle_handshake_complete)) return;
    multiplayer_battle_handshake_reset();
    multiplayer_battle_field_starting = 0;
#if defined(_WIN32)
    multiplayer_debug_kimeramon_active = 0;
    multiplayer_debug_kimeramon_name_id = -1;
    multiplayer_debug_kimeramon_camera_species = 0;
#endif
#if defined(MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ENABLED)
    multiplayer_debug_bk_imperialdramon_pm_active = 0;
    multiplayer_debug_bk_imperialdramon_pm_name_id = -1;
    multiplayer_debug_bk_imperialdramon_pm_camera_species = 0;
#endif
    /* Do not immediately re-open the same contact if an unrelated field battle
     * interrupted setup while the two actors are still touching. */
    multiplayer_battle_handshake_complete = 1;
    player_raider.battle_paused = 0;
    multiplayer_battle_input_lock(0);
    port_log("multiplayer: PvP setup canceled (%s); field input released battle=%u elapsed_ms=%llu",
             reason != NULL ? reason : "unspecified", battle_id, (unsigned long long)elapsed_ms);
}

static void multiplayer_battle_setup_update(s32 map) {
    Uint64 now_ms;

    if (!multiplayer_battle_setup) return;
    now_ms = SDL_GetTicks();
    if (multiplayer_battle_setup_deadline_ms != 0 && now_ms >= multiplayer_battle_setup_deadline_ms) {
        multiplayer_battle_cancel_setup("10-second roster handshake timeout");
        if (multiplayer_role_defender) multiplayer_send_state(map, DW3_MP_PHASE_FIELD);
        return;
    }

    if (multiplayer_role_defender) {
        multiplayer_send_state(map, DW3_MP_PHASE_BATTLE);
        multiplayer_battle_send_offer(map);
    }
    multiplayer_battle_send_roster();
    multiplayer_battle_send_ready();
    if (!multiplayer_battle_local_ready_sent || !multiplayer_battle_peer_ready_received) return;

    if (multiplayer_battle_field_starting) return;
    multiplayer_battle_handshake_complete = 1;
    multiplayer_battle_setup_deadline_ms = 0;
    multiplayer_battle_field_starting = 1;
    multiplayer_battle_setup = 0;
    player_raider.battle_paused = 1;
    multiplayer_battle_input_lock(0);
    multiplayer_battle_engine_active = 1;
    multiplayer_battle_active = 0;
    multiplayer_battle_suspended = 0;
    multiplayer_battle_abort_pending = 0;
    multiplayer_battle_disconnect_expired = 0;
    multiplayer_battle_abort_event_queued = 0;
    multiplayer_battle_contact_map = map;
    fieldstg_start_battle(RAIDER_BATTLE);
    if (!fieldstg_stage.battle_starting) {
        multiplayer_battle_engine_active = 0;
        multiplayer_battle_setup = 1;
        multiplayer_battle_cancel_setup("FIGHTSTG entry did not start");
        multiplayer_battle_field_starting = 0;
        port_log("multiplayer: PvP FIGHTSTG entry failed battle=%u", multiplayer_battle_id);
        return;
    }
    multiplayer_battle_result_route_pending = 1;
    multiplayer_battle_result_route_defender = multiplayer_role_defender;
    multiplayer_battle_result_route_map = map;
    multiplayer_battle_result_route_authoritative_result_valid = 0;
    multiplayer_battle_result_route_authoritative_result = 0;
    port_log("multiplayer: saved PvP result route role=%s contact_map=0x%X",
             multiplayer_role_defender ? "defender" : "raider", map);
    {
        s32 i;
        for (i = 0; i < DW3_MP_BATTLE_PARTY_MAX; i++) {
            if ((uint32_t)i < multiplayer_battle_remote_roster.count) {
                const Dw3MpBattleMember *member = &multiplayer_battle_remote_roster.members[i];
                records_state.enemies[i].digimon = member->species;
                records_state.enemies[i].level = (s16)member->level;
                records_state.enemies[i].hp = (s16)member->hp;
                records_state.enemies[i].mp = (s16)member->mp;
                records_state.enemies[i].stat_scale = 16;
            } else {
                memset(&records_state.enemies[i], 0, sizeof(records_state.enemies[i]));
            }
        }
    }
    records_state.stage = RAIDER_BATTLE_STAGE;
    records_state.music = RAIDER_BATTLE_MUSIC;
    /* The bootstrap field battle is replaced by the PvP roster after FIELDSTG copies its record. */
    records_state.battle = RAIDER_BATTLE_SENTINEL;
    records_state.first_strike_chance = 0;
    records_state.battle_kind = 5;
    records_state.has_prize = 0;
    memset(records_state.blocked, 0, sizeof(records_state.blocked));
    records_state.blocked[11] = 1;
    multiplayer_battle_field_starting = 0;
    def_multiplayer_battle_mark_active(multiplayer_battle_id, multiplayer_battle_sequence);
    port_log("multiplayer: PvP battle started battle=%u local=%s/%u opponent=%s/%u map=0x%X handshake_ms=%llu",
             multiplayer_battle_id, multiplayer_battle_local_roster.role,
             multiplayer_battle_local_roster.count, multiplayer_battle_remote_roster.role,
             multiplayer_battle_remote_roster.count, map,
             (unsigned long long)(SDL_GetTicks() - multiplayer_battle_setup_started_ms));
}

static void multiplayer_battle_rearm_if_separated(FieldstgActor *player, s32 map) {
    s32 target_x, target_y;

    if (!multiplayer_battle_handshake_complete || player == NULL) return;
    if (multiplayer_role_defender) {
        if (player_raider.actor == NULL || player_raider.map != map) return;
        target_x = player_raider.actor->pixel_pos.x;
        target_y = player_raider.actor->pixel_pos.y;
    } else {
        if (!multiplayer_remote_target_pose_valid || multiplayer_remote_target_pose.map != map) return;
        target_x = multiplayer_remote_target_pose.x;
        target_y = multiplayer_remote_target_pose.y;
    }
    if (abs(player->pixel_pos.x - target_x) <= 24 && abs(player->pixel_pos.y - target_y) <= 24) return;
    multiplayer_battle_handshake_reset();
    port_log("multiplayer: rearmed PvP contact after actors separated on map=0x%X", map);
}

static void multiplayer_send_pose(FieldstgActor *actor, s32 map) {
    Dw3MpPose pose;
    char frame[160];
    Uint64 now_ms;
    if (!multiplayer_started || !multiplayer_matched || !multiplayer_role_defender || actor == NULL) return;
    pose.frame = multiplayer_frame++;
    pose.map = map < 0 ? 0 : map;
    pose.x = actor->pixel_pos.x;
    pose.y = actor->pixel_pos.y;
    pose.direction = actor->dir;
    pose.ack = multiplayer_have_input_sequence ? multiplayer_last_input_sequence : 0;
    pose.moving = actor->base.step == 2 || actor->base.step == 3;
    pose.actor_step = actor->base.step;
    if (dw3_mp_pose_frame(&pose, frame, sizeof(frame)) >= 0) (void)dw3_mp_transport_send_movement(frame);
    now_ms = SDL_GetTicks();
    if (multiplayer_last_authority_diag_ms == 0 || now_ms - multiplayer_last_authority_diag_ms >= 2000) {
        port_log("multiplayer: Defender Raider authority pos=%d,%d input=%d lease=%d ack=%u profile=%d,%d,%d,%d,%d",
                 pose.x, pose.y, player_raider_pad_dir, player_raider_input_ticks, pose.ack,
                 actor->base.key1, actor->base.key2, actor->speed, actor->width, actor->height);
        multiplayer_last_authority_diag_ms = now_ms;
    }
}

static void multiplayer_send_target_pose(FieldstgActor *actor, s32 map) {
    Dw3MpPose pose;
    char frame[160];
    if (!multiplayer_started || !multiplayer_matched || !multiplayer_role_defender || actor == NULL) return;
    pose.frame = multiplayer_frame++;
    pose.map = map < 0 ? 0 : map;
    pose.x = actor->pixel_pos.x;
    pose.y = actor->pixel_pos.y;
    pose.direction = actor->dir;
    pose.actor_id = actor->base.key1;
    pose.moving = actor->base.step == 2 || actor->base.step == 3;
    pose.actor_step = actor->base.step;
    if (dw3_mp_target_pose_frame(&pose, frame, sizeof(frame)) >= 0) (void)dw3_mp_transport_send_movement(frame);
}

/* FIELDSTG calls this after the local player actor has completed movement for the frame. */
void def_player_raider_send_target_pose(FieldstgActor *actor) {
    s32 map;
    if (actor == NULL || actor->base.key2 != 0 || !multiplayer_role_defender || !player_raider_session ||
        multiplayer_last_state != DW3_MP_PHASE_FIELD || gamestate_data.funcs.get_map == NULL) return;
    map = gamestate_data.funcs.get_map();
    multiplayer_send_target_pose(actor, map);
}

void def_player_raider_record_prediction(FieldstgActor *actor) {
    uint32_t sequence;
    size_t index;
    s32 map;
    if (actor == NULL || actor->base.key2 != 0 || multiplayer_role_defender ||
        !multiplayer_started || !multiplayer_matched || !player_raider_session ||
        actor != player_raider.target || multiplayer_latest_input_sequence == 0 ||
        gamestate_data.funcs.get_map == NULL) return;
    map = gamestate_data.funcs.get_map();
    if (multiplayer_prediction_map != map) {
        multiplayer_input_history_prediction_clear();
        multiplayer_prediction_map = map;
    }
    sequence = multiplayer_latest_input_sequence;
    if (sequence == multiplayer_last_prediction_sequence) return;
    index = sequence % MULTIPLAYER_INPUT_HISTORY_SIZE;
    if (!multiplayer_input_history[index].valid ||
        multiplayer_input_history[index].sequence != sequence ||
        multiplayer_input_history[index].input_map != map) return;
    multiplayer_input_history[index].predicted_map = map;
    multiplayer_input_history[index].predicted_valid = 1;
    multiplayer_last_prediction_sequence = sequence;
}

static int multiplayer_replay_pending_inputs(FieldstgActor *actor, s32 map,
                                             const Dw3MpPose *pose, uint32_t replay_sequence,
                                             s32 *out_x, s32 *out_y) {
    uint32_t pending_count = replay_sequence - pose->ack;
    uint32_t offset;
    s32 saved_pos_x, saved_pos_y, saved_pixel_x, saved_pixel_y, saved_direction;
    if (pending_count > MULTIPLAYER_INPUT_HISTORY_SIZE) return 0;
    for (offset = 1; offset <= pending_count; offset++) {
        uint32_t sequence = pose->ack + offset;
        size_t index = sequence % MULTIPLAYER_INPUT_HISTORY_SIZE;
        if (!multiplayer_input_history[index].valid ||
            multiplayer_input_history[index].sequence != sequence ||
            !multiplayer_input_history[index].predicted_valid ||
            multiplayer_input_history[index].input_map != map ||
            multiplayer_input_history[index].predicted_map != map) return 0;
    }
    saved_pos_x = actor->pos.x;
    saved_pos_y = actor->pos.y;
    saved_pixel_x = actor->pixel_pos.x;
    saved_pixel_y = actor->pixel_pos.y;
    saved_direction = actor->dir;
    actor->pos.x = pose->x * 256;
    actor->pos.y = pose->y * 256 + actor->climb_height;
    actor->pixel_pos.x = pose->x;
    actor->pixel_pos.y = pose->y;
    actor->dir = pose->direction;
    for (offset = 1; offset <= pending_count; offset++) {
        uint32_t sequence = pose->ack + offset;
        size_t index = sequence % MULTIPLAYER_INPUT_HISTORY_SIZE;
        def_multiplayer_raider_replay_input(actor, multiplayer_input_history[index].direction);
    }
    *out_x = actor->pixel_pos.x;
    *out_y = actor->pixel_pos.y;
    actor->pos.x = saved_pos_x;
    actor->pos.y = saved_pos_y;
    actor->pixel_pos.x = saved_pixel_x;
    actor->pixel_pos.y = saved_pixel_y;
    actor->dir = saved_direction;
    return 1;
}

static int multiplayer_raider_visual_input_step(FieldstgActor *actor,
                                                       s32 start_x, s32 start_y,
                                                       s32 direction, s32 *out_x, s32 *out_y) {
    s32 saved_pos_x, saved_pos_y, saved_pixel_x, saved_pixel_y, saved_direction;
    if (actor == NULL || out_x == NULL || out_y == NULL || direction < 0 || direction >= 16)
        return 0;
    if (direction == 0) {
        *out_x = start_x;
        *out_y = start_y;
        return 1;
    }
    saved_pos_x = actor->pos.x;
    saved_pos_y = actor->pos.y;
    saved_pixel_x = actor->pixel_pos.x;
    saved_pixel_y = actor->pixel_pos.y;
    saved_direction = actor->dir;
    actor->pos.x = start_x * 256;
    actor->pos.y = start_y * 256 + actor->climb_height;
    actor->pixel_pos.x = start_x;
    actor->pixel_pos.y = start_y;
    def_multiplayer_raider_replay_input(actor, direction);
    *out_x = actor->pixel_pos.x;
    *out_y = actor->pixel_pos.y;
    actor->pos.x = saved_pos_x;
    actor->pos.y = saved_pos_y;
    actor->pixel_pos.x = saved_pixel_x;
    actor->pixel_pos.y = saved_pixel_y;
    actor->dir = saved_direction;
    return 1;
}

static int multiplayer_raider_visual_input_tail(FieldstgActor *actor, s32 map,
                                                 s32 start_x, s32 start_y,
                                                 uint32_t first_sequence,
                                                 uint32_t last_sequence,
                                                 s32 *out_x, s32 *out_y) {
    uint32_t count, sequence;
    s32 x = start_x, y = start_y, next_x, next_y;
    if (out_x == NULL || out_y == NULL || last_sequence < first_sequence) return 0;
    count = last_sequence - first_sequence + 1;
    if (count > MULTIPLAYER_RAIDER_VISUAL_INPUT_TAIL_MAX) return 0;
    for (sequence = first_sequence; ; sequence++) {
        size_t index = sequence % MULTIPLAYER_INPUT_HISTORY_SIZE;
        if (!multiplayer_input_history[index].valid ||
            multiplayer_input_history[index].sequence != sequence ||
            multiplayer_input_history[index].input_map != map) return 0;
        if (sequence == last_sequence) break;
    }
    for (sequence = first_sequence; ; sequence++) {
        size_t index = sequence % MULTIPLAYER_INPUT_HISTORY_SIZE;
        if (!multiplayer_raider_visual_input_step(actor, x, y,
                                                  multiplayer_input_history[index].direction,
                                                  &next_x, &next_y)) return 0;
        x = next_x;
        y = next_y;
        if (sequence == last_sequence) break;
    }
    *out_x = x;
    *out_y = y;
    return 1;
}

static void multiplayer_clamp_visual_lead(s32 predicted_x, s32 predicted_y,
                                            s32 authority_x, s32 authority_y,
                                            s32 max_lead, s32 *out_x, s32 *out_y) {
    s32 dx = predicted_x - authority_x;
    s32 dy = predicted_y - authority_y;
    int64_t magnitude = (int64_t)abs(dx) + abs(dy);
    if (max_lead < 0) max_lead = 0;
    if (magnitude > max_lead && magnitude > 0) {
        dx = (s32)(((int64_t)dx * max_lead) / magnitude);
        dy = (s32)(((int64_t)dy * max_lead) / magnitude);
    }
    *out_x = authority_x + dx;
    *out_y = authority_y + dy;
}

static s32 multiplayer_raider_visual_network_lead_cap(uint32_t ack_lag) {
    uint32_t pending_frames = ack_lag;
    uint32_t frame_rate = records_60hz != 0 ? 60 : 50;
    Uint64 rtt_frames = ((Uint64)multiplayer_rtt_ms * frame_rate + 1999) / 2000;
    s32 cap;

    /* ACK backlog is the direct measure of inputs not yet reflected by the Defender.
     * Half the measured RTT is a fallback estimate when a pose ACK has just advanced. */
    if (multiplayer_have_rtt && rtt_frames > pending_frames)
        pending_frames = (uint32_t)rtt_frames;
    if (pending_frames > MULTIPLAYER_RAIDER_VISUAL_MAX_OFFSET /
                         MULTIPLAYER_RAIDER_VISUAL_PIXELS_PER_PENDING_FRAME)
        pending_frames = MULTIPLAYER_RAIDER_VISUAL_MAX_OFFSET /
                         MULTIPLAYER_RAIDER_VISUAL_PIXELS_PER_PENDING_FRAME;
    cap = (s32)pending_frames * MULTIPLAYER_RAIDER_VISUAL_PIXELS_PER_PENDING_FRAME;
    if (cap < MULTIPLAYER_RAIDER_VISUAL_LOW_LATENCY_MAX_OFFSET)
        cap = MULTIPLAYER_RAIDER_VISUAL_LOW_LATENCY_MAX_OFFSET;
    return cap;
}

static s32 multiplayer_raider_visual_lead_cap(s32 map, Uint64 now_ms,
                                               s32 authority_x, s32 authority_y,
                                               s32 network_cap, s32 *defender_gap) {
    s32 defender_x, defender_y;
    s32 gap_x, gap_y, gap;
    if (defender_gap != NULL) *defender_gap = -1;
    if (!multiplayer_remote_target_pose_valid || multiplayer_remote_target_pose.map != map ||
        now_ms < multiplayer_remote_target_pose.received_ms)
        return MULTIPLAYER_RAIDER_VISUAL_BASE_LEAD;
    if (now_ms - multiplayer_remote_target_pose.received_ms > MULTIPLAYER_TARGET_STALE_MS ||
        !multiplayer_remote_target_sample(map, now_ms, &defender_x, &defender_y)) {
        s32 uncertain_cap = network_cap / 2;
        if (uncertain_cap > MULTIPLAYER_RAIDER_VISUAL_MAX_OFFSET / 2)
            uncertain_cap = MULTIPLAYER_RAIDER_VISUAL_MAX_OFFSET / 2;
        if (uncertain_cap < MULTIPLAYER_RAIDER_VISUAL_BASE_LEAD)
            uncertain_cap = MULTIPLAYER_RAIDER_VISUAL_BASE_LEAD;
        return uncertain_cap;
    }
    gap_x = abs(defender_x - authority_x);
    gap_y = abs(defender_y - authority_y);
    gap = gap_x > gap_y ? gap_x : gap_y;
    if (defender_gap != NULL) *defender_gap = gap;
    if (gap <= MULTIPLAYER_RAIDER_VISUAL_LEAD_END_GAP) return 0;
    if (gap >= MULTIPLAYER_RAIDER_VISUAL_LEAD_START_GAP)
        return network_cap;
    return (gap - MULTIPLAYER_RAIDER_VISUAL_LEAD_END_GAP) *
           network_cap /
           (MULTIPLAYER_RAIDER_VISUAL_LEAD_START_GAP - MULTIPLAYER_RAIDER_VISUAL_LEAD_END_GAP);
}

static void multiplayer_raider_visual_reset(s32 map, s32 x, s32 y) {
    multiplayer_raider_visual_x = x;
    multiplayer_raider_visual_y = y;
    multiplayer_raider_visual_map = map;
    multiplayer_raider_visual_valid = 1;
    multiplayer_raider_visual_render_cap = MULTIPLAYER_RAIDER_VISUAL_BASE_LEAD;
    multiplayer_raider_visual_last_ms = 0;
    multiplayer_raider_visual_fraction = 0;
}

static void multiplayer_raider_visual_update(s32 map, s32 authority_x, s32 authority_y,
                                              s32 predicted_x, s32 predicted_y, Uint64 now_ms,
                                              int snap, s32 lead_cap) {
    Uint64 elapsed_ms;
    uint32_t step;
    s32 dx, dy;
    multiplayer_raider_visual_render_cap = lead_cap;
    multiplayer_clamp_visual_lead(predicted_x, predicted_y, authority_x, authority_y,
                                  lead_cap, &predicted_x, &predicted_y);
    if (snap || !multiplayer_raider_visual_valid || multiplayer_raider_visual_map != map) {
        multiplayer_raider_visual_reset(map, predicted_x, predicted_y);
        multiplayer_raider_visual_render_cap = lead_cap;
        return;
    }
    elapsed_ms = multiplayer_raider_visual_last_ms == 0
        ? 0 : now_ms - multiplayer_raider_visual_last_ms;
    if (elapsed_ms > 100) elapsed_ms = 100;
    multiplayer_raider_visual_fraction +=
        (uint32_t)elapsed_ms * MULTIPLAYER_RAIDER_VISUAL_SMOOTHING_RATE;
    step = multiplayer_raider_visual_fraction / 1000;
    multiplayer_raider_visual_fraction %= 1000;
    if (step > 8) {
        step = 8;
        multiplayer_raider_visual_fraction = 0;
    }
    dx = predicted_x - multiplayer_raider_visual_x;
    dy = predicted_y - multiplayer_raider_visual_y;
    if (dx > (s32)step) dx = (s32)step;
    if (dx < -(s32)step) dx = -(s32)step;
    if (dy > (s32)step) dy = (s32)step;
    if (dy < -(s32)step) dy = -(s32)step;
    multiplayer_raider_visual_x += dx;
    multiplayer_raider_visual_y += dy;
    multiplayer_clamp_visual_lead(multiplayer_raider_visual_x, multiplayer_raider_visual_y,
                                  authority_x, authority_y, lead_cap,
                                  &multiplayer_raider_visual_x, &multiplayer_raider_visual_y);
    multiplayer_raider_visual_map = map;
    multiplayer_raider_visual_last_ms = now_ms;
}

static void multiplayer_actor_position_smooth(FieldstgActor *actor, s32 target_x, s32 target_y,
                                               Uint64 now_ms, int snap,
                                               Uint64 *last_render_ms, uint32_t *render_fraction) {
    Uint64 elapsed_ms;
    uint32_t step;
    s32 dx, dy;
    if (snap || *last_render_ms == 0) {
        actor->pixel_pos.x = target_x;
        actor->pixel_pos.y = target_y;
        *render_fraction = 0;
    } else {
        elapsed_ms = now_ms - *last_render_ms;
        if (elapsed_ms > 100) elapsed_ms = 100;
        *render_fraction +=
            (uint32_t)elapsed_ms * MULTIPLAYER_TARGET_SMOOTHING_RATE;
        step = *render_fraction / 1000;
        *render_fraction %= 1000;
        if (step > MULTIPLAYER_TARGET_MAX_STEP) {
            step = MULTIPLAYER_TARGET_MAX_STEP;
            *render_fraction = 0;
        }
        dx = target_x - actor->pixel_pos.x;
        dy = target_y - actor->pixel_pos.y;
        if (dx > (s32)step) dx = (s32)step;
        if (dx < -(s32)step) dx = -(s32)step;
        if (dy > (s32)step) dy = (s32)step;
        if (dy < -(s32)step) dy = -(s32)step;
        actor->pixel_pos.x += dx;
        actor->pixel_pos.y += dy;
    }
    *last_render_ms = now_ms;
    actor->pos.x = actor->pixel_pos.x << 8;
    actor->pos.y = actor->pixel_pos.y << 8;
}

static void multiplayer_remote_target_update(FieldstgActor *player, s32 map) {
    static FieldstgPlacedActor placed;
    u8 used_vram[20] = { 0 };
    s32 i, vram_place = -1;
    s32 render_x, render_y;
    s32 target_step;
    Uint64 now_ms, target_age_ms;
    int moving, target_stale, created = 0;

    if (multiplayer_remote_target_actor != NULL && multiplayer_remote_target_actor_map != map) {
        /* The map loader replaced the old field heap. Never touch the old actor pointer. */
        multiplayer_remote_target_actor = NULL;
        multiplayer_remote_target_actor_map = RAIDER_MAP_UNUSED;
        multiplayer_remote_target_render_reset();
    }
    if (!multiplayer_remote_target_pose_valid || multiplayer_remote_phase != DW3_MP_PHASE_FIELD ||
        multiplayer_remote_target_pose.map != map) {
        if (multiplayer_remote_target_actor != NULL && multiplayer_remote_target_actor_map == map)
            heap_objects.stop((Object *)multiplayer_remote_target_actor);
        multiplayer_remote_target_actor = NULL;
        multiplayer_remote_target_actor_map = RAIDER_MAP_UNUSED;
        multiplayer_remote_target_render_reset();
        return;
    }
    now_ms = SDL_GetTicks();
    target_age_ms = now_ms - multiplayer_remote_target_pose.received_ms;
    target_stale = target_age_ms > MULTIPLAYER_TARGET_STALE_MS;
    render_x = multiplayer_remote_target_pose.x;
    render_y = multiplayer_remote_target_pose.y;
    if (target_stale && multiplayer_remote_target_actor != NULL) {
        /* Hold the last rendered position through a packet gap; ease toward the resumed stream. */
        render_x = multiplayer_remote_target_actor->pixel_pos.x;
        render_y = multiplayer_remote_target_actor->pixel_pos.y;
    } else if (!multiplayer_remote_target_sample(map, now_ms, &render_x, &render_y)) {
        return;
    }
    if (target_stale) {
        moving = 0;
        target_step = 1;
    } else {
        moving = multiplayer_remote_target_is_moving(now_ms);
        target_step = multiplayer_remote_target_pose.has_actor_step
            ? multiplayer_remote_target_pose.actor_step : (moving ? 2 : 1);
        if (target_step < 1 || target_step > 3) target_step = moving ? 2 : 1;
        moving = target_step == 2 || target_step == 3;
    }
    if (render_x < 0) render_x = 0;
    if (render_x > 32767) render_x = 32767;
    if (render_y < 0) render_y = 0;
    if (render_y > 32767) render_y = 32767;
    if (multiplayer_remote_target_actor != NULL &&
        multiplayer_remote_target_actor->base.key1 != multiplayer_remote_target_pose.actor_id) {
        heap_objects.stop((Object *)multiplayer_remote_target_actor);
        multiplayer_remote_target_actor = NULL;
        multiplayer_remote_target_actor_map = RAIDER_MAP_UNUSED;
        multiplayer_remote_target_render_reset();
    }
    if (multiplayer_remote_target_actor == NULL) {
        if (fieldstg_stage.vram_places == NULL || player == NULL) return;
        for (i = 0; i < 100; i++) {
            Object *object = heap_objects.objects[i];
            if (object != NULL && object->kind == 5) {
                FieldstgActor *actor = (FieldstgActor *)object;
                ptrdiff_t place;
                if (actor->vram == NULL) continue;
                place = actor->vram - (fieldstg_stage.vram_places + 2);
                if (place >= 0 && place < 20) used_vram[place] = 1;
            }
        }
        for (i = 0; i < PLAYER_RAIDER_VRAM_SCAN_LIMIT; i++) {
            FieldstgVramPlace *place = &fieldstg_stage.vram_places[i + 2];
            if (!used_vram[i] && (place->tpage_x != 0 || place->image_x != 0)) {
                vram_place = i;
                break;
            }
        }
        if (vram_place < 0) {
            port_log("multiplayer: no free field sprite VRAM place for Defender avatar on map 0x%X", map);
            return;
        }
        memset(&placed, 0, sizeof(placed));
        placed.id = (s16)multiplayer_remote_target_pose.actor_id;
        placed.vram_place = (s16)vram_place;
        placed.x = (s16)render_x;
        placed.y = (s16)render_y;
        placed.dir = (s16)multiplayer_remote_target_pose.direction;
        multiplayer_remote_target_actor = fieldstg_actor_create(placed.id, 1, vram_place, &placed);
        if (multiplayer_remote_target_actor == NULL) return;
        multiplayer_remote_target_actor_map = map;
        multiplayer_remote_target_actor->base.key2 = 1;
        created = 1;
        port_log("multiplayer: Defender avatar proxy created on map 0x%X (actor=%d vram_place=%d)",
                 map, placed.id, vram_place);
    }
    multiplayer_remote_target_actor->dir = multiplayer_remote_target_pose.direction;
    multiplayer_remote_target_actor->depth = player->depth;
    multiplayer_remote_target_actor->walk = moving;
    if (multiplayer_remote_target_actor->base.step != target_step)
        object_set_step((Object *)multiplayer_remote_target_actor, target_step);
    multiplayer_remote_target_actor = (FieldstgActor *)heap_objects.try_run((Object *)multiplayer_remote_target_actor);
    if (multiplayer_remote_target_actor == NULL) {
        multiplayer_remote_target_actor_map = RAIDER_MAP_UNUSED;
        multiplayer_remote_target_render_reset();
        return;
    }
    multiplayer_actor_position_smooth(multiplayer_remote_target_actor, render_x, render_y, now_ms, created,
                                       &multiplayer_remote_target_last_render_ms,
                                       &multiplayer_remote_target_render_fraction);
    if (multiplayer_last_target_diag_ms == 0 || now_ms - multiplayer_last_target_diag_ms >= 2000) {
        port_log("multiplayer: Defender proxy target=%d,%d render=%d,%d proxy=%d,%d age=%u step=%d stale=%d",
                 multiplayer_remote_target_pose.x, multiplayer_remote_target_pose.y, render_x, render_y,
                 multiplayer_remote_target_actor->pixel_pos.x, multiplayer_remote_target_actor->pixel_pos.y,
                 (u32)target_age_ms, target_step, target_stale);
        multiplayer_last_target_diag_ms = now_ms;
    }
}

static void multiplayer_remote_target_clear_actor(void) {
    s32 map = gamestate_data.funcs.get_map != NULL ? gamestate_data.funcs.get_map() : RAIDER_MAP_UNUSED;
    if (multiplayer_remote_target_actor != NULL && multiplayer_remote_target_actor_map == map)
        heap_objects.stop((Object *)multiplayer_remote_target_actor);
    multiplayer_remote_target_actor = NULL;
    multiplayer_remote_target_actor_map = RAIDER_MAP_UNUSED;
    multiplayer_remote_target_render_reset();
}

static int multiplayer_local_actor_is_live(FieldstgActor *actor) {
    s32 i;
    if (actor == NULL) return 0;
    for (i = 0; i < 100; i++) {
        if (heap_objects.objects[i] == (Object *)actor && heap_objects.objects[i]->kind == 5) return 1;
    }
    return 0;
}

static void multiplayer_restore_local_raider_avatar(void) {
    FieldstgActor *actor = multiplayer_local_raider_avatar.actor;
    if (multiplayer_local_raider_avatar.active && multiplayer_local_actor_is_live(actor)) {
        actor->control = multiplayer_local_raider_avatar.control;
        actor->speed = multiplayer_local_raider_avatar.speed;
    }
    memset(&multiplayer_local_raider_avatar, 0, sizeof(multiplayer_local_raider_avatar));
    multiplayer_local_raider_avatar.map = RAIDER_MAP_UNUSED;
}

/* A closed peer must not leave its field actor, remote proxy, or movement history
 * behind. Only call this while FIELDSTG owns the current heap; battle teardown has
 * a separate model-slot path because it has already replaced the field heap. */
static void multiplayer_field_disconnect_cleanup(const char *reason) {
    s32 map = gamestate_data.funcs.get_map != NULL ? gamestate_data.funcs.get_map() : RAIDER_MAP_UNUSED;
    if (player_raider.actor != NULL) {
        if (player_raider.map == map) player_raider_remove_actor();
        else player_raider.actor = NULL;
    }
    if (player_raider_notice != NULL) {
        if (player_raider.map == map) raider_notice_stop(&player_raider_notice);
        player_raider_notice = NULL;
        player_raider_notice_ticks = 0;
    }
    player_raider_role_notice_active = 0;
    multiplayer_remote_target_clear_actor();
    multiplayer_restore_local_raider_avatar();

    player_raider_session = 0;
    player_raider.active = 0;
    player_raider.target = NULL;
    player_raider.map_rejoin_pending = 0;
    player_raider.battle_paused = 0;
    player_raider_pad_dir = 0;
    player_raider_input_ticks = 0;
    player_raider.map = map;
    multiplayer_remote_pose_valid = 0;
    multiplayer_remote_pose_history_clear();
    multiplayer_remote_target_pose_valid = 0;
    multiplayer_remote_target_history_clear();
    multiplayer_remote_target_pose_logged = 0;
    multiplayer_remote_spawn_sync_pending = 0;
    multiplayer_last_raider_prediction_diag_ms = 0;
    multiplayer_last_target_diag_ms = 0;
    multiplayer_last_authority_diag_ms = 0;
    multiplayer_next_input_sequence = 1;
    multiplayer_latest_input_sequence = 0;
    multiplayer_last_input_sequence = 0;
    multiplayer_have_input_sequence = 0;
    multiplayer_remote_rejoin_map = RAIDER_MAP_UNUSED;
    multiplayer_remote_rejoin_requested_map = RAIDER_MAP_UNUSED;
    multiplayer_remote_rejoin_pose_ready = 0;
    multiplayer_field_peer_disconnect_cleanup_pending = 0;
    multiplayer_raider_visual_valid = 0;
    multiplayer_raider_visual_map = RAIDER_MAP_UNUSED;
    multiplayer_input_history_clear();
    port_log("multiplayer: cleared field entities and pose state after %s", reason);
}

static void multiplayer_raider_capture_origin(s32 map) {
    FieldstgActor *actor;
    if (multiplayer_role_defender || multiplayer_raider_origin_valid || map < 0) return;
    actor = (FieldstgActor *)heap_objects.find(5, -1, 0);
    if (actor == NULL) return;
    multiplayer_raider_origin_map = map;
    multiplayer_raider_origin_x = actor->pixel_pos.x;
    multiplayer_raider_origin_y = actor->pixel_pos.y;
    multiplayer_raider_origin_direction = actor->dir;
    multiplayer_raider_origin_valid = 1;
    multiplayer_raider_return_as_defender = 0;
    port_log("multiplayer: saved Raider origin map 0x%X at %d,%d", map,
             multiplayer_raider_origin_x, multiplayer_raider_origin_y);
}

static void multiplayer_raider_request_origin_return(const char *reason) {
    if (multiplayer_role_defender || !multiplayer_raider_origin_valid) return;
    multiplayer_raider_origin_return_pending = 1;
    multiplayer_raider_origin_return_requested = 0;
    port_log("multiplayer: Raider will return to original map 0x%X",
             multiplayer_raider_origin_map);
    if (reason != NULL)
        port_log("multiplayer: Raider origin return triggered by %s", reason);
}

/* A Raider follows the Defender's map during a match. Restore the local field location before
 * matchmaking retries after the session ends. Return 1 while a map transition is pending. */
static int multiplayer_raider_restore_origin(s32 map) {
    FieldstgActor *actor;
    int change_to_defender;
    if (!multiplayer_raider_origin_return_pending) return 0;
    if (!multiplayer_raider_origin_valid) {
        multiplayer_raider_origin_return_pending = 0;
        multiplayer_raider_origin_return_requested = 0;
        return 0;
    }
    if (fieldstg_stage.menu_open || fieldstg_stage.event_running || fieldstg_stage.battle_starting ||
        fieldstg_stage.title_shown || fieldstg_stage.actor_busy) return 1;
    actor = (FieldstgActor *)heap_objects.find(5, -1, 0);
    if (actor == NULL) return 1;
    multiplayer_restore_local_raider_avatar();
    if (player_raider_notice != NULL) {
        if (player_raider.map == map) raider_notice_stop(&player_raider_notice);
        player_raider_notice = NULL;
        player_raider_notice_ticks = 0;
    }
    player_raider.active = 0;
    player_raider.target = NULL;
    if (map != multiplayer_raider_origin_map) {
        if (!multiplayer_raider_origin_return_requested) {
            multiplayer_raider_origin_return_requested = 1;
            port_log("multiplayer: Raider returning to original map 0x%X at %d,%d",
                     multiplayer_raider_origin_map, multiplayer_raider_origin_x, multiplayer_raider_origin_y);
            fieldstg_goto_map(multiplayer_raider_origin_map, -1,
                              multiplayer_raider_origin_x << 8, multiplayer_raider_origin_y << 8,
                              multiplayer_raider_origin_direction);
        }
        return 1;
    }
    actor->pixel_pos.x = multiplayer_raider_origin_x;
    actor->pixel_pos.y = multiplayer_raider_origin_y;
    actor->pos.x = actor->pixel_pos.x << 8;
    actor->pos.y = actor->pixel_pos.y << 8;
    actor->dir = multiplayer_raider_origin_direction;
    port_log("multiplayer: Raider restored to original position %d,%d on map 0x%X",
             actor->pixel_pos.x, actor->pixel_pos.y, map);
    multiplayer_raider_origin_map = RAIDER_MAP_UNUSED;
    multiplayer_raider_origin_valid = 0;
    multiplayer_raider_origin_return_pending = 0;
    multiplayer_raider_origin_return_requested = 0;
    change_to_defender = multiplayer_raider_return_as_defender;
    multiplayer_raider_return_as_defender = 0;
    /* The completed visit must not reuse the old Defender target after the local
     * Raider reaches its own map. Drop its field proxy and close this pairing so
     * the Defender removes the finished Red Ghost and both roles can requeue. */
    multiplayer_field_disconnect_cleanup("completed Raider origin return");
    multiplayer_stop();
    if (change_to_defender) {
        multiplayer_role_defender = 1;
        multiplayer_role_known = 1;
        multiplayer_boot_checked = 0;
        port_log("multiplayer: Raider battle finished; returned to origin as Defender (press L2 to select Raider)");
        multiplayer_role_notice_show(map);
    }
    return 0;
}

static void multiplayer_local_raider_control(FieldstgActor *actor) {
    s32 direction;
    if (actor == NULL) return;
    if (!player_raider_session || !multiplayer_started || !multiplayer_matched) {
        multiplayer_restore_local_raider_avatar();
        return;
    }
    actor->walk = 0;
    if (multiplayer_remote_phase != DW3_MP_PHASE_FIELD) {
        /* The Defender can pause field simulation for a battle, event, or safe-area transition.
         * Do not locally predict movement while that authoritative actor is suspended. */
        fieldstg_actor_set_move(actor, 0);
        return;
    }
    direction = (pad_state.get_held(0) >> 4) & 0xF;
    fieldstg_actor_set_move(actor, direction);
}

static void multiplayer_use_local_raider_avatar(FieldstgActor *actor, s32 map) {
    if (multiplayer_local_raider_avatar.active &&
        (multiplayer_local_raider_avatar.actor != actor || multiplayer_local_raider_avatar.map != map))
        multiplayer_restore_local_raider_avatar();
    if (!multiplayer_local_raider_avatar.active) {
        multiplayer_local_raider_avatar.actor = actor;
        multiplayer_local_raider_avatar.map = map;
        multiplayer_local_raider_avatar.control = actor->control;
        multiplayer_local_raider_avatar.speed = actor->speed;
        multiplayer_local_raider_avatar.active = 1;
        port_log("multiplayer: using local player actor as Raider Red Ghost on map 0x%X", map);
        port_log("multiplayer: local Raider movement profile id=%d type=%d speed=%d size=%d,%d",
                 actor->base.key1, actor->base.key2, actor->speed, actor->width, actor->height);
        if (player_raider_notice == NULL) {
            raider_notice_open_variant(&player_raider_notice, &player_raider_notice_ticks,
                                       "CONNECTING TO TARGET", 1);
            player_raider_notice_connecting = 1;
            player_raider_notice_join_prompt = 0;
            player_raider_invite_label[0] = '\0';
        }
    }
    /* Actor ID 2 already selects the Red Ghost field animations in FIELDSTG. Leave its sprite and animation
     * cursor to the engine; replacing the file here can reload a script with the previous actor animation index. */
    actor->control = multiplayer_local_raider_control;
}

static int multiplayer_defender_in_hunt_cancel_state(void) {
    s32 map;
    FieldstgActor *player;
    if (!multiplayer_role_known || !multiplayer_role_defender || gamestate_data.funcs.get_map == NULL) return 0;
    map = gamestate_data.funcs.get_map();
    if (port_inn_save_screen(map) != 0) return 1;
    player = (FieldstgActor *)heap_objects.find(5, -1, 0);
    return player != NULL && player->base.key1 == 0x147;
}

static void multiplayer_boot(void) {
    const char *url, *role;
    if (multiplayer_defender_safe_cancel_pending) return;
    if (multiplayer_defender_safe_requeue_blocked && multiplayer_role_defender) {
        if (fieldstg_stage.event_running || fieldstg_stage.battle_starting || fieldstg_stage.actor_busy ||
            multiplayer_defender_in_hunt_cancel_state()) return;
        multiplayer_defender_safe_requeue_blocked = 0;
        port_log("multiplayer: Defender left Inn/Submarimon; matchmaking is available again");
    }
    if (multiplayer_boot_checked || multiplayer_raider_origin_return_pending) return;
    if (SDL_GetTicks() < multiplayer_retry_after_ms) return;
    multiplayer_boot_checked = 1;
#if defined(__ANDROID__) || defined(_WIN32)
    /* Android and Windows clients use the configured VPS directly; their launchers do not supply a URL. */
    url = DW3_EMBEDDED_MP_SERVER_URL;
#else
    url = getenv("DW3_MP_SERVER");
#endif
    /* The launcher starts each game as Defender. L2 changes this in-memory role;
     * do not reread DW3_MP_ROLE here because Windows SDL and the game's CRT can
     * expose different environment copies after a runtime environment update. */
    role = multiplayer_role_defender ? "defender" : "raider";
    multiplayer_role_known = 1;
    if (url == NULL || url[0] == '\0') return;
    if (strlen(url) >= sizeof(multiplayer_server_url)) {
        port_log("multiplayer: server address is too long");
        return;
    }
    snprintf(multiplayer_server_url, sizeof(multiplayer_server_url), "%s", url);
    multiplayer_started = dw3_mp_transport_start(url, role, multiplayer_resume_token);
    if (!multiplayer_started) {
        port_log("multiplayer: could not start transport; retrying");
        multiplayer_boot_checked = 0;
        multiplayer_retry_after_ms = SDL_GetTicks() + 5000;
    }
    else {
        port_log("multiplayer: matchmaking as %s", role);
    }
}

int def_multiplayer_raider_active(void) {
    return multiplayer_role_known && multiplayer_started && multiplayer_matched && !multiplayer_role_defender &&
           player_raider_session;
}

int def_multiplayer_pause_locked(void) {
    return multiplayer_matched;
}

/* A selected Raider is a remote-only field role: block world interactions before pairing, at the join prompt,
 * and throughout the Defender's world visit. */
int def_multiplayer_raider_interactions_blocked(void) {
    return multiplayer_role_known && !multiplayer_role_defender;
}

static void multiplayer_role_notice_show(s32 map) {
    const char *label = multiplayer_role_defender ? "YOU ARE DEFENDER" : "YOU ARE RAIDER";
    if (player_raider_notice != NULL) {
        if (player_raider.map == map) raider_notice_stop(&player_raider_notice);
        else player_raider_notice = NULL;
    }
    player_raider.map = map;
    player_raider_notice_ticks = 0;
    player_raider_notice_connecting = 0;
    player_raider_notice_join_prompt = 0;
    player_raider_invite_label[0] = '\0';
    raider_notice_open_bottom(&player_raider_notice, &player_raider_notice_ticks, label);
    if (player_raider_notice != NULL) {
        player_raider_notice_blue = multiplayer_role_defender;
        player_raider_notice_ticks = records_60hz ? 120 : 100;
    }
    player_raider_role_notice_active = player_raider_notice != NULL;
}

static int multiplayer_role_has_unaccepted_offer(void) {
    return !multiplayer_role_defender && multiplayer_matched && multiplayer_join_offer_pending &&
        !multiplayer_join_accepted && !multiplayer_battle_setup && !multiplayer_battle_active &&
        !multiplayer_battle_engine_active && !player_raider_session &&
        !multiplayer_raider_origin_return_pending;
}

static int multiplayer_role_can_toggle(void) {
    return multiplayer_role_has_unaccepted_offer() ||
        (!multiplayer_matched && !multiplayer_join_offer_pending && !multiplayer_join_accepted &&
         !player_raider_session && !multiplayer_battle_setup && !multiplayer_battle_engine_active &&
         !multiplayer_raider_origin_valid && !multiplayer_raider_origin_return_pending);
}

static void multiplayer_role_toggle(s32 map) {
    int cancel_unaccepted_offer = multiplayer_role_has_unaccepted_offer();
    if (multiplayer_role_can_toggle()) {
        int defender = !multiplayer_role_defender;
        const char *role = defender ? "defender" : "raider";
        if (multiplayer_started) multiplayer_stop();
        if (cancel_unaccepted_offer) {
            /* MATCH_READY arrives before the Raider accepts with A. It captures a provisional origin,
             * which must not survive canceling the offer and returning to Defender role. */
            multiplayer_raider_origin_map = RAIDER_MAP_UNUSED;
            multiplayer_raider_origin_valid = 0;
            multiplayer_raider_origin_return_pending = 0;
            multiplayer_raider_origin_return_requested = 0;
            multiplayer_raider_return_as_defender = 0;
            port_log("multiplayer: Raider canceled an unaccepted target offer with L2");
        }
        multiplayer_role_defender = defender;
        multiplayer_role_known = 1;
        multiplayer_boot_checked = 0;
        multiplayer_retry_after_ms = 0;
        port_log("multiplayer: switched field role to %s", role);
        multiplayer_boot();
    } else {
        port_log("multiplayer: role switch ignored while joining or an active match is in progress");
    }
    multiplayer_role_notice_show(map);
}

int def_multiplayer_raider_is_remote_target_actor(const void *actor) {
    return actor != NULL && actor == multiplayer_remote_target_actor;
}

static int multiplayer_battle_disconnect_before_first_turn(void) {
    return multiplayer_battle_engine_active && !multiplayer_battle_setup &&
        multiplayer_battle_turn_id == 0 && !multiplayer_battle_pending_turn &&
        !multiplayer_battle_pending_command && !multiplayer_battle_pending_outgoing_turn &&
        !multiplayer_battle_local_command_sent && !multiplayer_battle_waiting_for_commit_ack &&
        !multiplayer_battle_pending_commit_ack && !multiplayer_battle_pending_commit;
}

static void multiplayer_battle_abort_disconnected_start(const char *source) {
    multiplayer_battle_active = 0;
    multiplayer_battle_suspended = 0;
    multiplayer_battle_peer_disconnected = 0;
    multiplayer_battle_disconnect_deferred = 0;
    multiplayer_battle_disconnect_expired = 1;
    multiplayer_battle_abort_pending = 1;
    multiplayer_battle_abort_event_queued = 0;
    multiplayer_battle_grace_deadline_ms = 0;
    multiplayer_battle_input_lock(1);
    port_log("multiplayer: %s disconnected before first PvP turn; aborting battle transition without a winner",
             source != NULL ? source : "peer");
}

static void multiplayer_poll(void) {
    char text[DW3_MP_FRAME_MAX + 1];
    Dw3MpControl control;
    int n;
    if (multiplayer_battle_close_pending && SDL_GetTicks() >= multiplayer_battle_close_deadline_ms) {
        multiplayer_battle_close_pending = 0;
        multiplayer_stop();
    }
    if (!multiplayer_started) return;
    if (multiplayer_matched && multiplayer_udp_ready_logged && !dw3_mp_transport_udp_ready()) {
        multiplayer_udp_ready_logged = 0;
        multiplayer_udp_fallback_logged = 1;
        multiplayer_udp_started_ms = SDL_GetTicks();
        port_log("multiplayer: movement UDP acknowledgement lost; switching to TCP fallback");
    } else if (multiplayer_matched && !multiplayer_udp_ready_logged && dw3_mp_transport_udp_ready()) {
        multiplayer_udp_ready_logged = 1;
        multiplayer_udp_fallback_logged = 0;
        port_log("multiplayer: movement UDP relay ready; battle/control remains on TCP");
    } else if (multiplayer_matched && !multiplayer_udp_ready_logged && !multiplayer_udp_fallback_logged &&
               multiplayer_udp_started_ms != 0 && SDL_GetTicks() - multiplayer_udp_started_ms >= 5000) {
        multiplayer_udp_fallback_logged = 1;
        port_log("multiplayer: movement UDP not ready after 5s; continuing over TCP");
    }
    while ((n = dw3_mp_transport_poll(text, sizeof(text))) > 0) {
        if (dw3_mp_parse_frame(text, (size_t)n, &control) != 0) {
            if ((size_t)n < sizeof(text)) {
                text[n] = '\0';
                if (strstr(text, "raid.battle.commit") != NULL)
                    port_log("multiplayer: rejected malformed battle commit frame bytes=%d", n);
            }
            continue;
        }
        if (control.kind == DW3_MP_CONTROL_MATCH_READY) {
            /* Keep local speed settings until the Raider accepts the offer with the mapped confirm button. */
            multiplayer_transition_loading_boost_set(0);
            port_multiplayer_speed_lock(0);
            if (multiplayer_role_defender || !multiplayer_raider_origin_return_pending) {
                multiplayer_raider_origin_map = RAIDER_MAP_UNUSED;
                multiplayer_raider_origin_valid = 0;
                multiplayer_raider_origin_return_pending = 0;
                multiplayer_raider_origin_return_requested = 0;
                if (!multiplayer_role_defender && gamestate_data.funcs.get_map != NULL)
                    multiplayer_raider_capture_origin(gamestate_data.funcs.get_map());
            } else {
                port_log("multiplayer: preserving pending Raider origin return while new match is ready");
            }
            memcpy(multiplayer_resume_token, control.resume_token, sizeof(multiplayer_resume_token));
            multiplayer_udp_ready_logged = 0;
            multiplayer_udp_fallback_logged = 0;
            multiplayer_udp_started_ms = SDL_GetTicks();
            if (!dw3_mp_transport_udp_start(multiplayer_server_url,
                    multiplayer_role_defender ? "defender" : "raider",
                    multiplayer_resume_token, control.udp_port))
                port_log("multiplayer: movement UDP startup unavailable; continuing over TCP");
            multiplayer_battle_engine_active = 0;
            multiplayer_battle_handshake_reset();
            multiplayer_battle_active = 0;
            multiplayer_battle_suspended = 0;
            multiplayer_battle_peer_disconnected = 0;
            multiplayer_battle_abort_pending = 0;
            multiplayer_battle_disconnect_expired = 0;
            multiplayer_battle_abort_event_queued = 0;
            multiplayer_battle_grace_deadline_ms = 0;
            multiplayer_matched = 1;
            multiplayer_pause_hotkey_lock(1);
            multiplayer_join_offer_pending = !multiplayer_role_defender;
            multiplayer_join_accepted = 0;
            multiplayer_remote_state_map = RAIDER_MAP_UNUSED;
            multiplayer_frame = 0;
            multiplayer_have_remote_input_frame = 0;
            multiplayer_have_remote_state_frame = 0;
            multiplayer_have_remote_pose_frame = 0;
            multiplayer_have_remote_target_frame = 0;
            multiplayer_remote_phase = DW3_MP_PHASE_FIELD;
            multiplayer_remote_pose_valid = 0;
            multiplayer_remote_pose_history_clear();
            multiplayer_last_raider_prediction_diag_ms = 0;
            multiplayer_remote_spawn_sync_pending = 0;
            multiplayer_raider_visual_valid = 0;
            multiplayer_raider_visual_map = RAIDER_MAP_UNUSED;
            multiplayer_raider_visual_render_cap = MULTIPLAYER_RAIDER_VISUAL_BASE_LEAD;
            multiplayer_raider_visual_last_ms = 0;
            multiplayer_raider_visual_fraction = 0;
            multiplayer_next_input_sequence = 1;
            multiplayer_latest_input_sequence = 0;
            multiplayer_last_input_sequence = 0;
            multiplayer_have_input_sequence = 0;
            multiplayer_last_authority_diag_ms = 0;
            multiplayer_last_target_diag_ms = 0;
            multiplayer_input_history_clear();
            multiplayer_remote_target_pose_valid = 0;
            multiplayer_remote_target_history_clear();
            multiplayer_remote_target_pose_logged = 0;
            multiplayer_remote_rejoin_map = RAIDER_MAP_UNUSED;
            multiplayer_remote_rejoin_requested_map = RAIDER_MAP_UNUSED;
            multiplayer_remote_rejoin_pose_ready = 0;
            multiplayer_remote_target_clear_actor();
            multiplayer_last_state_map = RAIDER_MAP_UNUSED;
            multiplayer_last_state = DW3_MP_PHASE_INVALID;
            if (multiplayer_role_defender && gamestate_data.funcs.get_map != NULL)
                raider_suppress_for_player_raider(gamestate_data.funcs.get_map());
            port_log("multiplayer: offered match with %s; waiting for Raider confirmation", control.role);
        } else if (control.kind == DW3_MP_CONTROL_MATCH_WAITING) {
            if (!multiplayer_role_defender)
                port_log("multiplayer: Raider is waiting in the matchmaking queue");
        } else if (control.kind == DW3_MP_CONTROL_MATCH_RESUMED) {
            multiplayer_matched = 1;
            multiplayer_pause_hotkey_lock(1);
            multiplayer_join_offer_pending = 0;
            multiplayer_join_accepted = 1;
            multiplayer_udp_ready_logged = 0;
            multiplayer_udp_fallback_logged = 0;
            multiplayer_udp_started_ms = SDL_GetTicks();
            if (multiplayer_resume_token[0] != '\0' &&
                !dw3_mp_transport_udp_start(multiplayer_server_url,
                    multiplayer_role_defender ? "defender" : "raider",
                    multiplayer_resume_token, control.udp_port))
                port_log("multiplayer: resumed session without UDP movement; using TCP fallback");
            multiplayer_battle_suspended = 0;
            multiplayer_battle_peer_disconnected = 0;
            multiplayer_battle_grace_deadline_ms = 0;
            multiplayer_battle_disconnect_deferred = 0;
            multiplayer_battle_close_pending = 0;
            multiplayer_boot_checked = 1;
            multiplayer_remote_target_pose_valid = 0;
            multiplayer_remote_target_history_clear();
            multiplayer_remote_pose_valid = 0;
            multiplayer_remote_pose_history_clear();
            multiplayer_remote_spawn_sync_pending = 0;
            port_multiplayer_speed_lock(1);
            multiplayer_battle_input_lock(0);
            multiplayer_battle_sync_remote_model();
            if (!multiplayer_role_defender && multiplayer_battle_last_commit_ack_turn_id != 0) {
                /* The relay does not retain ACKs while the other peer is offline.
                 * Resend the last applied snapshot ACK after resume; the Defender
                 * ignores duplicates for turns it has already advanced past. */
                multiplayer_battle_pending_commit_ack_turn_id = multiplayer_battle_last_commit_ack_turn_id;
                multiplayer_battle_pending_commit_ack_id =
                    multiplayer_battle_last_applied_commit.commit_id;
                multiplayer_battle_pending_commit_ack = 1;
                multiplayer_battle_pending_ko_message_mask = 0;
                multiplayer_battle_hp_bar_sync_pending = 1;
                multiplayer_battle_commit_hp_bar_applied = 0;
                multiplayer_battle_commit_hp_bar_deadline_ms = 0;
                multiplayer_battle_commit_transfer_deadline_ms = 0;
                multiplayer_battle_commit_retry_ms = 0;
                port_log("multiplayer: re-queueing last applied commit ACK after resume turn=%u commitId=%u",
                         multiplayer_battle_last_commit_ack_turn_id,
                         multiplayer_battle_pending_commit_ack_id);
            }
            if (multiplayer_role_defender && multiplayer_battle_waiting_for_commit_ack)
                multiplayer_battle_commit_retry_ms = 0;
            port_log("multiplayer: resumed battle session with %s; keeping local battle state", control.role);
        } else if (control.kind == DW3_MP_CONTROL_PEER_DISCONNECTED) {
            if (multiplayer_battle_disconnect_before_first_turn()) {
                multiplayer_battle_abort_disconnected_start("peer");
                continue;
            }
            if (multiplayer_battle_active) {
                int grace = control.has_grace_seconds ? control.grace_seconds : 60;
                multiplayer_battle_peer_disconnected = 1;
                /* FIGHTSTG has replaced FIELDSTG's heap. Forget proxy pointers now,
                 * but defer stopping the pairing until the battle result returns us
                 * to FIELDSTG so its Red Ghost cannot be spawned again. */
                multiplayer_forget_field_proxy_after_battle_disconnect();
                multiplayer_battle_grace_deadline_ms = SDL_GetTicks() + (Uint64)grace * 1000;
                multiplayer_battle_suspended = 0;
                multiplayer_battle_disconnect_deferred = 0;
                multiplayer_battle_input_lock(0);
                port_log("multiplayer: peer left during battle; preserving slot=0x10 and continuing with 30-second turn skips; grace=%d seconds", grace);
                continue;
            }
            if (multiplayer_battle_engine_active && multiplayer_battle_setup) {
                multiplayer_battle_abort_pending = 1;
                multiplayer_battle_suspended = 0;
                multiplayer_battle_input_lock(1);
                port_log("multiplayer: peer left during battle setup; aborting without a defeat");
                continue;
            }
            if (multiplayer_battle_engine_active) {
                /* The result/map transition still owns FIGHTSTG's heap even though
                 * battle turns have ended. Do not run FIELDSTG cleanup here. */
                multiplayer_battle_peer_disconnected = 1;
                multiplayer_field_peer_disconnect_cleanup_pending = 1;
                multiplayer_forget_field_proxy_after_battle_disconnect();
                port_log("multiplayer: peer disconnected during battle result transition; deferring field cleanup until FIELDSTG resumes");
                continue;
            }
            port_log("multiplayer: peer disconnected; ending session");
            multiplayer_transition_loading_boost_set(0);
            multiplayer_field_disconnect_cleanup("peer disconnect");
            multiplayer_raider_request_origin_return("peer disconnect");
            if (multiplayer_role_defender) port_log("multiplayer: Defender reconnecting to matchmaking");
            multiplayer_stop();
        } else if (control.kind == DW3_MP_CONTROL_TRANSPORT_DISCONNECTED) {
            if (multiplayer_battle_disconnect_before_first_turn()) {
                multiplayer_battle_abort_disconnected_start("local transport");
                multiplayer_forget_field_proxy_after_battle_disconnect();
                if (multiplayer_started) dw3_mp_transport_stop();
                multiplayer_started = 0;
                multiplayer_boot_checked = 0;
                multiplayer_retry_after_ms = SDL_GetTicks() + 2000;
                continue;
            }
            if (multiplayer_battle_active) {
                if (!multiplayer_battle_suspended) {
                    multiplayer_battle_grace_deadline_ms = SDL_GetTicks() + 60000;
                    if (!multiplayer_role_defender && multiplayer_battle_pending_commit) {
                        multiplayer_battle_disconnect_deferred = 1;
                        multiplayer_battle_input_lock(1);
                        port_log("multiplayer: deferring local-transport pause until received commit is applied turn=%u grace=60 seconds",
                                 multiplayer_battle_commit.turn_id);
                        if (multiplayer_started) dw3_mp_transport_stop();
                        multiplayer_started = 0;
                        multiplayer_boot_checked = 0;
                        multiplayer_retry_after_ms = SDL_GetTicks() + 2000;
                        continue;
                    }
                    multiplayer_battle_suspended = 1;
                    port_log("multiplayer: local transport lost during battle; reconnect grace=60 seconds");
                }
                multiplayer_forget_field_proxy_after_battle_disconnect();
                multiplayer_battle_input_lock(1);
                if (multiplayer_started) dw3_mp_transport_stop();
                multiplayer_started = 0;
                multiplayer_boot_checked = 0;
                multiplayer_retry_after_ms = SDL_GetTicks() + 2000;
                continue;
            }
            if (multiplayer_battle_engine_active && multiplayer_battle_setup) {
                multiplayer_battle_abort_pending = 1;
                multiplayer_battle_suspended = 0;
                multiplayer_battle_input_lock(1);
                port_log("multiplayer: local transport lost during battle setup; aborting without a defeat");
                if (multiplayer_started) dw3_mp_transport_stop();
                multiplayer_started = 0;
                multiplayer_boot_checked = 1;
                continue;
            }
            if (multiplayer_battle_engine_active) {
                /* A disconnect can race the committed result's map transition.
                 * Preserve only a deferred field cleanup; the field heap is not
                 * safe to inspect until FIELDSTG resumes. */
                multiplayer_field_peer_disconnect_cleanup_pending = 1;
                multiplayer_forget_field_proxy_after_battle_disconnect();
                port_log("multiplayer: local transport disconnected during battle result transition; deferring field cleanup until FIELDSTG resumes");
                if (multiplayer_started) dw3_mp_transport_stop();
                multiplayer_started = 0;
                multiplayer_boot_checked = 0;
                multiplayer_retry_after_ms = SDL_GetTicks() + 2000;
                continue;
            }
            port_log("multiplayer: local transport disconnected; ending field session");
            multiplayer_transition_loading_boost_set(0);
            multiplayer_field_disconnect_cleanup("transport disconnect");
            multiplayer_raider_request_origin_return("local transport disconnect");
            multiplayer_stop();
        } else if (control.kind == DW3_MP_CONTROL_RAID_BATTLE_MESSAGE) {
            if (control.battle_kind == DW3_MP_BATTLE_MESSAGE_TIMER ||
                control.battle_kind == DW3_MP_BATTLE_MESSAGE_TIMEOUT) {
                int owner_defender = strcmp(control.role, "defender") == 0;
                if (!multiplayer_battle_engine_active || !multiplayer_battle_handshake_complete ||
                    multiplayer_battle_id != control.battle_id ||
                    multiplayer_battle_turn_id != control.turn_id ||
                    multiplayer_battle_turn_owner_defender != owner_defender) continue;
                if (control.battle_kind == DW3_MP_BATTLE_MESSAGE_TIMER) {
                    multiplayer_battle_turn_timer_active = control.has_turn_timer;
                    multiplayer_battle_turn_timer_deadline_ms = control.has_turn_timer
                        ? SDL_GetTicks() + (Uint64)control.turn_seconds_remaining * 1000 : 0;
                    multiplayer_battle_turn_timer_last_displayed = -1;
                    port_log("multiplayer: shared turn timer turn=%u owner=%s seconds=%d active=%d",
                             control.turn_id, control.role, control.turn_seconds_remaining,
                             control.has_turn_timer);
                } else {
                    multiplayer_battle_turn_timer_active = 0;
                    multiplayer_battle_turn_timer_deadline_ms = 0;
                    multiplayer_battle_turn_timeout_pending = 1;
                    multiplayer_battle_turn_timeout_owner_defender = owner_defender;
                    multiplayer_battle_turn_timeout_id = control.turn_id;
                    port_log("multiplayer: server timed out turn=%u owner=%s; both clients will skip this turn",
                             control.turn_id, control.role);
                }
                continue;
            }
            if (control.battle_kind == DW3_MP_BATTLE_MESSAGE_OFFER) {
                s32 current_map = gamestate_data.funcs.get_map != NULL
                    ? gamestate_data.funcs.get_map() : RAIDER_MAP_UNUSED;
                if (!multiplayer_role_defender && multiplayer_started && multiplayer_matched &&
                    multiplayer_join_accepted && !multiplayer_battle_engine_active && !multiplayer_battle_setup &&
                    control.sequence == 1 && control.map == current_map &&
                    control.battle_id != multiplayer_battle_id) {
                    multiplayer_battle_begin_setup(control.battle_id, control.map, 1, control.sequence);
                    port_log("multiplayer: received PvP contact offer battle=%u map=0x%X",
                             control.battle_id, control.map);
                } else {
                    port_log("multiplayer: ignored PvP offer battle=%u map=0x%X localMap=0x%X seq=%u matched=%d joined=%d setup=%d engine=%d current=%u",
                             control.battle_id, control.map, current_map, control.sequence,
                             multiplayer_matched, multiplayer_join_accepted, multiplayer_battle_setup,
                             multiplayer_battle_engine_active, multiplayer_battle_id);
                }
            } else if (control.battle_kind == DW3_MP_BATTLE_MESSAGE_ROSTER) {
                const char *expected_role = multiplayer_role_defender ? "raider" : "defender";
                int valid_roster = 1;
                uint32_t slot;
                if (!multiplayer_battle_setup || multiplayer_battle_id != control.battle_id ||
                    strcmp(control.battle_roster.role, expected_role) != 0 ||
                    (int32_t)(control.sequence - multiplayer_battle_receive_sequence) <= 0 ||
                    control.battle_roster.count == 0 ||
                    control.battle_roster.count > DW3_MP_BATTLE_PARTY_MAX) continue;
                for (slot = 0; slot < control.battle_roster.count; slot++) {
                    const Dw3MpBattleMember *member = &control.battle_roster.members[slot];
                    int is_debug_kimeramon = member->species == 237 && member->base_species == 237 &&
                        member->techniques[DW3_MP_BATTLE_TECHNIQUE_COUNT - 1] ==
                            MULTIPLAYER_DEBUG_KIMERAMON_ROSTER_MARKER;
                    int is_debug_imperialdramon_pm = member->species == 381 && member->base_species == 381 &&
                        member->techniques[DW3_MP_BATTLE_TECHNIQUE_COUNT - 1] ==
                            MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ROSTER_MARKER;
                    int has_debug_marker =
                        member->techniques[DW3_MP_BATTLE_TECHNIQUE_COUNT - 1] ==
                            MULTIPLAYER_DEBUG_KIMERAMON_ROSTER_MARKER ||
                        member->techniques[DW3_MP_BATTLE_TECHNIQUE_COUNT - 1] ==
                            MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ROSTER_MARKER;
                    if (member->species == 0 ||
                        (records_get_digimon_func(member->species) == NULL &&
                         !is_debug_kimeramon && !is_debug_imperialdramon_pm) ||
                        (has_debug_marker && !is_debug_kimeramon && !is_debug_imperialdramon_pm)) {
                        valid_roster = 0;
                        port_log("multiplayer: unsupported PvP roster slot=%u species=%d base=%d debug_marker=%d",
                                 slot, member->species, member->base_species,
                                 member->techniques[DW3_MP_BATTLE_TECHNIQUE_COUNT - 1]);
                        break;
                    }
                }
                if (!valid_roster) {
                    port_log("multiplayer: rejected PvP roster containing unsupported Digimon data");
                    {
                        char abort_frame[160];
                        uint32_t sequence = multiplayer_battle_next_send_sequence();
                        const char *role = multiplayer_role_defender ? "defender" : "raider";
                        if (dw3_mp_battle_abort_frame(control.battle_id, sequence, role, 2,
                                                      abort_frame, sizeof(abort_frame)) >= 0 &&
                            dw3_mp_transport_send(abort_frame)) {
                            multiplayer_battle_note_sent(sequence);
                            port_log("multiplayer: sent setup abort for unsupported roster battle=%u",
                                     control.battle_id);
                        }
                    }
                    multiplayer_battle_cancel_setup("unsupported opponent roster");
                    if (multiplayer_role_defender && gamestate_data.funcs.get_map != NULL)
                        multiplayer_send_state(gamestate_data.funcs.get_map(), DW3_MP_PHASE_FIELD);
                    continue;
                }
                multiplayer_battle_remote_roster = control.battle_roster;
                multiplayer_battle_remote_roster_received = 1;
                multiplayer_battle_receive_sequence = control.sequence;
                if ((int32_t)(control.sequence - multiplayer_battle_sequence) > 0)
                    multiplayer_battle_sequence = control.sequence;
                port_log("multiplayer: received PvP roster battle=%u role=%s count=%u species=%d,%d,%d",
                         control.battle_id, control.battle_roster.role, control.battle_roster.count,
                         control.battle_roster.members[0].species,
                         control.battle_roster.members[1].species,
                         control.battle_roster.members[2].species);
            } else if (control.battle_kind == DW3_MP_BATTLE_MESSAGE_READY) {
                const char *expected_role = multiplayer_role_defender ? "raider" : "defender";
                if (!multiplayer_battle_setup || multiplayer_battle_id != control.battle_id ||
                    strcmp(control.role, expected_role) != 0 ||
                    !multiplayer_battle_local_roster_sent || !multiplayer_battle_remote_roster_received ||
                    (int32_t)(control.sequence - multiplayer_battle_receive_sequence) <= 0) continue;
                multiplayer_battle_peer_ready_received = 1;
                multiplayer_battle_receive_sequence = control.sequence;
                if ((int32_t)(control.sequence - multiplayer_battle_sequence) > 0)
                    multiplayer_battle_sequence = control.sequence;
                port_log("multiplayer: received PvP READY battle=%u role=%s", control.battle_id, control.role);
            } else if (control.battle_kind == DW3_MP_BATTLE_MESSAGE_TURN ||
                       control.battle_kind == DW3_MP_BATTLE_MESSAGE_COMMAND ||
                       control.battle_kind == DW3_MP_BATTLE_MESSAGE_COMMIT ||
                       control.battle_kind == DW3_MP_BATTLE_MESSAGE_COMMIT_ACK ||
                       control.battle_kind == DW3_MP_BATTLE_MESSAGE_KO_ACK) {
                int current_turn_peer_commit;
                int current_peer_ko_ack;
                const char *expected_commit_role = multiplayer_role_defender ? "raider" : "defender";
                if (!multiplayer_battle_engine_active || !multiplayer_battle_handshake_complete) continue;
                if (multiplayer_battle_id != 0 && multiplayer_battle_id != control.battle_id) continue;
                current_turn_peer_commit = control.battle_kind == DW3_MP_BATTLE_MESSAGE_COMMIT &&
                    control.battle_commit.turn_id == multiplayer_battle_turn_id &&
                    strcmp(control.battle_commit.role, expected_commit_role) == 0;
                current_peer_ko_ack = control.battle_kind == DW3_MP_BATTLE_MESSAGE_KO_ACK &&
                    control.turn_id == multiplayer_battle_waiting_peer_ko_turn_id &&
                    control.member >= 0 && control.member < DW3_MP_BATTLE_PARTY_MAX &&
                    (multiplayer_battle_waiting_peer_ko_mask & (1 << control.member)) != 0 &&
                    strcmp(control.role, expected_commit_role) == 0;
                if ((int32_t)(control.sequence - multiplayer_battle_receive_sequence) <= 0 &&
                    !current_turn_peer_commit && !current_peer_ko_ack) {
                    if (control.battle_kind == DW3_MP_BATTLE_MESSAGE_COMMIT)
                        port_log("multiplayer: dropped stale runtime commit role=%s turn=%u localTurn=%u sequence=%u receiveSequence=%u",
                                 control.battle_commit.role, control.battle_commit.turn_id,
                                 multiplayer_battle_turn_id, control.sequence,
                                 multiplayer_battle_receive_sequence);
                    continue;
                }
                if (current_turn_peer_commit &&
                    (int32_t)(control.sequence - multiplayer_battle_receive_sequence) <= 0)
                    port_log("multiplayer: accepting current-turn commit retry despite sequence watermark role=%s turn=%u sequence=%u receiveSequence=%u",
                             control.battle_commit.role, control.battle_commit.turn_id, control.sequence,
                             multiplayer_battle_receive_sequence);
                if (control.battle_kind == DW3_MP_BATTLE_MESSAGE_TURN) {
                    if (multiplayer_role_defender ||
                        (int32_t)(control.turn_id - multiplayer_battle_last_turn_sequence) <= 0) continue;
                    multiplayer_battle_pending_turn_member = control.member;
                    multiplayer_battle_pending_turn_defender = strcmp(control.role, "defender") == 0;
                    multiplayer_battle_pending_turn = 1;
                    /* The TURN frame is authoritative as soon as received. Do not leave the
                     * Raider's old local-owner value active while its event queue catches up;
                     * that briefly reopened the command menu and allowed a second command for
                     * the same turn. Keep input locked until after_event_take consumes it. */
                    multiplayer_battle_turn_owner_defender = multiplayer_battle_pending_turn_defender;
                    multiplayer_battle_turn_id = control.turn_id;
                    multiplayer_battle_turn_timer_active = 0;
                    multiplayer_battle_turn_timer_deadline_ms = 0;
                    multiplayer_battle_turn_timer_last_displayed = -1;
                    if (multiplayer_battle_turn_timeout_pending &&
                        multiplayer_battle_turn_timeout_id != control.turn_id)
                        multiplayer_battle_turn_timeout_pending = 0;
                    multiplayer_battle_timeout_waiting_next_turn = 0;
                    multiplayer_battle_local_command_sent = 0;
                    multiplayer_battle_last_turn_sequence = control.turn_id;
                    port_log("multiplayer: received PvP turn=%u owner=%s member=%d sequence=%u",
                             control.turn_id, control.role, control.member, control.sequence);
                } else if (control.battle_kind == DW3_MP_BATTLE_MESSAGE_COMMAND) {
                    const char *remote_role = multiplayer_role_defender ? "raider" : "defender";
                    int incoming_command = control.command;
                    int incoming_arg = control.arg;
                    int incoming_arg2 = control.arg2;
                    int incoming_team_tech = control.team_tech;
                    if (strcmp(control.role, remote_role) != 0) continue;
                    if (control.turn_id != multiplayer_battle_turn_id) {
                        if (control.command == 7) {
                            port_log("multiplayer: rejected forced switch turn mismatch received=%u local=%u role=%s",
                                     control.turn_id, multiplayer_battle_turn_id, control.role);
                        }
                        continue;
                    }
                    if (multiplayer_battle_turn_timeout_pending &&
                        multiplayer_battle_turn_timeout_id == control.turn_id) continue;
                    if (control.command == 7) {
                        const FightstgMember *remote_members = fightstg_battle.state.members[1];
                        /* A forced replacement is mandatory recovery from a knockout, not a
                         * normal speed-queue action. It can be selected even if the KO lands
                         * during the other role's active turn (or a poison event). */
                        if (control.member < 0 || control.member >= DW3_MP_BATTLE_PARTY_MAX ||
                            control.arg < 0 || control.arg >= DW3_MP_BATTLE_PARTY_MAX ||
                            control.arg == control.member ||
                            remote_members[control.member].digimon <= 0 ||
                            remote_members[control.arg].digimon <= 0 || remote_members[control.arg].hp <= 0 ||
                            control.arg2 <= 0 || records_get_digimon_func(control.arg2) == NULL ||
                            multiplayer_battle_pending_forced_switch) {
                            port_log("multiplayer: rejected forced switch turn=%u role=%s from=%d to=%d species=%d",
                                     control.turn_id, control.role, control.member, control.arg, control.arg2);
                            continue;
                        }
                        if (control.member != fightstg_battle.state.current[1]) {
                            port_log("multiplayer: forced-switch source differs from local prediction turn=%u remote=%d local=%d",
                                     control.turn_id, control.member, fightstg_battle.state.current[1]);
                        }
                        multiplayer_battle_pending_forced_switch_from = control.member;
                        multiplayer_battle_pending_forced_switch_member = control.arg;
                        multiplayer_battle_pending_forced_switch_species = control.arg2;
                        multiplayer_battle_pending_forced_switch = 1;
                        multiplayer_battle_waiting_for_forced_switch = 1;
                        /* The Defender owns runtime commits. When it selected this
                         * replacement, the Raider must consume that commit before
                         * replaying the KO/entrance events. Do not re-arm this wait
                         * after the event is taken: that same commit already covers
                         * the replacement and no second commit follows the animation. */
                        if (!multiplayer_role_defender)
                            multiplayer_battle_waiting_for_forced_switch_commit = 1;
                        /* A mandatory replacement supersedes any stale queued action. */
                        multiplayer_battle_pending_command = 0;
                        port_log("multiplayer: received forced switch turn=%u role=%s from=%d to=%d species=%d",
                                 control.turn_id, control.role, control.member, control.arg, control.arg2);
                        multiplayer_battle_receive_sequence = control.sequence;
                        multiplayer_battle_id = control.battle_id;
                        if ((int32_t)(control.sequence - multiplayer_battle_sequence) > 0)
                            multiplayer_battle_sequence = control.sequence;
                        multiplayer_battle_engine_active = 1;
                        continue;
                    }
                    if (multiplayer_battle_pending_command) continue;
                    if ((strcmp(control.role, "defender") == 0) != multiplayer_battle_turn_owner_defender) {
                        port_log("multiplayer: rejected PvP command turn=%u role=%s owner=%s",
                                 control.turn_id, control.role,
                                 multiplayer_battle_turn_owner_defender ? "defender" : "raider");
                        continue;
                    }
                    if (incoming_command == 3) {
                        /* Older clients may still submit Item. PvP never executes or consumes it. */
                        port_log("multiplayer: blocked incoming PvP item command; replaying safe attack");
                        incoming_command = 0;
                        incoming_arg = 0;
                        incoming_arg2 = 0;
                        incoming_team_tech = 0;
                    }
                    multiplayer_battle_pending_command = incoming_command + 1;
                    multiplayer_battle_pending_command_arg = incoming_arg;
                    multiplayer_battle_pending_command_arg2 = incoming_arg2;
                    multiplayer_battle_pending_command_team_tech = incoming_team_tech;
                    port_log("multiplayer: received PvP command turn=%u role=%s command=%d arg=%d arg2=%d",
                             control.turn_id, control.role, incoming_command, incoming_arg, incoming_arg2);
                } else if (control.battle_kind == DW3_MP_BATTLE_MESSAGE_COMMIT) {
                    const char *local_role = multiplayer_role_defender ? "defender" : "raider";
                    if (strcmp(control.battle_commit.role, local_role) == 0) {
                        port_log("multiplayer: ignored own-role runtime commit role=%s turn=%u",
                                 control.battle_commit.role, control.battle_commit.turn_id);
                        continue;
                    }
                    if (control.battle_commit.turn_id != multiplayer_battle_turn_id) {
                        port_log("multiplayer: rejected runtime commit turn mismatch role=%s received=%u local=%u sequence=%u",
                                 control.battle_commit.role, control.battle_commit.turn_id,
                                 multiplayer_battle_turn_id, control.sequence);
                        continue;
                    }
                    if (multiplayer_battle_pending_commit) {
                        port_log("multiplayer: deferred runtime commit while prior snapshot is pending role=%s turn=%u sequence=%u",
                                 control.battle_commit.role, control.battle_commit.turn_id,
                                 control.sequence);
                        continue;
                    }
                    if (multiplayer_battle_last_commit_ack_turn_id == control.battle_commit.turn_id &&
                        multiplayer_battle_last_applied_commit_valid &&
                        multiplayer_battle_last_applied_commit.commit_id == control.battle_commit.commit_id &&
                        multiplayer_battle_commit_snapshot_equal(&control.battle_commit,
                                                                  &multiplayer_battle_last_applied_commit)) {
                        if (!multiplayer_battle_pending_commit_ack) {
                            multiplayer_battle_pending_commit_ack_turn_id = control.battle_commit.turn_id;
                            multiplayer_battle_pending_commit_ack_id = control.battle_commit.commit_id;
                            multiplayer_battle_pending_commit_ack = 1;
                            multiplayer_battle_pending_ko_message_mask = 0;
                            multiplayer_battle_hp_bar_sync_pending = 1;
                            multiplayer_battle_commit_hp_bar_applied = 0;
                            multiplayer_battle_commit_hp_bar_deadline_ms = 0;
                            multiplayer_battle_commit_transfer_deadline_ms = 0;
                            multiplayer_battle_commit_retry_ms = 0;
                        }
                        port_log("multiplayer: duplicate runtime snapshot turn=%u commitId=%u sequence=%u; re-queueing ACK without reapplying identical state",
                                 control.battle_commit.turn_id, control.battle_commit.commit_id, control.sequence);
                    } else if (multiplayer_battle_last_applied_commit_valid &&
                               (int32_t)(control.battle_commit.commit_id -
                                         multiplayer_battle_last_applied_commit.commit_id) <= 0) {
                        port_log("multiplayer: rejected stale runtime commit turn=%u commitId=%u lastCommitId=%u sequence=%u",
                                 control.battle_commit.turn_id, control.battle_commit.commit_id,
                                 multiplayer_battle_last_applied_commit.commit_id, control.sequence);
                        continue;
                    } else {
                        int local_role_index = multiplayer_role_defender ? 0 : 1;
                        int local_active = control.battle_commit.current[local_role_index];
                        if (multiplayer_battle_waiting_peer_ko_turn_id != control.battle_commit.turn_id) {
                            multiplayer_battle_waiting_peer_ko_turn_id = control.battle_commit.turn_id;
                            multiplayer_battle_waiting_peer_ko_mask = 0;
                            multiplayer_battle_peer_ko_acknowledged_mask = 0;
                            multiplayer_battle_peer_ko_deadline_ms = 0;
                        }
                        if (local_active >= 0 && local_active < DW3_MP_BATTLE_PARTY_MAX) {
                            int bit = 1 << local_active;
                            if (control.battle_commit.members[local_role_index][local_active].hp <= 0 &&
                                (multiplayer_battle_peer_ko_acknowledged_mask & bit) == 0) {
                                if ((multiplayer_battle_waiting_peer_ko_mask & bit) == 0) {
                                    if (multiplayer_battle_waiting_peer_ko_mask == 0)
                                        multiplayer_battle_peer_ko_deadline_ms = SDL_GetTicks() + 60000;
                                    multiplayer_battle_waiting_peer_ko_mask |= bit;
                                    port_log("multiplayer: waiting for action owner KO presentation turn=%u member=%d before opening forced switch",
                                             control.battle_commit.turn_id, local_active);
                                }
                            } else if (control.battle_commit.members[local_role_index][local_active].hp > 0) {
                                multiplayer_battle_waiting_peer_ko_mask &= ~bit;
                                if (multiplayer_battle_waiting_peer_ko_mask == 0)
                                    multiplayer_battle_peer_ko_deadline_ms = 0;
                            }
                        }
                        if (multiplayer_battle_last_commit_ack_turn_id == control.battle_commit.turn_id) {
                            port_log("multiplayer: received changed runtime snapshot for same turn=%u sequence=%u current=%d,%d; applying updated state",
                                     control.battle_commit.turn_id, control.sequence,
                                     control.battle_commit.current[0], control.battle_commit.current[1]);
                        }
                        multiplayer_battle_commit = control.battle_commit;
                        multiplayer_battle_pending_commit = 1;
                        port_log("multiplayer: received runtime commit turn=%u commitId=%u role=%s sequence=%u passive=%d role=%d member=%d context=%d serial=%u amount=%d ailment_events=%d",
                                 control.battle_commit.turn_id, control.battle_commit.commit_id,
                                 control.battle_commit.role, control.sequence,
                                 control.battle_commit.passive_type, control.battle_commit.passive_role,
                                 control.battle_commit.passive_member, control.battle_commit.passive_context,
                                 control.battle_commit.passive_serial, control.battle_commit.passive_amount,
                                 control.battle_commit.status_events_present);
                        port_log("multiplayer: received action total damage=%d targetRole=%d targetMember=%d",
                                 control.battle_commit.damage_total, control.battle_commit.damage_role,
                                 control.battle_commit.damage_member);
                    }
                } else if (control.battle_kind == DW3_MP_BATTLE_MESSAGE_KO_ACK) {
                    int bit;
                    if (strcmp(control.role, expected_commit_role) != 0 ||
                        control.turn_id != multiplayer_battle_waiting_peer_ko_turn_id ||
                        control.member < 0 || control.member >= DW3_MP_BATTLE_PARTY_MAX) continue;
                    bit = 1 << control.member;
                    if ((multiplayer_battle_waiting_peer_ko_mask & bit) == 0) continue;
                    multiplayer_battle_waiting_peer_ko_mask &= ~bit;
                    multiplayer_battle_peer_ko_acknowledged_mask |= bit;
                    if (multiplayer_battle_waiting_peer_ko_mask == 0)
                        multiplayer_battle_peer_ko_deadline_ms = 0;
                    port_log("multiplayer: received peer KO presentation ACK turn=%u role=%s member=%d; forced switch may open",
                             control.turn_id, control.role, control.member);
                } else {
                    const char *peer_role = multiplayer_role_defender ? "raider" : "defender";
                    if (strcmp(control.role, peer_role) != 0 ||
                        !multiplayer_battle_waiting_for_commit_ack ||
                        control.turn_id != multiplayer_battle_commit_ack_turn_id ||
                        multiplayer_battle_commit_ack_received) continue;
                    if (control.commit_id != multiplayer_battle_waiting_commit_id) {
                        port_log("multiplayer: ignored stale commit ACK turn=%u receivedCommitId=%u waitingCommitId=%u",
                                 control.turn_id, control.commit_id,
                                 multiplayer_battle_waiting_commit_id);
                        continue;
                    }
                    multiplayer_battle_commit_ack_received = 1;
                    multiplayer_battle_ack_hp_baseline(&multiplayer_battle_commit);
                    multiplayer_battle_hold_hp_display = 0;
                    multiplayer_battle_hp_bar_sync_pending = 1;
                    multiplayer_battle_clear_commit_transfer();
                    port_log("multiplayer: received commit ACK turn=%u commitId=%u",
                             control.turn_id, control.commit_id);
                }
                if ((int32_t)(control.sequence - multiplayer_battle_receive_sequence) > 0)
                    multiplayer_battle_receive_sequence = control.sequence;
                multiplayer_battle_id = control.battle_id;
                if ((int32_t)(control.sequence - multiplayer_battle_sequence) > 0)
                    multiplayer_battle_sequence = control.sequence;
                multiplayer_battle_engine_active = 1;
                multiplayer_battle_setup = 0;
                multiplayer_battle_active = 1;
            } else if (control.battle_kind == DW3_MP_BATTLE_MESSAGE_ABORT) {
                if (multiplayer_battle_id != 0 && multiplayer_battle_id != control.battle_id) continue;
                multiplayer_battle_id = control.battle_id;
                if (!multiplayer_battle_engine_active &&
                    (multiplayer_battle_setup || multiplayer_battle_handshake_complete)) {
                    multiplayer_battle_cancel_setup("peer aborted before battle entry");
                    continue;
                }
                multiplayer_battle_active = 0;
                multiplayer_battle_setup = 0;
                multiplayer_battle_abort_pending = 1;
                multiplayer_battle_disconnect_expired = 0;
                if (multiplayer_battle_engine_active) multiplayer_battle_input_lock(1);
                port_log("multiplayer: received battle abort reason=%d", control.reason);
            } else if (control.battle_kind == DW3_MP_BATTLE_MESSAGE_RESULT) {
                if (multiplayer_battle_id != 0 && multiplayer_battle_id != control.battle_id) continue;
                if (!multiplayer_battle_engine_active &&
                    (multiplayer_battle_setup || multiplayer_battle_handshake_complete)) {
                    multiplayer_battle_cancel_setup("peer ended setup before battle entry");
                    continue;
                }
                if (multiplayer_role_defender) continue; /* only the Defender publishes the resolved winner */
                if ((int32_t)(control.sequence - multiplayer_battle_receive_sequence) <= 0) continue;
                multiplayer_battle_receive_sequence = control.sequence;
                multiplayer_battle_winner_defender = strcmp(control.winner_role, "defender") == 0;
                multiplayer_battle_result_pending = 1;
                if (multiplayer_battle_result_route_pending &&
                    !multiplayer_battle_result_route_defender) {
                    /* multiplayer_stop() may clear the live result fields while
                     * the Raider's KO/event animation is still draining. Keep
                     * the server's winner until WFIGHTMN consumes the route. */
                    multiplayer_battle_result_route_authoritative_result =
                        multiplayer_battle_winner_defender ? 2 : 1;
                    multiplayer_battle_result_route_authoritative_result_valid = 1;
                }
                multiplayer_battle_waiting_result_logged = 0;
                port_log("multiplayer: received battle result winner=%s sequence=%u",
                         control.winner_role, control.sequence);
            }
        } else if (control.kind == DW3_MP_CONTROL_RAID_MESSAGE) {
            uint32_t *last_frame = NULL;
            int *have_frame = NULL;
            if (multiplayer_role_defender && strcmp(control.raid_type, "raid.join") == 0) {
                if (!multiplayer_join_accepted && multiplayer_matched) {
                    multiplayer_join_accepted = 1;
                    port_multiplayer_speed_lock(1);
                    def_raider_remote_session(1);
                    if (gamestate_data.funcs.get_map != NULL)
                        raider_suppress_for_player_raider(gamestate_data.funcs.get_map());
                    port_log("multiplayer: Raider accepted; activating Defender-side Red Ghost");
                }
                continue;
            }
            if (multiplayer_role_defender && strcmp(control.raid_type, "raid.input") == 0) {
                last_frame = &multiplayer_last_remote_input_frame;
                have_frame = &multiplayer_have_remote_input_frame;
            } else if (!multiplayer_role_defender && strcmp(control.raid_type, "raid.state") == 0) {
                last_frame = &multiplayer_last_remote_state_frame;
                have_frame = &multiplayer_have_remote_state_frame;
            } else if (!multiplayer_role_defender && strcmp(control.raid_type, "raid.pose") == 0) {
                last_frame = &multiplayer_last_remote_pose_frame;
                have_frame = &multiplayer_have_remote_pose_frame;
            } else if (!multiplayer_role_defender && strcmp(control.raid_type, "raid.target") == 0) {
                last_frame = &multiplayer_last_remote_target_frame;
                have_frame = &multiplayer_have_remote_target_frame;
            }
            if (last_frame == NULL || have_frame == NULL ||
                (*have_frame && (int32_t)(control.frame - *last_frame) <= 0)) continue;
            *last_frame = control.frame;
            *have_frame = 1;
            if (multiplayer_role_defender && strcmp(control.raid_type, "raid.input") == 0) {
                multiplayer_last_input_sequence = control.frame;
                multiplayer_have_input_sequence = 1;
                def_raider_remote_input(control.direction);
            } else if (!multiplayer_role_defender && strcmp(control.raid_type, "raid.state") == 0) {
                multiplayer_remote_state_map = control.map;
                if (!multiplayer_join_accepted) {
                    /* Advertise the current target state for the prompt, but do not transition maps yet. */
                    multiplayer_remote_phase = control.phase;
                    continue;
                }
                int phase_resumed = control.phase == DW3_MP_PHASE_FIELD &&
                                    multiplayer_remote_phase != DW3_MP_PHASE_FIELD;
                if (control.phase == DW3_MP_PHASE_TRANSITION)
                    multiplayer_transition_loading_boost_set(1);
                else if (control.phase != DW3_MP_PHASE_FIELD)
                    multiplayer_transition_loading_boost_set(0);
                if (control.phase != multiplayer_remote_phase) {
                    port_log("multiplayer: Defender phase %d -> %d on map 0x%X",
                             multiplayer_remote_phase, control.phase, control.map);
                }
                multiplayer_remote_phase = control.phase;
                if (control.phase != DW3_MP_PHASE_FIELD) {
                    multiplayer_input_history_prediction_clear();
                    multiplayer_remote_pose_valid = 0;
                    multiplayer_remote_pose_history_clear();
                    multiplayer_remote_rejoin_map = RAIDER_MAP_UNUSED;
                    multiplayer_remote_rejoin_requested_map = RAIDER_MAP_UNUSED;
                    multiplayer_remote_rejoin_pose_ready = 0;
                    multiplayer_remote_target_history_clear();
                    player_raider.actor = NULL;
                    player_raider.target = NULL;
                    player_raider.map_rejoin_pending = player_raider.active;
                    player_raider.battle_paused = player_raider.active;
                    multiplayer_remote_target_clear_actor();
                    multiplayer_restore_local_raider_avatar();
                } else {
                    s32 local_map = gamestate_data.funcs.get_map != NULL
                        ? gamestate_data.funcs.get_map() : RAIDER_MAP_UNUSED;
                    if (control.map != local_map) {
                        multiplayer_transition_loading_boost_set(1);
                        multiplayer_remote_spawn_sync_pending = 1;
                        multiplayer_remote_rejoin_map = control.map;
                        multiplayer_remote_rejoin_requested_map = RAIDER_MAP_UNUSED;
                        multiplayer_remote_rejoin_pose_ready =
                            multiplayer_remote_target_pose_valid && multiplayer_remote_target_pose.map == control.map;
                    } else {
                        multiplayer_transition_loading_boost_set(0);
                        if (phase_resumed && !multiplayer_remote_spawn_sync_pending) {
                        /* Resume the local FIELDSTG avatar in place. A same-map battle/event pause is not a new
                         * spawn; snapping to the last server pose here visibly pulls the Raider backward. */
                        port_log("multiplayer: resumed Raider on map 0x%X; preserving local position",
                                 local_map);
                        }
                    }
                    player_raider.map_rejoin_pending = player_raider.active;
                    player_raider.battle_paused = 0;
                }
            } else if (!multiplayer_role_defender && strcmp(control.raid_type, "raid.pose") == 0) {
                Uint64 received_ms = SDL_GetTicks();
                multiplayer_remote_pose.frame = control.frame;
                multiplayer_remote_pose.map = control.map;
                multiplayer_remote_pose.x = control.x;
                multiplayer_remote_pose.y = control.y;
                multiplayer_remote_pose.direction = control.direction;
                multiplayer_remote_pose.ack = control.ack;
                multiplayer_remote_pose.has_ack = control.has_ack;
                multiplayer_remote_pose.moving = control.moving;
                multiplayer_remote_pose.has_moving = control.has_moving;
                multiplayer_remote_pose.actor_step = control.actor_step;
                multiplayer_remote_pose.has_actor_step = control.has_actor_step;
                if (control.has_ack) multiplayer_input_history_ack(control.ack, received_ms);
                multiplayer_remote_pose.received_ms = received_ms;
                multiplayer_remote_pose_history_push(&multiplayer_remote_pose);
                multiplayer_remote_pose_valid = 1;
            } else if (!multiplayer_role_defender && strcmp(control.raid_type, "raid.target") == 0) {
                if (!multiplayer_remote_target_pose_logged) {
                    port_log("multiplayer: received Defender avatar pose on map 0x%X (actor=%d at %d,%d)",
                             control.map, control.actor_id, control.x, control.y);
                    multiplayer_remote_target_pose_logged = 1;
                }
                multiplayer_remote_target_pose.frame = control.frame;
                multiplayer_remote_target_pose.map = control.map;
                multiplayer_remote_target_pose.x = control.x;
                multiplayer_remote_target_pose.y = control.y;
                multiplayer_remote_target_pose.direction = control.direction;
                multiplayer_remote_target_pose.actor_id = control.actor_id;
                multiplayer_remote_target_pose.moving = control.moving;
                multiplayer_remote_target_pose.has_moving = control.has_moving;
                multiplayer_remote_target_pose.actor_step = control.actor_step;
                multiplayer_remote_target_pose.has_actor_step = control.has_actor_step;
                multiplayer_remote_target_pose.received_ms = SDL_GetTicks();
                multiplayer_remote_target_history_push(&multiplayer_remote_target_pose);
                multiplayer_remote_target_pose_valid = 1;
                if (multiplayer_remote_phase == DW3_MP_PHASE_FIELD &&
                    control.map == multiplayer_remote_rejoin_map)
                    multiplayer_remote_rejoin_pose_ready = 1;
            }
        }
    }
}
/* Called by the human-vs-human contact entry point before the battle overlay replaces FIELDSTG.
 * AI Raider and ordinary single-player encounters must never call this API. */
void def_multiplayer_battle_begin(uint32_t battle_id, s32 contact_map) {
    if (!multiplayer_started || !multiplayer_matched || battle_id == 0) return;
    multiplayer_battle_engine_active = 1;
    multiplayer_battle_setup = 1;
    multiplayer_battle_active = 0;
    multiplayer_battle_suspended = 0;
    multiplayer_battle_abort_pending = 0;
    multiplayer_battle_disconnect_expired = 0;
    multiplayer_battle_abort_event_queued = 0;
    multiplayer_battle_grace_deadline_ms = 0;
    multiplayer_battle_commit_transfer_deadline_ms = 0;
    multiplayer_battle_commit_retry_ms = 0;
    multiplayer_battle_commit_queue_failure_logged = 0;
    multiplayer_battle_hp_bar_sync_pending = 0;
    multiplayer_battle_hp_bar_force_snap_pending = 0;
    multiplayer_battle_commit_publish_started = 0;
    multiplayer_battle_commit_hp_bar_applied = 0;
    multiplayer_battle_commit_hp_bar_deadline_ms = 0;
    multiplayer_battle_commit_id_counter = 0;
    multiplayer_battle_waiting_commit_id = 0;
    multiplayer_battle_pending_commit_ack_id = 0;
    multiplayer_battle_last_commit_ack_turn_id = 0;
    memset(&multiplayer_battle_last_applied_commit, 0, sizeof(multiplayer_battle_last_applied_commit));
    multiplayer_battle_last_applied_commit_valid = 0;
    multiplayer_battle_pending_commit_ack = 0;
    multiplayer_battle_pending_commit_ack_turn_id = 0;
    multiplayer_battle_ko_completed_turn_id = 0;
    multiplayer_battle_ko_completed_member_mask = 0;
    multiplayer_battle_ko_enqueue_wait_mask = 0;
    multiplayer_battle_pending_ko_message_mask = 0;
    multiplayer_battle_dual_ko_order_logged = 0;
    multiplayer_battle_disconnect_deferred = 0;
    multiplayer_battle_input_lock(0);
    multiplayer_battle_id = battle_id;
    multiplayer_battle_sequence = 0;
    multiplayer_battle_contact_map = contact_map >= 0 ? contact_map :
        (gamestate_data.funcs.get_map != NULL ? gamestate_data.funcs.get_map() : RAIDER_MAP_UNUSED);
    multiplayer_battle_result_route_pending = 1;
    multiplayer_battle_result_route_defender = multiplayer_role_defender;
    multiplayer_battle_result_route_map = multiplayer_battle_contact_map;
    multiplayer_battle_result_route_authoritative_result_valid = 0;
    multiplayer_battle_result_route_authoritative_result = 0;
    port_log("multiplayer: battle %u setup on contact map 0x%X", battle_id, multiplayer_battle_contact_map);
}

int def_multiplayer_battle_setup_ready(void) {
    return multiplayer_battle_handshake_complete && multiplayer_battle_local_roster_sent &&
        multiplayer_battle_remote_roster_received && multiplayer_battle_local_ready_sent &&
        multiplayer_battle_peer_ready_received;
}

int def_multiplayer_battle_copy_rosters(struct Dw3MpBattleRoster *local,
                                        struct Dw3MpBattleRoster *remote) {
    if (local == NULL || remote == NULL || !def_multiplayer_battle_setup_ready()) return 0;
    *local = multiplayer_battle_local_roster;
    *remote = multiplayer_battle_remote_roster;
    return 1;
}

/* Called by the battle coordinator after both peers are READY and the first turn starts. */
void def_multiplayer_battle_mark_active(uint32_t battle_id, uint32_t sequence) {
    if (!multiplayer_battle_engine_active || battle_id == 0 || battle_id != multiplayer_battle_id) return;
    multiplayer_battle_active = 1;
    multiplayer_battle_setup = 0;
    if ((int32_t)(sequence - multiplayer_battle_sequence) > 0)
        multiplayer_battle_sequence = sequence;
}

static int multiplayer_battle_send_turn(int owner_defender, int member, uint32_t turn_id) {
    char frame[192];
    uint32_t sequence = multiplayer_battle_next_send_sequence();
    const char *owner = owner_defender ? "defender" : "raider";
    if (dw3_mp_battle_turn_frame(multiplayer_battle_id, sequence, turn_id, owner,
                                 member, frame, sizeof(frame)) < 0 ||
        !dw3_mp_transport_send(frame)) return 0;
    multiplayer_battle_note_sent(sequence);
    multiplayer_battle_turn_id = turn_id;
    multiplayer_battle_turn_owner_defender = owner_defender;
    multiplayer_battle_local_command_sent = 0;
    multiplayer_battle_pending_outgoing_turn = 0;
    port_log("multiplayer: sent PvP turn=%u owner=%s member=%d sequence=%u",
             turn_id, owner, member, sequence);
    return 1;
}

/* Status bits alone are not the whole battle ailment state: poison and each
 * timed status also have a FIGHTSTG event that drives its tick or expiry. */
static const int multiplayer_battle_status_event_types[DW3_MP_BATTLE_STATUS_EVENT_COUNT] = {
    9, 10, 11, 12, 16, 17
};
static const int multiplayer_battle_status_event_flags[DW3_MP_BATTLE_STATUS_EVENT_COUNT] = {
    0x01, 0x02, 0x04, 0x08, 0x10, 0x20
};

static void multiplayer_battle_capture_status_events(Dw3MpBattleRuntimeMember *target,
                                                       int screen_side, int member_index) {
    int kind, event_index;
    /* Status events encode the affected combat side in args[0], matching
     * FightstgMember.status rather than the side that applied the effect. */
    int event_side = screen_side << 4;
    for (kind = 0; kind < DW3_MP_BATTLE_STATUS_EVENT_COUNT; kind++)
        target->status_event_delays[kind] = -1;
    target->poison_power = 0;

    for (event_index = 0; event_index < 99; event_index++) {
        const FightstgEvent *event = &fightstg_events.events[event_index];
        if (event->type == 0 || event->args[0] != event_side || event->args[1] != member_index) continue;
        for (kind = 0; kind < DW3_MP_BATTLE_STATUS_EVENT_COUNT; kind++) {
            if (event->type != multiplayer_battle_status_event_types[kind]) continue;
            target->status_event_delays[kind] = event->delay < 0 ? 0 : event->delay;
            if (kind == 0)
                target->poison_power = event->args[2] < 0 || event->args[2] > 9999 ? 0 : event->args[2];
            break;
        }
    }
}

static int multiplayer_battle_reconcile_status_events(int screen_side, int member_index,
                                                        const Dw3MpBattleRuntimeMember *source) {
    int kind, event_index, changed = 0;
    int event_side = screen_side << 4;

    for (kind = 0; kind < DW3_MP_BATTLE_STATUS_EVENT_COUNT; kind++) {
        int event_type = multiplayer_battle_status_event_types[kind];
        int active = (source->status & multiplayer_battle_status_event_flags[kind]) != 0;
        int delay = source->status_event_delays[kind];
        int keep = active && delay >= 0;
        int event_arg2 = kind == 0 ? source->poison_power : (kind >= 4 ? kind - 4 : 0);
        int kept_index = -1;

        if (active && delay < 0)
            port_log("multiplayer: authoritative ailment has no queued timer side=%d member=%d event=%d status=0x%02X",
                     screen_side, member_index, event_type, source->status);

        for (event_index = 0; event_index < 99; event_index++) {
            FightstgEvent *event = &fightstg_events.events[event_index];
            if (event->type != event_type || event->args[0] != event_side ||
                event->args[1] != member_index) continue;
            if (!keep || kept_index >= 0) {
                event->type = 0;
                changed = 1;
                continue;
            }
            kept_index = event_index;
            if (event->delay != delay || event->args[2] != event_arg2)
                changed = 1;
            event->delay = (s16)delay;
            event->args[0] = event_side;
            event->args[1] = member_index;
            event->args[2] = event_arg2;
        }

        if (keep && kept_index < 0) {
            FightstgNewEvent event;
            memset(&event, 0, sizeof(event));
            event.type = event_type;
            event.delay = delay;
            event.args[0] = event_side;
            event.args[1] = member_index;
            event.args[2] = event_arg2;
            fightstg_events.add(&event);
            changed = 1;
            if (fightstg_events.find_member(event_type, (u8)event_side, member_index) < 0)
                port_log("multiplayer: failed to queue synchronized ailment side=%d member=%d event=%d",
                         screen_side, member_index, event_type);
        }
    }
    return changed;
}

static void multiplayer_battle_capture_hp_baseline(uint32_t turn_id) {
    int role, slot;
    for (role = 0; role < 2; role++) {
        int screen_side = multiplayer_role_defender ? role : 1 - role;
        multiplayer_battle_hp_baseline_current[role] = fightstg_battle.state.current[screen_side];
        for (slot = 0; slot < DW3_MP_BATTLE_PARTY_MAX; slot++)
            multiplayer_battle_hp_baseline[role][slot] =
                fightstg_battle.state.members[screen_side][slot].hp;
    }
    multiplayer_battle_hp_baseline_turn = turn_id;
    multiplayer_battle_hp_baseline_valid = 1;
    multiplayer_battle_action_damage_total = 0;
    multiplayer_battle_action_damage_role = -1;
    multiplayer_battle_action_damage_member = -1;
    multiplayer_battle_action_damage_turn = turn_id;
    multiplayer_battle_action_damage_valid = 0;
    multiplayer_battle_action_damage_ambiguous = 0;
}

/* Called at the point the battle engine actually subtracts an attack's damage.
 * A multi-hit technique reaches this with its combined damage, once, so the
 * relay carries one authoritative total for the entire move. */
void def_multiplayer_battle_record_action_damage(int32_t attacker_side, int32_t damage) {
    int attacker_screen_side = (attacker_side >> 4) & 1;
    int target_role;
    int target_member;

    if (!multiplayer_battle_engine_active || !multiplayer_battle_active || damage <= 0 ||
        multiplayer_battle_action_damage_ambiguous ||
        attacker_screen_side != 0 ||
        multiplayer_battle_turn_owner_defender != multiplayer_role_defender ||
        multiplayer_battle_action_damage_turn != multiplayer_battle_turn_id) return;

    target_role = multiplayer_role_defender ? 1 : 0;
    target_member = fightstg_battle.state.current[1];
    if (target_member < 0 || target_member >= DW3_MP_BATTLE_PARTY_MAX) return;

    if (multiplayer_battle_action_damage_valid &&
        (multiplayer_battle_action_damage_role != target_role ||
         multiplayer_battle_action_damage_member != target_member)) {
        /* This compact field represents one active target. Keep the full HP
         * snapshot authoritative for effects that spread across party members. */
        multiplayer_battle_action_damage_valid = 0;
        multiplayer_battle_action_damage_ambiguous = 1;
        return;
    }
    multiplayer_battle_action_damage_role = target_role;
    multiplayer_battle_action_damage_member = target_member;
    multiplayer_battle_action_damage_total += damage;
    if (multiplayer_battle_action_damage_total > 9999)
        multiplayer_battle_action_damage_total = 9999;
    multiplayer_battle_action_damage_valid = 1;
}

static void multiplayer_battle_ack_hp_baseline(const Dw3MpBattleCommit *commit) {
    int role, slot;
    if (commit == NULL) return;
    for (role = 0; role < 2; role++) {
        multiplayer_battle_hp_baseline_current[role] = commit->current[role];
        for (slot = 0; slot < DW3_MP_BATTLE_PARTY_MAX; slot++)
            multiplayer_battle_hp_baseline[role][slot] = commit->members[role][slot].hp;
    }
    multiplayer_battle_hp_baseline_turn = commit->turn_id;
    multiplayer_battle_hp_baseline_valid = 1;
    multiplayer_battle_action_damage_total = 0;
    multiplayer_battle_action_damage_role = -1;
    multiplayer_battle_action_damage_member = -1;
    multiplayer_battle_action_damage_valid = 0;
    multiplayer_battle_action_damage_ambiguous = 0;
}

static int multiplayer_battle_send_commit(void) {
    Dw3MpBattleCommit *commit = &multiplayer_battle_commit;
    char frame[DW3_MP_FRAME_MAX + 1];
    uint32_t sequence = multiplayer_battle_next_send_sequence();
    Uint64 now_ms = SDL_GetTicks();
    int already_waiting_for_ack = multiplayer_battle_waiting_for_commit_ack;
    int32_t retry_damage_total = commit->damage_total;
    int32_t retry_damage_role = commit->damage_role;
    int32_t retry_damage_member = commit->damage_member;
    int32_t retry_hp_delta[2][DW3_MP_BATTLE_PARTY_MAX];
    int role, slot;
    memcpy(retry_hp_delta, commit->hp_delta, sizeof(retry_hp_delta));

    if (!already_waiting_for_ack) {
        multiplayer_battle_commit_id_counter++;
        if (multiplayer_battle_commit_id_counter == 0) multiplayer_battle_commit_id_counter++;
        multiplayer_battle_waiting_commit_id = multiplayer_battle_commit_id_counter;
    }

    if (multiplayer_battle_commit_transfer_deadline_ms == 0) {
        multiplayer_battle_commit_transfer_deadline_ms = now_ms + 60000;
        port_log("multiplayer: started 60-second runtime commit delivery deadline turn=%u",
                 multiplayer_battle_turn_id);
    }
    if (multiplayer_battle_commit_retry_ms != 0 && now_ms < multiplayer_battle_commit_retry_ms)
        return 0;

    memset(commit, 0, sizeof(*commit));
    commit->battle_id = multiplayer_battle_id;
    commit->sequence = sequence;
    commit->commit_id = multiplayer_battle_waiting_commit_id;
    commit->turn_id = multiplayer_battle_turn_id;
    memcpy(commit->role, multiplayer_role_defender ? "defender" : "raider",
           multiplayer_role_defender ? sizeof("defender") : sizeof("raider"));
    commit->passive_type = multiplayer_battle_outgoing_passive_type;
    commit->passive_role = multiplayer_battle_outgoing_passive_role;
    commit->passive_member = multiplayer_battle_outgoing_passive_member;
    commit->passive_context = multiplayer_battle_outgoing_passive_context;
    commit->passive_serial = multiplayer_battle_outgoing_passive_serial;
    commit->passive_amount = multiplayer_battle_outgoing_passive_amount;
    commit->hp_deltas_present = 1;
    commit->status_events_present = 1;
    for (role = 0; role < 2; role++) {
        int screen_side = multiplayer_role_defender ? role : 1 - role;
        commit->current[role] = fightstg_battle.state.current[screen_side];
        for (slot = 0; slot < DW3_MP_BATTLE_PARTY_MAX; slot++) {
            const FightstgMember *source = &fightstg_battle.state.members[screen_side][slot];
            Dw3MpBattleRuntimeMember *target = &commit->members[role][slot];
            target->species = source->digimon;
            target->base_species = source->base_digimon;
            target->hp = source->hp;
            target->max_hp = source->max_hp;
            target->mp = source->mp;
            target->max_mp = source->max_mp;
            target->status = source->status;
            target->modifiers[0] = source->modifiers[0];
            target->modifiers[1] = source->modifiers[1];
            target->modifiers[2] = source->modifiers[2];
            target->modifiers[3] = source->modifiers[3];
            target->power_up = source->power_up;
            target->blasted = source->blasted;
            target->boosted = source->boosted;
            target->turns = source->turns;
            target->item = source->item;
            target->paralysis_power = source->paralysis_power;
            target->sleep_power = source->sleep_power;
            target->confusion_power = source->confusion_power;
            multiplayer_battle_capture_status_events(target, screen_side, slot);
        }
    }
    if (already_waiting_for_ack) {
        /* Retries must carry the exact same damage and healing summary as the original commit. */
        commit->damage_total = retry_damage_total;
        commit->damage_role = retry_damage_role;
        commit->damage_member = retry_damage_member;
        memcpy(commit->hp_delta, retry_hp_delta, sizeof(commit->hp_delta));
    } else if (multiplayer_battle_hp_baseline_valid &&
               multiplayer_battle_hp_baseline_turn == multiplayer_battle_turn_id) {
        int target_role = multiplayer_battle_turn_owner_defender ? 1 : 0;
        int target_member = multiplayer_battle_hp_baseline_current[target_role];
        int32_t before_hp, after_hp;
        for (role = 0; role < 2; role++) {
            for (slot = 0; slot < DW3_MP_BATTLE_PARTY_MAX; slot++) {
                before_hp = multiplayer_battle_hp_baseline[role][slot];
                after_hp = commit->members[role][slot].hp;
                commit->hp_delta[role][slot] = after_hp - before_hp;
            }
        }
        if (target_member < 0 || target_member >= DW3_MP_BATTLE_PARTY_MAX) target_member = 0;
        before_hp = multiplayer_battle_hp_baseline[target_role][target_member];
        after_hp = commit->members[target_role][target_member].hp;
        if (multiplayer_battle_action_damage_valid &&
            multiplayer_battle_action_damage_turn == multiplayer_battle_turn_id) {
            commit->damage_total = multiplayer_battle_action_damage_total;
            commit->damage_role = multiplayer_battle_action_damage_role;
            commit->damage_member = multiplayer_battle_action_damage_member;
        } else {
            /* Fallback for instant-death and nonstandard effects that do not
             * pass through a normal damage subtraction. */
            commit->damage_total = before_hp > after_hp ? before_hp - after_hp : 0;
            if (commit->damage_total > 9999) commit->damage_total = 9999;
            commit->damage_role = target_role;
            commit->damage_member = target_member;
        }
    }
    if (!already_waiting_for_ack) {
        int peer_role = multiplayer_role_defender ? 1 : 0;
        if (multiplayer_battle_outgoing_ko_turn_id != multiplayer_battle_turn_id) {
            multiplayer_battle_outgoing_ko_turn_id = multiplayer_battle_turn_id;
            multiplayer_battle_outgoing_ko_event_mask = 0;
            multiplayer_battle_outgoing_ko_ack_ready_mask = 0;
            multiplayer_battle_outgoing_ko_ack_sent_mask = 0;
            multiplayer_battle_outgoing_ko_ack_retry_ms = 0;
        }
        if (multiplayer_battle_hp_baseline_valid &&
            multiplayer_battle_hp_baseline_turn == multiplayer_battle_turn_id) {
            for (slot = 0; slot < DW3_MP_BATTLE_PARTY_MAX; slot++) {
                int bit = 1 << slot;
                if (multiplayer_battle_hp_baseline[peer_role][slot] > 0 &&
                    commit->members[peer_role][slot].hp <= 0 &&
                    (multiplayer_battle_outgoing_ko_ack_sent_mask & bit) == 0) {
                    multiplayer_battle_outgoing_ko_event_mask |= bit;
                    if (multiplayer_battle_ko_completed_turn_id == multiplayer_battle_turn_id &&
                        (multiplayer_battle_ko_completed_member_mask &
                         (1 << (DW3_MP_BATTLE_PARTY_MAX + slot))) != 0)
                        multiplayer_battle_outgoing_ko_ack_ready_mask |= bit;
                }
            }
        }
        if (multiplayer_battle_outgoing_ko_event_mask != 0)
            port_log("multiplayer: waiting to confirm peer KO presentation turn=%u memberMask=0x%X",
                     multiplayer_battle_turn_id, multiplayer_battle_outgoing_ko_event_mask);
    }
    commit->remaining_hp[0] = commit->members[0][commit->current[0]].hp;
    commit->remaining_hp[1] = commit->members[1][commit->current[1]].hp;
    commit->remaining_hp_present = 1;
    multiplayer_battle_commit_ack_turn_id = multiplayer_battle_turn_id;
    if (!already_waiting_for_ack) multiplayer_battle_commit_ack_received = 0;
    multiplayer_battle_waiting_for_commit_ack = 1;
    if (dw3_mp_battle_commit_frame(commit, frame, sizeof(frame)) < 0 ||
        !dw3_mp_transport_send(frame)) {
        multiplayer_battle_waiting_for_commit_ack = already_waiting_for_ack;
        multiplayer_battle_commit_retry_ms = now_ms + 1000;
        if (!multiplayer_battle_commit_queue_failure_logged) {
            port_log("multiplayer: runtime commit queue unavailable turn=%u commitId=%u; retrying within 60-second deadline",
                     multiplayer_battle_turn_id, commit->commit_id);
            multiplayer_battle_commit_queue_failure_logged = 1;
        }
        return 0;
    }
    multiplayer_battle_note_sent(sequence);
    multiplayer_battle_commit_queue_failure_logged = 0;
    multiplayer_battle_commit_retry_ms = now_ms + 2000;
    {
        int damage_members = 0, healed_members = 0;
        for (role = 0; role < 2; role++)
            for (slot = 0; slot < DW3_MP_BATTLE_PARTY_MAX; slot++) {
                if (commit->hp_delta[role][slot] < 0) damage_members++;
                else if (commit->hp_delta[role][slot] > 0) healed_members++;
            }
        port_log("multiplayer: sent runtime commit turn=%u commitId=%u role=%s sequence=%u damageTotal=%d targetRole=%d targetMember=%d remainingHp(defender)=%d remainingHp(raider)=%d hpDamagedMembers=%d hpHealedMembers=%d passive=%d role=%d member=%d context=%d serial=%u amount=%d ailment_events=%d",
                 multiplayer_battle_turn_id, commit->commit_id, commit->role, sequence,
                 commit->damage_total, commit->damage_role,
                 commit->damage_member, commit->remaining_hp[0], commit->remaining_hp[1],
                 damage_members, healed_members, commit->passive_type,
                 commit->passive_role, commit->passive_member, commit->passive_context,
                 commit->passive_serial, commit->passive_amount, commit->status_events_present);
    }
    return 1;
}

static int multiplayer_battle_send_commit_ack(uint32_t commit_id, uint32_t turn_id) {
    char frame[160];
    uint32_t sequence = multiplayer_battle_next_send_sequence();
    const char *role = multiplayer_role_defender ? "defender" : "raider";
    if (dw3_mp_battle_commit_ack_frame(multiplayer_battle_id, sequence, commit_id, turn_id, role,
                                       frame, sizeof(frame)) < 0 ||
        !dw3_mp_transport_send(frame)) return 0;
    multiplayer_battle_note_sent(sequence);
    return 1;
}

static int multiplayer_battle_send_ko_ack(uint32_t turn_id, int member) {
    char frame[160];
    uint32_t sequence = multiplayer_battle_next_send_sequence();
    const char *role = multiplayer_role_defender ? "defender" : "raider";
    if (dw3_mp_battle_ko_ack_frame(multiplayer_battle_id, sequence, turn_id, role, member,
                                   frame, sizeof(frame)) < 0 ||
        !dw3_mp_transport_send(frame)) return 0;
    multiplayer_battle_note_sent(sequence);
    port_log("multiplayer: sent peer KO presentation ACK turn=%u role=%s member=%d",
             turn_id, role, member);
    return 1;
}

static void multiplayer_battle_clear_commit_transfer(void) {
    multiplayer_battle_commit_transfer_deadline_ms = 0;
    multiplayer_battle_commit_retry_ms = 0;
    multiplayer_battle_commit_queue_failure_logged = 0;
    multiplayer_battle_waiting_commit_id = 0;
    multiplayer_battle_commit_publish_started = 0;
    multiplayer_battle_outgoing_passive_type = 0;
    multiplayer_battle_outgoing_passive_role = 0;
    multiplayer_battle_outgoing_passive_member = 0;
    multiplayer_battle_outgoing_passive_context = 0;
    multiplayer_battle_outgoing_passive_serial = 0;
    multiplayer_battle_outgoing_passive_amount = 0;
}

/* The Defender's runtime snapshot decides which active members are actually
 * knocked out. Clear KO events caused only by the Raider's local RNG prediction,
 * then enqueue any authoritative KO that the local simulation did not produce. */
static void multiplayer_battle_reconcile_authoritative_knockouts(void) {
    int i, side;

    if (multiplayer_battle_ko_completed_turn_id != multiplayer_battle_commit.turn_id) {
        multiplayer_battle_ko_completed_turn_id = multiplayer_battle_commit.turn_id;
        multiplayer_battle_ko_completed_member_mask = 0;
    }

    for (i = 0; i < 99; i++) {
        FightstgEvent *event = &fightstg_events.events[i];
        int event_side, member_index;
        if (event->type != 0x14) continue;
        event_side = event->args[0] >> 4;
        member_index = event->args[1];
        if (event_side < 0 || event_side > 1 || member_index < 0 ||
            member_index >= DW3_MP_BATTLE_PARTY_MAX ||
            member_index != fightstg_battle.state.current[event_side] ||
            fightstg_battle.state.members[event_side][member_index].hp > 0) {
            event->type = 0;
            port_log("multiplayer: discarded predicted KO event side=%d member=%d",
                     event_side, member_index);
        }
    }

    for (side = 0; side < 2; side++) {
        int member_index = fightstg_battle.state.current[side];
        int completed_bit;
        int have_free_slot = 0;
        int queued_new = 0;
        int slot;
        FightstgMember *member;
        u8 event_side = (u8)(side << 4);
        if (member_index < 0 || member_index >= DW3_MP_BATTLE_PARTY_MAX) continue;
        member = &fightstg_battle.state.members[side][member_index];
        completed_bit = 1 << (side * DW3_MP_BATTLE_PARTY_MAX + member_index);
        if (member->digimon <= 0 || member->hp > 0) {
            multiplayer_battle_ko_completed_member_mask &= ~completed_bit;
            multiplayer_battle_ko_enqueue_wait_mask &= ~(1 << side);
            continue;
        }
        if (multiplayer_battle_ko_completed_member_mask & completed_bit) {
            multiplayer_battle_pending_ko_message_mask &= ~(1 << side);
            continue;
        }

        /* Keep the commit ACK closed even when the fixed-size battle event queue
         * could not accept this authoritative KO on its first attempt. */
        multiplayer_battle_pending_ko_message_mask |= 1 << side;
        if (fightstg_events.find_member(0x14, event_side, member_index) < 0) {
            for (slot = 0; slot < 99; slot++)
                if (fightstg_events.events[slot].type == 0) {
                    have_free_slot = 1;
                    break;
                }
            if (have_free_slot) {
                fightstg_events_add_knockout(event_side);
                queued_new = 1;
            } else if ((multiplayer_battle_ko_enqueue_wait_mask & (1 << side)) == 0) {
                port_log("multiplayer: KO event queue is full; keeping commit ACK closed and retrying side=%d member=%d turn=%u",
                         side, member_index, multiplayer_battle_commit.turn_id);
                multiplayer_battle_ko_enqueue_wait_mask |= 1 << side;
            }
        }
        if (fightstg_events.find_member(0x14, event_side, member_index) >= 0) {
            multiplayer_battle_ko_enqueue_wait_mask &= ~(1 << side);
            if (queued_new)
                port_log("multiplayer: queued authoritative KO side=%d member=%d hp=%d turn=%u",
                         side, member_index, member->hp, multiplayer_battle_commit.turn_id);
        }
    }
}

/* A simultaneous KO can otherwise leave each client handling the opponent's
 * KO first and waiting for the replacement that the other client has not yet
 * been allowed to choose. Resolve Defender's replacement first on both views,
 * then let the Raider's KO/replacement event continue. */
/* A nonlethal authoritative snapshot must never remain blocked behind a stale
 * KO-message bit. Keep the ACK barrier only while the current active member is
 * actually at zero HP; a real KO still waits for its message/animation callback. */
static void multiplayer_battle_validate_ko_ack_barrier(void) {
    int side;
    for (side = 0; side < 2; side++) {
        int bit = 1 << side;
        int member_index;
        FightstgMember *member;
        int event_index;
        if ((multiplayer_battle_pending_ko_message_mask & bit) == 0) continue;
        member_index = fightstg_battle.state.current[side];
        if (member_index < 0 || member_index >= DW3_MP_BATTLE_PARTY_MAX) {
            multiplayer_battle_pending_ko_message_mask &= ~bit;
            port_log("multiplayer: cleared stale KO-ACK barrier side=%d current=%d (invalid active slot)",
                     side, member_index);
            continue;
        }
        member = &fightstg_battle.state.members[side][member_index];
        event_index = fightstg_events.find_member(0x14, (u8)(side << 4), member_index);
        if (member->digimon <= 0 || member->hp > 0) {
            multiplayer_battle_pending_ko_message_mask &= ~bit;
            port_log("multiplayer: cleared stale KO-ACK barrier side=%d member=%d species=%d hp=%d event=%d",
                     side, member_index, member->digimon, member->hp, event_index);
        }
    }
}

static void multiplayer_battle_prioritize_dual_knockouts(void) {
    int member[2];
    int event_index[2];
    int side;
    int defender_side;
    int raider_side;
    int changed = 0;

    if (!multiplayer_battle_engine_active || !multiplayer_battle_active) return;
    for (side = 0; side < 2; side++) {
        member[side] = fightstg_battle.state.current[side];
        if (member[side] < 0 || member[side] >= DW3_MP_BATTLE_PARTY_MAX ||
            fightstg_battle.state.members[side][member[side]].digimon <= 0 ||
            fightstg_battle.state.members[side][member[side]].hp > 0) return;
        event_index[side] = fightstg_events.find_member(0x14, (u8)(side << 4), member[side]);
        if (event_index[side] < 0) {
            fightstg_events_add_knockout((u8)(side << 4));
            event_index[side] = fightstg_events.find_member(0x14, (u8)(side << 4), member[side]);
            changed |= event_index[side] >= 0;
        }
        if (event_index[side] < 0) return;
    }

    defender_side = multiplayer_role_defender ? 0 : 1;
    raider_side = 1 - defender_side;
    if (fightstg_events.events[event_index[defender_side]].delay >=
        fightstg_events.events[event_index[raider_side]].delay) {
        s16 raider_delay = fightstg_events.events[event_index[raider_side]].delay;
        if (raider_delay > (-32767 - 1)) {
            fightstg_events.events[event_index[defender_side]].delay = (s16)(raider_delay - 1);
            changed = 1;
        } else {
            s16 defender_delay = fightstg_events.events[event_index[defender_side]].delay;
            if (defender_delay < 32767) {
                fightstg_events.events[event_index[raider_side]].delay = (s16)(defender_delay + 1);
                changed = 1;
            }
        }
    }
    if (changed && !multiplayer_battle_dual_ko_order_logged) {
        port_log("multiplayer: simultaneous KO; ordering Defender forced replacement before Raider KO resolution");
        multiplayer_battle_dual_ko_order_logged = 1;
    }
}

static void multiplayer_battle_apply_commit(void) {
    int role, slot;
    int active_hp[2] = {-1, -1};
    int active_slot[2] = {-1, -1};
    int hp_snapshot_unchanged = 1;
    if (!multiplayer_battle_pending_commit) return;
    if (multiplayer_battle_commit.passive_type == 6 ||
        !multiplayer_battle_hp_baseline_valid ||
        multiplayer_battle_hp_baseline_turn != multiplayer_battle_commit.turn_id) {
        hp_snapshot_unchanged = 0;
    } else {
        for (role = 0; role < 2; role++) {
            if (multiplayer_battle_hp_baseline_current[role] !=
                multiplayer_battle_commit.current[role]) {
                hp_snapshot_unchanged = 0;
                break;
            }
            for (slot = 0; slot < DW3_MP_BATTLE_PARTY_MAX; slot++) {
                if (multiplayer_battle_hp_baseline[role][slot] !=
                    multiplayer_battle_commit.members[role][slot].hp) {
                    hp_snapshot_unchanged = 0;
                    break;
                }
            }
            if (!hp_snapshot_unchanged) break;
        }
    }
    for (role = 0; role < 2; role++) {
        int screen_side = multiplayer_role_defender ? role : 1 - role;
        fightstg_battle.state.current[screen_side] = multiplayer_battle_commit.current[role];
        for (slot = 0; slot < DW3_MP_BATTLE_PARTY_MAX; slot++) {
            const Dw3MpBattleRuntimeMember *source = &multiplayer_battle_commit.members[role][slot];
            FightstgMember *target = &fightstg_battle.state.members[screen_side][slot];
            u8 previous_status = target->status;
            int authoritative_hp = source->hp;
            if (multiplayer_battle_ko_completed_turn_id == multiplayer_battle_commit.turn_id &&
                source->hp > 0)
                multiplayer_battle_ko_completed_member_mask &=
                    ~(1 << (screen_side * DW3_MP_BATTLE_PARTY_MAX + slot));
            if (multiplayer_battle_commit.damage_total > 0 &&
                multiplayer_battle_commit.damage_role == role &&
                multiplayer_battle_commit.damage_member == slot &&
                multiplayer_battle_hp_baseline_valid &&
                multiplayer_battle_hp_baseline_turn == multiplayer_battle_commit.turn_id) {
                int calculated_hp = multiplayer_battle_hp_baseline[role][slot] -
                    multiplayer_battle_commit.damage_total;
                if (calculated_hp < 0) calculated_hp = 0;
                if (calculated_hp > source->max_hp) calculated_hp = source->max_hp;
                if (calculated_hp == source->hp) {
                    authoritative_hp = calculated_hp;
                    port_log("multiplayer: applied owner's aggregate action damage role=%d member=%d damage=%d hp=%d",
                             role, slot, multiplayer_battle_commit.damage_total, authoritative_hp);
                } else {
                    port_log("multiplayer: aggregate damage role=%d member=%d amount=%d plus other HP effects; applying owner's final HP=%d",
                             role, slot, multiplayer_battle_commit.damage_total, source->hp);
                }
            }
            if (multiplayer_battle_commit.hp_deltas_present &&
                multiplayer_battle_last_applied_commit_valid) {
                int hp_delta = multiplayer_battle_commit.hp_delta[role][slot];
                int expected_hp = multiplayer_battle_last_applied_commit.members[role][slot].hp + hp_delta;
                if (expected_hp < 0) expected_hp = 0;
                if (expected_hp > source->max_hp) expected_hp = source->max_hp;
                if (expected_hp != source->hp)
                    port_log("multiplayer: signed HP delta differs from final snapshot role=%d member=%d delta=%+d expected=%d authoritative=%d; applying authoritative snapshot",
                             role, slot, hp_delta, expected_hp, source->hp);
                if (hp_delta != 0)
                    port_log("multiplayer: applying synchronized HP %s role=%s member=%d amount=%d hp=%d/%d",
                             hp_delta > 0 ? "heal" : "damage",
                             role == 0 ? "defender" : "raider", slot,
                             hp_delta > 0 ? hp_delta : -hp_delta, source->hp, source->max_hp);
            }
            target->digimon = (s16)source->species;
            target->base_digimon = (s16)source->base_species;
            /* The validated snapshot's remainingHp equals this value for the
             * active member. Prefer the owner's aggregate-damage calculation
             * when it matches that snapshot; otherwise authoritative_hp already
             * contains the owner's final value after heals/passives. */
            target->hp = (s16)authoritative_hp;
            target->max_hp = (s16)source->max_hp;
            target->mp = (s16)source->mp;
            target->max_mp = (s16)source->max_mp;
            target->status = (u8)source->status;
            target->modifiers[0] = (s16)source->modifiers[0];
            target->modifiers[1] = (s16)source->modifiers[1];
            target->modifiers[2] = (s16)source->modifiers[2];
            target->modifiers[3] = (s16)source->modifiers[3];
            target->power_up = (s16)source->power_up;
            target->blasted = (u8)source->blasted;
            target->boosted = (u8)source->boosted;
            target->turns = (s16)source->turns;
            target->item = (s16)source->item;
            target->paralysis_power = (u8)source->paralysis_power;
            target->sleep_power = (u8)source->sleep_power;
            target->confusion_power = (u8)source->confusion_power;
            if (multiplayer_battle_commit.status_events_present) {
                int events_changed = multiplayer_battle_reconcile_status_events(screen_side, slot, source);
                if (previous_status != target->status || events_changed)
                    port_log("multiplayer: synchronized ailments role=%s member=%d status=0x%02X poisonDelay=%d frozenDelay=%d confusionDelay=%d sleepDelay=%d",
                             role == 0 ? "defender" : "raider", slot, target->status,
                             source->status_event_delays[0], source->status_event_delays[1],
                             source->status_event_delays[2], source->status_event_delays[3]);
            }
        }
    }
    if (multiplayer_role_defender && multiplayer_battle_result_pending) {
        int alive[2] = {0, 0};
        for (role = 0; role < 2; role++) {
            for (slot = 0; slot < DW3_MP_BATTLE_PARTY_MAX; slot++) {
                const FightstgMember *member = &fightstg_battle.state.members[role][slot];
                if (member->digimon > 0 && member->hp > 0) alive[role] = 1;
            }
        }
        if (alive[0] && alive[1]) {
            multiplayer_battle_result_pending = 0;
            multiplayer_battle_waiting_result_logged = 0;
            port_log("multiplayer: canceled predicted battle result after applying the attacker's non-lethal HP snapshot");
        } else if (alive[0] != alive[1]) {
            multiplayer_battle_winner_defender = alive[0];
        }
    }
    multiplayer_battle_pending_ko_message_mask = 0;
    multiplayer_battle_reconcile_authoritative_knockouts();
    for (slot = 0; slot < 2; slot++) {
        active_slot[slot] = fightstg_battle.state.current[slot];
        if (active_slot[slot] >= 0 && active_slot[slot] < DW3_MP_BATTLE_PARTY_MAX)
            active_hp[slot] = fightstg_battle.state.members[slot][active_slot[slot]].hp;
    }
    port_log("multiplayer: commit KO-ACK barrier mask=%d activeHP=%d,%d current=%d,%d",
             multiplayer_battle_pending_ko_message_mask, active_hp[0], active_hp[1],
             active_slot[0], active_slot[1]);
    multiplayer_battle_waiting_for_next_turn = 1;
    multiplayer_battle_last_commit_ack_turn_id = multiplayer_battle_commit.turn_id;
    multiplayer_battle_last_applied_commit = multiplayer_battle_commit;
    multiplayer_battle_last_applied_commit_valid = 1;
    multiplayer_battle_pending_commit_ack_turn_id = multiplayer_battle_commit.turn_id;
    multiplayer_battle_pending_commit_ack_id = multiplayer_battle_commit.commit_id;
    multiplayer_battle_pending_commit_ack = 1;
    multiplayer_battle_pending_commit = 0;
    multiplayer_battle_hold_hp_display = 0;
    multiplayer_battle_hp_bar_sync_pending = 1;
    multiplayer_battle_hp_bar_force_snap_pending = 0;
    multiplayer_battle_commit_hp_bar_applied = hp_snapshot_unchanged;
    multiplayer_battle_hp_bar_confirmed_commit_id = 0;
    multiplayer_battle_hp_bar_confirmed_mask = 0;
    multiplayer_battle_hp_bar_callback_count = 0;
    multiplayer_battle_hp_bar_actual_member[0] = multiplayer_battle_hp_bar_actual_member[1] = -1;
    multiplayer_battle_hp_bar_actual_hp[0] = multiplayer_battle_hp_bar_actual_hp[1] = -1;
    multiplayer_battle_hp_bar_actual_moving[0] = multiplayer_battle_hp_bar_actual_moving[1] = -1;
    multiplayer_battle_commit_hp_bar_deadline_ms = 0;
    multiplayer_battle_passive_waiting_commit = 0;
    multiplayer_battle_waiting_commit = 0;
    multiplayer_battle_waiting_for_forced_switch_commit = 0;
    port_log("multiplayer: applied runtime commit turn=%u totalDamage=%d hpDeltasPresent=%d; queuing ACK",
             multiplayer_battle_commit.turn_id, multiplayer_battle_commit.damage_total,
             multiplayer_battle_commit.hp_deltas_present);
    port_log("multiplayer: authoritative active remaining HP defender=%d raider=%d current=%d,%d",
             multiplayer_battle_commit.remaining_hp[0], multiplayer_battle_commit.remaining_hp[1],
             multiplayer_battle_commit.current[0], multiplayer_battle_commit.current[1]);
    if (hp_snapshot_unchanged)
        port_log("multiplayer: HP snapshot unchanged with no active-member switch; ACK does not wait for a HUD lerp turn=%u",
                 multiplayer_battle_commit.turn_id);
}

/* The remote side's current combatant is rendered in model slot 0x10. A peer
 * commit can change that member/form without running the local player's normal
 * switch animation, so reconcile the model only at the event boundary. */
static void multiplayer_battle_sync_remote_model(void) {
    FightstgSlots *slots;
    FightstgMember *member;
    FightstgModelParams *params;
    s32 current;
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active || multiplayer_battle_suspended) return;
    current = fightstg_battle.state.current[1];
    if (current < 0 || current >= DW3_MP_BATTLE_PARTY_MAX) return;
    member = &fightstg_battle.state.members[1][current];
    if (member->digimon <= 0 || member->hp <= 0) return;
    slots = (FightstgSlots *)heap_objects.find(0x14, -1, -1);
    if (slots == NULL) return;
    if (slots->get_model_id(slots, 0x10) != member->digimon) {
        slots->add(slots, 0x10, member->digimon, 1);
        slots->reset_pos(slots, 0x10);
        port_log("multiplayer: reconciled opponent model slot=0x10 species=%d", member->digimon);
    }
    params = slots->get_params(slots, 0x10);
    if (params != NULL) params->layers[0].shown = 1;
}

/* The field proxy belongs to the old map heap by the time a PvP disconnect is
 * reported. Forget its pointers without dereferencing that replaced heap; fresh
 * field poses recreate it after a successful reconnect. */
static void multiplayer_forget_field_proxy_after_battle_disconnect(void) {
    multiplayer_remote_target_actor = NULL;
    multiplayer_remote_target_actor_map = RAIDER_MAP_UNUSED;
    multiplayer_remote_target_render_reset();
    multiplayer_remote_target_pose_valid = 0;
    multiplayer_remote_target_history_clear();
    multiplayer_remote_target_pose_logged = 0;
    multiplayer_remote_pose_valid = 0;
    multiplayer_remote_pose_history_clear();
    player_raider.actor = NULL;
    player_raider.target = NULL;
}

/* A forced-switch choice is authoritative for the KO that caused it. Different
 * RNG histories can leave one client without the matching KO event, especially
 * for instant-death techniques. Queue that missing event on the main game thread
 * so the peer can consume the choice instead of waiting forever for a local
 * prediction that may never happen. */
static void multiplayer_battle_ensure_remote_forced_knockout(void) {
    int member_index;
    FightstgMember *member;

    if (!multiplayer_battle_pending_forced_switch || !multiplayer_battle_engine_active ||
        !multiplayer_battle_active) return;
    member_index = multiplayer_battle_pending_forced_switch_from;
    if (member_index < 0 || member_index >= DW3_MP_BATTLE_PARTY_MAX) return;

    fightstg_battle.state.current[1] = member_index;
    if (fightstg_events.find_member(0x14, 0x10, member_index) >= 0) return;

    member = &fightstg_battle.state.members[1][member_index];
    if (member->digimon <= 0) {
        port_log("multiplayer: cannot queue authoritative forced KO; remote slot=%d is empty",
                 member_index);
        return;
    }
    if (member->hp > 0) {
        port_log("multiplayer: forced-switch choice confirms predicted KO mismatch slot=%d local_hp=%d",
                 member_index, member->hp);
        member->hp = 0;
    }
    fightstg_events_add_knockout(0x10);
    port_log("multiplayer: queued missing authoritative forced KO slot=%d replacement=%d species=%d",
             member_index, multiplayer_battle_pending_forced_switch_member,
             multiplayer_battle_pending_forced_switch_species);
}

/* WFIGHTMN calls this before taking its next event. The Defender commits the
 * preceding action first; the Raider waits for that commit and the next turn. */
static int multiplayer_battle_passive_role_screen_side(int role) {
    int local_role = multiplayer_role_defender ? 0 : 1;
    return role == local_role ? 0 : 1;
}

static int multiplayer_battle_passive_context_index(int context) {
    return context == 0 ? 0 : 1;
}

static int multiplayer_battle_passive_commit_animation_complete(void) {
    const Dw3MpBattleCommit *commit = &multiplayer_battle_last_applied_commit;
    if (!multiplayer_battle_last_applied_commit_valid || commit->passive_type != 6 ||
        commit->passive_role < 0 || commit->passive_role > 1 ||
        commit->passive_member < 0 || commit->passive_member >= DW3_MP_BATTLE_PARTY_MAX ||
        commit->passive_serial == 0) return 0;
    return multiplayer_battle_passive_completed[commit->passive_role][commit->passive_member]
        [multiplayer_battle_passive_context_index(commit->passive_context)] >= commit->passive_serial;
}

/* The action owner must also present the KO locally. Usually its deterministic
 * event queue already contains this event; repair a missing entry from the
 * committed owner-side KO mask and hold the queue until it can be presented. */
static int multiplayer_battle_ensure_owned_peer_ko_event(void) {
    int member;
    int current;
    u8 peer_side = 0x10;
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active ||
        multiplayer_battle_outgoing_ko_event_mask == 0) return 1;
    current = fightstg_battle.state.current[1];
    if (current < 0 || current >= DW3_MP_BATTLE_PARTY_MAX) return 1;
    if (fightstg_battle.state.members[1][current].hp > 0) return 1;
    if ((multiplayer_battle_ko_completed_member_mask &
         (1 << (DW3_MP_BATTLE_PARTY_MAX + current))) != 0) return 1;
    if (fightstg_events.taken >= 0 && fightstg_events.taken < 99 &&
        fightstg_events.taken_type == 0x14 &&
        fightstg_events.events[fightstg_events.taken].args[0] == peer_side &&
        fightstg_events.events[fightstg_events.taken].args[1] == current) return 1;
    if (fightstg_events.find_member(0x14, peer_side, current) >= 0) return 1;
    member = current;
    fightstg_events_add_knockout(peer_side);
    if (fightstg_events.find_member(0x14, peer_side, member) < 0) return 0;
    port_log("multiplayer: queued missing owner-side KO presentation turn=%u member=%d",
             multiplayer_battle_outgoing_ko_turn_id, member);
    return 1;
}

int def_multiplayer_battle_before_event(int next_event_type, int next_event_side, int next_event_member,
                                        int next_event_context) {
    int local_turn_owner;
    int local_commit_authority;
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active) return 1;
    multiplayer_battle_prioritize_dual_knockouts();
    multiplayer_battle_ensure_remote_forced_knockout();
    if (multiplayer_battle_pending_forced_switch) {
        int queued_side, queued_member, queued_context;
        next_event_type = fightstg_events_peek_next(&queued_side, &queued_member, &queued_context);
        next_event_side = queued_side;
        next_event_member = queued_member;
        next_event_context = queued_context;
    }
    if (multiplayer_role_defender && multiplayer_battle_pending_outgoing_turn) {
        if (!multiplayer_battle_send_turn(multiplayer_battle_outgoing_turn_defender,
                                          multiplayer_battle_outgoing_turn_member,
                                          multiplayer_battle_outgoing_turn_id)) return 0;
    }
    local_turn_owner = multiplayer_battle_turn_owner_defender == multiplayer_role_defender;
    local_commit_authority = local_turn_owner ||
        (multiplayer_role_defender && multiplayer_battle_defender_override_commit);
    if (multiplayer_battle_turn_dirty) {
        multiplayer_battle_waiting_for_next_turn = 1;
        if (local_commit_authority) {
            /* Publish the completed action immediately. The receiver applies the
             * authoritative snapshot and ACKs it before either event queue advances;
             * local HUD animation is visual and must not block turn synchronization. */
            if (!multiplayer_battle_commit_publish_started) {
                multiplayer_battle_hold_hp_display = 0;
                multiplayer_battle_hp_bar_sync_pending = 1;
                multiplayer_battle_commit_publish_started = 1;
            }
            if (!multiplayer_battle_send_commit()) return 0;
            multiplayer_battle_turn_dirty = 0;
            multiplayer_battle_commit_publish_started = 0;
            multiplayer_battle_defender_override_commit = 0;
            port_log("multiplayer: local turn owner queued action snapshot; waiting for receiver apply/ACK before advancing turn=%u role=%s",
                     multiplayer_battle_turn_id, multiplayer_role_defender ? "defender" : "raider");
        } else {
            multiplayer_battle_turn_dirty = 0;
            multiplayer_battle_waiting_commit = 1;
        }
    }
    if (multiplayer_battle_waiting_for_commit_ack) {
        if (multiplayer_battle_peer_disconnected) {
            multiplayer_battle_waiting_for_commit_ack = 0;
            multiplayer_battle_commit_ack_received = 0;
            multiplayer_battle_commit_transfer_deadline_ms = 0;
            multiplayer_battle_commit_retry_ms = 0;
            multiplayer_battle_capture_hp_baseline(multiplayer_battle_turn_id);
            multiplayer_battle_hold_hp_display = 0;
            port_log("multiplayer: continuing local turn after peer disconnect without commit ACK turn=%u",
                     multiplayer_battle_turn_id);
        } else if (!multiplayer_battle_commit_ack_received) return 0;
        multiplayer_battle_waiting_for_commit_ack = 0;
        multiplayer_battle_commit_ack_received = 0;
        multiplayer_battle_hold_hp_display = 0;
        multiplayer_battle_waiting_for_forced_switch_commit = 0;
    }
    /* If local prediction omitted the KO event, enqueue it only after the peer
     * has applied this committed result. Never let the owner skip the presentation. */
    if (!multiplayer_battle_ensure_owned_peer_ko_event()) return 0;
    /* The Raider must present its own authoritative KO event after receiving the
     * victim's HP/animation ACK, but before applying an incoming switch snapshot.
     * Otherwise the switch commit changes the remote current slot first and the KO
     * animation appears late, after the replacement. */
    if (!multiplayer_role_defender && next_event_type == 0x14 && next_event_member >= 0 &&
        next_event_member < DW3_MP_BATTLE_PARTY_MAX && ((next_event_side >> 4) & 1) == 1 &&
        multiplayer_battle_outgoing_ko_turn_id == multiplayer_battle_turn_id &&
        (multiplayer_battle_outgoing_ko_event_mask & (1 << next_event_member)) != 0) {
        port_log("multiplayer: allowing Raider action owner's KO animation before forced switch turn=%u member=%d",
                 multiplayer_battle_turn_id, next_event_member);
        return 1;
    }
    /* A received turn-owner snapshot is authoritative even if this client's local
     * speed/event queue did not mark the turn dirty (for example, an instant KO
     * produced by a different local RNG roll). Always apply it before the next
     * battle event can run. */
    if (multiplayer_battle_pending_commit) {
        multiplayer_battle_waiting_commit = 1;
        multiplayer_battle_waiting_for_next_turn = 1;
    }
    if (multiplayer_battle_waiting_for_forced_switch_commit) {
        multiplayer_battle_waiting_commit = 1;
        multiplayer_battle_waiting_for_next_turn = 1;
    }
    if (multiplayer_battle_peer_disconnected && !multiplayer_battle_pending_commit) {
        multiplayer_battle_waiting_commit = 0;
        multiplayer_battle_waiting_for_forced_switch_commit = 0;
        multiplayer_battle_passive_waiting_commit = 0;
        multiplayer_battle_hold_hp_display = 0;
    }
    if (multiplayer_battle_waiting_commit) {
        if (!multiplayer_battle_pending_commit) return 0;
        if (multiplayer_battle_commit.passive_type == 6 &&
            multiplayer_battle_commit.passive_role >= 0 && multiplayer_battle_commit.passive_role <= 1 &&
            multiplayer_battle_commit.passive_member >= 0 &&
            multiplayer_battle_commit.passive_member < DW3_MP_BATTLE_PARTY_MAX &&
            multiplayer_battle_commit.passive_serial != 0 &&
            multiplayer_battle_passive_completed[multiplayer_battle_commit.passive_role]
                [multiplayer_battle_commit.passive_member]
                [multiplayer_battle_passive_context_index(multiplayer_battle_commit.passive_context)] <
                    multiplayer_battle_commit.passive_serial) {
            int event_role = multiplayer_battle_commit.passive_role;
            int event_member = multiplayer_battle_commit.passive_member;
            int event_context = multiplayer_battle_commit.passive_context;
            int event_side = multiplayer_battle_passive_role_screen_side(event_role);
            if (!fightstg_events_force_regen_now((u8)(event_side << 4), event_member, event_context)) {
                port_log("multiplayer: no free event slot for peer regen role=%d member=%d context=%d; applying snapshot",
                         event_role, event_member, event_context);
                multiplayer_battle_apply_commit();
            } else {
                if (next_event_type == 6 && ((next_event_side >> 4) & 1) == event_side &&
                    next_event_member == event_member && next_event_context == event_context) {
                    port_log("multiplayer: playing peer regen before applying commit role=%d member=%d context=%d serial=%u amount=%d",
                             event_role, event_member, event_context, multiplayer_battle_commit.passive_serial,
                             multiplayer_battle_commit.passive_amount);
                    return 1;
                }
                return 0;
            }
        } else {
            multiplayer_battle_apply_commit();
        }
    }
    multiplayer_battle_sync_remote_model();
    if (multiplayer_battle_pending_commit_ack && multiplayer_battle_peer_disconnected &&
        multiplayer_battle_pending_ko_message_mask == 0) {
        multiplayer_battle_pending_commit_ack = 0;
        multiplayer_battle_pending_commit_ack_turn_id = 0;
        multiplayer_battle_pending_commit_ack_id = 0;
        multiplayer_battle_commit_transfer_deadline_ms = 0;
        multiplayer_battle_commit_retry_ms = 0;
        multiplayer_battle_hold_hp_display = 0;
        multiplayer_battle_hp_bar_sync_pending = 0;
        multiplayer_battle_hp_bar_force_snap_pending = 0;
        multiplayer_battle_commit_hp_bar_applied = 0;
        multiplayer_battle_commit_hp_bar_deadline_ms = 0;
    }
    if (multiplayer_battle_pending_commit_ack) {
        int event_side = (next_event_side >> 4) & 1;
        multiplayer_battle_reconcile_authoritative_knockouts();
        if (next_event_type == 0x14 && next_event_member >= 0 && next_event_member <
                DW3_MP_BATTLE_PARTY_MAX &&
            (multiplayer_battle_pending_ko_message_mask & (1 << event_side)) != 0 &&
            next_event_member == fightstg_battle.state.current[event_side]) {
            if (!multiplayer_battle_commit_hp_bar_applied) {
                port_log("multiplayer: holding authoritative KO message until committed HP bars reach target side=%d member=%d",
                         event_side, next_event_member);
                return 0;
            }
            port_log("multiplayer: allowing authoritative KO message after committed HP bars reached target side=%d member=%d",
                     event_side, next_event_member);
            return 1;
        }
        return 0;
    }
    if (multiplayer_role_defender) return 1;
    if (multiplayer_battle_timeout_waiting_next_turn && !multiplayer_battle_pending_turn) return 0;
    if (multiplayer_battle_passive_waiting_commit && !multiplayer_battle_peer_disconnected) return 0;
    return multiplayer_battle_pending_turn || multiplayer_battle_result_pending ||
        (multiplayer_battle_peer_disconnected && !multiplayer_role_defender && next_event_type == 2) ||
        multiplayer_battle_disconnect_expired ||
        (!multiplayer_battle_passive_waiting_commit && (next_event_type == 5 || next_event_type == 6));
}

/* The Raider must display the authoritative KO before acknowledging the
 * snapshot. Releasing the ACK at the message boundary lets the Defender open
 * its replacement menu while the Raider waits for the chosen replacement. */
void def_multiplayer_battle_ko_message_complete(int event_side, int event_member) {
    int side = (event_side >> 4) & 1;
    int bit = 1 << side;
    int remaining;
    int peer_screen_side;
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active || event_member < 0 ||
        event_member >= DW3_MP_BATTLE_PARTY_MAX) return;

    if (multiplayer_battle_ko_completed_turn_id != multiplayer_battle_turn_id) {
        multiplayer_battle_ko_completed_turn_id = multiplayer_battle_turn_id;
        multiplayer_battle_ko_completed_member_mask = 0;
    }
    multiplayer_battle_ko_completed_member_mask |= 1 << (side * DW3_MP_BATTLE_PARTY_MAX + event_member);
    multiplayer_battle_ko_enqueue_wait_mask &= ~(1 << side);

    /* The action owner receives the defender's snapshot ACK before its own event
     * queue can reach this KO. Tell the knocked-out peer only after this client has
     * also completed the normal KO animation/message; that keeps its switch menu
     * behind both clients' KO presentation. */
    peer_screen_side = 1;
    if (side == peer_screen_side &&
        multiplayer_battle_outgoing_ko_turn_id == multiplayer_battle_turn_id &&
        (multiplayer_battle_outgoing_ko_event_mask & (1 << event_member)) != 0) {
        multiplayer_battle_outgoing_ko_ack_ready_mask |= 1 << event_member;
        multiplayer_battle_outgoing_ko_ack_retry_ms = 0;
        if (multiplayer_battle_send_ko_ack(multiplayer_battle_outgoing_ko_turn_id, event_member)) {
            multiplayer_battle_outgoing_ko_event_mask &= ~(1 << event_member);
            multiplayer_battle_outgoing_ko_ack_ready_mask &= ~(1 << event_member);
            multiplayer_battle_outgoing_ko_ack_sent_mask |= 1 << event_member;
        }
    }

    if (!multiplayer_battle_pending_commit_ack ||
        (multiplayer_battle_pending_ko_message_mask & bit) == 0 ||
        fightstg_battle.state.current[side] != event_member) return;
    remaining = multiplayer_battle_pending_ko_message_mask & ~bit;
    multiplayer_battle_pending_ko_message_mask = remaining;
    port_log("multiplayer: authoritative KO message completed side=%d member=%d; releasing commit ACK before forced-switch/result handoff; remaining KO mask=0x%X",
             side, event_member, remaining);
}

int def_multiplayer_battle_ko_switch_ready(int event_side, int event_member) {
    int side = (event_side >> 4) & 1;
    int bit;
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active || side != 0 ||
        event_member < 0 || event_member >= DW3_MP_BATTLE_PARTY_MAX) return 1;
    if (multiplayer_battle_peer_disconnected) return 1;
    if (multiplayer_battle_waiting_peer_ko_turn_id != multiplayer_battle_turn_id) return 1;
    bit = 1 << event_member;
    return (multiplayer_battle_waiting_peer_ko_mask & bit) == 0;
}

/* Called after take_next removed an event. TURN frames choose whose action
 * that event represents; the local copy's speed queue only supplies timing. */
void def_multiplayer_battle_after_event_take(int *event_type) {
    if (event_type == NULL || !multiplayer_battle_engine_active || !multiplayer_battle_active ||
        (*event_type != 2 && *event_type != 3)) return;
    if (multiplayer_role_defender) {
        int side = *event_type == 2 ? 0 : 1;
        int owner_defender = side == 0;
        uint32_t turn_id = multiplayer_battle_turn_id + 1;
        if (turn_id == 0) turn_id = 1;
        multiplayer_battle_turn_owner_defender = owner_defender;
        multiplayer_battle_turn_id = turn_id;
        multiplayer_battle_turn_dirty = 1;
        multiplayer_battle_hold_hp_display = 1;
        multiplayer_battle_capture_hp_baseline(turn_id);
        multiplayer_battle_waiting_for_next_turn = 0;
        multiplayer_battle_local_command_sent = 0;
        multiplayer_battle_outgoing_turn_defender = owner_defender;
        multiplayer_battle_outgoing_turn_member = fightstg_battle.state.current[side];
        multiplayer_battle_outgoing_turn_id = turn_id;
        port_log("multiplayer: Defender selected turn=%u owner=%s member=%d event=%d",
                 turn_id, owner_defender ? "defender" : "raider",
                 multiplayer_battle_outgoing_turn_member, *event_type);
        multiplayer_battle_pending_outgoing_turn =
            !multiplayer_battle_send_turn(owner_defender, multiplayer_battle_outgoing_turn_member, turn_id);
        if (multiplayer_battle_pending_outgoing_turn)
            port_log("multiplayer: turn frame queued for retry turn=%u", turn_id);
    } else {
        int owner_defender;
        int side;
        if (!multiplayer_battle_pending_turn) {
            if (!multiplayer_battle_peer_disconnected) return;
            if (multiplayer_battle_timeout_waiting_next_turn) {
                multiplayer_battle_timeout_waiting_next_turn = 0;
                return;
            }
            if (*event_type != 2) return;
            multiplayer_battle_turn_id++;
            if (multiplayer_battle_turn_id == 0) multiplayer_battle_turn_id = 1;
            multiplayer_battle_turn_owner_defender = 0;
            multiplayer_battle_capture_hp_baseline(multiplayer_battle_turn_id);
            multiplayer_battle_turn_dirty = 0;
            multiplayer_battle_waiting_for_next_turn = 0;
            multiplayer_battle_local_command_sent = 0;
            multiplayer_battle_timeout_waiting_next_turn = 0;
            multiplayer_battle_hold_hp_display = 0;
            multiplayer_battle_outgoing_turn_member = fightstg_battle.state.current[0];
            multiplayer_battle_outgoing_turn_id = multiplayer_battle_turn_id;
            multiplayer_battle_outgoing_turn_defender = 0;
            multiplayer_battle_pending_outgoing_turn =
                !multiplayer_battle_send_turn(0, multiplayer_battle_outgoing_turn_member, multiplayer_battle_turn_id);
            port_log("multiplayer: surviving Raider takes local turn=%u while Defender is disconnected",
                     multiplayer_battle_turn_id);
            return;
        }
        owner_defender = multiplayer_battle_pending_turn_defender;
        side = owner_defender ? 1 : 0; /* Raider's local side 0; remote Defender side 1. */
        fightstg_battle.state.current[side] = multiplayer_battle_pending_turn_member;
        *event_type = owner_defender ? 3 : 2;
        multiplayer_battle_turn_owner_defender = owner_defender;
        multiplayer_battle_pending_turn = 0;
        multiplayer_battle_capture_hp_baseline(multiplayer_battle_turn_id);
        multiplayer_battle_turn_dirty = 1;
        multiplayer_battle_waiting_for_next_turn = 0;
        multiplayer_battle_local_command_sent = 0;
        multiplayer_battle_hold_hp_display = 1;
        port_log("multiplayer: accepted turn=%u owner=%s local=%s member=%d event=%d",
                 multiplayer_battle_turn_id, owner_defender ? "defender" : "raider",
                 multiplayer_role_defender ? "defender" : "raider",
                 multiplayer_battle_pending_turn_member, *event_type);
    }
}

/* A regen event is a passive gear animation outside the action object that
 * triggered the turn commit. Make the Defender publish its resulting runtime
 * state only after that event handler and its animation/message have finished.
 * before_event then waits for the Raider's commit ACK before either peer can
 * take the following event or open another turn. */
void def_multiplayer_battle_after_event_complete(int event_type, int event_side,
                                                 int event_member, int event_context, int event_amount) {
    int screen_side;
    int role;
    int context_index;
    uint32_t serial;
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active || event_type != 6 ||
        event_member < 0 || event_member >= DW3_MP_BATTLE_PARTY_MAX) return;
    screen_side = (event_side >> 4) & 1;
    role = screen_side == 0 ? (multiplayer_role_defender ? 0 : 1) :
                              (multiplayer_role_defender ? 1 : 0);
    context_index = multiplayer_battle_passive_context_index(event_context);
    serial = ++multiplayer_battle_passive_completed[role][event_member][context_index];
    if (multiplayer_role_defender) {
        multiplayer_battle_outgoing_passive_type = 6;
        multiplayer_battle_outgoing_passive_role = role;
        multiplayer_battle_outgoing_passive_member = event_member;
        multiplayer_battle_outgoing_passive_context = event_context;
        multiplayer_battle_outgoing_passive_serial = serial;
        multiplayer_battle_outgoing_passive_amount = event_amount;
        multiplayer_battle_turn_dirty = 1;
        multiplayer_battle_defender_override_commit = 1;
        multiplayer_battle_waiting_for_next_turn = 1;
        port_log("multiplayer: authoritative regen animation complete role=%d member=%d context=%d serial=%u amount=%d turn=%u",
                 role, event_member, event_context, serial, event_amount, multiplayer_battle_turn_id);
    } else {
        /* Local gear regen is never independently scheduled on the Raider, so a
         * context-0 event here was forced by the matching Defender commit. Remove
         * its recurring queue entry; each later regen tick is authoritative too. */
        if (event_context == 0 && fightstg_events.taken >= 0 && fightstg_events.taken < 99) {
            FightstgEvent *event = &fightstg_events.events[fightstg_events.taken];
            if (event->type == 6 && event->args[0] == event_side &&
                event->args[1] == event_member && event->args[2] == event_context)
                event->type = 0;
        }
        multiplayer_battle_passive_waiting_commit = 1;
        port_log("multiplayer: local regen animation complete role=%d member=%d context=%d serial=%u amount=%d; waiting for Defender commit",
                 role, event_member, event_context, serial, event_amount);
    }
}

int def_multiplayer_battle_passive_regen_amount(int event_side, int event_member, int event_context,
                                                int *amount) {
    int screen_side;
    int role;
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active || multiplayer_role_defender ||
        !multiplayer_battle_pending_commit || multiplayer_battle_commit.passive_type != 6 || amount == NULL ||
        event_member != multiplayer_battle_commit.passive_member ||
        event_context != multiplayer_battle_commit.passive_context ||
        multiplayer_battle_commit.passive_serial == 0) return 0;
    screen_side = (event_side >> 4) & 1;
    role = screen_side == 0 ? 1 : 0;
    if (role != multiplayer_battle_commit.passive_role ||
        multiplayer_battle_passive_completed[role][event_member]
            [multiplayer_battle_passive_context_index(event_context)] >=
            multiplayer_battle_commit.passive_serial) return 0;
    *amount = multiplayer_battle_commit.passive_amount;
    return 1;
}

int def_multiplayer_battle_submit_command(int *command, int *arg, int *arg2, int *team_tech) {
    char frame[224];
    const char *role = multiplayer_role_defender ? "defender" : "raider";
    uint32_t sequence;
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active) return 1;
    if (multiplayer_battle_turn_owner_defender != multiplayer_role_defender ||
        command == NULL || arg == NULL || arg2 == NULL || team_tech == NULL) return 0;
    if (multiplayer_battle_pending_turn) return 0;
    if (multiplayer_battle_local_command_sent) return 1;
    if (multiplayer_battle_pending_outgoing_turn || multiplayer_battle_waiting_for_commit_ack ||
        multiplayer_battle_waiting_commit || multiplayer_battle_waiting_for_next_turn) return 0;
    /* Items, escape, Blast, and other unsupported commands cannot be replayed
     * safely on the peer. Attack, techniques, forms, member switches, and team
     * techniques are mirrored. */
    if ((*command != 0 && *command != 2 && *command != 4 && *command != 5 && *command != 6) ||
        (*command == 2 && (*arg2 <= 0 || *arg2 > 65535)) ||
        (*command == 5 && (*arg < 0 || *arg >= DW3_MP_BATTLE_PARTY_MAX)) ||
        (*command == 5 && (*arg2 <= 0 || records_get_digimon_func(*arg2) == NULL)) ||
        (*command == 6 && (*team_tech <= 0 || *team_tech > 65535))) {
        port_log("multiplayer: PvP command %d mapped to attack for remote-side compatibility", *command);
        *command = 0;
        *arg = 0;
        *arg2 = 0;
        *team_tech = 0;
    }
    sequence = multiplayer_battle_next_send_sequence();
    if (dw3_mp_battle_command_frame(multiplayer_battle_id, sequence, multiplayer_battle_turn_id,
                                    role, fightstg_battle.state.current[0], *command,
                                    *arg, *arg2, *team_tech, frame, sizeof(frame)) < 0 ||
        !dw3_mp_transport_send(frame)) return 0;
    multiplayer_battle_note_sent(sequence);
    multiplayer_battle_local_command_sent = 1;
    multiplayer_battle_waiting_for_next_turn = 1;
    port_log("multiplayer: sent PvP command turn=%u role=%s command=%d arg=%d arg2=%d sequence=%u",
             multiplayer_battle_turn_id, role, *command, *arg, *arg2, sequence);
    return 1;
}

int def_multiplayer_battle_local_forced_switch_is_open(void) {
    return multiplayer_battle_engine_active && multiplayer_battle_active &&
        multiplayer_battle_local_forced_switch_open;
}

void def_multiplayer_battle_begin_forced_switch(void) {
    int current = fightstg_battle.state.current[0];
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active ||
        current < 0 || current >= DW3_MP_BATTLE_PARTY_MAX ||
        fightstg_battle.state.members[0][current].hp > 0) return;
    multiplayer_battle_local_forced_switch_open = 1;
    multiplayer_battle_forced_switch_sent = 0;
    multiplayer_battle_waiting_for_forced_switch = 0;
    port_log("multiplayer: local forced-switch menu opened turn=%u member=%d",
             multiplayer_battle_turn_id, fightstg_battle.state.current[0]);
}

int def_multiplayer_battle_submit_forced_switch(int slot, int species) {
    char frame[224];
    const char *role = multiplayer_role_defender ? "defender" : "raider";
    uint32_t sequence;
    int current = fightstg_battle.state.current[0];
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active) return 1;
    if (!multiplayer_battle_local_forced_switch_open || current < 0 || current >= DW3_MP_BATTLE_PARTY_MAX ||
        slot < 0 || slot >= DW3_MP_BATTLE_PARTY_MAX || slot == current ||
        species <= 0 || records_get_digimon_func(species) == NULL ||
        fightstg_battle.state.members[0][slot].digimon <= 0 || fightstg_battle.state.members[0][slot].hp <= 0)
        return 0;
    if (multiplayer_battle_forced_switch_sent) return 1;
    sequence = multiplayer_battle_next_send_sequence();
    if (dw3_mp_battle_command_frame(multiplayer_battle_id, sequence, multiplayer_battle_turn_id,
                                    role, current, 7, slot, species, 0,
                                    frame, sizeof(frame)) < 0 || !dw3_mp_transport_send(frame)) return 0;
    multiplayer_battle_note_sent(sequence);
    multiplayer_battle_forced_switch_sent = 1;
    multiplayer_battle_waiting_for_next_turn = 1;
    multiplayer_battle_waiting_for_forced_switch_commit = 1;
    if (!multiplayer_role_defender) multiplayer_battle_waiting_commit = 1;
    port_log("multiplayer: sent forced switch turn=%u role=%s from=%d to=%d species=%d sequence=%u",
             multiplayer_battle_turn_id, role, current, slot, species, sequence);
    return 1;
}

void def_multiplayer_battle_wait_for_forced_switch(void) {
    if (multiplayer_battle_engine_active && multiplayer_battle_active &&
        !multiplayer_battle_pending_forced_switch)
        multiplayer_battle_waiting_for_forced_switch = 1;
}

int def_multiplayer_battle_take_forced_switch(int *slot, int *species) {
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active ||
        !multiplayer_battle_pending_forced_switch || slot == NULL || species == NULL) return 0;
    *slot = multiplayer_battle_pending_forced_switch_member;
    *species = multiplayer_battle_pending_forced_switch_species;
    fightstg_battle.state.current[1] = multiplayer_battle_pending_forced_switch_from;
    multiplayer_battle_pending_forced_switch = 0;
    multiplayer_battle_pending_forced_switch_from = 0;
    multiplayer_battle_waiting_for_next_turn = 1;
    return 1;
}

void def_multiplayer_battle_end_forced_switch(void) {
    int local_choice = multiplayer_battle_local_forced_switch_open;
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active) return;
    multiplayer_battle_local_forced_switch_open = 0;
    multiplayer_battle_forced_switch_sent = 0;
    multiplayer_battle_waiting_for_forced_switch = 0;
    multiplayer_battle_waiting_for_next_turn = 1;
    if (multiplayer_role_defender) {
        /* A switch changes the active member outside the attacking turn's action
         * result. Keep the Defender as its snapshot source, after the entrance has
         * updated current[] and the new model. */
        multiplayer_battle_turn_dirty = 1;
        multiplayer_battle_defender_override_commit = 1;
    } else if (local_choice || multiplayer_battle_waiting_for_forced_switch_commit) {
        multiplayer_battle_waiting_for_forced_switch_commit = 1;
        multiplayer_battle_waiting_commit = 1;
    }
}

static void multiplayer_battle_timeout_force_opponent_event(void) {
    int timed_out_screen_side;
    int opponent_event_type;
    int event_index;
    if (!multiplayer_battle_turn_timeout_pending ||
        multiplayer_battle_turn_timeout_id != multiplayer_battle_turn_id) return;
    timed_out_screen_side = multiplayer_battle_turn_timeout_owner_defender == multiplayer_role_defender ? 0 : 1;
    opponent_event_type = timed_out_screen_side == 0 ? 3 : 2;
    event_index = fightstg_events.find(opponent_event_type);
    if (event_index >= 0) {
        fightstg_events.events[event_index].delay = 0;
    } else if (opponent_event_type == 2) {
        fightstg_events_add_party_turn(0);
    } else {
        fightstg_events_add_enemy_turn(0);
    }
    multiplayer_battle_turn_timeout_pending = 0;
    multiplayer_battle_turn_timer_active = 0;
    multiplayer_battle_turn_timer_deadline_ms = 0;
    multiplayer_battle_pending_command = 0;
    multiplayer_battle_local_command_sent = 0;
    multiplayer_battle_waiting_for_next_turn = 1;
    multiplayer_battle_timeout_waiting_next_turn = 1;
    if (multiplayer_role_defender) {
        /* A timed-out owner cannot publish an action result. Defender sends the
         * unchanged timeout snapshot so both event queues can move on. */
        multiplayer_battle_turn_dirty = 1;
        multiplayer_battle_defender_override_commit = 1;
    }
    port_log("multiplayer: timeout advanced event queue turn=%u timedOutRole=%s nextEvent=%d",
             multiplayer_battle_turn_id,
             multiplayer_battle_turn_timeout_owner_defender ? "defender" : "raider",
             opponent_event_type);
}

int def_multiplayer_battle_consume_local_turn_timeout(void) {
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active ||
        !multiplayer_battle_turn_timeout_pending ||
        multiplayer_battle_turn_timeout_id != multiplayer_battle_turn_id ||
        multiplayer_battle_turn_timeout_owner_defender != multiplayer_role_defender ||
        multiplayer_battle_local_forced_switch_open) return 0;
    multiplayer_battle_timeout_force_opponent_event();
    /* This handler has already consumed the local party event, so put its next
     * speed-queue action back behind the opponent's now-ready event. */
    fightstg_events_add_party_turn(def_party_turn_delay(fightstg_events.get_delay(0, 0)));
    return 1;
}

int def_multiplayer_battle_take_command(int *command, int *arg, int *arg2, int *team_tech) {
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active) return 0;
    if (command == NULL || arg == NULL || arg2 == NULL || team_tech == NULL) return 0;
    if (multiplayer_battle_turn_timeout_pending &&
        multiplayer_battle_turn_timeout_id == multiplayer_battle_turn_id &&
        multiplayer_battle_turn_owner_defender != multiplayer_role_defender) {
        multiplayer_battle_timeout_force_opponent_event();
        *command = -2; /* server timeout: advance without a simulated attack */
        *arg = *arg2 = *team_tech = 0;
        return 1;
    }
    if (multiplayer_battle_pending_command == 0 ||
        multiplayer_battle_turn_owner_defender == multiplayer_role_defender) return 0;
    *command = multiplayer_battle_pending_command - 1;
    *arg = multiplayer_battle_pending_command_arg;
    *arg2 = multiplayer_battle_pending_command_arg2;
    *team_tech = multiplayer_battle_pending_command_team_tech;
    multiplayer_battle_pending_command = 0;
    return 1;
}

int def_multiplayer_battle_result_ready(void) {
    if (!multiplayer_battle_engine_active) return 1;
    return multiplayer_role_defender ? multiplayer_battle_result_sent : multiplayer_battle_result_pending;
}

int def_multiplayer_battle_result_local(void) {
    if (multiplayer_battle_result_route_pending &&
        multiplayer_battle_result_route_authoritative_result_valid)
        return multiplayer_battle_result_route_authoritative_result;
    if (!multiplayer_battle_result_pending || multiplayer_role_defender) return 0;
    /* The local Raider's loss is result 2; its victory is result 1. */
    return multiplayer_battle_winner_defender ? 2 : 1;
}

int def_multiplayer_battle_waiting_for_authoritative_result(void) {
    if (!multiplayer_battle_engine_active || !multiplayer_battle_active || multiplayer_role_defender ||
        multiplayer_battle_result_pending) return 0;
    if (!multiplayer_battle_waiting_result_logged) {
        port_log("multiplayer: Raider waiting for Defender's authoritative battle result turn=%u",
                 multiplayer_battle_turn_id);
        multiplayer_battle_waiting_result_logged = 1;
    }
    return 1;
}

void def_multiplayer_battle_publish_result(int result) {
    char frame[192];
    uint32_t sequence;
    const char *winner;
    int first_result;
    if (!multiplayer_battle_engine_active || !multiplayer_role_defender || result == 0 ||
        multiplayer_battle_result_sent) return;
    first_result = !multiplayer_battle_result_pending;
    multiplayer_battle_winner_defender = result == 1;
    multiplayer_battle_result_pending = 1;
    winner = multiplayer_battle_winner_defender ? "defender" : "raider";
    if (first_result)
        port_log("multiplayer: battle result resolved winner=%s result=%d turn=%u",
                 winner, result, multiplayer_battle_turn_id);
    if (multiplayer_battle_turn_dirty) {
        multiplayer_battle_waiting_for_next_turn = 1;
        if (multiplayer_battle_turn_owner_defender != multiplayer_role_defender &&
            !multiplayer_battle_defender_override_commit) {
            multiplayer_battle_turn_dirty = 0;
            multiplayer_battle_waiting_commit = 1;
            port_log("multiplayer: deferring battle result until the Raider's action snapshot is applied turn=%u",
                     multiplayer_battle_turn_id);
            return;
        }
        if (!multiplayer_battle_commit_publish_started) {
            multiplayer_battle_hold_hp_display = 0;
            multiplayer_battle_hp_bar_sync_pending = 1;
            multiplayer_battle_commit_publish_started = 1;
        }
        if (!multiplayer_battle_send_commit()) return;
        multiplayer_battle_turn_dirty = 0;
        multiplayer_battle_commit_publish_started = 0;
        multiplayer_battle_defender_override_commit = 0;
    }
    if (multiplayer_battle_waiting_commit || multiplayer_battle_pending_commit ||
        multiplayer_battle_pending_commit_ack) return;
    if (multiplayer_battle_waiting_for_commit_ack) {
        if (!multiplayer_battle_peer_disconnected && !multiplayer_battle_commit_ack_received) return;
        multiplayer_battle_waiting_for_commit_ack = 0;
        multiplayer_battle_commit_ack_received = 0;
    }
    sequence = multiplayer_battle_next_send_sequence();
    if (dw3_mp_battle_result_frame(multiplayer_battle_id, sequence, winner,
                                   frame, sizeof(frame)) >= 0 && dw3_mp_transport_send(frame)) {
        multiplayer_battle_note_sent(sequence);
        multiplayer_battle_result_sent = 1;
        port_log("multiplayer: sent battle result winner=%s sequence=%u",
                 winner, sequence);
    }
}

void def_multiplayer_battle_apply_local_roster(void) {
    int slot;
    if (!multiplayer_battle_engine_active) return;
    for (slot = 0; slot < DW3_MP_BATTLE_PARTY_MAX; slot++) {
        FightstgMember *target = &fightstg_battle.state.members[1][slot];
        if ((uint32_t)slot < multiplayer_battle_remote_roster.count) {
            const Dw3MpBattleMember *source = &multiplayer_battle_remote_roster.members[slot];
            target->digimon = (s16)source->species;
            target->base_digimon = (s16)source->base_species;
            target->hp = (s16)source->hp;
            target->max_hp = (s16)source->max_hp;
            target->mp = (s16)source->mp;
            target->max_mp = (s16)source->max_mp;
            target->status = 0;
            target->turns = 0;
        } else {
            memset(target, 0, sizeof(*target));
        }
    }
#if defined(_WIN32)
    if (multiplayer_battle_engine_active && multiplayer_debug_kimeramon_active &&
        multiplayer_debug_kimeramon_battle_slot >= 0 &&
        multiplayer_battle_local_roster.count > (uint32_t)multiplayer_debug_kimeramon_battle_slot) {
        const Dw3MpBattleMember *source =
            &multiplayer_battle_local_roster.members[multiplayer_debug_kimeramon_battle_slot];
        FightstgMember *target =
            &fightstg_battle.state.members[0][multiplayer_debug_kimeramon_battle_slot];
        target->digimon = (s16)source->species;
        target->base_digimon = (s16)source->base_species;
        target->hp = target->max_hp = (s16)source->max_hp;
        target->mp = target->max_mp = (s16)source->max_mp;
        target->status = 0;
        target->turns = 0;
        target->power_up = 0;
        target->blasted = 0;
        target->boosted = 0;
        target->modifiers[0] = target->modifiers[1] = target->modifiers[2] = target->modifiers[3] = 0;
        target->item = -1;
        port_log("multiplayer debug: loaded Bk Kimeramon into player battle slot=%d; Digi-Lab partner record=%d",
                 multiplayer_debug_kimeramon_battle_slot + 1, multiplayer_debug_kimeramon_party_index + 1);
    }
#endif
#if defined(MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ENABLED)
    if (multiplayer_battle_engine_active && multiplayer_debug_bk_imperialdramon_pm_active &&
        multiplayer_debug_bk_imperialdramon_pm_battle_slot >= 0 &&
        multiplayer_battle_local_roster.count >
            (uint32_t)multiplayer_debug_bk_imperialdramon_pm_battle_slot) {
        const Dw3MpBattleMember *source = &multiplayer_battle_local_roster.members[
            multiplayer_debug_bk_imperialdramon_pm_battle_slot];
        FightstgMember *target = &fightstg_battle.state.members[0][
            multiplayer_debug_bk_imperialdramon_pm_battle_slot];
        target->digimon = (s16)source->species;
        target->base_digimon = (s16)source->base_species;
        target->hp = target->max_hp = (s16)source->max_hp;
        target->mp = target->max_mp = (s16)source->max_mp;
        target->status = 0;
        target->turns = 0;
        target->power_up = 0;
        target->blasted = 0;
        target->boosted = 0;
        target->modifiers[0] = target->modifiers[1] = target->modifiers[2] = target->modifiers[3] = 0;
        target->item = -1;
        port_log("multiplayer debug: loaded Bk Imperialdramon PM into player battle slot=%d; Digi-Lab partner record=%d",
                 multiplayer_debug_bk_imperialdramon_pm_battle_slot + 1,
                 multiplayer_debug_bk_imperialdramon_pm_party_index + 1);
    }
#endif
}

int def_multiplayer_battle_debug_player_stats(int side, int member, void *stats_out) {
#if defined(MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ENABLED)
    FightstgStats *out = (FightstgStats *)stats_out;
    const Dw3MpBattleMember *source;
    int i;
    if (!multiplayer_battle_engine_active || side != 0 || out == NULL) return 0;
#if defined(_WIN32)
    if (multiplayer_debug_kimeramon_active && multiplayer_debug_kimeramon_battle_slot >= 0 &&
        multiplayer_debug_kimeramon_battle_slot < (int)multiplayer_battle_local_roster.count &&
        member == multiplayer_debug_kimeramon_battle_slot) {
        source = &multiplayer_battle_local_roster.members[multiplayer_debug_kimeramon_battle_slot];
        out->level = (s16)source->level;
        for (i = 0; i < 5; i++) out->stats[i] = (s16)source->stats[i];
        for (i = 0; i < DW3_MP_BATTLE_RESIST_COUNT; i++) out->resists[i] = (s16)source->resists[i];
        out->resists[11] = 0x7FFF; /* Debug Bk Kimeramon is immune to instant-KO effects. */
        out->type = multiplayer_debug_kimeramon_player_record.type;
    } else
#endif
    if (multiplayer_debug_bk_imperialdramon_pm_active &&
        multiplayer_debug_bk_imperialdramon_pm_battle_slot >= 0 &&
        multiplayer_debug_bk_imperialdramon_pm_battle_slot <
            (int)multiplayer_battle_local_roster.count &&
        member == multiplayer_debug_bk_imperialdramon_pm_battle_slot) {
        source = &multiplayer_battle_local_roster.members[
            multiplayer_debug_bk_imperialdramon_pm_battle_slot];
        out->level = (s16)source->level;
        for (i = 0; i < 5; i++) out->stats[i] = (s16)source->stats[i];
        for (i = 0; i < DW3_MP_BATTLE_RESIST_COUNT; i++) out->resists[i] = (s16)source->resists[i];
        out->type = multiplayer_debug_bk_imperialdramon_pm_player_record.type;
    } else {
        return 0;
    }
    out->status = fightstg_battle.state.members[0][member].status;
    out->power_up = (u8)fightstg_battle.state.members[0][member].power_up;
    return 1;
#else
    (void)side;
    (void)member;
    (void)stats_out;
    return 0;
#endif
}

RecordsDigimon *def_multiplayer_battle_debug_digimon_record(s32 id) {
#if defined(MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ENABLED)
#if defined(_WIN32)
    if (multiplayer_battle_engine_active && multiplayer_debug_kimeramon_active && id == 237)
        return &multiplayer_debug_kimeramon_player_record;
#endif
    if (multiplayer_battle_engine_active && multiplayer_debug_bk_imperialdramon_pm_active && id == 381)
        return &multiplayer_debug_bk_imperialdramon_pm_player_record;
#else
    (void)id;
#endif
    return NULL;
}

void *def_multiplayer_battle_enemy_record(int id) {
    static FightstgEnemyRecord custom[DW3_MP_BATTLE_PARTY_MAX];
    FightstgEnemyRecord *records;
    RecordsDigimon *form;
    const Dw3MpBattleMember *member = NULL;
    RecordsDigimon *initial_form;
    RecordsDigimon *base_form;
    int slot = -1, i, has_native, source_id, debug_kimeramon, debug_imperialdramon_pm;
    if (!multiplayer_battle_engine_active || !multiplayer_battle_remote_roster_received || id <= 0) return NULL;

    /* During a form change the runtime enemy ID no longer equals the species
     * captured in the initial roster. Match the active FIGHTSTG member slot
     * first, then fall back to the roster's original species. */
    i = fightstg_battle.state.current[1];
    if (i >= 0 && i < (int)multiplayer_battle_remote_roster.count) {
        const FightstgMember *runtime = &fightstg_battle.state.members[1][i];
        if (runtime->digimon == id || runtime->base_digimon == id) slot = i;
    }
    for (i = 0; slot < 0 && i < (int)multiplayer_battle_remote_roster.count; i++) {
        const FightstgMember *runtime = &fightstg_battle.state.members[1][i];
        if (runtime->digimon == id || runtime->base_digimon == id) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        for (i = 0; i < (int)multiplayer_battle_remote_roster.count; i++) {
            if (multiplayer_battle_remote_roster.members[i].species == id) {
                slot = i;
                break;
            }
        }
    }
    if (slot < 0) {
        /* An unrecognized runtime form still belongs to the currently active
         * remote member. Keep a valid battle record and its synchronized stats. */
        i = fightstg_battle.state.current[1];
        if (i >= 0 && i < (int)multiplayer_battle_remote_roster.count) slot = i;
    }
    if (slot < 0 || slot >= DW3_MP_BATTLE_PARTY_MAX) return NULL;

    member = &multiplayer_battle_remote_roster.members[slot];
    initial_form = records_get_digimon_func(member->species);
    base_form = records_get_digimon_func(member->base_species);
    records = (FightstgEnemyRecord *)cdload_module.files.get_file(0x1CF);
    if (records == NULL) return NULL;
    form = records_get_digimon_func(id);
    for (i = 0; records[i].id != 0 && records[i].id != id; i++) { }
    has_native = records[i].id == id;
    debug_kimeramon = member->species == 237 && member->base_species == 237 &&
        member->techniques[DW3_MP_BATTLE_TECHNIQUE_COUNT - 1] ==
            MULTIPLAYER_DEBUG_KIMERAMON_ROSTER_MARKER;
    debug_imperialdramon_pm = member->species == 381 && member->base_species == 381 &&
        member->techniques[DW3_MP_BATTLE_TECHNIQUE_COUNT - 1] ==
            MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ROSTER_MARKER;
    source_id = (debug_kimeramon || debug_imperialdramon_pm || !has_native) ? 382 : id;
    for (i = 0; records[i].id != 0 && records[i].id != source_id; i++) { }
    if (records[i].id == 0) return NULL;

    custom[slot] = records[i];
    custom[slot].id = (s16)id;
    custom[slot].item = 0;
    if (debug_kimeramon) {
        /* Keep Armageddemon's debug battle data, but retain Kimeramon's native
         * name record on peers that have no player-side record for species 237. */
        for (i = 0; records[i].id != 0 && records[i].id != 237; i++) { }
        if (records[i].id == 237) custom[slot].name = records[i].name;
    } else if (debug_imperialdramon_pm) {
        RecordsDigimon *pm_form = records_get_digimon_func(381);
        if (pm_form != NULL) {
            custom[slot].name = pm_form->name_id;
            custom[slot].type = pm_form->type;
        }
    } else if (form != NULL && source_id != id) {
        custom[slot].name = form->name_id;
        custom[slot].type = form->type;
    }
    for (i = 0; i < 5; i++) {
        int value = member->stats[i];
        if (initial_form != NULL && member->species != member->base_species)
            value -= initial_form->stats[i];
        if (form != NULL && base_form != NULL && id != member->base_species)
            value += form->stats[i];
        custom[slot].stats[i] = (s16)value;
    }
    for (i = 0; i < DW3_MP_BATTLE_RESIST_COUNT; i++) {
        int value = member->resists[i];
        if (initial_form != NULL && member->species != member->base_species)
            value -= initial_form->resists[i];
        if (form != NULL && base_form != NULL && id != member->base_species)
            value += form->resists[i];
        custom[slot].resists[i] = (s16)value;
    }
    return &custom[slot];
}

int def_multiplayer_battle_debug_is_party_member(int member) {
#if defined(MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ENABLED)
    return multiplayer_battle_engine_active &&
#if defined(_WIN32)
        ((multiplayer_debug_kimeramon_active && multiplayer_debug_kimeramon_battle_slot >= 0 &&
          member == multiplayer_debug_kimeramon_battle_slot) ||
         (multiplayer_debug_bk_imperialdramon_pm_active &&
          multiplayer_debug_bk_imperialdramon_pm_battle_slot >= 0 &&
          member == multiplayer_debug_bk_imperialdramon_pm_battle_slot));
#else
        (multiplayer_debug_bk_imperialdramon_pm_active &&
         multiplayer_debug_bk_imperialdramon_pm_battle_slot >= 0 &&
         member == multiplayer_debug_bk_imperialdramon_pm_battle_slot);
#endif
#else
    (void)member;
    return 0;
#endif
}

int def_multiplayer_battle_remote_equipment(int member, int slot) {
    if (!multiplayer_battle_engine_active || !multiplayer_battle_remote_roster_received || member < 0 ||
        member >= (int)multiplayer_battle_remote_roster.count ||
        slot < 0 || slot >= DW3_MP_BATTLE_EQUIPMENT_COUNT) return 0;
    return multiplayer_battle_remote_roster.members[member].equipment[slot];
}

int def_multiplayer_battle_debug_technique(int member, int *technique) {
#if defined(MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ENABLED)
    const Dw3MpBattleMember *source;
    if (!def_multiplayer_battle_debug_is_party_member(member) || technique == NULL ||
        member < 0 || member >= (int)multiplayer_battle_local_roster.count) return 0;
    source = &multiplayer_battle_local_roster.members[member];
    if (source->techniques[0] <= 0 || source->techniques[0] >= 0x200) return 0;
    *technique = source->techniques[0];
    return 1;
#else
    (void)member;
    (void)technique;
    return 0;
#endif
}

/* Identify a PvP-only debug partner from either exchanged battle roster.
 * `side` is 0 for this client's roster and 1 for its peer's roster. */
static int multiplayer_battle_debug_member_kind(int side, int member) {
    const Dw3MpBattleRoster *roster;
    const Dw3MpBattleMember *source;
    if (!multiplayer_battle_engine_active || member < 0) return 0;
    if (side == 0) {
        roster = &multiplayer_battle_local_roster;
        if (member >= (int)roster->count) return 0;
    } else {
        if (!multiplayer_battle_remote_roster_received) return 0;
        roster = &multiplayer_battle_remote_roster;
        if (member >= (int)roster->count) return 0;
    }
    source = &roster->members[member];
    if (source->species == 237 && source->base_species == 237 &&
        source->techniques[DW3_MP_BATTLE_TECHNIQUE_COUNT - 1] ==
            MULTIPLAYER_DEBUG_KIMERAMON_ROSTER_MARKER) return 1;
    if (source->species == 381 && source->base_species == 381 &&
        source->techniques[DW3_MP_BATTLE_TECHNIQUE_COUNT - 1] ==
            MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ROSTER_MARKER) return 2;
    return 0;
}

int def_multiplayer_battle_debug_kimeramon_member(int side, int member) {
    return multiplayer_battle_debug_member_kind(side, member) == 1;
}

int def_multiplayer_battle_debug_bk_imperialdramon_pm_member(int side, int member) {
    return multiplayer_battle_debug_member_kind(side, member) == 2;
}

int def_multiplayer_battle_debug_beam_technique(int side, int member, int *technique) {
    const Dw3MpBattleRoster *roster;
    const Dw3MpBattleMember *source;
    int kind = multiplayer_battle_debug_member_kind(side, member);
    if (technique == NULL || kind == 0) return 0;
    roster = side == 0 ? &multiplayer_battle_local_roster : &multiplayer_battle_remote_roster;
    source = &roster->members[member];
    if (kind == 2) {
        *technique = 0x66; /* Chaos Blade replaces Omega Blade only for this PvP partner. */
        return 1;
    }
    if (source->techniques[0] <= 0 || source->techniques[0] >= 0x200) return 0;
    *technique = source->techniques[0];
    return 1;
}

int def_multiplayer_battle_debug_black_model(int model_slot, int species) {
#if defined(PC_PORT)
    int roster_slot;
    (void)species;
    if (!multiplayer_battle_engine_active || model_slot < 0) return 0;
    roster_slot = model_slot < 0x10 ? model_slot : model_slot - 0x10;
    if (roster_slot < 0 || roster_slot >= DW3_MP_BATTLE_PARTY_MAX) return 0;
    if (model_slot < 0x10) {
#if defined(_WIN32)
        if (roster_slot >= (int)multiplayer_battle_local_roster.count)
            return 0;
        return multiplayer_battle_debug_member_kind(0, roster_slot) != 0;
#elif defined(__ANDROID__)
        return def_multiplayer_battle_debug_bk_imperialdramon_pm_member(0, roster_slot);
#else
        return 0;
#endif
    } else {
        return multiplayer_battle_debug_member_kind(1, roster_slot) != 0;
    }
#else
    (void)model_slot;
    (void)species;
    return 0;
#endif
}

int def_multiplayer_battle_debug_kimeramon_model(int model_slot, int species) {
#if defined(PC_PORT)
    int roster_slot;
    (void)species;
    if (!def_multiplayer_battle_debug_black_model(model_slot, species) || model_slot < 0) return 0;
    roster_slot = model_slot < 0x10 ? model_slot : model_slot - 0x10;
    return multiplayer_battle_debug_member_kind(model_slot < 0x10 ? 0 : 1, roster_slot) == 1;
#else
    (void)model_slot;
    (void)species;
    return 0;
#endif
}

int def_multiplayer_battle_debug_kimeramon_camera_model(int model_slot, int species) {
#if defined(_WIN32)
    if (model_slot >= 0 && model_slot < 0x10 &&
        def_multiplayer_battle_debug_kimeramon_model(model_slot, species) &&
        multiplayer_debug_kimeramon_camera_species > 0)
        return multiplayer_debug_kimeramon_camera_species;
#else
    (void)model_slot;
    (void)species;
#endif
    return 0;
}

int def_multiplayer_battle_debug_camera_model(int model_slot, int species) {
#if defined(MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ENABLED)
    if (def_multiplayer_battle_debug_bk_imperialdramon_pm_member(0, model_slot))
        return multiplayer_debug_bk_imperialdramon_pm_camera_species;
#endif
#if defined(_WIN32)
    return def_multiplayer_battle_debug_kimeramon_camera_model(model_slot, species);
#else
    (void)model_slot;
    (void)species;
    return 0;
#endif
}

const unsigned char *def_multiplayer_battle_debug_name(int file, int index) {
#if defined(PC_PORT)
    static const unsigned char name[] = {
        0x0F, 0x32, 0x01, 0x01, 0x18, 0x30, 0x34, 0x2C, 0x39, 0x28, 0x34, 0x36, 0x35, 0x00
    };
    static const unsigned char bk_imperialdramon_pm_name[] = {
        0x0F, 0x32, 0x01, 0x01, 0x16, 0x34, 0x37, 0x2C, 0x39, 0x30, 0x28, 0x33,
        0x2B, 0x39, 0x28, 0x34, 0x36, 0x35, 0x01, 0x01, 0x1D, 0x1A, 0x00
    };
    int name_id = -1;
    int i;
    if (!multiplayer_battle_engine_active) return NULL;
    if (file == 0xA2 || file == 0x9B) {
        static const unsigned char kimera_beam[] = {
            0x18, 0x30, 0x34, 0x2C, 0x39, 0x28, 0x01, 0x01,
            0x0F, 0x2C, 0x28, 0x34, 0x00
        };
        static const unsigned char kimera_beam_description[] = {
            0x0F, 0x2C, 0x28, 0x34, 0x01, 0x01, 0x28, 0x3C,
            0x3C, 0x28, 0x2A, 0x32, 0x00
        };
        static const unsigned char chaos_blade[] = {
            0x10, 0x2F, 0x28, 0x36, 0x3A, 0x01, 0x01, 0x0F,
            0x33, 0x28, 0x2B, 0x2C, 0x00
        };
        int side;
        int member;
        /* Resolve the new move first so its label remains Chaos Blade if both
         * debug partners happen to use the same underlying technique ID. */
        for (side = 0; side < 2; side++) {
            const Dw3MpBattleRoster *roster = side == 0 ? &multiplayer_battle_local_roster :
                &multiplayer_battle_remote_roster;
            if (side == 1 && !multiplayer_battle_remote_roster_received) continue;
            for (member = 0; member < (int)roster->count; member++) {
                int beam;
                if (def_multiplayer_battle_debug_beam_technique(side, member, &beam) && beam == index &&
                    def_multiplayer_battle_debug_bk_imperialdramon_pm_member(side, member))
                    return file == 0xA2 ? chaos_blade : NULL;
            }
        }
        for (side = 0; side < 2; side++) {
            const Dw3MpBattleRoster *roster = side == 0 ? &multiplayer_battle_local_roster :
                &multiplayer_battle_remote_roster;
            if (side == 1 && !multiplayer_battle_remote_roster_received) continue;
            for (member = 0; member < (int)roster->count; member++) {
                int beam;
                if (def_multiplayer_battle_debug_beam_technique(side, member, &beam) && beam == index)
                    return file == 0xA2 ? kimera_beam : kimera_beam_description;
            }
        }
        return NULL;
    }
    if (file != 0x4E) return NULL;
#if defined(_WIN32)
    if (multiplayer_debug_kimeramon_active) name_id = multiplayer_debug_kimeramon_name_id;
#endif
#if defined(MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ENABLED)
    if (multiplayer_debug_bk_imperialdramon_pm_active && index ==
        multiplayer_debug_bk_imperialdramon_pm_name_id)
        return bk_imperialdramon_pm_name;
#endif
    if (multiplayer_battle_remote_roster_received) {
        RecordsDigimon *pm_form = records_get_digimon_func(381);
        if (pm_form != NULL && index == pm_form->name_id) {
            for (i = 0; i < (int)multiplayer_battle_remote_roster.count; i++) {
                if (def_multiplayer_battle_debug_bk_imperialdramon_pm_member(1, i))
                    return bk_imperialdramon_pm_name;
            }
        }
    }
    if (name_id < 0 && multiplayer_battle_remote_roster_received) {
        int has_debug_kimeramon = 0;
        FightstgEnemyRecord *records = (FightstgEnemyRecord *)cdload_module.files.get_file(0x1CF);
        for (i = 0; i < (int)multiplayer_battle_remote_roster.count; i++) {
            const Dw3MpBattleMember *member = &multiplayer_battle_remote_roster.members[i];
            if (member->species == 237 && member->base_species == 237 &&
                member->techniques[DW3_MP_BATTLE_TECHNIQUE_COUNT - 1] ==
                    MULTIPLAYER_DEBUG_KIMERAMON_ROSTER_MARKER) {
                has_debug_kimeramon = 1;
                break;
            }
        }
        if (has_debug_kimeramon && records != NULL) {
            for (i = 0; records[i].id != 0 && records[i].id != 237; i++) { }
            if (records[i].id == 237) name_id = records[i].name;
        }
    }
    if (index == name_id) return name;
#else
    (void)file;
    (void)index;
#endif
    return NULL;
}

/* WFIGHTMN calls this once per frame. A nonzero return freezes its event queue while a peer may reconnect. */
int def_multiplayer_battle_frame(void) {
    Uint64 now_ms = SDL_GetTicks();
    if (!multiplayer_battle_engine_active) return 0;
    /* Select the existing AI Raider track before WFIGHTMN loads the battle bank. */
    records_state.music = RAIDER_BATTLE_MUSIC;
    multiplayer_boot();
    multiplayer_poll();
    /* A committed final result is enough to end PvP. If the peer closes its field
     * session after returning to the map, do not freeze the result event queue for
     * the 60-second reconnect grace; the Raider otherwise sits in battle until
     * timeout despite already having the Defender's authoritative winner. */
    if (multiplayer_battle_terminal_result_ready() && multiplayer_battle_suspended) {
        multiplayer_battle_suspended = 0;
        multiplayer_battle_disconnect_deferred = 0;
        multiplayer_battle_grace_deadline_ms = 0;
        port_log("multiplayer: continuing authoritative final result after peer disconnect");
    }
    multiplayer_battle_wait_notice_update();
    multiplayer_battle_turn_timer_notice_update();

    now_ms = SDL_GetTicks();
    if (multiplayer_battle_waiting_peer_ko_mask != 0 &&
        multiplayer_battle_peer_ko_deadline_ms != 0 &&
        now_ms >= multiplayer_battle_peer_ko_deadline_ms) {
        multiplayer_battle_suspended = 0;
        multiplayer_battle_disconnect_deferred = 0;
        multiplayer_battle_disconnect_expired = 1;
        multiplayer_battle_abort_pending = 1;
        multiplayer_battle_input_lock(1);
        port_log("multiplayer: peer KO presentation ACK did not arrive within 60 seconds; aborting battle and restoring role maps");
        return 0;
    }
    if (multiplayer_battle_peer_disconnected) {
        multiplayer_battle_waiting_peer_ko_mask = 0;
        multiplayer_battle_peer_ko_deadline_ms = 0;
        multiplayer_battle_outgoing_ko_event_mask = 0;
        multiplayer_battle_outgoing_ko_ack_ready_mask = 0;
        multiplayer_battle_outgoing_ko_ack_retry_ms = 0;
    } else if (multiplayer_battle_outgoing_ko_ack_ready_mask != 0 &&
               (multiplayer_battle_outgoing_ko_ack_retry_ms == 0 ||
                now_ms >= multiplayer_battle_outgoing_ko_ack_retry_ms)) {
        int member;
        for (member = 0; member < DW3_MP_BATTLE_PARTY_MAX; member++) {
            int bit = 1 << member;
            if ((multiplayer_battle_outgoing_ko_ack_ready_mask & bit) == 0) continue;
            if (multiplayer_battle_send_ko_ack(multiplayer_battle_outgoing_ko_turn_id, member)) {
                multiplayer_battle_outgoing_ko_event_mask &= ~bit;
                multiplayer_battle_outgoing_ko_ack_ready_mask &= ~bit;
                multiplayer_battle_outgoing_ko_ack_sent_mask |= bit;
            }
        }
        multiplayer_battle_outgoing_ko_ack_retry_ms =
            multiplayer_battle_outgoing_ko_ack_ready_mask != 0 ? now_ms + 1000 : 0;
    }
    if (multiplayer_battle_commit_transfer_deadline_ms != 0 &&
        now_ms >= multiplayer_battle_commit_transfer_deadline_ms &&
        ((multiplayer_battle_turn_dirty &&
          (multiplayer_battle_turn_owner_defender == multiplayer_role_defender ||
           (multiplayer_role_defender && multiplayer_battle_defender_override_commit))) ||
         multiplayer_battle_waiting_for_commit_ack || multiplayer_battle_pending_commit_ack)) {
        multiplayer_battle_suspended = 0;
        multiplayer_battle_disconnect_deferred = 0;
        multiplayer_battle_disconnect_expired = 1;
        multiplayer_battle_abort_pending = 1;
        multiplayer_battle_input_lock(1);
        port_log("multiplayer: runtime commit/ACK did not complete within 60 seconds; aborting battle and restoring role maps");
        return 0;
    }
    if (multiplayer_battle_turn_dirty &&
        (multiplayer_battle_turn_owner_defender == multiplayer_role_defender ||
         (multiplayer_role_defender && multiplayer_battle_defender_override_commit)) &&
        multiplayer_battle_commit_transfer_deadline_ms != 0 &&
        multiplayer_battle_commit_retry_ms != 0 && now_ms >= multiplayer_battle_commit_retry_ms &&
        multiplayer_battle_send_commit()) {
        multiplayer_battle_turn_dirty = 0;
        multiplayer_battle_waiting_for_next_turn = 1;
        multiplayer_battle_defender_override_commit = 0;
    }
    if (multiplayer_battle_waiting_for_commit_ack &&
        !multiplayer_battle_commit_ack_received && multiplayer_battle_commit_retry_ms != 0 &&
        now_ms >= multiplayer_battle_commit_retry_ms)
        (void)multiplayer_battle_send_commit();

    /* Receiver ACKs follow committed HUD state. Auto Recover is the narrow
     * exception: its exact passive event has already finished on this peer before
     * the snapshot is applied, so it must not deadlock on a missing HUD callback.
     * Its bar still receives the ordinary interpolation update. */
    if (multiplayer_battle_pending_commit_ack)
        multiplayer_battle_validate_ko_ack_barrier();
    if (multiplayer_battle_pending_commit_ack && !multiplayer_battle_commit_hp_bar_applied &&
        !multiplayer_battle_passive_commit_animation_complete()) {
        if (multiplayer_battle_commit_hp_bar_deadline_ms == 0) {
            multiplayer_battle_commit_hp_bar_deadline_ms = now_ms + 5000;
            port_log("multiplayer: waiting for authoritative HUD HP bars before commit ACK turn=%u commitId=%u",
                     multiplayer_battle_pending_commit_ack_turn_id,
                     multiplayer_battle_pending_commit_ack_id);
        } else if (now_ms >= multiplayer_battle_commit_hp_bar_deadline_ms) {
            if (multiplayer_battle_commit_transfer_deadline_ms == 0) {
                multiplayer_battle_commit_transfer_deadline_ms = now_ms + 60000;
                port_log("multiplayer: started 60-second commit delivery deadline while recovering stalled HUD turn=%u",
                         multiplayer_battle_pending_commit_ack_turn_id);
            }
            multiplayer_battle_hp_bar_force_snap_pending = 1;
            multiplayer_battle_hp_bar_sync_pending = 1;
            multiplayer_battle_commit_hp_bar_deadline_ms = now_ms + 5000;
            if (multiplayer_battle_hp_bar_callback_count == 0) {
                port_log("multiplayer: HUD callback has not run for pending commitId=%u; requesting exact bar snap before commit ACK turn=%u",
                         multiplayer_battle_pending_commit_ack_id,
                         multiplayer_battle_pending_commit_ack_turn_id);
            } else {
                port_log("multiplayer: HUD bars still differ for commitId=%u lastCallbackCommitId=%u confirmedMask=0x%X actual(member,hp,moving) screen0=%d,%d,%d screen1=%d,%d,%d expected(member,hp) screen0=%d,%d screen1=%d,%d; requesting exact bar snap",
                         multiplayer_battle_pending_commit_ack_id,
                         multiplayer_battle_hp_bar_confirmed_commit_id,
                         multiplayer_battle_hp_bar_confirmed_mask,
                         multiplayer_battle_hp_bar_actual_member[0], multiplayer_battle_hp_bar_actual_hp[0],
                         multiplayer_battle_hp_bar_actual_moving[0], multiplayer_battle_hp_bar_actual_member[1],
                         multiplayer_battle_hp_bar_actual_hp[1], multiplayer_battle_hp_bar_actual_moving[1],
                         multiplayer_battle_last_applied_commit.current[multiplayer_role_defender ? 0 : 1],
                         multiplayer_battle_last_applied_commit.remaining_hp[multiplayer_role_defender ? 0 : 1],
                         multiplayer_battle_last_applied_commit.current[multiplayer_role_defender ? 1 : 0],
                         multiplayer_battle_last_applied_commit.remaining_hp[multiplayer_role_defender ? 1 : 0]);
            }
        }
    }
    if (multiplayer_battle_pending_commit_ack && multiplayer_battle_pending_ko_message_mask == 0 &&
        (multiplayer_battle_commit_hp_bar_applied ||
         multiplayer_battle_passive_commit_animation_complete())) {
        if (multiplayer_battle_commit_transfer_deadline_ms == 0) {
            multiplayer_battle_commit_transfer_deadline_ms = now_ms + 60000;
            port_log("multiplayer: started 60-second commit ACK delivery deadline turn=%u",
                     multiplayer_battle_pending_commit_ack_turn_id);
        }
        if (now_ms >= multiplayer_battle_commit_transfer_deadline_ms) {
            multiplayer_battle_suspended = 0;
            multiplayer_battle_disconnect_deferred = 0;
            multiplayer_battle_disconnect_expired = 1;
            multiplayer_battle_abort_pending = 1;
            multiplayer_battle_input_lock(1);
            port_log("multiplayer: commit ACK could not be queued within 60 seconds; aborting battle and restoring role maps");
            return 0;
        }
        if (multiplayer_battle_commit_retry_ms == 0 || now_ms >= multiplayer_battle_commit_retry_ms) {
            multiplayer_battle_commit_retry_ms = now_ms + 1000;
            if (multiplayer_battle_send_commit_ack(multiplayer_battle_pending_commit_ack_id,
                                                   multiplayer_battle_pending_commit_ack_turn_id)) {
                port_log("multiplayer: sent commit ACK turn=%u commitId=%u",
                         multiplayer_battle_pending_commit_ack_turn_id,
                         multiplayer_battle_pending_commit_ack_id);
                multiplayer_battle_pending_commit_ack = 0;
                multiplayer_battle_pending_commit_ack_turn_id = 0;
                multiplayer_battle_pending_commit_ack_id = 0;
                multiplayer_battle_commit_hp_bar_applied = 0;
                multiplayer_battle_commit_hp_bar_deadline_ms = 0;
                multiplayer_battle_commit_transfer_deadline_ms = 0;
                multiplayer_battle_commit_retry_ms = 0;
            }
        }
    }
    if (multiplayer_battle_pending_outgoing_turn)
        (void)multiplayer_battle_send_turn(multiplayer_battle_outgoing_turn_defender,
                                           multiplayer_battle_outgoing_turn_member,
                                           multiplayer_battle_outgoing_turn_id);
    if (multiplayer_role_defender && multiplayer_battle_result_pending && !multiplayer_battle_result_sent)
        def_multiplayer_battle_publish_result(multiplayer_battle_winner_defender ? 1 : 2);
    if (multiplayer_battle_disconnect_deferred &&
        ((!multiplayer_battle_pending_commit && !multiplayer_battle_pending_commit_ack) ||
         SDL_GetTicks() >= multiplayer_battle_grace_deadline_ms)) {
        multiplayer_battle_disconnect_deferred = 0;
        multiplayer_battle_suspended = 1;
        multiplayer_forget_field_proxy_after_battle_disconnect();
        multiplayer_battle_input_lock(1);
        port_log("multiplayer: pausing after received commit boundary and ACK attempt grace_deadline_reached=%d",
                 SDL_GetTicks() >= multiplayer_battle_grace_deadline_ms);
    }
    if (!multiplayer_battle_active) return 0;
    if (multiplayer_battle_peer_disconnected && !multiplayer_battle_suspended &&
        now_ms >= multiplayer_battle_grace_deadline_ms) {
        multiplayer_battle_suspended = 1;
        multiplayer_battle_input_lock(1);
        port_log("multiplayer: disconnect grace expired after continuing timed turns; ending battle without a winner");
    }
    if (!multiplayer_battle_suspended) return 0;
    now_ms = SDL_GetTicks();
    if (now_ms < multiplayer_battle_grace_deadline_ms) return 1;
    multiplayer_battle_suspended = 0;
    multiplayer_battle_disconnect_expired = 1;
    multiplayer_battle_abort_pending = 1;
    if (!multiplayer_role_defender)
        multiplayer_raider_request_origin_return("battle peer reconnect grace expired");
    port_log("multiplayer: battle peer reconnect grace expired; aborting without a winner");
    return 0;
}

int def_multiplayer_battle_abort_event_needed(void) {
    if (!multiplayer_battle_engine_active || !multiplayer_battle_abort_pending ||
        multiplayer_battle_abort_event_queued) return 0;
    multiplayer_battle_abort_event_queued = 1;
    return 1;
}

int def_multiplayer_battle_disconnect_expired(void) {
    return multiplayer_battle_disconnect_expired;
}

s32 def_multiplayer_battle_timeout_map(void) {
    if (!multiplayer_battle_disconnect_expired || !multiplayer_role_defender)
        return RAIDER_MAP_UNUSED;
    return multiplayer_battle_contact_map;
}

int def_multiplayer_battle_is_pvp(void) {
    return multiplayer_battle_engine_active || multiplayer_battle_result_route_pending;
}

int def_multiplayer_battle_random_range(int kind, int side, int member, int technique,
                                        int context, int range) {
    uint32_t value;
    int side_index = side != 0;
    int target_index = 1 - side_index;
    int target_member;
    int defender_actor;
    const FightstgMember *actor;
    const FightstgMember *target;

    if (!multiplayer_battle_engine_active || !multiplayer_battle_active || range <= 0 ||
        member < 0 || member >= DW3_MP_BATTLE_PARTY_MAX) return -1;
    target_member = fightstg_battle.state.current[target_index];
    if (target_member < 0 || target_member >= DW3_MP_BATTLE_PARTY_MAX) return -1;
    actor = &fightstg_battle.state.members[side_index][member];
    target = &fightstg_battle.state.members[target_index][target_member];
    defender_actor = side_index ? !multiplayer_role_defender : multiplayer_role_defender;

    value = multiplayer_battle_id ^ (multiplayer_battle_turn_id * 0x9E3779B9u);
    value ^= (uint32_t)(kind + 1) * 0x85EBCA6Bu;
    value ^= (uint32_t)(defender_actor ? 1 : 2) * 0xC2B2AE35u;
    value ^= (uint32_t)(member + 1) * 0x27D4EB2Fu;
    value ^= (uint32_t)(target_member + 1) * 0x165667B1u;
    value ^= (uint32_t)(actor->digimon & 0xFFFF) << 16;
    value ^= (uint32_t)(target->digimon & 0xFFFF);
    value ^= (uint32_t)technique * 0x7FEB352Du;
    value ^= (uint32_t)context * 0x846CA68Bu;
    value ^= value >> 16;
    value *= 0x7FEB352Du;
    value ^= value >> 15;
    value *= 0x846CA68Bu;
    value ^= value >> 16;
    return (int)(value % (uint32_t)range);
}

int def_multiplayer_battle_local_is_raider(void) {
    if (multiplayer_battle_result_route_pending)
        return !multiplayer_battle_result_route_defender;
    return multiplayer_battle_engine_active && !multiplayer_role_defender;
}

int def_multiplayer_battle_contact_map(void) {
    if (multiplayer_battle_result_route_pending) {
        return multiplayer_battle_result_route_defender
            ? multiplayer_battle_result_route_map : RAIDER_MAP_UNUSED;
    }
    if (!multiplayer_battle_engine_active || !multiplayer_role_defender)
        return RAIDER_MAP_UNUSED;
    return multiplayer_battle_contact_map;
}

int def_multiplayer_battle_return_raider_to_origin(void) {
    int local_is_raider = multiplayer_battle_result_route_pending
        ? !multiplayer_battle_result_route_defender
        : multiplayer_battle_engine_active && !multiplayer_role_defender;
    if (!local_is_raider) return 0;
    if (!multiplayer_raider_origin_valid || multiplayer_raider_origin_map < 0) {
        port_log("multiplayer: cannot restore saved Raider origin; origin has not been captured");
        return 0;
    }

    /* The battle overlay can leave field_map pointing at the Defender's last visited map. Make the
     * result transition itself target the Raider's saved origin, and pass FIELDSTG its saved position. */
    multiplayer_raider_request_origin_return("multiplayer battle ended without a Defender victory");
    if (multiplayer_battle_result_route_authoritative_result_valid || multiplayer_battle_result_pending) {
        multiplayer_raider_return_as_defender = 1;
        port_log("multiplayer: completed PvP result will return Raider to Defender role");
    }
    gamestate_data.field_map = multiplayer_raider_origin_map;
    gamestate_data.player_pos.x = multiplayer_raider_origin_x << 8;
    gamestate_data.player_pos.y = multiplayer_raider_origin_y << 8;
    gamestate_data.player_dir = multiplayer_raider_origin_direction;
    port_log("multiplayer: battle result will load Raider origin map=0x%X at %d,%d dir=%d",
             multiplayer_raider_origin_map, multiplayer_raider_origin_x,
             multiplayer_raider_origin_y, multiplayer_raider_origin_direction);
    return multiplayer_raider_origin_return_pending;
}

void def_multiplayer_battle_finish(void) {
    char frame[192];
    const char *role = multiplayer_battle_result_route_pending
        ? (multiplayer_battle_result_route_defender ? "defender" : "raider")
        : (multiplayer_role_defender ? "defender" : "raider");
    int should_close = multiplayer_battle_abort_pending;
    int send_abort = multiplayer_battle_disconnect_expired && multiplayer_started && multiplayer_battle_id != 0;
    if (!multiplayer_battle_engine_active && !multiplayer_battle_result_route_pending) return;
    multiplayer_battle_input_lock(0);
    if (multiplayer_battle_wait_notice != NULL) {
        raider_notice_stop(&multiplayer_battle_wait_notice);
    }
    if (multiplayer_battle_turn_timer_notice != NULL) {
        raider_notice_stop(&multiplayer_battle_turn_timer_notice);
    }
    multiplayer_battle_wait_notice_state = -1;
    multiplayer_battle_turn_timer_active = 0;
    multiplayer_battle_turn_timer_last_displayed = -1;
    if (multiplayer_battle_peer_disconnected) {
        multiplayer_field_peer_disconnect_cleanup_pending = 1;
        multiplayer_forget_field_proxy_after_battle_disconnect();
        port_log("multiplayer: peer disconnect cleanup deferred until FIELDSTG resumes after battle");
    }
    if (send_abort) {
        uint32_t sequence = multiplayer_battle_sequence + 1;
        if (sequence == 0) sequence = 1;
        if (dw3_mp_battle_abort_frame(multiplayer_battle_id, sequence, role, 1, frame, sizeof(frame)) >= 0)
            (void)dw3_mp_transport_send(frame);
    }
    multiplayer_battle_engine_active = 0;
    multiplayer_battle_active = 0;
    multiplayer_battle_setup = 0;
    multiplayer_battle_suspended = 0;
    multiplayer_battle_peer_disconnected = 0;
    multiplayer_battle_abort_pending = 0;
    multiplayer_battle_disconnect_expired = 0;
    multiplayer_battle_abort_event_queued = 0;
    multiplayer_battle_grace_deadline_ms = 0;
    multiplayer_battle_commit_transfer_deadline_ms = 0;
    multiplayer_battle_commit_retry_ms = 0;
    multiplayer_battle_commit_queue_failure_logged = 0;
    multiplayer_battle_commit_id_counter = 0;
    multiplayer_battle_waiting_commit_id = 0;
    multiplayer_battle_pending_commit_ack_id = 0;
    multiplayer_battle_ko_completed_turn_id = 0;
    multiplayer_battle_ko_completed_member_mask = 0;
    multiplayer_battle_ko_enqueue_wait_mask = 0;
    multiplayer_battle_pending_ko_message_mask = 0;
    multiplayer_battle_dual_ko_order_logged = 0;
    multiplayer_battle_turn_dirty = 0;
    multiplayer_battle_hold_hp_display = 0;
    multiplayer_battle_hp_bar_sync_pending = 0;
    multiplayer_battle_hp_bar_force_snap_pending = 0;
    multiplayer_battle_commit_publish_started = 0;
    multiplayer_battle_commit_hp_bar_applied = 0;
    multiplayer_battle_commit_hp_bar_deadline_ms = 0;
    multiplayer_battle_defender_override_commit = 0;
    multiplayer_battle_passive_waiting_commit = 0;
    memset(multiplayer_battle_passive_completed, 0, sizeof(multiplayer_battle_passive_completed));
    multiplayer_battle_outgoing_passive_type = 0;
    multiplayer_battle_outgoing_passive_role = 0;
    multiplayer_battle_outgoing_passive_member = 0;
    multiplayer_battle_outgoing_passive_context = 0;
    multiplayer_battle_outgoing_passive_serial = 0;
    multiplayer_battle_outgoing_passive_amount = 0;
    multiplayer_battle_pending_turn = 0;
    multiplayer_battle_pending_command = 0;
    multiplayer_battle_local_forced_switch_open = 0;
    multiplayer_battle_forced_switch_sent = 0;
    multiplayer_battle_waiting_for_forced_switch = 0;
    multiplayer_battle_pending_forced_switch = 0;
    multiplayer_battle_pending_forced_switch_from = 0;
    multiplayer_battle_pending_forced_switch_member = 0;
    multiplayer_battle_pending_forced_switch_species = 0;
    multiplayer_battle_waiting_for_forced_switch_commit = 0;
    multiplayer_battle_pending_commit = 0;
    multiplayer_battle_waiting_commit = 0;
    multiplayer_battle_waiting_for_next_turn = 0;
    multiplayer_battle_waiting_for_commit_ack = 0;
    multiplayer_battle_commit_ack_received = 0;
    multiplayer_battle_commit_ack_turn_id = 0;
    multiplayer_battle_last_commit_ack_turn_id = 0;
    memset(&multiplayer_battle_last_applied_commit, 0, sizeof(multiplayer_battle_last_applied_commit));
    multiplayer_battle_last_applied_commit_valid = 0;
    multiplayer_battle_pending_commit_ack = 0;
    multiplayer_battle_pending_commit_ack_turn_id = 0;
    multiplayer_battle_disconnect_deferred = 0;
    multiplayer_battle_pending_outgoing_turn = 0;
    multiplayer_battle_result_pending = 0;
    multiplayer_battle_result_sent = 0;
#if defined(_WIN32)
    multiplayer_debug_kimeramon_active = 0;
    multiplayer_debug_kimeramon_name_id = -1;
    multiplayer_debug_kimeramon_camera_species = 0;
#endif
#if defined(MULTIPLAYER_DEBUG_BK_IMPERIALDRAMON_PM_ENABLED)
    multiplayer_debug_bk_imperialdramon_pm_active = 0;
    multiplayer_debug_bk_imperialdramon_pm_name_id = -1;
    multiplayer_debug_bk_imperialdramon_pm_camera_species = 0;
#endif
    if (should_close && send_abort) {
        /* Let the socket worker flush raid.battle.abort before closing this pairing. */
        multiplayer_battle_close_pending = 1;
        multiplayer_battle_close_deadline_ms = SDL_GetTicks() + 500;
    } else if (should_close) {
        multiplayer_stop();
    } else {
        multiplayer_battle_id = 0;
        multiplayer_battle_sequence = 0;
        multiplayer_battle_contact_map = RAIDER_MAP_UNUSED;
    }
    multiplayer_battle_result_route_pending = 0;
    multiplayer_battle_result_route_defender = 1;
    multiplayer_battle_result_route_map = RAIDER_MAP_UNUSED;
    multiplayer_battle_result_route_authoritative_result_valid = 0;
    multiplayer_battle_result_route_authoritative_result = 0;
}

static s32 raider_frame_probe_count;
static int raider_force_repath;
static s32 raider_blocked_x[RAIDER_BLOCKED_CELLS];
static s32 raider_blocked_y[RAIDER_BLOCKED_CELLS];
static s32 raider_blocked_count;
/* A route search probes the same cells repeatedly (four neighbours, then the
 * reconstruction/fallback checks). Cache the expensive terrain/NPC footprint
 * result for the duration of each search. This is especially important on
 * Android, where the first search used to cause a noticeable frame spike. */
static u8 raider_path_cell_cache[RAIDER_PATH_CELLS];
static s32 raider_path_cache_origin_x;
static s32 raider_path_cache_origin_y;
static s32 raider_path_cache_width;
static s32 raider_path_cache_height;
static int raider_path_cache_valid;
static FieldstgPos raider_route_trail[RAIDER_ROUTE_TRAIL_SIZE];
static u8 raider_route_dirs[RAIDER_ROUTE_TRAIL_SIZE];
static s32 raider_route_head;
static s32 raider_route_tail;
static s32 raider_route_count;
static s32 raider_route_follow_index;
static s32 raider_route_following;
static s32 raider_route_trail_complete;
static u32 raider_cached_route[RAIDER_PATH_CELLS];
static s32 raider_cached_route_count;
static s32 raider_cached_route_index;
static s32 raider_chase_x;
static s32 raider_chase_y;
static s32 raider_chase_dir;
static int raider_wait_ticks(void);
static int raider_lifetime_ticks(void);
static int raider_npc_cell_open(const FieldstgPos *pos);

static void raider_cached_route_clear(void) {
    raider_cached_route_count = 0;
    raider_cached_route_index = 0;
}

static int raider_cached_route_next(s32 *out_x, s32 *out_y) {
    u32 cell;
    if (raider_cached_route_index >= raider_cached_route_count) return 0;
    cell = raider_cached_route[raider_cached_route_index++];
    *out_x = (s32)(cell >> 16) * RAIDER_PATH_CELL_PIXELS + RAIDER_PATH_CELL_PIXELS / 2;
    *out_y = (s32)(cell & 0xFFFF) * RAIDER_PATH_CELL_PIXELS + RAIDER_PATH_CELL_PIXELS / 2;
    return 1;
}

static s32 raider_pad_for_dir(s32 dir) {
    switch (dir) {
    case 0: return 4; /* down */
    case 2: return 8; /* left */
    case 4: return 1; /* up */
    case 6: return 2; /* right */
    default: return 0;
    }
}

static void raider_route_reset(FieldstgActor *player) {
    raider_route_head = 0;
    raider_route_tail = 0;
    raider_route_count = 0;
    raider_route_follow_index = 0;
    raider_route_following = 0;
    raider_route_trail_complete = 0;
    if (player != NULL) {
        raider_route_trail[0] = player->pixel_pos;
        raider_route_dirs[0] = (u8)player->dir;
        raider_route_head = 1;
        raider_route_count = 1;
        raider_chase_x = player->pixel_pos.x;
        raider_chase_y = player->pixel_pos.y;
        raider_chase_dir = player->dir;
    }
}

static void raider_route_append(const FieldstgPos *pos, s32 dir) {
    s32 old_tail = raider_route_tail;
    raider_route_trail[raider_route_head] = *pos;
    raider_route_dirs[raider_route_head] = (u8)dir;
    raider_route_head = (raider_route_head + 1) % RAIDER_ROUTE_TRAIL_SIZE;
    if (raider_route_count < RAIDER_ROUTE_TRAIL_SIZE) raider_route_count++;
    else {
        raider_route_tail = (raider_route_tail + 1) % RAIDER_ROUTE_TRAIL_SIZE;
        if (raider_route_following && raider_route_follow_index == old_tail) {
            raider_route_follow_index = raider_route_tail;
        }
    }
}

/* Follow the player's actual corridor first. This is deliberately active pursuit, not merely
 * a recovery hint: a live target across a wall is not useful until the Raider has reached the
 * turn the player already used. */
static void raider_route_update(FieldstgActor *raider_actor, FieldstgActor *player) {
    FieldstgPos latest;
    (void)raider_actor;
    if (player == NULL) return;
    latest = player->pixel_pos;
    if (raider_route_count == 0) raider_route_reset(player);
    else {
        FieldstgPos *last = &raider_route_trail[(raider_route_head + RAIDER_ROUTE_TRAIL_SIZE - 1) %
                                                RAIDER_ROUTE_TRAIL_SIZE];
        /* Keep a corner even when the player changed direction before travelling a full
         * cell. Losing that point makes the Raider cut the corner and alternate axes. */
        if (abs(latest.x - last->x) + abs(latest.y - last->y) >= RAIDER_PATH_CELL_PIXELS ||
            player->dir != raider_route_dirs[(raider_route_head + RAIDER_ROUTE_TRAIL_SIZE - 1) %
                                             RAIDER_ROUTE_TRAIL_SIZE]) {
            raider_route_append(&latest, player->dir);
        }
    }
    /* Breadcrumbs are retained for recovery only. Normal pursuit always locks onto the
     * live player so the Raider never deliberately walks away on an old route sample. */
    raider_route_following = 0;
    raider_route_trail_complete = 1;
    raider_chase_x = latest.x;
    raider_chase_y = latest.y;
    raider_chase_dir = player->dir;
}

static int raider_select_recovery_trail(FieldstgActor *actor) {
    s32 best = 0x7FFFFFFF;
    s32 best_index = -1;
    s32 i;

    if (actor == NULL || raider_route_count <= 1) return 0;
    for (i = 0; i < raider_route_count - 1; i++) {
        s32 index = (raider_route_tail + i) % RAIDER_ROUTE_TRAIL_SIZE;
        FieldstgPos *point = &raider_route_trail[index];
        s32 distance = abs(actor->pixel_pos.x - point->x) + abs(actor->pixel_pos.y - point->y);
        if (distance <= RAIDER_PATH_CELL_PIXELS * 2) continue;
        if (distance < best) {
            best = distance;
            best_index = index;
        }
    }
    if (best_index < 0) return 0;
    raider_chase_x = raider_route_trail[best_index].x;
    raider_chase_y = raider_route_trail[best_index].y;
    raider_chase_dir = raider_route_dirs[best_index];
    return 1;
}

static int raider_path_cell_open(s32 origin_x, s32 origin_y, s32 width, s32 height, s32 x, s32 y) {
    FieldstgPos p;
    static const s8 clearance[9][2] = {
        { 0, 0 }, { -4, 0 }, { 4, 0 }, { 0, -4 }, { 0, 4 },
        { -4, -4 }, { 4, -4 }, { -4, 4 }, { 4, 4 },
    };
    s32 i;
    if (x < 0 || y < 0 || x >= width || y >= height) return 0;
    if (!raider_path_cache_valid ||
        raider_path_cache_origin_x != origin_x || raider_path_cache_origin_y != origin_y ||
        raider_path_cache_width != width || raider_path_cache_height != height) {
        memset(raider_path_cell_cache, 0, sizeof(raider_path_cell_cache));
        raider_path_cache_origin_x = origin_x;
        raider_path_cache_origin_y = origin_y;
        raider_path_cache_width = width;
        raider_path_cache_height = height;
        raider_path_cache_valid = 1;
    }
    if (raider_path_cell_cache[y * width + x] != 0) {
        return raider_path_cell_cache[y * width + x] == 1;
    }
    p.x = (origin_x + x) * RAIDER_PATH_CELL_PIXELS + RAIDER_PATH_CELL_PIXELS / 2;
    p.y = (origin_y + y) * RAIDER_PATH_CELL_PIXELS + RAIDER_PATH_CELL_PIXELS / 2;
    /* Keep route clearance slightly inside the game's probe ring. The runtime collision
     * path remains authoritative, but requiring the entire +/-8 probe ring to fit in
     * every 8-pixel grid cell makes narrow corridors look sealed and prevents turns. */
    for (i = 0; i < 9; i++) {
        FieldstgPos sample = { p.x + clearance[i][0], p.y + clearance[i][1] };
        if (sample.x < 0 || sample.y < 0 ||
            sample.x >= fieldstg_attr.width * 128 || sample.y >= fieldstg_attr.height * 128 ||
            fieldstg_attr.get(gamestate_data.attr_layer, &sample) == 0 ||
            (fieldstg_attr.is_free != NULL && fieldstg_attr.is_free(&sample) == 0)) {
            raider_path_cell_cache[y * width + x] = 2;
            return 0;
        }
        /* Check NPC boxes at the same footprint points as terrain. Checking only the
         * candidate center lets the Raider enter the edge of an NPC and then oscillate
         * while FIELDSTG's runtime collision pushes it back out. */
        if (!raider_npc_cell_open(&sample)) {
            raider_path_cell_cache[y * width + x] = 2;
            return 0;
        }
    }
    /* Remember only the exact collision cell. A one-cell margin here can seal a
     * narrow passage beside a rock/wall and make the flood falsely report that
     * the player is unreachable. Terrain and NPC footprint checks already provide
     * the real clearance; this list is only a short-lived anti-repeat hint. */
    for (i = 0; i < raider_blocked_count; i++) {
        if (p.x == raider_blocked_x[i] + RAIDER_PATH_CELL_PIXELS / 2 &&
            p.y == raider_blocked_y[i] + RAIDER_PATH_CELL_PIXELS / 2) {
            raider_path_cell_cache[y * width + x] = 2;
            return 0;
        }
    }
    if (!raider_npc_cell_open(&p)) {
        raider_path_cell_cache[y * width + x] = 2;
        return 0;
    }
    raider_path_cell_cache[y * width + x] = 1;
    return 1;
}

static int raider_spawn_point_open(const FieldstgPos *p) {
    static const s8 clearance[9][2] = {
        { 0, 0 }, { -6, 0 }, { 6, 0 }, { 0, -6 }, { 0, 6 },
        { -6, -6 }, { 6, -6 }, { -6, 6 }, { 6, 6 },
    };
    s32 i;
    if (p == NULL || p->x < 0 || p->y < 0 ||
        p->x >= fieldstg_attr.width * 128 || p->y >= fieldstg_attr.height * 128) return 0;
    /* Do not use fieldstg_attr.is_free here. It also rejects scripted field spots,
     * and the inn-exit map can mark the whole nearby area as a spot even though the
     * terrain is walkable. The Raider is spawned away from the player and normal
     * actor collision handles any actual actor overlap afterward. */
    for (i = 0; i < 9; i++) {
        FieldstgPos sample = { p->x + clearance[i][0], p->y + clearance[i][1] };
        if (sample.x < 0 || sample.y < 0 ||
            sample.x >= fieldstg_attr.width * 128 || sample.y >= fieldstg_attr.height * 128 ||
            fieldstg_attr.get(gamestate_data.attr_layer, &sample) == 0) return 0;
    }
    return 1;
}

/* Inn exits and narrow map entrances can have every hand-picked offset blocked. Search
 * outward on the collision grid so the Raider can still appear nearby instead of silently
 * waiting for the next cadence. Start four cells away to avoid placing it on the player. */
static int raider_find_spawn_point(FieldstgActor *player, FieldstgPos *out) {
    s32 radius, dx, dy;
    if (player == NULL || out == NULL) return 0;
    for (radius = 4; radius <= 32; radius++) {
        for (dy = -radius; dy <= radius; dy++) {
            for (dx = -radius; dx <= radius; dx++) {
                FieldstgPos candidate;
                if (abs(dx) + abs(dy) != radius) continue;
                candidate.x = player->pixel_pos.x + dx * RAIDER_PATH_CELL_PIXELS;
                candidate.y = player->pixel_pos.y + dy * RAIDER_PATH_CELL_PIXELS;
                if (raider_spawn_point_open(&candidate)) {
                    *out = candidate;
                    port_log("raider: fallback spawn tile at %d,%d radius=%d", candidate.x, candidate.y,
                             radius);
                    return 1;
                }
            }
        }
    }
    return 0;
}

/* Use FIELDSTG's own NPC collision boxes for route cells. The actor-box cache is
 * built by is_free(), but temporarily hiding the Raider prevents its own box from
 * making every nearby cell look blocked. The player and party followers are not in
 * this cache, so they remain non-blocking for pursuit. */
static int raider_npc_cell_open(const FieldstgPos *pos) {
    s32 i;
    if (pos == NULL) return 1;
    for (i = 0; i < fieldstg_actor_box_count; i++) {
        RaiderActorBox *box = &fieldstg_actor_boxes[i];
        if (pos->x >= box->x0 && pos->x <= box->x1 &&
            pos->y >= box->y0 && pos->y <= box->y1) return 0;
    }
    return 1;
}

static void raider_npc_cache_prepare(void) {
    FieldstgPos probe;
    int saved_key2;
    if (raider.actor == NULL || fieldstg_attr.is_free == NULL) return;
    saved_key2 = raider.actor->base.key2;
    raider.actor->base.key2 = 0;
    fieldstg_actor_boxes_frame = -1;
    probe = raider.actor->pixel_pos;
    (void)fieldstg_attr.is_free(&probe);
    raider.actor->base.key2 = saved_key2;
}

/* Bounded 4-way BFS over the map's 8-pixel collision cells. Centering a 64x64 window on the
 * pursuer keeps the search cheap; when the target is farther away, the next edge of the window
 * becomes a waypoint and the search recenters as the Raider advances. */
static int raider_find_waypoint(FieldstgActor *actor, FieldstgActor *target, s32 *out_x, s32 *out_y) {
    static s16 previous[RAIDER_PATH_CELLS];
    static u16 queue[RAIDER_PATH_CELLS];
    static u16 reverse_path[RAIDER_PATH_CELLS];
    static const s8 step_x[4] = { 1, -1, 0, 0 };
    static const s8 step_y[4] = { 0, 0, 1, -1 };
    s32 map_w = fieldstg_attr.width * (128 / RAIDER_PATH_CELL_PIXELS);
    s32 map_h = fieldstg_attr.height * (128 / RAIDER_PATH_CELL_PIXELS);
    s32 start_x = actor->pixel_pos.x / RAIDER_PATH_CELL_PIXELS;
    s32 start_y = actor->pixel_pos.y / RAIDER_PATH_CELL_PIXELS;
    s32 target_x = raider_chase_x / RAIDER_PATH_CELL_PIXELS;
    s32 target_y = raider_chase_y / RAIDER_PATH_CELL_PIXELS;
    s32 width, height, origin_x, origin_y, sx, sy, gx, gy;
    s32 start, goal, head = 0, tail = 0, i;

    raider_path_cache_valid = 0;
    raider_cached_route_clear();
    if (map_w <= 0 || map_h <= 0) return 0;
    raider_npc_cache_prepare();
    width = map_w < RAIDER_PATH_SIDE ? map_w : RAIDER_PATH_SIDE;
    height = map_h < RAIDER_PATH_SIDE ? map_h : RAIDER_PATH_SIDE;
    origin_x = start_x - width / 2;
    origin_y = start_y - height / 2;
    if (origin_x < 0) origin_x = 0;
    if (origin_y < 0) origin_y = 0;
    if (origin_x > map_w - width) origin_x = map_w - width;
    if (origin_y > map_h - height) origin_y = map_h - height;
    sx = start_x - origin_x;
    sy = start_y - origin_y;
    if (sx < 0) sx = 0;
    if (sy < 0) sy = 0;
    if (sx >= width) sx = width - 1;
    if (sy >= height) sy = height - 1;
    gx = target_x - origin_x;
    gy = target_y - origin_y;
    if (gx < 0) gx = 0;
    if (gy < 0) gy = 0;
    if (gx >= width) gx = width - 1;
    if (gy >= height) gy = height - 1;

    /* The actor can briefly sit outside the 8-pixel search cell at a map edge or
     * during a map transition. Never seed BFS with a blocked/out-of-range cell. */
    if (!raider_path_cell_open(origin_x, origin_y, width, height, sx, sy)) {
        s32 best = 0x7FFFFFFF, bx = -1, by = -1;
        for (i = 0; i < height; i++) {
            s32 x;
            for (x = 0; x < width; x++) {
                s32 distance = abs(x - sx) + abs(i - sy);
                if (distance < best && raider_path_cell_open(origin_x, origin_y, width, height, x, i)) {
                    best = distance; bx = x; by = i;
                }
            }
        }
        if (bx < 0) return 0;
        sx = bx;
        sy = by;
    }
    start = sy * width + sx;

    /* If the player's cell is not walkable (e.g. a narrow edge), select the closest open cell. */
    if (!raider_path_cell_open(origin_x, origin_y, width, height, gx, gy)) {
        s32 best = 0x7FFFFFFF, bx = -1, by = -1;
        for (i = 0; i < height; i++) {
            s32 x;
            for (x = 0; x < width; x++) {
                s32 distance = abs(x - gx) + abs(i - gy);
                if (distance < best && raider_path_cell_open(origin_x, origin_y, width, height, x, i)) {
                    best = distance; bx = x; by = i;
                }
            }
        }
        if (bx < 0) return 0;
        gx = bx; gy = by;
    }
    goal = gy * width + gx;
    if (start == goal) {
        *out_x = target->pixel_pos.x;
        *out_y = target->pixel_pos.y;
        return 1;
    }

    memset(previous, 0xFF, sizeof(previous));
    previous[start] = (s16)start;
    queue[tail++] = (u16)start;
    while (head < tail && previous[goal] < 0) {
        s32 current = queue[head++];
        s32 cx = current % width, cy = current / width;
        for (i = 0; i < 4; i++) {
            s32 nx = cx + step_x[i], ny = cy + step_y[i];
            s32 next;
            if (nx < 0 || ny < 0 || nx >= width || ny >= height ||
                !raider_path_cell_open(origin_x, origin_y, width, height, nx, ny)) continue;
            next = ny * width + nx;
            if (previous[next] >= 0) continue;
            previous[next] = (s16)current;
            queue[tail++] = (u16)next;
        }
    }
    /* The target may be across a wall or on the other side of a disconnected local
     * region. Do not keep selecting the same reachable edge cell: that makes the Raider
     * hammer the same corner forever. The caller will fall back to a player breadcrumb
     * that leads into the corridor, then resume live lock-on. */
    if (previous[goal] < 0) {
        return 0;
    }
    if (goal < 0 || goal == start) return 0;
    /* Reconstruct the complete route once. The controller consumes this cache one
     * cell at a time, avoiding a full BFS at every 8-pixel waypoint. */
    {
        s32 path_len = 0;
        s32 current = goal;
        while (current != start && path_len < RAIDER_PATH_CELLS) {
            reverse_path[path_len++] = (u16)current;
            current = previous[current];
        }
        if (current != start || path_len == 0) return 0;
        for (i = 0; i < path_len; i++) {
            s32 cell = reverse_path[path_len - 1 - i];
            raider_cached_route[i] = (u32)(origin_x + (cell % width)) << 16 |
                                      (u32)(origin_y + (cell / width));
        }
        raider_cached_route_count = path_len;
        raider_cached_route_index = 0;
    }
    if (!raider_cached_route_next(out_x, out_y)) return 0;
    return 1;
}

/* Run through the game's normal run movement and collision path; follow BFS waypoints around
 * walls instead of repeatedly steering directly into a blocked cell. */
static void raider_pursuit_control(FieldstgActor *actor) {
    s32 dx, dy, pad_dir = 0;

    actor->walk = 0;
    if (raider.target == NULL || raider.chase_delay_ticks > 0) {
        fieldstg_actor_set_move(actor, 0);
        return;
    }
    if (!raider_force_repath &&
        abs(raider.target->pixel_pos.x - raider.waypoint_target_x) +
        abs(raider.target->pixel_pos.y - raider.waypoint_target_y) >= RAIDER_TARGET_REPATH_PIXELS) {
        /* The cached route was planned for an older player position. Rebuild before
         * it carries the Raider into a stale neighboring area. */
        raider_cached_route_clear();
        raider.waypoint_valid = 0;
        raider_force_repath = 1;
    }
    /* Collision remembers are only a short-term escape from a wall. Once the Raider has
     * actually moved, an old blocked cell may be a valid part of the new route and must not
     * make BFS declare the chase unreachable. Keep the remembers while position is locked,
     * then release them on the first real step. */
    if ((actor->pixel_pos.x != raider.waypoint_last_x || actor->pixel_pos.y != raider.waypoint_last_y) &&
        raider_blocked_count > 0) {
        raider_blocked_count = 0;
    }
    dx = raider.waypoint_x - actor->pixel_pos.x;
    dy = raider.waypoint_y - actor->pixel_pos.y;
    /* The field runner advances in fixed-size steps and can cross a 4-pixel
     * waypoint between frames. Use a small arrival dead-zone instead of
     * reversing direction around the waypoint. */
    if (raider.waypoint_valid && abs(dx) <= 6 && abs(dy) <= 6) {
        raider.waypoint_valid = 0;
        raider.waypoint_axis = 0;
    }
    if (raider.waypoint_valid) {
        s32 distance = abs(dx) + abs(dy);
        /* A collision correction can move the actor by a pixel without making real
         * progress. Count only a meaningful reduction toward the waypoint. */
        if (distance >= raider.waypoint_last_distance - 1) {
            raider.waypoint_stuck_ticks++;
        } else {
            raider.waypoint_stuck_ticks = 0;
        }
        raider.waypoint_last_distance = distance;
    } else {
        raider.waypoint_stuck_ticks = 0;
    }
    raider.waypoint_last_x = actor->pixel_pos.x;
    raider.waypoint_last_y = actor->pixel_pos.y;
    if (raider.waypoint_valid && raider.waypoint_stuck_ticks > RAIDER_PATH_REFRESH_TICKS) {
        s32 blocked_x = raider.waypoint_x & ~(RAIDER_PATH_CELL_PIXELS - 1);
        s32 blocked_y = raider.waypoint_y & ~(RAIDER_PATH_CELL_PIXELS - 1);
        s32 i;
        for (i = 0; i < raider_blocked_count; i++) {
            if (raider_blocked_x[i] == blocked_x && raider_blocked_y[i] == blocked_y) break;
        }
        if (i == raider_blocked_count) {
            if (raider_blocked_count < RAIDER_BLOCKED_CELLS) {
                raider_blocked_x[raider_blocked_count] = blocked_x;
                raider_blocked_y[raider_blocked_count++] = blocked_y;
            } else {
                raider_blocked_x[0] = blocked_x;
                raider_blocked_y[0] = blocked_y;
            }
        }
        raider_force_repath = 1;
        raider.waypoint_valid = 0;
        raider_cached_route_clear();
    }
    /* Keep each small waypoint stable while the target moves. Replanning from the player's
     * changing position before the waypoint is reached can alternate the first BFS cell on
     * a straight corridor, producing visible right-left jitter. The next waypoint is chosen
     * only after this one is reached, a collision forces recovery, or the actor is stuck. */
    if (raider_force_repath || !raider.waypoint_valid || (abs(dx) <= 4 && abs(dy) <= 4) ||
        raider.waypoint_stuck_ticks > RAIDER_PATH_REFRESH_TICKS) {
        /* Live lock-on is the normal target. Use the nearest recorded player breadcrumb
         * only when the local route is genuinely disconnected by a wall/rock. */
        if (!raider_force_repath) {
            raider.waypoint_valid = raider_cached_route_next(&raider.waypoint_x, &raider.waypoint_y);
        } else {
            raider.waypoint_valid = 0;
        }
        if (!raider.waypoint_valid) {
            raider.waypoint_valid = raider_find_waypoint(actor, raider.target,
                                                         &raider.waypoint_x, &raider.waypoint_y);
        }
        if (!raider.waypoint_valid && raider_select_recovery_trail(actor)) {
            raider.waypoint_valid = raider_find_waypoint(actor, raider.target,
                                                         &raider.waypoint_x, &raider.waypoint_y);
        }
        fieldstg_actor_boxes_frame = -1;
        raider.waypoint_target_x = raider_chase_x;
        raider.waypoint_target_y = raider_chase_y;
        raider.waypoint_stuck_ticks = 0;
        raider_force_repath = 0;
        dx = raider.waypoint_x - actor->pixel_pos.x;
        dy = raider.waypoint_y - actor->pixel_pos.y;
        raider.waypoint_last_distance = abs(dx) + abs(dy);
        /* Commit to one axis for this grid waypoint. Re-evaluating the smaller
         * delta every frame causes rapid left/right or up/down dithering at walls. */
        /* Align the smaller offset first. This avoids scraping along a wall when
         * the waypoint is mostly on one axis and removes rapid axis flipping. */
        raider.waypoint_axis = abs(dx) <= abs(dy) ? 1 : 2;
        if (raider_path_probe_count++ < 96) {
            port_log("raider path: map=%X pos=%d,%d target=%d,%d waypoint=%d,%d valid=%d delta=%d,%d speed=%d size=%d,%d",
                     raider.map, actor->pixel_pos.x, actor->pixel_pos.y,
                     raider_chase_x, raider_chase_y,
                     raider.waypoint_x, raider.waypoint_y, raider.waypoint_valid,
                     dx, dy, actor->speed, actor->width, actor->height);
        }
    }
    if (!raider.waypoint_valid) {
        /* If the bounded search is temporarily unable to produce a waypoint, do
         * not steer directly into the obstacle. Pick the best open cardinal cell
         * using the same full footprint/NPC checks as BFS. This lets the Raider
         * slide around a rock or wall and gives the next frame a new search origin. */
        static const s8 escape_dx[4] = { 1, -1, 0, 0 };
        static const s8 escape_dy[4] = { 0, 0, 1, -1 };
        static const s32 escape_pad[4] = { 2, 8, 4, 1 };
        s32 map_w = fieldstg_attr.width * (128 / RAIDER_PATH_CELL_PIXELS);
        s32 map_h = fieldstg_attr.height * (128 / RAIDER_PATH_CELL_PIXELS);
        s32 cell_x = actor->pixel_pos.x / RAIDER_PATH_CELL_PIXELS;
        s32 cell_y = actor->pixel_pos.y / RAIDER_PATH_CELL_PIXELS;
        s32 best = 0x7FFFFFFF;
        s32 i;

        dx = raider_chase_x - actor->pixel_pos.x;
        dy = raider_chase_y - actor->pixel_pos.y;
        for (i = 0; i < 4; i++) {
            s32 next_x = cell_x + escape_dx[i];
            s32 next_y = cell_y + escape_dy[i];
            s32 distance;
            if (!raider_path_cell_open(0, 0, map_w, map_h, next_x, next_y)) continue;
            distance = abs(next_x * RAIDER_PATH_CELL_PIXELS - raider_chase_x) +
                       abs(next_y * RAIDER_PATH_CELL_PIXELS - raider_chase_y);
            if (distance < best) {
                best = distance;
                pad_dir = escape_pad[i];
            }
        }
        fieldstg_actor_set_move(actor, pad_dir);
        return;
    }
    /* Stay on the committed axis until it is aligned, then take the other axis. */
    if (raider.waypoint_axis == 1 && abs(dx) <= 2 && abs(dy) > 2) {
        raider.waypoint_axis = 2;
    } else if (raider.waypoint_axis == 2 && abs(dy) <= 2 && abs(dx) > 2) {
        raider.waypoint_axis = 1;
    }
    if (raider.waypoint_axis == 1) {
        if (dx > 2) pad_dir = 2;
        else if (dx < -2) pad_dir = 8;
    } else {
        if (dy > 2) pad_dir = 4;
        else if (dy < -2) pad_dir = 1;
    }
    /* When the next route point is on the same straight segment as the player, retain the
     * player's cardinal heading. This keeps the Raider's animation and movement direction
     * identical on open ground; BFS still owns the direction whenever an obstacle requires
     * a detour. */
    {
        s32 player_pad = raider_pad_for_dir(raider_chase_dir);
        if ((player_pad == 2 || player_pad == 8) && abs(dy) <= 2 &&
            ((player_pad == 2 && dx > 2) || (player_pad == 8 && dx < -2))) {
            pad_dir = player_pad;
        } else if ((player_pad == 1 || player_pad == 4) && abs(dx) <= 2 &&
                   ((player_pad == 4 && dy > 2) || (player_pad == 1 && dy < -2))) {
            pad_dir = player_pad;
        }
    }
    fieldstg_actor_set_move(actor, pad_dir);
}

/* Remote movement still runs through FIELDSTG's normal actor movement and collision code. The network adapter only
 * supplies a short-lived pad direction; a missed/disconnected stream therefore makes the actor stop instead of
 * walking indefinitely on stale input. */
static void raider_remote_control(FieldstgActor *actor) {
    actor->walk = 0;
    if (player_raider_input_ticks <= 0) {
        fieldstg_actor_set_move(actor, 0);
        return;
    }
    fieldstg_actor_set_move(actor, player_raider_pad_dir);
}

void def_raider_collision_log(FieldstgActor *actor, s32 attempted_x, s32 attempted_y) {
    FieldstgPos attempted;
    s32 attr = -1;
    s32 blocked_x = (attempted_x >> 8) & ~(RAIDER_PATH_CELL_PIXELS - 1);
    s32 blocked_y = (attempted_y >> 8) & ~(RAIDER_PATH_CELL_PIXELS - 1);
    if (actor == NULL || raider_collision_probe_count++ >= 96) return;
    raider_force_repath = 1;
    raider.waypoint_valid = 0;
    raider_cached_route_clear();
    {
        s32 i;
        for (i = 0; i < raider_blocked_count; i++) {
            if (raider_blocked_x[i] == blocked_x && raider_blocked_y[i] == blocked_y) break;
        }
        if (i == raider_blocked_count) {
            if (raider_blocked_count < RAIDER_BLOCKED_CELLS) {
                raider_blocked_x[raider_blocked_count] = blocked_x;
                raider_blocked_y[raider_blocked_count++] = blocked_y;
            } else {
                raider_blocked_x[0] = blocked_x;
                raider_blocked_y[0] = blocked_y;
            }
        }
    }
    attempted.x = attempted_x >> 8;
    attempted.y = attempted_y >> 8;
    if (attempted.x >= 0 && attempted.y >= 0 &&
        attempted.x < fieldstg_attr.width * 128 && attempted.y < fieldstg_attr.height * 128) {
        attr = fieldstg_attr.get(gamestate_data.attr_layer, &attempted);
    }
    port_log("raider collision: map=%X dir=%d speed=%d from-attempt=%d,%d corrected=%d,%d attr=%d size=%d,%d",
             raider.map, actor->dir, actor->speed, attempted.x, attempted.y,
             actor->pos.x >> 8, actor->pos.y >> 8,
             attr, actor->width, actor->height);
}

static int raider_wait_ticks(void) {
    return records_60hz != 0 ? 120 : 100;
}

static int raider_lifetime_ticks(void) {
    return records_60hz != 0 ? 10800 : 9000;
}

static int raider_interval_ticks(void) {
    return RAIDER_INTERVAL_SECONDS * (records_60hz != 0 ? 60 : 50);
}

static int raider_enabled(void) {
    const char *enabled = getenv("DW3_RAIDER_TEST");
    return port_mod_ai_raider || (enabled != NULL && enabled[0] != '\0' && strcmp(enabled, "0") != 0);
}

static int raider_velvet_blocked(s32 map) {
    return map == 0x20F || dw3_velvet_in_room();
}

/* Velvet Room replaces field actors and runs story transitions of its own. Drop any
 * stale Raider state there and never carry the invasion into the room. */
static void raider_suppress_velvet(s32 map) {
    int had_raider = raider.active || raider.actor != NULL || ai_raider_notice != NULL;
    if (raider.map == map) {
        if (raider.actor != NULL) heap_objects.stop((Object *)raider.actor);
        if (ai_raider_notice != NULL) raider_notice_stop(&ai_raider_notice);
    }
    raider.actor = NULL;
    ai_raider_notice = NULL;
    ai_raider_notice_ticks = 0;
    raider.active = 0;
    raider.target = NULL;
    raider.waypoint_valid = 0;
    raider.map_rejoin_pending = 0;
    raider.battle_paused = 0;
    raider.map = map;
    if (had_raider) port_log("raider: suppressed in Velvet Room on map 0x%X", map);
}

int def_raider_is_actor(const void *actor) {
    return actor != NULL && ((raider.active && actor == raider.actor) ||
                             (player_raider.active && actor == player_raider.actor));
}

int def_multiplayer_raider_avatar_is_actor(const void *actor) {
    s32 map;
    if (actor == NULL || !multiplayer_local_raider_avatar.active || !player_raider_session ||
        !multiplayer_started || !multiplayer_matched || multiplayer_role_defender ||
        actor != multiplayer_local_raider_avatar.actor) return 0;
    map = gamestate_data.funcs.get_map != NULL ? gamestate_data.funcs.get_map() : RAIDER_MAP_UNUSED;
    return multiplayer_local_raider_avatar.map == map &&
           ((const FieldstgActor *)actor)->control == multiplayer_local_raider_control;
}

int def_multiplayer_raider_visual_position(const void *actor, s32 *x, s32 *y) {
    const FieldstgActor *raider_actor = (const FieldstgActor *)actor;
    if (x == NULL || y == NULL || !multiplayer_raider_visual_valid ||
        !def_multiplayer_raider_avatar_is_actor(actor) ||
        multiplayer_raider_visual_map != multiplayer_local_raider_avatar.map) return 0;
    /* FIELDSTG collision and battle use the actor position. Never draw or follow the
     * local prediction more than the configured envelope from that exact position. */
    multiplayer_clamp_visual_lead(multiplayer_raider_visual_x, multiplayer_raider_visual_y,
                                  raider_actor->pixel_pos.x, raider_actor->pixel_pos.y,
                                  multiplayer_raider_visual_render_cap, x, y);
    return 1;
}

int def_raider_is_ai_actor(const void *actor) {
    return raider.active && actor != NULL && actor == raider.actor;
}

int def_raider_battle_active(void) {
    return raider_battle_flag;
}

void def_raider_battle_end(void) {
    raider_battle_flag = 0;
}

void def_raider_remote_session(int active) {
    player_raider_session = active != 0;
    player_raider_pad_dir = 0;
    player_raider_input_ticks = 0;
    multiplayer_latest_input_direction = 0;
    if (player_raider_session) {
        player_raider.map = RAIDER_MAP_UNUSED;
    }
    port_log("player raider: session %s", player_raider_session ? "connected" : "disconnected");
}

void def_raider_remote_input(int pad_dir) {
    /* fieldstg_actor_set_move indexes the original 16-entry pad direction table. */
    if (!player_raider_session || pad_dir < 0 || pad_dir > 15) return;
    player_raider_pad_dir = pad_dir;
    player_raider_input_ticks = records_60hz != 0 ? 8 : 7;
}

void def_raider_reset(void) {
    multiplayer_stop();
    /* The caller is replacing the field/game heap. Never dereference an object from the old heap here. */
    memset(&multiplayer_local_raider_avatar, 0, sizeof(multiplayer_local_raider_avatar));
    multiplayer_local_raider_avatar.map = RAIDER_MAP_UNUSED;
    memset(&raider, 0, sizeof(raider));
    raider.map = RAIDER_MAP_UNUSED;
    ai_raider_notice = NULL;
    ai_raider_notice_ticks = 0;
    player_raider_notice = NULL;
    player_raider_notice_ticks = 0;
    player_raider_notice_join_prompt = 0;
    player_raider_role_notice_active = 0;
    player_raider_invite_label[0] = '\0';
    raider_rush_float_in_progress = 0;
    raider_battle_flag = 0;
    memset(&player_raider, 0, sizeof(player_raider));
    player_raider.map = RAIDER_MAP_UNUSED;
    player_raider_session = 0;
    player_raider_pad_dir = 0;
    player_raider_input_ticks = 0;
    multiplayer_defender_safe_cancel_pending = 0;
    multiplayer_defender_safe_requeue_blocked = 0;
    multiplayer_raider_origin_map = RAIDER_MAP_UNUSED;
    multiplayer_raider_origin_valid = 0;
    multiplayer_raider_origin_return_pending = 0;
    multiplayer_raider_origin_return_requested = 0;
    multiplayer_battle_result_route_pending = 0;
    multiplayer_battle_result_route_defender = 1;
    multiplayer_battle_result_route_map = RAIDER_MAP_UNUSED;
    multiplayer_battle_result_route_authoritative_result_valid = 0;
    multiplayer_battle_result_route_authoritative_result = 0;
    raider_rng_state = 0xA341316Cu;
    raider_pool_count = 0;
    raider_state_probe_count = 0;
    raider_run_probe_count = 0;
    raider_path_probe_count = 0;
    raider_collision_probe_count = 0;
    raider_frame_probe_count = 0;
    raider_force_repath = 0;
    raider_blocked_count = 0;
    raider_route_head = 0;
    raider_route_tail = 0;
    raider_route_count = 0;
    raider_route_follow_index = 0;
    raider_route_following = 0;
    raider_route_trail_complete = 0;
    raider_chase_x = 0;
    raider_chase_y = 0;
    raider_cached_route_clear();
}

void def_raider_savestate(struct PortState *s) {
    PORT_STATE_VAR(s, raider);
    PORT_STATE_VAR(s, player_raider);
    PORT_STATE_VAR(s, ai_raider_notice);
    PORT_STATE_VAR(s, ai_raider_notice_ticks);
    PORT_STATE_VAR(s, player_raider_notice);
    PORT_STATE_VAR(s, player_raider_notice_ticks);
    PORT_STATE_VAR(s, raider_rush_float_in_progress);
    PORT_STATE_VAR(s, raider_battle_flag);
    PORT_STATE_VAR(s, raider_rng_state);
    PORT_STATE_VAR(s, raider_pool);
    PORT_STATE_VAR(s, raider_pool_count);
    PORT_STATE_VAR(s, raider_state_probe_count);
    PORT_STATE_VAR(s, raider_run_probe_count);
    PORT_STATE_VAR(s, raider_path_probe_count);
    PORT_STATE_VAR(s, raider_collision_probe_count);
    PORT_STATE_VAR(s, raider_frame_probe_count);
    PORT_STATE_VAR(s, raider_force_repath);
    PORT_STATE_VAR(s, raider_blocked_x);
    PORT_STATE_VAR(s, raider_blocked_y);
    PORT_STATE_VAR(s, raider_blocked_count);
    PORT_STATE_VAR(s, raider_route_trail);
    PORT_STATE_VAR(s, raider_route_dirs);
    PORT_STATE_VAR(s, raider_route_head);
    PORT_STATE_VAR(s, raider_route_tail);
    PORT_STATE_VAR(s, raider_route_count);
    PORT_STATE_VAR(s, raider_route_follow_index);
    PORT_STATE_VAR(s, raider_route_following);
    PORT_STATE_VAR(s, raider_route_trail_complete);
    PORT_STATE_VAR(s, raider_chase_x);
    PORT_STATE_VAR(s, raider_chase_y);
    PORT_STATE_VAR(s, raider_chase_dir);
    PORT_STATE_VAR(s, raider_cached_route);
    PORT_STATE_VAR(s, raider_cached_route_count);
    PORT_STATE_VAR(s, raider_cached_route_index);
    /* Raider actors/notices and their pursuit caches belong to the replaceable field heap.
     * They are not independently serialized, so discard a field invasion after a load rather
     * than allowing a stale heap pointer to run. A savestate captured in the Raider battle is
     * safe to retain: the battle transition has already disarmed the field actor. */
    if (port_state_loading(s) && !raider_battle_flag) {
        def_raider_reset();
    }
}

static void raider_remove_actor(void) {
    if (raider.actor != NULL) {
        heap_objects.stop((Object *)raider.actor);
    }
    raider.actor = NULL;
}

static void raider_end(void) {
    raider_remove_actor();
    raider.active = 0;
    raider.age_ticks = 0;
    raider.target = NULL;
    raider.battle_paused = 0;
}

static int raider_suppressed_by_player_raider(void) {
    if (multiplayer_role_known && !multiplayer_role_defender) return 1;
    return multiplayer_role_known && multiplayer_role_defender && multiplayer_matched && player_raider_session;
}

static void raider_suppress_for_player_raider(s32 map) {
    int had_raider = raider.active || raider.actor != NULL || ai_raider_notice != NULL;
    if (raider.map == map && (fieldstg_stage.battle_starting || fieldstg_stage.actor_busy)) return;
    if (raider.map == map) {
        raider_remove_actor();
        if (ai_raider_notice != NULL) raider_notice_stop(&ai_raider_notice);
    } else {
        /* The map transition already replaced the field heap. */
        raider.actor = NULL;
        ai_raider_notice = NULL;
    }
    ai_raider_notice_ticks = 0;
    /* A player-controlled Raider takes priority over the AI. Restart the AI's
     * five-minute cooldown while this match is active so it cannot immediately
     * respawn after the human encounter closes its socket. */
    raider.spawned_once = 1;
    raider.interval_ticks = 0;
    raider.active = 0;
    raider.age_ticks = 0;
    raider.target = NULL;
    raider.waypoint_valid = 0;
    raider.map_rejoin_pending = 0;
    raider.battle_paused = 0;
    raider.map = RAIDER_MAP_UNUSED;
    if (had_raider) port_log("raider: despawned while player-controlled Raider is active");
}

/* Submarimon starts a field warp while the camera is still running. Do not call
 * heap_objects.stop() from that callback: the warp will end the field heap a
 * moment later, and mutating the object list here can leave Android stuck in
 * the transition. The pointers are deliberately dropped; the warp owns the
 * heap teardown. */
void def_raider_submarimon_warp(void) {
    int had_raider = raider.active || raider.actor != NULL || ai_raider_notice != NULL;

    if (multiplayer_role_known && multiplayer_role_defender && multiplayer_matched &&
        !multiplayer_battle_engine_active && !multiplayer_battle_setup &&
        !multiplayer_battle_result_route_pending && !multiplayer_battle_close_pending) {
        /* The warp callback runs while FIELDSTG still owns actors that the transition is about to replace.
         * End the field pairing now so the Raider returns home, but defer proxy cleanup until a stable field frame. */
        multiplayer_defender_safe_cancel_pending = 1;
        multiplayer_defender_safe_requeue_blocked = 1;
        port_log("multiplayer: Defender boarded Submarimon; ending Player Raider hunt");
        multiplayer_stop();
    }

    raider.actor = NULL;
    ai_raider_notice = NULL;
    ai_raider_notice_ticks = 0;
    raider.active = 0;
    raider.target = NULL;
    raider.waypoint_valid = 0;
    raider.map_rejoin_pending = 0;
    raider.battle_paused = 0;
    if (had_raider) {
        port_log("raider: suppressed for Submarimon warp");
    }
}

/* Battle setup tears down the field manager immediately. Do not stop the standalone actor
 * from inside that same field callback: let the battle/map heap transition reclaim it. */
static void raider_disarm_for_battle(void) {
    raider.actor = NULL;
    raider.active = 0;
    raider.target = NULL;
    raider.waypoint_valid = 0;
    raider.battle_paused = 0;
    if (ai_raider_notice != NULL) {
        /* The field heap is about to be replaced by battle setup; avoid stopping another heap
         * object from inside this callback and simply drop the pointer. */
        ai_raider_notice = NULL;
        ai_raider_notice_ticks = 0;
    }
}

/* Any battle can replace the FIELDSTG heap before the player returns from the
 * results screen. Drop the standalone Raider before that transition so the
 * next field frame never tries to run a stale actor pointer. The Raider's own
 * battle already disarms itself before calling fieldstg_start_battle(). */
void def_raider_battle_prepare(int battle) {
    if (player_raider_notice != NULL) {
        /* The battle replaces FIELDSTG's heap even when it returns to the same map ID.
         * Discard this map-owned MessageWindow pointer without stopping it; a pending
         * join offer will recreate the notice after the battle on the new heap. */
        port_log("multiplayer: dropping Raider notice before battle heap transition %d", battle);
        player_raider_notice = NULL;
        player_raider_notice_ticks = 0;
        player_raider_notice_blue = 0;
        player_raider_notice_connecting = 0;
        player_raider_notice_join_prompt = 0;
        player_raider_invite_label[0] = '\0';
    }
    if (!multiplayer_battle_engine_active &&
        (multiplayer_battle_setup || multiplayer_battle_handshake_complete))
        multiplayer_battle_cancel_setup("local field battle started");
    if (raider_battle_flag || raider_rush_float_in_progress) {
        return;
    }
    if (multiplayer_role_defender && multiplayer_matched) {
        s32 map = gamestate_data.funcs.get_map != NULL ? gamestate_data.funcs.get_map() : 0;
        multiplayer_send_state(map, DW3_MP_PHASE_BATTLE);
    }
    if (raider.active || raider.actor != NULL || ai_raider_notice != NULL) {
        /* Keep the invasion alive across a normal wild battle. FIELDSTG will
         * replace the field heap, so only discard pointers into that heap;
         * age_ticks and interval_ticks remain the global challenge clock. */
        port_log("raider: preserving invasion across battle %d (age=%d/%d)",
                 battle, raider.age_ticks, raider_lifetime_ticks());
        raider.actor = NULL;
        ai_raider_notice = NULL;
        ai_raider_notice_ticks = 0;
        raider.target = NULL;
        raider.waypoint_valid = 0;
        raider.map_rejoin_pending = raider.active;
        raider.battle_paused = 1;
    }
    if (player_raider_session && (player_raider.active || player_raider.actor != NULL)) {
        port_log("player raider: hiding through target battle %d", battle);
        player_raider.actor = NULL;
        player_raider.target = NULL;
        player_raider_notice = NULL;
        player_raider_notice_ticks = 0;
        player_raider.map_rejoin_pending = player_raider.active;
        player_raider.battle_paused = 1;
        player_raider_pad_dir = 0;
        player_raider_input_ticks = 0;
    }
}

void def_raider_rush_float_begin(void) {
    raider_rush_float_in_progress = 1;
}

void def_raider_rush_float_end(void) {
    raider_rush_float_in_progress = 0;
}

static int raider_spawn(FieldstgActor *player, s32 map, s32 map_rejoin) {
    static const s16 offsets[8][2] = {
        { 48, 0 }, { -48, 0 }, { 0, 48 }, { 0, -48 },
        { 40, 32 }, { -40, 32 }, { 40, -32 }, { -40, -32 },
    };
    static const s16 rejoin_offsets[12][2] = {
        { 32, 0 }, { -32, 0 }, { 0, 32 }, { 0, -32 },
        { 40, 0 }, { -40, 0 }, { 0, 40 }, { 0, -40 },
        { 48, 0 }, { -48, 0 }, { 0, 48 }, { 0, -48 },
    };
    u8 used_vram[20] = { 0 };
    FieldstgPos p;
    s32 i, vram_place = -1;

    if (fieldstg_stage.vram_places == NULL) return 0;

    /* The player's actor and its three partners already own places 0..3. Map actors can use
     * any place, so find an actually free slot instead of aliasing the player's texture at 0. */
    for (i = 0; i < 100; i++) {
        Object *object = heap_objects.objects[i];
        if (object != NULL && object->kind == 5) {
            FieldstgActor *actor = (FieldstgActor *)object;
            ptrdiff_t place;
            if (actor->vram == NULL) continue;
            place = actor->vram - (fieldstg_stage.vram_places + 2);
            if (place >= 0 && place < 20) used_vram[place] = 1;
        }
    }
    for (i = 0; i < RAIDER_VRAM_SCAN_LIMIT; i++) {
        FieldstgVramPlace *place = &fieldstg_stage.vram_places[i + 2];
        if (!used_vram[i] && (place->tpage_x != 0 || place->image_x != 0)) {
            vram_place = i;
            break;
        }
    }
    if (vram_place < 0) {
        port_log("raider: no free field sprite VRAM place on map 0x%X", map);
        return 0;
    }

    for (i = 0; i < (map_rejoin ? 12 : 8); i++) {
        p.x = player->pixel_pos.x + (map_rejoin ? rejoin_offsets[i][0] : offsets[i][0]);
        p.y = player->pixel_pos.y + (map_rejoin ? rejoin_offsets[i][1] : offsets[i][1]);
        if (raider_spawn_point_open(&p)) {
            break;
        }
    }
    if (i == (map_rejoin ? 12 : 8)) {
        if (!raider_find_spawn_point(player, &p)) {
            port_log("raider: no valid spawn tile near player on map 0x%X at %d,%d", map,
                     player->pixel_pos.x, player->pixel_pos.y);
            return 0;
        }
    }

    memset(&raider.placed, 0, sizeof(raider.placed));
    /* Actor ID 2 is the field's known-good base character sprite. The active player ID can be a
     * special party avatar whose scripts are not valid when instantiated as a placed NPC. */
    raider.placed.id = 2;
    raider.placed.vram_place = (s16)vram_place;
    raider.placed.x = (s16)p.x;
    raider.placed.y = (s16)p.y;
    raider.placed.dir = player->dir;
    raider.actor = fieldstg_actor_create(2, 1, vram_place, &raider.placed);
    if (raider.actor == NULL) {
        return 0;
    }
    raider.actor->pos.x = p.x << 8;
    raider.actor->pos.y = p.y << 8;
    raider.actor->pixel_pos = p;
    raider.actor->dir = player->dir;
    raider.actor->depth = player->depth;
    raider.actor->base.key2 = 1;
    raider.actor->control = raider_pursuit_control;
    /* def_raider_frame() records the player's trail even before the invasion spawns. Keep it
     * for diagnostics and future route recovery, but lock-on remains the current player. */
    if (raider_route_count == 0) raider_route_reset(player);
    raider.map = map;
    raider.chase_delay_ticks = map_rejoin ? (records_60hz ? 60 : 50) : raider_wait_ticks();
    raider.path_refresh_ticks = 0;
    raider.waypoint_valid = 0;
    raider.waypoint_target_x = p.x;
    raider.waypoint_target_y = p.y;
    raider.waypoint_stuck_ticks = 0;
    raider.waypoint_last_x = p.x;
    raider.waypoint_last_y = p.y;
    raider.waypoint_last_distance = 0;
    raider_path_probe_count = 0;
    raider_collision_probe_count = 0;
    raider_blocked_count = 0;
    port_log("raider: appeared on map 0x%X at %d,%d (sprite=%08X vram_place=%d)",
             map, p.x, p.y, (u32)raider.actor->sprite_file, vram_place);
    raider_notice_open(&ai_raider_notice, &ai_raider_notice_ticks);
    return 1;
}

static int player_raider_spawn_point_open(const FieldstgPos *p) {
    s32 i;
    if (!raider_spawn_point_open(p)) return 0;
    for (i = 0; i < 100; i++) {
        Object *object = heap_objects.objects[i];
        FieldstgActor *other;
        s32 clearance;
        if (object == NULL || object->kind != 5) continue;
        other = (FieldstgActor *)object;
        clearance = other->width + 8;
        if (abs(p->x - other->pixel_pos.x) <= clearance &&
            abs(p->y - other->pixel_pos.y) <= clearance) return 0;
    }
    return 1;
}



static int player_raider_find_spawn_point(FieldstgActor *player, FieldstgPos *out, s32 map) {
    s32 radius, dx, dy;
    if (player == NULL || out == NULL) return 0;
    for (radius = 4; radius <= 32; radius++) {
        for (dy = -radius; dy <= radius; dy++) {
            for (dx = -radius; dx <= radius; dx++) {
                FieldstgPos candidate;
                if (abs(dx) + abs(dy) != radius) continue;
                candidate.x = player->pixel_pos.x + dx * RAIDER_PATH_CELL_PIXELS;
                candidate.y = player->pixel_pos.y + dy * RAIDER_PATH_CELL_PIXELS;
                if (!player_raider_spawn_point_open(&candidate)) continue;
                *out = candidate;
                port_log("player raider: fallback spawn tile at %d,%d radius=%d map=0x%X",
                         candidate.x, candidate.y, radius, map);
                return 1;
            }
        }
    }
    return 0;
}

/* Spawn the player-controlled Raider as an independent actor. VRAM ownership and spawn placement are recalculated
 * after each field transition, so it can coexist with the AI Raider without aliasing either actor's sprite slot. */
static int player_raider_spawn(FieldstgActor *player, s32 map, s32 map_rejoin) {
    static const s16 offsets[8][2] = {
        { 48, 0 }, { -48, 0 }, { 0, 48 }, { 0, -48 },
        { 40, 32 }, { -40, 32 }, { 40, -32 }, { -40, -32 },
    };
    static const s16 rejoin_offsets[12][2] = {
        { 32, 0 }, { -32, 0 }, { 0, 32 }, { 0, -32 },
        { 40, 0 }, { -40, 0 }, { 0, 40 }, { 0, -40 },
        { 48, 0 }, { -48, 0 }, { 0, 48 }, { 0, -48 },
    };
    u8 used_vram[20] = { 0 };
    FieldstgPos p;
    s32 i, vram_place = -1;

    if (fieldstg_stage.vram_places == NULL || player == NULL) return 0;
    for (i = 0; i < 100; i++) {
        Object *object = heap_objects.objects[i];
        if (object != NULL && object->kind == 5) {
            FieldstgActor *actor = (FieldstgActor *)object;
            ptrdiff_t place;
            if (actor->vram == NULL) continue;
            place = actor->vram - (fieldstg_stage.vram_places + 2);
            if (place >= 0 && place < 20) used_vram[place] = 1;
        }
    }
    for (i = 0; i < PLAYER_RAIDER_VRAM_SCAN_LIMIT; i++) {
        FieldstgVramPlace *place = &fieldstg_stage.vram_places[i + 2];
        if (!used_vram[i] && (place->tpage_x != 0 || place->image_x != 0)) {
            vram_place = i;
            break;
        }
    }
    if (vram_place < 0) {
        port_log("player raider: no free field sprite VRAM place on map 0x%X", map);
        return 0;
    }

    for (i = 0; i < (map_rejoin ? 12 : 8); i++) {
        p.x = player->pixel_pos.x + (map_rejoin ? rejoin_offsets[i][0] : offsets[i][0]);
        p.y = player->pixel_pos.y + (map_rejoin ? rejoin_offsets[i][1] : offsets[i][1]);
        if (player_raider_spawn_point_open(&p)) break;
    }
    if (i == (map_rejoin ? 12 : 8) && !player_raider_find_spawn_point(player, &p, map)) {
        port_log("player raider: no valid non-overlapping spawn tile on map 0x%X at %d,%d", map,
                 player->pixel_pos.x, player->pixel_pos.y);
        return 0;
    }

    memset(&player_raider.placed, 0, sizeof(player_raider.placed));
    player_raider.placed.id = 2;
    player_raider.placed.vram_place = (s16)vram_place;
    player_raider.placed.x = (s16)p.x;
    player_raider.placed.y = (s16)p.y;
    player_raider.placed.dir = player->dir;
    player_raider.actor = fieldstg_actor_create(2, 1, vram_place, &player_raider.placed);
    if (player_raider.actor == NULL) return 0;
    player_raider.actor->pos.x = p.x << 8;
    player_raider.actor->pos.y = p.y << 8;
    player_raider.actor->pixel_pos = p;
    player_raider.actor->dir = player->dir;
    player_raider.actor->depth = player->depth;
    player_raider.actor->base.key2 = 1;
    player_raider.actor->control = raider_remote_control;
    player_raider.target = player;
    player_raider.map = map;
    player_raider.chase_delay_ticks = map_rejoin ? (records_60hz ? 60 : 50) : raider_wait_ticks();
    port_log("player raider: appeared on map 0x%X at %d,%d (sprite=%08X vram_place=%d)",
             map, p.x, p.y, (u32)player_raider.actor->sprite_file, vram_place);
    if (player_raider_notice == NULL) raider_notice_open(&player_raider_notice, &player_raider_notice_ticks);
    return 1;
}

static void player_raider_remove_actor(void) {
    if (player_raider.actor != NULL) heap_objects.stop((Object *)player_raider.actor);
    player_raider.actor = NULL;
}

/* FIELDSTG replaces the heap as a Red Ghost battle begins. Drop this actor pointer before that replacement; the
 * network session is already closed and must not be resumed after the battle. */
static void player_raider_disarm_for_contact_battle(void) {
    multiplayer_stop();
    player_raider_session = 0;
    player_raider_pad_dir = 0;
    player_raider_input_ticks = 0;
    player_raider.actor = NULL;
    player_raider.target = NULL;
    player_raider.active = 0;
    player_raider.map_rejoin_pending = 0;
    player_raider.battle_paused = 0;
    player_raider_notice = NULL;
    player_raider_notice_ticks = 0;
}

/* An AI Raider encounter replaces the field heap too. Suspend only the player's remote actor and keep
 * its network session alive; def_raider_battle_prepare() and the next field frame resume it after battle. */
static void player_raider_pause_for_ai_battle(void) {
    if (!player_raider_session || !player_raider.active) return;
    player_raider.actor = NULL;
    player_raider.target = NULL;
    player_raider.map_rejoin_pending = 1;
    player_raider.battle_paused = 1;
    player_raider_pad_dir = 0;
    player_raider_input_ticks = 0;
    player_raider_notice = NULL;
    player_raider_notice_ticks = 0;
    player_raider_role_notice_active = 0;
    port_log("player raider: paused through independent AI Raider battle");
}

/* A Defender in an Inn, Velvet Room, or Submarimon transition cannot host the field actor. Keep the matched
 * transport alive and advertise SAFE so the Raider can resume when the Defender returns to a normal field map. */
static void player_raider_pause_for_safe_area(s32 map) {
    if (player_raider.map == map) {
        player_raider_remove_actor();
        if (player_raider_notice != NULL) raider_notice_stop(&player_raider_notice);
    } else {
        player_raider.actor = NULL;
    }
    player_raider_notice = NULL;
    player_raider_notice_ticks = 0;
    player_raider_role_notice_active = 0;
    player_raider.target = NULL;
    player_raider.active = 0;
    player_raider.age_ticks = 0;
    player_raider.map_rejoin_pending = 1;
    player_raider.battle_paused = 0;
    player_raider_pad_dir = 0;
    player_raider_input_ticks = 0;
    player_raider.map = map;
}

static void player_raider_notice_update(s32 map, s32 frame_ticks) {
    int hold_join_notice_until_spawn_sync;
    int target_map_reached;
    int connecting_to_target;
    if (player_raider_role_notice_active) return;
    if (player_raider_notice != NULL && player_raider.map != map) {
        /* A field transition owns the old heap; discard its notice pointer without touching it. */
        player_raider_notice = NULL;
        player_raider_notice_ticks = 0;
        player_raider_notice_blue = 0;
        player_raider_notice_connecting = 0;
        player_raider_notice_join_prompt = 0;
        player_raider_role_notice_active = 0;
        player_raider_invite_label[0] = '\0';
    }
    hold_join_notice_until_spawn_sync = multiplayer_role_known && !multiplayer_role_defender &&
        multiplayer_matched && multiplayer_remote_spawn_sync_pending;
    target_map_reached = multiplayer_remote_phase == DW3_MP_PHASE_FIELD &&
        (multiplayer_remote_rejoin_map == map ||
         (multiplayer_remote_rejoin_map == RAIDER_MAP_UNUSED && multiplayer_remote_pose_valid &&
          multiplayer_remote_pose.map == map));
    connecting_to_target = hold_join_notice_until_spawn_sync && !target_map_reached;
    /* Keep CONNECTING visible until the local client reaches the Defender map. Only then switch
     * to TARGET FOUND; retain that notice through the first authoritative spawn synchronization. */
    if (player_raider_notice != NULL && hold_join_notice_until_spawn_sync &&
        player_raider_notice_connecting != connecting_to_target) {
        raider_notice_stop(&player_raider_notice);
        player_raider_notice_ticks = 0;
        player_raider_notice_blue = 0;
    }
    if (player_raider_notice == NULL && hold_join_notice_until_spawn_sync) {
        raider_notice_open_variant(&player_raider_notice, &player_raider_notice_ticks,
                                   connecting_to_target ? "CONNECTING TO TARGET" : "TARGET FOUND", 1);
        if (player_raider_notice != NULL) player_raider_notice_connecting = connecting_to_target;
    }
    if (player_raider_notice == NULL) return;
    raider_indicator_draw(player_raider_notice, player_raider_notice_blue);
    if (fieldstg_stage.menu_open || fieldstg_stage.event_running || fieldstg_stage.battle_starting) {
        raider_notice_stop(&player_raider_notice);
        player_raider_notice_ticks = 0;
        player_raider_notice_blue = 0;
        player_raider_notice_connecting = 0;
        player_raider_notice_join_prompt = 0;
        player_raider_invite_label[0] = '\0';
        return;
    }
    raider_notice_run(&player_raider_notice);
    if (player_raider_notice == NULL) {
        player_raider_notice_ticks = 0;
        player_raider_notice_blue = 0;
        player_raider_notice_connecting = 0;
        player_raider_notice_join_prompt = 0;
        player_raider_invite_label[0] = '\0';
        return;
    }
    if (!hold_join_notice_until_spawn_sync) player_raider_notice_ticks -= frame_ticks;
    if (player_raider_notice_ticks <= 0 && !hold_join_notice_until_spawn_sync) {
        raider_notice_stop(&player_raider_notice);
        player_raider_notice_ticks = 0;
        player_raider_notice_blue = 0;
        player_raider_notice_connecting = 0;
        player_raider_notice_join_prompt = 0;
        player_raider_invite_label[0] = '\0';
    }
}

static void player_raider_invite_update(s32 map) {
    char label[64];
    char frame[64];
    const char *confirm_label;
    int available = multiplayer_remote_state_map >= 0 &&
                    multiplayer_remote_phase == DW3_MP_PHASE_FIELD;

    /* Keep the role confirmation banner visible before replacing it with matchmaking/join status. */
    if (player_raider_role_notice_active) return;

    if (player_raider.map != map) {
        /* A map transition replaced the old heap; discard its window without dereferencing it. */
        player_raider_notice = NULL;
        player_raider_notice_ticks = 0;
        player_raider_notice_blue = 0;
        player_raider_notice_connecting = 0;
        player_raider_notice_join_prompt = 0;
        player_raider_invite_label[0] = '\0';
        player_raider.map = map;
    }

    if (available) {
        confirm_label = port_button_label(PORT_BUTTON_CONFIRM);
        if (confirm_label == NULL || confirm_label[0] == '\0') confirm_label = "A";
        snprintf(label, sizeof(label), "PRESS %s TO ENTER WORLD", confirm_label);
    } else if (multiplayer_remote_state_map >= 0) {
        snprintf(label, sizeof(label), "TARGET BUSY - WAIT");
    } else {
        snprintf(label, sizeof(label), "CONNECTING TO TARGET");
    }

    if (player_raider_notice == NULL || strcmp(player_raider_invite_label, label) != 0) {
        if (player_raider_notice != NULL) raider_notice_stop(&player_raider_notice);
        player_raider_notice = NULL;
        player_raider_notice_ticks = 0;
        player_raider_notice_join_prompt = 0;
        raider_notice_open_bottom(&player_raider_notice, &player_raider_notice_ticks, label);
        if (player_raider_notice != NULL) {
            snprintf(player_raider_invite_label, sizeof(player_raider_invite_label), "%s", label);
            player_raider_notice_blue = 1;
            player_raider_notice_join_prompt = 1;
        }
    }
    if (player_raider_notice == NULL) return;
    raider_indicator_draw(player_raider_notice, player_raider_notice_blue);
    raider_notice_run(&player_raider_notice);
    if (player_raider_notice == NULL) {
        player_raider_notice_ticks = 0;
        player_raider_notice_blue = 0;
        player_raider_notice_join_prompt = 0;
        player_raider_invite_label[0] = '\0';
        return;
    }

    if (!available || fieldstg_stage.menu_open || fieldstg_stage.event_running ||
        fieldstg_stage.battle_starting || fieldstg_stage.title_shown || fieldstg_stage.actor_busy ||
        !PAD_PRESSED(13)) return;

    if (dw3_mp_join_frame(frame, sizeof(frame)) < 0 || !dw3_mp_transport_send(frame)) {
        port_log("multiplayer: Raider join confirmation could not be queued; waiting for another press");
        return;
    }

    multiplayer_join_offer_pending = 0;
    multiplayer_join_accepted = 1;
    multiplayer_remote_spawn_sync_pending = 1;
    multiplayer_remote_rejoin_map = multiplayer_remote_state_map;
    multiplayer_remote_rejoin_requested_map = RAIDER_MAP_UNUSED;
    multiplayer_remote_rejoin_pose_ready = multiplayer_remote_target_pose_valid &&
        multiplayer_remote_target_pose.map == multiplayer_remote_state_map;
    port_multiplayer_speed_lock(1);
    def_raider_remote_session(1);
    if (player_raider_notice != NULL) raider_notice_stop(&player_raider_notice);
    player_raider_notice = NULL;
    player_raider_notice_ticks = 0;
    player_raider_notice_blue = 0;
    player_raider_notice_join_prompt = 0;
    player_raider_invite_label[0] = '\0';
    port_log("multiplayer: Raider accepted Defender map 0x%X; entering target world",
             multiplayer_remote_state_map);
}

static void player_raider_end_session(s32 map) {
    multiplayer_stop();
    if (player_raider.map == map) {
        player_raider_remove_actor();
        if (player_raider_notice != NULL) raider_notice_stop(&player_raider_notice);
    }
    else player_raider.actor = NULL;
    player_raider_notice = NULL;
    player_raider_notice_ticks = 0;
    player_raider_session = 0;
    player_raider_pad_dir = 0;
    player_raider_input_ticks = 0;
    player_raider.target = NULL;
    player_raider.active = 0;
    player_raider.map_rejoin_pending = 0;
    player_raider.battle_paused = 0;
    player_raider.map = map;
}

static void raider_start_battle(int player_raider_contact) {
    s16 rolled[3];
    int i;

    raider_pool_build();
    raider_rng_state ^= (u32)(gamestate_data.funcs.get_map != NULL ? gamestate_data.funcs.get_map() : 0);
    raider_rng_state ^= (u32)(raider.age_ticks + 1);
    raider_battle_flag = 1;
    if (player_raider_contact) player_raider_disarm_for_contact_battle();
    else player_raider_pause_for_ai_battle();
    if (player_raider_contact && (raider.active || raider.actor != NULL || ai_raider_notice != NULL)) {
        /* The player-controlled actor initiated this encounter. Preserve an independent AI Raider just as an
         * unrelated target battle would: discard old-heap pointers and rejoin near the target afterward. */
        raider.actor = NULL;
        ai_raider_notice_ticks = 0;
        ai_raider_notice = NULL;
        raider.target = NULL;
        raider.waypoint_valid = 0;
        raider.map_rejoin_pending = raider.active;
        raider.battle_paused = raider.active;
    } else {
        /* AI Raider contact keeps its existing behavior: it owns and ends its own encounter. */
        raider_disarm_for_battle();
    }
    fieldstg_start_battle(RAIDER_BATTLE);
    if (!fieldstg_stage.battle_starting) {
        raider_battle_flag = 0;
        port_log("raider: battle setup failed");
        return;
    }
    memset(records_state.blocked, 0, sizeof(records_state.blocked));
    for (i = 0; i < 3; i++) {
        int pick;
        if (raider_pool_count <= i) {
            rolled[i] = (s16)(i == 0 ? 381 : 382);
        } else {
            pick = raider_pick_random(rolled, i);
            rolled[i] = raider_pool[pick];
        }
        records_state.enemies[i].digimon = rolled[i];
        records_state.enemies[i].level = (s16)(45 + (raider_random_next() % 8));
        records_state.enemies[i].hp = rolled[i] == 312 ? 6000 : 4200;
        records_state.enemies[i].mp = 1200;
        records_state.enemies[i].stat_scale = rolled[i] == 312 ? 24 : 16;
    }
    records_state.stage = RAIDER_BATTLE_STAGE;
    records_state.music = RAIDER_BATTLE_MUSIC;
    /* Do not let the bootstrap battle 1 leak into story/persona/result logic. */
    records_state.battle = RAIDER_BATTLE_SENTINEL;
    records_state.first_strike_chance = 0;
    records_state.battle_kind = 5;
    records_state.has_prize = 0;
    records_state.blocked[11] = 1; /* neither side can flee this challenge */
    port_log("raider: contact; battle pack %d/%d/%d, escape blocked", rolled[0], rolled[1], rolled[2]);
}

void def_raider_frame(void) {
    FieldstgActor *player;
    s32 map;
    s32 frame_ticks;

    if (!raider_enabled() || gamestate_data.funcs.get_map == NULL) return;
    if (raider_suppressed_by_player_raider()) {
        raider_suppress_for_player_raider(gamestate_data.funcs.get_map());
        return;
    }
    if (fieldstg_stage.menu_open || fieldstg_stage.event_running || fieldstg_stage.battle_starting
        || fieldstg_stage.title_shown || fieldstg_stage.actor_busy) {
        return;
    }
    /* Pause the global five-minute clock through a normal battle and any
     * floating Rush results panel. Resume only after the field is interactive. */
    if (raider.battle_paused) {
        if (def_rush_panel_up()) {
            return;
        }
        raider.battle_paused = 0;
        port_log("raider: global clock resumed after battle (age=%d/%d)",
                 raider.age_ticks, raider_lifetime_ticks());
    }
    map = gamestate_data.funcs.get_map();
    if (raider_velvet_blocked(map)) {
        raider_suppress_velvet(map);
        return;
    }
    player = (FieldstgActor *)heap_objects.find(5, -1, 0);
    if (player == NULL) {
        return;
    }
    /* Breadcrumbs are map-local. Preserve the current-map trail until the Raider appears,
     * but discard it before recording the first point on a newly loaded map. */
    if (raider.map != RAIDER_MAP_UNUSED && raider.map != map) {
        raider_route_reset(player);
    }
    if (raider_frame_probe_count++ < 3) {
        port_log("raider: frame active map=0x%X player=%d,%d key1=0x%X interval=%d/%d active=%d",
                 map, player->pixel_pos.x, player->pixel_pos.y, player->base.key1,
                 raider.interval_ticks, raider_interval_ticks(), raider.active);
    }
    /* Actor 0x147 is the Submarimon riding form. Do not spawn or pursue on the
     * vehicle; the next normal field actor frame may resume the timer safely. */
    if (player->base.key1 == 0x147) {
        def_raider_submarimon_warp();
        return;
    }
    raider.target = player;
    frame_ticks = gfx_module.funcs.get_frame_ticks();
    raider_route_update(raider.actor, player);
    /* The challenge lifetime belongs to the invasion, not to a particular map actor. Tick it
     * before the inn/map early returns so map transitions and safe rooms cannot reset or freeze
     * the three-minute window. */
    if (raider.active && frame_ticks > 0) {
        raider.age_ticks += frame_ticks;
        if (raider.age_ticks >= raider_lifetime_ticks()) {
            port_log("raider: challenge window expired");
            raider_end();
            return;
        }
    }
    if (ai_raider_notice != NULL && raider.map != map) {
        /* FIELDSTG may have replaced the heap before this callback gets to the
         * map bookkeeping below. Drop the old notice pointer first. */
        ai_raider_notice = NULL;
        ai_raider_notice_ticks = 0;
    }
    if (ai_raider_notice != NULL) {
        raider_indicator_draw(ai_raider_notice, 0);
        if (fieldstg_stage.menu_open || fieldstg_stage.event_running || fieldstg_stage.battle_starting) {
            raider_notice_stop(&ai_raider_notice);
        } else {
            raider_notice_run(&ai_raider_notice);
            if (ai_raider_notice == NULL) {
                ai_raider_notice_ticks = 0;
            } else {
                ai_raider_notice_ticks -= frame_ticks;
            }
            if (ai_raider_notice == NULL || ai_raider_notice_ticks <= 0) {
                if (ai_raider_notice != NULL) {
                    raider_notice_stop(&ai_raider_notice);
                }
                ai_raider_notice = NULL;
            }
        }
    }
    if (frame_ticks > 0 && raider.interval_ticks < raider_interval_ticks()) {
        raider.interval_ticks += frame_ticks;
        if (raider.interval_ticks > raider_interval_ticks()) {
            raider.interval_ticks = raider_interval_ticks();
        }
    }
    if (raider.map != map) {
        if (raider.active) {
            port_log("raider: following player to map 0x%X", map);
        }
        raider.map_rejoin_pending = raider.active;
        raider.actor = NULL; /* FIELDSTG replaced its object heap during the map transition. */
        /* The alert belongs to the previous field heap as well; never try to run
         * that stale message object after a map load. */
        ai_raider_notice = NULL;
        ai_raider_notice_ticks = 0;
        raider.map = map;
    }
    if (port_inn_save_screen(map) != 0) {
        if (!raider.inn_suppressed) {
            raider.inn_suppressed = 1;
        if (raider.active || raider.actor != NULL || ai_raider_notice != NULL) {
                port_log("raider: inn safe room; invasion removed, cooldown restarted");
                raider_end();
                raider.interval_ticks = 0;
            }
        }
        return;
    }
    /* Leaving an inn does not force an encounter. The interval clock continued
     * while inside, so spawn immediately only if the five-minute cooldown has
     * already completed; otherwise wait for its remaining time. */
    if (raider.inn_suppressed) {
        raider.inn_suppressed = 0;
        port_log("raider: inn exit; cooldown=%d/%d", raider.interval_ticks, raider_interval_ticks());
    }
    if (!raider.active) {
        if (raider.spawned_once && raider.interval_ticks < raider_interval_ticks()) {
            return;
        }
        raider.active = 1;
        raider.age_ticks = 0;
        raider.interval_ticks = 0;
        raider.spawned_once = 1;
    }
    if (raider.actor == NULL) {
        if (!raider_spawn(player, map, raider.map_rejoin_pending)) {
            /* A rejoin can briefly have no free VRAM slot or no valid entrance
             * tile while FIELDSTG finishes loading. Keep the invasion alive and
             * retry next frame instead of silently converting it into a 20-minute
             * cooldown. */
            if (raider.map_rejoin_pending) {
                port_log("raider: rejoin spawn deferred on map 0x%X", map);
                return;
            }
            raider.active = 0;
            return;
        }
        raider.map_rejoin_pending = 0;
    }
    /* FIELDSTG normally updates actors through FieldstgManagerData.actors/party children. The
     * Raider is created independently, so explicitly run its actor object once each field frame;
     * otherwise it stays in INIT forever and never loads frames or queues its draw callback. */
    raider.actor = (FieldstgActor *)heap_objects.try_run((Object *)raider.actor);
    if (raider.actor == NULL) {
        raider.active = 0;
        return;
    }
    if (raider.actor->base.state != OBJECT_STATE_RUN && raider_state_probe_count < 12) {
        raider_state_probe_count++;
        port_log("raider actor wait: state=%d sprite=%08X loading=%d frame=%08X size=%dx%d pos=%d,%d",
                 raider.actor->base.state, (u32)raider.actor->sprite_file,
                 cdload_module.is_loading(raider.actor->sprite_file >> 16),
                 raider.actor->frame_file, raider.actor->frame_w, raider.actor->frame_h,
                 raider.actor->pixel_pos.x, raider.actor->pixel_pos.y);
    } else if (raider.actor->base.state == OBJECT_STATE_RUN && raider_run_probe_count < 2) {
        raider_run_probe_count++;
        port_log("raider actor running: sprite=%08X frame=%08X size=%dx%d pos=%d,%d vram=%d,%d",
                 (u32)raider.actor->sprite_file, raider.actor->frame_file,
                 raider.actor->frame_w, raider.actor->frame_h,
                 raider.actor->pixel_pos.x, raider.actor->pixel_pos.y,
                 raider.actor->vram->image_x, raider.actor->vram->image_y);
    }
    if (raider.chase_delay_ticks > 0) {
        raider.chase_delay_ticks -= frame_ticks;
        if (raider.chase_delay_ticks < 0) raider.chase_delay_ticks = 0;
    }
    if (raider.chase_delay_ticks == 0 &&
        abs(player->pixel_pos.x - raider.actor->pixel_pos.x) <= 20 &&
        abs(player->pixel_pos.y - raider.actor->pixel_pos.y) <= 20) {
        /* If both actors contact on this tick, the AI encounter owns this battle. The independent player session
         * suspends its field actor and resumes after the battle instead of being folded into AI state. */
        raider_start_battle(0);
    }
}

/* Runs after the AI Raider frame on the same Windows/Android FIELDSTG camera tick. Only the target player's map and
 * collision world are authoritative; the Raider client supplies a direction and receives a mirrored pose separately. */
void def_player_raider_frame(void) {
    FieldstgActor *player;
    s32 map, frame_ticks;

    multiplayer_boot();
    multiplayer_poll();
    multiplayer_transition_loading_boost_update();
    if (gamestate_data.funcs.get_map == NULL) return;
    map = gamestate_data.funcs.get_map();
    if (multiplayer_defender_safe_cancel_pending && !fieldstg_stage.event_running &&
        !fieldstg_stage.battle_starting && !fieldstg_stage.actor_busy) {
        /* The Submarimon warp has finished replacing its field heap. Clear any surviving proxy without
         * touching an actor pointer from the previous map. */
        multiplayer_field_disconnect_cleanup("Defender Submarimon hunt cancellation");
        multiplayer_defender_safe_cancel_pending = 0;
        port_log("multiplayer: cleared Raider ghost after Submarimon hunt cancellation");
    }
    if (multiplayer_field_peer_disconnect_cleanup_pending) {
        /* The field heap is live again. Remove any stale field actor, end the old
         * pairing, then let a Raider complete its saved-origin return below. */
        multiplayer_field_disconnect_cleanup("battle peer disconnect; FIELDSTG resumed");
        multiplayer_raider_request_origin_return("peer disconnected during battle");
        multiplayer_stop();
    }
    if (multiplayer_raider_restore_origin(map)) return;
    /* L2 selects the multiplayer role only during normal field play. */
    if (PAD_PRESSED(8) && multiplayer_role_can_toggle() && !fieldstg_stage.menu_open &&
        !fieldstg_stage.event_running && !fieldstg_stage.battle_starting && !fieldstg_stage.title_shown &&
        !fieldstg_stage.actor_busy)
        multiplayer_role_toggle(map);
    if (player_raider_role_notice_active) {
        frame_ticks = gfx_module.funcs.get_frame_ticks();
        if (player_raider.map != map || player_raider_notice == NULL) {
            player_raider_notice = NULL; /* field heap changed; do not touch the old window */
            player_raider_notice_ticks = 0;
            player_raider_role_notice_active = 0;
        } else if (fieldstg_stage.menu_open || fieldstg_stage.event_running || fieldstg_stage.battle_starting) {
            raider_notice_stop(&player_raider_notice);
            player_raider_notice_ticks = 0;
            player_raider_role_notice_active = 0;
        } else {
            raider_indicator_draw(player_raider_notice, player_raider_notice_blue);
            raider_notice_run(&player_raider_notice);
            player_raider_notice_ticks -= frame_ticks;
            if (player_raider_notice == NULL || player_raider_notice_ticks <= 0) {
                if (player_raider_notice != NULL) raider_notice_stop(&player_raider_notice);
                player_raider_notice_ticks = 0;
                player_raider_notice_blue = 0;
                player_raider_notice_connecting = 0;
                player_raider_notice_join_prompt = 0;
                player_raider_role_notice_active = 0;
            }
        }
    }
    if (multiplayer_battle_setup) {
        player_raider_pad_dir = 0;
        player_raider_input_ticks = 0;
        player_raider.battle_paused = 1;
        if (player_raider.actor != NULL) fieldstg_actor_set_move(player_raider.actor, 0);
        multiplayer_battle_setup_update(map);
        if (multiplayer_battle_setup) return;
    }
    if (!multiplayer_role_defender && multiplayer_join_offer_pending) {
        player_raider_invite_update(map);
        return;
    }
    if (!player_raider_session) {
        if (multiplayer_role_defender && multiplayer_matched) {
            FieldstgActor *local_player = (FieldstgActor *)heap_objects.find(5, -1, 0);
            Dw3MpRaidPhase phase = DW3_MP_PHASE_FIELD;
            if (fieldstg_stage.battle_starting) phase = DW3_MP_PHASE_BATTLE;
            else if (fieldstg_stage.menu_open || fieldstg_stage.event_running ||
                     fieldstg_stage.title_shown || fieldstg_stage.actor_busy)
                phase = DW3_MP_PHASE_TRANSITION;
            else if (raider_velvet_blocked(map) || port_inn_save_screen(map) != 0 ||
                     (local_player != NULL && local_player->base.key1 == 0x147))
                phase = DW3_MP_PHASE_SAFE;
            multiplayer_send_state(map, phase);
        }
        if (!multiplayer_role_defender) multiplayer_transition_loading_boost_set(0);
        multiplayer_restore_local_raider_avatar();
        if (player_raider.actor != NULL) {
            if (player_raider.map == map) player_raider_remove_actor();
            else player_raider.actor = NULL; /* the field transition already freed the old heap */
        }
        if (!multiplayer_role_defender && multiplayer_started && !multiplayer_matched &&
            !fieldstg_stage.menu_open && !fieldstg_stage.event_running &&
            !fieldstg_stage.battle_starting && !fieldstg_stage.title_shown && !fieldstg_stage.actor_busy) {
            player_raider_invite_update(map);
        } else if (player_raider_notice != NULL) {
            if (player_raider.map == map) raider_notice_stop(&player_raider_notice);
            player_raider_notice = NULL;
            player_raider_notice_ticks = 0;
        }
        player_raider.active = 0;
        player_raider.target = NULL;
        player_raider.map_rejoin_pending = 0;
        player_raider.battle_paused = 0;
        player_raider_pad_dir = 0;
        player_raider_input_ticks = 0;
        return;
    }
    if (fieldstg_stage.menu_open || fieldstg_stage.event_running || fieldstg_stage.battle_starting ||
        fieldstg_stage.title_shown || fieldstg_stage.actor_busy) {
        if (multiplayer_role_defender && multiplayer_matched) {
            multiplayer_send_state(map, fieldstg_stage.battle_starting ? DW3_MP_PHASE_BATTLE : DW3_MP_PHASE_TRANSITION);
        }
        return;
    }
    if (!multiplayer_role_defender && multiplayer_remote_phase != DW3_MP_PHASE_FIELD) return;

    player = (FieldstgActor *)heap_objects.find(5, -1, 0);
    if (player == NULL) return;
    if (!multiplayer_role_defender && multiplayer_matched && player_raider_session &&
        !multiplayer_raider_origin_valid)
        multiplayer_raider_capture_origin(map);
    if (multiplayer_role_defender && multiplayer_matched && !multiplayer_battle_engine_active &&
        !multiplayer_battle_setup && !multiplayer_battle_result_route_pending &&
        !multiplayer_battle_close_pending &&
        (port_inn_save_screen(map) != 0 || player->base.key1 == 0x147)) {
        const char *reason = port_inn_save_screen(map) != 0
            ? "Defender entered Inn; canceling Player Raider hunt"
            : "Defender boarded Submarimon; canceling Player Raider hunt";
        /* This is a field-only end: disconnecting the Defender causes the existing server/client
         * peer-disconnect path to return the Raider to its saved origin. */
        multiplayer_defender_safe_requeue_blocked = 1;
        multiplayer_field_disconnect_cleanup(reason);
        multiplayer_stop();
        port_log("multiplayer: hunt canceled; Raider peer will return to origin");
        return;
    }
    if (multiplayer_role_defender &&
        (raider_velvet_blocked(map) || port_inn_save_screen(map) != 0 || player->base.key1 == 0x147)) {
        if (multiplayer_matched &&
            (multiplayer_last_state_map != map || multiplayer_last_state != DW3_MP_PHASE_SAFE))
            port_log("player raider: suspending in safe area or Submarimon transition on map 0x%X", map);
        multiplayer_send_state(map, DW3_MP_PHASE_SAFE);
        player_raider_pause_for_safe_area(map);
        return;
    }
    frame_ticks = gfx_module.funcs.get_frame_ticks();
    if (player_raider.map != map) {
        /* The field map loader has already replaced the heap. Drop the old map's notice pointer before
         * any Raider-side banner can be created or run on the new heap. */
        player_raider_notice = NULL;
        player_raider_notice_ticks = 0;
        player_raider_notice_join_prompt = 0;
        player_raider_invite_label[0] = '\0';
        player_raider_notice_blue = 0;
        if (player_raider.active) {
            player_raider.map_rejoin_pending = 1;
            port_log("player raider: target changed to map 0x%X; rejoin near target", map);
        }
        player_raider.actor = NULL;
        player_raider.target = NULL;
        player_raider_pad_dir = 0;
        player_raider_input_ticks = 0;
        player_raider.map = map;
    }
    if (!multiplayer_role_defender) {
        if (multiplayer_remote_rejoin_map == map) {
            /* Wait for the authoritative post-spawn pose so this local avatar uses the exact Red Ghost spawn. */
            multiplayer_transition_loading_boost_set(0);
            multiplayer_remote_spawn_sync_pending = 1;
        } else if (multiplayer_remote_rejoin_map >= 0) {
            if (multiplayer_remote_rejoin_pose_ready &&
                multiplayer_remote_rejoin_requested_map != multiplayer_remote_rejoin_map) {
                multiplayer_remote_rejoin_requested_map = multiplayer_remote_rejoin_map;
                multiplayer_remote_spawn_sync_pending = 1;
                multiplayer_restore_local_raider_avatar();
                multiplayer_transition_loading_boost_set(1);
                port_log("multiplayer: Raider teleporting to Defender map 0x%X at %d,%d",
                         multiplayer_remote_rejoin_map, multiplayer_remote_target_pose.x,
                         multiplayer_remote_target_pose.y);
                fieldstg_goto_map(multiplayer_remote_rejoin_map, -1,
                                  multiplayer_remote_target_pose.x << 8,
                                  multiplayer_remote_target_pose.y << 8,
                                  multiplayer_remote_target_pose.direction);
            } else {
                /* Do not reuse the old map actor while FIELDSTG is loading the paired map or awaiting its pose. */
                multiplayer_restore_local_raider_avatar();
                fieldstg_actor_set_move(player, 0);
            }
            /* Keep the connection status visible even if map state arrived before the local Raider avatar was set up. */
            player_raider_notice_update(map, frame_ticks);
            return;
        }
    }
    if (!multiplayer_role_defender) {
        multiplayer_use_local_raider_avatar(player, map);
        multiplayer_remote_target_update(player, map);
    }

    multiplayer_battle_rearm_if_separated(player, map);

    player_raider_notice_update(map, frame_ticks);
    if (player_raider.battle_paused) {
        if (def_rush_panel_up()) return;
        player_raider.battle_paused = 0;
    }
    if (player_raider.active && frame_ticks > 0) {
        player_raider.age_ticks += frame_ticks;
        if (player_raider.age_ticks >= raider_lifetime_ticks()) {
            port_log("player raider: invasion lifetime expired; disconnecting");
            multiplayer_raider_request_origin_return("local invasion lifetime expired");
            def_raider_remote_session(0);
            player_raider_end_session(map);
            return;
        }
    }
    /* Player Raiders have no spawn cooldown. Once matched and the Defender is back
     * on a normal field, activate immediately and retry a deferred actor spawn. */
    if (!player_raider.active) {
        player_raider.active = 1;
        player_raider.age_ticks = 0;
    }
    if (multiplayer_role_defender) {
        multiplayer_send_state(map, DW3_MP_PHASE_FIELD);
    }
    /* Send controller input before attempting the local visual proxy. A full sprite VRAM map on the Raider client
     * must not prevent the authoritative Defender actor from receiving movement. */
    if (!multiplayer_role_defender && multiplayer_started && multiplayer_matched) {
        s32 direction = (pad_state.get_held(0) >> 4) & 0xF;
        char input[96];
        multiplayer_latest_input_direction = direction;
        def_raider_remote_input(direction);
        {
            uint32_t sequence = multiplayer_next_input_sequence;
            if (dw3_mp_input_frame(sequence, direction, input, sizeof(input)) >= 0) {
                Uint64 sent_ms = SDL_GetTicks();
                if (dw3_mp_transport_send_movement(input)) {
                    multiplayer_input_history_record(sequence, sent_ms, map, direction);
                    multiplayer_latest_input_sequence = sequence;
                    multiplayer_next_input_sequence++;
                }
            }
        }
    }
    if (multiplayer_role_defender && player_raider.actor == NULL) {
        if (!player_raider_spawn(player, map, player_raider.map_rejoin_pending)) {
            player_raider.map_rejoin_pending = 1;
            port_log("player raider: spawn deferred on map 0x%X; will retry", map);
            return;
        }
        player_raider.map_rejoin_pending = 0;
    }
    player_raider.target = player;
    if (multiplayer_role_defender) {
        player_raider.actor = (FieldstgActor *)heap_objects.try_run((Object *)player_raider.actor);
        if (player_raider.actor == NULL) {
            player_raider.active = 0;
            return;
        }
        multiplayer_send_pose(player_raider.actor, map);
    } else {
        Uint64 now_ms = SDL_GetTicks();
        uint32_t ack_lag = multiplayer_latest_input_sequence - multiplayer_remote_pose.ack;
        int ack_recent = multiplayer_latest_input_sequence != 0 &&
                         multiplayer_remote_pose.has_ack && ack_lag <= MULTIPLAYER_INPUT_HISTORY_SIZE;
        int pose_fresh = multiplayer_remote_pose_valid &&
                         multiplayer_remote_pose.map == map &&
                         now_ms - multiplayer_remote_pose.received_ms <= MULTIPLAYER_TARGET_STALE_MS;
        s32 authority_x = pose_fresh ? multiplayer_remote_pose.x : player->pixel_pos.x;
        s32 authority_y = pose_fresh ? multiplayer_remote_pose.y : player->pixel_pos.y;
        s32 sampled_authority_x, sampled_authority_y;
        s32 visual_target_x = multiplayer_raider_visual_valid
            ? multiplayer_raider_visual_x : player->pixel_pos.x;
        s32 visual_target_y = multiplayer_raider_visual_valid
            ? multiplayer_raider_visual_y : player->pixel_pos.y;
        s32 ack_direction = 0;
        s32 defender_gap = -1;
        s32 lead_cap = MULTIPLAYER_RAIDER_VISUAL_BASE_LEAD;
        int replay_used = 0;
        int input_tail = 0;
        int visual_updated = 0;
        /* Keep the projected sample for stream/history validation, but anchor the local
         * rendered prediction to the exact latest pose used by the FIELDSTG actor. */
        int have_authority_sample = pose_fresh &&
            multiplayer_remote_pose_sample(map, now_ms, &sampled_authority_x,
                                           &sampled_authority_y);

        if (pose_fresh && have_authority_sample && multiplayer_remote_pose.has_ack) {
            s32 network_lead_cap = multiplayer_raider_visual_network_lead_cap(ack_lag);
            lead_cap = multiplayer_raider_visual_lead_cap(map, now_ms, authority_x,
                                                          authority_y, network_lead_cap,
                                                          &defender_gap);
        }
        /* A stale target uses a half-sized prediction envelope. A fresh sample lets the
         * cap grow with network backlog while still tapering to zero near contact. */
        multiplayer_raider_visual_render_cap = lead_cap;

        if (pose_fresh && multiplayer_remote_pose.has_ack &&
            (ack_recent || (multiplayer_remote_spawn_sync_pending && multiplayer_latest_input_sequence == 0))) {
            if (multiplayer_remote_spawn_sync_pending && have_authority_sample) {
                multiplayer_raider_visual_reset(map, authority_x, authority_y);
                visual_target_x = authority_x;
                visual_target_y = authority_y;
                player->dir = multiplayer_remote_pose.direction;
                multiplayer_remote_spawn_sync_pending = 0;
                multiplayer_input_history_prediction_clear();
                if (multiplayer_remote_rejoin_map == map) {
                    multiplayer_remote_rejoin_map = RAIDER_MAP_UNUSED;
                    multiplayer_remote_rejoin_requested_map = RAIDER_MAP_UNUSED;
                    multiplayer_remote_rejoin_pose_ready = 0;
                }
                port_log("multiplayer: Raider spawn synchronized to Defender actor at %d,%d on map 0x%X",
                         authority_x, authority_y, map);
            } else if (ack_recent) {
                size_t ack_index = multiplayer_remote_pose.ack % MULTIPLAYER_INPUT_HISTORY_SIZE;
                uint32_t predicted_sequence = multiplayer_last_prediction_sequence;
                int horizon_valid = predicted_sequence >= multiplayer_remote_pose.ack &&
                    predicted_sequence <= multiplayer_latest_input_sequence &&
                    multiplayer_latest_input_sequence - predicted_sequence <= MULTIPLAYER_INPUT_HISTORY_SIZE;
                if (multiplayer_input_history[ack_index].valid &&
                    multiplayer_input_history[ack_index].sequence == multiplayer_remote_pose.ack &&
                    multiplayer_input_history[ack_index].input_map == map)
                    ack_direction = multiplayer_input_history[ack_index].direction;
                if (have_authority_sample && horizon_valid &&
                    multiplayer_replay_pending_inputs(player, map, &multiplayer_remote_pose,
                                                      predicted_sequence, &visual_target_x,
                                                      &visual_target_y)) {
                    /* Keep FIELDSTG collision and contact at authority; only drawing and camera
                     * receive the bounded lead, tapered by the fresh Defender proxy distance. */
                    if (multiplayer_latest_input_sequence > predicted_sequence) {
                        uint32_t tail_count = multiplayer_latest_input_sequence - predicted_sequence;
                        s32 tail_x, tail_y;
                        if (tail_count <= MULTIPLAYER_RAIDER_VISUAL_INPUT_TAIL_MAX &&
                            multiplayer_raider_visual_input_tail(player, map,
                                visual_target_x, visual_target_y, predicted_sequence + 1,
                                multiplayer_latest_input_sequence, &tail_x, &tail_y)) {
                            visual_target_x = tail_x;
                            visual_target_y = tail_y;
                            input_tail = 1;
                        } else if (multiplayer_latest_input_direction != 0 &&
                                   multiplayer_raider_visual_input_step(player,
                                       visual_target_x, visual_target_y,
                                       multiplayer_latest_input_direction, &tail_x, &tail_y)) {
                            visual_target_x = tail_x;
                            visual_target_y = tail_y;
                            input_tail = 1;
                        }
                    }
                    multiplayer_raider_visual_update(map, authority_x, authority_y,
                                                      visual_target_x, visual_target_y, now_ms, 0,
                                                      lead_cap);
                    replay_used = 1;
                    visual_updated = 1;
                } else if (!multiplayer_raider_visual_valid && have_authority_sample) {
                    multiplayer_raider_visual_reset(map, authority_x, authority_y);
                    visual_updated = 1;
                }
            }
        }
        if (have_authority_sample && !visual_updated) {
            if (!multiplayer_raider_visual_valid)
                multiplayer_raider_visual_reset(map, authority_x, authority_y);
            else if (multiplayer_latest_input_direction != 0) {
                s32 predicted_x, predicted_y;
                if (multiplayer_raider_visual_input_step(player,
                        multiplayer_raider_visual_x, multiplayer_raider_visual_y,
                        multiplayer_latest_input_direction, &predicted_x, &predicted_y)) {
                    multiplayer_raider_visual_update(map, authority_x, authority_y,
                                                      predicted_x, predicted_y, now_ms, 0,
                                                      lead_cap);
                    input_tail = 1;
                }
            } else
                multiplayer_raider_visual_update(map, authority_x, authority_y,
                                                  authority_x, authority_y, now_ms, 0,
                                                  lead_cap);
        }
        if (have_authority_sample) {
            player->pixel_pos.x = multiplayer_remote_pose.x;
            player->pixel_pos.y = multiplayer_remote_pose.y;
            player->pos.x = player->pixel_pos.x << 8;
            player->pos.y = (player->pixel_pos.y << 8) + player->climb_height;
            if (!multiplayer_raider_visual_valid)
                multiplayer_raider_visual_reset(map, authority_x, authority_y);
        }
        if (multiplayer_last_raider_prediction_diag_ms == 0 ||
            now_ms - multiplayer_last_raider_prediction_diag_ms >= 2000) {
            s32 shown_x = player->pixel_pos.x;
            s32 shown_y = player->pixel_pos.y;
            if (multiplayer_raider_visual_valid)
                multiplayer_clamp_visual_lead(multiplayer_raider_visual_x,
                                              multiplayer_raider_visual_y,
                                              player->pixel_pos.x, player->pixel_pos.y,
                                              multiplayer_raider_visual_render_cap,
                                              &shown_x, &shown_y);
            port_log("multiplayer: Raider split pose authority=%d,%d visual=%d,%d offset=%d,%d lead_cap=%d defender_gap=%d replay=%d input_tail=%d age=%u ack_lag=%u input=%d ack_input=%d stale=%d rtt=%u ms",
                     player->pixel_pos.x, player->pixel_pos.y, shown_x, shown_y,
                     shown_x - player->pixel_pos.x, shown_y - player->pixel_pos.y,
                     lead_cap, defender_gap, replay_used, input_tail,
                     multiplayer_remote_pose_valid
                         ? (u32)(now_ms - multiplayer_remote_pose.received_ms) : 0xFFFFFFFFu,
                     ack_lag, multiplayer_latest_input_direction, ack_direction,
                     !pose_fresh, multiplayer_rtt_ms);
            multiplayer_last_raider_prediction_diag_ms = now_ms;
        }
    }

    /* Consume the received direction after FIELDSTG has run the actor. At fast-forward rates,
     * frame_ticks can equal or exceed the short input lease (for example 8 ticks at 8x); consuming
     * it before try_run would clear the direction before the actor gets a movement update. */
    if (player_raider_input_ticks > 0 && frame_ticks > 0) {
        player_raider_input_ticks -= frame_ticks;
        if (player_raider_input_ticks < 0) player_raider_input_ticks = 0;
    }
    if (player_raider.chase_delay_ticks > 0) {
        player_raider.chase_delay_ticks -= frame_ticks;
        if (player_raider.chase_delay_ticks < 0) player_raider.chase_delay_ticks = 0;
    }
    if (multiplayer_role_defender && multiplayer_started && multiplayer_matched &&
        multiplayer_join_accepted && !multiplayer_battle_setup && !multiplayer_battle_handshake_complete &&
        !multiplayer_battle_engine_active && player_raider.actor != NULL && player_raider.map == map &&
        player_raider.chase_delay_ticks == 0 &&
        abs(player->pixel_pos.x - player_raider.actor->pixel_pos.x) <= 20 &&
        abs(player->pixel_pos.y - player_raider.actor->pixel_pos.y) <= 20) {
        multiplayer_battle_begin_setup(0, map, 0, 0);
        port_log("player raider: authoritative contact; starting PvP offer/roster handshake map=0x%X", map);
    }
}
