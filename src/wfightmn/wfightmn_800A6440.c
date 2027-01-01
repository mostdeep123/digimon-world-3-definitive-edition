#define WFIGHTMN_CAP_DAMAGE_DEFINED /* its definition takes an s32 count (include/wfightmn.h) */
#include "common.h"
#include "object.h"
#include "heap.h"
#include "gfx.h"
#include "sound.h"
#include "pad.h"
#include "gamestate.h"
#include "records.h"
#include "overlay_common.h"
#include "fightstg.h"

#ifdef PC_PORT
extern s32 fightstg_events_peek_next(s32 *side, s32 *member, s32 *context);
extern int def_raider_battle_active(void);
extern void def_raider_battle_end(void);
extern int def_multiplayer_battle_frame(void);
extern int def_multiplayer_battle_abort_event_needed(void);
extern int def_multiplayer_battle_disconnect_expired(void);
extern s32 def_multiplayer_battle_timeout_map(void);
extern int def_multiplayer_battle_is_pvp(void);
extern int def_multiplayer_battle_remote_equipment(int member, int slot);
extern int def_multiplayer_battle_waiting_for_turn(void);
extern int def_multiplayer_battle_consume_local_turn_timeout(void);
extern int def_multiplayer_battle_waiting_for_authoritative_turn(void);
extern int def_multiplayer_battle_local_is_raider(void);
extern int def_multiplayer_battle_contact_map(void);
extern int def_multiplayer_battle_before_event(int next_event_type, int next_event_side,
                                               int next_event_member, int next_event_context);
extern void def_multiplayer_battle_after_event_take(int *event_type);
extern void def_multiplayer_battle_after_event_complete(int event_type, int event_side,
                                                        int event_member, int event_context, int event_amount);
extern void def_multiplayer_battle_ko_message_complete(int event_side, int event_member);
extern int def_multiplayer_battle_ko_switch_ready(int event_side, int event_member);
extern int def_multiplayer_battle_passive_regen_amount(int event_side, int event_member,
                                                       int event_context, int *amount);
extern int def_multiplayer_battle_submit_command(int *command, int *arg, int *arg2, int *team_tech);
extern void def_multiplayer_battle_begin_forced_switch(void);
extern int def_multiplayer_battle_submit_forced_switch(int slot, int species);
extern void def_multiplayer_battle_wait_for_forced_switch(void);
extern int def_multiplayer_battle_take_forced_switch(int *slot, int *species);
extern void def_multiplayer_battle_end_forced_switch(void);
extern int def_multiplayer_battle_result_ready(void);
extern int def_multiplayer_battle_result_local(void);
extern void def_fieldstg_ghost_reset(void);
extern void def_raider_reset(void);
extern int def_multiplayer_battle_waiting_for_authoritative_result(void);
extern void def_multiplayer_battle_publish_result(int result);
extern void def_multiplayer_battle_apply_local_roster(void);
extern int def_multiplayer_battle_debug_is_party_member(int member);
extern int def_multiplayer_battle_return_raider_to_origin(void);
extern void def_multiplayer_battle_finish(void);
#endif

/* WFIGHTMN: the battle overlay FIGHTSTG loads (file 0x208) for a normal battle. Its main object
 * (wfightmn_main_update) sets the battle up, then runs FIGHTSTG's event queue (fightstg_events): one
 * handler per event type (wfightmn_handlers). */

/* FIGHTSTG's command menu (fightstg_command_create; fightstg_8008D3B4.c's FightstgCommand), the part used here. */
typedef struct FightstgCommand {
    /* 0x00 */ Object base;
    /* 0x50 */ s32 last;
    /* 0x54 */ s32 member_sel;
    /* 0x58 */ s32 choice;
    /* 0x5C */ s32 command; /* the command chosen: 0..6 */
    /* 0x60 */ s32 arg; /* its member */
    /* 0x64 */ s32 arg2; /* its target, item or Digimon */
    /* 0x68 */ s32 team_tech;
} FightstgCommand; /* size 0x6C */

/* FIGHTSTG's message box (fightstg_message_create; fightstg_8008D3B4.c's FightstgMessage), the part used here. */
typedef struct FightstgMessage {
    /* 0x00 */ Object base;
    /* 0x50 */ u8 unk_50[0x5C];
    /* 0xAC */ void (*show)(struct FightstgMessage *obj, s32 count, s32 *args); /* fightstg_message_show: shows a message */
    /* 0xB0 */ void (*close)(struct FightstgMessage *obj); /* fightstg_message_close */
} FightstgMessage; /* size 0xB4 */

/* FIGHTSTG's model scene (fightstg_entrance_create; fightstg_80086A00.c's FightstgEntrance), the part used here. */
typedef struct FightstgEntrance {
    /* 0x00 */ Object base;
    /* 0x50 */ s32 done; /* done */
} FightstgEntrance;

/* What the main object waits for (WfightmnMainData.wait): a message box, a scene, a script or a fade. */
typedef union WfightmnWait {
    Object *obj;
    FightstgMessage *msg;
    FightstgEntrance *scene;
    FightstgScript *script;
    Fade *fade;
} WfightmnWait;

/* wfightmn_main_update's object (on the object list as 0xC): base.step is the state (0: take the next event,
 * 1: pick its handler, 2: wait for data->wait, 3..26: the handlers in wfightmn_handlers), base.substep a handler's step. */
typedef struct WfightmnMain {
    /* 0x00 */ Object base;
    /* 0x50 */ s32 msg_args[8]; /* a message's arguments (wait.msg->show) */
    /* 0x70 */ s32 status_sound; /* the status sound is playing */
} WfightmnMain; /* size 0x74 */

/* Its data block (base.children): FIGHTSTG's objects it creates. */
typedef struct WfightmnMainData {
    /* 0x00 */ Object *loader; /* the loader (wfightmn_loader_create) */
    /* 0x04 */ FightstgCommand *command; /* the command menu */
    /* 0x08 */ FightstgCamera *camera; /* the camera */
    /* 0x0C */ FightstgLighting *lighting; /* the lighting */
    /* 0x10 */ FightstgStage *stage;  /* the stage */
    /* 0x14 */ FightstgSlots *slots;  /* the models */
    /* 0x18 */ Object *intro_camera; /* the camera sequence (fightstg_intro_camera_create) */
    /* 0x1C */ WfightmnWait wait;
} WfightmnMainData; /* size 0x20 */

/* FIGHTSTG functions this overlay calls. FIGHTSTG's own files define several as void: they leave their object in
 * v0, which this overlay keeps (on the host they return it: OBJECT_V0, FINDINGS 8). */
FightstgCommand *fightstg_command_create();
FightstgCamera *fightstg_camera_create(s32 layer);
FightstgStage *fightstg_stage_create(s32 stage, s32 frames);
FightstgSlots *fightstg_slots_create(void);
FightstgLighting *fightstg_lights_create(s32 layer);
Object *fightstg_intro_camera_create(void);
void fightstg_events_add_party_turn(s32 delay);
void fightstg_events_start_regen(u8 side, s32 member, s32 arg2);
int fightstg_command_set_phase(s32 phase);
s32 fightstg_command_is_open();
FightstgEntrance *fightstg_entrance_create(s32 id, s32 enemy, s32 weak);
Object *fightstg_attack_create(s32 side);
Object *fightstg_tech_create(s32 side, s32 action);
Object *fightstg_item_create(s32 member);
void fightstg_events_add_escape(u8 side);
Object *fightstg_digivolve_create(s32 id, s32 blast);
#ifdef PC_PORT
Object *fightstg_digivolve_create_enemy(s32 id, s32 blast);
Object *message_box_create(s32 arg0, u8 *text, s32 arg2);
int def_dri_fighting(void);
int def_purify_fighting(void);
int def_finale_victory(void);
int def_finale_defeat(void);
int def_finale_trigger_super_chosen(void);
int def_finale_dna_chain_next(int *out_partner_id, int *out_result_id);
int def_finale_on_galacticmon_ko(void);
void def_finale_stage_enters(void);
int def_enemy_next_wave(void);
#endif
void fightstg_events_add_boost_end(void);
Fade *fightstg_fade_create(void);
Object *fightstg_player_reaction_create(s32 arg0, s32 arg1);
void fightstg_events_start_blast(s32 id);
Object *fightstg_scripted_turn_create(void);
Object *fightstg_boss_turn_create(s32 arg0, s32 arg1);
Object *fightstg_enemy_turn_create(void);
void fightstg_events_add_gauge_full(void);
void fightstg_events_start_final_phase(void);
Object *fightstg_defeat_camera_create(void);

void wfightmn_main_update();
Object *wfightmn_loader_create(void);
void wfightmn_run_events(WfightmnMain *obj);

extern RECT wfightmn_screen_rect; /* the screen: 0, 0, 320, 240 */

/* Per technique kind (RecordsTechnique.kind): the two effect values wfightmn_boss_enters copies; -1 ends. */
typedef struct WfightmnKindEffect {
    /* 0x0 */ s32 kind;
    /* 0x4 */ s32 effect;
    /* 0x8 */ s32 hit_sound;
} WfightmnKindEffect; /* size 0xC */

/* Per technique defense_stat: the three effect values wfightmn_boss_enters copies. */
typedef struct WfightmnStatEffect {
    /* 0x0 */ s32 stat;
    /* 0x4 */ s32 effect;
    /* 0x8 */ s32 hit_sound;
    /* 0xC */ s32 stage;
} WfightmnStatEffect; /* size 0x10 */

extern WfightmnKindEffect wfightmn_kind_effects[7];
extern WfightmnStatEffect wfightmn_stat_effects[8];

/* The main object's states 3..26: the event handlers (0..2 unused). */
extern void (*wfightmn_handlers[27])(WfightmnMain *obj, WfightmnMainData *data);

/* Sets up the display and the battle's seven layers (0x1000-0x1006). */
void wfightmn_init_layers(void) {
    GfxLayer *layer;

    gfx_module.reset();
    gfx_module.alloc_packet_buffers(0x19000);
    gfx_module.funcs.init_display(320, 240, 0, 0);
    layer = gfx_module.funcs.create_layer(&wfightmn_screen_rect, 1, 0x1000);
    layer->set_draw_offset(layer, 160, 120);
    layer = gfx_module.funcs.create_layer(&wfightmn_screen_rect, 1, 0x1001);
    layer->set_draw_offset(layer, 160, 120);
    layer->alloc_callbacks(layer, 100);
    layer = gfx_module.funcs.create_layer(&wfightmn_screen_rect, 8, 0x1002);
    layer->set_draw_offset(layer, wfightmn_screen_rect.w / 2, wfightmn_screen_rect.h / 2);
    layer->alloc_callbacks(layer, 40);
    layer = gfx_module.funcs.create_layer(&wfightmn_screen_rect, 1, 0x1003);
    layer->set_draw_offset(layer, 160, 120);
    layer->alloc_callbacks(layer, 100);
    layer = gfx_module.funcs.create_layer(&wfightmn_screen_rect, 12, 0x1004);
    layer->set_draw_offset(layer, 160, 120);
    layer->alloc_callbacks(layer, 100);
    layer = gfx_module.funcs.create_layer(&wfightmn_screen_rect, 1, 0x1005);
    layer->set_draw_offset(layer, 0, 0);
    layer = gfx_module.funcs.create_layer(&wfightmn_screen_rect, 1, 0x1006);
    layer->set_draw_offset(layer, 0, 0);
    layer->alloc_callbacks(layer, 10);
}

/* Fills the members' battle state: the party's from the game state (`leader`: the Digimon the first member
 * fights as), the enemies' from the battle (records_state). */
void wfightmn_init_members(s32 leader) {
    FightstgMember *members = fightstg_battle.state.members[0]; /* the party's, then the enemies' */
    s32 i;
    s32 id;
    GamestateRecord *rec;
    FightstgEnemyRecord *digimon;

    for (i = 0; i < 3; i++) {
        id = gamestate_data.funcs.get_party_member(i);
        if (id >= 0) {
            rec = gamestate_data.funcs.get_record(id);
            if (i == 0) {
                members[0].digimon = leader;
            } else {
                members[i].digimon = records_digimon[id].id;
            }
            members[i].hp = rec->stats.values[2];
            members[i].max_hp = rec->stats.values[3];
            members[i].mp = rec->stats.values[4];
            members[i].max_mp = rec->stats.values[5];
        }
    }
    members = fightstg_battle.state.members[1];
    for (i = 0; i < 3; i++) {
        members[i].digimon = records_state.enemies[i].digimon;
        if (records_state.enemies[i].digimon != 0) {
            members[i].hp = members[i].max_hp = records_state.enemies[i].hp;
#ifdef PC_PORT
            members[i].hp = members[i].max_hp = (s16)def_super_hp(records_state.enemies[i].hp); /* Super Hard */
            members[i].hp = members[i].max_hp = (s16)def_boss_hp(members[i].digimon, members[i].max_hp); /* the last boss */
            if (i == 0) {
                members[0].hp = (s16)def_super_hp_start(members[0].max_hp); /* a Super Rare keeps the HP it lost */
            }
#endif
            members[i].mp = members[i].max_mp = records_state.enemies[i].mp;
            digimon = fightstg_enemy_records.get(members[i].digimon);
            if (digimon != NULL && digimon->item != 0) {
                members[i].item = digimon->item;
            }
        }
    }
}

/* Whether the party strikes first: never without the battle's chance (records_state.first_strike_chance), which shrinks with
 * the first member's level and the first enemy's. */
s32 wfightmn_roll_first_strike(void) {
    s32 levels;
    s32 chance;
    s32 r;

    if (records_state.first_strike_chance == 0) {
        return 0;
    }
    levels = 32 - gamestate_data.digimon[gamestate_data.funcs.get_party_member(0)].record.stats.values[0];
    chance = records_state.first_strike_chance * (levels - records_state.enemies[0].level) / 32;
    r = pad_random.next() % 128;
    if (r == 0) {
        return 1;
    }
    return r < chance;
}

static int wfightmn_has_regen_gear(s32 side, s32 member) {
    if (side == 0) {
        s32 id = gamestate_data.funcs.get_party_member(member);
        GamestateRecord *record;
        if (id < 0) return 0;
        record = gamestate_data.funcs.get_record(id);
        return record != NULL && (record->equipment[4] == 0x140 || record->equipment[5] == 0x140);
    }
#ifdef PC_PORT
    if (side == 1 && def_multiplayer_battle_is_pvp())
        return def_multiplayer_battle_remote_equipment(member, 4) == 0x140 ||
               def_multiplayer_battle_remote_equipment(member, 5) == 0x140;
#endif
    return 0;
}

static void wfightmn_check_regen_side(s32 side, s32 member) {
#ifdef PC_PORT
    /* The Defender owns gear-regeneration scheduling in PvP. Raider-side local
     * gear events can race the authoritative event and falsely satisfy its serial. */
    if (def_multiplayer_battle_is_pvp() && def_multiplayer_battle_local_is_raider()) return;
#endif
    if (wfightmn_has_regen_gear(side, member))
        fightstg_events_start_regen((u8)(side << 4), member, 0);
}

/* Local party member `member`: queue its own regen. During PvP, WFIGHTMN's
 * entry path also queues the remote roster's regen events for side 1. */
void wfightmn_check_regen(s32 member) {
    wfightmn_check_regen_side(0, member);
}

/* Calls wfightmn_check_regen for each of the three party members. */
void wfightmn_check_regen_all(void) {
    s32 i;

    for (i = 0; i < 3; i++) {
        wfightmn_check_regen(i);
    }
#ifdef PC_PORT
    if (def_multiplayer_battle_is_pvp()) {
        for (i = 0; i < 3; i++) wfightmn_check_regen_side(1, i);
    }
#endif
}

/* The acting party member took part (records_battle_results); if it fights as one of its other forms, also that form's
 * slot. */
void wfightmn_mark_took_part(void) {
    s16 forms[4];
    s32 id;
    FightstgMember *member;
    s32 i;
    RecordsDigimon *digimon;

    records_battle_results.members[fightstg_battle.state.current[0]].took_part = 1;
#ifdef PC_PORT
    if (def_multiplayer_battle_debug_is_party_member(fightstg_battle.state.current[0])) {
        records_battle_results.members[fightstg_battle.state.current[0]].took_part = 0;
        return;
    }
#endif
    id = gamestate_data.funcs.get_party_member(fightstg_battle.state.current[0]);
    member = &fightstg_battle.state.members[0][fightstg_battle.state.current[0]];
    digimon = &records_digimon[id];
    if (digimon->id != member->digimon && gamestate_data.funcs.get_chosen_forms(id, forms) > 0) {
        for (i = 0; i < 3; i++) {
            if (forms[i] == member->digimon) {
                records_battle_results.members[fightstg_battle.state.current[0]].forms[i] = 1;
                return;
            }
        }
    }
}

/* As wfightmn_mark_took_part, for the member and form the command menu chose. */
void wfightmn_mark_chosen_took_part(WfightmnMain *obj, WfightmnMainData *data) {
    s16 forms[4];
    s32 i = 0;
    s32 member = -1;
    s32 id = gamestate_data.funcs.get_party_member(data->command->arg);

    for (; i < 3; i++) {
        if (gamestate_data.funcs.get_party_member(i) == id) {
            member = i;
            break;
        }
    }
    records_battle_results.members[member].took_part = 1;
#ifdef PC_PORT
    if (def_multiplayer_battle_debug_is_party_member(member)) {
        records_battle_results.members[member].took_part = 0;
        return;
    }
#endif
    if (gamestate_data.funcs.get_chosen_forms(gamestate_data.funcs.get_party_member(member), forms) > 0) {
        for (i = 0; i < 3; i++) {
            if (forms[i] == data->command->arg2) {
                records_battle_results.members[member].forms[i] = 1;
                return;
            }
        }
    }
}

/* The battle's main object (the overlay's entry creates it): sets up the screen, the music, FIGHTSTG's objects and
 * the members, decides who strikes first, then runs the events (wfightmn_run_events). */
void wfightmn_main_update(WfightmnMain *obj, WfightmnMainData *data) {
    s16 forms[4];
    s32 id;
    s32 leader;
    FightstgMember *member;
    FightstgStats *stats;
    s32 chance;
    s32 i;
    s32 found;
    s32 map;
    FightstgMember *party;

#ifdef PC_PORT
    if (def_multiplayer_battle_frame()) return;
    if (obj->base.state == OBJECT_STATE_RUN && def_multiplayer_battle_abort_event_needed()) {
        /* Bypass any open command menu or in-progress turn handler and enter the ordinary result-0 cleanup. */
        fightstg_events.result = 0;
        obj->base.set_step(obj, 7); /* wfightmn_battle_end */
        obj->base.substep = 0;
        return;
    }
    if (obj->base.state == OBJECT_STATE_RUN && def_multiplayer_battle_is_pvp() &&
        !def_multiplayer_battle_disconnect_expired()) {
        if (def_multiplayer_battle_local_is_raider()) {
            if (def_multiplayer_battle_result_ready()) {
                s32 result = def_multiplayer_battle_result_local();
                if (result != 0) {
                    fightstg_events.result = (u8)result;
                    if (obj->base.step != 7) {
                        /* The result packet is sent only after the Defender's final KO and
                         * the Raider ACKs that KO message. The animation barrier is complete;
                         * bypass the local event queue, which can retain an unconsumed result. */
                        port_log("multiplayer: entering WFIGHTMN result handler directly result=%d prior_step=%d",
                                 result, obj->base.step);
                        obj->base.set_step(obj, 7);
                        obj->base.substep = 0;
                        return;
                    }
                }
            }
        } else if (fightstg_events.result != 0) {
            def_multiplayer_battle_publish_result(fightstg_events.result);
            if (!def_multiplayer_battle_result_ready()) return;
            if (obj->base.step != 7) {
                /* The Defender is authoritative for the final result, but its result event can
                 * remain queued just like the Raider's received result. Once the result has
                 * been sent after the final KO ACK, bypass that stale event queue. */
                port_log("multiplayer: entering WFIGHTMN result handler directly after Defender result send result=%d prior_step=%d",
                         fightstg_events.result, obj->base.step);
                obj->base.set_step(obj, 7);
                obj->base.substep = 0;
                return;
            }
        }
    }
#endif
    switch (obj->base.state) {
    case OBJECT_STATE_INIT:
    default:
        switch (obj->base.step) {
        case 0:
        default:
            wfightmn_init_layers();
            obj->base.next_step(obj);
            /* fallthrough */
        case 1:
            switch (obj->base.substep) {
            case 0:
            default:
                sound_module.load_extra_bank((records_state.music >> 18) & 0x7F);
                obj->base.next_substep(obj);
                /* fallthrough */
            case 1:
                if (sound_module.is_loading() == 0) {
                    sound_module.play(records_state.music);
                    obj->base.next_step(obj);
                }
                break;
            }
            break;
        case 2:
            switch (obj->base.substep) {
            case 0:
            default:
                data->command = fightstg_command_create();
                data->camera = fightstg_camera_create(0x1001);
#ifdef PC_PORT
                /* instant transitions: the battle opens from black in 15 frames, not 60 */
                data->stage = fightstg_stage_create(records_state.stage, def_on() ? 15 : 60);
#else
                data->stage = fightstg_stage_create(records_state.stage, 60);
#endif
                data->slots = fightstg_slots_create();
                data->lighting = fightstg_lights_create(0x1001);
                obj->base.next_substep(obj);
                break;
            case 1:
                map = gamestate_data.funcs.get_prev_map();
                if (map == 0x22D && records_state.battle == 0x143) {
                    fightstg_battle.state.type = 1;
                } else if (map == 0x23A && records_state.battle == 0xB) {
                    fightstg_battle.state.type = 2;
                } else if (map == 0x272 && records_state.battle == 0x1E) {
                    fightstg_battle.state.type = 3;
                } else if (records_state.battle == 0x144) {
                    fightstg_battle.state.type = 4;
                    fightstg_battle.state.final_phase = 0;
                    fightstg_battle.state.hits = 0;
                    fightstg_battle.state.copied_tech = 0;
                } else {
                    fightstg_battle.state.type = 0;
                }
                id = gamestate_data.funcs.get_party_member(0);
                if (wfightmn_roll_first_strike() != 0) {
                    leader = records_digimon[id].id;
                    obj->base.timer = 1;
#ifdef PC_PORT
                } else if (def_blast_heated(id)) { /* still overheated: it starts as its Rookie until an inn or Gennai cools it */
                    leader = records_digimon[id].id;
#endif
                } else if (gamestate_data.funcs.get_chosen_forms(id, forms) > 0 && gamestate_data.digimon[id].shown_form != 0) {
                    leader = gamestate_data.digimon[id].shown_form;
                } else {
                    leader = records_digimon[id].id;
                }
#ifdef PC_PORT
                def_finale_battle_prepare(&leader);
#endif
                data->slots->add(data->slots, 0, leader, 1);
                data->slots->reset_pos(data->slots, 0);
#ifdef PC_PORT
                if (def_multiplayer_battle_is_pvp()) {
                    /* Build the remote members before choosing their first model.
                     * The previous order seeded slot 0x10 from the bootstrap
                     * encounter, then replaced the combat roster underneath it. */
                    wfightmn_init_members(leader);
                    def_multiplayer_battle_apply_local_roster();
                    if (def_multiplayer_battle_debug_is_party_member(0)) {
                        /* The local slot's opening model was added above from the
                         * saved party before the PvP debug roster was installed.
                         * Replace that visual too, so the slot shows the same
                         * Kimeramon species used by its player-side battle data. */
                        leader = fightstg_battle.state.members[0][0].digimon;
                        data->slots->add(data->slots, 0, leader, 1);
                        data->slots->reset_pos(data->slots, 0);
                        port_log("multiplayer debug: replaced local opening model with Bk Kimeramon species=%d", leader);
                    }
                    data->slots->add(data->slots, 0x10,
                        fightstg_battle.state.members[1][fightstg_battle.state.current[1]].digimon, 1);
                } else
#endif
                {
                    data->slots->add(data->slots, 0x10, records_state.enemies[0].digimon, 1);
                    wfightmn_init_members(leader);
                }
                data->slots->reset_pos(data->slots, 0x10);
#ifdef PC_PORT
                def_log_begin();
#endif
                member = &fightstg_battle.state.members[0][fightstg_battle.state.current[0]];
#ifdef PC_PORT
                if (!def_on())
#endif
                if (member->max_hp / 4 >= member->hp) {
                    data->slots->set_idle_anim(data->slots, 0, 1);
                }
                gfx_module.frame_ticks = 1;
                data->intro_camera = fightstg_intro_camera_create();
                obj->base.substep++;
                break;
            case 2:
                gfx_module.frame_ticks = 1;
                data->loader = wfightmn_loader_create();
                obj->base.substep++;
                break;
            case 3:
                if (data->loader != NULL) {
                    break;
                }
                obj->base.substep++;
                break;
            case 4:
                wfightmn_mark_took_part();
                obj->base.substep++;
                break;
            case 5:
#ifdef PC_PORT
                /* In PvP the other peer may own the first event, leaving this
                 * client's command controller idle (phase 0). Initialize its HUD
                 * now, after both rosters are ready, so its HP display and commit
                 * ACK callback exist before the first PLEASE WAIT state. */
                if (def_multiplayer_battle_is_pvp()) {
                    fightstg_command_set_phase(1);
                    port_log("multiplayer: initialized battle HUD before first PvP turn");
                }
#endif
                if (obj->base.timer != 0) {
                    fightstg_events_add_enemy_turn(0);
                    fightstg_events_add_party_turn(fightstg_events.get_delay(0, 0) / 2);
                    data->wait.msg = fightstg_message_create();
                    obj->msg_args[0] = 7;
                    data->wait.msg->show(data->wait.msg, 1, obj->msg_args);
                    obj->base.substep++;
                    fightstg_command_set_phase(1);
                } else {
                    stats = fightstg_rules.get_stats(0, 1, fightstg_battle.state.current[0]);
                    chance = fightstg_rules.get_stats(0x10, 0, fightstg_battle.state.current[1])->stats[4] * 8 /
                             stats->stats[4];
#ifdef PC_PORT
                    /* definitive combat: no draw by speed, the player opens (an ambush, above, still gives the enemy
                     * the first turn). Speed counts only in the delay of the turns. */
                    if (!def_on() && pad_random.next() % 128 < chance) {
#else
                    if (pad_random.next() % 128 < chance) {
#endif
                        fightstg_events_add_enemy_turn(0);
                        fightstg_events_add_party_turn(fightstg_events.get_delay(0, 0) / 2);
                        fightstg_command_set_phase(1);
                    } else {
                        fightstg_events_add_party_turn(0);
#ifdef PC_PORT
                        /* definitive combat: the enemy's first turn comes at half the player's delay (the disc's
                         * rule), or sooner, after its own full delay, when it is more than twice as fast: so a
                         * faster party opens with one turn, not a timer's free double (its Speed draw, from the
                         * first command on, may still give an extra action), and a much faster enemy still acts
                         * twice before our second turn */
                        if (def_on()) {
                            s32 enemy_delay = fightstg_events.get_delay(0x10, 0);
                            s32 half = fightstg_events.get_delay(0, 0) / 2;

                            fightstg_events_add_enemy_turn(enemy_delay < half ? enemy_delay : half);
                        } else
#endif
                        fightstg_events_add_enemy_turn(fightstg_events.get_delay(0, 0) / 2);
                    }
                    obj->base.next_state(obj);
                }
                wfightmn_check_regen_all();
                break;
            case 6:
                if (data->wait.obj == NULL) {
                    obj->base.next_state(obj);
                }
                break;
            }
            break;
        }
        break;
    case OBJECT_STATE_RUN:
        wfightmn_run_events(obj);
        party = fightstg_battle.state.members[0];
        if (obj->status_sound == 0) {
            for (i = 0; i < 3; i++) {
                if (party[i].status & 4) {
                    sound_module.play(0x60040000);
                    obj->status_sound = 1;
                    break;
                }
            }
        } else {
            found = 0;
            for (i = 0; i < 3; i++) {
                if (party[i].status & 4) {
                    found = 1;
                    break;
                }
            }
            if (!found) {
                sound_module.play(records_state.music);
                obj->status_sound = 0;
            }
        }
        break;
    case OBJECT_STATE_DONE:
    case OBJECT_STATE_END:
        break;
    }
}

/* Ends the acting party member's form change (blasted) and its pending events of types 0x13 and 8. */
void wfightmn_end_blast(void) {
    s32 event = fightstg_events.find_member(0x13, 0, fightstg_battle.state.current[0]);
    FightstgMember *member = &fightstg_battle.state.members[0][fightstg_battle.state.current[0]];
    s32 id = gamestate_data.funcs.get_party_member(fightstg_battle.state.current[0]);

    if (member->blasted != 0) {
        if (event >= 0) {
            fightstg_events.events[event].type = 0;
        }
        records_state.gauges[id] = 0;
        member->blasted = 0;
#ifdef PC_PORT
        def_blast_overheat(fightstg_battle.state.current[0]); /* the form's end: sealed from digivolving a while */
#endif
        event = fightstg_events.find_member(8, 0, fightstg_battle.state.current[0]);
        if (event >= 0) {
            fightstg_events.events[event].type = 0;
        }
    }
}

void wfightmn_party_turn(WfightmnMain *obj, WfightmnMainData *data) {
    s32 event;
    FightstgMember *member;

#ifdef PC_PORT
    if (def_multiplayer_battle_is_pvp() && def_multiplayer_battle_consume_local_turn_timeout()) {
        fightstg_command_set_phase(0);
        port_log("multiplayer: timed-out local action skipped; yielding to opponent event");
        obj->base.set_step(obj, 0);
        return;
    }
    /* PvP can receive the first authoritative TURN after the local FIGHTSTG queue has
     * already opened a provisional party turn. Do not leave that menu/handler alive:
     * it would wait for a local command forever and prevent run_events from consuming
     * the remote TURN from the event queue. Return to the scheduler; it will wait for
     * the control frame, then remap the next speed-queue event to its owner. */
    if (def_multiplayer_battle_is_pvp() && def_multiplayer_battle_waiting_for_authoritative_turn()) {
        fightstg_command_set_phase(0);
        port_log("multiplayer: yielding provisional party turn while waiting for authoritative turn");
        obj->base.set_step(obj, 0);
        return;
    }
#endif

    switch (obj->base.substep) {
    case 0:
    default:
#ifdef PC_PORT
        def_log_turn(0);
        def_party_turn_begins();
#endif
        event = fightstg_events.find_member(8, 0, fightstg_battle.state.current[0]);
        if (event >= 0) {
            fightstg_events.events[event].type = 0;
        }
        event = fightstg_events.find_member(4, 0, fightstg_battle.state.current[0]);
        if (event >= 0) {
            data->wait.msg = fightstg_message_create();
            obj->msg_args[0] = 0x42;
            obj->msg_args[1] = 0;
            data->wait.msg->show(data->wait.msg, 2, obj->msg_args);
            fightstg_events.events[event].type = 0;
        }
        obj->base.substep++;
        break;
    case 1:
        if (data->wait.obj == NULL) {
            member = &fightstg_battle.state.members[0][fightstg_battle.state.current[0]];
            if ((member->status & 2) && fightstg_rules.roll_paralyzed(0) != 0) {
                data->wait.msg = fightstg_message_create();
                obj->msg_args[0] = 0x56;
                obj->msg_args[1] = 0;
                data->wait.msg->show(data->wait.msg, 2, obj->msg_args);
                fightstg_events_add_party_turn(fightstg_events.get_delay(0, 0));
                obj->base.set_step(obj, 2);
            } else if (member->status & 4) {
                obj->base.set_step(obj, 0x11);
            } else {
                fightstg_command_set_phase(2);
                obj->base.substep = 2;
            }
        }
        break;
    case 2:
        if (fightstg_command_is_open() == 0) {
#ifdef PC_PORT
            if (def_multiplayer_battle_is_pvp() &&
                !def_multiplayer_battle_submit_command(&data->command->command, &data->command->arg,
                                                       &data->command->arg2, &data->command->team_tech))
                break;
#endif
#ifdef PC_PORT
            def_log_action(0, data->command->command, data->command->arg);
            def_blast_command(data->command->command);
#endif
            switch (data->command->command) {
            case 1:
                fightstg_battle.state.escapes++;
                fightstg_events_add_escape(0);
                data->wait.msg = fightstg_message_create();
                obj->msg_args[0] = 0x41;
                obj->msg_args[1] = 0;
                data->wait.msg->show(data->wait.msg, 2, obj->msg_args);
                obj->base.set_step(obj, 2);
                wfightmn_check_final_phase_end(0);
                break;
            case 0:
                data->wait.obj = fightstg_attack_create(0);
                obj->base.set_step(obj, 2);
                break;
            case 4:
                data->wait.obj = fightstg_tech_create(0, data->command->arg);
                obj->base.set_step(obj, 2);
                break;
            case 2:
                obj->base.set_step(obj, 4);
                wfightmn_check_final_phase_end(0);
                break;
            case 5:
#ifdef PC_PORT
                def_swap_chosen(); /* Baton Pass or a Relay swap: an extra action is owed after the swap */
#endif
                obj->base.set_step(obj, 5);
                wfightmn_check_final_phase_end(0);
                break;
            case 6:
                obj->base.set_step(obj, 6);
                break;
#ifdef PC_PORT
            case DEF_BLAST_COMMAND_ID: /* the player set the Blast off: the game's own Blast scene (the gauge-full event
                                        * 0x12's handler, step 0x13: a step is its event's type + 1), and the turn is
                                        * spent as a Digivolve's */
                obj->base.set_step(obj, 0x13);
                wfightmn_check_final_phase_end(0);
                break;
#endif
            case 3:
                data->wait.obj = fightstg_item_create(data->command->arg);
                obj->base.set_step(obj, 2);
                break;
            default:
                obj->base.step = -1;
                break;
            }
#ifdef PC_PORT
            /* definitive combat: a faster party's lead is a draw for an extra action, made here as its command is
             * spent (not on a paralysed or confused turn) */
            fightstg_events_add_party_turn(def_party_turn_delay(fightstg_events.get_delay(0, 0)));
#else
            fightstg_events_add_party_turn(fightstg_events.get_delay(0, 0));
#endif
        }
        break;
    }
}

void wfightmn_digivolve(WfightmnMain *obj, WfightmnMainData *data) {
    FightstgMember *member;
    RecordsDigimon *digimon;

    switch (obj->base.substep) {
    case 0:
    default:
        member = &fightstg_battle.state.members[0][fightstg_battle.state.current[0]];
        member->digimon = data->command->arg2;
        wfightmn_mark_took_part();
        wfightmn_end_blast();
        data->wait.obj = fightstg_digivolve_create(member->digimon, 0);
        obj->base.substep++;
        break;
    case 1:
        if (data->wait.obj == NULL) {
            digimon = records_get_digimon_func((fightstg_battle.state.members[0] + fightstg_battle.state.current[0])->digimon);
            data->wait.msg = fightstg_message_create();
            obj->msg_args[0] = 0;
            obj->msg_args[1] = digimon->name_id;
            data->wait.msg->show(data->wait.msg, 12, obj->msg_args);
            obj->base.set_step(obj, 2);
        }
        break;
    }
}

void wfightmn_switch_member(WfightmnMain *obj, WfightmnMainData *data) {
    s32 i;
    s32 member;
    s32 id;
    FightstgMember *m;
    s32 next;

    switch (obj->base.substep) {
    case 0:
    default:
        data->wait.msg = fightstg_message_create();
        obj->msg_args[0] = 0x38;
        obj->msg_args[1] = 0;
        data->wait.msg->show(data->wait.msg, 2, obj->msg_args);
        obj->base.substep++;
        break;
    case 1:
        if (data->wait.obj == NULL) {
#ifdef PC_PORT
            if (def_multiplayer_battle_is_pvp() &&
                fightstg_battle.state.members[0][fightstg_battle.state.current[0]].hp <= 0 &&
                !def_multiplayer_battle_submit_forced_switch(data->command->arg, data->command->arg2))
                break;
#endif
            i = 0;
            member = -1;
            id = gamestate_data.funcs.get_party_member(data->command->arg);
            for (; i < 3; i++) {
                if (gamestate_data.funcs.get_party_member(i) == id) {
                    member = i;
                    break;
                }
            }
#ifdef PC_PORT
            wfightmn_end_blast();
#endif
            obj->msg_args[0] = member;
            obj->msg_args[1] = fightstg_battle.state.current[0];
            fightstg_battle.state.current[0] = obj->msg_args[0];
            data->wait.scene = fightstg_entrance_create(data->command->arg2, 0, wfightmn_update_idle_anim(0, 0));
            fightstg_battle.state.current[0] = obj->msg_args[1];
            obj->base.substep++;
        }
        break;
    case 2:
        if (data->wait.scene->done != 0) {
            next = obj->msg_args[0];
            m = &fightstg_battle.state.members[0][fightstg_battle.state.current[0]];
            if (m->boosted != 0) {
                m->boosted = 0;
                fightstg_events_add_boost_end();
            }
            wfightmn_end_blast();
            fightstg_battle.state.current[0] = next;
            m = &fightstg_battle.state.members[0][next];
            m->digimon = data->command->arg2;
            wfightmn_mark_took_part();
#ifdef PC_PORT
            if (def_multiplayer_battle_is_pvp() &&
                fightstg_battle.state.members[0][obj->msg_args[1]].hp <= 0)
                def_multiplayer_battle_end_forced_switch();
#endif
            obj->base.substep++;
        }
        break;
    case 3:
        if (data->wait.obj == NULL) {
            data->wait.msg = fightstg_message_create();
            obj->msg_args[0] = 0x39;
            obj->msg_args[1] = 0;
            data->wait.msg->show(data->wait.msg, 2, obj->msg_args);
            obj->base.set_step(obj, 2);
        }
        break;
    }
}

void wfightmn_team_tech(WfightmnMain *obj, WfightmnMainData *data) {
    s32 i;
    FightstgMember *enemies;

    switch (obj->base.substep) {
    case 0:
    default:
        data->wait.obj = fightstg_tech_create(0, data->command->team_tech);
        obj->base.substep++;
        break;
    case 1:
        if (data->wait.obj == NULL) {
            enemies = fightstg_battle.state.members[1];
            for (i = 0; i < 3; i++) {
                if (enemies[i].digimon != 0 && enemies[i].hp != 0) {
                    obj->base.set_step(obj, 5);
                    obj->base.substep = 1;
                    return;
                }
            }
            wfightmn_mark_chosen_took_part(obj, data);
            obj->base.set_step(obj, 0);
        }
        break;
    }
}

void wfightmn_battle_end(WfightmnMain *obj, WfightmnMainData *data) {
    s32 count;
    s32 i;
    s32 k;
    s32 pick;
    s32 chance;
    s32 id;
    FightstgMember *enemies;
    FightstgMember *party;
    FightstgEnemyRecord *digimon;
    GfxLayer *layer;

    switch (obj->base.substep) {
    case 0:
    default:
        if (data->intro_camera == NULL || data->intro_camera->state == OBJECT_STATE_DONE) {
            count = 0;
#ifdef PC_PORT
            def_log_end(fightstg_events.result);
#endif
            if (fightstg_events.result != 0) {
                records_battle_results.battle = records_state.battle;
#ifdef PC_PORT
                if (def_purify_won_wave() || def_time_won()) { /* the Blast quest's simulator pays in TP and buffs,
                                                                * the Time Room's trials nothing: not the template's XP */
                    records_battle_results.battle = 0; /* stfgtrep_rewards[0]: no experience, no Bits */
                }
#endif
                records_battle_results.member = fightstg_battle.state.current[0];
                enemies = fightstg_battle.state.members[1];
                for (i = 0; i < 3; i++) {
                    if (enemies[i].digimon != 0 && enemies[i].item != 0) {
                        count++;
                    }
                }
#ifndef PC_PORT
                pick = pad_random.next() % count;
#else
                /* PC_PORT: FINDINGS 7: count is 0 when no enemy holds an item. The R3000A's div by 0 leaves the
                 * dividend in HI (x % 0 == x, no trap) where x86 traps; the draw is taken either way. */
                pick = pad_random.next();
                if (count != 0) {
                    pick %= count;
                }
#endif
                count = 0;
                for (i = 0; i < 3; i++) {
                    if (enemies[i].digimon != 0 && enemies[i].item != 0) {
                        if (pick == count) {
                            break;
                        }
                        count++;
                    }
                }
                digimon = fightstg_enemy_records.get(enemies[count].digimon);
                if (enemies[count].item > 0) {
                    chance = digimon->drop_rate + 1;
                    if (pad_random.next() % 1024 < chance) {
                        records_battle_results.item = enemies[count].item;
                    } else {
                        records_battle_results.item = 0;
                    }
                } else {
                    records_battle_results.item = 0;
                }
                if (records_state.has_prize == 1) {
                    records_battle_results.item = records_state.prize_item;
                }
            }
            party = fightstg_battle.state.members[0];
            for (k = 0; k < 3; k++) {
                id = gamestate_data.funcs.get_party_member(k);
#ifdef PC_PORT
                if (def_multiplayer_battle_debug_is_party_member(k)) {
                    records_battle_results.members[k].took_part = 0;
                    records_battle_results.members[k].forms[0] = 0;
                    records_battle_results.members[k].forms[1] = 0;
                    records_battle_results.members[k].forms[2] = 0;
                    /* Keep the user's real third Digimon's save HP/MP untouched; Kimeramon exists only in FIGHTSTG. */
                    continue;
                }
#endif
#ifdef PC_PORT
                if (def_on()) { /* a knocked-out member gets none of the shared experience */
                    port_party_xp_knocked_out(k, id >= 0 && party[k].hp <= 0);
                }
#endif
                if (id >= 0) {
                    if (party[k].hp <= 0) {
                        gamestate_data.digimon[id].record.stats.values[2] = 1;
                        records_battle_results.members[k].took_part = 0;
                        records_battle_results.members[k].forms[0] = 0;
                        records_battle_results.members[k].forms[1] = 0;
                        records_battle_results.members[k].forms[2] = 0;
                    } else {
                        gamestate_data.digimon[id].record.stats.values[2] = party[k].hp;
                    }
                    gamestate_data.digimon[id].record.stats.values[4] = party[k].mp;
                }
            }
#ifdef PC_PORT
            def_blast_price(); /* the Digimon that set a Blast off: HP and MP 1, and the inn's penalties */
#endif
            data->wait.fade = fightstg_fade_create();
            data->wait.fade->start(data->wait.fade, 0, 10);
            obj->base.substep++;
        }
        break;
    case 1:
        if (data->wait.obj->state == OBJECT_STATE_DONE) {
            layer = gfx_module.funcs.get_layer(0x1000);
            layer->set_bg_color(layer, 0, 0, 0);
            if (data->intro_camera != NULL) {
                data->intro_camera->set_state(data->intro_camera, OBJECT_STATE_END);
            }
            obj->base.substep++;
        }
        break;
    case 2:
        wfightmn_end_blast();
#ifdef PC_PORT
        /* The host-side Red Phantom track must be stopped before any result
         * transition, especially Game Over, because the battle heap may be
         * reclaimed before OBJECT_STATE_END gets another update. */
        if (def_raider_battle_active() || def_multiplayer_battle_is_pvp()) {
            sound_module.stop_all();
        }
#endif
        switch (fightstg_events.result) {
        case 0:
        default:
#ifdef PC_PORT
            if (def_multiplayer_battle_is_pvp()) {
                if (def_multiplayer_battle_local_is_raider()) {
                    /* Load the Raider's captured origin and give FIELDSTG the saved position. */
                    (void)def_multiplayer_battle_return_raider_to_origin();
                    gamestate_data.funcs.set_next_map(gamestate_data.field_map, 0);
                } else {
                    s32 contact_map = def_multiplayer_battle_contact_map();
                    gamestate_data.funcs.set_next_map(contact_map >= 0 ? contact_map : gamestate_data.field_map, 0);
                }
            } else if (def_multiplayer_battle_disconnect_expired()) {
                s32 contact_map = def_multiplayer_battle_timeout_map();
                gamestate_data.funcs.set_next_map(contact_map >= 0 ? contact_map : gamestate_data.field_map, 0);
            } else
#endif
            gamestate_data.funcs.set_next_map(gamestate_data.field_map, 0);
            break;
        case 1:
#ifdef PC_PORT
            if (def_multiplayer_battle_is_pvp()) {
                if (def_multiplayer_battle_local_is_raider()) {
                    /* Win and loss both return to the same captured map and position. */
                    (void)def_multiplayer_battle_return_raider_to_origin();
                    gamestate_data.funcs.set_next_map(gamestate_data.field_map, 0);
                } else {
                    s32 contact_map = def_multiplayer_battle_contact_map();
                    gamestate_data.funcs.set_next_map(contact_map >= 0 ? contact_map : gamestate_data.field_map, 0);
                }
                break;
            }
            if (def_raider_battle_active()) {
                /* A Raider victory ends the invasion and returns to the field announcement. */
                gamestate_data.funcs.set_next_map(gamestate_data.field_map, 0);
                break;
            }
            if (def_purify_won_wave() || def_time_won()) { /* the Blast quest's simulator, the Time Room's trials:
                                                           * no results screen (between waves; no prize) */
                gamestate_data.funcs.set_next_map(gamestate_data.field_map, 0);
                break;
            }
            if (fightstg_battle.state.type == 6 && def_finale_victory() == 2) {
                gamestate_data.funcs.set_next_map(gamestate_data.field_map, 0);
                break;
            }
#endif
            if (fightstg_battle.state.type == 6) {
                gamestate_data.funcs.set_next_map(0xE0B, 0);
            } else {
                gamestate_data.funcs.set_next_map(0x1400, 0);
            }
            break;
        case 2:
#ifdef PC_PORT
            if (def_multiplayer_battle_is_pvp()) {
                if (def_multiplayer_battle_local_is_raider()) {
                    /* A human Raider that loses returns to the captured origin without Game Over.
                     * Clear only this local PvP loss flag after choosing the map, so the vanilla
                     * Game Over transition cannot replace the saved-origin destination. */
                    (void)def_multiplayer_battle_return_raider_to_origin();
                    gamestate_data.funcs.set_next_map(gamestate_data.field_map, 0);
                    fightstg_events.result = 0;
                    port_log("multiplayer: cleared local Raider defeat flag after setting origin map 0x%X",
                             gamestate_data.field_map);
                } else {
                    /* PvP Defender defeat skips Annihilated and returns directly to the title. */
                    def_fieldstg_ghost_reset();
                    def_raider_reset();
                    gamestate_data.funcs.set_next_map(0xE01, 0);
                    port_log("multiplayer: Defender lost PvP battle; loading title map 0xE01");
                }
                break;
            }
            if (def_raider_battle_active()) {
                /* AI Raider defeat remains a normal player defeat: continue to the game's Game Over map. */
                gamestate_data.funcs.set_next_map(0xE00, 0);
                break;
            }
            /* The Gauntlet, the purification, the Time Room, the Oikawa's arc, the Extended Final Act: a lost
             * simulation, purification, trial, Oikawa fight or scripted Dark Galacticmon defeat is no game over */
            if (def_dri_defeat() || def_purify_defeat() || def_time_defeat() || def_story_defeat() ||
                def_finale_defeat()) {
                gamestate_data.funcs.set_next_map(gamestate_data.field_map, 0);
                break;
            }
#endif
            gamestate_data.funcs.set_next_map(0xE00, 0);
            break;
        }
#ifdef PC_PORT
        def_raider_battle_end();
        def_multiplayer_battle_finish();
#endif
        break;
    }
}

/* The message arguments are set per branch (cross-jumped later; the references decide obj's register). */
void wfightmn_escape(WfightmnMain *obj, WfightmnMainData *data) {
    FightstgEvent *ev;

    switch (obj->base.timer) {
    case 0:
    default:
        ev = &fightstg_events.events[fightstg_events.taken];
        if (fightstg_rules.roll_escape(ev->args[0]) != 0) {
            obj->base.timer = 1;
            ev->type = 0;
            data->wait.msg = fightstg_message_create();
            if (ev->args[0] != 0) {
                obj->msg_args[0] = 0x5F;
                obj->msg_args[1] = ev->args[0];
            } else {
#ifdef PC_PORT
                def_super_flee_note(DEF_SUPER_FLED_PLAYER);
#endif
                obj->msg_args[0] = 0x43;
                obj->msg_args[1] = ev->args[0];
            }
            data->wait.msg->show(data->wait.msg, 2, obj->msg_args);
        } else {
            ev->delay = fightstg_events.get_delay(ev->args[0], 1);
            obj->base.set_step(obj, 0);
        }
        break;
    case 1:
        if (data->wait.obj == NULL) {
            fightstg_events_end_battle(0);
            obj->base.set_step(obj, 0);
        }
        break;
    }
}

void wfightmn_regen_end(WfightmnMain *obj, WfightmnMainData *data) {
    FightstgEvent *ev = &fightstg_events.events[fightstg_events.taken];
    s32 i = fightstg_events.find_member(6, ev->args[0], ev->args[1]);
    FightstgEvent *other;
    s32 side;

    if (i >= 0) {
        other = &fightstg_events.events[i];
        data->wait.msg = fightstg_message_create();
        obj->msg_args[0] = 0x5A;
        obj->msg_args[1] = ev->args[0];
        obj->msg_args[2] = ev->args[1];
        data->wait.msg->show(data->wait.msg, 7, obj->msg_args);
        side = other->args[0] >> 4;
        if (side >= 0 && side <= 1 && wfightmn_has_regen_gear(side, other->args[1])) {
            other->type = 6;
            other->args[2] = 0;
        } else {
            other->type = 0;
        }
    }
    obj->base.set_step(obj, 2);
}

void wfightmn_regen(WfightmnMain *obj, WfightmnMainData *data) {
    FightstgEvent *ev = &fightstg_events.events[fightstg_events.taken];
    s32 side = ev->args[0] >> 4;
    FightstgMember *member = &fightstg_battle.state.members[side][ev->args[1]];

    if (obj->base.substep == 0) ev->args[3] = 0;

#ifdef PC_PORT
    /* A PvP runtime commit may report a KO while its locally queued passive-regen event is
     * being resumed. Never let that event revive a member whose authoritative HP is zero. */
    if (def_multiplayer_battle_is_pvp() && member->hp <= 0) {
        port_log("multiplayer: skipped regen for KO member side=%d member=%d", side, ev->args[1]);
        ev->type = 0;
        obj->base.set_step(obj, 0);
        return;
    }
#endif

    switch (obj->base.substep) {
    case 0:
    default:
        ev->delay = 1000;
        {
            s32 synchronized_amount;
            if (def_multiplayer_battle_is_pvp() &&
                def_multiplayer_battle_passive_regen_amount(ev->args[0], ev->args[1], ev->args[2],
                                                            &synchronized_amount)) {
                obj->base.timer = synchronized_amount;
            } else {
                obj->base.timer = fightstg_rules.get_regen(ev->args[0], ev->args[1], ev->args[2]);
            }
            ev->args[3] = obj->base.timer;
        }
        if (obj->base.timer <= 0) {
            ev->type = 0;
            obj->base.set_step(obj, 0);
            break;
        }
        if (member->hp < member->max_hp) {
            if (ev->args[1] == fightstg_battle.state.current[side]) {
                data->wait.script = wfightmn_tech_script_create(ev->args[0], 0xBD);
                wfightmn_update_idle_anim(ev->args[0], -obj->base.timer);
            }
            obj->base.substep++;
        } else {
            obj->base.set_step(obj, 0);
        }
        break;
    case 1:
        if (data->wait.obj == NULL) {
            data->wait.msg = fightstg_message_create();
            obj->msg_args[0] = ev->args[0];
            obj->msg_args[1] = ev->args[1];
            obj->msg_args[2] = obj->base.timer;
            data->wait.msg->show(data->wait.msg, 10, obj->msg_args);
            obj->base.substep++;
        }
        break;
    case 2:
        if (data->wait.obj == NULL) {
#ifdef PC_PORT
            if (def_multiplayer_battle_is_pvp() && member->hp <= 0) {
                port_log("multiplayer: cancelled regen before heal for KO member side=%d member=%d",
                         side, ev->args[1]);
                ev->type = 0;
                obj->base.set_step(obj, 0);
                break;
            }
#endif
            member->hp += obj->base.timer;
            if (member->hp > member->max_hp) {
                member->hp = member->max_hp;
            }
            obj->base.set_step(obj, 0);
        }
        break;
    }
}

void wfightmn_field_end(WfightmnMain *obj, WfightmnMainData *data) {
    data->wait.msg = fightstg_message_create();
    obj->msg_args[0] = 0x6A;
    data->wait.msg->show(data->wait.msg, 1, obj->msg_args);
    fightstg_battle.state.field.element = 0;
    fightstg_battle.state.field.power = 0;
    obj->base.set_step(obj, 2);
}

void wfightmn_poison(WfightmnMain *obj, WfightmnMainData *data) {
    FightstgEvent *ev;
    s32 side;
    s32 damage;
    FightstgMember *member;
    FightstgMember *target;

    switch (obj->base.substep) {
    case 0:
    default:
        ev = &fightstg_events.events[fightstg_events.taken];
        side = ev->args[0] >> 4;
        obj->msg_args[0] = ev->args[0];
        obj->msg_args[1] = ev->args[1];
        damage = fightstg_rules.get_poison_damage((FightstgPoisonArgs *)ev->args);
        obj->msg_args[2] = damage;
        if (ev->args[1] == fightstg_battle.state.current[side]) {
            member = &fightstg_battle.state.members[side][ev->args[1]];
            if (ev->args[0] == 0) {
#ifdef PC_PORT
                if (def_multiplayer_battle_is_pvp()) {
                    /* PvP plays a lethal reaction only from the KO event, after HP is set to zero. */
                    data->wait.obj = fightstg_player_reaction_create(1, 1);
                } else
#endif
                data->wait.obj = fightstg_player_reaction_create(member->hp - damage <= 0 ? 2 : 1, 1);
            } else {
                data->wait.script = fightstg_script_create();
                data->wait.script->side = 0;
                data->wait.script->script = 0xE;
                data->wait.script->effect = 0x13;
                data->wait.script->hit_sound = 0x1A;
                data->wait.script->stage = -1;
                if (member->hp - obj->msg_args[2] <= 0) {
                    data->wait.script->results[3] = 2;
                } else {
                    data->wait.script->results[3] = 1;
                }
            }
            wfightmn_update_idle_anim(ev->args[0], obj->msg_args[2]);
            obj->base.substep++;
        } else {
            obj->base.set_step(obj, 0);
        }
        ev->delay = 1000;
        break;
    case 1:
        if (data->wait.obj == NULL) {
            target = &fightstg_battle.state.members[obj->msg_args[0] >> 4][obj->msg_args[1]];
            target->hp -= obj->msg_args[2];
            if (target->hp <= 0) {
                target->hp = 0;
                fightstg_events_add_knockout(obj->msg_args[0]);
            }
            data->wait.msg = fightstg_message_create();
            data->wait.msg->show(data->wait.msg, 15, obj->msg_args);
            obj->base.substep++;
        }
        break;
    case 2:
        if (data->wait.obj == NULL) {
            obj->base.set_step(obj, 0);
        }
        break;
    }
}

void wfightmn_status_end(WfightmnMain *obj, WfightmnMainData *data) {
    FightstgEvent *ev = &fightstg_events.events[fightstg_events.taken];
    FightstgMember *member;

    switch (obj->base.substep) {
    case 0:
    default:
        obj->msg_args[0] = obj->base.step + 0x1C;
        obj->msg_args[1] = ev->args[0];
        obj->msg_args[2] = ev->args[1];
        data->wait.msg = fightstg_message_create();
        data->wait.msg->show(data->wait.msg, 7, obj->msg_args);
        obj->base.substep++;
        break;
    case 1:
        if (data->wait.obj == NULL) {
            member = &fightstg_battle.state.members[ev->args[0] != 0][ev->args[1]];
            switch (obj->base.step) {
            case 13:
            default:
                member->status &= ~2;
                break;
            case 14:
                member->status &= ~4;
                break;
            case 15:
                member->status &= ~8;
                break;
            }
            obj->base.set_step(obj, 0);
        }
        break;
    }
}

void wfightmn_modifier_end(WfightmnMain *obj, WfightmnMainData *data) {
    FightstgEvent *ev = &fightstg_events.events[fightstg_events.taken];
    FightstgMember *member;

    switch (obj->base.substep) {
    case 0:
    default:
        data->wait.msg = fightstg_message_create();
        obj->msg_args[0] = ev->args[2] + 0x5B;
        obj->msg_args[1] = ev->args[0];
        obj->msg_args[2] = ev->args[1];
        data->wait.msg->show(data->wait.msg, 7, obj->msg_args);
        obj->base.substep++;
        break;
    case 1:
        if (data->wait.obj == NULL) {
            member = &fightstg_battle.state.members[ev->args[0] >> 4][ev->args[1]];
            member->modifiers[ev->args[2]] = 0;
            obj->base.set_step(obj, 0);
        }
        break;
    }
}

void wfightmn_confused_turn(WfightmnMain *obj, WfightmnMainData *data) {
    switch (obj->base.substep) {
    case 0:
    default:
        fightstg_command_set_phase(3);
        obj->base.substep++;
        break;
    case 1:
        if (fightstg_command_is_open() == 0) {
            if (data->command->command == 0) {
                data->wait.obj = fightstg_attack_create(0);
                obj->base.set_step(obj, 2);
            } else {
                obj->base.set_step(obj, 0);
            }
            fightstg_events_add_party_turn(fightstg_events.get_delay(0, 0));
        }
        break;
    }
}

void wfightmn_seal_end(WfightmnMain *obj, WfightmnMainData *data) {
    FightstgEvent *ev = &fightstg_events.events[fightstg_events.taken];
    FightstgMember *member;

    switch (obj->base.substep) {
    case 0:
    default:
        data->wait.msg = fightstg_message_create();
        obj->msg_args[0] = ev->args[2] + 0x57;
        obj->msg_args[1] = ev->args[0];
        obj->msg_args[2] = ev->args[1];
        data->wait.msg->show(data->wait.msg, 7, obj->msg_args);
        obj->base.substep++;
        break;
    case 1:
        if (data->wait.obj == NULL) {
            member = &fightstg_battle.state.members[ev->args[0] >> 4][ev->args[1]];
            member->status &= ~(1 << (ev->args[2] + 4));
            obj->base.set_step(obj, 0);
        }
        break;
    }
}

void wfightmn_blast(WfightmnMain *obj, WfightmnMainData *data) {
    s32 id;
    s16 level;
    s32 stage;
    FightstgMember *member;
    FightstgMember *m; /* the same member, once the scene is done */
    RecordsDigimon *digimon;
    FightstgSlots *models;
    s32 i;

    switch (obj->base.substep) {
    case 0:
    default:
        data->wait.msg = fightstg_message_create();
        obj->msg_args[0] = 0x61;
        obj->msg_args[1] = 0;
        data->wait.msg->show(data->wait.msg, 2, obj->msg_args);
        obj->base.substep++;
        break;
    case 1:
        if (data->wait.obj == NULL) {
            id = gamestate_data.funcs.get_party_member(fightstg_battle.state.current[0]);
            level = gamestate_data.funcs.get_record(id)->stats.values[0];
            if (level < 4) {
                stage = 0;
            } else if (level < 19) {
                stage = 1;
            } else if (level < 39) {
                stage = 2;
            } else if (level < 70) {
                stage = 3;
            } else {
                stage = 4;
            }
            member = &fightstg_battle.state.members[0][fightstg_battle.state.current[0]];
#ifdef PC_PORT
            if (def_finale_trigger_super_chosen()) {
                int partner_id = 0, result_id = 0;
                extern const unsigned char def_str_FinSuperEvo[];

                member->base_digimon = member->digimon;
                member->blasted = 1;
                data->wait.obj = message_box_create(0x1005, (u8 *)def_str_FinSuperEvo, -1);
                (void)partner_id;
                (void)result_id;
                obj->base.substep = 3;
                break;
            }
#endif
            digimon = records_get_digimon_func(records_digimon[id].id);
            member->base_digimon = member->digimon;
            member->digimon = records_digimon[digimon->blast_forms[stage] - 1].id;
#ifdef PC_PORT
            { /* Blast Gauge: the partner's next dark form in its sequence, or after the quest its Chosen Mega */
                s32 row = def_blast_form(id, stage);

                if (row > 0) {
                    member->digimon = records_digimon[row - 1].id;
                }
            }
#endif
            member->blasted = 1;
#ifdef PC_PORT
            def_blast_started(id); /* Blast Gauge: the battle's end takes its price from this Digimon */
#endif
#ifdef PC_PORT
            /* No duration timer: the Blast and Chosen forms last until a KO, a switch or the battle's
             * end, since One More made the timed return read as a bug. Without the 0x13 event nothing else ends the form. */
            if (!def_on()) {
                fightstg_events_start_blast(id);
            }
#else
            fightstg_events_start_blast(id);
#endif
            data->wait.obj = fightstg_digivolve_create(member->digimon, 1);
            obj->base.substep++;
        }
        break;
    case 2:
        models = (FightstgSlots *)heap_objects.find(0x14, -1, -1);
#ifdef PC_PORT
        if (models != NULL && models->get_params(models, 0) != NULL && models->get_params(models, 0)->anim == 0xD) {
#else
        if (models->get_params(models, 0)->anim == 0xD) {
#endif
            m = &fightstg_battle.state.members[0][fightstg_battle.state.current[0]];
            m->hp = m->max_hp;
            if (m->status & 4) {
                i = fightstg_events.find_member(0xB, 0, fightstg_battle.state.current[0]);
                if (i >= 0) {
                    fightstg_events.events[i].type = 0;
                    fightstg_events.events[i].delay = 0;
                }
                m->status &= ~4;
                obj->status_sound = 0;
            }
            obj->base.set_step(obj, 2);
        }
        break;
#ifdef PC_PORT
    case 3:
        if (data->wait.obj == NULL) {
            int partner_id = 0, result_id = 0;

            if (def_finale_dna_chain_next(&partner_id, &result_id)) {
                member = &fightstg_battle.state.members[0][fightstg_battle.state.current[0]];
                member->digimon = result_id;
                data->wait.obj = fightstg_digivolve_create(result_id, 1);
            } else {
                obj->base.set_step(obj, 2);
            }
        }
        break;
#endif
    }
}

void wfightmn_blast_end(WfightmnMain *obj, WfightmnMainData *data) {
    FightstgMember *member;

    switch (obj->base.substep) {
    case 0:
    default:
        member = &fightstg_battle.state.members[0][fightstg_battle.state.current[0]];
        member->digimon = member->base_digimon;
#ifdef PC_PORT
        member->digimon = def_blast_end_form(fightstg_battle.state.current[0], member->digimon); /* back to Rookie */
#endif
        wfightmn_end_blast();
        data->wait.scene = fightstg_entrance_create(member->digimon, 0, wfightmn_update_idle_anim(0, 0));
        obj->base.substep++;
        break;
    case 1:
        if (data->wait.obj == NULL) {
            data->wait.msg = fightstg_message_create();
            obj->msg_args[0] = 0x62;
            obj->msg_args[1] = 0;
            data->wait.msg->show(data->wait.msg, 2, obj->msg_args);
            obj->base.set_step(obj, 2);
        }
        break;
    }
}

void wfightmn_knockout(WfightmnMain *obj, WfightmnMainData *data) {
    FightstgEvent *ev;
    FightstgMember *member;
    FightstgMember *members;
    FightstgMember *enemy;
    FightstgEnemyRecord *digimon;
    FightstgSlots *models;
    s32 side;
    s32 found;
    s32 index;
    s32 i;
    s32 battle_result;
#ifdef PC_PORT
    s32 switch_species;
    static int pvp_ko_switch_menu_retry_logged;
    static int pvp_ko_peer_animation_wait_logged;
    static int pvp_ko_message_completed;
    static u64 pvp_ko_script_started_ms;
    static int pvp_ko_script_watchdog_active;
#endif

    switch (obj->base.substep) {
    case 0:
    default:
#ifdef PC_PORT
        pvp_ko_switch_menu_retry_logged = 0;
        pvp_ko_peer_animation_wait_logged = 0;
        pvp_ko_message_completed = 0;
        pvp_ko_script_started_ms = 0;
        pvp_ko_script_watchdog_active = 0;
#endif
        ev = &fightstg_events.events[fightstg_events.taken];
#ifdef PC_PORT
        if (!def_multiplayer_battle_is_pvp() &&
            ev->args[0] != 0 && fightstg_battle.state.type == 4) {
#else
        if (ev->args[0] != 0 && fightstg_battle.state.type == 4) {
#endif
            data->wait.msg = fightstg_message_create();
            obj->msg_args[0] = 0x8B;
            data->wait.msg->show(data->wait.msg, 1, obj->msg_args);
            obj->base.set_substep(obj, 5);
            break;
        }
        fightstg_events.remove_member(ev->args);
        side = ev->args[0] >> 4;
        member = &fightstg_battle.state.members[side][fightstg_battle.state.current[side]];
        if (side == 0) {
            if (member->boosted != 0) {
                member->boosted = 0;
                fightstg_events_add_boost_end();
            }
            obj->msg_args[0] = 0x50;
            obj->msg_args[1] = 0;
        } else {
            obj->msg_args[0] = 0x51;
            obj->msg_args[1] = 0x10;
        }
        member->power_up = 0;
        member->status = 0;
        member->confusion_power = 0;
        member->sleep_power = 0;
        member->paralysis_power = 0;
#ifdef PC_PORT
        def_member_knockout(side, fightstg_battle.state.current[side]);
        if (def_multiplayer_battle_is_pvp()) {
            if (side == 0) {
                data->wait.obj = fightstg_player_reaction_create(2, 1);
            } else {
                data->wait.script = fightstg_script_create();
                data->wait.script->side = 0;
                data->wait.script->script = 0xE;
                data->wait.script->effect = 0x13;
                data->wait.script->hit_sound = 0x1A;
                data->wait.script->stage = -1;
                data->wait.script->results[3] = 2;
                pvp_ko_script_started_ms = SDL_GetTicks();
                pvp_ko_script_watchdog_active = 1;
            }
            obj->base.set_substep(obj, 8);
            break;
        }
#endif
        data->wait.msg = fightstg_message_create();
        data->wait.msg->show(data->wait.msg, 2, obj->msg_args);
        obj->base.substep++;
        break;
    case 8:
#ifdef PC_PORT
        /* A peer KO reaction script can remain alive indefinitely for a model
         * whose enemy-side reaction never reaches its terminator. The recipient
         * then never sees the KO text or sends the presentation ACK. Keep the
         * normal animation when it completes, but release a stalled PvP script
         * so the KO message/ACK and mandatory switch can continue. */
        if (def_multiplayer_battle_is_pvp() && pvp_ko_script_watchdog_active &&
            data->wait.script != NULL &&
            SDL_GetTicks() - pvp_ko_script_started_ms >= 15000) {
            ev = &fightstg_events.events[fightstg_events.taken];
            port_log("multiplayer: KO reaction script stalled for 15000 ms; ending script and continuing KO presentation side=%d member=%d",
                     (ev->args[0] >> 4) & 1, ev->args[1]);
            data->wait.script->base.set_state(data->wait.script, OBJECT_STATE_END);
            pvp_ko_script_watchdog_active = 0;
        }
#endif
        if (data->wait.obj == NULL) {
#ifdef PC_PORT
            pvp_ko_script_watchdog_active = 0;
#endif
            data->wait.msg = fightstg_message_create();
            data->wait.msg->show(data->wait.msg, 2, obj->msg_args);
            obj->base.set_substep(obj, 9);
        }
        break;
    case 9:
        if (data->wait.obj == NULL)
            obj->base.set_substep(obj, 1);
        break;
    case 1:
        if (data->wait.obj == NULL) {
#ifdef PC_PORT
            if (def_multiplayer_battle_is_pvp() && !pvp_ko_message_completed) {
                ev = &fightstg_events.events[fightstg_events.taken];
                def_multiplayer_battle_ko_message_complete(ev->args[0], ev->args[1]);
                pvp_ko_message_completed = 1;
            }
#endif
            found = -1;
            ev = &fightstg_events.events[fightstg_events.taken];
            members = fightstg_battle.state.members[ev->args[0] >> 4];
            for (i = 0; i < 3; i++) {
                if (members[i].digimon != 0 && members[i].hp != 0) {
                    found = i;
                    break;
                }
            }
            if (found != -1) {
                if (ev->args[0] == 0) {
#ifdef PC_PORT
                    if (def_multiplayer_battle_is_pvp()) {
                        if (!def_multiplayer_battle_ko_switch_ready(ev->args[0], ev->args[1])) {
                            if (!pvp_ko_peer_animation_wait_logged)
                                port_log("multiplayer: waiting for opponent KO animation before opening forced-switch menu member=%d",
                                         ev->args[1]);
                            pvp_ko_peer_animation_wait_logged = 1;
                            break;
                        }
                        pvp_ko_peer_animation_wait_logged = 0;
                        if (!fightstg_command_set_phase(4) || !fightstg_command_is_open()) {
                            if (!pvp_ko_switch_menu_retry_logged)
                                port_log("multiplayer: KO switch menu is not ready; keeping the KO handler open to retry");
                            pvp_ko_switch_menu_retry_logged = 1;
                            break;
                        }
                        pvp_ko_switch_menu_retry_logged = 0;
                        def_multiplayer_battle_begin_forced_switch();
                    } else
#endif
                    fightstg_command_set_phase(4);
                    obj->base.substep = 2;
                } else {
#ifdef PC_PORT
                    if (def_multiplayer_battle_is_pvp()) {
                        def_multiplayer_battle_wait_for_forced_switch();
                        if (!def_multiplayer_battle_take_forced_switch(&found, &switch_species)) break;
                        if (found < 0 || found >= 3 ||
                            fightstg_battle.state.members[1][found].digimon <= 0 ||
                            fightstg_battle.state.members[1][found].hp <= 0 ||
                            records_get_digimon_func(switch_species) == NULL) break;
                        fightstg_battle.state.members[1][found].digimon = switch_species;
                    }
#endif
                    members = fightstg_battle.state.members[1] + found;
                    obj->msg_args[0] = found;
                    obj->msg_args[1] = fightstg_battle.state.current[1];
#ifdef PC_PORT
                    if (def_dri_fighting() || def_purify_fighting()) {
                        obj->base.substep = 7;
                        data->wait.obj = fightstg_digivolve_create_enemy(members->digimon, def_purify_fighting() ? 1 : 0);
                    } else
#endif
                    {
                        obj->base.substep = 3;
                        fightstg_battle.state.current[1] = found;
                        data->wait.scene = fightstg_entrance_create(members->digimon, 1, wfightmn_update_idle_anim(0x10, 0));
                        fightstg_battle.state.current[1] = obj->msg_args[1];
                    }
                }
            } else {
#ifdef PC_PORT
                if (ev->args[0] != 0 && def_finale_on_galacticmon_ko()) {
                    obj->base.substep = 7;
                    obj->msg_args[0] = 1;
                    obj->msg_args[1] = fightstg_battle.state.current[1];
                    data->wait.obj = fightstg_digivolve_create_enemy(fightstg_battle.state.members[1][1].digimon, 1);
                    break;
                }
                /* Waves: the last enemy member fell but the battle has more to come (the DRI's Mega); a fallen slot was
                 * set up again as the next one (any species: the entrance loads it) and comes in as a DRI stage does */
                if (ev->args[0] != 0 && (found = def_enemy_next_wave()) >= 0) {
                    obj->base.substep = 7;
                    obj->msg_args[0] = found;
                    obj->msg_args[1] = fightstg_battle.state.current[1];
                    data->wait.obj = fightstg_digivolve_create_enemy(fightstg_battle.state.members[1][found].digimon,
                                                                     def_purify_fighting() ? 1 : 0);
                    break;
                }
                if (ev->args[0] == 0 && def_blast_plug_last_stand(fightstg_battle.state.current[0])) {
                    s32 cur = fightstg_battle.state.current[0];
                    s32 k;

                    /* Clear any pending Blast/boost-end events for the revived slot and ensure the player acts before
                     * any queued enemy turn (even a faster enemy with a 0-delay second turn). */
                    for (k = 0; k < 99; k++) {
                        if ((fightstg_events.events[k].type == 0x13 || fightstg_events.events[k].type == 8) &&
                            fightstg_events.events[k].args[0] == 0 && fightstg_events.events[k].args[1] == cur) {
                            fightstg_events.events[k].type = 0;
                        } else if (fightstg_events.events[k].type == 3 && fightstg_events.events[k].delay < 1) {
                            fightstg_events.events[k].delay = 1;
                        }
                    }
                    wfightmn_check_regen(cur);
                    k = fightstg_events.find(2);
                    if (k >= 0) {
                        fightstg_events.events[k].delay = 0;
                    } else {
                        fightstg_events_add_party_turn(0);
                    }
                    data->wait.scene = fightstg_entrance_create(members[cur].digimon, 0, wfightmn_update_idle_anim(0, 0));
                    obj->base.substep = 6;
                    break;
                }
#endif
                battle_result = ev->args[0] == 0 ? 2 : 1;
#ifdef PC_PORT
                if (def_multiplayer_battle_is_pvp()) {
                    if (def_multiplayer_battle_local_is_raider()) {
                        /* Local event prediction must never decide a PvP winner.
                         * The Raider waits until the Defender resolves its roster. */
                        if (def_multiplayer_battle_waiting_for_authoritative_result()) break;
                        battle_result = def_multiplayer_battle_result_local();
                        if (battle_result != 1 && battle_result != 2) break;
                    }
                    port_log("multiplayer: roster exhausted local=%s side=%d member=%d result=%d",
                             def_multiplayer_battle_local_is_raider() ? "raider" : "defender",
                             ev->args[0] >> 4,
                             fightstg_battle.state.current[ev->args[0] >> 4], battle_result);
                }
#endif
                if (battle_result == 2) {
                    data->wait.msg = fightstg_message_create();
#ifdef PC_PORT
                    if (!def_multiplayer_battle_is_pvp() || fightstg_events.find(1) < 0 ||
                        fightstg_events.result != battle_result)
#endif
                    fightstg_events_end_battle((s8)battle_result);
#ifdef PC_PORT
                    if (def_multiplayer_battle_is_pvp())
                        def_multiplayer_battle_publish_result(battle_result);
#endif
                    sound_module.play(0x60040008);
                    obj->msg_args[0] = 0x53;
                    obj->base.set_step(obj, 2);
                    data->intro_camera = fightstg_defeat_camera_create();
                    data->wait.msg->show(data->wait.msg, 1, obj->msg_args);
                } else {
#ifdef PC_PORT
                    if (!def_multiplayer_battle_is_pvp() || fightstg_events.find(1) < 0 ||
                        fightstg_events.result != battle_result)
#endif
                    fightstg_events_end_battle((s8)battle_result);
#ifdef PC_PORT
                    if (def_multiplayer_battle_is_pvp())
                        def_multiplayer_battle_publish_result(battle_result);
#endif
                    if (fightstg_battle.state.type != 6) {
                        sound_module.play(0x6004001E);
                    }
                    obj->msg_args[0] = 0x52;
                    obj->base.set_step(obj, 0x18);
                    obj->msg_args[1] = gfx_module.funcs.get_time();
                    obj->msg_args[2] = 100;
                    models = (FightstgSlots *)heap_objects.find(0x14, -1, -1);
#ifdef PC_PORT
                    if (models != NULL && models->get_params(models, 0) != NULL) {
                        models->get_params(models, 0)->anim = 0xD;
                    }
#else
                    models->get_params(models, 0)->anim = 0xD;
#endif
#ifdef PC_PORT
                    if (port_mod_battle_menu != 0) {
                        fightstg_notice_push_entry(0x7F, 0x52, 95);
                    } else
#endif
                    {
                        data->wait.msg = fightstg_message_create();
                        data->wait.msg->show(data->wait.msg, 1, obj->msg_args);
                    }
                }
            }
        }
        break;
    case 2:
        if (fightstg_command_is_open() == 0) {
            obj->base.set_step(obj, 5);
            obj->base.substep = 1;
        }
        break;
    case 3:
        if (data->wait.scene->done != 0) {
            fightstg_battle.state.current[1] = obj->msg_args[0];
#ifdef PC_PORT
            if (def_multiplayer_battle_is_pvp()) def_multiplayer_battle_end_forced_switch();
            def_dri_stage_enters(obj->msg_args[0]); /* a DRI simulation's next stage, its callout */
            def_purify_stage_enters(obj->msg_args[0]); /* a purification's next dark form */
#endif
            obj->base.substep++;
        }
        break;
    case 4:
        if (data->wait.obj == NULL) {
            enemy = fightstg_battle.state.members[1];
            digimon = fightstg_enemy_records.get((enemy + fightstg_battle.state.current[1])->digimon);
            data->wait.msg = fightstg_message_create();
            obj->msg_args[0] = digimon->name;
            data->wait.msg->show(data->wait.msg, 13, obj->msg_args);
            obj->base.set_step(obj, 2);
        }
        break;
    case 5:
        switch (obj->base.timer) {
        case 0:
        default:
            if (data->wait.obj == NULL) {
#ifdef PC_PORT
                if (def_multiplayer_battle_is_pvp()) {
                    ev = &fightstg_events.events[fightstg_events.taken];
                    def_multiplayer_battle_ko_message_complete(ev->args[0], ev->args[1]);
                }
#endif
                fightstg_battle.state.type = 5;
                fightstg_battle.state.current[1] = 1;
                data->wait.scene = fightstg_entrance_create(fightstg_battle.state.members[1][1].digimon, 1, 0);
                fightstg_battle.state.current[1] = 0;
                obj->base.timer++;
            }
            break;
        case 1:
            if (data->wait.scene->done != 0) {
                fightstg_battle.state.members[1][0] = fightstg_battle.state.members[1][1];
                fightstg_battle.state.current[1] = 0;
                fightstg_battle.state.members[1][1].digimon = 0;
                obj->base.timer++;
            }
            break;
        case 2:
            index = fightstg_events.find(3);
            if (index >= 0) {
                fightstg_events.events[index].delay = 0;
            }
            obj->base.set_step(obj, 2);
            break;
        }
        break;
#ifdef PC_PORT
    case 6:
        if (data->wait.obj == NULL) {
            data->wait.msg = fightstg_message_create();
            obj->msg_args[0] = 3;
            obj->msg_args[1] = 0;
            data->wait.msg->show(data->wait.msg, 23, obj->msg_args);
            obj->base.set_step(obj, 2);
        }
        break;
    case 7:
        if (data->wait.obj == NULL) {
            fightstg_battle.state.current[1] = obj->msg_args[0];
            def_dri_stage_enters(obj->msg_args[0]);
            def_purify_stage_enters(obj->msg_args[0]);
            def_finale_stage_enters();
            enemy = fightstg_battle.state.members[1];
            digimon = fightstg_enemy_records.get((enemy + fightstg_battle.state.current[1])->digimon);
            data->wait.msg = fightstg_message_create();
            obj->msg_args[0] = digimon->name;
            data->wait.msg->show(data->wait.msg, 13, obj->msg_args);
            obj->base.set_step(obj, 2);
        }
        break;
#endif
    }
}

void wfightmn_boost_end(WfightmnMain *obj, WfightmnMainData *data) {
    FightstgEvent *ev = &fightstg_events.events[fightstg_events.taken];
    FightstgMember *member;

    member = &fightstg_battle.state.members[0][ev->args[1]];
    member->boosted = 0;
    data->wait.msg = fightstg_message_create();
    obj->msg_args[0] = 0x59;
    obj->msg_args[1] = ev->args[0];
    obj->msg_args[2] = ev->args[1];
    data->wait.msg->show(data->wait.msg, 7, obj->msg_args);
    obj->base.set_step(obj, 2);
}

void wfightmn_revert_form(WfightmnMain *obj, WfightmnMainData *data) {
    FightstgMember *member;
    s32 i;

    switch (obj->base.substep) {
    case 0:
    default:
        i = gamestate_data.funcs.get_party_member(fightstg_battle.state.current[0]);
        member = &fightstg_battle.state.members[0][fightstg_battle.state.current[0]];
        member->digimon = records_digimon[i].id;
        member->power_up = 0;
        wfightmn_end_blast();
        i = fightstg_events.find_member(8, 0, fightstg_battle.state.current[0]);
        if (i >= 0) {
            fightstg_events.events[i].type = 0;
        }
        data->wait.scene = fightstg_entrance_create(member->digimon, 0, wfightmn_update_idle_anim(0, 0));
        obj->base.substep++;
        break;
    case 1:
        if (data->wait.obj == NULL) {
            data->wait.msg = fightstg_message_create();
            obj->msg_args[0] = 0x47;
            obj->msg_args[1] = 0;
            data->wait.msg->show(data->wait.msg, 2, obj->msg_args);
            obj->base.set_step(obj, 2);
        }
        break;
    }
}

void wfightmn_victory_wait(WfightmnMain *obj, WfightmnMainData *data) {
    switch (obj->base.substep) {
    case 0:
    default:
        if (data->wait.obj != NULL) {
            if (obj->msg_args[2] < gfx_module.funcs.get_time() - obj->msg_args[1]) {
                data->wait.msg->close(data->wait.msg);
                obj->base.substep++;
            }
            break;
        }
#ifdef PC_PORT
        if (port_mod_battle_menu != 0 && obj->msg_args[2] >= gfx_module.funcs.get_time() - obj->msg_args[1]) {
            break;
        }
#endif
        obj->base.set_step(obj, 0);
        break;
    case 1:
        if (data->wait.obj != NULL) {
            data->wait.obj->state = OBJECT_STATE_END;
        }
        obj->base.set_step(obj, 0);
        break;
    }
}

void wfightmn_boss_enters(WfightmnMain *obj, WfightmnMainData *data) {
    RecordsTechnique *rec;
    RecordsTechnique *tech;
    s32 i;

    switch (obj->base.substep) {
    case 0:
    default:
        fightstg_battle.state.type = 6;
        fightstg_battle.state.current[1] = 2;
        data->wait.scene = fightstg_entrance_create(fightstg_battle.state.members[1][2].digimon, 1, 0);
        fightstg_battle.state.current[1] = 0;
        obj->base.substep++;
        break;
    case 1:
        if (data->wait.scene->done != 0) {
            fightstg_battle.state.members[1][0] = fightstg_battle.state.members[1][2];
            fightstg_battle.state.current[1] = 0;
            fightstg_battle.state.members[1][2].digimon = 0;
            obj->base.substep++;
        }
        break;
    case 2:
        if (data->wait.obj == NULL) {
            rec = &records_techniques[0x1B7];
            *rec = records_techniques[0x1BA];
            if (fightstg_battle.state.copied_tech != 0) {
                tech = &records_techniques[fightstg_battle.state.copied_tech - 1];
                if (tech->anim_script != 5 && tech->anim_script != 12) {
                    if (tech->kind >= 2 && (tech->kind < 9 || tech->kind > 10) && tech->kind != 12) {
                        rec->kind = tech->kind;
                        rec->effect_power = tech->effect_power;
                        rec->effect_chance = tech->effect_chance;
                        for (i = 0; wfightmn_kind_effects[i].kind != -1; i++) {
                            if (wfightmn_kind_effects[i].kind == tech->kind) {
                                rec->anim_effect = wfightmn_kind_effects[i].effect;
                                rec->hit_sound = wfightmn_kind_effects[i].hit_sound;
                                rec->anim_stage = 0;
                                break;
                            }
                        }
                    }
                    if (tech->defense_stat >= 2) {
                        rec->defense_stat = tech->defense_stat;
                        rec->element_power = tech->element_power;
                        if (rec->kind < 2) {
                            i = 0;
                            while (1) {
                                if (wfightmn_stat_effects[i].stat == tech->defense_stat) {
                                    rec->anim_effect = wfightmn_stat_effects[i].effect;
                                    rec->hit_sound = wfightmn_stat_effects[i].hit_sound;
                                    rec->anim_stage = wfightmn_stat_effects[i].stage;
                                    break;
                                }
                                i++;
                            }
                        }
                    }
                }
                data->wait.msg = fightstg_message_create();
                obj->msg_args[0] = fightstg_battle.state.copied_tech;
                data->wait.msg->show(data->wait.msg, 22, obj->msg_args);
                obj->base.substep = 3;
            } else {
                obj->base.substep = 4;
            }
        }
        break;
    case 3:
        if (data->wait.obj == NULL) {
            obj->base.substep++;
        }
        break;
    case 4:
        obj->base.set_step(obj, 2);
        break;
    }
}

void wfightmn_final_phase_end(WfightmnMain *obj, WfightmnMainData *data) {
    FightstgNewEvent event;
    s32 i = fightstg_events.find(3);

    if (i >= 0) {
        fightstg_events.events[i].type = 0;
    }
    event.type = 3;
    event.delay = 1;
    event.args[0] = -1;
    fightstg_events.add_first(&event);
    fightstg_battle.state.members[1][0].modifiers[3] = 0;
    fightstg_battle.state.members[1][0].modifiers[1] = 0;
    obj->base.set_step(obj, 2);
}

void wfightmn_run_events(WfightmnMain *obj) {
    WfightmnMainData *data = (WfightmnMainData *)obj->base.children;
    s32 next_event_type;
    s32 next_event_side;
    s32 next_event_member;
    s32 next_event_context;

    switch (obj->base.step) {
    default:
        if (obj->base.step >= 3 && obj->base.step < 27) {
            wfightmn_handlers[obj->base.step](obj, data);
        } else {
            obj->base.set_step(obj, 1);
#ifdef PC_PORT
            def_events_before_take();
            next_event_type = fightstg_events_peek_next(&next_event_side, &next_event_member,
                                                        &next_event_context);
            if (def_multiplayer_battle_is_pvp() &&
                !def_multiplayer_battle_before_event(next_event_type, next_event_side, next_event_member,
                                                     next_event_context)) {
                obj->base.set_step(obj, 0);
                return;
            }
#endif
            if ((obj->base.substep = fightstg_events.take_next()) == 0) {
                fightstg_events_add_party_turn(0);
                fightstg_events_add_enemy_turn(fightstg_events.get_delay(0, 0) / 2);
                obj->base.set_step(obj, 0);
            }
#ifdef PC_PORT
            else def_multiplayer_battle_after_event_take(&obj->base.substep);
#endif
        }
        break;
    case 0:
        obj->base.set_step(obj, 1);
#ifdef PC_PORT
        def_events_before_take(); /* an owed extra action makes the party's turn the next event */
        next_event_type = fightstg_events_peek_next(&next_event_side, &next_event_member,
                                                    &next_event_context);
        if (def_multiplayer_battle_is_pvp() &&
            !def_multiplayer_battle_before_event(next_event_type, next_event_side, next_event_member,
                                                 next_event_context)) {
            obj->base.set_step(obj, 0);
            return;
        }
#endif
        obj->base.substep = fightstg_events.take_next();
#ifdef PC_PORT
        if (obj->base.substep != 0) def_multiplayer_battle_after_event_take(&obj->base.substep);
#endif
        break;
    case 1:
        switch (obj->base.substep) {
        default:
            obj->base.set_step(obj, 3);
            break;
        case 1:
            obj->base.set_step(obj, 7);
            break;
        case 3:
#ifdef PC_PORT
            def_enemy_turn_begins(); /* an open enemy that acts is closed */
#endif
            if (fightstg_battle.state.type == 5) {
                data->wait.obj = fightstg_scripted_turn_create();
                obj->base.set_step(obj, 2);
            } else if (fightstg_battle.state.type == 6) {
                data->wait.obj = fightstg_boss_turn_create(0, 0);
                obj->base.set_step(obj, 2);
            } else {
                (fightstg_battle.state.members[1] + fightstg_battle.state.current[1])->turns++;
                data->wait.obj = fightstg_enemy_turn_create();
                obj->base.set_step(obj, 2);
            }
            break;
        case 4:
            obj->base.set_step(obj, 8);
            break;
        case 5:
            obj->base.set_step(obj, 9);
            break;
        case 6:
            obj->base.set_step(obj, 10);
            break;
        case 7:
            obj->base.set_step(obj, 11);
            break;
        case 9:
            obj->base.set_step(obj, 12);
            break;
        case 10:
            obj->base.set_step(obj, 13);
            break;
        case 11:
            obj->base.set_step(obj, 14);
            break;
        case 12:
            obj->base.set_step(obj, 15);
            break;
        case 13:
        case 14:
        case 15:
            obj->base.set_step(obj, 16);
            break;
        case 16:
        case 17:
            obj->base.set_step(obj, 18);
            break;
        case 18:
            obj->base.set_step(obj, 19);
            break;
        case 19:
            obj->base.set_step(obj, 20);
            break;
        case 20:
            obj->base.set_step(obj, 21);
            break;
        case 21:
            obj->base.set_step(obj, 22);
            break;
        case 22:
            obj->base.set_step(obj, 23);
            break;
        case 23:
            obj->base.set_step(obj, 25);
            break;
        case 24:
            obj->base.set_step(obj, 26);
            break;
        }
        break;
    case 2:
        if (data->wait.obj == NULL) {
#ifdef PC_PORT
            if (def_multiplayer_battle_is_pvp() && fightstg_events.taken >= 0 &&
                fightstg_events.taken < 99) {
                FightstgEvent *event = &fightstg_events.events[fightstg_events.taken];
                def_multiplayer_battle_after_event_complete(fightstg_events.taken_type,
                                                             event->args[0], event->args[1], event->args[2],
                                                             event->args[3]);
            }
#endif
            obj->base.set_step(obj, 0);
        }
        break;
    }
}

/* The overlay's entry (FIGHTSTG's fightstg_main_update keeps the object it returns): creates the battle's
 * main object (wfightmn_main_update, 0x74 bytes) and clears the battle state and the last battle's results. */
Object *wfightmn_main_create(void) {
    Object *obj = object_create(wfightmn_main_update, sizeof(WfightmnMain), sizeof(WfightmnMainData), 0xC);

    heap_funcs.bzero(&fightstg_battle.state, sizeof(FightstgBattleState));
    heap_funcs.bzero(&records_battle_results, 0x12); /* PC_PORT: a byte count: the fields before unk_12 (pointer-free) */
    return obj;
}

void wfightmn_note_copied_tech(u8 side, s32 id) {
    RecordsTechnique *tech = &records_techniques[id - 1];
    s32 flag;
    u8 kind;

    if (side == 0 && fightstg_battle.state.type == 4) {
        flag = 0;
        if (tech->anim_script != 5 && tech->anim_script != 12) {
            kind = tech->kind;
            if (kind >= 2 && (kind < 9 || kind > 10) && kind != 12) {
                flag = 1;
            }
            if (tech->defense_stat >= 2) {
                flag = 1;
            }
            if (flag) {
                fightstg_battle.state.copied_tech = id;
            }
        }
    }
}

void wfightmn_add_gauge(u8 side, s32 value) {
    FightstgMember *member = &fightstg_battle.state.members[0][fightstg_battle.state.current[0]];
    s32 id = gamestate_data.funcs.get_party_member(fightstg_battle.state.current[0]);

#ifdef PC_PORT
    /* Blast Gauge: the definitive gauge fills with the party's offence (def_action_resolved) and only the
     * player sets it off (the battle menu's Blast): the damage taken neither fills it nor triggers it. */
    if (!def_blast_auto()) {
        return;
    }
#endif
    if (side != 0 && value != 0 && member->hp != 0 && member->blasted == 0) {
        records_state.gauges[id] += fightstg_rules.get_gauge_gain(value);
        if (records_state.gauges[id] >= 1000) {
            records_state.gauges[id] = 1000;
            fightstg_events_add_gauge_full();
        }
    }
}

/* Per kind fightstg_action.effects[2..12]: the script's two values (wfightmn_tech_script_create). */
typedef struct WfightmnActionEffect {
    /* 0x0 */ s32 effect;
    /* 0x4 */ s32 hit_sound;
} WfightmnActionEffect; /* size 0x8 */

extern WfightmnActionEffect wfightmn_action_effects[11];

/* Creates the script object (fightstg_script_create) for `side` using technique `id` on the other side's acting
 * member: which script and stage it plays (script, stage, effect, hit_sound), each hit's outcome (results) and the
 * value it deals, then passes the value on (wfightmn_update_idle_anim and friends). */
void *wfightmn_tech_script_create(u8 side, s32 id) {
    s32 s = side != 0;
    RecordsTechnique *tech = &records_techniques[id - 1];
    FightstgStats *atk = fightstg_rules.get_stats(side, 1, fightstg_battle.state.current[s]);
    FightstgStats *def = fightstg_rules.get_stats(0x10 - side, 0, fightstg_battle.state.current[1 - s]);
    FightstgScript *script = fightstg_script_create();
    FightstgMember *members;
    s32 value;
    s32 i;
    s32 n;
    s32 stage;

    script->side = side;
    if (side == 0) {
        if (tech->anim_script == 5) {
            if (atk->multi_hit != 0) {
                script->script = 8;
                script->effect = tech->anim_effect;
                script->hit_sound = tech->hit_sound;
            } else {
                for (i = 2; i < 13; i++) {
                    if (fightstg_action.effects[i] != 0) {
                        script->script = 6;
                        script->effect = wfightmn_action_effects[i - 2].effect;
                        script->hit_sound = wfightmn_action_effects[i - 2].hit_sound;
                        break;
                    }
                }
                if (script->script == 0) {
                    for (i = 0; i < 3; i++) {
                        if (atk->strong_types[i] >= 2 && atk->strong_types[i] == def->type) {
                            script->script = 6;
                            script->effect = tech->anim_effect;
                            script->hit_sound = tech->hit_sound;
                            break;
                        }
                    }
                }
                if (script->script == 0) {
                    script->script = tech->anim_script;
                    script->effect = tech->anim_effect;
                    script->hit_sound = tech->hit_sound;
                }
            }
        } else {
            if (tech->kind < 2 && tech->element == 2 && tech->anim_script == 6 && atk->multi_hit != 0) {
                script->script = 8;
            } else {
                script->script = tech->anim_script;
            }
            script->effect = tech->anim_effect;
            script->hit_sound = tech->hit_sound;
            if (tech->defense_stat >= 2 || (tech->strong_type >= 2 && tech->strong_type == def->type)) {
                script->stage = tech->anim_stage;
            } else {
                script->stage = -1;
            }
        }
        if (script->stage <= 0) {
            if (atk->attack_element >= 2) {
                if (tech->defense_stat >= 2) {
                    n = tech->defense_stat - 2;
                } else {
                    n = atk->attack_element - 2;
                }
                stage = n * 3 + 0x21;
                if (atk->attack_element_power >= 0x40) {
                    script->stage = stage + 1;
                } else {
                    script->stage = stage;
                }
            } else if (tech->strong_type < 2) {
                for (i = 0; i < 3; i++) {
                    if (atk->strong_types[i] == 2 && def->type == atk->strong_types[i]) {
                        script->stage = 0x35;
                        break;
                    }
                    if (atk->strong_types[i] == 10 && def->type == 10) {
                        script->stage = 0x36;
                        break;
                    }
                }
            }
        }
    } else {
        script->script = tech->anim_script;
        script->effect = tech->anim_effect;
        script->hit_sound = tech->hit_sound;
        if (tech->defense_stat >= 2 || (tech->strong_type >= 2 && tech->strong_type == def->type)) {
            script->stage = tech->anim_stage;
        } else {
            script->stage = -1;
        }
    }

    members = fightstg_battle.state.members[1 - s];
    if (id == 0x1B5) {
        value = 9999;
        script->results[3] = 1;
    } else if (tech->kind == 0x1F) {
        if ((s16)fightstg_action.hit_count != 0) {
            value = fightstg_action.damages[0] + fightstg_action.damages[1];
            if (members[fightstg_battle.state.current[1 - s]].hp - value <= 0) {
                if ((s16)fightstg_action.hit_count == 1) {
                    script->results[0] = 3;
                } else {
                    script->results[0] = 0;
                }
                script->results[3] = 2;
            } else {
                for (i = 0; i < 2; i++) {
                    if (fightstg_action.hits[i] != 0) {
                        script->results[i * 3] = 0;
                    } else {
                        script->results[i * 3] = 3;
                    }
                }
            }
        } else {
            value = 0;
            script->results[0] = 3;
            script->results[3] = 3;
        }
    } else if (fightstg_action.effects[9] != 0) {
        value = (s16)fightstg_action.hit_count * fightstg_action.damage;
        if (members[fightstg_battle.state.current[1 - s]].hp - value <= 0) {
            for (i = 0; i < (s16)fightstg_action.hit_count - 1; i++) {
                if (fightstg_action.hits[i] != 0) {
                    script->results[i] = 0;
                } else {
                    script->results[i] = 3;
                }
            }
            script->results[3] = 2;
        } else {
            for (i = 0; i < fightstg_action.strikes - 1; i++) {
                if (fightstg_action.hits[i] != 0) {
                    script->results[i] = 0;
                } else {
                    script->results[i] = 3;
                }
            }
            if (fightstg_action.hits[i] != 0) {
                script->results[3] = 1;
            } else {
                script->results[3] = 3;
            }
        }
    } else if (fightstg_action.effects[6] != 0) {
        script->results[3] = 2;
        value = 9999;
    } else if (tech->kind == 0x23 && fightstg_action.effects[0x23] != 0) {
        script->results[3] = 1;
        value = fightstg_action.damage;
    } else if (tech->element == 2 || tech->element == 3) {
        if (fightstg_action.hits[0] != 0) {
            if (members[fightstg_battle.state.current[1 - s]].hp - fightstg_action.damage <= 0) {
                script->results[3] = 2;
            } else {
                script->results[3] = 1;
            }
            value = fightstg_action.damage;
        } else {
            script->results[3] = 3;
            value = 0;
        }
    } else {
        switch (id) {
        case 0x64:
        case 0x177:
            value = -9999;
            break;
        case 0xB8:
        case 0xB9:
        case 0xBA:
        case 0xBB:
        case 0xBC:
        case 0x190:
            value = -fightstg_rules.get_heal(side, id);
            break;
        default:
            value = 0;
            break;
        }
    }

#ifdef PC_PORT
    def_action_resolved(side, id, value); /* definitive combat: stagger and the chain of extra actions */
#endif
    if (tech->element == 2 || tech->element == 3) {
        wfightmn_note_copied_tech(side, id);
        wfightmn_count_boss_hits(side, value);
        wfightmn_update_idle_anim(0x10 - side, value);
        if (fightstg_action.effects[8] != 0) {
            wfightmn_update_idle_anim(side, -fightstg_action.drained);
        }
    } else {
        wfightmn_check_final_phase_end(side);
        wfightmn_update_idle_anim(side, value);
    }
    return script;
}

s32 wfightmn_update_idle_anim(u8 side, s32 amount) {
    WfightmnMainData *data;
    s32 s;
    FightstgMember *member;

    s = side >> 4;
    data = (WfightmnMainData *)heap_objects.find(0xC, -1, -1)->children;
#ifdef PC_PORT
    {
        s32 pose = def_idle_pose(side); /* definitive combat: the tired pose is the stagger's, never HP's */

        if (pose >= 0) {
            data->slots->set_idle_anim(data->slots, side, pose);
            return pose;
        }
    }
#endif

    if (side == 0x10 && fightstg_battle.state.type == 6) {
        data->slots->set_idle_anim(data->slots, side, fightstg_battle.state.final_phase);
    } else {
        member = &fightstg_battle.state.members[s][fightstg_battle.state.current[s]];
        if (member->hp - amount > member->max_hp / 4) {
            data->slots->set_idle_anim(data->slots, side, 0);
            return 0;
        }
        data->slots->set_idle_anim(data->slots, side, 1);
    }
    return 1;
}

void wfightmn_count_boss_hits(u8 side, s32 value) {
    if (fightstg_battle.state.type == 6 && side == 0 && fightstg_battle.state.final_phase == 0 && value != 0) {
        if (++fightstg_battle.state.hits >= 3) {
            fightstg_events_start_final_phase();
            wfightmn_update_idle_anim(0x10, value);
        }
    }
}

void wfightmn_check_final_phase_end(u8 arg0) {
    if (fightstg_battle.state.type == 6 && arg0 == 0 && fightstg_battle.state.final_phase != 0) {
        fightstg_events_end_final_phase();
    }
}

/* Caps the damage `value` (dealt `count` times, or once for 0) dealt to `side` 0 in battle kinds 1 and 2 so the
 * member keeps an eleventh of its max HP (kind 3: none). `count` is an s32 here (include/wfightmn.h). */
s32 wfightmn_cap_damage(u8 side, s32 value, s32 count) {
    s32 other = side == 0;
    FightstgMember *member = &fightstg_battle.state.members[other][fightstg_battle.state.current[other]];
    s32 limit;
    s32 total;

    switch (fightstg_battle.state.type) {
    case 1:
    case 2:
        if (side == 0) {
            limit = (s16)(member->max_hp / 11);
            if (count != 0) {
                total = value * count;
                if (limit < member->hp) {
                    if (member->hp - total < limit) {
                        value = (member->hp - limit) / count;
                    }
                } else {
                    value = 0;
                }
            } else if (limit < member->hp) {
                if (member->hp - value < limit) {
                    value = member->hp - limit;
                }
            } else {
                value = 0;
            }
        }
        break;
    case 3:
        if (side == 0) {
            value = 0;
        }
        break;
    }
    return value;
}

/* The overlay's .data: all of it is this file's. */
RECT wfightmn_screen_rect = { 0, 0, 320, 240 };
WfightmnKindEffect wfightmn_kind_effects[7] = {
    { 2, 19, 26 }, { 3, 20, 26 }, { 4, 21, 27 }, { 5, 22, 50 }, { 6, 26, 50 }, { 8, 28, 39 }, { -1, 37, 49 },
};
WfightmnStatEffect wfightmn_stat_effects[8] = {
    { 2, 5, 64, 34 }, { 3, 9, 45, 37 }, { 4, 11, 44, 40 }, { 5, 14, 29, 43 },
    { 6, 16, 44, 46 }, { 7, 65, 64, 49 }, { 8, 7, 64, 52 }, { -1, 0, 0, 0 },
};
void wfightmn_escape(WfightmnMain *obj, WfightmnMainData *data);
void wfightmn_knockout(WfightmnMain *obj, WfightmnMainData *data);
void wfightmn_boss_enters(WfightmnMain *obj, WfightmnMainData *data);
void (*wfightmn_handlers[27])(WfightmnMain *obj, WfightmnMainData *data) = {
    NULL,
    NULL,
    NULL,
    wfightmn_party_turn,
    wfightmn_digivolve,
    wfightmn_switch_member,
    wfightmn_team_tech,
    wfightmn_battle_end,
    wfightmn_escape,
    wfightmn_regen_end,
    wfightmn_regen,
    wfightmn_field_end,
    wfightmn_poison,
    wfightmn_status_end,
    wfightmn_status_end,
    wfightmn_status_end,
    wfightmn_modifier_end,
    wfightmn_confused_turn,
    wfightmn_seal_end,
    wfightmn_blast,
    wfightmn_blast_end,
    wfightmn_knockout,
    wfightmn_boost_end,
    wfightmn_revert_form,
    wfightmn_victory_wait,
    wfightmn_boss_enters,
    wfightmn_final_phase_end,
};
WfightmnActionEffect wfightmn_action_effects[11] = {
    { 19, 26 }, { 20, 26 }, { 21, 27 }, { 22, 50 }, { 26, 50 }, { 0, 0 },
    { 28, 39 }, { 0, 0 }, { 46, 30 }, { 0, 59 }, { 31, 58 },
};
