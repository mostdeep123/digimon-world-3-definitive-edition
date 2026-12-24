/* tests/port/port_button.py's driver for port/game/port_button.c, compiled alone (no game, no disc). Prints "ok name" or
 * "FAIL name" per check and exits 1 on a failure; `--sheet` prints the sheet (port_button_dump_sheet) and a compact
 * matrix instead.
 *
 * Besides the expected tables, it keeps a reference copy of what the hints did before the module (game_mods.c's
 * dw3_button_glyph, port_face_text_code, port_face_label, port_battle_menu_letter and fightstg's icon text, at
 * 7d4fe84): on the layouts the owner checked on screen the module must give the same bytes. The launcher's own
 * layout_letter and code_name come in through launcher_glue.c, which the runner cuts out of launcher/cfg.c. */
#include <stdio.h>
#include <string.h>

#include "port_button.h"

#include "launcher_glue.c" /* lg_layout_letter, lg_code_name, LG_* (tests/port/port_button.py) */

static int failures;
static PortButtonSource cur_src;
static PortButtonCtx cur = { &cur_src, 1, 0 };

const PortButtonCtx *port_button_ctx(void) {
    return &cur;
}

static void check(const char *name, int ok) {
    failures += !ok;
    printf("%s %s\n", ok ? "ok" : "FAIL", name);
}

/* ---- the launcher: the pad.map cfg_save writes for a layout (cfg_defaults' places, cfg_set_layout's letters) ---- */

enum { L_CROSS, L_SQUARE, L_CIRCLE, L_TRIANGLE, L_L1, L_R1, L_START, L_SELECT, L_COUNT };

static void launcher_pad_map(char *out, size_t n, int layout, const int codes[L_COUNT]) {
    static const char *const action_name[L_COUNT] = { "cross", "square", "circle", "triangle",
                                                      "l1",    "r1",     "start",  "select" };
    static const char fixed[L_COUNT] = { 0, 0, 0, 0, 'L', 'R', 'S', 'E' };
    size_t k = (size_t)snprintf(out, n, "# pad-map\n");
    int a;

    for (a = 0; a < L_COUNT; a++) {
        char letter = a <= L_TRIANGLE ? lg_layout_letter(layout, codes[a]) : fixed[a];
        k += (size_t)snprintf(out + k, n - k, "%s %s %c\n", action_name[a], lg_code_name(codes[a]), letter);
    }
}

static const int default_codes[L_COUNT] = { LG_K_SOUTH, LG_K_WEST, LG_K_EAST, LG_K_NORTH,
                                            LG_K_L1,    LG_K_R1,   LG_K_START, LG_K_SELECT };
/* the owner's file on 2026-11-29: NINTENDO with the confirm moved to the right button */
static const int east_codes[L_COUNT] = { LG_K_EAST, LG_K_WEST, LG_K_SOUTH, LG_K_NORTH,
                                         LG_K_L1,   LG_K_R1,   LG_K_START, LG_K_SELECT };

/* ---- the reference: the hints as game_mods.c and the screens computed them before the module ---- */

typedef struct Old {
    int has_file, icons, script;
    char letter[16];
    signed char at[8]; /* by battle place (south west north east l1 r1 l2 r2): the row there */
} Old;

static const signed char old_bm_bit[8] = { 14, 15, 12, 13, 10, 11, 8, 9 };
static const char old_bm_xbox[8] = { 'A', 'X', 'Y', 'B', 0, 0, 0, 0 };

static void old_load(Old *o, const char *text, int icons, int script) {
    static const char *const bm_names[8][2] = { { "south", NULL },        { "west", NULL },
                                                { "north", NULL },        { "east", NULL },
                                                { "l1", "leftshoulder" }, { "r1", "rightshoulder" },
                                                { "l2", "lefttrigger" },  { "r2", "righttrigger" } };
    char line[128];
    int i;

    memset(o, 0, sizeof(*o));
    o->icons = icons;
    o->script = script;
    for (i = 0; i < 8; i++) {
        o->at[i] = old_bm_bit[i];
    }
    if (text == NULL) {
        return;
    }
    o->has_file = 1;
    while (*text != 0) {
        size_t n = strcspn(text, "\n");
        char name[16], place[16], letter;
        int bit, idx;

        memcpy(line, text, n < sizeof(line) - 1 ? n : sizeof(line) - 1);
        line[n < sizeof(line) - 1 ? n : sizeof(line) - 1] = 0;
        text += n + (text[n] == '\n');
        if (line[0] == '#' || sscanf(line, "%15s %15s %c", name, place, &letter) != 3) {
            continue;
        }
        bit = port_button_row_of_name(name);
        if (letter >= 'a' && letter <= 'z') {
            letter = (char)(letter - 'a' + 'A');
        }
        if (bit >= 0) {
            o->letter[bit] = (letter >= 'A' && letter <= 'Z') ? letter : 0;
        }
        for (idx = 0; idx < 8; idx++) {
            if (bit >= 0 && (strcmp(place, bm_names[idx][0]) == 0 ||
                             (bm_names[idx][1] != NULL && strcmp(place, bm_names[idx][1]) == 0))) {
                o->at[idx] = (signed char)bit;
            }
        }
    }
}

static unsigned char old_symbol_code(int bit) {
    return bit == 14 ? 0x1B : bit == 13 ? 0x2F : bit == 15 ? 0x32 : bit == 12 ? 0x34 : 0;
}

static unsigned char old_text_code(const Old *o, int bit) {
    unsigned char code = old_symbol_code(bit);

    if (!o->script) {
        code = code == 0x2F ? 0x34 : code == 0x34 ? 0x2F : code;
    }
    return code;
}

static int old_button_glyph(const Old *o, unsigned char code) {
    int bit = code == 0x1B ? 14 : code == 0x2F ? 13 : code == 0x32 ? 15 : code == 0x34 ? 12 : -1;
    char letter = bit >= 0 ? o->letter[bit] : 0;

    if (!o->icons) {
        return 0;
    }
    return (letter >= 'A' && letter <= 'Z') ? 0x0E + (letter - 'A') : 0;
}

/* ra_key_text / fightstg_p4_key_text */
static void old_key_text(const Old *o, unsigned char *out, int bit) {
    int glyph = old_button_glyph(o, old_symbol_code(bit));

    memset(out, 0, 4);
    if (glyph != 0) {
        out[0] = (unsigned char)glyph;
    } else {
        out[0] = 1;
        out[1] = old_text_code(o, bit);
    }
}

static const char *old_face_label(const Old *o, int button) {
    static const char *const ps1[16] = { [12] = "TR", [13] = "O", [14] = "X", [15] = "SQ" };
    static const char *const xbox[16] = { [12] = "Y", [13] = "B", [14] = "A", [15] = "X" };
    static char buf[2];
    int bit = button == 13 ? 14 : button == 14 ? 13 : button;
    char letter;

    if (!o->has_file) {
        return o->icons ? xbox[bit] : ps1[bit];
    }
    letter = o->icons ? o->letter[bit] : 0;
    if (letter < 'A' || letter > 'Z') {
        return ps1[bit];
    }
    buf[0] = letter;
    buf[1] = 0;
    return buf;
}

/* fightstg_battle_menu_icon_text for the action at battle place `place` */
static void old_icon_text(const Old *o, unsigned char *buf, int place) {
    char letter = 0;
    int bit = old_bm_bit[place];
    unsigned char code = old_text_code(o, bit);

    memset(buf, 0, 4);
    if (o->icons) {
        letter = o->has_file ? o->letter[o->at[place]] : old_bm_xbox[place];
        letter = (letter >= 'A' && letter <= 'Z') ? letter : 0;
    }
    if (letter != 0) {
        buf[0] = (unsigned char)(0x0E + (letter - 'A'));
        return;
    }
    if (code != 0) {
        buf[0] = 1;
        buf[1] = code;
        return;
    }
    buf[0] = (bit == 10 || bit == 8) ? 0x19 : 0x1F;
    buf[1] = (bit == 10 || bit == 11) ? 5 : 6;
}

/* message.c's case 1: the glyph a text's `01 code` draws (a letter, or the symbol `ext`) */
static int old_message(const Old *o, unsigned char code, unsigned char *ext) {
    unsigned char n = code;

    if (!o->script) {
        n = n == 0x2F ? 0x34 : n == 0x34 ? 0x2F : n;
    }
    *ext = n;
    return old_button_glyph(o, n);
}

static int new_message(unsigned char code, unsigned char *ext) {
    return port_button_symbol(code, ext);
}

/* ---- helpers ---- */

static void use_pad_map(const char *text, int icons, int script) {
    if (text == NULL) {
        port_button_source_layout(&cur_src, "xbox");
    } else {
        port_button_source_pad_map(&cur_src, text);
    }
    cur.icons = icons;
    cur.script = script;
}

static int text_is(PortButton a, const unsigned char *want) {
    unsigned char t[PORT_BUTTON_TEXT];

    port_button_text(a, t, sizeof(t));
    return strcmp((const char *)t, (const char *)want) == 0;
}

static const unsigned char *letter_text(char l) {
    static unsigned char t[2][2];
    static int k;

    k ^= 1;
    t[k][0] = (unsigned char)(0x0E + l - 'A');
    t[k][1] = 0;
    return t[k];
}

static const unsigned char *symbol_text(unsigned char code) {
    static unsigned char t[2][3];
    static int k;

    k ^= 1;
    t[k][0] = 1;
    t[k][1] = code;
    t[k][2] = 0;
    return t[k];
}

/* The game's text drawn by message.c, as the player sees it: 'A'.. for a letter, else the symbol code. */
static int drawn(unsigned char code) {
    unsigned char ext;
    int letter = new_message(code, &ext);

    return letter != 0 ? 'A' + letter - 0x0E : -(int)ext;
}

/* ---- the checks ---- */

/* The layouts the owner checked on screen: the module must give the old bytes for every form the old code had. */
static void equivalence(const char *title, const char *pad_map, int icons, int script) {
    static const unsigned char codes[] = { 0x1B, 0x2F, 0x32, 0x34, 0x01, 0x0F };
    unsigned char a[PORT_BUTTON_TEXT], b[PORT_BUTTON_TEXT];
    char name[160];
    Old o;
    int i, ok;

    old_load(&o, pad_map, icons, script);
    use_pad_map(pad_map, icons, script);

    /* the Rush question and the Tag / Digivolve keys: confirm = the cross row, back = the circle row (without a
     * pad.map these showed the symbols while the chips and labels showed Xbox letters: no_pad_map) */
    if (pad_map != NULL) {
        old_key_text(&o, a, 14);
        port_button_text(PORT_BUTTON_CONFIRM, b, sizeof(b));
        snprintf(name, sizeof(name), "%s: CONFIRM's window text is the old ra_key_text(14)", title);
        check(name, strcmp((char *)a, (char *)b) == 0);
        old_key_text(&o, a, 13);
        port_button_text(PORT_BUTTON_BACK, b, sizeof(b));
        snprintf(name, sizeof(name), "%s: BACK's window text is the old ra_key_text(13)", title);
        check(name, strcmp((char *)a, (char *)b) == 0);
    }

    /* the MIDI and bestiary hints (port_face_label, game numbering 13 confirm, 14 back, 15, 12) */
    snprintf(name, sizeof(name), "%s: the labels are the old port_face_label's", title);
    ok = strcmp(old_face_label(&o, 13), port_button_label(PORT_BUTTON_CONFIRM)) == 0 &&
         strcmp(old_face_label(&o, 14), port_button_label(PORT_BUTTON_BACK)) == 0 &&
         strcmp(old_face_label(&o, 15), port_button_label(PORT_BUTTON_CARD)) == 0 &&
         strcmp(old_face_label(&o, 12), port_button_label(PORT_BUTTON_MENU)) == 0 &&
         old_face_label(&o, 14)[0] == port_button_mini(PORT_BUTTON_BACK);
    check(name, ok);

    /* message.c on the game's own texts (has a pad.map: without one the old texts showed symbols, see no_pad_map) */
    if (pad_map != NULL) {
        snprintf(name, sizeof(name), "%s: message.c draws the same for 01 1B / 2F / 32 / 34 and others", title);
        ok = 1;
        for (i = 0; i < (int)sizeof(codes); i++) {
            unsigned char e1, e2;
            int l1 = old_message(&o, codes[i], &e1), l2 = new_message(codes[i], &e2);
            ok &= l1 == l2 && (l1 != 0 || e1 == e2);
        }
        check(name, ok);
    }

    /* the battle menu's chips, at each of the eight places */
    snprintf(name, sizeof(name), "%s: the battle menu's chip at every place is the old icon text", title);
    ok = 1;
    for (i = 0; i < 8; i++) {
        old_icon_text(&o, a, i);
        port_button_place_text(old_bm_bit[i], b, sizeof(b));
        if (strcmp((char *)a, (char *)b) != 0) {
            printf("    place %d: old %02X %02X, new %02X %02X\n", i, a[0], a[1], b[0], b[1]);
            ok = 0;
        }
    }
    check(name, ok);
}

static void layouts(void) {
    char pm[512];
    int ok;

    /* the owner's NINTENDO screenshots: "B button: Load / A button: Back" */
    launcher_pad_map(pm, sizeof(pm), LG_LAYOUT_NINTENDO, default_codes);
    use_pad_map(pm, 1, 0);
    check("launcher NINTENDO: confirm B, back A (labels)", strcmp(port_button_label(PORT_BUTTON_CONFIRM), "B") == 0 &&
                                                               strcmp(port_button_label(PORT_BUTTON_BACK), "A") == 0);
    check("launcher NINTENDO: confirm B, back A (window text)",
          text_is(PORT_BUTTON_CONFIRM, letter_text('B')) && text_is(PORT_BUTTON_BACK, letter_text('A')));
    check("launcher NINTENDO: the game's text draws B for its cross, A for its back (01 34)",
          drawn(0x1B) == 'B' && drawn(0x34) == 'A');
    check("launcher NINTENDO: MENU X, CARD Y", strcmp(port_button_label(PORT_BUTTON_MENU), "X") == 0 &&
                                                   strcmp(port_button_label(PORT_BUTTON_CARD), "Y") == 0);

    launcher_pad_map(pm, sizeof(pm), LG_LAYOUT_NINTENDO, east_codes);
    use_pad_map(pm, 1, 0);
    check("launcher NINTENDO, confirm moved east: confirm A, back B (the letters follow the buttons)",
          strcmp(port_button_label(PORT_BUTTON_CONFIRM), "A") == 0 && strcmp(port_button_label(PORT_BUTTON_BACK), "B") == 0 &&
              drawn(0x1B) == 'A' && drawn(0x34) == 'B');

    launcher_pad_map(pm, sizeof(pm), LG_LAYOUT_XBOX, default_codes);
    use_pad_map(pm, 1, 0);
    check("launcher XBOX: A B Y X", strcmp(port_button_label(PORT_BUTTON_CONFIRM), "A") == 0 &&
                                        strcmp(port_button_label(PORT_BUTTON_BACK), "B") == 0 &&
                                        strcmp(port_button_label(PORT_BUTTON_MENU), "Y") == 0 &&
                                        strcmp(port_button_label(PORT_BUTTON_CARD), "X") == 0);
    check("launcher XBOX: L1 / R1 chips are the launcher's L and R, their labels L1 / R1",
          text_is(PORT_BUTTON_L1, letter_text('L')) && text_is(PORT_BUTTON_R1, letter_text('R')) &&
              strcmp(port_button_label(PORT_BUTTON_L1), "L1") == 0 && strcmp(port_button_label(PORT_BUTTON_R1), "R1") == 0);
    check("launcher XBOX: START and SELECT ignore the launcher's S and E",
          strcmp(port_button_label(PORT_BUTTON_START), "START") == 0 &&
              strcmp(port_button_label(PORT_BUTTON_SELECT), "SELECT") == 0);

    /* PS1: the symbols, never letters; the rotation: the confirm is the cross, the back the circle */
    launcher_pad_map(pm, sizeof(pm), LG_LAYOUT_PS1, default_codes);
    use_pad_map(pm, 1, 0);
    check("launcher PS1: confirm is written 01 1B (the cross)", text_is(PORT_BUTTON_CONFIRM, symbol_text(0x1B)));
    check("launcher PS1: back is written 01 34, which message.c draws as the circle (2F)",
          text_is(PORT_BUTTON_BACK, symbol_text(0x34)) && drawn(0x34) == -0x2F);
    check("launcher PS1: MENU written 01 2F draws the triangle, CARD the square",
          text_is(PORT_BUTTON_MENU, symbol_text(0x2F)) && drawn(0x2F) == -0x34 &&
              text_is(PORT_BUTTON_CARD, symbol_text(0x32)) && drawn(0x32) == -0x32);
    check("launcher PS1: labels X O TR SQ, minis X O T S",
          strcmp(port_button_label(PORT_BUTTON_CONFIRM), "X") == 0 && strcmp(port_button_label(PORT_BUTTON_BACK), "O") == 0 &&
              strcmp(port_button_label(PORT_BUTTON_MENU), "TR") == 0 &&
              strcmp(port_button_label(PORT_BUTTON_CARD), "SQ") == 0 && port_button_mini(PORT_BUTTON_CONFIRM) == 'X' &&
              port_button_mini(PORT_BUTTON_BACK) == 'O' && port_button_mini(PORT_BUTTON_MENU) == 'T' &&
              port_button_mini(PORT_BUTTON_CARD) == 'S');

    launcher_pad_map(pm, sizeof(pm), LG_LAYOUT_PS1, east_codes);
    use_pad_map(pm, 1, 0);
    check("launcher PS1, confirm moved east: confirm shows the circle printed there, back the cross",
          strcmp(port_button_label(PORT_BUTTON_CONFIRM), "O") == 0 && strcmp(port_button_label(PORT_BUTTON_BACK), "X") == 0 &&
              drawn(0x1B) == -0x2F && drawn(0x34) == -0x1B);
    check("launcher PS1, confirm moved east: the battle chip at east holds the cross row, drawn as the circle printed there",
          ({
              unsigned char t[8];
              port_button_place_text(13, t, sizeof(t));
              t[0] == 1 && drawn(t[1]) == -0x2F;
          }));

    /* under a replay script nothing is swapped, and the result is the same picture */
    use_pad_map(pm, 1, 1);
    launcher_pad_map(pm, sizeof(pm), LG_LAYOUT_PS1, default_codes);
    use_pad_map(pm, 1, 1);
    ok = text_is(PORT_BUTTON_BACK, symbol_text(0x2F)) && drawn(0x2F) == -0x2F && text_is(PORT_BUTTON_CONFIRM, symbol_text(0x1B));
    check("script: back is written 01 2F and drawn as the circle (no swap either side)", ok);
}

static void no_pad_map(void) {
    use_pad_map(NULL, 1, 0);
    check("no pad.map: the Xbox letters in every form",
          text_is(PORT_BUTTON_CONFIRM, letter_text('A')) && text_is(PORT_BUTTON_BACK, letter_text('B')) &&
              strcmp(port_button_label(PORT_BUTTON_MENU), "Y") == 0 && port_button_mini(PORT_BUTTON_CARD) == 'X');
    check("no pad.map: the game's texts draw the Xbox letters too (before: the symbols)",
          drawn(0x1B) == 'A' && drawn(0x34) == 'B' && drawn(0x2F) == 'Y' && drawn(0x32) == 'X');
    check("no pad.map: the shoulders spelled L1 R1 L2 R2", text_is(PORT_BUTTON_L1, (const unsigned char *)"\x19\x05") &&
                                                              text_is(PORT_BUTTON_R2, (const unsigned char *)"\x1F\x06"));
    use_pad_map(NULL, 0, 0);
    check("no pad.map, icons off: the symbols", text_is(PORT_BUTTON_CONFIRM, symbol_text(0x1B)) && drawn(0x1B) == -0x1B &&
                                                    strcmp(port_button_label(PORT_BUTTON_BACK), "O") == 0);
}

static void icons_off(void) {
    char pm[512];
    int a, ok = 1;

    launcher_pad_map(pm, sizeof(pm), LG_LAYOUT_NINTENDO, default_codes);
    use_pad_map(pm, 0, 0);
    for (a = 0; a < PORT_BUTTON_COUNT; a++) {
        unsigned char t[PORT_BUTTON_TEXT];
        port_button_text((PortButton)a, t, sizeof(t));
        ok &= !(t[0] >= 0x0E && t[0] <= 0x27 && t[1] == 0) || a == PORT_BUTTON_TURBO;
    }
    check("icons off: no action is a single letter glyph", ok);
    check("icons off: the game's text keeps its symbols", drawn(0x1B) == -0x1B && drawn(0x34) == -0x2F);
    check("icons off: L1 spelled, not the launcher's L", text_is(PORT_BUTTON_L1, (const unsigned char *)"\x19\x05"));
}

static void custom(void) {
    use_pad_map("cross south A\ncircle east A\nsquare west A\ntriangle north A\n", 1, 0);
    check("duplicate letters: each row keeps its own (all A)", drawn(0x1B) == 'A' && drawn(0x34) == 'A' &&
                                                                   strcmp(port_button_label(PORT_BUTTON_CARD), "A") == 0);
    use_pad_map("cross south A\ncircle east B\ncircle west Y\n", 1, 0);
    check("a repeated row: the last line wins", strcmp(port_button_label(PORT_BUTTON_BACK), "Y") == 0 &&
                                                    port_button_ctx()->src->place[13] == 15);
    use_pad_map("cross south -\ncircle east B\n", 1, 0);
    check("'-' letter: that row's symbol, the others theirs", text_is(PORT_BUTTON_CONFIRM, symbol_text(0x1B)) &&
                                                                  text_is(PORT_BUTTON_BACK, letter_text('B')));
    use_pad_map("cross south 1\ncircle east ?\nsquare west b\ntriangle north ~\n", 1, 0);
    check("letters outside A-Z read as '-', a small letter is upper-cased",
          text_is(PORT_BUTTON_CONFIRM, symbol_text(0x1B)) && strcmp(port_button_label(PORT_BUTTON_BACK), "O") == 0 &&
              strcmp(port_button_label(PORT_BUTTON_CARD), "B") == 0 && drawn(0x2F) == -0x34);
    use_pad_map("cross east Q\n", 1, 0);
    check("a partial file: the named row moves, the others keep their place and their symbol",
          strcmp(port_button_label(PORT_BUTTON_CONFIRM), "Q") == 0 && strcmp(port_button_label(PORT_BUTTON_BACK), "O") == 0 &&
              text_is(PORT_BUTTON_MENU, symbol_text(0x2F)));
    use_pad_map("", 1, 0);
    check("an empty file: the PS1 symbols (a file without letters)",
          text_is(PORT_BUTTON_CONFIRM, symbol_text(0x1B)) && strcmp(port_button_label(PORT_BUTTON_BACK), "O") == 0);
    use_pad_map("cross leftshoulder -\n", 1, 0);
    check("a face row on a shoulder without a letter: L1 spelled (one glyph cannot say L1)",
          text_is(PORT_BUTTON_CONFIRM, (const unsigned char *)"\x19\x05") &&
              strcmp(port_button_label(PORT_BUTTON_CONFIRM), "L1") == 0 && drawn(0x1B) == -0x1B);
    use_pad_map("cross dpup -\n", 1, 0);
    check("a face row on the D-pad: the arrow", text_is(PORT_BUTTON_CONFIRM, symbol_text(0x39)));
    use_pad_map("cross leftstick -\n", 1, 0);
    check("a face row on a stick click: L3", strcmp(port_button_label(PORT_BUTTON_CONFIRM), "L3") == 0);
    use_pad_map("#\n\ncross\nbogus south A\n   \ncross nowhere C\n", 1, 0);
    check("garbage lines are skipped; an unknown place keeps the row where it was",
          strcmp(port_button_label(PORT_BUTTON_CONFIRM), "C") == 0 && port_button_ctx()->src->place[14] == 14);
    use_pad_map("cross south A\ncircle south B\n", 1, 0);
    check("two rows on one place: the battle chip there is the last one's",
          ({
              unsigned char t[8];
              port_button_place_text(14, t, sizeof(t));
              t[0] == 0x0F && t[1] == 0;
          }));
    check("two rows on one place: the place left empty shows its own symbol (east: 01 34)", ({
              unsigned char t[8];
              port_button_place_text(13, t, sizeof(t));
              t[0] == 1 && t[1] == 0x34 && t[2] == 0;
          }));
}

static void keyboard(void) {
    port_button_source_keyboard(&cur_src);
    cur.icons = 1;
    cur.script = 0;
    check("keyboard defaults: a key is shown by its initial",
          strcmp(port_button_label(PORT_BUTTON_CONFIRM), "X") == 0 && strcmp(port_button_label(PORT_BUTTON_BACK), "C") == 0 &&
              strcmp(port_button_label(PORT_BUTTON_START), "R") == 0 &&    /* Return */
              strcmp(port_button_label(PORT_BUTTON_SELECT), "B") == 0 &&   /* Backspace */
              strcmp(port_button_label(PORT_BUTTON_TURBO), "T") == 0 && strcmp(port_button_label(PORT_BUTTON_UP), "U") == 0);
    check("keyboard defaults: START's initial is one glyph in the font", text_is(PORT_BUTTON_START, (const unsigned char *)"\x1F"));
    check("keyboard defaults: the game's cross is the X key's letter, its back the C key's", drawn(0x1B) == 'X' && drawn(0x34) == 'C');
    check("keyboard defaults: minis X C R", port_button_mini(PORT_BUTTON_CONFIRM) == 'X' &&
                                                port_button_mini(PORT_BUTTON_BACK) == 'C' &&
                                                port_button_mini(PORT_BUTTON_START) == 'R');
    cur.icons = 0;
    check("keyboard defaults, icons off: back to the symbols", text_is(PORT_BUTTON_CONFIRM, symbol_text(0x1B)) &&
                                                                   strcmp(port_button_label(PORT_BUTTON_TURBO), "TURBO") == 0);
}

/* keys.map, the launcher's KEYBOARD page: `hints`, then one `<ps1 button> <SDL key name>` row per button. */
static void keys_map(void) {
    static PortButtonSource s;
    static const char all14[] =
        "# keys-map\nhints keyboard\ncross Space\ncircle Escape\nsquare Left Shift\ntriangle Right Shift\nl1 Tab\nr1 Keypad 1\n"
        "l2 F1\nr2 Insert\nstart Return\nselect Backspace\nup W\ndown S\nleft A\nright D\n";
    int i, ok;

    cur_src = s;
    cur.icons = 1;
    cur.script = 0;
    check("keys.map: no hints line is the controller", port_button_source_keys(&s, "") == 0 &&
                                                          port_button_source_keys(&s, "# keys-map\ncross Z\n") == 0);
    check("keys.map: hints controller stays the controller", port_button_source_keys(&s, "hints controller\ncross Z\n") == 0);
    check("keys.map: hints keyboard", port_button_source_keys(&s, "hints keyboard\n") == 1);
    port_button_source_keys(&s, "hints keyboard\ncross Z\ncircle X\n");
    cur_src = s;
    check("keys.map: a rebound key shows by its initial", strcmp(port_button_label(PORT_BUTTON_CONFIRM), "Z") == 0 &&
                                                              strcmp(port_button_label(PORT_BUTTON_BACK), "X") == 0);
    check("keys.map: the rows left out keep the defaults", strcmp(port_button_label(PORT_BUTTON_L1), "Q") == 0);
    port_button_source_keys(&s, "hints keyboard\nsquare Left Shift\ntriangle Right Shift\n");
    cur_src = s;
    check("keys.map: names with spaces: the initial, and two keys may share it",
          strcmp(port_button_label(PORT_BUTTON_CARD), "L") == 0 && strcmp(port_button_label(PORT_BUTTON_MENU), "R") == 0);
    port_button_source_keys(&s, all14);
    cur_src = s;
    ok = strcmp(port_button_label(PORT_BUTTON_CONFIRM), "S") == 0 && strcmp(port_button_label(PORT_BUTTON_BACK), "E") == 0 &&
         strcmp(port_button_label(PORT_BUTTON_CARD), "L") == 0 && strcmp(port_button_label(PORT_BUTTON_MENU), "R") == 0 &&
         strcmp(port_button_label(PORT_BUTTON_L1), "T") == 0 && strcmp(port_button_label(PORT_BUTTON_R1), "K") == 0 &&
         strcmp(port_button_label(PORT_BUTTON_L2), "F") == 0 && strcmp(port_button_label(PORT_BUTTON_R2), "I") == 0 &&
         strcmp(port_button_label(PORT_BUTTON_START), "R") == 0 && strcmp(port_button_label(PORT_BUTTON_SELECT), "B") == 0 &&
         strcmp(port_button_label(PORT_BUTTON_UP), "W") == 0 && strcmp(port_button_label(PORT_BUTTON_DOWN), "S") == 0 &&
         strcmp(port_button_label(PORT_BUTTON_LEFT), "A") == 0 && strcmp(port_button_label(PORT_BUTTON_RIGHT), "D") == 0;
    check("keys.map: all the keys changed", ok);
    port_button_source_keys(&s, "hints keyboard\ncross 1\ncircle F12\nsquare \n");
    cur_src = s;
    check("keys.map: a digit key, a function key, a row with no name keeps the default",
          strcmp(port_button_label(PORT_BUTTON_CONFIRM), "1") == 0 && strcmp(port_button_label(PORT_BUTTON_BACK), "F") == 0 &&
              strcmp(port_button_label(PORT_BUTTON_CARD), "Z") == 0);
    check("keys.map: a digit key is one glyph in the font", text_is(PORT_BUTTON_CONFIRM, (const unsigned char *)"\x05"));
    port_button_source_keys(&s, "hints keyboard\r\ncross Q\r\n   \n\n\ngarbage line here\nnotabutton Z\n\tcircle\tK\n"
                                "cross\ncircle\r\n");
    cur_src = s;
    check("keys.map: CRLF, blanks, garbage and an unknown button are skipped; a tab-separated row is read",
          strcmp(port_button_label(PORT_BUTTON_CONFIRM), "Q") == 0 && strcmp(port_button_label(PORT_BUTTON_BACK), "K") == 0);
    port_button_source_keys(&s, "hints keyboard\ncross `\ncircle \xC3\xA9\n");
    cur_src = s;
    check("keys.map: a key whose name starts with a symbol is shown as ?",
          strcmp(port_button_label(PORT_BUTTON_CONFIRM), "?") == 0 && strcmp(port_button_label(PORT_BUTTON_BACK), "?") == 0);
    {
        char big[4000];

        memset(big, 'x', sizeof(big) - 1);
        big[sizeof(big) - 1] = 0;
        memcpy(big, "hints keyboard\ncross ", 21);
        check("keys.map: a line longer than the buffer does not overflow or crash", port_button_source_keys(&s, big) == 1);
    }
    for (i = 0; i < 3; i++) {
        port_button_source_keys(&s, "hints keyboard\ncross Z\n");
    }
    check("keys.map: read again, the same", port_button_source_keys(&s, "hints keyboard\ncross Z\n") == 1);

    /* the battle menu puts an action where the pad.map put the button; the key on the chip there is that button's */
    {
        static PortButtonSource pad, keys;
        unsigned char t[8];

        port_button_source_pad_map(&pad, "cross east A\ncircle south B\nsquare west Y\ntriangle north X\n");
        port_button_source_keys(&keys, "hints keyboard\n");
        port_button_source_keys_follow(&keys, &pad);
        cur_src = keys;
        port_button_place_text(13, t, sizeof(t)); /* east: where the cross is */
        check("keyboard chips follow the pad.map: the cross (key X) at east", t[0] == 0x25 && t[1] == 0);
        port_button_place_text(14, t, sizeof(t)); /* south: the circle */
        check("keyboard chips follow the pad.map: the circle (key C) at south", t[0] == 0x10 && t[1] == 0);
        port_button_source_keys(&keys, "hints keyboard\n");
        cur_src = keys;
        port_button_place_text(13, t, sizeof(t));
        check("without following, the keyboard's chips sit at the factory places (the old mistake)", t[0] == 0x10);
    }
}

static void tables(void) {
    int a, ok = 1;

    check("the rotation: CONFIRM is the cross row (14) and the game's bit 13",
          port_button_row(PORT_BUTTON_CONFIRM) == 14 && port_button_game_bit(PORT_BUTTON_CONFIRM) == 13);
    check("the rotation: BACK is the circle row (13) and the game's bit 14",
          port_button_row(PORT_BUTTON_BACK) == 13 && port_button_game_bit(PORT_BUTTON_BACK) == 14);
    check("MENU and CARD: triangle and square, the same bit both ways",
          port_button_row(PORT_BUTTON_MENU) == 12 && port_button_game_bit(PORT_BUTTON_MENU) == 12 &&
              port_button_row(PORT_BUTTON_CARD) == 15 && port_button_game_bit(PORT_BUTTON_CARD) == 15);
    check("TAB and PAGE actions share L1/R1 rows (10/11) and bits (10/11)",
          port_button_row(PORT_BUTTON_TAB_PREV) == 10 && port_button_game_bit(PORT_BUTTON_TAB_PREV) == 10 &&
              port_button_row(PORT_BUTTON_TAB_NEXT) == 11 && port_button_game_bit(PORT_BUTTON_TAB_NEXT) == 11 &&
              port_button_row(PORT_BUTTON_PAGE_PREV) == 10 && port_button_game_bit(PORT_BUTTON_PAGE_PREV) == 10 &&
              port_button_row(PORT_BUTTON_PAGE_NEXT) == 11 && port_button_game_bit(PORT_BUTTON_PAGE_NEXT) == 11);
    for (a = 0; a < PORT_BUTTON_COUNT; a++) {
        int row = port_button_row((PortButton)a);
        if (a >= PORT_BUTTON_TAB_PREV) {
            ok &= port_button_of_row(row) == (row == 10 ? PORT_BUTTON_L1 : PORT_BUTTON_R1);
        } else {
            ok &= a == PORT_BUTTON_TURBO ? row == -1 : port_button_of_row(row) == a;
        }
    }
    check("every base action but TURBO has a unique row; TAB/PAGE resolve back to L1/R1", ok);
    check("out of range: -1, empty, '?'", port_button_row((PortButton)99) == -1 && port_button_of_row(1) == -1 &&
                                              port_button_label((PortButton)99)[0] == 0 &&
                                              strcmp(port_button_name((PortButton)-1), "?") == 0);
    check("unknown layout: 0, no letters", port_button_source_layout(&cur_src, "sega") == 0 && cur_src.letter[14] == 0);
}

/* Every sheet case, every action, every form: no overrun of a small buffer, always NUL-ended, never empty. */
static void invariants(void) {
    PortButtonSource s;
    PortButtonCtx c;
    int i, a, cap, ok = 1, script;

    for (i = 0; port_button_sheet_case(i, &s, &c) != NULL; i++) {
        for (script = 0; script < 2; script++) {
            c.script = script;
            for (a = 0; a < PORT_BUTTON_COUNT; a++) {
                unsigned char t[PORT_BUTTON_TEXT + 4];
                char l[PORT_BUTTON_LABEL + 4];
                int n;

                memset(t, 0xEE, sizeof(t));
                n = port_button_text_in(&c, (PortButton)a, t, PORT_BUTTON_TEXT);
                ok &= n > 0 && n < PORT_BUTTON_TEXT && t[n] == 0 && t[PORT_BUTTON_TEXT] == 0xEE;
                n = port_button_label_in(&c, (PortButton)a, l, PORT_BUTTON_LABEL);
                ok &= n > 0 && (int)strlen(l) == n;
                ok &= port_button_mini_in(&c, (PortButton)a) > ' ';
                for (cap = 0; cap < 4; cap++) { /* a too small buffer: nothing past it */
                    memset(t, 0xEE, sizeof(t));
                    port_button_text_in(&c, (PortButton)a, t, cap);
                    ok &= t[cap] == 0xEE && (cap == 0 || memchr(t, 0, (size_t)cap) != NULL);
                }
            }
        }
    }
    check("every sheet case: texts NUL-ended within PORT_BUTTON_TEXT and small caps, labels and minis non-empty", ok);
}

static void sheet(void) {
    static const PortButton shown[] = { PORT_BUTTON_CONFIRM, PORT_BUTTON_BACK, PORT_BUTTON_MENU, PORT_BUTTON_CARD,
                                        PORT_BUTTON_L1,      PORT_BUTTON_R1 };
    PortButtonSource s;
    PortButtonCtx c;
    const char *title;
    size_t k;
    int i;

    port_button_dump_sheet(stdout);
    printf("\n== matrix: drawn text | label | mini\n%-40s", "case");
    for (k = 0; k < sizeof(shown) / sizeof(shown[0]); k++) {
        printf(" %-12s", port_button_name(shown[k]));
    }
    printf("\n");
    for (i = 0; (title = port_button_sheet_case(i, &s, &c)) != NULL; i++) {
        PortButtonSource keep = s;

        cur_src = keep;
        cur.icons = c.icons;
        cur.script = 0;
        printf("%-40.40s", title);
        for (k = 0; k < sizeof(shown) / sizeof(shown[0]); k++) {
            unsigned char t[PORT_BUTTON_TEXT];
            char cell[40], d[16];
            int n = 0;
            const unsigned char *p;

            port_button_text(shown[k], t, sizeof(t));
            for (p = t, d[0] = 0; *p != 0 && n < 10; p++) {
                if (*p == 1 && p[1] != 0) {
                    int g = drawn(p[1]);
                    n += snprintf(d + n, sizeof(d) - (size_t)n, "%s", g > 0 ? (char[2]){ (char)g, 0 }
                                                                     : g == -0x1B ? "(x)" : g == -0x2F ? "(o)"
                                                                     : g == -0x32 ? "(sq)" : g == -0x34 ? "(tri)" : "(?)");
                    p++;
                } else {
                    d[n++] = *p >= 4 && *p <= 0x0D ? (char)('0' + *p - 4) : (char)('A' + *p - 0x0E);
                    d[n] = 0;
                }
            }
            snprintf(cell, sizeof(cell), "%s|%s|%c", d, port_button_label(shown[k]), port_button_mini(shown[k]));
            printf(" %-12s", cell);
        }
        printf("\n");
    }
}

static void tab_and_expand(void) {
    static const unsigned char sample[] = {
        0x01, PORT_BUTTON_TOK_TAB_PREV, 0x01, 0x0F, 0x01, PORT_BUTTON_TOK_TAB_NEXT, 0x02, 0x01, 0x01, 0x34, 0x00,
    };
    static const unsigned char want_pad[] = {
        0x19, 0x05, 0x01, 0x0F, 0x1F, 0x05, 0x02, 0x01, 0x01, 0x34, 0x00,
    };
    static const unsigned char want_kb[] = {
        0x1E, 0x01, 0x0F, 0x12, 0x02, 0x01, 0x01, 0x34, 0x00,
    };
    static const unsigned char want_custom_kb[] = {
        0x21, 0x01, 0x0F, 0x18, 0x02, 0x01, 0x01, 0x34, 0x00,
    };
    unsigned char out[32];
    int cap, ok = 1;

    port_button_source_layout(&cur_src, "xbox");
    cur.icons = 1;
    cur.script = 0;
    check("TAB and PAGE labels match L1/R1 on gamepad",
          strcmp(port_button_label(PORT_BUTTON_TAB_PREV), "L1") == 0 &&
              strcmp(port_button_label(PORT_BUTTON_TAB_NEXT), "R1") == 0 &&
              strcmp(port_button_label(PORT_BUTTON_PAGE_PREV), "L1") == 0 &&
              strcmp(port_button_label(PORT_BUTTON_PAGE_NEXT), "R1") == 0);
    port_button_expand(sample, out, sizeof(out));
    check("port_button_expand: gamepad expands TAB tokens to L1/R1 and preserves <1> and face symbols",
          memcmp(out, want_pad, sizeof(want_pad)) == 0);

    port_button_source_keyboard(&cur_src);
    check("TAB and PAGE labels follow default keyboard (Q/E)",
          strcmp(port_button_label(PORT_BUTTON_TAB_PREV), "Q") == 0 &&
              strcmp(port_button_label(PORT_BUTTON_TAB_NEXT), "E") == 0 &&
              strcmp(port_button_label(PORT_BUTTON_PAGE_PREV), "Q") == 0 &&
              strcmp(port_button_label(PORT_BUTTON_PAGE_NEXT), "E") == 0);
    port_button_expand(sample, out, sizeof(out));
    check("port_button_expand: keyboard expands TAB tokens to Q/E",
          memcmp(out, want_kb, sizeof(want_kb)) == 0);

    port_button_source_keys(&cur_src, "hints keyboard\nl1 T\nr1 K\n");
    port_button_expand(sample, out, sizeof(out));
    check("port_button_expand: custom keys.map expands TAB tokens to T/K",
          memcmp(out, want_custom_kb, sizeof(want_custom_kb)) == 0);

    port_button_source_pad_map(&cur_src, "l1 south L\nr1 east R\n");
    check("TAB/PAGE follow pad.map remaps on L1/R1",
          strcmp(port_button_label(PORT_BUTTON_TAB_PREV), "X") == 0 &&
              strcmp(port_button_label(PORT_BUTTON_TAB_NEXT), "O") == 0 &&
              strcmp(port_button_label(PORT_BUTTON_TAB_PREV), port_button_label(PORT_BUTTON_L1)) == 0 &&
              strcmp(port_button_label(PORT_BUTTON_TAB_NEXT), port_button_label(PORT_BUTTON_R1)) == 0);

    for (cap = 0; cap < 6; cap++) {
        memset(out, 0xEE, sizeof(out));
        port_button_expand(sample, out, cap);
        ok &= out[cap] == 0xEE && (cap == 0 || memchr(out, 0, (size_t)cap) != NULL);
    }
    check("port_button_expand: small buffers never overrun and stay NUL-terminated", ok);
}

int main(int argc, char **argv) {
    char pm[512];

    if (argc > 1 && strcmp(argv[1], "--sheet") == 0) {
        port_button_source_layout(&cur_src, "xbox");
        sheet();
        return 0;
    }
    tables();

    launcher_pad_map(pm, sizeof(pm), LG_LAYOUT_XBOX, default_codes);
    equivalence("launcher XBOX", pm, 1, 0);
    equivalence("launcher XBOX, icons off", pm, 0, 0);
    equivalence("launcher XBOX, script", pm, 1, 1);
    launcher_pad_map(pm, sizeof(pm), LG_LAYOUT_NINTENDO, default_codes);
    equivalence("launcher NINTENDO", pm, 1, 0);
    launcher_pad_map(pm, sizeof(pm), LG_LAYOUT_NINTENDO, east_codes);
    equivalence("launcher NINTENDO, confirm moved east", pm, 1, 0);
    launcher_pad_map(pm, sizeof(pm), LG_LAYOUT_PS1, default_codes);
    equivalence("launcher PS1", pm, 1, 0);
    equivalence("launcher PS1, icons off", pm, 0, 0);
    equivalence("launcher PS1, script", pm, 1, 1);
    equivalence("no pad.map (labels and chips: Xbox as before)", NULL, 1, 0);

    layouts();
    no_pad_map();
    icons_off();
    custom();
    keyboard();
    keys_map();
    tab_and_expand();
    invariants();
    printf("port_button: %s\n", failures ? "FAIL" : "pass");
    return failures ? 1 : 0;
}
