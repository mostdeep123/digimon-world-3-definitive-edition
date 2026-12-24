/* tests/port/definitive_superhunt.py's driver for port/game/definitive_superhunt.c (the Super Rare hunts). The game's
 * state the module reads (records_state, pad_random, ststatus_map_areas, def_on), the hunts' table and the map graph
 * are stand-ins. Prints "ok name" / "FAIL name" per case; exits 1 on a failure. */
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "pad.h"
#include "records.h"

#include "definitive.h"

void port_log(const char *fmt, ...) {
    (void)fmt;
}
static int on = 1;
int def_on(void) {
    return on;
}

/* The Hunter's Mark (definitive_market.c): not held here. */
int def_hunt_mark_mult(int n) {
    return n;
}

RecordsState records_state;
unsigned char ststatus_map_areas[0xF0];

static int draws;
static s32 next_value;
static s32 next(void) {
    draws++;
    return next_value;
}
PadRandom pad_random = { 0, NULL, next };

/* The world: areas 0 and 1 are sector 0, area 2 sector 1; area 3 none (a Digi-Egg map). Maps 0x200 (area 0), 0x201
 * and 0x202 (area 1) have random encounters, 0x203 (area 2) too, 0x204 (area 0) none; 0x205 is a Digi-Egg map (no
 * territory), 0x206 a wild map of area 0 that only hangs off 0x205 (like the UG lakes behind the underwater extras),
 * 0x207 a town map of area 2 that links 0x203 inside its own sector, 0x280 is 0x200's area on the second server.
 * Exits: 0x204 - 0x200 - 0x201 - 0x202 - 0x203 - 0x207, both ways; 0x200 - 0x205 - 0x206; 0x280 is reached from nowhere. */
const signed char def_hunt_sector_of[DEF_HUNT_AREAS] = { 0, 0, 1, -1 };
const unsigned short def_map_nodes[] = { 0x200, 0x201, 0x202, 0x203, 0x204, 0x205, 0x206, 0x207, 0x280 };
const unsigned short def_map_first[] = { 0, 3, 5, 7, 9, 10, 12, 13, 14, 15 };
const unsigned short def_map_edges[] = { 1, 4, 5, 0, 2, 1, 3, 2, 7, 0, 0, 6, 5, 3, 0 };
const unsigned char def_map_wild[] = { 1, 1, 1, 1, 0, 1, 1, 0, 1 };
const int def_map_node_count = 9;

/* Hunt 0: battle 5's second enemy, level 40, 10000 HP, sector 0 of the first server; hunt 1 sector 1; hunt 2 (a
 * tutorial's shape) only area 1 of sector 0. */
const DefSuperRare def_super_rares[DEF_SUPER_COUNT] = {
    { 5, 1, 40, 10000, 0, 0, -1, 301, 9000, 20, 0, 0 },
    { 6, 0, 50, 20000, 1, 0, -1, 400, 12000, 25, 300, 50 },
    { 7, 0, 3, 480, 0, 0, 1, 34, 1500, 8, 0, 0 },
};

/* Hunt 1 has its own AI: tech 3 every 3 turns, else the basic attack. */
const DefSuperAi def_super_ai_rows[DEF_SUPER_COUNT] = {
    [1] = { { { DEF_AI_TECH3, DEF_AI_EVERY, 3 }, { DEF_AI_BASIC, DEF_AI_ALWAYS, 0 }, { DEF_AI_BASIC, DEF_AI_ALWAYS, 0 },
              { DEF_AI_BASIC, DEF_AI_ALWAYS, 0 } } },
};

static int failures;
int def_super_reward(int amount) {
    return amount;
}
static void check(const char *name, int ok) {
    if (!ok) {
        failures++;
    }
    printf("%s %s\n", ok ? "ok" : "FAIL", name);
}

/* The battle the field sets up: battle 5's enemies (the Super Rare in slot 1), then def_super_scale. */
static void set_up_battle(void) {
    memset(&records_state, 0, sizeof(records_state));
    records_state.enemies[0].digimon = 300;
    records_state.enemies[1].digimon = 301;
    records_state.enemies[1].level = 70;
    records_state.enemies[1].hp = 5000;
    records_state.enemies[1].stat_scale = 20;
    records_state.enemies[2].digimon = 302;
    def_super_scale();
}

int main(void) {
    static const short points[] = { 20, 20, 300, 200, 50, 50 };
    unsigned char rec[DEF_SUPER_RECORD];
    int i, map, old, first;

    ststatus_map_areas[0x00] = 0x00;
    ststatus_map_areas[0x01] = 0x01;
    ststatus_map_areas[0x02] = 0x01;
    ststatus_map_areas[0x03] = 0x02;
    ststatus_map_areas[0x04] = 0x00;
    ststatus_map_areas[0x05] = 0x03;
    ststatus_map_areas[0x06] = 0x00;
    ststatus_map_areas[0x07] = 0x02;
    ststatus_map_areas[0x80] = 0x80;
    def_super_reset();

    check("the graph: maps apart by exits, none to a map with no way in or out of the graph",
          def_map_distance(0x200, 0x200) == 0 && def_map_distance(0x204, 0x203) == 4 && def_map_distance(0x203, 0x201) == 2 &&
              def_map_distance(0x200, 0x280) == -1 && def_map_distance(0x200, 0x999) == -1);

    check("a new game: the first hunt open, the others locked, none active",
          def_super_state(0) == DEF_SUPER_OPEN && def_super_state(1) == DEF_SUPER_LOCKED && def_super_active() == -1 &&
              def_super_map() == 0 && def_super_record_empty());
    check("a locked hunt cannot start", !def_super_start(1) && def_super_active() == -1);

    next_value = 1; /* the second of the territory's maps with random encounters: 0x201 */
    check("the open hunt starts", def_super_start(0) && def_super_active() == 0 && def_super_state(0) == DEF_SUPER_ACTIVE);
    check("its target sits on a map with random encounters of its territory, drawn", def_super_map() == 0x201);
    check("a wild map cut off by a map with no territory is never the target (like the UG lakes)",
          def_super_map() != 0x206);
    def_super_cancel();
    next_value = 3; /* would land on 0x206 if it were the fourth candidate */
    check("the candidate list leaves out wild maps with no way in from the sector",
          def_super_start(0) && def_super_map() == 0x200);
    def_super_cancel();
    next_value = 1;
    def_super_start(0);
    check("no second hunt while one is active", !def_super_start(0) && !def_super_start(1));
    check("its territory: the sector's maps of its server, not another sector's nor the other server's",
          def_super_in_territory(0x200) && def_super_in_territory(0x204) && !def_super_in_territory(0x203) &&
              !def_super_in_territory(0x280) && !def_super_in_territory(0x300) && def_super_in_region(0x01) &&
              !def_super_in_region(0x81) && !def_super_in_region(0x02) && !def_super_in_region(0xFF));

    check("the compass zone: same sector only, up to the reach; no other sector/server and no Digi-Egg map",
          def_super_territory_distance(0, 0x201) == 0 && def_super_territory_distance(0, 0x203) == -1 &&
              def_super_territory_distance(2, 0x204) == 2 && def_super_territory_distance(0, 0x280) == -1 &&
              def_super_territory_distance(0, 0x205) == -1 && !def_super_in_compass_zone(0x203) &&
              !def_super_in_compass_zone(0x280) && !def_super_in_compass_zone(0x205) &&
              def_super_in_compass_zone(0x200) && def_super_in_compass_zone(0x204) &&
              def_super_temperature(0x280, 0, 0) == DEF_TEMP_NONE && def_super_temperature(0x203, 0, 0) == DEF_TEMP_NONE &&
              def_super_temperature(0x205, 0, 0) == DEF_TEMP_NONE);
    check("the compass: cool at 2-3 maps of the sector, warm next door",
          def_super_temperature(0x204, 0, 0) == DEF_TEMP_COOL &&
              def_super_temperature(0x200, 0, 0) == DEF_TEMP_WARM && def_super_temperature(0x202, 0, 0) == DEF_TEMP_WARM);
    check("on the target's map, before its point is known: hot, and the field is asked for the candidates",
          def_super_temperature(0x201, 10, 10) == DEF_TEMP_HOT && def_super_step(0x201, 10, 10) == 2 &&
              def_super_step(0x200, 10, 10) == 0);
    def_super_set_points(points, 3, 10, 10);
    check("its point: of three candidates, the farthest from the arrival; hot away from it, burning close, a step on it "
          "starts the battle",
          def_super_temperature(0x201, 10, 10) == DEF_TEMP_HOT && def_super_temperature(0x201, 250, 150) == DEF_TEMP_BURNING &&
              !def_super_step(0x201, 20, 20) && !def_super_step(0x202, 300, 200) && !def_super_battle_ready() &&
              def_super_step(0x201, 300 + DEF_SUPER_POINT_RADIUS - 4, 200) && def_super_battle_ready());

    check("the point stays while the target does", def_super_step(0x201, 300, 200) == 1);
    set_up_battle();
    check("the battle: the Super Rare alone, at its level, its full HP for the bar, its stats as they are the first time",
          records_state.enemies[0].digimon == 301 && records_state.enemies[0].level == 40 &&
              records_state.enemies[0].hp == 10000 && records_state.enemies[0].stat_scale == 20 &&
              records_state.enemies[1].digimon == 0 && records_state.enemies[2].digimon == 0 && def_super_hp_left() == 10000);
    check("no instant knockout and no item 0x55 against a Super Rare",
          records_state.blocked[4] == 1 && records_state.blocked[5] == 1);
    check("the party cannot flee from the tutorial hunt", def_hunt_flee() == 0);
    check("it flees once it has lost DEF_SUPER_FLEE_PCT of its full HP in the battle, not before, nor when it falls",
          !def_super_should_flee(10000 - 2499) && def_super_should_flee(10000 - 2500) && !def_super_should_flee(0));
    next_value = 0;
    old = def_super_map();
    def_super_battle_end(0, 7500);
    check("it fled: it keeps the HP it lost and moves to another map of its territory",
          def_super_active() == 0 && def_super_hp_left() == 7500 && def_super_meets() == 1 && def_super_map() != old &&
              def_super_in_territory(def_super_map()) && def_super_map() != 0x204 && !def_super_battle_ready());

    map = def_super_map();
    def_super_set_points(points, 3, 0, 0);
    def_super_step(map, 300, 200);
    set_up_battle();
    check("found again: its full HP bar, the HP it has left, its stats as they were (the buff is on the damage it takes)",
          records_state.enemies[0].hp == 10000 && def_super_hp_left() == 7500 && records_state.enemies[0].stat_scale == 20);
    check("it flees again after losing another DEF_SUPER_FLEE_PCT in this battle",
          !def_super_should_flee(7500 - 2499) && def_super_should_flee(7500 - 2500));
    def_super_battle_end(2, 7400); /* the party fell */
    check("the party fell: the hunt goes on, the target moved with what it lost", def_super_active() == 0 &&
                                                                                 def_super_hp_left() == 7400 && def_super_meets() == 2);

    /* Super Hard doubles the HP in battle: the battle side counts in its units, the hunt in the table's. */
    map = def_super_map();
    def_super_set_points(points, 3, 0, 0);
    def_super_step(map, 300, 200);
    set_up_battle();
    i = def_super_hp_start(20000);
    check("in a battle with twice the HP: it starts at its share of the bar, flees after a quarter of the bar",
          i == 14800 && !def_super_should_flee(14800 - 4999) && def_super_should_flee(14800 - 5000));
    def_super_battle_end(0, 14800 - 5000);
    check("and what it lost goes back in the table's units", def_super_hp_left() == 4900 && def_super_meets() == 3);

    def_super_record_write(rec);
    def_super_reset();
    check("a new game forgets the hunt", def_super_active() == -1 && def_super_record_empty());
    def_super_record_read(rec);
    check("the record keeps the hunt under way: its target's map, HP lost and battles",
          def_super_active() == 0 && def_super_hp_left() == 4900 && def_super_meets() == 3 && def_super_map() != 0);

    map = def_super_map();
    def_super_set_points(points, 3, 0, 0);
    def_super_step(map, 300, 200);
    set_up_battle();
    def_super_battle_end(1, 0);
    check("won: its crystal, the hunt ends, the next one opens and this one can be repeated",
          def_super_crystals(0) == 1 && def_super_active() == -1 && def_super_done() == 1 && def_super_state(0) == DEF_SUPER_DONE &&
              def_super_state(1) == DEF_SUPER_OPEN && def_super_state(2) == DEF_SUPER_LOCKED);
    i = def_super_won_take(&first);
    check("the field's panel gets the hunt once, as a first win (it unlocks skin 1)",
          i == 0 && first == 1 && def_super_won_take(&first) == -1);

    next_value = 0;
    check("a finished hunt is repeated, with the target healed", def_super_start(0) && def_super_hp_left() == 10000 &&
                                                                    def_super_meets() == 0);
    map = def_super_map();
    def_super_set_points(points, 3, 0, 0);
    def_super_step(map, 300, 200);
    set_up_battle();
    def_super_battle_end(1, 0);
    check("won again: a second crystal, and the order does not move", def_super_crystals(0) == 2 && def_super_done() == 1);
    i = def_super_won_take(&first);
    check("and the panel gets it as a win again: no new skin", i == 0 && first == 0);

    def_super_start(1);
    def_super_battle_end(0, 100); /* no Super Rare battle under way: nothing happens */
    check("a battle's end that was not the Super Rare's changes nothing", def_super_active() == 1 && def_super_meets() == 0);
    check("hunt 1's target is in its own sector", def_super_map() == 0x203);
    def_super_cancel();
    check("cancelled: no hunt, the next one still open", def_super_active() == -1 && def_super_state(1) == DEF_SUPER_OPEN &&
                                                          def_super_temperature(0x203, 0, 0) == DEF_TEMP_NONE);

    {
        static short many[2 * 9];

        for (i = 0; i < 9; i++) {
            many[2 * i] = (short)(100 * (8 - i)); /* 800, 700, ..., 0 from the arrival at 0 */
            many[2 * i + 1] = 0;
        }
        next_value = 0;
        def_super_start(1);
        def_super_set_points(many, 9, 0, 0);
        check("of nine candidates, the one two thirds of the way by distance (600 of 0..800), not the farthest",
              def_super_step(0x203, 600, 0) == 1 && def_super_battle() == 6);
        def_super_battle_end(0, 100);
        def_super_set_points(many, 0, 55, 66);
        check("no candidate: it is found where the player stands", def_super_step(def_super_map(), 55, 66) == 1);
        def_super_cancel();
    }

    for (i = 0; i < 200; i++) {
        def_super_crystal_add(0, 1);
    }
    check("crystals stop at their cap", def_super_crystals(0) == DEF_SUPER_CRYSTAL_CAP);

    def_super_reset();
    memset(rec, 0xAA, sizeof(rec));
    def_super_record_write(rec);
    for (i = 0; i < DEF_SUPER_RECORD && rec[i] == 0; i++) {
    }
    check("nothing to keep writes all zeros", i == DEF_SUPER_RECORD && def_super_record_empty());

    memset(rec, 0, sizeof(rec));
    rec[0] = 1;            /* hunt 0 active */
    rec[2] = 0x03;         /* on 0x203: another sector's map (a table that changed) */
    rec[3] = 0x02;
    rec[4] = 0x10;         /* and more HP lost than it has */
    rec[5] = 0x27;
    rec[8] = 250;
    next_value = 0;
    def_super_record_read(rec);
    check("a record from another table: the target heals and moves into its territory; counts clamped",
          def_super_active() == 0 && def_super_hp_left() == 10000 && def_super_in_territory(def_super_map()) &&
              def_super_crystals(0) == DEF_SUPER_CRYSTAL_CAP);

    memset(rec, 0, sizeof(rec));
    rec[0] = 1;            /* hunt 0 active */
    rec[2] = 0x06;         /* on 0x206: a wild map cut off by a Digi-Egg map */
    rec[3] = 0x02;
    rec[4] = 0x40;         /* HP lost 0x1F40 = 8000 */
    rec[5] = 0x1F;
    next_value = 0;
    def_super_record_read(rec);
    check("a saved target on a map the compass cannot reach moves into the territory, keeping its HP lost",
          def_super_active() == 0 && def_super_map() != 0x206 && def_super_in_territory(def_super_map()) &&
              def_super_hp_left() == 2000);

    def_super_reset();
    memset(rec, 0, sizeof(rec));
    rec[1] = 2; /* two hunts finished: hunt 2 open */
    def_super_record_read(rec);
    next_value = 0;
    check("a hunt of one area: its target only on that area's maps (0x201, 0x202), the compass there and round it",
          def_super_start(2) && (def_super_map() == 0x201 || def_super_map() == 0x202) &&
              def_super_in_territory(0x201) && def_super_in_territory(0x202) && !def_super_in_territory(0x200) &&
              !def_super_in_territory(0x204) && def_super_in_region(0x01) && !def_super_in_region(0x00) &&
              !def_super_in_region(0x81) && def_super_temperature(0x200, 0, 0) != DEF_TEMP_NONE &&
              def_super_in_compass_zone(0x204));
    def_super_battle_end(0, 100);
    for (i = 0; i < 20; i++) {
        next_value = i;
        def_super_step(def_super_map(), 0, 0);
        def_super_set_points(points, 0, 0, 0);
        def_super_step(def_super_map(), 0, 0);
        def_super_battle_end(0, 400);
        if (def_super_map() != 0x201 && def_super_map() != 0x202) {
            break;
        }
    }
    check("fleeing, it stays on its area's maps", i == 20);
    def_super_cancel();

    check("the story's flags: none in a new game, kept by the record, and they make it not empty",
          def_super_flags() == 0);
    def_super_reset();
    def_super_flag_set(DEF_SUPER_FLAG_MET);
    def_super_flag_set(DEF_SUPER_FLAG_TUTORIAL);
    check("a record with only the flags is not empty", !def_super_record_empty());
    def_super_record_write(rec);
    def_super_reset();
    def_super_record_read(rec);
    check("the flags come back from the record", def_super_flags() == (DEF_SUPER_FLAG_MET | DEF_SUPER_FLAG_TUTORIAL));

    def_super_crystal_add(1, 2);
    check("a crystal sold gives its price and one fewer; none held gives nothing",
          def_super_crystal_sell(1) == 12000 && def_super_crystals(1) == 1 && def_super_crystal_sell(2) == 0 &&
              def_super_crystal_sell(-1) == 0 && def_super_crystal_sell(DEF_SUPER_COUNT) == 0);

    /* Tutorial Ogremon: player cannot flee, though Ogremon can flee (unless blessed Blast); non-tutorial allows flee
     * with buff tradeoff and never vanishes after 10 flees, reporting who fled. */
    def_super_reset();
    next_value = 0;
    def_super_start(0);
    def_super_step(def_super_map(), 0, 0);
    def_super_set_points(points, 3, 20, 20);
    def_super_step(def_super_map(), 300, 200);
    check("the tutorial's hits are whole, both ways: no percent, no cap, no level",
          def_super_damage(0, 5000, 3, 1, 480) == 5000 && def_super_damage(1, 300, 1, 1, 480) == 300);
    check("tutorial Ogremon blocks player flee while target flee and precision proximity work",
          def_super_tutorial_battle() && def_hunt_flee() == 0 &&
              def_super_proximity(def_super_map(), 300, 200) == 100 &&
              def_super_proximity(def_super_map(), 220, 150) > def_super_proximity(def_super_map(), 50, 50) &&
              def_super_proximity(def_super_map(), 50, 50) > def_super_proximity(def_super_map(), 20, 20) &&
              def_super_proximity(0x280, 0, 0) == -1);
    def_super_flee_note(DEF_SUPER_FLED_TARGET);
    def_super_battle_end(0, 360);
    check("target flee in tutorial records DEF_SUPER_FLED_TARGET once",
          def_super_fled_take() == DEF_SUPER_FLED_TARGET && def_super_fled_take() == DEF_SUPER_FLED_NONE);
    def_super_step(def_super_map(), 0, 0);
    def_super_set_points(points, 3, 20, 20);
    def_super_step(def_super_map(), 300, 200);
    check("a tutorial not yet won is still the tutorial", def_super_tutorial_battle() && def_hunt_flee() == 0);
    def_super_cancel();

    /* After the tutorial is won, repeating Ogremon is an ordinary level-3 hunt: normal damage rules, player can flee. */
    def_super_reset();
    memset(rec, 0, sizeof(rec));
    rec[1] = 1;
    def_super_record_read(rec);
    next_value = 0;
    def_super_start(0);
    def_super_step(def_super_map(), 0, 0);
    def_super_set_points(points, 3, 20, 20);
    def_super_step(def_super_map(), 300, 200);
    check("a finished tutorial is an ordinary hunt when repeated: normal scaling and player flee",
          !def_super_tutorial_battle() && def_hunt_flee() == 1 && def_super_damage(1, 300, 1, 1, 480) == 300 &&
              def_super_damage(0, 5000, 3, 1, 480) == 250 && def_super_damage(0, 5000, 3, 40, 480) == 5000);
    def_super_cancel();

    /* Non-tutorial Super Rare: player fleeing 15 times keeps HP, caps meets at DEF_SUPER_MEETS_CAP, never vanishes */
    def_super_reset();
    memset(rec, 0, sizeof(rec));
    rec[1] = 1;
    def_super_record_read(rec);
    next_value = 0;
    def_super_start(1);
    for (i = 0; i < 15; i++) {
        next_value = i;
        def_super_step(def_super_map(), 0, 0);
        def_super_set_points(points, 0, 0, 0);
        def_super_step(def_super_map(), 0, 0);
        check("player can flee non-tutorial Super Rare", def_hunt_flee() == 1);
        def_super_flee_note(DEF_SUPER_FLED_PLAYER);
        def_super_battle_end(0, 18000);
    }
    check("after 15 player flees, Super Rare stays active, keeps HP, caps meets at DEF_SUPER_MEETS_CAP, notes player flee",
          def_super_active() == 1 && def_super_hp_left() == 18000 && def_super_meets() == DEF_SUPER_MEETS_CAP &&
              def_super_fled_take() == DEF_SUPER_FLED_PLAYER && def_super_fled_take() == DEF_SUPER_FLED_NONE);
    def_super_cancel();

    /* The player's damage on a Super Rare (hunt 1: recommended level 50, 20000 HP, 300%): the percent, the level, the cap per
     * action shared among the hits, the floor of a battle, and what is left alone. */
    def_super_reset();
    memset(rec, 0, sizeof(rec));
    rec[1] = 1;
    def_super_record_read(rec);
    next_value = 0;
    def_super_start(1);
    def_super_step(def_super_map(), 0, 0);
    def_super_set_points(points, 3, 0, 0);
    def_super_step(def_super_map(), 300, 200);
    set_up_battle();
    check("the battle is hunt 1's, the bar 20000 in its units", def_super_battle_ready() && def_super_hp_start(20000) == 20000);
    {
        static const unsigned char disc[16] = { 2, 1, 64, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 };
        unsigned char rules[16], other[16];

        memcpy(rules, disc, 16);
        memcpy(other, disc, 16);
        def_super_ai(400, rules);
        def_super_ai(301, other);
        check("in its battle the hunt's own AI replaces the species' rules (the fourth too); another species keeps its own",
              rules[0] == DEF_AI_TECH3 && rules[1] == DEF_AI_EVERY && rules[2] == 3 && rules[3] == 0 &&
                  rules[4] == DEF_AI_BASIC && rules[12] == DEF_AI_BASIC && memcmp(other, disc, 16) == 0);
        check("its own heal is cut to 5% of its bar (1000 of 20000), a small one is whole, the party's is never touched",
              def_super_heal(1, 8288) == 1000 && def_super_heal(1, 400) == 400 && def_super_heal(0, 8288) == 8288);
        def_super_battle_end(0, 20000);
        def_super_ai(400, rules);
        check("out of its battle the species' own rules come back", memcmp(rules, disc, 16) == 0);
        check("out of its battle a heal is whole", def_super_heal(1, 8288) == 8288);
        def_super_step(def_super_map(), 0, 0);
        def_super_set_points(points, 3, 0, 0);
        def_super_step(def_super_map(), 300, 200);
        set_up_battle();
        def_super_hp_start(20000);
        def_super_cancel();
        def_super_reset();
        memset(rec, 0, sizeof(rec));
        rec[1] = 1;
        def_super_record_read(rec);
        next_value = 0;
        def_super_start(1);
        def_super_step(def_super_map(), 0, 0);
        def_super_set_points(points, 3, 0, 0);
        def_super_step(def_super_map(), 300, 200);
        set_up_battle();
        def_super_hp_start(20000);
    }
    check("its own blows on the party are its atk_pct (50%), never to nothing; a missed hit is not touched",
          def_super_damage(1, 100, 1, 50, 20000) == 50 && def_super_damage(1, 1, 1, 50, 20000) == 1 &&
              def_super_damage(0, 0, 1, 50, 20000) == 0);
    check("its percent: 300% at the recommended level", def_super_damage(0, 100, 1, 50, 20000) == 300);
    check("above the recommended level nothing is added", def_super_damage(0, 100, 1, 99, 20000) == 300);
    check("no per-action cap: full scaled damage lands (3000 on 1000 at 300%)", def_super_damage(0, 1000, 1, 50, 20000) == 3000);
    check("multi-hit actions are not split by an artificial cap", def_super_damage(0, 1000, 4, 50, 20000) == 3000);
    check("under the level: 85% of the damage left per missing level, down to the floor",
          def_super_damage(0, 100, 1, 48, 20000) == 216 && def_super_damage(0, 100, 1, 45, 20000) == 129 &&
              def_super_damage(0, 100, 1, 40, 20000) == 51 && def_super_damage(0, 100, 1, 30, 20000) == 15 &&
              def_super_damage(0, 100, 1, 1, 20000) == 15);
    check("a level not known (0) is not punished", def_super_damage(0, 100, 1, 0, 20000) == 300);
    check("no per-battle floor: full scaled damage still lands past flee threshold",
          def_super_damage(0, 1000, 1, 50, 14000) == 3000 && def_super_damage(0, 1000, 1, 50, 13000) == 3000);
    check("the game's 9999 per-hit cap still holds so s16 HP cannot wrap",
          def_super_damage(0, 9999, 1, 50, 20000) == 9999 && def_super_damage(0, 5000, 1, 50, 20000) == 9999);
    def_super_blast_note();
    check("blessed Blast keeps it from fleeing and deals full scaled damage",
          def_super_damage(0, 1000, 1, 50, 13000) == 3000);
    def_super_battle_end(0, 20000);
    def_super_step(def_super_map(), 0, 0);
    def_super_set_points(points, 3, 0, 0);
    def_super_step(def_super_map(), 300, 200);
    set_up_battle();
    check("met again: it takes DEF_SUPER_BUFF_PCT less of the player's damage, its blows stay the same",
          def_super_meets() == 1 && def_super_damage(0, 100, 1, 50, 20000) == 300 * 100 / (100 + DEF_SUPER_BUFF_PCT) &&
              def_super_damage(1, 100, 1, 50, 20000) == 50);
    def_super_cancel();

    on = 0;
    def_super_reset();
    draws = 0;
    check("in a replay script no hunt starts and nothing is drawn", !def_super_start(0) && draws == 0 &&
                                                                       !def_super_step(0x201, 300, 200));
    return failures != 0;
}
