/* tests/port/definitive.py's driver for port/game/definitive_mask.c: closed cases of the weakness rule.
 * Prints "ok <name>" or "FAIL <name> got <mask> want <mask>" per case; exits 1 on a failure. */
#include <stdio.h>

#include "definitive.h"

static int failures;

static void mask_case(const char *name, const short r[7], int dark, int want) {
    int got = def_weakness_mask(r, dark);

    if (got != want) {
        failures++;
        printf("FAIL %s got 0x%02X want 0x%02X\n", name, got, want);
    } else {
        printf("ok %s\n", name);
    }
}

static void check(const char *name, int ok) {
    if (!ok) {
        failures++;
    }
    printf("%s %s\n", ok ? "ok" : "FAIL", name);
}

/* One player turn on target 0: starts it (normal or extra, as the queue would), the action resolves, then the queue is
 * asked for the next event: returns 1 when an extra action was granted. */
static int turn(DefChain *c, int hit, int elem, int weak) {
    def_chain_party_turn(c);
    def_chain_player_hit(c, 0, hit, elem, weak);
    return def_chain_take_extra(c);
}

static void chain_cases(void) {
    DefChain c;
    int i;

    def_chain_reset(&c);
    check("chain: a weakness hit gives an extra action and opens the target", turn(&c, 1, 0, 1) == 1 && c.staggered[0]);
    check("chain: the extra turn is not a new window", (def_chain_party_turn(&c), c.cur_extra == 1 && c.window_used == 1));
    def_chain_player_hit(&c, 0, 1, 0, 1);
    check("chain: the same weakness again in the window: no extra", def_chain_take_extra(&c) == 0);
    check("chain: a hit on an open target by the same weakness leaves it open", c.staggered[0] == 1);
    def_chain_party_turn(&c);
    def_chain_player_hit(&c, 0, 1, 3, 1);
    check("chain: the second weakness gives another extra", def_chain_take_extra(&c) == 1);
    def_chain_party_turn(&c);
    def_chain_player_hit(&c, 0, 1, 0, 0);
    check("chain: a hit that is no weakness closes the open target", c.staggered[0] == 0 && def_chain_take_extra(&c) == 0);
    def_chain_party_turn(&c); /* the next normal action: a new window */
    check("chain: a normal action starts the window again", c.cur_extra == 0 && c.window_used == 0);
    check("chain: so the first weakness gives its extra again", turn(&c, 1, 0, 1) == 1);

    def_chain_reset(&c);
    check("chain: a miss does nothing", turn(&c, 0, 0, 1) == 0 && !c.staggered[0]);
    check("chain: a physical blow without element never opens", turn(&c, 1, -1, 1) == 0 && !c.staggered[0]);
    check("chain: a hit that is no weakness does not open", turn(&c, 1, 2, 0) == 0 && !c.staggered[0]);

    def_chain_reset(&c);
    turn(&c, 1, 0, 1);
    def_chain_enemy_acts(&c, 0);
    check("chain: the enemy that acts is closed", c.staggered[0] == 0);
    def_chain_enemy_acts(&c, 1);
    check("chain: another enemy's action closes nothing else", def_chain_swap_free(&c, 0) == 0);

    def_chain_reset(&c);
    check("swap: not free with no open target", def_chain_swap_free(&c, 0) == 0);
    turn(&c, 1, 0, 1); /* opens target 0; the extra is taken */
    def_chain_party_turn(&c); /* the extra action's turn */
    check("swap: free with an open target", def_chain_swap_free(&c, 0) == 1);
    def_chain_swap_chosen(&c, 0);
    check("swap: the free swap gives an extra action and is spent", c.extra_pending == 1 && def_chain_swap_free(&c, 0) == 0);
    def_chain_take_extra(&c);
    def_chain_party_turn(&c);
    def_chain_swap_chosen(&c, 0);
    check("swap: once per window", c.extra_pending == 0);
    def_chain_party_turn(&c); /* a normal turn: the window starts again */
    c.staggered[0] = 1;
    check("swap: free again in the next window", def_chain_swap_free(&c, 0) == 1);

    def_chain_reset(&c);
    def_chain_relay_set(&c);
    check("relay: the next swap is free with no open target", def_chain_swap_free(&c, 0) == 1);
    def_chain_swap_chosen(&c, 0);
    check("relay: it gives an extra action and is spent", c.extra_pending == 1 && c.relay == 0 && def_chain_swap_free(&c, 0) == 0);
    def_chain_reset(&c);
    turn(&c, 1, 0, 1);
    def_chain_party_turn(&c);
    def_chain_relay_set(&c);
    def_chain_swap_chosen(&c, 0);
    check("relay: it leaves the window's own free swap for later", c.swap_used == 0 && def_chain_swap_free(&c, 0) == 1);

    def_chain_reset(&c);
    for (i = 0; i < 3; i++) { /* Fire, Water, Wind: three families in one window give three */
        static const int elems[3] = { 0, 1, 3 };

        def_chain_party_turn(&c);
        def_chain_player_hit(&c, 0, 1, elems[i], 1);
        c.staggered[0] = 1;
        if (def_chain_take_extra(&c) != 1) {
            break;
        }
    }
    check("chain: three weakness families in one window, three extras (no cap)", i == 3 && c.window_used == 0x0F);

    def_chain_reset(&c);
    turn(&c, 1, 1, 1); /* Water: its extra */
    def_chain_party_turn(&c);
    def_chain_player_hit(&c, 0, 1, 2, 1);
    check("chain: Ice after Water in the window gives no second extra (one affinity), the target stays open",
          def_chain_take_extra(&c) == 0 && c.staggered[0] == 1);

}

static void mult_case(const char *name, int got, int want) {
    check(name, got == want);
    if (got != want) {
        printf("  got %d want %d\n", got, want);
    }
}

static void multiplier_cases(void) {
    const short none[7] = { 0, 0, 0, 0, 0, 0, 0 };
    const short full[7] = { 999, 999, 999, 999, 999, 999, 999 };
    const short water_only[7] = { 0, 999, 0, 0, 0, 0, 0 };
    const short ice_only[7] = { 0, 0, 999, 0, 0, 0, 0 };
    const short over[7] = { 5000, 0, 0, 0, 0, 0, 0 };

    mult_case("mult: neutral is 1.0", def_multiplier(0, 0, 0, def_affinity(0, full)), 1000);
    mult_case("mult: weak is 1.5", def_multiplier(1, 0, 0, 0), 1500);
    mult_case("mult: weak and open, full Fire affinity: 1+.5+.2+.4+.4", def_multiplier(1, 1, 0, def_affinity(0, full)), 2500);
    mult_case("mult: a pair 999+0 is half the ceiling (water)", def_affinity(1, water_only), 400);
    mult_case("mult: ... and the same for ice", def_affinity(2, ice_only), 400);
    mult_case("mult: the pair at 999+999 is 0.8", def_affinity(1, full), 800);
    mult_case("mult: Thunder with Machine, 999+999", def_affinity(4, full), 800);
    mult_case("mult: Machine alone 0, Thunder 999: 0.4", def_affinity(5, (const short[7]){ 0, 0, 0, 0, 999, 0, 0 }), 400);
    mult_case("mult: Wind full 0.4", def_affinity(3, full), 400);
    mult_case("mult: Dark full 0.8", def_affinity(6, full), 800);
    mult_case("mult: no resists, no affinity", def_affinity(0, none), 0);
    mult_case("mult: a stat past 999 counts as 999", def_affinity(0, over), 400);
    mult_case("mult: resisted is the resisted multiplier, no bonus", def_multiplier(1, 1, 1, 300), 500);
    mult_case("mult: open alone with affinity: 1+.2+.3", def_multiplier(0, 1, 0, 300), 1500);
    mult_case("mult: weak alone, Fire at 499 (convex): 1+.5+.099", def_multiplier(1, 0, 0, def_affinity(0, (const short[7]){ 499, 0, 0, 0, 0, 0, 0 })), 1599);
    mult_case("mult: Fire at 555 is 0.123, not half the ceiling", def_affinity(0, (const short[7]){ 555, 0, 0, 0, 0, 0, 0 }), 123);
    mult_case("mult: Dark at 555 is 0.246", def_affinity(6, (const short[7]){ 0, 0, 0, 0, 0, 0, 555 }), 246);
    mult_case("mult: a pair at 555+555 is 0.246", def_affinity(1, (const short[7]){ 0, 555, 555, 0, 0, 0, 0 }), 246);
    mult_case("mult: a pair at 500+500 is a quarter of the ceiling", def_affinity(1, (const short[7]){ 0, 500, 500, 0, 0, 0, 0 }), 200);
    mult_case("mult: Fire at 900 is 0.324", def_affinity(0, (const short[7]){ 900, 0, 0, 0, 0, 0, 0 }), 324);
    check("mult: the fine unit ranks what def_affinity rounds to 0 (Fire 30 vs Dark 20)",
          def_affinity(0, (const short[7]){ 30, 0, 0, 0, 0, 0, 20 }) == 0 &&
              def_affinity_fine(0, (const short[7]){ 30, 0, 0, 0, 0, 0, 20 }) > 0 &&
              def_affinity_fine(6, (const short[7]){ 30, 0, 0, 0, 0, 0, 20 }) > 0);

    mult_case("enemy elem: below Lv28 stays 1.0", def_enemy_elem_mult(27, 1000, 0, 180, 700), 1000);
    mult_case("enemy elem: Lv28 ramps 1/7 on strong tech", def_enemy_elem_mult(28, 1000, 0, 180, 700), 1300);
    mult_case("enemy elem: Lv34 full ceiling normal (2.5x)", def_enemy_elem_mult(34, 1500, 0, 30, 200), 2500);
    mult_case("enemy elem: Lv34 full ceiling strong by MP (3.1x)", def_enemy_elem_mult(34, 1500, 0, 60, 200), 3100);
    mult_case("enemy elem: Lv34 full ceiling strong by power (3.1x)", def_enemy_elem_mult(34, 1500, 0, 0, 350), 3100);
    check("enemy elem: Lv34 rushed player (sum 2000) takes ~2.15x normal, ~2.62x strong",
          def_enemy_elem_mult(34, 2000, 0, 30, 200) == 2154 && def_enemy_elem_mult(34, 2000, 0, 120, 600) == 2616);
    mult_case("enemy elem: Lv34 grinded player (sum 3570+) drops to 1.0", def_enemy_elem_mult(34, 3570, 0, 180, 700), 1000);
    mult_case("enemy elem: Lv60 maxed player (sum 4995) reaches 1.0", def_enemy_elem_mult(60, 4995, 0, 180, 700), 1000);
    mult_case("enemy elem fire: Lv38 half cap (304 Fire) cuts strong bonus in half (2.05x)",
              def_enemy_elem_mult(38, 1500, 304, 180, 700), 2050);
    mult_case("enemy elem fire: Lv38 full cap (608 Fire) tempers to 1.0",
              def_enemy_elem_mult(38, 1500, 608, 180, 700), 1000);
    mult_case("enemy elem fire: Lv65 capped at 999 Fire tempers to 1.0",
              def_enemy_elem_mult(65, 1500, 999, 180, 700), 1000);
    check("enemy elem resist: 1.0->100, 2.5->50, 3.1->30",
          def_enemy_elem_resist(1000) == 100 && def_enemy_elem_resist(2500) == 50 && def_enemy_elem_resist(3100) == 30);
}

static void status_cases(void) {
    int c, h, r;
    int plain = def_status_chance_calc(30, 100, 100, 0, 0, 0);
    int open = def_status_chance_calc(30, 100, 100, 0, 0, 1);
    int boss = def_status_chance_calc(30, 100, 100, 0, 1, 0);

    check("status: equal precision keeps the base chance", plain == 30);
    check("status: a precision lead raises it, a deficit lowers it",
          def_status_chance_calc(30, 200, 100, 0, 0, 0) > plain && def_status_chance_calc(30, 100, 200, 0, 0, 0) < plain);
    check("status: stagger raises it drastically", open >= plain * 3 / 2 + DEF_STAGGER_STATUS_BONUS);
    check("status: a boss lowers it but stagger still opens it", boss < plain && def_status_chance_calc(30, 100, 100, 0, 1, 1) > boss);
    check("status: clamped to 1..127", def_status_chance_calc(0, 0, 999, 999, 1, 0) == 1 &&
                                         def_status_chance_calc(120, 999, 0, 0, 0, 1) == 0x7F &&
                                         def_status_chance_calc(120, 999, 0, 0, 1, 1) == DEF_BOSS_STATUS_CAP);
    check("party hit: 5% miss at Speed 1, 1% at 999, clamped outside",
          def_party_miss_calc(1) == DEF_PARTY_MISS_MAX_Q && def_party_miss_calc(999) == DEF_PARTY_MISS_MIN_Q &&
              def_party_miss_calc(0) == DEF_PARTY_MISS_MAX_Q && def_party_miss_calc(5000) == DEF_PARTY_MISS_MIN_Q);
    check("party hit: more Speed never misses more", def_party_miss_calc(400) <= def_party_miss_calc(200) &&
                                                         def_party_miss_calc(400) > DEF_PARTY_MISS_MIN_Q);
    check("multi-hit: the first strike is a single blow's", def_party_miss_strike_calc(400, 0, DEF_MULTI_STEP_MAX_Q,
                                                                    DEF_MULTI_STEP_MIN_Q, DEF_MULTI_STEP_CAP) ==
                                                         def_party_miss_calc(400));
    check("multi-hit: the 4th strike misses 41% at Speed 1, 19% at 999",
          def_party_miss_strike_calc(1, 3, DEF_MULTI_STEP_MAX_Q, DEF_MULTI_STEP_MIN_Q, DEF_MULTI_STEP_CAP) ==
                  DEF_PARTY_MISS_MAX_Q + 3 * DEF_MULTI_STEP_MAX_Q &&
              def_party_miss_strike_calc(999, 3, DEF_MULTI_STEP_MAX_Q, DEF_MULTI_STEP_MIN_Q, DEF_MULTI_STEP_CAP) ==
                  DEF_PARTY_MISS_MIN_Q + 3 * DEF_MULTI_STEP_MIN_Q);
    check("multi-hit: past the cap a strike misses as the 4th",
          def_party_miss_strike_calc(400, 19, DEF_MULTI_STEP_MAX_Q, DEF_MULTI_STEP_MIN_Q, DEF_MULTI_STEP_CAP) ==
              def_party_miss_strike_calc(400, 3, DEF_MULTI_STEP_MAX_Q, DEF_MULTI_STEP_MIN_Q, DEF_MULTI_STEP_CAP));
    check("multi-hit: each strike misses more, more Speed less",
          def_party_miss_strike_calc(400, 2, 492, 246, 3) > def_party_miss_strike_calc(400, 1, 492, 246, 3) &&
              def_party_miss_strike_calc(800, 2, 492, 246, 3) < def_party_miss_strike_calc(400, 2, 492, 246, 3));
    check("multi-hit: never sure to miss", def_party_miss_strike_calc(1, 20, 4000, 4000, 20) == 4095);
    check("poison: wind, precision and spirit each add damage",
          def_poison_dot_calc(10, 300, 0, 0) > def_poison_dot_calc(10, 0, 0, 0) &&
              def_poison_dot_calc(10, 0, 200, 0) > def_poison_dot_calc(10, 0, 0, 0) &&
              def_poison_dot_calc(10, 0, 0, 200) > def_poison_dot_calc(10, 0, 0, 0));
    check("poison: capped at a quarter of max HP, at least 1", def_poison_cap(9999, 400) == 100 && def_poison_cap(0, 400) == 1 &&
                                                                 def_poison_cap(30, 400) == 30);
    check("revive: tiers known, others not", def_revive_tier(DEF_REVIVE_T1_ITEM, &c, &h, &r) &&
                                                 def_revive_tier(DEF_REVIVE_T2_ITEM, &c, &h, &r) &&
                                                 def_revive_tier(DEF_REVIVE_T3_ITEM, &c, &h, &r) && !def_revive_tier(1, &c, &h, &r));
    def_revive_tier(DEF_REVIVE_T1_ITEM, &c, &h, &r);
    check("revive: within the rated HP the chance is the tier's", def_revive_chance(c, r, r) == c);
    check("revive: above it the chance falls, never under the floor", def_revive_chance(c, r, r * 2) == c / 2 &&
                                                                       def_revive_chance(c, r, r * 100) == DEF_REVIVE_MIN_CHANCE);
    check("revive: better tiers return more HP and a higher chance", DEF_REVIVE_T2_HP_PCT > DEF_REVIVE_T1_HP_PCT &&
                                                                       DEF_REVIVE_T3_HP_PCT > DEF_REVIVE_T2_HP_PCT &&
                                                                       DEF_REVIVE_T2_CHANCE > DEF_REVIVE_T1_CHANCE);
    check("life plug: half the max MP, at least 1, none when there is no MP",
          def_life_plug_mp(100) == 50 && def_life_plug_mp(999) == 499 && def_life_plug_mp(1) == 1 &&
              def_life_plug_mp(0) == 0);
    check("revive tech: scales with MP and Wisdom, clamped to floor..cap",
          def_revive_tech_chance(0, 0) == DEF_REVIVE_MIN_CHANCE &&
              def_revive_tech_chance(200, 200) == 60 &&
              def_revive_tech_chance(200, 350) == 67 &&
              def_revive_tech_chance(200, 600) == 80 &&
              def_revive_tech_chance(200, 999) == DEF_REVIVE_TECH_MAX_CHANCE);
}

int main(void) {
    const short equal[7] = { 100, 100, 100, 100, 100, 100, 100 };
    const short one[7] = { 60, 100, 100, 100, 100, 100, 100 };
    const short two[7] = { 60, 60, 60, 100, 100, 100, 100 };      /* Fire and Water+Ice: two families */
    const short water[7] = { 100, 60, 100, 100, 100, 100, 100 };  /* Water low, Ice not (a modifier): the pair is one */
    const short machine[7] = { 100, 100, 100, 100, 100, 60, 100 };
    const short three[7] = { 60, 60, 60, 60, 100, 100, 100 };     /* three families: no cap */
    const short all_low[7] = { 60, 60, 60, 60, 60, 60, 100 };     /* every family: no median to hide them */
    const short edge_in[7] = { 80, 100, 100, 100, 100, 100, 100 }; /* DEF_WEAK_MAX itself */
    const short edge_out[7] = { 81, 100, 100, 100, 100, 100, 100 };
    const short broken[7] = { 60, 60, 60, 100, 20, 20, 100 };     /* a plain enemy's two and a Mega Break on a third */
    const short darkvalue[7] = { 100, 100, 100, 100, 100, 100, 10 };
    const short strong[7] = { 300, 100, 100, 100, 100, 100, 100 };
    const short strong_down[7] = { 220, 100, 100, 100, 100, 100, 100 }; /* a resisted 300 after Resist Down: neutral */

    mask_case("all equal: none", equal, 0, 0);
    mask_case("one low value: that element", one, 0, 1 << 0);
    mask_case("Fire and Water+Ice: both families, three bits", two, 0, 0x07);
    mask_case("Water alone low: Water and Ice", water, 0, 0x06);
    mask_case("Machine alone low: Thunder and Machine", machine, 0, 0x30);
    mask_case("three weak families: all three", three, 0, 0x0F);
    mask_case("every family low: all six", all_low, 0, 0x3F);
    mask_case("at DEF_WEAK_MAX: weak", edge_in, 0, 1 << 0);
    mask_case("one above DEF_WEAK_MAX: not weak", edge_out, 0, 0);
    mask_case("a Break on a third family adds it, hides none", broken, 0, 0x37);
    mask_case("Dark's own value is ignored", darkvalue, 0, 0);
    mask_case("a strong resist is no weakness", strong, 0, 0);
    mask_case("a lowered strong resist stays above the line", strong_down, 0, 0);
    mask_case("Dark marked, all equal", equal, 1, 1 << 6);
    mask_case("Dark marked, one weakness: on top", one, 1, (1 << 0) | (1 << 6));
    mask_case("Dark marked, two families", two, 1, 0x47);
    check("family bits: a pair both ways, a single alone, Dark, outside 0..6 none",
          def_family_bits(1) == 0x06 && def_family_bits(2) == 0x06 && def_family_bits(4) == 0x30 &&
              def_family_bits(5) == 0x30 && def_family_bits(0) == 0x01 && def_family_bits(3) == 0x08 &&
              def_family_bits(6) == 0x40 && def_family_bits(7) == 0 && def_family_bits(-1) == 0);
    if (def_resisted(249) != 0 || def_resisted(250) != 1 || def_resisted(999) != 1 || def_resisted(-5) != 0) {
        failures++;
        printf("FAIL def_resisted\n");
    } else {
        printf("ok def_resisted\n");
    }
    chain_cases();
    multiplier_cases();
    status_cases();
    return failures ? 1 : 0;
}
