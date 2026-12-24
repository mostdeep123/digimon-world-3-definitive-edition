/* The port's button hints (include/port_button.h): action -> row -> place -> glyph, and the three forms a screen draws.
 * Pure logic on a PortButtonSource and a PortButtonCtx; the game's context is game_mods.c's port_button_ctx. Nothing
 * here reads the pad: what a button does is input.c's and pad.c's business, this file only says how it is shown.
 *
 * The face buttons' two numberings (the one thing that broke each previous fix):
 *  - the game's logic reads logical bits: 13 confirms, 14 goes back (PAD_PRESSED(13) in every menu);
 *  - its texts name PS1 buttons: the confirm is the cross (bit 14, symbol 01 1B), the back the circle (bit 13, 01 2F).
 * They disagree because the non-Japanese releases rotate the face buttons (src/main/pad.c; the port keeps cross =
 * confirm and swaps 13 and 14 after the player's pad map). So an action's row (the pad.map row whose letter labels
 * it) is not its logical bit: action_rows and action_bits below are the only place either number is written.
 *
 * message.c also swaps the circle's and the triangle's symbols (2F, 34) in every text outside a replay script: the US
 * text writes the triangle where the back button is meant (back was the triangle there). A text the port writes for
 * a row therefore carries the swapped code (text_code) so that message.c's swap lands back on the row. */
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "port_button.h"

static const signed char action_rows[PORT_BUTTON_COUNT] = { 14, 13, 12, 15, 10, 11, 8, 9, 0, 3, -1, 4, 6, 7, 5, 10, 11, 10, 11 };
static const signed char action_bits[PORT_BUTTON_COUNT] = { 13, 14, 12, 15, 10, 11, 8, 9, 0, 3, -1, 4, 6, 7, 5, 10, 11, 10, 11 };
static const char *const action_names[PORT_BUTTON_COUNT] = {
    "CONFIRM",  "BACK",     "MENU",      "CARD",      "L1",   "R1",   "L2",        "R2",
    "SELECT",   "START",    "TURBO",     "UP",        "DOWN", "LEFT", "RIGHT",     "TAB_PREV",
    "TAB_NEXT", "PAGE_PREV", "PAGE_NEXT",
};

/* By PS1 bit: pad.map's name for the row, the name printed on that position of a PlayStation pad (the label when no
 * letter or key replaces it), and the font's extra glyph for it (the face symbols and the D-pad's arrows; 0: none).
 * L3 and R3 (bits 1, 2) are no game button, but a row can be bound to a stick click on the SDL3 builds. */
static const struct {
    const char *row;
    const char *ps1;
    unsigned char code;
} bits[PORT_BUTTON_ROWS] = {
    { "select", "SELECT", 0 }, { NULL, "L3", 0 },        { NULL, "R3", 0 },        { "start", "START", 0 },
    { "up", "UP", 0x39 },      { "right", "RIGHT", 0x37 }, { "down", "DOWN", 0x3A }, { "left", "LEFT", 0x38 },
    { "l2", "L2", 0 },         { "r2", "R2", 0 },         { "l1", "L1", 0 },        { "r1", "R1", 0 },
    { "triangle", "TR", 0x34 }, { "circle", "O", 0x2F },  { "cross", "X", 0x1B },   { "square", "SQ", 0x32 },
};

/* pad.map's middle column (the launcher's code_name, SDL's gamepad names) -> the PS1 bit whose position it is. */
static const struct {
    const char *name;
    signed char bit;
} places[] = {
    { "south", 14 },        { "east", 13 },          { "west", 15 },         { "north", 12 },
    { "leftshoulder", 10 }, { "rightshoulder", 11 }, { "lefttrigger", 8 },   { "righttrigger", 9 },
    { "l1", 10 },           { "r1", 11 },            { "l2", 8 },            { "r2", 9 },
    { "back", 0 },          { "start", 3 },          { "leftstick", 1 },     { "rightstick", 2 },
    { "dpup", 4 },          { "dpright", 5 },        { "dpdown", 6 },        { "dpleft", 7 },
};
#define PLACES ((int)(sizeof(places) / sizeof(places[0])))

/* The letters a layout prints, by position (launcher/cfg.c layout_letter: south, east, west, north). Only the face
 * buttons carry one: the shoulders read L1/R1 on every pad. */
static const struct {
    const char *name;
    char south, east, west, north;
} layouts[] = {
    { "xbox", 'A', 'B', 'X', 'Y' },
    { "nintendo", 'B', 'A', 'Y', 'X' },
    { "ps1", 0, 0, 0, 0 },
};
#define LAYOUTS ((int)(sizeof(layouts) / sizeof(layouts[0])))

static int is_face(int bit) {
    return bit >= 12 && bit <= 15;
}

static int valid_action(PortButton a) {
    return (int)a >= 0 && (int)a < PORT_BUTTON_COUNT;
}

static int valid_row(int row) {
    return row >= 0 && row < PORT_BUTTON_ROWS;
}

const char *port_button_name(PortButton a) {
    return valid_action(a) ? action_names[a] : "?";
}

int port_button_row(PortButton a) {
    return valid_action(a) ? action_rows[a] : -1;
}

int port_button_game_bit(PortButton a) {
    return valid_action(a) ? action_bits[a] : -1;
}

int port_button_of_row(int row) {
    int a;

    for (a = 0; a < PORT_BUTTON_COUNT; a++) {
        if (action_rows[a] == row) {
            return a;
        }
    }
    return -1;
}

int port_button_row_of_name(const char *name) {
    int i;

    for (i = 0; i < PORT_BUTTON_ROWS; i++) {
        if (bits[i].row != NULL && strcmp(bits[i].row, name) == 0) {
            return i;
        }
    }
    return -1;
}

int port_button_place_of_name(const char *name) {
    int i;

    for (i = 0; i < PLACES; i++) {
        if (strcmp(places[i].name, name) == 0) {
            return places[i].bit;
        }
    }
    return -1;
}

/* ---- sources ---- */

static void source_clear(PortButtonSource *s, const char *name) {
    int i;

    memset(s, 0, sizeof(*s));
    s->name = name;
    for (i = 0; i < PORT_BUTTON_ROWS; i++) {
        s->place[i] = (signed char)i;
        s->at[i] = (signed char)i;
    }
}

int port_button_source_layout(PortButtonSource *s, const char *layout) {
    int i;

    for (i = 0; i < LAYOUTS; i++) {
        if (strcmp(layouts[i].name, layout) == 0) {
            source_clear(s, layouts[i].name);
            s->letter[14] = layouts[i].south;
            s->letter[13] = layouts[i].east;
            s->letter[15] = layouts[i].west;
            s->letter[12] = layouts[i].north;
            return 1;
        }
    }
    source_clear(s, "?");
    return 0;
}

/* A row the file does not name keeps its own position and no letter: its PS1 symbol (the game did the same). */
void port_button_source_pad_map_begin(PortButtonSource *s) {
    source_clear(s, "pad.map");
}

/* "<row> <place> <letter>": the launcher writes A B X Y on the face rows (by the place they are on), L R S E on the
 * others, '-' for the PS1 symbol. Anything outside A-Z (after upper-casing) is read as '-'. An unknown place keeps the
 * row where it was; a repeated row: the last line wins, as in game_mods.c's reading of the same file for the input. */
int port_button_source_pad_map_line(PortButtonSource *s, const char *line) {
    char name[16], place[16], letter;
    int row, at;

    if (line[0] == '#' || sscanf(line, "%15s %15s %c", name, place, &letter) != 3) {
        return 0;
    }
    row = port_button_row_of_name(name);
    if (row < 0) {
        return 0;
    }
    letter = (char)toupper((unsigned char)letter);
    s->letter[row] = letter >= 'A' && letter <= 'Z' ? letter : 0;
    at = port_button_place_of_name(place);
    if (at >= 0) {
        if (s->at[s->place[row]] == row) {
            s->at[s->place[row]] = -1; /* the place it leaves holds no row until a line puts one there */
        }
        s->place[row] = (signed char)at;
        s->at[at] = (signed char)row;
    }
    return 1;
}

void port_button_source_pad_map(PortButtonSource *s, const char *text) {
    char line[128];

    port_button_source_pad_map_begin(s);
    while (text != NULL && *text != 0) {
        size_t n = strcspn(text, "\n");
        size_t k = n < sizeof(line) - 1 ? n : sizeof(line) - 1;

        memcpy(line, text, k);
        line[k] = 0;
        port_button_source_pad_map_line(s, line);
        text += n;
        text += *text == '\n';
    }
}

/* A key is shown by its first character, never abbreviated further: a longer name does not fit one glyph (a message
 * window takes one, the Rush answers four bytes), and the owner's rule is the initial, even when two keys share it. */
static void set_key(PortButtonSource *s, int row, const char *name) {
    unsigned char c = (unsigned char)name[0];

    s->key_buf[row][0] = isalpha(c) ? (char)toupper(c) : isdigit(c) ? (char)c : '?';
    s->key_buf[row][1] = 0;
    s->key[row] = s->key_buf[row];
}

/* The runtime's default keyboard map (psxstack/runtime/input.c input_map_defaults, SDL key names), by row. */
void port_button_source_keyboard(PortButtonSource *s) {
    static const char *const keys[PORT_BUTTON_ROWS] = {
        "Backspace", NULL, NULL, "Return", "Up", "Right", "Down", "Left", "1", "3", "Q", "E", "S", "C", "X", "Z",
    };
    int i;

    source_clear(s, "keyboard");
    for (i = 0; i < PORT_BUTTON_ROWS; i++) {
        if (keys[i] != NULL) {
            set_key(s, i, keys[i]);
        }
    }
    s->turbo_buf[0] = 'T';
    s->turbo = s->turbo_buf;
}

void port_button_source_keys_follow(PortButtonSource *keys, const PortButtonSource *pad) {
    memcpy(keys->place, pad->place, sizeof(keys->place));
    memcpy(keys->at, pad->at, sizeof(keys->at));
}

int port_button_source_keys(PortButtonSource *s, const char *text) {
    char line[96], name[16];
    const char *rest;
    int keyboard = 0, row, n;

    port_button_source_keyboard(s);
    while (text != NULL && *text != 0) {
        n = 0;
        while (text[n] != 0 && text[n] != '\n' && n < (int)sizeof(line) - 1) {
            line[n] = text[n];
            n++;
        }
        line[n] = 0;
        text += n;
        while (*text != 0 && *text != '\n') {
            text++; /* the rest of an over-long line */
        }
        text += *text == '\n';
        rest = line + strspn(line, " \t");
        if (*rest == '#' || sscanf(rest, "%15s", name) != 1) {
            continue;
        }
        rest += strlen(name);
        rest += strspn(rest, " \t");
        if (strcmp(name, "hints") == 0) {
            keyboard = strstr(rest, "keyboard") != NULL;
            continue;
        }
        row = port_button_row_of_name(name);
        if (valid_row(row) && *rest != 0 && *rest != '\r') {
            set_key(s, row, rest);
        }
    }
    return keyboard;
}

/* ---- resolution ---- */

/* A replay script keeps the console's face buttons (pad.c), and message.c leaves its symbols alone then. */
static unsigned char text_code(const PortButtonCtx *c, unsigned char code) {
    if (!c->script) {
        if (code == 0x2F) {
            return 0x34;
        }
        if (code == 0x34) {
            return 0x2F;
        }
    }
    return code;
}

/* Icons off is the console's look: no letters and no key names, only the PS1 symbols and names. */
static const char *row_key(const PortButtonCtx *c, int row) {
    return c->icons && c->src != NULL ? c->src->key[row] : NULL;
}

/* A letter is a face button's printed name. The launcher also writes L and R on the shoulder rows: those stand for the
 * button where a single glyph must (the message-window form, the battle menu's chips), while the ASCII label spells
 * L1 / R1 out. START and SELECT's S and E are the launcher's own mnemonics, never shown. */
static char row_letter(const PortButtonCtx *c, int row, int spelled) {
    char l;

    if (!c->icons || c->src == NULL || row < 8 || (spelled && !is_face(row))) {
        return 0;
    }
    l = c->src->letter[row];
    return l >= 'A' && l <= 'Z' ? l : 0;
}

static int row_place(const PortButtonCtx *c, int row) {
    int p = c->src != NULL ? c->src->place[row] : row;

    return valid_row(p) ? p : row;
}

/* ASCII in the game's font: digits 04.., capitals 0E.., small letters 28.., the rest `01 xx` (an underscore for what
 * the font lacks). */
static int spell(unsigned char *out, int cap, const char *s) {
    int n = 0;

    for (; *s != 0 && n + 3 <= cap; s++) {
        unsigned char ch = (unsigned char)*s;
        int ext;

        if (ch >= '0' && ch <= '9') {
            out[n++] = (unsigned char)(4 + ch - '0');
            continue;
        }
        if (ch >= 'A' && ch <= 'Z') {
            out[n++] = (unsigned char)(0x0E + ch - 'A');
            continue;
        }
        if (ch >= 'a' && ch <= 'z') {
            out[n++] = (unsigned char)(0x28 + ch - 'a');
            continue;
        }
        ext = ch == ' ' ? 0x01 : ch == '/' ? 0x0F : ch == '-' ? 0x1A : ch == '.' ? 0x05 : 0x0C;
        out[n++] = 1;
        out[n++] = (unsigned char)ext;
    }
    if (cap > 0) {
        out[n < cap ? n : cap - 1] = 0;
    }
    return n;
}

static int put_letter(unsigned char *out, int cap, char letter) {
    if (cap < 2) {
        return 0;
    }
    out[0] = (unsigned char)(0x0E + letter - 'A');
    out[1] = 0;
    return 1;
}

static int put_symbol(unsigned char *out, int cap, unsigned char code) {
    if (cap < 3) {
        return 0;
    }
    out[0] = 1;
    out[1] = code;
    out[2] = 0;
    return 2;
}

/* A face row with no letter is written as its own symbol, not its place's: message.c reads every face symbol as a row
 * and draws that row's place (port_button_symbol_in), so the game's texts and the port's agree on a remapped pad. */
static int row_text(const PortButtonCtx *c, int row, unsigned char *out, int cap) {
    const char *key = row_key(c, row);
    char letter = row_letter(c, row, 0);
    int place = row_place(c, row);

    if (key != NULL) {
        return spell(out, cap, key);
    }
    if (letter != 0) {
        return put_letter(out, cap, letter);
    }
    if (is_face(place) && is_face(row)) {
        return put_symbol(out, cap, text_code(c, bits[row].code));
    }
    if (bits[place].code != 0 && !is_face(place)) {
        return put_symbol(out, cap, bits[place].code); /* a D-pad arrow: message.c leaves it as it is */
    }
    return spell(out, cap, bits[place].ps1);
}

int port_button_text_in(const PortButtonCtx *c, PortButton a, unsigned char *out, int cap) {
    int row = port_button_row(a);

    if (cap > 0) {
        out[0] = 0;
    }
    if (a == PORT_BUTTON_TURBO) {
        const char *t = c->icons && c->src != NULL ? c->src->turbo : NULL;
        return spell(out, cap, t != NULL ? t : "TURBO");
    }
    return valid_row(row) ? row_text(c, row, out, cap) : 0;
}

int port_button_label_in(const PortButtonCtx *c, PortButton a, char *out, int cap) {
    int row = port_button_row(a);
    const char *s;
    char one[2] = { 0, 0 };

    if (cap <= 0) {
        return 0;
    }
    if (a == PORT_BUTTON_TURBO) {
        s = c->icons && c->src != NULL && c->src->turbo != NULL ? c->src->turbo : "TURBO";
    } else if (!valid_row(row)) {
        s = "";
    } else if ((s = row_key(c, row)) == NULL) {
        one[0] = row_letter(c, row, 1);
        s = one[0] != 0 ? one : bits[row_place(c, row)].ps1;
    }
    snprintf(out, (size_t)cap, "%s", s);
    return (int)strlen(out);
}

char port_button_mini_in(const PortButtonCtx *c, PortButton a) {
    char label[PORT_BUTTON_LABEL];

    port_button_label_in(c, a, label, sizeof(label));
    return (char)toupper((unsigned char)label[0]);
}

/* The row the player put at `place` (the file's last one there, as game_mods.c's at[] keeps it). None (a pad.map that leaves a
 * place empty): the place's own symbol, which message.c then reads as the row of that name - the best a text can do. */
int port_button_place_text_in(const PortButtonCtx *c, int place, unsigned char *out, int cap) {
    int found = -1;

    if (cap > 0) {
        out[0] = 0;
    }
    if (!valid_row(place)) {
        return 0;
    }
    if (c->src == NULL) {
        found = place;
    } else if (c->src->at[place] >= 0 && row_place(c, c->src->at[place]) == place) {
        found = c->src->at[place];
    }
    if (found >= 0) {
        return row_text(c, found, out, cap);
    }
    if (is_face(place)) {
        return put_symbol(out, cap, text_code(c, bits[place].code));
    }
    return spell(out, cap, bits[place].ps1);
}

int port_button_symbol_in(const PortButtonCtx *c, unsigned char code, unsigned char *ext) {
    unsigned char n = text_code(c, code);
    const char *key;
    int row, place;
    char letter;

    *ext = n;
    for (row = 12; row <= 15 && bits[row].code != n; row++) {
    }
    if (row > 15) {
        return 0;
    }
    place = row_place(c, row);
    if (is_face(place)) {
        *ext = bits[place].code;
    }
    key = row_key(c, row);
    if (key != NULL) {
        /* one glyph's room: a one-letter key fits, a longer name keeps the symbol (Phase B decides how to spell it) */
        return key[1] == 0 && toupper((unsigned char)key[0]) >= 'A' && toupper((unsigned char)key[0]) <= 'Z'
                   ? 0x0E + toupper((unsigned char)key[0]) - 'A'
                   : 0;
    }
    letter = row_letter(c, row, 0);
    return letter != 0 ? 0x0E + letter - 'A' : 0;
}

int port_button_expand_in(const PortButtonCtx *c, const unsigned char *src, unsigned char *out, int cap) {
    int n = 0;

    if (cap <= 0) {
        return 0;
    }
    out[0] = 0;
    if (src == NULL) {
        return 0;
    }
    while (*src != 0) {
        if (*src == 1 && src[1] != 0) {
            if (src[1] == PORT_BUTTON_TOK_TAB_PREV || src[1] == PORT_BUTTON_TOK_TAB_NEXT) {
                PortButton act = src[1] == PORT_BUTTON_TOK_TAB_PREV ? PORT_BUTTON_TAB_PREV : PORT_BUTTON_TAB_NEXT;
                unsigned char t[PORT_BUTTON_TEXT];
                int k = port_button_text_in(c, act, t, sizeof(t)), j;
                if (n + k >= cap) {
                    break;
                }
                for (j = 0; j < k; j++) {
                    out[n++] = t[j];
                }
            } else {
                if (n + 2 >= cap) {
                    break;
                }
                out[n++] = src[0];
                out[n++] = src[1];
            }
            src += 2;
            continue;
        }
        if (*src == 2 && src[1] != 0) {
            if (n + 2 >= cap) {
                break;
            }
            out[n++] = src[0];
            out[n++] = src[1];
            src += 2;
            continue;
        }
        if (n + 1 >= cap) {
            break;
        }
        out[n++] = *src++;
    }
    out[n] = 0;
    return n;
}

/* ---- the game's context ---- */

int port_button_text(PortButton a, unsigned char *out, int cap) {
    return port_button_text_in(port_button_ctx(), a, out, cap);
}

const char *port_button_label(PortButton a) {
    static char labels[PORT_BUTTON_COUNT][PORT_BUTTON_LABEL];

    if (!valid_action(a)) {
        return "";
    }
    port_button_label_in(port_button_ctx(), a, labels[a], PORT_BUTTON_LABEL);
    return labels[a];
}

char port_button_mini(PortButton a) {
    return port_button_mini_in(port_button_ctx(), a);
}

int port_button_place_text(int place, unsigned char *out, int cap) {
    return port_button_place_text_in(port_button_ctx(), place, out, cap);
}

int port_button_symbol(unsigned char code, unsigned char *ext) {
    return port_button_symbol_in(port_button_ctx(), code, ext);
}

int port_button_expand(const unsigned char *src, unsigned char *out, int cap) {
    return port_button_expand_in(port_button_ctx(), src, out, cap);
}

/* ---- the sheet ---- */

/* What a text shows once message.c has drawn it: a letter, a symbol in parentheses, the spelled name. */
static void render(const PortButtonCtx *c, const unsigned char *t, char *out, int cap) {
    int n = 0;

    out[0] = 0;
    while (*t != 0 && n < cap - 8) {
        if (*t == 1 && t[1] != 0) {
            unsigned char ext;
            int letter = port_button_symbol_in(c, t[1], &ext);
            const char *sym = ext == 0x1B ? "(x)" : ext == 0x2F ? "(o)" : ext == 0x32 ? "(sq)" : ext == 0x34 ? "(tri)"
                            : ext == 0x39 ? "(up)" : ext == 0x3A ? "(dn)" : ext == 0x38 ? "(<-)" : ext == 0x37 ? "(->)"
                            : ext == 0x01 ? " " : ext == 0x0F ? "/" : ext == 0x1A ? "-" : ext == 0x05 ? "." : "_";
            if (letter != 0) {
                out[n++] = (char)('A' + letter - 0x0E);
            } else {
                n += snprintf(out + n, (size_t)(cap - n), "%s", sym);
            }
            t += 2;
            continue;
        }
        out[n++] = *t >= 4 && *t <= 0x0D ? (char)('0' + *t - 4)
                 : *t >= 0x0E && *t <= 0x27 ? (char)('A' + *t - 0x0E)
                 : *t >= 0x28 && *t <= 0x41 ? (char)('a' + *t - 0x28) : '?';
        t++;
    }
    out[n] = 0;
}

static void hex(const unsigned char *t, char *out, int cap) {
    int n = 0;

    out[0] = 0;
    for (; *t != 0 && n < cap - 4; t++) {
        n += snprintf(out + n, (size_t)(cap - n), "%s%02X", n ? " " : "", *t);
    }
}

void port_button_dump_case(void *file, const char *title, const PortButtonCtx *c) {
    FILE *f = file;
    int a;

    fprintf(f, "== %s (source %s, icons %s%s)\n", title, c->src != NULL ? c->src->name : "none", c->icons ? "on" : "off",
            c->script ? ", script" : "");
    fprintf(f, "  %-9s %3s %-9s %-6s %-18s %-10s %-9s %s\n", "action", "bit", "row", "place", "text bytes", "drawn",
            "label", "mini");
    for (a = 0; a < PORT_BUTTON_COUNT; a++) {
        unsigned char t[PORT_BUTTON_TEXT];
        char label[PORT_BUTTON_LABEL], drawn[32], bytes[48];
        int row = port_button_row((PortButton)a);
        const char *place = valid_row(row) ? bits[row_place(c, row)].ps1 : "-";

        port_button_text_in(c, (PortButton)a, t, sizeof(t));
        port_button_label_in(c, (PortButton)a, label, sizeof(label));
        render(c, t, drawn, sizeof(drawn));
        hex(t, bytes, sizeof(bytes));
        fprintf(f, "  %-9s %3d %-9s %-6s %-18s %-10s %-9s %c\n", action_names[a], action_bits[a],
                valid_row(row) ? bits[row].row : "-", place, bytes, drawn, label,
                port_button_mini_in(c, (PortButton)a));
    }
}

/* One line a case: add a weird pad.map here and it is on the sheet and in tests/port/port_button.py's run. The first
 * three pad.maps are what the launcher writes for its layouts (cfg_defaults then cfg_set_layout, cfg_save). */
#define PM_ROWS(cross, square, circle, triangle)                                                                       \
    "# pad-map\ncross " cross "\nsquare " square "\ncircle " circle "\ntriangle " triangle                             \
    "\nl1 leftshoulder L\nr1 rightshoulder R\nstart start S\nselect back E\n"
static const struct {
    const char *title;
    const char *source; /* a layout or "keyboard"; NULL: pad_map */
    const char *pad_map;
    int icons;
} sheet[] = {
    { "no pad.map (the Xbox letters)", "xbox", NULL, 1 },
    { "launcher XBOX", NULL, PM_ROWS("south A", "west X", "east B", "north Y"), 1 },
    { "launcher NINTENDO", NULL, PM_ROWS("south B", "west Y", "east A", "north X"), 1 },
    { "launcher NINTENDO, confirm moved east", NULL, PM_ROWS("east A", "west Y", "south B", "north X"), 1 },
    { "launcher PS1", NULL, PM_ROWS("south -", "west -", "east -", "north -"), 1 },
    { "launcher PS1, confirm moved east", NULL, PM_ROWS("east -", "west -", "south -", "north -"), 1 },
    { "launcher XBOX, icons off", NULL, PM_ROWS("south A", "west X", "east B", "north Y"), 0 },
    { "custom: duplicate letters", NULL, PM_ROWS("south A", "west A", "east A", "north B"), 1 },
    { "custom: two rows on one place", NULL, PM_ROWS("south A", "south X", "east B", "north Y"), 1 },
    { "custom: some '-' letters", NULL, PM_ROWS("south A", "west -", "east -", "north Y"), 1 },
    { "custom: outside A-z", NULL, PM_ROWS("south 1", "west ?", "east b", "north *"), 1 },
    { "custom: cross on L1, L1 on south", NULL,
      "cross leftshoulder A\nl1 south L\ncircle east B\nsquare west X\ntriangle north Y\n", 1 },
    { "custom: only a cross row", NULL, "cross east Q\n", 1 },
    { "custom: garbage lines", NULL, "\n#\ncross\nbogus south A\ncross nowhere C\n   \n", 1 },
    { "keyboard (defaults)", "keyboard", NULL, 1 },
    { "keys.map: WASD and a few names with spaces", "keys", "hints keyboard\ncross Space\ncircle Left Shift\nup W\ndown S\nleft A\nright D\n", 1 },
    { "keys.map: garbage (CRLF, odd names)", "keys", "hints keyboard\r\ncross `\r\ncircle F12\r\nsquare 1\r\nbogus Z\r\ncross\n", 1 },
};
#undef PM_ROWS

const char *port_button_sheet_case(int i, PortButtonSource *s, PortButtonCtx *c) {
    if (i < 0 || i >= (int)(sizeof(sheet) / sizeof(sheet[0]))) {
        return NULL;
    }
    if (sheet[i].source == NULL) {
        port_button_source_pad_map(s, sheet[i].pad_map);
    } else if (strcmp(sheet[i].source, "keyboard") == 0) {
        port_button_source_keyboard(s);
    } else if (strcmp(sheet[i].source, "keys") == 0) {
        port_button_source_keys(s, sheet[i].pad_map);
    } else {
        port_button_source_layout(s, sheet[i].source);
    }
    c->src = s;
    c->icons = sheet[i].icons;
    c->script = 0;
    return sheet[i].title;
}

void port_button_dump_sheet(void *file) {
    FILE *f = file;
    PortButtonSource s;
    PortButtonCtx c;
    const char *title;
    int i;

    for (i = 0; (title = port_button_sheet_case(i, &s, &c)) != NULL; i++) {
        port_button_dump_case(f, title, &c);
    }
    port_button_dump_case(f, "in use", port_button_ctx());
}
