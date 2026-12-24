/* Where each rare item the shops and the Black Market ask for is found (the Sepikmon's third page,
 * definitive_superhunt_screen.c).
 *
 * A tab per town whose shops' forge asks for rare items, then the Black Market's. A tab lists the rare items (Rare Target
 * cores: indices of def_hunt_targets) its recipes or its replicas take, the weakest target first, with how many one
 * recipe asks. Nothing is stored: it is read from the tables the forge and the market already use (def_recipes,
 * def_replicas, the Hunter's Mark), so a change to them shows here by itself. The one fact those tables lack is where a
 * shop stands: SHOP_TOWN is gen_equipment.shop_towns() (the talk that sets flag 0x7A00 + shop, in the stage's file) for
 * the 32 shops; towns of the same region (the Amaterasu City's streets) share one tab.
 *
 * Where a core is found: the maps of its target's region that have random encounters (def_map_wild), never the Magasta
 * and the Gunslinger's (0x2D7-0x2DF: no way back). Compiled alone by the host
 * tests (tests/port/definitive_itemloc.py). */
#include "definitive.h"

extern unsigned char ststatus_map_areas[];
extern void port_log(const char *fmt, ...);

#define IL_SHOPS 32
#define IL_FIRST_STORY_MAP 0x2D7
#define IL_LAST_STORY_MAP 0x2DF

/* shop -> the map of its town (tools/gen_equipment.py shop_towns) */
static const unsigned short SHOP_TOWN[IL_SHOPS] = {
    0x20D, 0x20D, 0x20D, 0x20E, 0x20E, 0x22F, 0x22F, 0x23E, 0x23E, 0x23E, 0x25B, 0x25D, 0x25D, 0x26F, 0x26F, 0x27C,
    0x27C, 0x27C, 0x27D, 0x27D, 0x29D, 0x29D, 0x2AB, 0x2AB, 0x2AB, 0x2C4, 0x2C6, 0x2C6, 0x2D6, 0x2D6, 0x20A, 0x223,
};

typedef struct IlTab {
    unsigned short town; /* the map of its first shop's town, 0: the Black Market */
    unsigned char region;
    int count;
    short rare[DEF_IL_MAX];
    unsigned char need[DEF_IL_MAX];
} IlTab;

static IlTab tabs[DEF_IL_TABS_MAX];
static int tab_count;
static int built;

static void tab_add(IlTab *t, int rare, int need) {
    int i;

    if (rare < 0 || rare >= def_hunt_target_count) {
        return;
    }
    for (i = 0; i < t->count; i++) {
        if (t->rare[i] == rare) {
            if (need > t->need[i]) {
                t->need[i] = (unsigned char)need;
            }
            return;
        }
    }
    if (t->count < DEF_IL_MAX) {
        t->rare[t->count] = (short)rare;
        t->need[t->count] = (unsigned char)need;
        t->count++;
    } else {
        port_log("itemloc: a tab is full (%d): rare item %d is not listed", DEF_IL_MAX, rare);
    }
}

/* The weakest target first (the level it fights at), ties by index: the order a player meets them in. */
static void tab_sort(IlTab *t) {
    int i, j;

    for (i = 1; i < t->count; i++) {
        short r = t->rare[i];
        unsigned char n = t->need[i];

        for (j = i - 1; j >= 0; j--) {
            const DefHuntTarget *a = &def_hunt_targets[t->rare[j]], *b = &def_hunt_targets[r];

            if (a->level < b->level || (a->level == b->level && t->rare[j] < r)) {
                break;
            }
            t->rare[j + 1] = t->rare[j];
            t->need[j + 1] = t->need[j];
        }
        t->rare[j + 1] = r;
        t->need[j + 1] = n;
    }
}

static IlTab *shop_tab(int shop) {
    int town, region, i;

    if (shop < 0 || shop >= IL_SHOPS) {
        return NULL;
    }
    town = SHOP_TOWN[shop];
    region = ststatus_map_areas[town & 0xFF];
    for (i = 0; i < tab_count; i++) {
        if (tabs[i].town != 0 && tabs[i].region == region) {
            if (town < tabs[i].town) {
                tabs[i].town = (unsigned short)town;
            }
            return &tabs[i];
        }
    }
    if (tab_count >= DEF_IL_TABS_MAX - 1) {
        port_log("itemloc: no tab left for shop %d (town 0x%X): its rare items are not listed", shop, town);
        return NULL; /* the last slot is the Black Market's */
    }
    tabs[tab_count].town = (unsigned short)town;
    tabs[tab_count].region = (unsigned char)region;
    return &tabs[tab_count++];
}

static void build(void) {
    int i, j;
    IlTab *m;

    if (built) {
        return;
    }
    built = 1;
    for (i = 0; i < def_recipe_count; i++) {
        const DefRecipe *r = &def_recipes[i];

        if (r->rare >= 0 && r->rare_n > 0) {
            IlTab *t = shop_tab(r->shop);

            if (t != NULL) {
                tab_add(t, r->rare, r->rare_n);
            }
        }
    }
    /* the towns in the order the story reaches them: their first map's number */
    for (i = 1; i < tab_count; i++) {
        IlTab keep = tabs[i];

        for (j = i - 1; j >= 0 && tabs[j].town > keep.town; j--) {
            tabs[j + 1] = tabs[j];
        }
        tabs[j + 1] = keep;
    }
    for (i = 0; i < tab_count; i++) {
        tab_sort(&tabs[i]);
    }
    /* the Black Market: a core of each of its replicas and the Hunter's Mark, one a purchase */
    m = &tabs[tab_count];
    m->town = 0;
    m->region = 0;
    m->count = 0;
    for (i = 0; i < def_replica_count; i++) {
        for (j = 0; j < DEF_BM_REPLICA_RARES; j++) {
            tab_add(m, def_replicas[i].cores[j], 1);
        }
    }
    tab_add(m, DEF_HUNT_MARK_CORE_A, 1);
    tab_add(m, DEF_HUNT_MARK_CORE_B, 1);
    tab_sort(m);
    tab_count++;
}

int def_il_shop_town(int shop) {
    return shop >= 0 && shop < IL_SHOPS ? SHOP_TOWN[shop] : 0;
}

int def_il_tab_count(void) {
    build();
    return tab_count;
}

int def_il_tab_market(int tab) {
    build();
    return tab == tab_count - 1;
}

int def_il_tab_town(int tab) {
    build();
    return tab >= 0 && tab < tab_count ? tabs[tab].town : 0;
}

int def_il_entry_count(int tab) {
    build();
    return tab >= 0 && tab < tab_count ? tabs[tab].count : 0;
}

int def_il_entry_rare(int tab, int i) {
    build();
    return tab >= 0 && tab < tab_count && i >= 0 && i < tabs[tab].count ? tabs[tab].rare[i] : -1;
}

int def_il_entry_need(int tab, int i) {
    build();
    return tab >= 0 && tab < tab_count && i >= 0 && i < tabs[tab].count ? tabs[tab].need[i] : 0;
}

int def_il_places(int rare, unsigned short *maps, int cap) {
    int region, i, n = 0;

    if (rare < 0 || rare >= def_hunt_target_count) {
        return 0;
    }
    region = def_hunt_targets[rare].region;
    for (i = 0; i < def_map_node_count; i++) {
        int m = def_map_nodes[i];

        if (!def_map_wild[i] || m < 0x200 || m >= 0x2F0 || (m >= IL_FIRST_STORY_MAP && m <= IL_LAST_STORY_MAP)) {
            continue;
        }
        if (ststatus_map_areas[m & 0xFF] != region) {
            continue;
        }
        if (n < cap) {
            maps[n] = (unsigned short)m;
        }
        n++;
    }
    return n;
}
