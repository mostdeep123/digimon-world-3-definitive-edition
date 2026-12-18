/* tests/port/definitive_itemloc.py's driver for port/game/definitive_itemloc.c, run on the game's real tables (the forge's
 * recipes, the replicas, the Rare Targets, the map graph) with the real ststatus_map_areas. Prints "ok name" / "FAIL
 * name" per case; exits 1 on a failure. */
#include <stdio.h>
#include <string.h>

#include "definitive.h"

unsigned char ststatus_map_areas[0xF0];

static int bad;
static void check(const char *name, int ok) {
    printf("%s %s\n", ok ? "ok" : "FAIL", name);
    bad |= !ok;
}

/* ststatus_map_areas is the disc's table (src/ststatus): read from the source by the python side into this file */
#include "itemloc_areas.inc"
#include "itemloc_shops.inc" /* gen_equipment.shop_towns(): the first town of each shop that opens in one */
void port_log(const char *fmt, ...) {
    (void)fmt;
}

int main(void) {
    int t, i, j, n, markets = 0, tabs;
    unsigned short maps[DEF_IL_MAX];

    memcpy(ststatus_map_areas, itemloc_areas, sizeof(itemloc_areas));
    tabs = def_il_tab_count();
    check("tabs: some towns and the market", tabs >= 2 && tabs <= DEF_IL_TABS_MAX);
    for (t = 0; t < tabs; t++) {
        markets += def_il_tab_market(t);
    }
    check("one Black Market tab, the last", markets == 1 && def_il_tab_market(tabs - 1));
    check("the market has no town", def_il_tab_town(tabs - 1) == 0);
    for (t = 0; t < tabs - 1; t++) {
        check("a town's tab has a town map", def_il_tab_town(t) >= 0x200 && def_il_tab_town(t) < 0x2F0);
        if (t > 0) {
            check("towns in story order", def_il_tab_town(t) > def_il_tab_town(t - 1));
        }
    }
    /* every rare a recipe asks is listed in its shop's tab, none twice, the weakest first */
    for (t = 0; t < tabs; t++) {
        n = def_il_entry_count(t);
        check("a tab lists something", n > 0);
        for (i = 0; i < n; i++) {
            int r = def_il_entry_rare(t, i);

            check("entry is a Rare Target", r >= 0 && r < def_hunt_target_count);
            check("entry needs at least one", def_il_entry_need(t, i) >= 1);
            for (j = 0; j < i; j++) {
                check("no entry twice", def_il_entry_rare(t, j) != r);
            }
            if (i > 0) {
                check("weakest target first", def_hunt_targets[def_il_entry_rare(t, i - 1)].level <= def_hunt_targets[r].level);
            }
        }
    }
    for (i = 0; i < def_recipe_count; i++) {
        const DefRecipe *r = &def_recipes[i];
        int found = 0;

        if (r->rare < 0 || r->rare_n == 0) {
            continue;
        }
        for (t = 0; t < tabs - 1 && !found; t++) {
            for (j = 0; j < def_il_entry_count(t); j++) {
                found |= def_il_entry_rare(t, j) == r->rare && def_il_entry_need(t, j) >= r->rare_n;
            }
        }
        if (!found) {
            printf("FAIL recipe %d (shop %d item %d rare %d) is in no tab\n", i, r->shop, r->item, r->rare);
            bad = 1;
        }
    }
    check("every recipe's rare is listed", !bad);
    /* the Black Market lists every replica's cores and the Hunter's Mark's */
    {
        int ok = 1, m = tabs - 1;

        for (i = 0; i < def_replica_count; i++) {
            for (j = 0; j < DEF_BM_REPLICA_RARES; j++) {
                int k, f = 0;

                for (k = 0; k < def_il_entry_count(m); k++) {
                    f |= def_il_entry_rare(m, k) == def_replicas[i].cores[j];
                }
                ok &= f;
            }
        }
        check("the market lists every replica's cores", ok);
        {
            int a = 0, b = 0, k;

            for (k = 0; k < def_il_entry_count(m); k++) {
                a |= def_il_entry_rare(m, k) == DEF_HUNT_MARK_CORE_A;
                b |= def_il_entry_rare(m, k) == DEF_HUNT_MARK_CORE_B;
            }
            check("the market lists the Hunter's Mark's cores", a && b);
        }
    }
    /* every listed rare can be found somewhere, never in a no-way-back map */
    for (t = 0; t < tabs; t++) {
        int ok = 1, ok2 = 1;

        for (i = 0; i < def_il_entry_count(t); i++) {
            n = def_il_places(def_il_entry_rare(t, i), maps, DEF_IL_MAX);
            ok &= n > 0;
            for (j = 0; j < n && j < DEF_IL_MAX; j++) {
                ok2 &= !(maps[j] >= 0x2D7 && maps[j] <= 0x2DF);
                ok2 &= ststatus_map_areas[maps[j] & 0xFF] == def_hunt_targets[def_il_entry_rare(t, i)].region;
            }
        }
        check("every listed rare has a place", ok);
        check("a place is in the region and not a story map", ok2);
    }
    {
        /* the one Rare Target of region 0xFF (the seabed and the underground): found by its region, not by its index */
        int b = -1, ok = 1;

        for (i = 0; i < def_hunt_target_count; i++) {
            if (def_hunt_targets[i].region == 0xFF) {
                b = i;
            }
        }
        n = b >= 0 ? def_il_places(b, maps, DEF_IL_MAX) : 0;
        for (j = 0; j < n; j++) {
            ok &= maps[j] >= 0x2E0 && maps[j] <= 0x2EE;
        }
        check("the 0xFF target is found only in the seabed and underground", n > 1 && ok);
        check("cap: the true count is returned", b >= 0 && def_il_places(b, maps, 2) == n);
    }
    for (i = 0; i < 32; i++) {
        if (il_shop_town_gen[i] != 0) {
            check("shop's town matches gen_equipment.shop_towns()", def_il_shop_town(i) == il_shop_town_gen[i]);
        }
    }
    check("shop out of range has no town", def_il_shop_town(-1) == 0 && def_il_shop_town(32) == 0);
    check("out of range: no places", def_il_places(-1, maps, 4) == 0 && def_il_places(9999, maps, 4) == 0);
    printf("definitive_itemloc: %s\n", bad ? "FAIL" : "pass");
    return bad ? 1 : 0;
}
