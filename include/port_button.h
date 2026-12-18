#ifndef PORT_BUTTON_H
#define PORT_BUTTON_H

/* The port's button hints (port/game/port_button.c): every glyph or label a screen shows for a button comes from here.
 * A screen names an action (PORT_BUTTON_CONFIRM...), never a pad bit, a pad.map letter or a symbol code.
 *
 * Three steps, each one a table:
 *   action -> row:   the PS1 button the game's own text names for the action (CONFIRM is the cross). Fixed today;
 *   row -> place:    the physical button the player bound that row to (pad.map's middle column; a keyboard key);
 *   place -> glyph:  what is printed on it: a layout's letter, the PS1 symbol, a key's name (the source).
 * The middle and the last steps are a PortButtonSource, plain data a builder fills: a gamepad layout, a pad.map, a
 * keyboard. Adding a glyph set or an input source is adding a builder; no screen changes. Rebinding at run time (Phase
 * B) is rewriting the source's place / at / key for the rows it moves: screens ask again each time they open.
 *
 * Self-contained (standard C only) so tests/port/port_button.py compiles it alone. */

typedef enum PortButton {
    PORT_BUTTON_CONFIRM,
    PORT_BUTTON_BACK,
    PORT_BUTTON_MENU, /* the triangle */
    PORT_BUTTON_CARD, /* the square */
    PORT_BUTTON_L1,
    PORT_BUTTON_R1,
    PORT_BUTTON_L2,
    PORT_BUTTON_R2,
    PORT_BUTTON_SELECT,
    PORT_BUTTON_START,
    PORT_BUTTON_TURBO, /* the fast-forward binding: the runtime's, no PS1 button */
    PORT_BUTTON_UP,
    PORT_BUTTON_DOWN,
    PORT_BUTTON_LEFT,
    PORT_BUTTON_RIGHT,
    PORT_BUTTON_TAB_PREV,
    PORT_BUTTON_TAB_NEXT,
    PORT_BUTTON_PAGE_PREV,
    PORT_BUTTON_PAGE_NEXT,
    PORT_BUTTON_COUNT
} PortButton;

#define PORT_BUTTON_ROWS 16 /* the PS1 pad's bits */
#define PORT_BUTTON_TEXT 24 /* room for any action's message-window text, NUL included */
#define PORT_BUTTON_LABEL 16
#define PORT_BUTTON_TOK_TAB_PREV 0xFE
#define PORT_BUTTON_TOK_TAB_NEXT 0xFF

/* What one player's buttons look like. By PS1 row (the bit of pad.map's first column):
 *   place:  the PS1 bit whose position the row's button is at (identity when nothing is remapped), -1 none;
 *   letter: the letter a gamepad layout prints there ('A'..'Z'), 0 for the PS1 symbol or name;
 *   key:    a name that replaces both (a keyboard key: "X", "Return"), NULL for none.
 * By place (a PS1 bit's position): at, the row last bound there, -1 none (the battle menu draws places).
 * turbo is the fast-forward binding's name (NULL: the word TURBO). */
typedef struct PortButtonSource {
    const char *name;
    signed char place[PORT_BUTTON_ROWS];
    char letter[PORT_BUTTON_ROWS];
    const char *key[PORT_BUTTON_ROWS];
    signed char at[PORT_BUTTON_ROWS];
    const char *turbo;
    char key_buf[PORT_BUTTON_ROWS][2]; /* a keyboard source's key names: the initial each key is shown by */
    char turbo_buf[2];
} PortButtonSource;

/* The state a hint depends on besides the source: icons (DW3_FEAT_ICONS; off: PS1 symbols and names only) and script
 * (a replay script runs: the game's texts keep the console's face symbols, see port_button.c). */
typedef struct PortButtonCtx {
    const PortButtonSource *src;
    int icons;
    int script;
} PortButtonCtx;

/* ---- sources ---- */
int port_button_source_layout(PortButtonSource *s, const char *layout); /* "xbox", "nintendo", "ps1"; 0: unknown */
void port_button_source_pad_map_begin(PortButtonSource *s);              /* a pad.map with no rows yet */
int port_button_source_pad_map_line(PortButtonSource *s, const char *line); /* 1: a row was taken */
void port_button_source_pad_map(PortButtonSource *s, const char *text);  /* a whole pad.map's text */
void port_button_source_keyboard(PortButtonSource *s); /* the runtime's default keys (psxstack input.c) */
/* The launcher's keys.map: a keyboard source (the defaults, then the file's rows `<ps1 button> <SDL key name>`). Returns 1
 * when the file's `hints` line says keyboard, 0 for controller (the default: the caller keeps its gamepad source). A key
 * is shown by its first character: "Return" is R, "Right Shift" is R too, "1" is 1. Two keys may share one. */
int port_button_source_keys(PortButtonSource *s, const char *text);
/* The keyboard drives the same places as the pad: the battle menu puts an action where the player's pad.map put the
 * button, and a key pressed there is that button's. So a keyboard source takes the pad source's row -> place and
 * place -> row tables, and keeps its own key names. */
void port_button_source_keys_follow(PortButtonSource *keys, const PortButtonSource *pad);

/* ---- the fixed tables ---- */
const char *port_button_name(PortButton a); /* "CONFIRM" */
int port_button_row(PortButton a);          /* its pad.map row (PS1 bit), -1 for TURBO */
int port_button_game_bit(PortButton a);     /* the bit the game's PAD_PRESSED reads for it, -1 for TURBO */
int port_button_of_row(int row);            /* the action whose row it is, -1 */
int port_button_row_of_name(const char *name);   /* pad.map's first column: "cross" -> 14, -1 */
int port_button_place_of_name(const char *name); /* pad.map's middle column: "south" -> 14, "leftshoulder" -> 10, -1 */

/* ---- the three forms, for an explicit context ----
 * text:  message-window bytes (a letter glyph, `01 xx` a symbol, or the name spelled), NUL-ended; returns the length;
 * label: ASCII for the screens that spell their hints ("A", "X", "SQ", "L1", "Return");
 * mini:  one character for a tiny bitmap font (the label's first, upper-cased). */
int port_button_text_in(const PortButtonCtx *c, PortButton a, unsigned char *out, int cap);
int port_button_label_in(const PortButtonCtx *c, PortButton a, char *out, int cap);
char port_button_mini_in(const PortButtonCtx *c, PortButton a);
/* The text of the button at physical place `place` (a PS1 bit's position): the battle menu draws places. */
int port_button_place_text_in(const PortButtonCtx *c, int place, unsigned char *out, int cap);
/* A face symbol met in a game text (`01 code`): the letter glyph to draw instead (0: none) and, in *ext, the symbol to
 * draw when there is no letter or the font lacks it. Any other code comes back in *ext unchanged. */
int port_button_symbol_in(const PortButtonCtx *c, unsigned char code, unsigned char *ext);
int port_button_expand_in(const PortButtonCtx *c, const unsigned char *src, unsigned char *out, int cap);

/* ---- the game's (port_button_ctx: game_mods.c, the player's pad.map and features) ---- */
const PortButtonCtx *port_button_ctx(void);
int port_button_text(PortButton a, unsigned char *out, int cap);
const char *port_button_label(PortButton a); /* a buffer per action: stable until that action is asked again */
char port_button_mini(PortButton a);
int port_button_place_text(int place, unsigned char *out, int cap);
int port_button_symbol(unsigned char code, unsigned char *ext);
int port_button_expand(const unsigned char *src, unsigned char *out, int cap);

/* Every action x every built-in case (port_button.c's sheet table) x every form, then the context in use.
 * port_button_sheet_case fills case i's source and context and returns its title (NULL past the last). */
const char *port_button_sheet_case(int i, PortButtonSource *s, PortButtonCtx *c);
/* `file` is a FILE *: the header takes no system include, because the Android build's table generator parses it without the
 * NDK's headers. */
void port_button_dump_case(void *file, const char *title, const PortButtonCtx *c);
void port_button_dump_sheet(void *file);

#endif
