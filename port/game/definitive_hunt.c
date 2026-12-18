/* The regional hunt chain, the Rare Target and the Hunt's materials.
 *
 * A won random encounter adds one to the chain of the region the player is in (a world map area plus the server bit,
 * ststatus_map_areas's byte); entering another region, the Guardromon teleport and fighting a Rare Target reset it. The
 * card record keeps the chain with its region (definitive_bestiary.c, REC_EXTRA + 8 and + 9), so a save resumes it.
 *
 * Past DEF_HUNT_CHAIN_MIN wins, each random encounter of a region that has a Rare Target (def_hunt_targets,
 * definitive_hunt_targets.c) may be swapped for it: one enemy of an existing battle, alone, fought on the encounter's
 * own stage and music at the region's level (its HP times DEF_HUNT_RARE_HP_MULT), and the party can always flee from it
 * (but in an active Super Rare hunt's territory, where it also comes sooner: def_hunt_chance_in, def_hunt_flee). The Overlevel Rush never
 * offers to skip it: fieldstg_encounter_start asks here before the Rush.
 *
 * The materials. Common: the DEF_HUNT_MATERIALS Hunt Materials, one per band
 * of species (def_hunt_commons, generated: the weakest species give the first); each enemy of a won random encounter, or
 * of one the Rush took, leaves its species' one with a DEF_HUNT_COMMON_PCT chance. Rare: one per region with a Rare
 * Target (index i of def_hunt_targets is region i's), "<lead species> Core <numeral>", the numeral (the table's variant)
 * being the region's rank among those whose target has the same lead species; in battle the Rare Target shows that
 * numeral after its name ("Datamon IV"), so it does not read as the same Digimon at a higher level. Both are counted in
 * the card records at the battle's end (commons in the first, rares in the second: definitive_bestiary.c) and listed on
 * its results screen after the item. A Rare Target also pays DEF_HUNT_XP_MULT times the XP of the encounter it replaced
 * and drops DEF_HUNT_PACKS rare Booster when the battle left no item.
 *
 * Off in a replay script (def_on): no state changes and no pad_random draw, so the scripts' battles are the emulator's. */
#include <string.h>

#include "common.h"
#include "pad.h"
#include "records.h"
#include "fieldstg.h"

#include "psxstack/savestate.h"

#include "definitive.h"

extern unsigned char ststatus_map_areas[];
extern int def_on(void); /* port.h declares it under PC_PORT only; the host test builds without it */
extern int def_super_reward(int amount);    /* the same (definitive_super.c) */
extern int def_super_materials(int amount); /* 3x Hunt Materials (definitive_super.c) */
extern void port_log(const char *fmt, ...);
extern const unsigned char def_str_HuntGotPrefix[], def_str_HuntGotSuffix[], def_str_HuntRarePrefix[], def_str_HuntRareWord[],
    def_str_HuntSpace[], def_str_HuntHeld[];

static struct {
    signed char from_encounter; /* the battle being set up came from a random encounter */
    signed char rare;           /* and it is the Rare Target */
    signed char hard;           /* in the territory of an active Super Rare hunt: escaping it may fail */
    short level;                /* the Rare Target's level */
    short base;                 /* the encounter's own battle, the one it replaced (the reward's XP) */
    short target;               /* the Rare Target's index in def_hunt_targets: its rare item */
} hunt;

/* A Rare Target won, until its results screen ends. */
static struct {
    signed char pending; /* a results screen has its XP and Booster to give */
    short base;          /* the battle whose XP it pays DEF_HUNT_XP_MULT times */
    short level;         /* the target's level: the Booster's */
    short pack;          /* the rare Booster the screen gave (def_hunt_take_pack), 0 before */
} reward;

/* The results screen's material lines: composed at the battle's end, when the species' names are loaded. */
static struct {
    unsigned char text[DEF_HUNT_LINES][DEF_HUNT_LINE_SIZE];
    signed char count, shown;
} lines;

static const DefHuntTarget *target_of(int region) {
    int i;

    for (i = 0; i < def_hunt_target_count; i++) {
        if (def_hunt_targets[i].region == region) {
            return &def_hunt_targets[i];
        }
    }
    return NULL;
}

/* A target's species: its battle's enemy in its slot, the one that fights; its rare item and numeral go with it. */
static int lead_of(int t) {
    return fieldstg_battles[def_hunt_targets[t].battle].enemies[def_hunt_targets[t].slot]->digimon;
}

/* " <numeral>" after a name, when the target's species is several regions' (variant 0: it is no other's). */
static void put_numeral(unsigned char *buf, int *p, int size, int t) {
    if (def_hunt_targets[t].variant != 0) {
        def_glyph_put(buf, p, size, def_str_HuntSpace);
        def_glyph_roman(buf, p, size, def_hunt_targets[t].variant);
    }
}

int def_hunt_target_lead(int t) {
    return t >= 0 && t < def_hunt_target_count ? lead_of(t) : 0;
}

/* "<lead species> Core <numeral>", rare item `t`'s name. */
static void put_rare_name(unsigned char *buf, int *p, int size, int t) {
    const unsigned char *name = def_species_name(lead_of(t));

    if (name != NULL) {
        def_glyph_put(buf, p, size, name);
        def_glyph_put(buf, p, size, def_str_HuntSpace);
    }
    def_glyph_put(buf, p, size, def_str_HuntRareWord);
    put_numeral(buf, p, size, t);
}

void def_hunt_rare_name(unsigned char *buf, int *p, int size, int t) {
    if (t >= 0 && t < def_hunt_target_count) {
        put_rare_name(buf, p, size, t);
    }
}

void def_hunt_target_name(unsigned char *buf, int *p, int size, int t) {
    const unsigned char *name;

    if (t < 0 || t >= def_hunt_target_count) {
        return;
    }
    name = def_species_name(lead_of(t));
    def_glyph_put(buf, p, size, name != NULL ? name : def_str_HuntRareWord);
    put_numeral(buf, p, size, t);
}

/* A new results line, or NULL when the screen's lines are full. */
static unsigned char *line_new(void) {
    if (lines.count >= DEF_HUNT_LINES) {
        return NULL;
    }
    lines.text[lines.count][0] = 0;
    return lines.text[lines.count++];
}

/* ---- The chain and the Rare Target. */
/* In %: none up to DEF_HUNT_CHAIN_MIN wins, then even steps to certain at DEF_HUNT_CHAIN_SURE. 100 always hits: the
 * draw is (x % 100) < chance. */
static int chance_of(int chain, int min, int sure) {
    if (chain <= min) {
        return 0;
    }
    if (chain >= sure) {
        return 100;
    }
    return 100 * (chain - min) / (sure - min);
}

int def_hunt_chance(int chain) {
    return chance_of(chain, DEF_HUNT_CHAIN_MIN, DEF_HUNT_CHAIN_SURE);
}

/* In an active Super Rare hunt's territory the Rare Target comes sooner, so it gets in the hunter's way ("like Monster Hunter, you want the prey and find something on the way"); it also makes farming them
 * there quicker. */
int def_hunt_chance_in(int chain, int region) {
    return def_super_in_region(region) ? chance_of(chain, DEF_SUPER_RARE_CHAIN_MIN, DEF_SUPER_RARE_CHAIN_SURE)
                                       : def_hunt_chance(chain);
}

void def_hunt_map(int map) {
    int region, chain;

    if (!def_on()) {
        return;
    }
    def_record_hunt(&region, &chain);
    if (ststatus_map_areas[map & 0xFF] != region) {
        if (chain != 0) {
            port_log("hunt: region 0x%X -> 0x%X, chain %d reset", region, ststatus_map_areas[map & 0xFF], chain);
        }
        def_record_set_hunt(ststatus_map_areas[map & 0xFF], 0);
    }
}

void def_hunt_chain_reset(void) {
    int region, chain;

    if (!def_on()) {
        return;
    }
    def_record_hunt(&region, &chain);
    def_record_set_hunt(region, 0);
}

int def_hunt_encounter(int battle) {
    const DefHuntTarget *t;
    int region, chain, chance;

    hunt.from_encounter = 0;
    hunt.rare = 0;
    hunt.hard = 0;
    if (!def_on()) {
        return battle;
    }
    hunt.from_encounter = 1;
    def_record_hunt(&region, &chain);
    t = target_of(region);
    chance = def_hunt_chance_in(chain, region);
    if (t == NULL || chance == 0) {
        return battle;
    }
    /* The draw only happens once the feature can act, so a region without a target keeps the encounters' sequence. */
    if ((pad_random.next() & 0x7FFF) % 100 >= chance) {
        return battle;
    }
    hunt.rare = 1;
    hunt.hard = (signed char)def_super_in_region(region);
    hunt.level = t->level;
    hunt.base = (short)battle;
    hunt.target = (short)(t - def_hunt_targets);
    port_log("hunt: chain %d in region 0x%X: the Rare Target (battle %d, level %d)", chain, region, t->battle, t->level);
    return t->battle;
}

void def_hunt_scale(void) {
    RecordsEnemy e;
    long hp;
    int i;

    if (!hunt.rare || hunt.target < 0 || hunt.target >= def_hunt_target_count) {
        return;
    }
    /* One Digimon: the target's slot alone, in the first. */
    e = records_state.enemies[def_hunt_targets[hunt.target].slot];
    for (i = 0; i < 3; i++) {
        memset(&records_state.enemies[i], 0, sizeof(records_state.enemies[i]));
    }
    if (e.digimon == 0 || e.level <= 0) {
        return;
    }
    /* The HP follows the level, up or down (a strong Digimon is lowered in a weak place), times
     * DEF_HUNT_RARE_HP_MULT; the stats follow the level by themselves (stat_scale is left as it is). */
    hp = (long)e.hp * hunt.level / e.level * DEF_HUNT_RARE_HP_MULT;
    e.hp = (short)(hp > DEF_HUNT_HP_MAX ? DEF_HUNT_HP_MAX : hp < 1 ? 1 : hp);
    e.level = hunt.level;
    records_state.enemies[0] = e;
}

int def_hunt_active(void) {
    return hunt.rare != 0;
}

/* The region of the Rare Target being fought (the enemy personas' RARE), -1 none. */
int def_hunt_region_fighting(void) {
    if (!hunt.rare || hunt.target < 0 || hunt.target >= def_hunt_target_count) {
        return -1;
    }
    return def_hunt_targets[hunt.target].region;
}

int def_hunt_flee(void) {
    if (def_super_tutorial_battle()) {
        return 0; /* tutorial Ogremon: the player cannot flee, though Ogremon itself can */
    }
    if (def_super_battle_ready()) {
        return 1;
    }
    if (!hunt.rare) {
        return -1;
    }
    if (!hunt.hard) {
        return 1;
    }
    return (pad_random.next() & 0x7FFF) % 100 < DEF_SUPER_RARE_FLEE_PCT;
}

const unsigned char *def_hunt_foe_name(int species, int slot) {
    static unsigned char buf[2][DEF_HUNT_LINE_SIZE];
    const unsigned char *name;
    int p = 0;

    if (!hunt.rare || hunt.target < 0 || hunt.target >= def_hunt_target_count ||
        (name = def_species_name(species)) == NULL) {
        return NULL;
    }
    slot = slot != 0;
    def_glyph_put(buf[slot], &p, DEF_HUNT_LINE_SIZE, name);
    put_numeral(buf[slot], &p, DEF_HUNT_LINE_SIZE, hunt.target);
    return buf[slot];
}

/* ---- The materials. */

/* A won (or Rush-taken) random encounter: each enemy leaves its species' common material at DEF_HUNT_COMMON_PCT, one
 * line per material ("Hunt material: Bit Shard x2"). A draw per enemy, whatever its species. */
static void common_drops(void) {
    int tally[DEF_HUNT_MATERIALS];
    unsigned char *line;
    int i, m, p;

    for (m = 0; m < DEF_HUNT_MATERIALS; m++) {
        tally[m] = 0;
    }
    for (i = 0; i < 3; i++) {
        int species = records_state.enemies[i].digimon;

        if (species == 0 || (pad_random.next() & 0x7FFF) % 100 >= DEF_HUNT_COMMON_PCT) {
            continue;
        }
        m = def_hunt_common_of(def_bestiary_index(species));
        if (m >= 0) {
            tally[m] += def_super_materials(1); /* Super Hard: 3x materials */
        }
    }
    for (m = 0; m < DEF_HUNT_MATERIALS; m++) {
        if (tally[m] == 0) {
            continue;
        }
        def_record_material_add(m, tally[m]);
        port_log("hunt: material %d x%d (now %d)", m, tally[m], def_record_material(m));
        if ((line = line_new()) != NULL) {
            p = 0;
            def_glyph_put(line, &p, DEF_HUNT_LINE_SIZE, def_str_HuntGotPrefix);
            def_glyph_put(line, &p, DEF_HUNT_LINE_SIZE, def_hunt_material_name(m));
            def_glyph_put(line, &p, DEF_HUNT_LINE_SIZE, def_str_HuntSpace);
            def_glyph_put(line, &p, DEF_HUNT_LINE_SIZE, def_str_HuntHeld);
            def_glyph_count(line, &p, DEF_HUNT_LINE_SIZE, tally[m]);
            def_glyph_put(line, &p, DEF_HUNT_LINE_SIZE, def_str_HuntGotSuffix);
        }
    }
}

/* A Rare Target won: its region's rare item, counted at once (a save right after keeps it), and its line. */
static void rare_won(int t) {
    unsigned char *line;
    int p = 0;

    if (t < 0 || t >= def_hunt_target_count) {
        return;
    }
    def_record_rare_add(t, def_super_reward(def_hunt_mark_mult(1))); /* Hunter's Mark / Demon Bell: 2x */
    port_log("hunt: rare %d (now %d)", t, def_record_rare(t));
    if ((line = line_new()) != NULL) {
        def_glyph_put(line, &p, DEF_HUNT_LINE_SIZE, def_str_HuntRarePrefix);
        put_rare_name(line, &p, DEF_HUNT_LINE_SIZE, t);
        def_glyph_put(line, &p, DEF_HUNT_LINE_SIZE, def_str_HuntGotSuffix);
    }
}

static int advance_chain(int chain) {
    chain += def_super_reward(1);
    return chain > DEF_HUNT_CHAIN_CAP ? DEF_HUNT_CHAIN_CAP : chain;
}

void def_hunt_skipped(void) {
    int region, chain;

    if (hunt.from_encounter && !hunt.rare && def_on()) {
        def_record_hunt(&region, &chain);
        chain = advance_chain(chain);
        def_record_set_hunt(region, chain);
        common_drops(); /* the Rush won it for the party: counts for the hunt chain and drops materials */
    }
    hunt.from_encounter = 0;
    hunt.rare = 0;
}

void def_hunt_battle_end(int result) {
    int region, chain;

    if (hunt.from_encounter && def_on()) {
        def_record_hunt(&region, &chain);
        if (hunt.rare) {
            port_log("hunt: Rare Target %s, chain %d reset", result == 1 ? "won" : "left", chain);
            chain = 0;
            if (result == 1) {
                reward.pending = 1;
                reward.base = hunt.base;
                reward.level = hunt.level;
                reward.pack = 0;
                rare_won(hunt.target);
            }
        } else if (result == 1) {
            chain = advance_chain(chain);
            common_drops();
        }
        def_record_set_hunt(region, chain);
    }
    hunt.from_encounter = 0;
    hunt.rare = 0;
}

const unsigned char *def_hunt_material_name(int material) {
    extern const unsigned char def_str_HuntMat0[], def_str_HuntMat1[], def_str_HuntMat2[], def_str_HuntMat3[],
        def_str_HuntMat4[], def_str_HuntMat5[], def_str_HuntMat6[], def_str_HuntMat7[], def_str_HuntMat8[],
        def_str_HuntMat9[], def_str_HuntMat10[], def_str_HuntMat11[], def_str_HuntMat12[], def_str_HuntMat13[],
        def_str_HuntMat14[], def_str_HuntMat15[];
    static const unsigned char *const names[DEF_HUNT_MATERIALS] = {
        def_str_HuntMat0,  def_str_HuntMat1,  def_str_HuntMat2,  def_str_HuntMat3,  def_str_HuntMat4,  def_str_HuntMat5,
        def_str_HuntMat6,  def_str_HuntMat7,  def_str_HuntMat8,  def_str_HuntMat9,  def_str_HuntMat10, def_str_HuntMat11,
        def_str_HuntMat12, def_str_HuntMat13, def_str_HuntMat14, def_str_HuntMat15,
    };

    return names[material < 0 ? 0 : material >= DEF_HUNT_MATERIALS ? DEF_HUNT_MATERIALS - 1 : material];
}

int def_hunt_common_of(int index) {
    return index >= 0 && index < DEF_BESTIARY_SPECIES && def_hunt_commons[index] < DEF_HUNT_MATERIALS ? def_hunt_commons[index]
                                                                                                       : -1;
}

void def_hunt_species_rares(int species, int *seen, int *total) {
    int i;

    *seen = *total = 0;
    for (i = 0; i < def_hunt_target_count && species != 0; i++) {
        if (lead_of(i) == species) {
            (*total)++;
            *seen += def_record_rare_seen(i) != 0;
        }
    }
}

int def_hunt_reward_battle(void) {
    return reward.pending ? reward.base : -1;
}

int def_hunt_reward_pack(void) {
    int tier;

    if (!reward.pending) {
        return 0;
    }
    tier = reward.level < 25 ? 0 : 1 + (reward.level - 25) / DEF_HUNT_PACK_LEVELS;
    return DEF_HUNT_PACK_FIRST + (tier > 4 ? 4 : tier);
}

int def_hunt_take_pack(void) {
    reward.pack = (short)def_hunt_reward_pack();
    return reward.pack;
}

int def_hunt_pack_count(int item) {
    return reward.pending && reward.pack != 0 && item == reward.pack ? DEF_HUNT_PACKS : 0;
}

int def_hunt_material_pending(void) {
    return lines.shown < lines.count;
}

const unsigned char *def_hunt_material_text(void) {
    static const unsigned char none[1] = { 0 };

    return lines.shown < lines.count ? lines.text[lines.shown++] : none;
}

void def_hunt_reward_done(void) {
    reward.pending = 0;
    reward.pack = 0;
    lines.count = lines.shown = 0;
}

/* Between the swap and the battle's end a save state may be taken (the MCP tests do): it carries whether this is a Rare
 * Target, so a loaded battle still lets the party flee, and the reward and lines a results screen has not shown yet. */
void def_hunt_savestate(struct PortState *s) {
    PORT_STATE_VAR(s, hunt);
    PORT_STATE_VAR(s, reward);
    PORT_STATE_VAR(s, lines);
}
