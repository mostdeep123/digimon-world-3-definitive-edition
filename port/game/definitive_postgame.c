/* Post-game (progress == 0x2D) fixes adapted from Feerdus95/dw3-native-port (commit 922ccc3, v1.6.0):
 * - Normal stages without an extra-chapter copy in fieldstg_stages_2d evaluate story conditions at 0x2B while keeping
 *   gamestate_data.progress == 0x2D (save-compatible with the original game).
 * - Underground/underwater stages (0x2E0..0x2EE) fall back to their normal stage when entered from a normal stage or
 *   through a (route, room) pair the extra-chapter copy does not define, avoiding exit loops and OOB battle reads.
 * - Non-extra Amaterasu stages whose setup switches to crisis music (0x1F) when progress != 0x26 get their normal
 *   music and sound bank restored.
 * - fieldstg_find_battle_lists is bounded to each underground stage's actual battle-list length. */
#include "common.h"

#include "fieldstg.h"
#include "gamestate.h"
#include "psxstack/savestate.h"

#include "definitive.h"

extern int def_on(void);
extern int dw3_velvet_in_room(void);
extern const unsigned char def_str_GrSouthA[], def_str_GrSouthB[];

static const u16 pg_underground_places[15][7] = {
    { 0x0, 0x0, 0x2, 0x2, 0x0, 0x2, 0x0 },
    { 0x0, 0x2, 0x0, 0x0, 0x0, 0x0, 0x0 },
    { 0x0, 0x0, 0x2, 0x0, 0x0, 0x0, 0x0 },
    { 0x0, 0x2, 0x0, 0x0, 0x2, 0x0, 0x0 },
    { 0x0, 0x0, 0x1E, 0x2, 0x2, 0xE, 0x0 },
    { 0x0, 0x0, 0x0, 0x2, 0x0, 0x0, 0x0 },
    { 0x0, 0x0, 0xE, 0x2, 0x2, 0x2, 0x0 },
    { 0x0, 0x0, 0x0, 0x2, 0x2, 0x2, 0x0 },
    { 0x0, 0x6, 0x0, 0x2, 0x2, 0x2, 0x0 },
    { 0x0, 0x0, 0x2, 0x2, 0x2, 0x0, 0x2 },
    { 0x0, 0xE, 0x7E, 0x2, 0x2, 0xE, 0x2 },
    { 0x0, 0x7E, 0x0, 0x0, 0x0, 0xE, 0x2 },
    { 0x0, 0x1FE, 0x6, 0x1FE, 0xFE, 0x3E, 0x1E },
    { 0x0, 0x3E, 0x1E, 0xE, 0xE, 0x7E, 0x1FE },
    { 0x0, 0x1E, 0x3FE, 0x3E, 0xE, 0x3E, 0x3FE },
};

static const u8 pg_battle_counts_normal[15] = {
    8, 2, 12, 10, 8, 4, 8, 4, 28, 15, 17, 22, 22, 21, 23,
};

static const u8 pg_battle_counts_extra[15] = {
    3, 1, 1, 2, 4, 1, 4, 3, 4, 4, 6, 3, 6, 6, 6,
};

static const struct {
    u16 map;
    u8 music;
} pg_music[] = {
    { 0x274, 0x04 }, { 0x283, 0x05 }, { 0x286, 0x05 }, { 0x287, 0x05 }, { 0x2A0, 0x0E }, { 0x2AB, 0x12 },
    { 0x2AD, 0x12 }, { 0x2B1, 0x14 }, { 0x2B4, 0x14 }, { 0x2B5, 0x14 }, { 0x2C6, 0x17 }, { 0x2C7, 0x17 },
    { 0x2D6, 0x1A },
};

static s32 pg_picked_map = -1;
static s32 pg_picked_extra;

static int is_extra_map(int map) {
    return (map >= 624 && map <= 642 && map != 628) || (map >= 650 && map <= 671) || (map >= 736 && map <= 750);
}

void def_postgame_reset(void) {
    pg_picked_map = -1;
    pg_picked_extra = 0;
}

int def_postgame_pick_extra(int map) {
    int extra;

    if (!def_on() || gamestate_data.progress != 0x2D || dw3_velvet_in_room()) {
        pg_picked_map = map;
        pg_picked_extra = 0;
        return 0;
    }
    extra = is_extra_map(map);
    if (extra && map >= 736) {
        extra = (pg_picked_map == -1 || pg_picked_extra) && gamestate_data.route < 7 && gamestate_data.room < 16 &&
                ((pg_underground_places[map - 736][gamestate_data.route] >> gamestate_data.room) & 1) != 0;
    }
    pg_picked_map = map;
    pg_picked_extra = extra;
    return extra;
}

int def_postgame_extra_now(int map) {
    if (!def_on() || gamestate_data.progress != 0x2D || dw3_velvet_in_room() || !is_extra_map(map)) {
        return 0;
    }
    return map < 736 || (map == pg_picked_map && pg_picked_extra);
}

int def_postgame_story_progress(void) {
    s32 map;

    if (!def_on() || gamestate_data.progress != 0x2D) {
        return gamestate_data.progress;
    }
    map = gamestate_data.map >= 0x200 && gamestate_data.map < 0x300 ? gamestate_data.map : gamestate_data.field_map;
    if ((map >= 727 && map <= 735) || def_postgame_extra_now(map)) {
        return gamestate_data.progress;
    }
    return 0x2B;
}

void def_postgame_fix_music(void) {
    s32 map;
    u32 i;

    if (!def_on() || gamestate_data.progress != 0x2D || fieldstg_stage.music != 0x1F) {
        return;
    }
    map = gamestate_data.funcs.get_map();
    if (def_postgame_extra_now(map)) {
        return;
    }
    for (i = 0; i < sizeof(pg_music) / sizeof(pg_music[0]); i++) {
        if (pg_music[i].map == map) {
            fieldstg_stage.music = pg_music[i].music;
            fieldstg_stage.sound = 0x60000000 | ((s32)pg_music[i].music << 18);
            return;
        }
    }
}

int def_postgame_battle_lists_count(void) {
    s32 map = gamestate_data.funcs.get_map();

    if (map >= 0x2E0 && map <= 0x2EE) {
        int extra = def_on() ? (map == pg_picked_map && pg_picked_extra)
                             : (gamestate_data.progress == 0x2D && !dw3_velvet_in_room());

        return extra ? pg_battle_counts_extra[map - 0x2E0] : pg_battle_counts_normal[map - 0x2E0];
    }
    return 30;
}

void def_postgame_savestate(struct PortState *s) {
    PORT_STATE_VAR(s, pg_picked_map);
    PORT_STATE_VAR(s, pg_picked_extra);
}

/* The two South Badlands Guardromon (WSTAG550 map 0x247, WSTAG551 map 0x2B1): leftover debug actors that only show
 * at progress 0x2B (and so in the post-game, where normal maps read as 0x2B). Their talk message (TALK06 360 /
 * TALK07 719) is shared with every inn's Guardromon, so the text is chosen here by map; their talk action starts an
 * indexed event their stages do not define, which is why no save screen opens. The lines explain the bug. */
const unsigned char *def_postgame_text(int file, int index) {
    s32 map;

    if (!def_on()) {
        return NULL;
    }
    map = gamestate_data.funcs.get_map();
    if (map == 0x247 && file == 0xEF && index == 360) {
        return def_str_GrSouthA;
    }
    if (map == 0x2B1 && file == 0xF6 && index == 719) {
        return def_str_GrSouthB;
    }
    return NULL;
}
