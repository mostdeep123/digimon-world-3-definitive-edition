#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "fieldstg.h"
#include "gamestate.h"
#include "psxstack/savestate.h"
#include "definitive.h"

GamestateData gamestate_data;
FieldstgStageState fieldstg_stage;

static int stub_def_on = 1;
static int stub_velvet = 0;

int def_on(void) {
    return stub_def_on;
}

int dw3_velvet_in_room(void) {
    return stub_velvet;
}

static s32 stub_get_map(void) {
    return gamestate_data.map;
}

static int state_calls;
static size_t state_bytes_total;

void port_state_bytes(PortState *s, const char *tag, void *data, size_t size) {
    (void)s;
    (void)tag;
    (void)data;
    state_calls++;
    state_bytes_total += size;
}

static int failed;

static void check(int cond, const char *name) {
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", name);
        failed++;
    }
}

int main(void) {
    memset(&gamestate_data, 0, sizeof(gamestate_data));
    memset(&fieldstg_stage, 0, sizeof(fieldstg_stage));
    gamestate_data.funcs.get_map = stub_get_map;

    /* Normal story progress untouched before 0x2D */
    gamestate_data.progress = 0x26;
    gamestate_data.map = 0x22E;
    check(def_postgame_story_progress() == 0x26, "pre-postgame keeps progress");
    check(def_postgame_pick_extra(0x270) == 0, "pre-postgame never picks extra");

    /* Post-game (0x2D): normal maps see 0x2B, extra & real-world/satellite keep 0x2D */
    gamestate_data.progress = 0x2D;
    gamestate_data.map = 0x22E; /* Seiryu City */
    check(def_postgame_pick_extra(0x22E) == 0, "Seiryu is normal stage");
    check(def_postgame_story_progress() == 0x2B, "Seiryu sees 0x2B in postgame");

    gamestate_data.map = 0x25E; /* Byakko */
    check(def_postgame_story_progress() == 0x2B, "Byakko sees 0x2B in postgame");

    gamestate_data.map = 0x270; /* Amaterasu City (in fieldstg_stages_2d) */
    check(def_postgame_pick_extra(0x270) == 1, "Amaterasu City picks extra");
    check(def_postgame_story_progress() == 0x2D, "Amaterasu City keeps 0x2D");

    gamestate_data.map = 0x274; /* 628: excluded from fieldstg_stages_2d */
    check(def_postgame_pick_extra(0x274) == 0, "0x274 is not extra");
    check(def_postgame_story_progress() == 0x2B, "0x274 sees 0x2B");

    gamestate_data.map = 0x2DF; /* Gunslinger / Satellite (727..735) */
    check(def_postgame_story_progress() == 0x2D, "Satellite keeps 0x2D");
    gamestate_data.map = 0x2D7; /* Real world */
    check(def_postgame_story_progress() == 0x2D, "Real world keeps 0x2D");

    /* Non-field mode falls back to field_map */
    gamestate_data.map = 0x600;
    gamestate_data.field_map = 0x22E;
    check(def_postgame_story_progress() == 0x2B, "non-field mode uses field_map");

    /* Velvet Room forces normal stage */
    stub_velvet = 1;
    gamestate_data.map = 0x270;
    check(def_postgame_pick_extra(0x270) == 0, "Velvet Room forces normal stage");
    check(def_postgame_extra_now(0x270) == 0, "Velvet Room extra_now is 0");
    stub_velvet = 0;

    /* Underground fallback: entering 0x2E0 from normal map (0x22E) falls back to normal */
    def_postgame_reset();
    gamestate_data.map = 0x22E;
    check(def_postgame_pick_extra(0x22E) == 0, "enter normal map first");
    gamestate_data.map = 0x2E0;
    gamestate_data.route = 2;
    gamestate_data.room = 1; /* bit 1 of 0x2 -> valid in 2d, but came from normal map */
    check(def_postgame_pick_extra(0x2E0) == 0, "underground from normal map uses normal stage");
    check(def_postgame_story_progress() == 0x2B, "normal underground sees 0x2B");
    check(def_postgame_battle_lists_count() == 8, "0x2E0 normal battle list count is 8");

    /* Underground from extra map with valid (route, room) uses extra stage */
    gamestate_data.map = 0x270;
    check(def_postgame_pick_extra(0x270) == 1, "enter extra map");
    gamestate_data.map = 0x2E0;
    gamestate_data.route = 2;
    gamestate_data.room = 1;
    check(def_postgame_pick_extra(0x2E0) == 1, "underground from extra map with valid route/room uses extra");
    check(def_postgame_story_progress() == 0x2D, "extra underground keeps 0x2D");
    check(def_postgame_battle_lists_count() == 3, "0x2E0 extra battle list count is 3");

    /* Underground from extra map with unknown (route, room) falls back to normal */
    gamestate_data.route = 1;
    gamestate_data.room = 1; /* 0x2E0 row[1] == 0 */
    check(def_postgame_pick_extra(0x2E0) == 0, "underground with unknown route/room falls back to normal");
    check(def_postgame_battle_lists_count() == 8, "fallback underground uses normal battle count");

    /* Out-of-range route/room never UB */
    gamestate_data.map = 0x270;
    def_postgame_pick_extra(0x270);
    gamestate_data.map = 0x2E0;
    gamestate_data.route = 20;
    gamestate_data.room = 20;
    check(def_postgame_pick_extra(0x2E0) == 0, "OOB route/room falls back safely");

    /* Crisis music fix on non-extra Amaterasu maps */
    gamestate_data.map = 0x2AB; /* Amaterasu Suzaku */
    def_postgame_pick_extra(0x2AB);
    fieldstg_stage.music = 0x1F;
    fieldstg_stage.sound = 0x607C0000;
    def_postgame_fix_music();
    check(fieldstg_stage.music == 0x12, "0x2AB crisis music restored to 0x12");
    check(fieldstg_stage.sound == (0x60000000 | (0x12 << 18)), "0x2AB sound bank restored");

    /* Non-crisis music untouched */
    fieldstg_stage.music = 0x07;
    fieldstg_stage.sound = 0x601C0000;
    def_postgame_fix_music();
    check(fieldstg_stage.music == 0x07, "non-crisis music untouched");

    /* Extra map music untouched */
    gamestate_data.map = 0x270;
    def_postgame_pick_extra(0x270);
    fieldstg_stage.music = 0x1F;
    def_postgame_fix_music();
    check(fieldstg_stage.music == 0x1F, "extra map music untouched");

    /* Replay script (def_on == 0) disables behavioral changes */
    stub_def_on = 0;
    gamestate_data.map = 0x22E;
    check(def_postgame_story_progress() == 0x2D, "def_on=0 keeps 0x2D");
    gamestate_data.map = 0x2AB;
    fieldstg_stage.music = 0x1F;
    def_postgame_fix_music();
    check(fieldstg_stage.music == 0x1F, "def_on=0 skips music fix");
    gamestate_data.map = 0x2E0;
    check(def_postgame_battle_lists_count() == 3, "def_on=0 uses 2d battle count at 0x2D");
    gamestate_data.progress = 0x2B;
    check(def_postgame_battle_lists_count() == 8, "def_on=0 uses normal battle count before 0x2D");

    /* Reset clears stale state when loading a save in an extra underground map after visiting a normal map */
    stub_def_on = 1;
    gamestate_data.progress = 0x2D;
    gamestate_data.map = 0x22E;
    def_postgame_pick_extra(0x22E);
    def_postgame_reset();
    gamestate_data.map = 0x2E0;
    gamestate_data.route = 2;
    gamestate_data.room = 1;
    check(def_postgame_pick_extra(0x2E0) == 1, "after reset, extra underground is picked for valid route/room");

    /* Savestate records both s32 state fields */
    state_calls = 0;
    state_bytes_total = 0;
    def_postgame_savestate(NULL);
    check(state_calls == 2 && state_bytes_total == 2 * sizeof(s32), "savestate writes 2 s32 fields");

    if (failed) {
        fprintf(stderr, "%d checks failed\n", failed);
        return 1;
    }
    printf("ok definitive_postgame_driver\n");
    return 0;
}
