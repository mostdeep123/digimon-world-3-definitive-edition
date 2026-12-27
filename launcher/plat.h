#ifndef DW3_PLAT_H
#define DW3_PLAT_H
#include <stddef.h>
/* The platform layer: where the canvas goes and where the buttons come from. Buttons are Linux evdev codes in the
 * handheld's own vocabulary (305 east ... see names in app.c); every backend translates to them. */
typedef struct Ev {
    int code; /* evdev code or K_TOUCH_*; 0 = nothing happened (a tick) */
    int down; /* 1 press, 0 release */
    int x, y; /* logical 640x480 coordinates for K_TOUCH_* events */
    int key;  /* 1: it came from a keyboard key (the launcher keeps the keyboard's own confirm and back) */
    char text[128]; /* SDL text input, UTF-8; nonempty only with K_TEXT_INPUT */
} Ev;

enum { PLAT_FB, PLAT_SDL, PLAT_NULL };

int plat_open(int kind, const char *script);   /* 0 on success; PLAT_NULL runs a script and writes PPM shots */
int plat_poll(Ev *ev, int timeout_ms);         /* 1 when an event was filled in, 0 on timeout; -1 when the window closed */
void plat_present(void);
void plat_release(void);                       /* stop using the screen and the pad, leaving the last picture up */
void plat_close_pad(void);                     /* let go of the gamepad so the game process can open it (SDL3 HIDAPI is exclusive) */
void plat_open_pad(void);                      /* take the gamepad back once the game has failed and the launcher's screens run again */
void plat_quit(void);                          /* plat_release, and give the screen back as the menu found it */
long plat_now_ms(void);                        /* monotonic; virtual (33 ms a poll) under PLAT_NULL */
void plat_desktop_size(int *w, int *h);        /* detected monitor size (1280x720 fallback if headless) */
void plat_toggle_fullscreen(void);
int plat_open_url(const char *url);            /* the system's browser on an https:// page; 0 on success */
int plat_pref_dir(char *out, size_t n);         /* the per-user settings directory (SDL's pref path); 0 on success */
extern const char *plat_shot_dir;
/* While on, a keyboard key's press is not a button: it comes as K_KEY, its SDL3 scancode name (SDL_GetScancodeName)
 * in plat_key_name. The KEYBOARD screen turns it on while it waits for a key. */
void plat_key_capture(int on);
void plat_text_input(int on); /* native single-line text input; Android shows its soft keyboard */
/* A key name the game's runtime will accept (SDL_GetScancodeFromName knows it). Without SDL every name passes. */
int plat_key_known(const char *name);
extern char plat_key_name[64];
/* The keyboard keys the launcher answers to, as the player set them on the KEYBOARD page (the game's keys: keys.map):
 * names[i] (an SDL3 scancode name, "" for none) is the button codes[i]. Looked up before the fixed fallbacks (the arrows,
 * Esc and Backspace for back, Enter for confirm), so a bound key wins. */
void plat_key_map(const char *const *names, const int *codes, int n);
void plat_shot(const char *name);              /* the canvas as <plat_shot_dir>/<name>.ppm */

#define K_SOUTH 304
#define K_EAST 305
#define K_WEST 307
#define K_NORTH 308
#define K_L1 310
#define K_R1 311
#define K_L2 312
#define K_R2 313
#define K_SELECT 314
#define K_START 315
#define K_L3 317 /* evdev BTN_THUMBL / BTN_THUMBR: the stick clicks */
#define K_R3 318
#define K_UP 544
#define K_DOWN 545
#define K_LEFT 546
#define K_RIGHT 547
#define K_TOUCH_DOWN 0x1001
#define K_TOUCH_MOVE 0x1002
#define K_TOUCH_UP 0x1003
#define K_BACK 0x1004 /* Android's system Back (the key, the gesture); never bindable */
#define K_KEY 0x1005  /* a keyboard key while plat_key_capture is on: plat_key_name */
#define K_TEXT_INPUT 0x1006
#define K_TEXT_BACKSPACE 0x1007
#define K_TEXT_ACCEPT 0x1008
#define K_TEXT_CANCEL 0x1009
#endif
