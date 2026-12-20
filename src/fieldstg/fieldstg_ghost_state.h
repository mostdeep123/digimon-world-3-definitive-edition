#ifndef FIELDSTG_GHOST_STATE_H
#define FIELDSTG_GHOST_STATE_H

#include <stddef.h>
#include "common.h"
#include "fieldstg_ghost.h"

#define FIELDSTG_GHOST_RECORD_MAX_SAMPLES 1800
#define FIELDSTG_GHOST_MAX_MAPS 320
#define FIELDSTG_GHOST_RECORD_MIN_DISTANCE 512

typedef struct FieldstgGhostMapStorage {
    s32 map_id;
    s32 next_track;
    s32 track_count[FIELDSTG_GHOST_MAX_COUNT];
    s32 playback_index[FIELDSTG_GHOST_MAX_COUNT];
    s32 playback_active[FIELDSTG_GHOST_MAX_COUNT];
    s32 playback_wait_frames[FIELDSTG_GHOST_MAX_COUNT];
    u32 track_duration[FIELDSTG_GHOST_MAX_COUNT];
    u32 playback_elapsed[FIELDSTG_GHOST_MAX_COUNT];
    FieldstgGhostSample *tracks;
} FieldstgGhostMapStorage;

#ifdef PSXSTACK_SDL
typedef struct FieldstgGhostAnimState {
    s32 anim;
    u32 sprite_file;
    s32 dir_index;
    s32 anim_pos;
    s32 anim_time;
    s32 anim_done;
    u32 anim_scripts[5];
    u32 frame_file;
    u32 loaded_frame_file;
    s32 frame_x;
    s32 frame_y;
    s16 frame_w;
    u16 frame_h;
    s32 initialized;
    u8 *rgba;
    size_t rgba_capacity;
    u8 *flipped_rgba;
    size_t flipped_capacity;
} FieldstgGhostAnimState;
#endif

typedef struct FieldstgGhostState {
    FieldstgGhostConfig config;
#ifdef PSXSTACK_SDL
    FieldstgGhostAnimState anim[FIELDSTG_GHOST_MAX_COUNT];
    s32 offset_x;
    s32 offset_y;
#endif
    FieldstgGhostMapStorage maps[FIELDSTG_GHOST_MAX_MAPS];
    FieldstgGhostSample recording[FIELDSTG_GHOST_RECORD_MAX_SAMPLES];
    s32 recording_count;
    u32 recording_elapsed;
    s32 current_map_id;
    s32 has_current_map;
    s32 last_x;
    s32 last_y;
    s32 last_dir;
    s32 last_anim;
    s32 last_anim_slow;
    u32 last_sprite_file;
    u32 last_anim_scripts[5];
    s32 has_last_sample;
    u32 playback_rng;
} FieldstgGhostState;

FieldstgGhostState *fieldstg_ghost_state_get(void);

#endif
