/* Definitive weaknesses: which elements an enemy is weak to and which it resists, from its resists as they stand
 * right now. Pure (no game headers): tests/port/definitive.py compiles it alone and checks it case by case. */
#include "definitive.h"

int def_family_bits(int e) {
    /* the families of definitive.c's family_elems: Fire, Water+Ice, Wind, Thunder+Machine, Dark */
    static const unsigned char bits[7] = { 0x01, 0x06, 0x06, 0x08, 0x30, 0x30, 0x40 };

    return e >= 0 && e < 7 ? bits[e] : 0;
}

int def_weakness_mask(const short resists[7], int dark_weak) {
    int mask = 0;
    int e;

    /* No median and no cap: the enemy table gives a family its weak value, and a Resist Down that brings a
     * neutral family under DEF_WEAK_MAX adds a weakness without hiding one the target already has. */
    for (e = 0; e < 6; e++) {
        if (resists[e] <= DEF_WEAK_MAX) {
            mask |= def_family_bits(e); /* either of a pair: both */
        }
    }
    if (dark_weak) {
        mask |= 1 << 6;
    }
    return mask;
}

int def_resisted(int resist) {
    return resist >= DEF_RESIST_MIN;
}

/* ---- Stagger, the chain of extra actions and the free swap, as a state machine on its own (the game feeds it
 * events: definitive.c). A weakness hit with an elemental technique opens the target; the next blow it takes, or its own
 * action, closes it. Each weakness family hit gives one extra action per window (Ice after Water gives none); the window starts again with every
 * normal action of the player (an extra one does not start it). While a target is open one swap is free per window. */
void def_chain_reset(DefChain *c) {
    int i;

    for (i = 0; i < 3; i++) {
        c->staggered[i] = 0;
    }
    c->window_used = c->swap_used = c->extra_pending = c->next_extra = c->cur_extra = c->relay = 0;
}

void def_chain_player_hit(DefChain *c, int target, int hit, int elem, int weak) {
    if (!hit || target < 0 || target > 2) {
        return;
    }
    c->staggered[target] = 0; /* it takes this blow (the bonus is the caller's); the weakness below opens it again */
    if (weak && elem >= 0 && elem < 7) {
        c->staggered[target] = 1;
        if (!(c->window_used & def_family_bits(elem))) {
            c->window_used |= def_family_bits(elem);
            c->extra_pending = 1;
        }
    }
}

void def_chain_enemy_acts(DefChain *c, int slot) {
    if (slot >= 0 && slot <= 2) {
        c->staggered[slot] = 0;
    }
}

void def_chain_party_turn(DefChain *c) {
    if (c->next_extra) {
        c->cur_extra = 1;
        c->next_extra = 0;
    } else {
        c->cur_extra = 0;
        c->window_used = 0;
        c->swap_used = 0;
    }
}

int def_chain_swap_free(const DefChain *c, int target) {
    return c->relay || (target >= 0 && target <= 2 && c->staggered[target] && !c->swap_used);
}

void def_chain_relay_set(DefChain *c) {
    c->relay = 1; /* Relay: the next swap is free, stagger or not */
}

void def_chain_swap_chosen(DefChain *c, int target) {
    if (c->relay) { /* the relay's swap does not use the window's own */
        c->relay = 0;
        c->extra_pending = 1;
        return;
    }
    if (def_chain_swap_free(c, target)) {
        c->swap_used = 1;
        c->extra_pending = 1;
    }
}

int def_chain_take_extra(DefChain *c) {
    if (!c->extra_pending) {
        return 0;
    }
    c->extra_pending = 0;
    c->next_extra = 1;
    return 1;
}

/* ---- The damage multiplier. Affinity is convex in the stat so the ceiling is only reached at 999 (555 must not be half the ceiling): ceiling * (stat / 999)^2. Fire and Wind count on their own resist, Water with Ice
 * and Thunder with Machine on the mean of the pair's squares (999+0 is still half the ceiling), Dark on its own. */
static int stat_cap(int v) {
    return v < 0 ? 0 : v > 999 ? 999 : v;
}

#define AFF_DEN (2LL * 999 * 999) /* the fine unit's denominator: a pair's mean of squares over 2 * 999^2 */

/* The affinity as a fine integer (ceiling * squares, thousandths of the multiplier times AFF_DEN): exact enough to rank
 * the families (Resist Down) at low stats, where def_affinity rounds to 0. The sum of two squares times the ceiling
 * passes 2^31, hence 64 bits. */
long long def_affinity_fine(int element, const short resists[7]) {
    long long a, b;

    switch (element) {
    case 0:
    case 3:
        a = stat_cap(resists[element]);
        return 2LL * DEF_AFF_SINGLE_MAX * a * a;
    case 1:
    case 2:
        a = stat_cap(resists[1]);
        b = stat_cap(resists[2]);
        return (long long)DEF_AFF_PAIR_MAX * (a * a + b * b);
    case 4:
    case 5:
        a = stat_cap(resists[4]);
        b = stat_cap(resists[5]);
        return (long long)DEF_AFF_PAIR_MAX * (a * a + b * b);
    case 6:
        a = stat_cap(resists[6]);
        return 2LL * DEF_AFF_DARK_MAX * a * a;
    }
    return 0;
}

int def_affinity(int element, const short resists[7]) {
    return (int)(def_affinity_fine(element, resists) / AFF_DEN);
}

int def_multiplier(int weak, int open, int resisted, int affinity) {
    int m = DEF_MULT_ONE;

    if (resisted) {
        return DEF_MULT_RESISTED;
    }
    if (weak) {
        m += DEF_MULT_WEAK + affinity;
    }
    if (open) {
        m += DEF_MULT_STAGGER + affinity;
    }
    return m;
}

int def_enemy_elem_mult(int enemy_lv, int player_stat_sum, int player_fire, int mp_cost, int power) {
    int ramp, ramp_den, lo, hi, cap, bonus, fire_cap;

    if (enemy_lv < DEF_ENEMY_ELEM_LV_START) {
        return DEF_MULT_ONE;
    }
    ramp_den = DEF_ENEMY_ELEM_LV_FULL - DEF_ENEMY_ELEM_LV_START + 1;
    ramp = enemy_lv >= DEF_ENEMY_ELEM_LV_FULL ? ramp_den : enemy_lv - DEF_ENEMY_ELEM_LV_START + 1;
    lo = enemy_lv * DEF_ENEMY_ELEM_STAT_LO;
    hi = enemy_lv * DEF_ENEMY_ELEM_STAT_HI;
    if (hi > DEF_ENEMY_ELEM_STAT_CAP) {
        hi = DEF_ENEMY_ELEM_STAT_CAP;
    }
    if (player_stat_sum >= hi || hi <= lo) {
        return DEF_MULT_ONE;
    }
    fire_cap = enemy_lv * DEF_ENEMY_ELEM_FIRE_PER_LV;
    if (fire_cap > DEF_ENEMY_ELEM_FIRE_CAP) {
        fire_cap = DEF_ENEMY_ELEM_FIRE_CAP;
    }
    if (player_fire >= fire_cap) {
        return DEF_MULT_ONE;
    }
    cap = (mp_cost >= DEF_ENEMY_ELEM_STRONG_MP || power >= DEF_ENEMY_ELEM_STRONG_POW)
              ? DEF_ENEMY_ELEM_STRONG_MAX
              : DEF_ENEMY_ELEM_MAX;
    bonus = cap - DEF_MULT_ONE;
    if (player_stat_sum > lo) {
        bonus = (int)((long long)bonus * (hi - player_stat_sum) / (hi - lo));
    }
    bonus = bonus * ramp / ramp_den;
    if (player_fire > 0 && fire_cap > 0) {
        bonus = (int)((long long)bonus * (fire_cap - player_fire) / fire_cap);
    }
    return DEF_MULT_ONE + bonus;
}

int def_enemy_elem_resist(int mult) {
    int r;

    if (mult <= DEF_MULT_ONE) {
        return DEF_PLAYER_REF_RESIST;
    }
    r = (4000 - mult) / 30;
    return r < 30 ? 30 : r > DEF_PLAYER_REF_RESIST ? DEF_PLAYER_REF_RESIST : r;
}

int def_status_chance_calc(int value, int atk_prec, int tgt_prec, int resist_sum, int boss, int staggered) {
    int chance = value + (atk_prec - tgt_prec) / 8 - resist_sum / 8;

    if (boss) {
        chance = chance * DEF_BOSS_STATUS_PCT / 100;
    }
    if (staggered) {
        chance = chance * 3 / 2 + DEF_STAGGER_STATUS_BONUS;
    }
    if (boss && chance > DEF_BOSS_STATUS_CAP) {
        chance = DEF_BOSS_STATUS_CAP;
    }
    return chance < 1 ? 1 : chance > 0x7F ? 0x7F : chance;
}

int def_party_miss_calc(int speed) {
    speed = speed < 1 ? 1 : speed > 999 ? 999 : speed;
    return DEF_PARTY_MISS_MAX_Q - (DEF_PARTY_MISS_MAX_Q - DEF_PARTY_MISS_MIN_Q) * (speed - 1) / 998;
}

int def_party_miss_strike_calc(int speed, int strike, int step_max, int step_min, int cap) {
    int miss = def_party_miss_calc(speed), steps = strike < 0 ? 0 : strike > cap ? cap : strike;

    speed = speed < 1 ? 1 : speed > 999 ? 999 : speed;
    miss += steps * (step_max - (step_max - step_min) * (speed - 1) / 998);
    return miss < 0 ? 0 : miss > 4095 ? 4095 : miss;
}

int def_poison_dot_calc(int base_power, int wind_affinity, int precision, int spirit) {
    int dot = base_power / 2 + wind_affinity / DEF_POISON_WIND_DIV + precision / DEF_POISON_PREC_DIV +
              spirit / DEF_POISON_SPIRIT_DIV;

    return dot < 1 ? 1 : dot;
}

int def_poison_cap(int amount, int max_hp) {
    int cap = max_hp / 4;

    if (amount > cap) {
        amount = cap;
    }
    return amount < 1 ? 1 : amount;
}

int def_revive_tier(int item, int *chance, int *hp_pct, int *rated) {
    switch (item) {
    case DEF_REVIVE_T1_ITEM:
        *chance = DEF_REVIVE_T1_CHANCE, *hp_pct = DEF_REVIVE_T1_HP_PCT, *rated = DEF_REVIVE_T1_RATED_HP;
        return 1;
    case DEF_REVIVE_T2_ITEM:
        *chance = DEF_REVIVE_T2_CHANCE, *hp_pct = DEF_REVIVE_T2_HP_PCT, *rated = DEF_REVIVE_T2_RATED_HP;
        return 1;
    case DEF_REVIVE_T3_ITEM:
        *chance = DEF_REVIVE_T3_CHANCE, *hp_pct = DEF_REVIVE_T3_HP_PCT, *rated = DEF_REVIVE_T3_RATED_HP;
        return 1;
    }
    return 0;
}

int def_revive_chance(int chance, int rated, int max_hp) {
    if (max_hp > rated && max_hp > 0) {
        chance = chance * rated / max_hp;
    }
    return chance < DEF_REVIVE_MIN_CHANCE ? DEF_REVIVE_MIN_CHANCE : chance;
}

/* The Life Plug's MP restored on a member with `max_mp`: a share of its maximum (the disc item healed half HP too). */
int def_life_plug_mp(int max_mp) {
    int mp;

    if (max_mp <= 0) {
        return 0;
    }
    mp = max_mp * DEF_LIFE_PLUG_MP_PCT / 100;
    return mp < 1 ? 1 : mp;
}

int def_revive_tech_chance(int mp_cost, int wisdom) {
    int chance;

    if (mp_cost < 0) {
        mp_cost = 0;
    }
    if (wisdom < 0) {
        wisdom = 0;
    }
    chance = mp_cost * DEF_REVIVE_TECH_MP_PCT / 100 + wisdom / DEF_REVIVE_TECH_WIS_DIV;
    if (chance < DEF_REVIVE_MIN_CHANCE) {
        return DEF_REVIVE_MIN_CHANCE;
    }
    if (chance > DEF_REVIVE_TECH_MAX_CHANCE) {
        return DEF_REVIVE_TECH_MAX_CHANCE;
    }
    return chance;
}
