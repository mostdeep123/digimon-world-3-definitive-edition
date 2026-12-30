#ifndef DW3_CFG_H
#define DW3_CFG_H
/* What the launcher edits and writes: tui.state, pad.map and settings.json (the same files and formats as the
 * Python menu it replaced, so the game and an older menu read them unchanged). */
#include <stddef.h>

enum { A_CROSS, A_SQUARE, A_CIRCLE, A_TRIANGLE, A_L1, A_R1, A_START, A_SELECT, A_COUNT };
enum { H_FIGHT, H_TECH, H_DV, H_TAG, H_ITEM, H_RUN, H_INSPECT, H_BLAST, H_COUNT };
/* The field buttons' choices (CONTROLS' WIND DASH and CANDY rows; settings.json's field_controls mod): off, whatever
 * button CONFIRM is on, or one place on the pad except L1, which is reserved for multiplayer role selection. */
/* FB_L1 remains as a reserved legacy value so old state files still parse. In the field,
 * L1 switches the multiplayer role and is unavailable to Wind Dash and Candy. */
enum { FB_NONE, FB_CONFIRM, FB_SOUTH, FB_WEST, FB_NORTH, FB_EAST, FB_L1, FB_R1, FB_L2, FB_R2, FB_COUNT };
enum { LAYOUT_PS1, LAYOUT_XBOX, LAYOUT_NINTENDO, LAYOUT_CUSTOM };
/* The KEYBOARD screen's keys, in its order (and keys.map's): the d-pad, then the PS1 buttons as CONTROLS lists them. */
enum { KB_UP, KB_DOWN, KB_LEFT, KB_RIGHT, KB_CROSS, KB_CIRCLE, KB_TRIANGLE, KB_SQUARE, KB_L1, KB_R1, KB_L2, KB_R2,
       KB_START, KB_SELECT, KB_COUNT };
#define KB_NAME_MAX 40

typedef struct Bind {
    int code;    /* evdev code of the button (the handheld's vocabulary) */
    char letter; /* what the game's text shows: A B X Y L R S E, or '-' for the button's own symbol */
} Bind;

typedef struct Cfg {
    int hz;                  /* 50 or 60: GAME screen's REFRESH RATE; default 60 */
    int lang;                /* 0 english, 1 portuguese, 2 french, 3 german, 4 italian, 5 spanish, 6 japanese */
    int ff;                  /* 0 off, 1 2x, 2 4x, 3 8x, 4 unlimited */
    int load;                /* fast_loading: 0 off, 1 2x, 2 4x, 3 8x, 4 instant */
    int skip, battles, hit;  /* skip dialogues, skip battle animations, hit reaction */
    int fmv_autocrop;        /* trim the black bars off FMVs at runtime (video.fmv_autocrop) */
    int ff_n;                /* how many buttons it takes: 0 none (off), 1 or 2 (a chord) */
    int ff_btns[2];          /* those buttons, as places (K_*) */
    int hh_video;            /* handhelds: the game's video path 0 auto (the script's), 1 fbdev, 2 sdl2 */
    int btext;               /* battle text: 1 skip, 2 async (0 from an old file reads as skip) */
    int raider;              /* AI Raider invasion: 1 enabled, 0 disabled */
    char mp_server[256];     /* WebSocket URL, e.g. wss://host:7443/ws/raid */
    int bmem, bbuf;          /* remember cursor; buffer input 0 off 1 short 2 long */
    int logs;                /* 0 off 1 soft 2 heavy */
    int led;                 /* the led_bar mod's switch in settings.json */
    int widescreen;          /* 0 off, 1 16:9 (needs GPU renderer on PC) */
    int fullscreen;          /* 1 on handheld, 0/1 on PC */
    int touch_pad;           /* 1 show floating virtual gamepad on Android, 0 hide */
    int fill;                /* 1 fill screen preserving aspect, 0 exact integer scale (PC) */
    int scale;               /* PC window scale: 0 = auto from monitor, 2..6 manual */
    int renderer_pc;         /* 0 gpu (a handheld: auto, the CPU's default), 1 software, 2 gles (handhelds only) */
    int filter;              /* 0 none, 1 sharp, 2 scanlines, 3 crt, 4 smooth (PC GPU) */
    int iscale;              /* video.internal_scale: 1..8 times the PS1's resolution (PC GPU) */
    int subpixel;            /* video.subpixel: 0 off, 1 on, 2 perspective (PC GPU, above iscale 1) */
    int depth_buffer;        /* video.depth_buffer: 0 off, 1 on (default 1) */
    int soft_shadows;        /* video.soft_shadows: 0 off, 1 on (default 0) */
    int smooth_3d;           /* video.smooth_3d: 0 off, 1 on (default 0) */
    int sharpen;             /* video.sharpen: 0..10 (default 0) */
    int brightness;          /* video.brightness: -10..10 (default 0) */
    int gamma;               /* video.gamma: -10..10 (default 0) */
    int saturation;          /* video.saturation: -10..10 (default 0) */
    int audio_limiter;       /* audio.limiter: 0 off, 1 on (default 1) */
    int backup_max;          /* 1..100 local rotating card1.mcd snapshots */
    int sync_enabled;        /* 0 off, 1 cloud cross-play sync active */
    int sync_interval_min;   /* 0 = start/exit only, else 5, 10, 15, 20, 30 min */
    int update_check;        /* 1: the Android launcher asks GitHub for a newer release (update.h) */
    char notice_ver[64];     /* version stamp whose community notice was dismissed */
    int hud[H_COUNT];        /* evdev code of each battle action's button */
    int lock_notice;         /* 1: cfg_lock_blast moved buttons on load; the BATTLE HUD screen says so once */
    Bind pad[A_COUNT];
    int dash;                /* WIND DASH: the FB_* held to run (FB_CONFIRM, as the game always had it) */
    int candy;               /* CANDY: the FB_* for the candy action (FB_NONE until the game has it) */
    int hide_cursor;         /* video.hide_cursor: no mouse cursor over the fullscreen game (PC) */
    int kb_hints;            /* the game's button hints: 0 the pad's glyphs (BUTTON GLYPHS), 1 the keyboard's keys */
    char keys[KB_COUNT][KB_NAME_MAX]; /* each button's key, SDL3's scancode name; "" bound to nothing */
} Cfg;

extern int is_pc, is_portmaster, is_android;
extern char game_dir[512];
extern char disc_path[1200];  /* "" when there is none */

/* Whole-file helpers (cfg.c): the text of a file (malloc'd; NULL when unreadable or past 4 MB), and a write that replaces it
 * atomically. */
char *slurp(const char *path);
int write_atomic(const char *path, const char *text);

typedef struct {
    char name[256];
    int is_dir;
} BrowseItem;

void cfg_defaults(Cfg *c);
void cfg_load(Cfg *c);
int cfg_save(const Cfg *c);          /* tui.state, pad.map, keys.map and (with a disc) settings.json; 0 on success */
void cfg_mp_server_edit_begin(const Cfg *c);
int cfg_mp_server_editing(void);
const char *cfg_mp_server_edit_value(const Cfg *c);
int cfg_mp_server_edit_error(void);
int cfg_mp_server_edit_event(Cfg *c, int code, const char *text); /* consumes events while the address editor is open */
int cfg_auto_scale(const Cfg *c);    /* integer game scale fitting the detected monitor */
int browse_disc(void);               /* opens OS file picker on PC; 0 when disc_path updated */
int browse_read(const char *dir, BrowseItem *out, int max_items);
void browse_start_dir(char *out, size_t n);
void cfg_set_layout(Cfg *c, int layout);
int cfg_layout(const Cfg *c);
char layout_letter(int layout, int code);
int cfg_fmt_ff(const Cfg *c, char *out, size_t n); /* "SELECT+R1", "R3", "OFF": the turbo buttons as printed; 1 when set */
void cfg_ff_cycle(Cfg *c, int dir);
int cfg_fb_code(const Cfg *c, int fb);              /* the pad place of a FB_* (CONFIRM's own place for FB_CONFIRM); 0 for FB_NONE */
int cfg_fmt_fb(const Cfg *c, int fb, char *out, size_t n); /* "CONFIRM", "EAST", "OFF" as printed; 1 when set */
int cfg_fb_cycle(int fb, int dir);                  /* the next FB_* choice, wrapping */  /* the preset buttons: SELECT+R1, L3, R3, L2, R2, OFF */
int cfg_ff_lone_clash(const Cfg *c, int place); /* 1: a one-button TURBO there would also press a game action (pad or battle HUD) */
const char *place_display(int code);  /* "SOUTH", "EAST", ... as the handheld's pad is printed */
/* The "Fight button" row: Fight and Tag on the face buttons, Fight at the bottom (the default) or on
 * the right (the layout before). cfg_fight_place: 0 bottom (Fight south, Tag east), 1 right (Fight east, Tag south),
 * -1 neither (the player put them elsewhere on the per-action rows). cfg_set_fight_place moves the two, and whatever
 * action held a button they take gets the one its taker left, so no button ends up on two rows. */
int cfg_fight_place(const Cfg *c);
void cfg_set_fight_place(Cfg *c, int right);
const char *code_name(int code);      /* the kernel's name for it (settings.json's) */
int dup_actions(const Cfg *c, unsigned *mask_out);   /* pad rows sharing a button: count; mask of the rows */
int dup_hud(const Cfg *c, unsigned *mask_out);       /* battle actions sharing a button */
int hud_cycle(int code, int dir);     /* the next place in the HUD's cycle */
/* The Blast (the Chosen Evolution once the quest is done) is fixed on R2: the cells that show its charges sit above its
 * tab and only fit there. Puts it on R2 and any other action that was on R2 on the first free place; 1 if it moved
 * anything (an older settings file, or a hand edit). */
int cfg_lock_blast(Cfg *c);
int hud_cycle_free(const Cfg *c, int action, int dir); /* hud_cycle that never lands on R2 (the Blast's) */
/* The keyboard (KEYBOARD screen, keys.map). kb_button: the PS1 button names of pad.map and settings.json's input. */
extern const char *const kb_button[KB_COUNT];
const char *kb_default(int key);      /* the runtime's default key (psxstack runtime/input.c input_map_defaults) */
void cfg_set_key(Cfg *c, int key, const char *name);
void cfg_reset_keys(Cfg *c);
int kb_changed(const Cfg *c);         /* how many keys differ from the defaults */
int dup_keys(const Cfg *c, unsigned *mask_out); /* key rows sharing a key: count; mask of the rows (KB_*) */
int key_reserved(const char *name);   /* a key the game keeps for itself (turbo, pause, fullscreen): never bindable */
void find_disc(void);
int cfg_confirm_code(const Cfg *c);
int cfg_back_code(const Cfg *c);

/* the LED bar */
enum { LED_NONE, LED_OFF, LED_ON };
int led_state(const Cfg *c);          /* LED_NONE until a daemon answers or the shared copy is on the card */
int led_compatible(void);             /* an RK3326 with the LED UART */
int led_install(char *why, size_t n); /* 0 on success */

/* debug */
int logs_save(char *name, size_t n);
/* The same zip; upload: the one SEND LOGS posts (dw3-send-*.zip, each log cut to its last 200 KB, a crash report to 100 KB,
 * the whole under 1.3 MB so it fits the server's 1.5 MB; the home folder's name taken out of the text). Both carry the player's card and system.txt. */
int logs_pack(char *name, size_t n, int upload);
int logs_clean(void);
#endif
