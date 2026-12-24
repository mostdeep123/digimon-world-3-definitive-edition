/* tests/port/definitive_buffs.py's driver: exercises port/game/definitive.c's 3-tier fixed stat buff/debuff
 * system, turn-based expiration, non-stacking / tier-upgrade / opposite-sign overwrite rules, Overlevel Rush gap = 8,
 * and the technique rework's patching. Prints "ok <name>" or "FAIL <name>" per case; exits 1 on any failure. */
#include <stdio.h>
#include <string.h>

#include "cdload.h"
#include "common.h"
#include "fightstg.h"
#include "gamestate.h"
#include "pad.h"
#include "records.h"
#include "sound.h"
#include "definitive.h"

/* ---- Stand-in game globals and adapter hooks ---- */
CdloadModule cdload_module;
FightstgAction fightstg_action;
FightstgBattle fightstg_battle;
FightstgEvents fightstg_events;
FightstgRules fightstg_rules;
GamestateData gamestate_data;
PadRandom pad_random;
RecordsBattleResults records_battle_results;
s32 records_language = 1;
RecordsState records_state;
RecordsTechnique records_techniques[512];
RecordsDigimon records_digimon[64];
SoundModule sound_module;
int port_script_active = 0;

static s16 base_stats[2][3][5]; /* [side][member][stat] = { atk, def, spi, wis, spd } */
static s32 party_ids[3] = { 0, 1, 2 };

static GamestateRecord *stub_get_record(s32 i) {
    return &gamestate_data.digimon[i].record;
}

static s32 stub_get_party_member(s32 slot) {
    return (slot >= 0 && slot < 3) ? party_ids[slot] : -1;
}

static short stub_resists[2][7]; /* per side, the resists stub_get_stats gives (Resist Down picks the user's best) */

static FightstgStats *stub_get_stats(u8 side, s32 first, s32 member) {
    int s = side != 0;
    FightstgStats *out = first ? &fightstg_rules.stats[0] : &fightstg_rules.stats[1];
    FightstgMember *m = &fightstg_battle.state.members[s][member];
    int i;

    memset(out, 0, sizeof(*out));
    for (i = 0; i < 5; i++) {
        out->stats[i] = base_stats[s][member][i];
    }
    out->stats[0] += m->modifiers[0];
    out->stats[1] += m->modifiers[1];
    out->stats[4] += m->modifiers[2];
    out->stats[2] += m->modifiers[3];
    memcpy(out->resists, stub_resists[s], sizeof(stub_resists[s]));
    return out;
}

void port_hud_arm(void) {}
void port_log(const char *fmt, ...) { (void)fmt; }
void port_girls_refresh(void) {}
static s32 dummy_sound_play(s32 id) { (void)id; return 0; }
static s32 stub_phys_damage = 0;
static s32 stub_magic_damage = 0;
static int last_callout = -1;
static int time_guarded_stub = 0;
s32 fightstg_rules_get_damage(u8 side, s32 id) { (void)side; (void)id; return stub_phys_damage; }
s32 fightstg_rules_get_special_damage(u8 side, s32 id) { (void)side; (void)id; return stub_magic_damage; }
void *font_get_entry(void *d, s32 i) { (void)d; (void)i; return NULL; }
s32 wfightmn_update_idle_anim(u8 side, s32 amount) { (void)side; (void)amount; return 0; }

void def_callout_show(int kind, int side) { (void)side; last_callout = kind; }
void def_bestiary_reset(void) {}
void def_bestiary_discover(int i, int m) { (void)i; (void)m; }
int def_bestiary_known(int i) { (void)i; return 0; }
int def_bestiary_index(int s) { (void)s; return -1; }
void def_bestiary_savestate(struct PortState *s) { (void)s; }
int def_save_flag(int f) { (void)f; return 0; }
void def_save_flag_set(int f, int on) { (void)f; (void)on; }
void def_dri_battle_begin(void) {}
void def_dri_battle_end(int r) { (void)r; }
int def_dri_next_wave(void) { return -1; } /* no wave in these battles */
void def_dri_savestate(struct PortState *s) { (void)s; }
void def_bm_savestate(struct PortState *s) { (void)s; }
void def_recipe_savestate(struct PortState *s) { (void)s; }
void port_girls_savestate(struct PortState *s) { (void)s; }
void dw3_velvet_savestate(struct PortState *s) { (void)s; }
int dw3_velvet_text_own(s32 b, s32 i) { (void)b; (void)i; return 0; }
void def_travel_savestate(struct PortState *s) { (void)s; }
void def_evohint_savestate(struct PortState *s) { (void)s; }
void def_callout_savestate(struct PortState *s) { (void)s; }
void fightstg_events_add_gauge_full(void) {}
void fightstg_events_add_revert(void) {}
void def_superhunt_screen_savestate(struct PortState *s) { (void)s; }
void def_respec_savestate(struct PortState *s) { (void)s; }
void def_midi_savestate(struct PortState *s) { (void)s; }
void def_recolor_savestate(struct PortState *s) { (void)s; }
void def_skin_savestate(struct PortState *s) { (void)s; }
void def_story_savestate(struct PortState *s) { (void)s; }
const unsigned char *def_story_text(int base_id, int index) { (void)base_id; (void)index; return NULL; }
const unsigned char *def_story_line(int file, int index) { (void)file; (void)index; return NULL; }
/* Blast Gauge's purification: the save's record and the fights (definitive_bestiary.c, definitive_purify.c) */
void def_purify_battle_begin(void) {}
void def_purify_battle_end(int r) { (void)r; }
int def_purify_fighting(void) { return 0; }
void def_purify_savestate(struct PortState *s) { (void)s; }
int def_record_blast_quest(void) { return 0; }
int def_record_blast_next(int p) { (void)p; return 0; }
void def_record_blast_set_next(int p, int k) { (void)p; (void)k; }
int def_record_blast_find(int p, int k) { (void)p; (void)k; return -1; }
int def_record_blast_add(const DefBlastEntry *e) { (void)e; return -1; }
static DefBlastEntry blast_entries_stub[DEF_BLAST_QUEST_FORMS];
static int blast_count_stub;
int def_record_blast_count(void) { return blast_count_stub; }
const DefBlastEntry *def_record_blast_entry(int i) { return i >= 0 && i < blast_count_stub ? &blast_entries_stub[i] : 0; }
static s32 rand_stub;
static s32 rand_next_stub(void) { return rand_stub++; }
void def_record_blast_raise_best(int i, int v) { (void)i; (void)v; }
int def_record_chosen(void) { return -1; }
int def_record_heat(int p) { (void)p; return 0; }
void def_record_set_heat(int p, int t) { (void)p; (void)t; }
/* the story layer, the Time Room and the Super Rare hunt the battle hooks call (definitive_story.c,
 * definitive_time_room.c, definitive_superhunt.c): none of them in this test */
int def_record_story(int bit) { (void)bit; return 0; }
int def_story_charisma(void) { return 0; }
s32 gamestate_party_stat_levels[15]; /* the party's stat thresholds (src/main/gamestate.c): not in this test */ /* the story's hidden charisma (definitive_story.c) */
void def_record_set_story(int bit) { (void)bit; }
void def_story_battle_begin(void) {}
void def_story_battle_end(int r) { (void)r; }
void def_time_battle_begin(void) {}
void def_time_battle_end(int r) { (void)r; }
void def_time_savestate(struct PortState *s) { (void)s; }
int def_time_guarded(int species) { (void)species; return time_guarded_stub; }
void def_flee_ask_reset(void) {}
void def_flee_ask_savestate(struct PortState *s) { (void)s; }
void def_battle_prompt_reset(void) {}
void def_battle_prompt_savestate(struct PortState *s) { (void)s; }
int def_finale_phase(void) { return 0; }
int def_finale_active(void) { return 0; }
void def_finale_battle_begin(void) {}
int def_finale_golden_mode(void) { return 0; }
int def_finale_damage(int side, int value) { (void)side; return value; }
int def_super_bell_damage(int side, int damage) { (void)side; return damage; }
int def_purify_next_wave(void) { return -1; }
int def_finale_enemy_dark(void) { return 0; }
void def_finale_savestate(struct PortState *s) { (void)s; }
RecordsDigimon *records_get_digimon(s32 id) { (void)id; return NULL; }
static int super_done_stub; /* > DEF_SUPER_TUTORIAL: the Blast is unlocked (the last stand's check) */
int def_super_done(void) { return super_done_stub; }
static int super_on_stub; /* the Demon Bell in the bag */
int def_super_on(void) { return super_on_stub; }
void def_super_blast_note(void) {}
int def_record_chosen_charge(void) { return 0; }
void def_record_set_chosen_charge(int c) { (void)c; }
int def_record_blast_boost(void) { return 0; }
void def_record_blast_owe(int p, int tp) { (void)p; (void)tp; }
void def_hunt_battle_end(int r) { (void)r; }
void def_hunt_reward_done(void) {}
void def_hunt_savestate(struct PortState *s) { (void)s; }
int def_hunt_active(void) { return 0; }
int def_hunt_region_fighting(void) { return -1; }
int def_super_fighting(void) { return -1; }
void def_super_ai(int species, unsigned char *rules) { (void)species; (void)rules; }
int def_dri_challenge_fighting(void) { return -1; }
int def_dri_challenge_pending(void) { return -1; }
int def_persona_record_known(int id, int phase) { (void)id; (void)phase; return 0; }
void def_persona_record_learn(int id, int phase, int bits) { (void)id; (void)phase; (void)bits; }
int def_persona_record_solved(int id) { (void)id; return 0; }
void def_persona_record_solve(int id) { (void)id; }
void def_recolor_enemy_hue(int degrees) { (void)degrees; }
void def_hunt_skipped(void) {}
void def_rush_savestate(struct PortState *s) { (void)s; }
void def_guide_savestate(struct PortState *s) { (void)s; }
void def_variants_hook(void) {}
int def_variant_text_hidden(int f, int i) { (void)f; (void)i; return 0; }

const DefEnemyRow def_enemy_rows[] = { { 1, { 100, 100, 100, 100, 100, 100, 100 }, 0 } };
const int def_enemy_row_count = 1;

/* ---- Test harness ---- */
static int failures;

static void check(const char *name, int ok) {
    if (!ok) {
        failures++;
    }
    printf("%s %s\n", ok ? "ok" : "FAIL", name);
}

static void reset_battle(void) {
    int s, m;

    memset(&fightstg_battle, 0, sizeof(fightstg_battle));
    memset(&records_state, 0, sizeof(records_state));
    memset(&gamestate_data, 0, sizeof(gamestate_data));
    memset(records_digimon, 0, sizeof(records_digimon));
    memset(records_techniques, 0, sizeof(records_techniques));
    gamestate_data.funcs.get_party_member = stub_get_party_member;
    gamestate_data.funcs.get_record = stub_get_record;
    fightstg_rules.get_stats = stub_get_stats;
    for (s = 0; s < 2; s++) {
        for (m = 0; m < 3; m++) {
            fightstg_battle.state.members[s][m].digimon = (u16)(10 + s * 10 + m);
            fightstg_battle.state.members[s][m].hp = 500;
            fightstg_battle.state.members[s][m].max_hp = 500;
            base_stats[s][m][0] = 200; /* Attack */
            base_stats[s][m][1] = 200; /* Defense */
            base_stats[s][m][2] = 200; /* Spirit */
            base_stats[s][m][3] = 200; /* Wisdom */
            base_stats[s][m][4] = 200; /* Speed */
        }
    }
    def_log_begin();
}

int main(void) {
    int lvl, turns;

    /* 1. Overlevel Rush gap = 8 */
    reset_battle();
    { /* the Blast's forms in sequence: the next one when the level has it, else the last reached */
        int a1, a2, a3, a4, a5, a6;
        int k1 = def_blast_step(0, 1, &a1), k2 = def_blast_step(1, 9, &a2), k3 = def_blast_step(1, 10, &a3),
            k4 = def_blast_step(4, 40, &a4), k5 = def_blast_step(4, 39, &a5), k6 = def_blast_step(9, 30, &a6);
        check("blast sequence: 1st at level 1, stays at 9, 2nd at 10, 5th at 40 wraps, 4th under 40, bad next is 0",
              k1 == 0 && a1 == 1 && k2 == 0 && a2 == 1 && k3 == 1 && a3 == 2 && k4 == 4 && a4 == 0 && k5 == 3 &&
                  a5 == 4 && k6 == 0 && a6 == 1);
    }
    check("blast top step: the highest the level reaches (1: 0, 9: 0, 10: 1, 34: 2, 35: 3, 40: 4, 99: 4)",
          def_blast_top_step(1) == 0 && def_blast_top_step(9) == 0 && def_blast_top_step(10) == 1 &&
              def_blast_top_step(34) == 2 && def_blast_top_step(35) == 3 && def_blast_top_step(40) == 4 &&
              def_blast_top_step(99) == 4);
    { /* the DV Plug's last stand: the revived Rookie's Blast is the strongest its level reaches,
       * where the sequence (def_record_blast_next, 0 here) would give the first, the Champion's; a later Blast is
       * the sequence's again */
        FightstgMember *m = &fightstg_battle.state.members[0][0];
        int k, first, top, again;

        for (k = 0; k < DEF_BLAST_STEPS; k++) {
            records_digimon[0].blast_forms[k] = (u8)(40 + k);
        }
        records_digimon[0].id = 3;
        gamestate_data.digimon[0].record.stats.values[0] = 39; /* under DEF_BLAST_FREE_LEVEL: the sequence */
        gamestate_data.items[DEF_PLUG_ITEM] = 1;
        super_done_stub = DEF_SUPER_TUTORIAL + 1;
        first = def_blast_form(0, 0); /* before any last stand: the sequence */
        m->hp = 0;
        check("last stand: the DV Plug revives the fallen last partner", def_blast_plug_last_stand(0) == 1 && m->hp == 1);
        m->base_digimon = m->digimon; /* what wfightmn does before def_blast_form */
        m->digimon = 99;
        top = def_blast_form(0, 0);
        again = def_blast_form(0, 0);
        check("last stand: the Blast takes the level's top form (level 39: the 4th), then the sequence again",
              first == 40 && m->base_digimon == 3 && top == 43 && again == 40);
        reset_battle();
        super_done_stub = 0;
    }
    { /* DEF_BLAST_FREE_LEVEL: no repeat. Partner 0 has rows 40..44, partner 1 rows 50..53 and 44 (a shared Mega) */
        int k, i, seen[64] = { 0 }, ok = 1, row, last = -1;

        for (k = 0; k < DEF_BLAST_STEPS; k++) {
            records_digimon[0].blast_forms[k] = (u8)(40 + k);
            records_digimon[1].blast_forms[k] = (u8)(k < 4 ? 50 + k : 44);
        }
        pad_random.next = rand_next_stub;
        gamestate_data.digimon[0].record.stats.values[0] = DEF_BLAST_FREE_LEVEL;
        blast_count_stub = 0;
        /* while the record has room: never a species it holds, so nine Blasts bring nine species, partner 1's too */
        for (i = 0; i < 9; i++) {
            row = def_blast_form(0, 0);
            ok &= row >= 40 && !seen[row];
            seen[row] = 1;
            memset(&blast_entries_stub[blast_count_stub], 0, sizeof(DefBlastEntry));
            for (k = 0; k < 2 * DEF_BLAST_STEPS; k++) {
                if (records_digimon[k / DEF_BLAST_STEPS].blast_forms[k % DEF_BLAST_STEPS] == row) {
                    blast_entries_stub[blast_count_stub].partner = (unsigned char)(k / DEF_BLAST_STEPS);
                    blast_entries_stub[blast_count_stub].step = (unsigned char)(k % DEF_BLAST_STEPS);
                    break;
                }
            }
            blast_count_stub++;
        }
        check("free level: nine Blasts, nine species, another partner's forms among them",
              ok && seen[50] && seen[53] && seen[40] && seen[44]);
        /* every species held: any form, never the last Blast's twice in a row */
        for (ok = 1, i = 0; i < 20; i++) {
            row = def_blast_form(0, 0);
            ok &= row != last;
            last = row;
        }
        check("free level: with every species held, never the same form twice in a row", ok);
        gamestate_data.digimon[0].record.stats.values[0] = DEF_BLAST_FREE_LEVEL - 1;
        check("free level: under it, the sequence", def_blast_form(0, 0) == 40);
        blast_count_stub = 0;
        pad_random.next = 0;
        reset_battle();
    }
    check("overlevel: DEF_OVERLEVEL_GAP == 3", DEF_OVERLEVEL_GAP == 3);
    gamestate_data.digimon[0].record.stats.values[0] = 20;
    records_state.enemies[0].digimon = 100;
    records_state.enemies[0].level = 18; /* gap = 2 */
    check("overlevel: gap 2 does not offer rush", def_rush_offer() == 0);
    records_state.enemies[0].level = 17; /* gap = 3 */
    check("overlevel: gap 3 offers rush", def_rush_offer() == 1);
    check("overlevel: DEF_OVERLEVEL_GAP_SUPER == 9", DEF_OVERLEVEL_GAP_SUPER == 9);
    super_on_stub = 1; /* with the Demon Bell the gap is 9 */
    check("overlevel: the Bell's gap 3 does not offer rush", def_rush_offer() == 0);
    records_state.enemies[0].level = 12; /* gap = 8 */
    check("overlevel: the Bell's gap 8 does not offer rush", def_rush_offer() == 0);
    records_state.enemies[0].level = 11; /* gap = 9 */
    check("overlevel: the Bell's gap 9 offers rush", def_rush_offer() == 1);
    super_on_stub = 0;

    /* 2. Fixed 3-tier percentages */
    check("pct: +1=+20, +2=+35, +3=+50, -1=-15, -2=-25, -3=-35",
          def_mod_pct(1) == 20 && def_mod_pct(2) == 35 && def_mod_pct(3) == 50 &&
          def_mod_pct(-1) == -15 && def_mod_pct(-2) == -25 && def_mod_pct(-3) == -35 &&
          def_mod_pct(0) == 0);

    /* Exact modifier values on base 200 */
    reset_battle();
    def_mod_apply(0, 0, 0, 1, 3, 0);
    check("tier +1 on base 200 -> +40", fightstg_battle.state.members[0][0].modifiers[0] == 40 && def_mod_level(0, 0, 0) == 1);
    reset_battle();
    def_mod_apply(0, 0, 0, 2, 4, 0);
    check("tier +2 on base 200 -> +70", fightstg_battle.state.members[0][0].modifiers[0] == 70 && def_mod_level(0, 0, 0) == 2);
    reset_battle();
    def_mod_apply(0, 0, 0, 3, 3, 0);
    check("tier +3 on base 200 -> +100", fightstg_battle.state.members[0][0].modifiers[0] == 100 && def_mod_level(0, 0, 0) == 3);
    reset_battle();
    def_mod_apply(0x10, 0, 1, -1, 2, 9);
    check("tier -1 on base 200 -> -30", fightstg_battle.state.members[1][0].modifiers[1] == -30 && def_mod_level(1, 0, 1) == -1);
    reset_battle();
    def_mod_apply(0x10, 0, 1, -2, 3, 9);
    check("tier -2 on base 200 -> -50", fightstg_battle.state.members[1][0].modifiers[1] == -50 && def_mod_level(1, 0, 1) == -2);
    reset_battle();
    def_mod_apply(0x10, 0, 1, -3, 3, 9);
    check("tier -3 on base 200 -> -70", fightstg_battle.state.members[1][0].modifiers[1] == -70 && def_mod_level(1, 0, 1) == -3);

    /* 3. No stacking: same tier refreshes turns only, modifier unchanged */
    reset_battle();
    def_mod_apply_tech(0, 0, 0, 198, 48, 0); /* Double Power: +2, 12 turns -> +70 */
    def_party_turn_begins(); /* turns: 12 -> 11 */
    check("no-stack: after 1 turn, +2 has 11 turns left and stays +70",
          def_mod_turns_left(0, 0, 0) == 11 && fightstg_battle.state.members[0][0].modifiers[0] == 70);
    def_mod_apply_tech(0, 0, 0, 198, 48, 0); /* Recast Double Power */
    check("no-stack: recast +2 keeps modifier +70 and refreshes turns to 12",
          def_mod_level(0, 0, 0) == 2 && def_mod_turns_left(0, 0, 0) == 12 &&
          fightstg_battle.state.members[0][0].modifiers[0] == 70);

    /* 4. Stronger tier upgrades; weaker tier of same sign does not downgrade */
    def_mod_apply_tech(0, 0, 0, 199, 64, 0); /* Mega Strength: +3, 9 turns -> +100, turns max(12,9)=12 */
    check("upgrade: +2 -> +3 upgrades modifier to +100 and keeps 12 turns",
          def_mod_level(0, 0, 0) == 3 && def_mod_turns_left(0, 0, 0) == 12 &&
          fightstg_battle.state.members[0][0].modifiers[0] == 100);
    def_party_turn_begins();
    def_party_turn_begins();
    def_party_turn_begins();
    def_party_turn_begins(); /* turns: 12 -> 8 */
    def_mod_apply(0, 0, 0, 1, 9, 0); /* +1, 9 turns on +3, 8 turns */
    check("no-downgrade: +1 on +3 keeps +3 (+100) and refreshes turns to 9",
          def_mod_level(0, 0, 0) == 3 && def_mod_turns_left(0, 0, 0) == 9 &&
          fightstg_battle.state.members[0][0].modifiers[0] == 100);

    /* Same for debuffs: -1 -> -3 upgrades, -1 on -3 does not downgrade */
    def_mod_apply_tech(0x10, 0, 0, 132, -28, 8); /* Suppress Shot: -1, 6 turns */
    def_mod_apply_tech(0x10, 0, 0, 132, -28, 8);
    check("no-stack debuff: recast -1 keeps -30 and 6 turns",
          def_mod_level(1, 0, 0) == -1 && def_mod_turns_left(1, 0, 0) == 6 &&
          fightstg_battle.state.members[1][0].modifiers[0] == -30);
    def_mod_apply_tech(0x10, 0, 0, 195, -48, 8); /* Sapping Bloom: -3, 9 turns */
    check("upgrade debuff: -1 -> -3 upgrades to -70 and 9 turns",
          def_mod_level(1, 0, 0) == -3 && def_mod_turns_left(1, 0, 0) == 9 &&
          fightstg_battle.state.members[1][0].modifiers[0] == -70);

    /* 5. Opposite sign cleanly overwrites */
    def_mod_apply(0, 0, 0, -2, 9, 0); /* overwrite +3 on player with -2 */
    check("overwrite: -2 on +3 cleanly sets -2 (-50) for 9 turns",
          def_mod_level(0, 0, 0) == -2 && def_mod_turns_left(0, 0, 0) == 9 &&
          fightstg_battle.state.members[0][0].modifiers[0] == -50);
    def_mod_apply(0, 0, 0, 1, 9, 0); /* overwrite -2 with +1 */
    check("overwrite: +1 on -2 cleanly sets +1 (+40) for 9 turns",
          def_mod_level(0, 0, 0) == 1 && def_mod_turns_left(0, 0, 0) == 9 &&
          fightstg_battle.state.members[0][0].modifiers[0] == 40);

    /* 6. Turn countdown & expiration (plus extra action preservation) */
    reset_battle();
    def_mod_apply_tech(0, 0, 1, 200, 48, 0); /* Double Guard: +2 Def, 12 turns */
    def_action_resolved(0, 56, 100); /* hit */
    def_party_turn_begins(); /* 12 -> 11 */
    check("countdown party turn 1: 11 turns left, modifier +70",
          def_mod_turns_left(0, 0, 1) == 11 && fightstg_battle.state.members[0][0].modifiers[1] == 70);
    for (int t = 0; t < 10; t++) {
        def_party_turn_begins();
    }
    check("countdown party turn 11: 1 turn left, modifier +70",
          def_mod_turns_left(0, 0, 1) == 1 && fightstg_battle.state.members[0][0].modifiers[1] == 70);
    def_party_turn_begins(); /* 1 -> 0 -> expire */
    check("countdown party turn 12: expires -> level 0, turns 0, modifier 0",
          def_mod_level(0, 0, 1) == 0 && def_mod_turns_left(0, 0, 1) == 0 &&
          fightstg_battle.state.members[0][0].modifiers[1] == 0);

    /* Enemy 6-turn countdown */
    def_mod_apply_tech(0x10, 0, 0, 132, -28, 8); /* Suppress Shot: -1, 6 turns */
    for (int t = 0; t < 5; t++) {
        def_enemy_turn_begins();
    }
    check("countdown enemy turn 5: 1 turn left, modifier -30",
          def_mod_turns_left(1, 0, 0) == 1 && fightstg_battle.state.members[1][0].modifiers[0] == -30);
    def_enemy_turn_begins(); /* 1 -> 0 -> expire */
    check("countdown enemy turn 6: expires -> level 0, turns 0, modifier 0",
          def_mod_level(1, 0, 0) == 0 && def_mod_turns_left(1, 0, 0) == 0 &&
          fightstg_battle.state.members[1][0].modifiers[0] == 0);

    /* 7. Knockout clears buffs/debuffs */
    def_mod_apply(0, 0, 0, 2, 4, 0);
    def_member_knockout(0, 0);
    check("knockout clears level, turns, and modifier",
          def_mod_level(0, 0, 0) == 0 && def_mod_turns_left(0, 0, 0) == 0 &&
          fightstg_battle.state.members[0][0].modifiers[0] == 0);

    /* 8. Magic scaling follows 3-tier Attack/Defense modifiers */
    reset_battle();
    def_mod_apply(0, 0, 0, 3, 3, 0); /* +50% Atk -> 300/200 -> Spirit 200 becomes 300 */
    stub_get_stats(0, 1, 0);
    stub_get_stats(0x10, 0, 0);
    check("magic attack scales +50% with Tier +3 Attack buff (200 -> 300)", def_magic_attack(0) == 300);

    /* 9. Technique spec mapping & the technique rework's patching */
    def_mod_tech_spec(132, 0, -28, &lvl, &turns);
    check("spec 132 Suppress Shot -> -1, 6t", lvl == -1 && turns == 6);
    def_mod_tech_spec(131, 1, -24, &lvl, &turns);
    check("spec 131 Armor Pierce -> -1, 6t", lvl == -1 && turns == 6);
    def_mod_tech_spec(108, 0, -28, &lvl, &turns);
    check("spec 108 Cold Slash -> -1, 6t", lvl == -1 && turns == 6);
    def_mod_tech_spec(134, 0, -36, &lvl, &turns);
    check("spec 134 Siege Salvo -> -2, 9t", lvl == -2 && turns == 9);
    def_mod_tech_spec(81, 0, -40, &lvl, &turns);
    check("spec 81 Grisly Wing -> -2, 9t", lvl == -2 && turns == 9);
    def_mod_tech_spec(136, 1, -40, &lvl, &turns);
    check("spec 136 Fortress Salvo -> -2, 9t", lvl == -2 && turns == 9);
    def_mod_tech_spec(194, 0, -36, &lvl, &turns);
    check("spec 194 Power Seal -> -2, 9t", lvl == -2 && turns == 9);
    def_mod_tech_spec(195, 0, -48, &lvl, &turns);
    check("spec 195 Sapping Bloom -> -3, 9t", lvl == -3 && turns == 9);
    def_mod_tech_spec(198, 0, 48, &lvl, &turns);
    check("spec 198 Double Power -> +2, 12t", lvl == 2 && turns == 12);
    def_mod_tech_spec(199, 0, 64, &lvl, &turns);
    check("spec 199 Mega Strength -> +3, 9t", lvl == 3 && turns == 9);
    def_mod_tech_spec(200, 1, 48, &lvl, &turns);
    check("spec 200 Double Guard -> +2, 12t", lvl == 2 && turns == 12);
    def_mod_tech_spec(201, 1, 64, &lvl, &turns);
    check("spec 201 Mega Protection -> +3, 9t", lvl == 3 && turns == 9);
    def_mod_tech_spec(204, 0, -24, &lvl, &turns);
    check("spec 204 Lovely Charm -> -3, 9t", lvl == -3 && turns == 9);
    def_mod_tech_spec(205, 1, -24, &lvl, &turns);
    check("spec 205 Armor Break -> -2, 9t", lvl == -2 && turns == 9);
    def_mod_tech_spec(206, 1, -48, &lvl, &turns);
    check("spec 206 Armor Off -> -3, 9t", lvl == -3 && turns == 9);

    /* Verify the technique rework's patches applied by def_log_begin() -> def_mp_hook() -> patch_techniques() */
    check("patch_techniques: 194/195 converted to element 5 Atk-down & Digimon slots updated",
          records_techniques[194 - 1].element == 5 && records_techniques[194 - 1].kind == 26 &&
          records_techniques[194 - 1].mp_cost == 34 &&
          records_techniques[195 - 1].element == 5 && records_techniques[195 - 1].kind == 26 &&
          records_techniques[195 - 1].mp_cost == 44 &&
          records_techniques[134 - 1].defense_stat == 7 && records_techniques[136 - 1].defense_stat == 7 &&
          records_digimon[18].techniques[4] == 200 && records_digimon[18].technique_levels[3] == 45 &&
          records_digimon[31].techniques[4] == 194 && records_digimon[31].technique_levels[3] == 40 &&
          records_digimon[48].techniques[1] == 152 && records_digimon[48].techniques[3] == 199);

    /* 10. Boss Guard (DEF_GUARD_PCT = 30% until staggered, GUARDED callout on non-weakness) */
    {
        s32 dmg;

        reset_battle();
        sound_module.play = dummy_sound_play;
        stub_phys_damage = 1000;
        fightstg_action.side = 0;
        records_techniques[55 - 1].element = 2; /* physical, no element */
        records_techniques[55 - 1].defense_stat = 0;
        records_techniques[56 - 1].element = 3; /* Fire magic */
        records_techniques[56 - 1].defense_stat = 2;

        /* Regular enemy: not guarded */
        records_state.battle = 10;
        fightstg_battle.state.members[1][0].digimon = 100;
        fightstg_rules.stats[1].resists[0] = 100;
        last_callout = -1;
        dmg = def_get_damage(0, 55);
        def_hit_feedback();
        check("guard: regular enemy takes 100% damage and no GUARDED callout", dmg == 1000 && last_callout != DEF_CALLOUT_GUARDED);

        /* Campaign guarded boss (Datamon 313/141): physical hit cut to 30% + GUARDED */
        records_state.battle = 313;
        fightstg_battle.state.members[1][0].digimon = 141;
        last_callout = -1;
        dmg = def_get_damage(0, 55);
        def_hit_feedback();
        check("guard: Datamon (313/141) takes 30% before stagger + GUARDED callout",
              dmg == 300 && last_callout == DEF_CALLOUT_GUARDED);

        /* Next turn non-damaging action clears guard_hit */
        last_callout = -1;
        def_log_action(0, 4, 205);
        def_hit_feedback();
        check("guard: def_log_action clears guard_hit for non-damaging skills", last_callout != DEF_CALLOUT_GUARDED);

        /* Weakness magic hit on guarded Datamon: still guarded on the opening blow, but callout is WEAK! */
        fightstg_rules.stats[1].resists[0] = 60; /* Fire weakness */
        stub_magic_damage = 1000;
        last_callout = -1;
        dmg = def_get_special_damage(0, 56);
        def_hit_feedback();
        check("guard: magic weakness hit on guarded boss takes 30% and shows WEAK! (not GUARDED)",
              dmg == 300 && last_callout == DEF_CALLOUT_WEAK);

        /* Missed attack clears guard_hit & hit_class */
        last_callout = -1;
        dmg = def_get_damage(0, 55);
        def_action_resolved(0, 55, 0);
        def_hit_feedback();
        check("guard: miss clears guard_hit and hit_class (no GUARDED callout)", last_callout == -1);

        /* Counter damage also respects Boss Guard */
        dmg = def_counter_damage(0, 1000);
        check("guard: counter damage on guarded boss takes 30%", dmg == 300);

        /* Re-arm magic weakness hit and resolve so Stagger opens Guard */
        dmg = def_get_special_damage(0, 56);
        def_action_resolved(0, 56, dmg);
        last_callout = -1;
        dmg = def_get_damage(0, 55);
        def_hit_feedback();
        check("guard: staggered boss takes 100% damage and no GUARDED callout",
              dmg == 1000 && last_callout != DEF_CALLOUT_GUARDED);

        /* Time Room guarded boss: guarded when time_guarded_stub == 1, never on final boss (type 6) */
        reset_battle();
        records_state.battle = 10;
        fightstg_battle.state.members[1][0].digimon = 200;
        time_guarded_stub = 1;
        last_callout = -1;
        dmg = def_get_damage(0, 55);
        def_hit_feedback();
        check("guard: Time Room last challenger takes 30% + GUARDED",
              dmg == 300 && last_callout == DEF_CALLOUT_GUARDED);
        fightstg_battle.state.type = 6;
        last_callout = -1;
        dmg = def_get_damage(0, 55);
        def_hit_feedback();
        check("guard: final boss (type 6) is never guarded",
              dmg == 1000 && last_callout != DEF_CALLOUT_GUARDED);
        time_guarded_stub = 0;

        /* The red guard (BK WarGreymon 31/448, RED_ALWAYS): physical and counters at 30% with the red callout, a
         * weakness whole, any other magic at 30%, and a stagger never opens it. Its row makes it weak to Dark alone
         * (element 6, defense_stat 8); the live resistances are set by hand to match. */
        reset_battle();
        records_state.battle = 31;
        fightstg_battle.state.members[1][0].digimon = 448;
        records_techniques[56 - 1].element = 9; /* Dark magic */
        records_techniques[56 - 1].defense_stat = 8;
        fightstg_rules.stats[1].resists[6] = 60;
        stub_magic_damage = 1000;
        last_callout = -1;
        dmg = def_get_damage(0, 55);
        def_hit_feedback();
        check("red guard: physical takes 30% + red GUARDED", dmg == 300 && last_callout == DEF_CALLOUT_GUARDED_RED);
        last_callout = -1;
        dmg = def_get_special_damage(0, 56);
        def_hit_feedback();
        check("red guard: a weakness goes through whole and shows WEAK!", dmg == 1000 && last_callout == DEF_CALLOUT_WEAK);
        def_action_resolved(0, 56, dmg); /* the weakness staggers it */
        last_callout = -1;
        dmg = def_get_damage(0, 55);
        def_hit_feedback();
        check("red guard: staggered, physical still takes 30% + red GUARDED",
              dmg == 300 && last_callout == DEF_CALLOUT_GUARDED_RED);
        dmg = def_counter_damage(0, 1000);
        check("red guard: a counter takes 30%, even right after a weakness", dmg == 300);
        records_techniques[56 - 1].defense_stat = 2; /* Fire, which it resists */
        fightstg_rules.stats[1].resists[0] = 300;
        dmg = def_get_special_damage(0, 56);
        check("red guard: magic off the weakness takes 30%", dmg == 300);
        stub_phys_damage = 0;
    }
    { /* Resist Down's tiers: a level per element (0..-3), its own turns, a ceiling at -3 */
        int msg, t, ok;
        FightstgStats live;

        reset_battle();
        memset(stub_resists, 0, sizeof(stub_resists));
        stub_resists[0][0] = 900; /* the party's best: Fire, then Thunder */
        stub_resists[0][3] = 500;
        def_tech_effect(0, 207, &msg); /* Slow Down (remade): Fire -1 */
        check("resist down: Slow Down takes the best element to -1, the others untouched",
              msg == 2 && def_resist_down_tier(1, 0, 0) == -1 && def_resist_down_tier(1, 0, 3) == 0);
        def_tech_effect(0, 207, &msg);
        def_tech_effect(0, 207, &msg);
        ok = def_resist_down_tier(1, 0, 0) == -3;
        def_tech_effect(0, 207, &msg);
        check("resist down: each use one level further, never past -3", ok && def_resist_down_tier(1, 0, 0) == -3);
        memset(&live, 0, sizeof(live));
        for (t = 0; t < 7; t++) {
            live.resists[t] = 300;
        }
        def_apply_resist_mod(1, 0, &live);
        check("resist down: -3 takes the resist to its floor (1), -600 and not the stacked -320",
              live.resists[0] == 1 && live.resists[3] == 300);
        def_tech_effect(0, 208, &msg); /* Mega Break: Fire and Thunder */
        check("resist down: Mega Break takes a fresh element straight to -2, one at -3 stays there",
              def_resist_down_tier(1, 0, 3) == -2 && def_resist_down_tier(1, 0, 0) == -3 &&
                  def_resist_down_family_tier(1, 0, def_element_family(3)) == -2);
        def_tech_effect(0, 208, &msg);
        check("resist down: a second Mega Break, one level further", def_resist_down_tier(1, 0, 3) == -3);
        for (t = 0; t < DEF_BREAK_TURNS - 1; t++) {
            def_enemy_turn_begins();
        }
        ok = def_resist_down_tier(1, 0, 0) == -3;
        def_tech_effect(0, 207, &msg); /* renews Fire only */
        def_enemy_turn_begins();
        check("resist down: turns per element, a new hit renews its own only, the other wears off on its count",
              ok && def_resist_down_tier(1, 0, 0) == -3 && def_resist_down_tier(1, 0, 3) == 0 &&
                  (def_resist_down_mask(1, 0) & 0x09) == 0x01);
        for (t = 0; t < DEF_BREAK_TURNS - 1; t++) {
            def_enemy_turn_begins();
        }
        check("resist down: ... and the renewed one lasts its full turns", def_resist_down_tier(1, 0, 0) == 0);
        def_mod_apply(0, 0, 1, 2, 3, 0);
        fightstg_battle.state.members[0][0].modifiers[2] = -5; /* set outside def_mod_apply */
        check("mod tier: the HUD reads the level, and a stray modifier as one", def_mod_tier(0, 0, 1) == 2 &&
              def_mod_tier(0, 0, 2) == -1 && def_mod_tier(0, 0, 0) == 0);
        memset(stub_resists, 0, sizeof(stub_resists));
    }

    return failures ? 1 : 0;
}
