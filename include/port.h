#ifndef PORT_H
#define PORT_H

/* Hooks for the PC port (docs/PORT.md "Hook macros (`include/port.h`)"; the
 * contract with the port stack: psxstack's GAME_CONTRACT.md "2. The hook header").
 *
 * Every macro here has two sides:
 *  - without PC_PORT (the PS1 matching build) it expands to exactly the code the game unit had before, so no byte of
 *    the EXE or of an overlay changes; this side is all here, and needs nothing from the port;
 *  - with -DPC_PORT (the 64-bit host build) the generic macros come from the stack's port/include/psxstack/hooks.h
 *    (included below), which expands them to forms that use the port_* functions and objects it declares, implemented
 *    under port/runtime/ (overlay manager, memory arena, interrupt pump). This file adds the game's own hooks: the
 *    typed slot-function macros (WSTAG_ENTRY, OVERLAY_ENTRY) and the mods' flags.
 *
 * common.h includes this file after its typedefs: no unit includes it directly.
 *
 * Addresses (port/game/game.json, the game's description): the host keeps the PS1's addresses as the *names* of things
 * that live in the overlay slots.
 *  - slot 1 (tier 1): 0x80082CB0 (main_overlay_base), the 19 stage overlays;
 *  - slot 2 (tier 2): 0x800A5DE0 (main_file_base), WFIGHTMN/WFIGHTTS, the 293 WSTAG files and data files;
 *  - heap: 0x800AB800..0x801FF000 (heap.c).
 * A function in a slot is a *tag* on the host: the PS1 address as an integer in a function-pointer variable
 * (SLOT_FUNC), which is a constant expression and so works in the static tables. A tag is never called directly:
 * OVERLAY_FN turns it into the host function at the call. Data in a slot is slot-relative (SLOT_PTR). */

#ifndef PC_PORT
/* ===================================================== PS1 ===================================================== */

/* --- Waits ---
 * PLATFORM_WAIT(): the body of a busy-wait that only an interrupt (vsync, CD, GPU) can end:
 *     while (gfx_frame_pending != 0) { PLATFORM_WAIT(); }
 * PS1: nothing (an empty statement). Host: port_wait() runs the pending "interrupts" (the vsync callback, the CD
 * callbacks, the GPU going idle) so that the condition can change. */
#define PLATFORM_WAIT()

/* PLATFORM_HALT(): the body of a deliberate endless loop (FIELDSTG's fieldstg_find_stage, when the map has no stage):
 *     while (1) { PLATFORM_HALT(); }
 * PS1: nothing. Host: port_halt() reports the place and stops; it does not return. */
#define PLATFORM_HALT()

/* --- The scratchpad stack (heap_run_object) ---
 * PORT_SCRATCHPAD_STACK_ENTER(top): saves $sp at `top` and sets $sp 16 bytes below it (the original's inline asm);
 * PORT_SCRATCHPAD_STACK_LEAVE(): returns to the saved stack. PS1: heap.c's SET_SCRATCHPAD_STACK/RESTORE_STACK, text
 * for text. Host: nothing, the object runs on the normal stack. */
#define PORT_SCRATCHPAD_STACK_ENTER(top)                                                           \
    __asm__ volatile("addu $8, %0, $0\n\tsw $29, 0($8)\n\taddiu $8, $8, -16\n\taddu $29, $8, $0" \
                     :                                                                             \
                     : "r"(top)                                                                    \
                     : "$8", "memory")
#define PORT_SCRATCHPAD_STACK_LEAVE() __asm__ volatile("addiu $29, $29, 16\n\tlw $29, 0($29)" : : : "memory")

/* --- Overlay loads (overlay_load_stage, overlay_load_file) ---
 * OVERLAY_COPY(tier, file, dst, src, size): copies the file `file` (its file ID; `src`, `size` bytes) into the slot
 * of `tier` (1 or 2) at `dst`. PS1: memcpy(dst, src, size) (GCC's built-in, as before). Host: port_overlay_load():
 * the overlay manager makes `file` the tier's current overlay and restores its .data/.bss to the load-time contents;
 * a file that is not code (WSTAG260, ...) is copied into the slot buffer. All five arguments are evaluated once on
 * both sides. */
#define OVERLAY_COPY(tier, file, dst, src, size) memcpy((dst), (src), (size))

/* --- Pointers and integers ---
 * PTR_ADD(type, ofs, base): an offset-table resolve, `ofs` bytes from the pointer `base`, as `type`.
 * PS1: ((type)((ofs) + (s32)(base))): the integer addition the original has, with the offset on the left.
 * Host: pointer arithmetic. */
#define PTR_ADD(type, ofs, base) ((type)((ofs) + (s32)(base)))

/* PTR_TO_S32(p) / S32_TO_PTR(type, v): a pointer kept in an s32 (a struct field, an s32 argument) and back.
 * PS1: plain casts. Host: port_ptr_to_s32()/port_s32_to_ptr(): NULL <-> 0, otherwise a pointer into the port's
 * memory arena <-> its PS1-style address (anything else is a fatal error there). Retyping the field to a pointer is
 * the better fix where it keeps the bytes. */
#define PTR_TO_S32(p) ((s32)(p))
#define S32_TO_PTR(type, v) ((type)(v))

/* PTR_TO_U32(p): the pointer's bits, for the 24-bit ordering-table tags (gfx_compact_ot's `(u32)q & mask`, libgpu.h's
 * setaddr). PS1: (u32)(p). Host: the pointer's word offset in the tag window (port_ptr_to_u32: the game's static data
 * and the arena), which the shim's DrawOTag resolves against the window's base; anything else is a fatal error. */
#define PTR_TO_U32(p) ((u32)(p))

/* --- Things at fixed addresses ---
 * SLOT_FUNC(type, addr): a function of whatever overlay is in a slot, as the function-pointer type `type`.
 * PS1: ((type)(addr)). Host: a tag (see the top of the file); call it through OVERLAY_FN. Valid in static
 * initializers on both sides. */
#define SLOT_FUNC(type, addr) ((type)(addr))

/* WSTAG_ENTRY(addr): a map's entry in the tier 2 slot (fieldstg_stages, fieldstg_stages_2d).
 * OVERLAY_ENTRY(addr): a stage overlay's entry in the tier 1 slot (overlay_entries). */
#define WSTAG_ENTRY(addr) ((void *(*)())(addr))
#define OVERLAY_ENTRY(addr) ((s32 (*)(void))(addr))

/* OVERLAY_FN(tier, fn): the function to call for `fn`, a function pointer that may hold a SLOT_FUNC of `tier`:
 *     data->stage = OVERLAY_FN(2, fieldstg_stage.entry)(obj);
 * PS1: (fn). Host: port_overlay_resolve() looks a tag up in the tier's current overlay; a pointer that is not a tag
 * (a real function: the tables mix both) comes back unchanged. `fn` is evaluated once. */
#define OVERLAY_FN(tier, fn) (fn)

/* LATE_FUNC(tier, addr, ret, name, params): declares `name`, a function at `addr` of whatever overlay is in the slot
 * of `tier`, that this unit calls by name (it is resolved by the PS1 linker through undefined_syms):
 *     LATE_FUNC(1, 0x8008B770, void, func_8008B770, (s32, s32, s32, s32, s32));
 * LATE_CALL(name): the function to call:
 *     LATE_CALL(func_8008B770)(0x700, index, 0, 0, 0);
 * PS1: the plain prototype and the plain name (the same jal). Host: no symbol `name` exists; the call goes through
 * port_overlay_resolve() by `addr`. */
#define LATE_FUNC(tier, addr, ret, name, params) ret name params
#define LATE_CALL(name) name

/* SLOT_PTR(tier, type, addr): data at `addr` in the slot of `tier` (the literal 1 or 2), as the pointer type `type`:
 * the event scripts of FIELDSTG's built-in stage, main_overlay_base, main_file_base.
 * PS1: ((type)(addr)). Host: the same offset into the port's slot buffer. Valid in static initializers on both
 * sides. */
#define SLOT_PTR(tier, type, addr) ((type)(addr))

/* The heap's bounds (heap_init, D_8005CB50).
 * HEAP_START(type) / HEAP_END(type): 0x800AB800 / 0x801FF000 as the pointer type `type`. Host: the arena's heap
 * region; valid in static initializers on both sides.
 * HEAP_SIZE_FROM(first): the bytes from the pointer `first` to the heap's end. PS1: (0x801FF000 - (u32)(first)).
 * HEAP_ADDR(addr): a constant address inside the heap, passed as a pointer (FIELDSTG's free_above(0x8015C674)).
 * PS1: the integer constant, as written. Host: the same offset from the heap's start, as a u8 pointer. */
#define HEAP_START(type) ((type)0x800AB800)
#define HEAP_END(type) ((type)0x801FF000)
#define HEAP_SIZE_FROM(first) (0x801FF000 - (u32)(first))
#define HEAP_ADDR(addr) (addr)

/* BIOS_PTR(type, addr): a pointer into the BIOS ROM (STAGSLCT's version string at 0x1FC0012C).
 * PS1: ((type)(addr)). Host: port_bios_ptr(), the same offset into the port's BIOS image (or a stand-in). */
#define BIOS_PTR(type, addr) ((type)(addr))

#else /* PC_PORT */
/* ===================================================== Host ==================================================== */

#include "psxstack/hooks.h" /* the generic macros and the port_* interface (the stack's) */

void port_audio_resync(void);
int port_video_widescreen_pad(void);

/* The game's typed slot functions: a map's entry in slot 2 (fieldstg_stages, fieldstg_stages_2d), a stage overlay's
 * entry in slot 1 (overlay_entries). */
#define WSTAG_ENTRY(addr) SLOT_FUNC(void *(*)(), addr)
#define OVERLAY_ENTRY(addr) SLOT_FUNC(s32 (*)(void), addr)

/* ---- The mods' flags (docs/LAUNCHER.md "Mod runtime"; port/game/game_mods.c sets them, 0 while a mod is off or under
 * --script): read only inside `#ifdef PC_PORT` blocks of the game's C, never in an expression the PS1 build sees.
 * port_mod_skip_dialogues: skip_dialogues is on (docs/LAUNCHER.md "Skip dialogues"): a revealing message window shows its page at once
 * (src/main/message.c), a wait for the confirm button goes on by itself, and so does the battle's message wait
 * (src/fightstg/fightstg_8008D3B4.c). No pad press is made: choices and code-driven prompts still wait. */
extern int port_mod_skip_dialogues;
/* port_mod_battle_animations: battle_animations is on ("Disable battle animations"): fightstg_script_update asks port_battle_cut, at a script's
 * INIT, what script 5 or above becomes: -1 run it as it is, 0 end it at once, 1..4 the target's reaction (the script
 * its child command would have started, results[3] + 1); *sound_id and *sound_arg: the hit sound it would have played
 * (0: none), for fightstg_sound_play. The rules ran before the script started. */
extern int port_mod_battle_animations;
/* port_mod_battle_text: the battle text's mode (1 skip, 2 async; default 1 skip): the battle
 * never waits for its message box; async pushes its formatted lines into the HUD notice queue
 * (src/fightstg/fightstg_8008D3B4.c). */
extern int port_mod_battle_text;
/* port_mod_ai_raider: opt-in Red Ghost invasion, controlled by the built-in mod registry. */
extern int port_mod_ai_raider;
void port_battle_text_log(const u8 *text);
s32 port_battle_cut(const s16 *stream, s32 stage, const s32 *results, s32 hit_sound, s32 *sound_id, s32 *sound_arg);
/* The inn's save screen (STGMCARD's 0xC.. map) for a field map, or 0 off an inn (port/game/game_mods.c). */
s32 port_inn_save_screen(s32 map);
/* port_mod_preset_language: preset_language is on ("Preset language"): CNTY_SEL's root object (src/cnty_sel), once the
 * screen's sound bank is in, sets records_language to port_preset_language (0 JPN, 1 USA, 2-6 Europe) and goes on to
 * the opening as the menu would, without drawing the screen. */
extern int port_mod_preset_language;
extern s32 port_preset_language;
/* The party's shared experience (definitive edition; game_mods.c): at the end of every battle WFIGHTMN tells
 * port_party_xp_knocked_out which party slots are at 0 HP, and STFGTREP's report sets each member's experience to
 * port_party_xp_share(slot, took_part, exp). Both only when def_on. */
void port_party_xp_knocked_out(s32 slot, s32 knocked_out);
s32 port_party_xp_share(s32 slot, s32 took_part, s32 exp);

/* field_controls (port/game/game_mods.c, docs/LAUNCHER.md "Field controls"): whether the player's button for a field
 * action is held, given the pad's held bits (pad_state.get_held). PORT_FIELD_DASH: Wind Dash's run (the confirm bit
 * unless the launcher chose another; L1 is reserved for multiplayer role selection in FIELDSTG); PORT_FIELD_CANDY:
 * the CANDY row's button (nothing reads it yet). */
enum { PORT_FIELD_DASH, PORT_FIELD_CANDY, PORT_FIELD_BUTTONS };
int port_field_button_held(int which, u32 held);
/* port_mod_battle_menu: battle_menu is on ("Battle menu"): FIGHTSTG's main command menu (fightstg_command_menu_create)
 * becomes a menu with one pad button per action, drawn where the list was (docs/LAUNCHER.md "Battle menu"). The
 * buttons are chosen by the place on the player's pad, so the menu follows pad.map (dw3_pad_permute, below): the bit an
 * action listens to is the one the player's button delivers, and its chip is what is printed on that button
 * (port_button_place_text, include/port_button.h).
 * port_battle_menu_bit: the PS1 pad bit (0..15) that triggers action `action` (0 Fight, 1 Tech, 2 Digivolve, 3 Tag,
 * 4 Item, 5 Run: the order of the original list and of its result).
 * port_battle_menu_place: where that bit sits on the player's pad: 12 north, 15 west, 13 east, 14 south for the face
 * buttons, else the shoulder or trigger bit itself (10 L1, 11 R1, 8 L2, 9 R2). */
extern int port_mod_battle_menu;
int port_battle_menu_bit(int action);
int port_battle_menu_place(int bit);
int port_battle_menu_pressed(int action);
int port_battle_menu_symbol_bit(int action); /* the PS1 bit of the action's physical place */
int port_battle_menu_screen_place(int action); /* where the menu draws it: 0 south 1 west 2 north 3 east 4 l1 5 r1 6 l2 7 r2 */
void port_battle_menu_chosen(int action, int bit, int refused); /* logs a press on the menu (tests/port/mods.py) */
/* battle_menu's remember_cursor and buffer_input (port/game/game_mods.c, "battle_menu's two helpers"):
 * port_mod_bm_remember: the technique and item menus open on the member's last choice (port_bm_recall/_remember: kind 0
 * technique, 1 item; 0 when none or off); port_mod_bm_buffer: the buffer's window in frames, 0 off. The buffer keeps up to
 * two presses (port_bm_record) made before the command menu opens (port_bm_open) and gives them one at a time
 * (port_bm_take_action to the command menu, port_bm_take_confirm to a technique or item menu); port_bm_peek reads the
 * oldest given press without taking it, so a menu the press already decided is never drawn; port_bm_message drops what
 * a battle message may have taken, port_bm_clear everything. */
extern int port_mod_bm_remember;
extern int port_mod_bm_buffer;
void port_bm_record(s32 action, u32 confirm);
void port_bm_message(void);
void port_bm_clear(void);
void port_bm_open(void);
s32 port_bm_take_action(void);
u32 port_bm_take_confirm(void);
int port_bm_peek(s32 *action, u32 *confirm);
s32 port_bm_recall(s32 kind, s32 member);
void port_bm_remember(s32 kind, s32 member, s32 value);
void port_bm_log(s32 kind, s32 id, s32 position);
void port_bm_log_last(s32 last);

/* Handheld features. Each is a runtime if (DW3_FEAT_ICONS / _TRAVEL / _OBJECTIVE / _VELVET, default on).
 * A failure is logged once, never per frame. */
extern int dw3_feat_icons;
extern int dw3_feat_travel;
extern int dw3_feat_objective;
extern int dw3_feat_velvet;
void dw3_feats_arm(void);
/* The player's pad map (pad.map's middle column), applied by pad_read_buttons on the raw pad bits: the port keeps the
 * original PS1 positions and does not apply records_language's face-button rotation first. Identity unless
 * DW3_PAD_REMAP is set - the handheld's SDL2 runtime maps the pad itself and ignores input.gamepad, the SDL3 builds
 * apply it there and must not be permuted twice. */
u16 dw3_pad_permute(u16 buttons, int rotated);
/* Every button hint (glyph, label, mini character) comes from include/port_button.h's actions. */
#include "port_button.h"
/* The Guardromon network (port/game/definitive_travel.c): talking to a Guardromon (the inn's event script leaving `map`
 * for its 0xC.. save screen `next`) offers SAVE or TELEPORT. dw3_travel_leave returns 1 when the screen takes that
 * transition over (the map is kept until the player picks); dw3_travel_frame runs the screen from FIELDSTG's idle step
 * (fieldstg_manager_update) and returns 1 while it owns the field. */
int dw3_travel_leave(s32 map, s32 next);
int dw3_travel_frame(void);
/* A node of the network (`map`'s spot, in pixels and the direction the game faces the player there); 0 when the map has
 * none. */
int dw3_travel_node(s32 map, s32 *x, s32 *y, s32 *dir);
void dw3_travel_guardromon_talk(void *actor);
void dw3_travel_guardromon_talk_tick(void *actor);
int dw3_travel_guardromon_animating(void *actor);
short *dw3_travel_event_script(short *script);
/* The Velvet Room (port/game/definitive_velvet.c): the Asuka City bar (map 0x20F) as a
 * room of its own, reached through a blue door that stands in each inn of the Guardromon network, a few steps from its
 * Guardromon. dw3_velvet_frame takes the door the player steps onto (FIELDSTG's idle step, after dw3_travel_frame; it owns
 * no screen); dw3_velvet_draw paints the room's blue and, in an inn, its door (every frame); dw3_velvet_stage_setup runs
 * at the end of WSTAG255's setup and makes the map the room when it was entered through a door; dw3_velvet_leave sends
 * the room's own way out back to the inn the door was taken in; dw3_velvet_event_closed closes the room's second door. */
int dw3_velvet_frame(void);
void dw3_velvet_draw(void);
void dw3_velvet_stage_setup(void);
void dw3_velvet_field_loaded(void);
void dw3_velvet_leave(s32 *map, s32 *x, s32 *y, s32 *dir);
int dw3_velvet_event_closed(s32 type, s32 param);
/* The map title's two plates (each a MessageWindow*), renamed to the room's own when the map is the room. */
void dw3_velvet_title_window(void *line_0, void *line_1);
/* What the room asks of each placed figure as it is made (`no_turn` for the one that must keep facing its counter). */
struct FieldstgActor;
void dw3_velvet_actor_setup(struct FieldstgActor *actor);
/* The room's figure the player talks to at its front point `pos` (a FieldstgPos*) when the game's lookup finds nobody
 * there (the room's figures reach further: the dealer across his counter), or NULL. */
struct FieldstgActor *dw3_velvet_talk_find(void *pos);
/* The Velvet Room's dealer drawn in his actor's place by FIELDSTG's actor draw (ot: its ordering-table entry, x/y: the
 * screen spot of its feet); 1 when it was, and the game's figure is left out. */
int dw3_velvet_actor_art(struct FieldstgActor *actor, u32 *ot, s32 x, s32 y);
/* The Velvet Room's shopkeeper (port/game/definitive_velvet.c): his lines come in turn, one per visit, and a
 * trade or a visit that bought nothing changes the next one. dw3_velvet_shop_talk picks the line and the
 * greeting phase; dw3_velvet_shop_greeting tells the market screen to stand back while the greeting runs. */
void dw3_velvet_shop_talk(struct FieldstgActor *actor);
int dw3_velvet_shop_greeting(void);
/* 1 when a text entry is the port's own (its room's figures' lines): it is served in every language. */
int dw3_velvet_text_own(s32 base_id, s32 index);
/* The room pulls the player in from map `from` (an inn, or the opening's: definitive_story.c), `who` speaking first;
 * dw3_velvet_pull is the Sepikmon's. And whether the room runs. */
enum {
    DW3_VELVET_PULL_SEPIK = 1,
    DW3_VELVET_PULL_IGOR,
    DW3_VELVET_PULL_MENTOR,
    DW3_VELVET_PULL_ETEMON,
    DW3_VELVET_PULL_MERCHANT,
    DW3_VELVET_PULL_TRIAL /* the Time Room's challenger, in his trial's area (definitive_time_room.c) */
};
void dw3_velvet_pull_by(s32 from, s32 who);
void dw3_velvet_cut(s32 who); /* the story cuts Igor's scene: the room as its level has it, `who` calls over */
void dw3_velvet_pull(s32 from);
int dw3_velvet_in_room(void);
/* The story's event scripts (definitive_story.c): the one an event runs instead of its own (the opening split around
 * the Velvet Room), and the port's script command 0x7F00 (1: the event ends, as a map change ends it). */
short *def_story_event_script(int id, short *script);
int def_story_event_command(int cmd);
int def_story_event_dialog(s32 msg, s32 *actor); /* 1: the event's dialog waits (the hero's choice) */
int def_story_hold_galacticmon(void); /* 1: event 1080's end leaves Galacticmon's battle to the story */
/* The market screen's own state (port/game/definitive_market_screen.c). */
int def_bm_screen_open(void);
int def_bm_bought(void);
/* The Black Market (port/game/definitive_market_screen.c): the player talks to the actor whose key1 (its
 * FieldstgPlacedActor.id) is `actor_key1` on `map`; 1 when it is the trader, and then the game's talk is skipped and the
 * screen opens on the next idle frame. def_bm_frame runs it from FIELDSTG's idle step (fieldstg_manager_update, after
 * dw3_travel_frame) and returns 1 while it owns the field. */
int def_bm_talk(s32 map, s32 actor_key1);
int def_bm_frame(void);
/* Layout index of the story step's area on this map half, or 0. */
s32 dw3_objective_spot(s32 region);

/* Definitive combat (port/game/definitive.c). The battle log:
 * DW3_BATTLE_LOG=<file> appends one line per battle event; unset, every hook returns at once. def_get_damage and
 * def_get_special_damage are fightstg_rules.get_damage / .get_special_damage wrapped: same value, one line logged. */
void def_log_begin(void);
/* Turns (definitive.c): the rules the game's turns follow. def_on is 0 under a replay script (the scripts are shared
 * with the emulator) unless DW3_DEFINITIVE is set. */
int def_on(void);
/* records_state.blocked[k] as the definitive edition reads it (stat debuffs 8..10 never blocked), and a
 * debuff's amount scaled by DEF_BOSS_DEBUFF_PCT where the original would have blocked it. */
int def_stat_blocked(int k);
struct FightstgStats;
int def_status_blocked(int k);
int def_revive_hp(int item, int max_hp);
int def_revive_tech_hp(int tech, int caster_side, int max_hp);
int def_dash_unlocked(void);
void def_dash_unlock(void);
int def_status_chance(int k, int value, const struct FightstgStats *atk, const struct FightstgStats *tgt, int resist_sum);
int def_poison_dot(const struct FightstgStats *atk, int base_power);
int def_party_hit(s32 id); /* the party's hit roll by its own Speed (1-5% miss, more on a multi-hit's extra strikes), -1 for the disc's rule */
void def_party_strike(int strike); /* the multi-hit strike the next party hit rolls are for (0 the first) */
int def_poison_tick(int amount, int max_hp, int enemy);
/* Super Hard (definitive_super.c): while the Demon Bell is in the bag, enemies' HP and Speed (the stats[4] of the
 * battle) are scaled up, and a battle's Bits and Hunt Materials pay more; def_super_toggle gives or takes the Bell. */
int def_super_on(void);
int def_super_hp(int hp);
int def_boss_hp(int species, int hp); /* the last boss's phases get more HP (definitive.c) */
int def_super_speed(int speed);
int def_super_reward(int amount);
int def_super_materials(int amount);
int def_super_bell_damage(int side, int damage);
int def_super_toggle(void);
int def_wake_on_hit(unsigned char side);
void def_enemy_status_turn(void);
/* The Digi-Lab's Next Forms panel (definitive_evohint.c), opened with Square from the Digimon screen. */
int def_evohint_enabled(void);
void def_evohint_label(s32 layer, s32 show);
void def_evohint_open(s32 layer, s32 slot);
int def_evohint_frame(void);
void def_evohint_tick(void);
s32 def_evohint_slot(void);
struct StgdglabMain;
struct StgdglabMenu;
struct StgdglabMenu *def_lab_create(struct StgdglabMain *main);
/* A level's TP for a partner (the band's gain, capped; the loss is noted), whether the last level-up
 * lost TP (read once, by the report's message), and that message ("Level N! TP full: train!"). */
s16 def_level_tp(s32 digimon, s16 tp, s16 level);
int def_tp_lost_take(s32 digimon);
const unsigned char *def_tp_full_text(void);
/* The Spirit a magic attack uses and the stat that defends against it, with the Strength and Defense
 * modifiers counted (get_special_damage, with fightstg_rules.stats filled). */
int def_magic_attack(u8 side);
int def_magic_defense(u8 side);
int def_debuff_scale(int k, int amount);
/* 3-tier fixed stat buff/debuff system (definitive.c): no stacking, turn-based duration. */
int def_mod_level_from_amount(int amount);
int def_mod_apply(u8 side, s32 member, s32 kind, s32 level, s32 turns, s32 blocked_idx);
int def_mod_apply_tech(u8 side, s32 member, s32 kind, s32 tech, s32 amount, s32 blocked_idx);
int def_mod_start_event(void);
void def_member_knockout(s32 side, s32 member);
void def_party_turn_begins(void);
void def_action_resolved(u8 side, s32 id, s32 value);
int def_blast_ready(void);           /* the acting Digimon may set its Blast off now (the battle menu's Blast) */
void def_blast_command(s32 command); /* the party's command, before it runs: a passive one cools the gauge */
int def_blast_auto(void);            /* 1: the game's own gauge (filled by damage, sets itself off when full) */
int def_blast_form(int partner, int band); /* the form's records_digimon row (1-based): the sequence's, or the Chosen */
int def_blast_tempt(void);           /* a full gauge at a critical moment: the battle menu tempts */
void port_log(const char *fmt, ...); /* psxstack/port_runtime.h's, for the game's sources */
const unsigned char *def_blast_tempt_label(void);
const unsigned char *def_chosen_refusal(void); /* why a grey Blast press refuses (Blast after Ogremon, or Chosen), or NULL */
const unsigned char *def_battle_menu_notice(void); /* one-shot notice shown when the battle menu opens, or NULL */
int def_blast_plug(void);           /* the DV Plug was used: 1 when it set the Blast off (the port's rule) */
int def_blast_plug_revive(int slot); /* after the quest: the HP the Plug revives fallen slot `slot` with, 0 if none */
int def_blast_plug_last_stand(int slot); /* global: auto-revives the last fallen Digimon (1 HP/MP, full Blast gauge, once/battle) */
void def_blast_boost_stats(int member, struct FightstgStats *out); /* the Blast/Chosen form's boost on the party's stats */
void def_blast_overheat(s32 slot);   /* a Blast/Chosen form ended (wfightmn_end_blast): the overheat's seal */
s32 def_blast_end_form(s32 slot, s32 form); /* the form a Blast/Chosen ends in (wfightmn_blast_end): the Rookie */
void def_blast_overheat_turn(int slot); /* the slot's own turn begins: the overheat counts down */
int def_blast_heated(s32 id);        /* the Digimon `id` is still overheated: it fights, and tags in, as its Rookie */
void def_blast_cool_party(void);     /* the inn's rest (Gatomon): the party's overheat is gone */
void def_story_frame(void);          /* the Velvet Room's story hooks (definitive_story.c), each idle field frame */
int def_story_npc_talk(s32 actor_id, s32 msg);
void def_story_npc_charisma_check(s32 actor_id, const u16 *placed_flags, const u16 *talk_flags, s32 msg);
int def_story_npc_after_dialog(s32 actor_id, s32 *msg_out);
void def_story_npc_indicator_draw(s32 actor_id, void *layer, s32 x, s32 y);
void def_blast_started(s32 id);      /* the Digimon `id` took its Blast form (wfightmn_blast) */
int def_blast_dark(void);            /* the acting party member's model is to be painted dark (a Blast form) */
/* The command button's bar, whatever the button is now (the Blast's gauge, or the Chosen Evolution's battery): its fill
 * 0..1000 for partner `id`, the blocks it is cut into (1: one bar, DEF_CHOSEN_CHARGES: one block per charge), and in
 * *enough whether the fill alone lets the command go off (a full gauge, or one charge or more). */
int def_command_bar(s32 id, s32 *segments, s32 *enough);
int def_blast_chosen_mode(void);     /* the quest is done: the Blast button is the Chosen Evolution */
void def_blast_price(void);          /* the battle is over and its HP and MP went back to the records: the price */
#define DEF_BLAST_COMMAND_ID 7 /* the battle menu's Blast: its result and FightstgCommand.command (the game's: 0..6) */
void def_enemy_turn_begins(void);
void def_events_before_take(void);
void def_swap_chosen(void);
void def_baton_paid(void);                 /* the switch menu's Baton Pass was confirmed and its MP paid */
const unsigned char *def_baton_label(void);
/* The damage multiplier (definitive.c), called by the rules when def_on: the damage of an elemental technique
 * (physical: with the old formula's own power term against the player; magic), and the open-target bonus of a blow
 * with no element. */
int def_scale_physical(u8 side, int id, int element, int value, int power);
int def_scale_magic(u8 side, int id, int element, int value);
int def_open_bonus(u8 side, int defense_stat, int value);
struct PortState;
/* Bestiary (definitive_bestiary.c): what the player has learnt of each enemy species, a byte each (bit = element index,
 * Fire..Dark), saved per slot in the card's spare tail. `index` is the species' record in SDIGIEDT (0..192); the id of
 * a FightstgEnemyRecord goes through def_bestiary_index. */
void def_bestiary_reset(void);
void def_bestiary_discover(int index, int element_mask);
int def_bestiary_known(int index);
int def_bestiary_index(int species_id);
void def_bestiary_savestate(struct PortState *s);
void def_mp_hook(void); /* the rookies' MP patch, at a new game and at each battle's start (not under a script) */
/* The remade techniques (definitive.c). def_tech_effect runs one of Libra / Relay / Resist Down / Mega Break
 * (0: not one of them, 1: done with a message, 2: no effect); def_apply_resist_mod lowers an enemy's resists as
 * get_stats builds them; def_message is the text of message type 23. */
struct FightstgStats;
int def_tech_effect(u8 side, int tech, int *msg);
void def_apply_resist_mod(int side, int member, struct FightstgStats *out);
/* The enemy personas (port/game/definitive_persona.h): an enemy's resistances for its persona's phase, as get_stats
 * builds them (before def_apply_resist_mod); and whether enemy slot `slot` has a rule of its own (the HUD's mark). */
void def_persona_apply(int member, struct FightstgStats *out);
int def_persona_warn(int slot);
/* The inspect panel's title: `name` (or the species' own name when NULL) after the persona mark, when the current
 * target has a rule of its own; else `name` as it is. */
const unsigned char *def_persona_title(int species, const unsigned char *name);
/* The INFO panel (the battle menu's Inspect): the current target's traits, in the order they are drawn, with its live
 * state (phase, turns to the next SHIFT, guarded now), and each trait's legend (glyph bytes, two lines at most) with
 * the row's own values. Reads only: no phase is advanced and no turn delay asked (def_turn_queue is not). */
enum { DEF_TRAIT_SHIFT, DEF_TRAIT_GUARD, DEF_TRAIT_SPEED, DEF_TRAIT_DEF, DEF_TRAITS };
typedef struct DefInspectInfo {
    unsigned char count;            /* traits in kind[] */
    unsigned char kind[DEF_TRAITS]; /* DEF_TRAIT_* */
    unsigned char phase;            /* SHIFT: 0 phase A, 1 phase B */
    unsigned char left;             /* SHIFT: the enemy's turns to the next one, its next turn included; 0 on stagger */
    unsigned char every;            /* SHIFT: PHASES(n)'s n, 0 on stagger */
    unsigned char guarded;          /* GUARD: guarded now (open while staggered, in an unguarded phase) */
    unsigned char red;              /* GUARD: the red guard (never opened; a weakness goes through it) */
} DefInspectInfo;
void def_inspect_info(DefInspectInfo *out);
const unsigned char *def_inspect_legend(int kind);
int def_resist_down_mask(int side, int slot);
const unsigned char *def_message(int i);
int def_swap_free(void);       /* a swap would be free now: the HUD's Tag button shows it */
int def_target_staggered(void); /* the current target is open */
int def_idle_pose(u8 side);     /* the pose of a side, or -1 for the original rule */
struct PortState;
void def_savestate(struct PortState *s);
void port_hud_arm(void); /* game_mods.c: the battle HUD defaults, at each battle start (not under a replay script) */
void def_log_turn(int side);
void def_log_action(int side, int kind, int arg);
void def_log_end(int result);
/* Text overrides: the replacement for entry `i` of the text file loaded at `data` (font_get_entry), or NULL. */
void *def_text_override(void *data, s32 i);
/* Inspect: the glyph-byte label of element `e` (0..6: Fire, Water, Ice, Wind, Thunder, Machine, Dark), and the
 * label for element `e` of a target with these resists (Weak / Resist / -, ??? while not learnt), with its palette in
 * the 14-pixel font in *palette. */
const unsigned char *def_inspect_element(int e);
const unsigned char *def_inspect_state(const short *resists, int e, int *palette);
/* The screens that show elements (Inspect, the bestiary, the technique list): the element's picture as text of the
 * 14-pixel font; a technique's element index (-1: it has none); and def_inspect_state for the bestiary's species
 * `index`, from its SDIGIEDT record `rec` (the base resists, with the port's table) instead of the battle's. */
const unsigned char *def_element_icon(int e);
/* The element's family (Ice counts as Water, Machine as Thunder: the pairs of the multiplier's affinity) and its picture. */
int def_element_family(int e);
/* The grouped screens (the bestiary, Inspect): family `f` (0..4: Fire, Water+Ice, Wind, Thunder+Machine, Dark), its
 * first picture or with `second` its other one (empty for a family of one), its name (the first element's), and its
 * line's state as def_inspect_state / def_bestiary_state give an element's. */
const unsigned char *def_family_icon(int f, int second);
const unsigned char *def_family_name(int f);
const unsigned char *def_inspect_family_state(const short *resists, int f, int *palette);
int def_tech_element(int tech);
/* A technique's picture where the game drew its class: the fist (physical), its element or the Spirit picture (magic),
 * empty for healing and support; and whether the game's class sprite is still drawn for it (def_tech_class_sprite). */
const unsigned char *def_tech_picture(int tech);
int def_tech_class_sprite(int tech);
/* A technique the game had as a physical blow, cast as magic in the definitive edition (port/game/definitive.c). */
int def_tech_was_physical(int tech);
struct MessageWindow;
void def_tech_icon(struct MessageWindow *w, int tech, int palette);
struct FightstgEnemyRecord;
const unsigned char *def_bestiary_state(struct FightstgEnemyRecord *rec, int index, int e, int *palette);
const unsigned char *def_bestiary_family_state(struct FightstgEnemyRecord *rec, int index, int f, int *palette);
/* The hit sounds: the sound that tells a hit on a weakness, a neutral one or a resisted one (the player's elemental
 * techniques), played where the hit's own sound plays (fightstg_script_run_sound). */
void def_hit_feedback(void);
s32 def_counter_damage(u8 side, s32 value);
void def_finale_battle_prepare(s32 *leader);
int def_finale_golden_mode(void);
/* OVERFINISH: the Bits earned by the blows that hit an enemy already knocked out in the battle just won; given once. */
s32 def_overfinish_take_bits(void);
/* Hard Mode (two Digimon in the party): New Game's choice and its use by the new game's reset; the third slot emptied
 * where a party was set; 1 when the lab must refuse party slot `slot`; 1 when New Game asks (not in a replay script). */
/* Overlevel Rush: 1 when the battle just set up in records_state is far under the party (the field asks to skip it);
 * the results a win would have left, for the battle's report; 1 when a test takes the rush without the question. */
int def_rush_offer(void);
void def_rush_results(void);
int def_rush_auto(void);
/* Overlevel Rush (port/game/definitive_rush_panel.c; the summary's type is in definitive.h): it gives its results on
 * the field (DEF_RUSH_FLOAT, DW3_RUSH_FLOAT for a test); the report's rewards without its screen (STFGTREP's routines);
 * the panel that shows them, opened (a second one replaces the first), run once a frame from the camera's update and
 * forgotten at a map's load. */
struct DefRushSummary;
int def_rush_float(void);
void def_rush_apply_quiet(struct DefRushSummary *out);
void def_rush_panel_open(const struct DefRushSummary *s);
void def_rush_panel_frame(void);
int def_rush_panel_up(void);
void def_rush_ask_frame(int waited, int total);
void def_rush_ask_close(void);
/* The Guide (port/game/definitive_quest_screen.c): def_guide_frame runs its screen from FIELDSTG's idle step
 * (fieldstg_manager_update) and returns 1 while it owns the field; the field menu's GUIDE entry asks for it. The
 * notices (a new objective, an auction that opened): def_notice_frame once a frame from the camera's update,
 * def_notice_reset when a map's load took the field's heap. */
int def_guide_frame(void);
/* The gyms (port/game/definitive_gym_guide.c): def_gym_ask takes a trainer's 0x94xx flag (1: taken, the question
 * opens; 0: the game's training as before), def_gym_frame runs the question and the guide from FIELDSTG's idle step. */
int def_gym_ask(s32 trainer);
int def_gym_frame(void);
void def_notice_frame(void);
void def_notice_reset(void);
void def_rush_panel_reset(void);
void def_map_banner_open(short map);
void def_map_banner_frame(void);
void def_map_banner_reset(void);
void dw3_loading_fast_forward_set(int on);
/* The regional hunt (port/game/definitive_hunt.c): a map loaded (a new region resets the chain); a random
 * encounter starting (returns the battle to fight: the region's Rare Target in place of `battle` once the chain allows);
 * after fieldstg_start_battle, the Rare Target's enemies raised to its level; 1 while a Rare Target is being fought (the
 * party can always flee); the Rush took the encounter (it does not count). */
void def_hunt_map(int map);
int def_hunt_encounter(int battle);
void def_hunt_scale(void);
void def_persona_enemies_scale(void); /* fieldstg_start_battle: the enemies' HP after their personas' HP_PCT */
int def_hunt_active(void);
void def_hunt_skipped(void);
int def_hunt_flee(void);
/* The Super Rare hunts (port/game/definitive_superhunt.c): a field step (1 the battle starts, 2 give the points), the
 * candidate points, the battle to start, its set up, its HP at the start, whether it flees now. */
int def_super_step(int map, int x, int y);
void def_super_set_points(const short *xy, int count, int x, int y);
int def_super_battle(void);
void def_super_scale(void);
int def_super_hp_start(int max_hp);
int def_super_should_flee(int hp_now);
int def_super_damage(int side, int damage, int hits, int level, int hp_now);
int def_super_heal(int side, int amount);
int def_super_tutorial_battle(void);
#define DEF_SUPER_FLED_NONE 0
#define DEF_SUPER_FLED_TARGET 1
#define DEF_SUPER_FLED_PLAYER 2
void def_super_flee_note(int who);
/* The DRI Agents' Gauntlet (port/game/definitive_dri_screen.c): a talk to `map`'s actor `actor` (1: taken, a DRI Agent asks what the player wants; 0: the game's talk), FIELDSTG's idle frame (1 while its screen owns the field), the next enemy member's entrance
 * (wfightmn_knockout) and a lost battle (1 when it was a simulation: it goes back to the field, no game over). */
int def_dri_talk(s32 map, s32 actor);
int def_dri_frame(void);
int def_dri_fighting(void);
int def_dri_queued_enemies(void);
void def_dri_stage_enters(int member);
int def_dri_defeat(void);
/* The Blast Gauge's purification (port/game/definitive_purify.c): the dark forms' enemy records (none on
 * the disc), the field's frame (the mentor's panel, the next wave), a wave's next member and a lost wave. */
struct FightstgEnemyRecord *def_purify_record(s32 id);
/* The DRI Gauntlet's stages that are player forms: their enemy records, made from a base species' (definitive_dri_screen.c). */
struct FightstgEnemyRecord *def_dri_record(s32 id);
struct FightstgEnemyRecord *def_raider_record(s32 id);
s32 def_raider_camera_model(s32 id);
/* The model whose cameras an enemy slot reads (type B records only): a DRI stage's player form, its base species'. */
s32 def_enemy_camera_model(s32 model_id);
/* A player form fighting as an enemy (a DRI simulator, the Blast's purification) plays animations authored for the
 * party's row of the arena: the two rows exchange places for the length of one such animation
 * (port/game/definitive_anim.c). */
struct FightstgSlots;
s32 def_form_anim_swap_begin(struct FightstgSlots *slots, s32 side, s32 model_id, s32 script);
void def_form_anim_swap_end(struct FightstgSlots *slots);
s32 def_form_anim_rows_exchanged(void);
int def_purify_frame(void);
int def_superhunt_frame(void);
void def_superhunt_compass(void); /* the hunt's compass, drawn after every screen so it never covers one (#31) */
int def_respec_frame(void);
int def_midi_frame(void);
int def_midi_battle_music(int music); /* the player's MIDI as the random battles' music, when one is chosen */
int def_battle_prompt_check(void);
int def_battle_prompt_frame(void);
int def_purify_stage_enters(int member);
int def_purify_defeat(void);
int def_purify_won_wave(void); /* the battle just ended was a purification's wave, won (def_log_end ran) */
int def_purify_fighting(void);
int def_purify_queued_enemies(void);
/* The Time Room (port/game/definitive_time_room.c): a trial's area as the trial has it (after its stage's setup), and a
 * trial's battle won (no results screen) or lost (no game over: back to the field). */
void def_time_stage_setup(void);
void def_story_stage_setup(void); /* the Oikawa's arc: map 0x245's figures while he waits (definitive_story.c) */
void def_postgame_reset(void);
int def_postgame_pick_extra(int map);
int def_postgame_story_progress(void);
void def_postgame_fix_music(void);
int def_postgame_battle_lists_count(void);
const unsigned char *def_postgame_text(int file, int index); /* the South Badlands Guardromon's lines */
int def_story_defeat(void);       /* his battle lost: no game over */
int def_time_won(void);
int def_time_defeat(void);
/* An item's buying and selling price in a shop, the definitive ones (port/game/definitive_economy.c). */
int def_item_buy(int item);
int def_item_sell(int item);
/* The equipment variants written into the items' data (port/game/definitive_variants.c; nothing in a
 * replay script), at every field map besides def_mp_hook's new game and battle start. */
void def_variants_hook(void);
int def_accessory_penalty(const void *data, short *stat, short *value); /* a trade-off accessory's penalty (definitive_variants.c) */
/* The forge in the shops: how many the materials make, whether one, taking them, the requirements' line
 * (NULL without a recipe; palette 3 while short) and the refusal's text. */
void def_recipe_set_shop(int shop); /* the shop the forge's calls are about, set as STITSHOP opens */
int def_recipe_max(int item);
int def_recipe_can_buy(int item);
void def_recipe_pay(int item, int count);
const unsigned char *def_recipe_label(int item, int *palette);
const unsigned char *def_recipe_missing_text(void);
/* The bestiary's Hunt line: bestiary species `index`'s common material (-1: none), how many of a
 * species' rare items were ever held of how many (the targets it leads), a material's name (glyph bytes) and how many
 * of it the player holds. */
int def_hunt_common_of(int index);
void def_hunt_species_rares(int species, int *seen, int *total);
const unsigned char *def_hunt_material_name(int material);
int def_record_material(int material);
/* The MATERIALS screen's data (port/game/definitive_materials.c): entry i is a Hunt Material, then the rare items. The
 * name and count texts keep their buffer per `slot` (the windows hold the pointers). */
int def_mat_count(void);
int def_mat_known(int i);
int def_mat_held(int i);
const unsigned char *def_mat_name(int i, int slot);
const unsigned char *def_mat_held_text(int i, int slot);
const unsigned char *def_mat_kind(int i);
void def_new_game_difficulty(int hard);
void def_new_game_apply(void);
void def_new_game_hero(int kail); /* Girls Power: New Game's hero (DEF_SAVE_KAIL), asked after the difficulty */
void def_hard_party_fix(void);
int def_hard_slot_closed(int slot);
int def_charisma_req(int index);
int def_party_charisma(void);
int def_bestiary_active(void);
/* The hit callouts (port/game/definitive_callout.c): one frame of the word over the target, from the battle's tick. */
void def_callout_frame(void);
/* Text in the callouts' polygon letters (capitals, 2, 3, ! and ?, the accented capitals in UTF-8), for screens without
 * the game's font: the width (a NULL layer only measures); def_poly_text_width, what it covers, to centre a line. */
struct GfxLayer;
int def_poly_text(struct GfxLayer *layer, s32 depth, int x, int y, int size, const char *text, const u8 *rgb);
int def_poly_text_width(int size, const char *text);
int def_poly_text_rot(struct GfxLayer *layer, s32 depth, int cx, int cy, int size, int angle, int jagged,
                      const char *text, const u8 *rgb, const u8 *chip_rgb);
/* The enemy table: overrides the resists of an enemy record (FightstgEnemyRecord) by the port's table, if the species
 * has a row. */
struct FightstgEnemyRecord;
void def_enemy_override(struct FightstgEnemyRecord *rec);
/* The next turns as the command menu opens (call it there, once: it asks the turn delays, which rewrites
 * fightstg_rules.stats): DEF_TURN_* in order into `queue`, their count returned (0: none known). Two enemy turns
 * before ours is the old "Enemy x2". */
enum { DEF_TURN_PARTY, DEF_TURN_ENEMY };
int def_turn_queue(unsigned char queue[3]);
void def_turn_speeds(int side, int *own, int *other); /* the turn delay's speeds: a faster party's lead gives no earlier turn */
s32 def_party_turn_delay(s32 delay); /* the party's next turn delay as its command is spent: 0 when its Speed draw wins */
s32 def_get_damage(u8 side, s32 id);
s32 def_get_special_damage(u8 side, s32 id);
int def_train_pity_guaranteed_tier(int tier);
int def_train_pity_bonus_on(void);
void def_train_pity_record_tier(int tier, int perfect);
const unsigned char *def_train_pity_label_tier(int tier, int *palette);
int def_train_pity_guaranteed(void);
void def_train_pity_record(int perfect);
const unsigned char *def_train_pity_label(int *palette);
/* The play time a save shows, in real time (port/game/definitive_playclock.c): gamestate_data's counter follows the
 * vsyncs, so fast-forward and slow loads skew it. def_playclock_anchor starts the clock from gamestate_data's play time
 * (call it after a slot is loaded and after a new game); def_playclock_stamp overwrites the slot copy's play time (its
 * playtime_frames and playtime[4]) with the clock's, before the copy's checksum. gamestate_data is never touched. */
void def_playclock_anchor(void);
void def_playclock_tick(void); /* every vsync (gfx_vsync_callback): the clock moves only while the game runs */
void def_playclock_stamp(s32 *playtime_frames, s16 *playtime);
void def_gauges_slot_write(void *slot_save);
void def_gauges_slot_read(const void *slot_save);
int def_evo_form_seen(int form_id);
void def_evo_form_mark(int form_id);
int def_evo_skip_update(int *hold_frames, int skip_pressed);
int def_train_no_stat_loss(void);
/* port_field_wide: widescreen's field ("Widescreen", its Field option): the columns the picture shows past each side of
 * the 320-wide screen while FIELDSTG runs (53 at 16:9, 32 at 16:10, at most PORT_FIELD_WIDE_MAX), 0 while the field
 * is 4:3 (the option or the mod off, the software renderer, a 4:3 window, another overlay). The GPU renderer's wide
 * canvas shows what the field draws past the screen's edges, so with it non-zero the field draws that far:
 *  - fieldstg_camera_apply keeps the map's edges at the picture's (and centres a map narrower than the picture);
 *  - fieldstg_background_draw draws up to 5 x 3 tiles instead of 4 x 3, in 15 VRAM slots instead of 12: slots 12-14
 *    are port_field_slots, their images and CLUTs in the extended VRAM's rows (psxstack port_video_vram_extend,
 *    which the mod's start asks for);
 *  - fieldstg_background_fill_layer covers the width (the fades);
 *  - gfx_get_view_rect's rectangle is that much wider (the field's and the stages' culling). */
#define PORT_FIELD_WIDE_MAX 64 /* 5 tile columns, within the 6 the field streams, cover a picture up to 448 wide */
extern s32 port_field_wide;
extern s32 port_field_slots[3][3];

/* Girls Power (port/game/girls_power.c): Kail is the hero and Junior her friend,
 * in a save whose New Game chose her (DEF_SAVE_KAIL). cdload calls port_girls_loaded when file `id` has just been read
 * into `data`: the field sprite files of the two are repainted in place (the other's head, the clothes recoloured).
 * port_girls_refresh: the save's hero may have changed (New Game, a save read from a card): the cached sprite files
 * painted the other way are dropped, so they load again. Off under a replay script; DW3_GIRLS=0/1 forces it. */
void port_girls_loaded(s32 id, u8 *data);
void port_girls_refresh(void);

/* Sprite packs (port/game/sprite_packs.c, docs/definitive-edition/sprite-packs.md): hand-drawn field sprite frames from
 * a data mod ("sprites") or DW3_SPRITE_PACK. port_sprite_packs_patch raises the sizes of the files the pack grows
 * (before cdload reads them; port_girls_loaded calls it for every file); port_sprite_packs_apply changes a file just
 * read (kail: Girls Power has repainted it, for a pack made for her); port_sprite_packs_data_mod is game_data_mod's. */
struct PortJson;
void port_sprite_packs_patch(void);
void port_sprite_packs_apply(s32 id, u8 *data, int kail);
int port_sprite_packs_load(const char *path);
int port_sprite_packs_data_mod(const char *id, const char *dir, const struct PortJson *manifest);
int port_girls_on(void); /* 1: Kail is the hero (the story's Kail-mode lines, definitive_story.c) */
void port_girls_reskin(void); /* the hero's skin worn changed (definitive_skins.c): the files in memory repainted */
struct PortState;
void port_girls_savestate(struct PortState *s); /* what the files in memory were painted for */
void port_girls_tim(u8 *tim); /* tim_load_all, before each TIM's upload: Junior's portrait frame -> Kail's */
/* The rare foes' palette swap (port/game/definitive_recolor.c): fightstg_slots_add tells which model it added with
 * which id; fightstg_model_update tells where a model's texture went (its VRAM page); the mesh's texture command
 * tells each CLUT it uses, and a recoloured model's CLUT is turned in VRAM the first time. */
void def_recolor_model_added(const void *model, int id, int species);
int def_recolor_of(const void *model);
void def_recolor_texture_loaded(const void *model, int x, int y);
void def_recolor_mesh_clut(int x, int y, int cx, int cy, int tp);
const unsigned short *def_recolor_clut(const unsigned short *src, int n, int kind);

#endif /* PC_PORT */

#endif /* PORT_H */
