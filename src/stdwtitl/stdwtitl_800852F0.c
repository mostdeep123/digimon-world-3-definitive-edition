#include "common.h"
#include "object.h"
#include "gfx.h"
#include "cdload.h"
#include "sound.h"
#include "pad.h"
#include "records.h"
#include "gamestate.h"
#include "stdwtitl.h"

/* A position of stdwtitl_menu_positions. */
typedef struct StdwtitlMenuPos {
    /* 0x0 */ s32 x;
    /* 0x4 */ s32 y;
} StdwtitlMenuPos; /* size 0x8 */

extern StdwtitlMenuPos stdwtitl_menu_positions[3]; /* the two choices, then "press start" */
extern u8 stdwtitl_menu_sprites[7][4];     /* per language: sprites of "press start" and the choices */

void stdwtitl_menu_draw(StdwtitlMenu *obj) {
    Sprite spr;

    if (obj->cursor_shown != 0) {
        sprite_init(&spr);
        spr.set_layer_id(obj->layer_id, 0);
        spr.set_vram_pos(0x280, 0x100);
        spr.set_palette(obj->blink);
        spr.draw(cdload_module.get_subfile_by_id(stdwtitl_module.bank), 7, stdwtitl_menu_positions[obj->cursor].x,
                   stdwtitl_menu_positions[obj->cursor].y - 1);
    }
    if (obj->is_open == 0) {
        sprite_init(&spr);
        spr.set_layer_id(obj->layer_id, 0);
        spr.set_vram_pos(0x280, 0x100);
        spr.set_palette(obj->cursor != 2);
        spr.draw(cdload_module.get_subfile_by_id(stdwtitl_module.bank), stdwtitl_menu_sprites[records_language][0], 0x4F, 0xA6);
    } else {
        sprite_init(&spr);
        spr.set_layer_id(obj->layer_id, 0);
        spr.set_vram_pos(0x280, 0x100);
        spr.set_palette(obj->cursor != 0);
        spr.draw(cdload_module.get_subfile_by_id(stdwtitl_module.bank), stdwtitl_menu_sprites[records_language][1], obj->choice1_x,
                   obj->choice1_y);
        sprite_init(&spr);
        spr.set_layer_id(obj->layer_id, 0);
        spr.set_vram_pos(0x280, 0x100);
        spr.set_palette(obj->cursor != 1);
        spr.draw(cdload_module.get_subfile_by_id(stdwtitl_module.bank), stdwtitl_menu_sprites[records_language][2], obj->choice2_x,
                   obj->choice2_y);
    }
}

#ifdef PC_PORT
/* New Game's difficulty question (Hard Mode: a party of two; port/game/definitive.c). Asked between the title's choice
 * and the new game, on a panel under the logo: the question, the two answers as cards side by side (a name, two lines
 * on what it means) and, under them, a remark on the one chosen (the easy one gets teased). Then, on the same panel,
 * who the hero is (Girls Power). The title has no message font (its windows draw nothing here), so the words are the
 * callouts' polygon letters (def_poly_text). Their sizes were picked on a TV: nothing under 10 pixels of the 240, and
 * what is not chosen stays light enough to read. Any direction moves, circle confirms, cross goes back a question. Not
 * asked in a replay script. */
#define DIFF_X 14
#define DIFF_Y 138 /* under the logo; over the copyright lines while it is up */
#define DIFF_W 292
#define DIFF_H 101
#define DIFF_CARD_Y (DIFF_Y + 23)
#define DIFF_CARD_W 136
#define DIFF_CARD_H 54
#define DIFF_CARD_DX 144
#define DIFF_PAD 8
#define DIFF_TITLE_SIZE 176 /* 8.8 of the 16-pixel letters */
#define DIFF_NAME_SIZE 256
#define DIFF_LINE_SIZE 160
#define DIFF_TEASE_SIZE 160
static s32 diff_cursor; /* 0 easy, 1 hard */
s32 stdwtitl_question_open; /* the copyright lines (stdwtitl_glow_draw) give the panel their place */
static s32 diff_ticks;

/* A flat quad on the title's layer: abr -1 opaque, else that blend (1 adds, 2 subtracts). */
static void stdwtitl_diff_quad(StdwtitlMenu *obj, s32 x, s32 y, s32 w, s32 h, s32 abr, u8 r, u8 g, u8 b) {
    GfxLayer *layer = gfx_module.funcs.get_layer(obj->layer_id);
    POLY_F4 *poly = gfx_module.funcs.get_packet();
    DR_TPAGE *tpage = (DR_TPAGE *)(poly + 1);
    u32 *ot = layer->get_ot_entry(layer, 0);

    setPolyF4(poly);
    setSemiTrans(poly, abr >= 0);
    setRGB0(poly, r, g, b);
    setXY4(poly, x, y, x + w, y, x, y + h, x + w, y + h);
    addPrim(ot, poly);
    if (abr < 0) {
        gfx_module.funcs.set_packet(poly + 1);
        return;
    }
    SetDrawTPage(tpage, 0, 1, getTPage(1, abr, 0, 0));
    addPrim(ot, tpage);
    gfx_module.funcs.set_packet(tpage + 1);
}

/* A line of text with its dark edge (queued after it: under it), shrunk until it fits max_w (0: any width); centred
 * on x when centre is set. */
static void stdwtitl_diff_text(StdwtitlMenu *obj, s32 x, s32 y, s32 size, s32 max_w, s32 centre, const char *text,
                               const u8 *rgb) {
    static const u8 edge[3] = { 4, 6, 24 };
    GfxLayer *layer = gfx_module.funcs.get_layer(obj->layer_id);
    s32 w = def_poly_text_width(size, text);

    while (max_w > 0 && w > max_w && size > 112) {
        size -= 8;
        w = def_poly_text_width(size, text);
    }
    if (centre) {
        x -= w / 2;
    }
    def_poly_text(layer, 0, x, y, size, text, rgb);
    def_poly_text(layer, 0, x + 1, y + 1, size, text, edge);
}

/* A question of the panel: its title, two answers (a name, two lines under it, the answer's colour) and the remark
 * under them for each. */
typedef struct StdwtitlQuestion {
    const char *title;
    const char *names[2];
    const char *lines[2][2];
    const char *tease[2];
    u8 colour[2][3];
} StdwtitlQuestion;

#include <stdio.h>
#include "port/game/definitive.h"

static const StdwtitlQuestion stdwtitl_q_difficulty = {
    "CHOOSE YOUR FATE!", { "EASY", "HARD" }, { { "3 DIGIMON", "THE CLASSIC PARTY" }, { "2 DIGIMON", "NO THIRD WHEEL" } },
    { "AWW! WANT A BLANKET TOO?", "NOW WE ARE TALKING!" }, { { 96, 200, 255 }, { 255, 88, 64 } },
};
#define Q_COLOURS_DIFF { { 96, 200, 255 }, { 255, 88, 64 } }
#define Q_COLOURS_HERO { { 255, 128, 184 }, { 104, 168, 255 } }
/* The other languages (def_lang 1..5: pt, fr, de, it, es). The letters are capitals without an apostrophe or ¿ ¡ (the
 * callout font has neither; ß is written SS). */
static const StdwtitlQuestion stdwtitl_q_difficulty_l[5] = {
    { "ESCOLHA SEU DESTINO!", { "FÁCIL", "DIFÍCIL" }, { { "3 DIGIMON", "O TIME CLÁSSICO" }, { "2 DIGIMON", "MODO DUPLA" } },
      { "QUER UM COBERTOR TAMBÉM?", "AGORA SIM!" }, Q_COLOURS_DIFF },
    { "CHOISIS TON DESTIN!", { "FACILE", "DIFFICILE" }, { { "3 DIGIMON", "ÉQUIPE CLASSIQUE" }, { "2 DIGIMON", "EN DUO" } },
      { "ET UNE COUVERTURE AUSSI?", "ENFIN DU SÉRIEUX!" }, Q_COLOURS_DIFF },
    { "WÄHLE DEIN SCHICKSAL!", { "LEICHT", "SCHWER" }, { { "3 DIGIMON", "DAS KLASSISCHE TEAM" }, { "2 DIGIMON", "NUR ZU ZWEIT" } },
      { "AUCH NOCH EINE DECKE?", "JETZT WIRD ES ERNST!" }, Q_COLOURS_DIFF },
    { "SCEGLI IL TUO DESTINO!", { "FACILE", "DIFFICILE" }, { { "3 DIGIMON", "LA SQUADRA CLASSICA" }, { "2 DIGIMON", "IN DUE" } },
      { "VUOI ANCHE UNA COPERTA?", "ORA CI SIAMO!" }, Q_COLOURS_DIFF },
    { "ELIGE TU DESTINO!", { "FÁCIL", "DIFÍCIL" }, { { "3 DIGIMON", "EL EQUIPO CLÁSICO" }, { "2 DIGIMON", "SOLO DOS" } },
      { "QUIERES UNA MANTITA?", "AHORA SÍ!" }, Q_COLOURS_DIFF },
};
/* Girls Power (port/game/girls_power.c): who the hero is. Kail first: the question exists for her. */
static const StdwtitlQuestion stdwtitl_q_hero = {
    "CHOOSE YOUR HERO!", { "KAIL", "JUNIOR" }, { { "GIRLS POWER", "A NEW HEROINE" }, { "THE ORIGINAL", "AS IN 2003" } },
    { "GIRLS RULE THE WORLD!", "OLD SCHOOL IS GOLD!" }, Q_COLOURS_HERO,
};
static const StdwtitlQuestion stdwtitl_q_hero_l[5] = {
    { "ESCOLHA SEU HERÓI!", { "KAIL", "JUNIOR" }, { { "GAROTAS NO PODER", "UMA NOVA HEROÍNA" }, { "O CLÁSSICO", "COMO EM 2003" } },
      { "AS GAROTAS MANDAM!", "RAIZ É OUTRO NÍVEL!" }, Q_COLOURS_HERO },
    { "CHOISIS TON HÉROS!", { "KAIL", "JUNIOR" }, { { "GIRLS POWER", "UNE NOUVELLE HÉROÏNE" }, { "LE CLASSIQUE", "COMME EN 2003" } },
      { "LES FILLES FONT LA LOI!", "LA VIEILLE ÉCOLE FAIT LOI!" }, Q_COLOURS_HERO },
    { "WÄHLE DEINEN HELDEN!", { "KAIL", "JUNIOR" }, { { "GIRLS POWER", "EINE NEUE HELDIN" }, { "DAS ORIGINAL", "WIE 2003" } },
      { "MÄDELS REGIEREN DIE WELT!", "ALTE SCHULE IST GOLD!" }, Q_COLOURS_HERO },
    { "SCEGLI IL TUO EROE!", { "KAIL", "JUNIOR" }, { { "GIRLS POWER", "UNA NUOVA EROINA" }, { "IL CLASSICO", "COME NEL 2003" } },
      { "LE RAGAZZE COMANDANO!", "LA VECCHIA SCUOLA VINCE!" }, Q_COLOURS_HERO },
    { "ELIGE A TU HÉROE!", { "KAIL", "JUNIOR" }, { { "GIRLS POWER", "UNA NUEVA HEROÍNA" }, { "EL ORIGINAL", "COMO EN 2003" } },
      { "LAS CHICAS MANDAN!", "LO CLÁSICO ES ORO!" }, Q_COLOURS_HERO },
};
static s32 hero_cursor; /* 0 Kail, 1 Junior */
static s32 notice_ticks;
#define NOTICE_HOLD_FRAMES 420 /* 7 seconds at 60 Hz */

typedef struct StdwtitlNotice {
    const char *title;
    const char *tag;
    const char *lines[3];
    const char *wait_fmt;
    const char *ready;
} StdwtitlNotice;

static const StdwtitlNotice stdwtitl_notice_en = {
    "YOUR CHOICES MATTER!",
    NULL,
    {
        "DECISIONS SHAPE DIALOGUE, BONDS, AND BATTLES.",
        "NPCS WITH ... BUBBLES MOVE ON WITHOUT YOU!",
        "TAKE YOUR TIME AND EXPLORE THE CAMPAIGN.",
    },
    "PLEASE READ... %DS",
    "PRESS CONFIRM TO CONTINUE",
};

static const StdwtitlNotice stdwtitl_notice_l[5] = {
    {
        "SUAS ESCOLHAS IMPORTAM!",
        NULL,
        {
            "SUAS DECISÕES MOLDAM DIÁLOGOS, VÍNCULOS E LUTAS.",
            "NPCS COM BALÃO ... SEGUEM A VIDA SEM VOCÊ!",
            "EXPLORE COM CALMA E APROVEITE A CAMPANHA.",
        },
        "AGUARDE %DS...",
        "CONFIRME PARA CONTINUAR",
    },
    {
        "VOS CHOIX COMPTENT!",
        NULL,
        {
            "VOS DÉCISIONS FAÇONNENT LIENS ET COMBATS.",
            "LES PNJ ... AVANCENT MÊME SANS VOUS!",
            "PRENEZ LE TEMPS D EXPLORER LA CAMPAGNE.",
        },
        "PATIENTEZ... %DS",
        "CONFIRMER POUR CONTINUER",
    },
    {
        "DEINE WAHL ZÄHLT!",
        NULL,
        {
            "ENTSCHEIDUNGEN PRÄGEN BANDE UND KÄMPFE.",
            "NPCS MIT ... GEHEN AUCH OHNE DICH WEITER!",
            "NIMM DIR ZEIT FÜR DIE KAMPAGNE.",
        },
        "BITTE LESEN... %DS",
        "BESTÄTIGEN FÜR WEITER",
    },
    {
        "LE TUE SCELTE CONTANO!",
        NULL,
        {
            "LE DECISIONI PLASMANO LEGAMI E BATTAGLIE.",
            "GLI NPC ... VANNO AVANTI ANCHE SENZA DI TE!",
            "GODITI CON CALMA LA CAMPAGNA.",
        },
        "ATTENDI %DS...",
        "CONFERMA PER CONTINUARE",
    },
    {
        "TUS DECISIONES IMPORTAN!",
        NULL,
        {
            "TUS ACTOS MOLDEAN DIÁLOGOS, VÍNCULOS Y LUCHAS.",
            "LOS NPC ... SIGUEN SU VIDA SIN TI!",
            "EXPLORA CON CALMA Y DISFRUTA LA CAMPAÑA.",
        },
        "ESPERA %DS...",
        "CONFIRMA PARA CONTINUAR",
    },
};

static const StdwtitlNotice stdwtitl_notice2_en = {
    "STORY AND CONSEQUENCES!",
    "STYLE: 80S/90S ANIME",
    {
        "WRITTEN AND REVISED IN BRAZILIAN PORTUGUESE.",
        "OTHER LANGUAGES ARE DIRECT TRANSLATIONS.",
        "CHOICES ARE REMEMBERED AND SHIFT DIFFICULTY!",
    },
    "PLEASE READ... %DS",
    "PRESS CONFIRM TO BEGIN",
};

static const StdwtitlNotice stdwtitl_notice2_l[5] = {
    {
        "ROTEIRO E CONSEQUÊNCIAS!",
        "ESTILO: ANIME 80/90",
        {
            "ESCRITO E REVISADO EM PT-BR.",
            "OUTROS IDIOMAS FORAM TRADUZIDOS DIRETO.",
            "CADA ESCOLHA É LEMBRADA E MUDA A DIFICULDADE!",
        },
        "AGUARDE %DS...",
        "CONFIRME PARA COMEÇAR",
    },
    {
        "RÉCIT ET CONSÉQUENCES!",
        "STYLE: ANIME 80/90",
        {
            "ÉCRIT ET RÉVISÉ EN PORTUGAIS BRÉSILIEN.",
            "LES AUTRES LANGUES SONT TRADUITES DIRECTEMENT.",
            "CHAQUE CHOIX RESTE ET CHANGE LA DIFFICULTÉ!",
        },
        "PATIENTEZ... %DS",
        "CONFIRMER POUR COMMENCER",
    },
    {
        "STORY UND FOLGEN!",
        "STIL: 80ER/90ER ANIME",
        {
            "VERFASST UND GEPRÜFT IN PT-BR.",
            "ANDERE SPRACHEN SIND DIREKT ÜBERSETZT.",
            "JEDE WAHL BLEIBT UND ÄNDERT DIE SCHWIERIGKEIT!",
        },
        "BITTE LESEN... %DS",
        "BESTÄTIGEN ZUM START",
    },
    {
        "STORIA E CONSEGUENZE!",
        "STILE: ANIME 80/90",
        {
            "SCRITTO E RIVISTO IN PORTOGHESE BRASILIANO.",
            "LE ALTRE LINGUE SONO TRADUZIONI DIRETTE.",
            "OGNI SCELTA RESTA E CAMBIA LA DIFFICOLTÀ!",
        },
        "ATTENDI %DS...",
        "CONFERMA PER INIZIARE",
    },
    {
        "HISTORIA Y CONSECUENCIAS!",
        "ESTILO: ANIME 80/90",
        {
            "ESCRITO Y REVISADO EN PORTUGUÉS BRASILEÑO.",
            "OTROS IDIOMAS SON TRADUCCIONES DIRECTAS.",
            "CADA ELECCIÓN CUENTA Y CAMBIA LA DIFICULTAD!",
        },
        "ESPERA %DS...",
        "CONFIRMA PARA EMPEZAR",
    },
};

static void stdwtitl_skew_quad(StdwtitlMenu *obj, s32 x, s32 y, s32 w, s32 h, s32 skew, u8 r, u8 g, u8 b) {
    GfxLayer *layer = gfx_module.funcs.get_layer(obj->layer_id);
    POLY_F4 *poly = gfx_module.funcs.get_packet();
    u32 *ot = layer->get_ot_entry(layer, 0);

    setPolyF4(poly);
    setRGB0(poly, r, g, b);
    setXY4(poly, x + skew, y, x + w + skew, y, x, y + h, x + w, y + h);
    addPrim(ot, poly);
    gfx_module.funcs.set_packet(poly + 1);
}

static s32 stdwtitl_notice(StdwtitlMenu *obj, const StdwtitlNotice *en, const StdwtitlNotice *l) {
    static const u8 gold[3] = { 255, 212, 72 }, white[3] = { 242, 246, 255 },
                    cyan[3] = { 120, 224, 255 }, muted[3] = { 172, 180, 206 },
                    ready_col[3] = { 112, 245, 160 };
    const StdwtitlNotice *n = (def_lang() > 0 && def_lang() <= 5) ? &l[def_lang() - 1] : en;
    s32 i, rem, bar_w, fill_w, line_y0, line_step, line_size;
    char foot[40];

    notice_ticks++;
    stdwtitl_question_open = 1;

    stdwtitl_diff_text(obj, DIFF_X + DIFF_W / 2, DIFF_Y + 5, DIFF_TITLE_SIZE, DIFF_W - 16, 1, n->title, gold);
    if (n->tag != NULL) {
        s32 tw = def_poly_text_width(120, n->tag) + 18;
        s32 tx = DIFF_X + (DIFF_W - tw) / 2;
        s32 ty = DIFF_Y + 20;

        stdwtitl_diff_text(obj, DIFF_X + DIFF_W / 2 + 2, ty + 2, 120, DIFF_W - 36, 1, n->tag, white);
        stdwtitl_skew_quad(obj, tx, ty, tw, 12, 5, 216, 36, 62);
        stdwtitl_skew_quad(obj, tx - 1, ty - 1, tw + 2, 14, 5, 248, 248, 255);
        stdwtitl_skew_quad(obj, tx + 2, ty + 2, tw + 1, 13, 5, 12, 12, 22);
        line_y0 = DIFF_Y + 37;
        line_step = 13;
        line_size = 136;
    } else {
        line_y0 = DIFF_Y + 28;
        line_step = 16;
        line_size = 144;
    }
    for (i = 0; i < 3; i++) {
        stdwtitl_diff_text(obj, DIFF_X + DIFF_W / 2, line_y0 + i * line_step, line_size, DIFF_W - 18, 1, n->lines[i],
                           i == 1 ? cyan : white);
    }

    bar_w = DIFF_W - 36;
    fill_w = notice_ticks >= NOTICE_HOLD_FRAMES ? bar_w : (notice_ticks * bar_w) / NOTICE_HOLD_FRAMES;
    if (notice_ticks < NOTICE_HOLD_FRAMES) {
        rem = (NOTICE_HOLD_FRAMES - notice_ticks + 59) / 60;
        if (rem < 1) rem = 1;
        snprintf(foot, sizeof(foot), n->wait_fmt, (int)rem);
        stdwtitl_diff_text(obj, DIFF_X + DIFF_W / 2, DIFF_Y + DIFF_H - 18, 152, DIFF_W - 16, 1, foot, muted);
        stdwtitl_diff_quad(obj, DIFF_X + 18, DIFF_Y + DIFF_H - 24, fill_w, 3, -1, 255, 200, 72);
    } else {
        s32 pulse = ((notice_ticks & 31) < 16);
        stdwtitl_diff_text(obj, DIFF_X + DIFF_W / 2, DIFF_Y + DIFF_H - 18, 152, DIFF_W - 16, 1, n->ready,
                           pulse ? ready_col : white);
        stdwtitl_diff_quad(obj, DIFF_X + 18, DIFF_Y + DIFF_H - 24, bar_w, 3, -1, 96, 235, 148);
    }
    stdwtitl_diff_quad(obj, DIFF_X + 18, DIFF_Y + DIFF_H - 24, bar_w, 3, -1, 28, 36, 60);

    stdwtitl_diff_quad(obj, DIFF_X, DIFF_Y, DIFF_W, 1, 1, 240, 190, 70);
    stdwtitl_diff_quad(obj, DIFF_X, DIFF_Y + DIFF_H - 1, DIFF_W, 1, 1, 240, 190, 70);
    stdwtitl_diff_quad(obj, DIFF_X, DIFF_Y + 1, 1, DIFF_H - 2, 1, 240, 190, 70);
    stdwtitl_diff_quad(obj, DIFF_X + DIFF_W - 1, DIFF_Y + 1, 1, DIFF_H - 2, 1, 240, 190, 70);
    stdwtitl_diff_quad(obj, DIFF_X, DIFF_Y, DIFF_W, DIFF_H, 2, 235, 228, 190);

    if (notice_ticks >= NOTICE_HOLD_FRAMES && PAD_PRESSED(13)) {
        sound_module.play(0x8004503C);
        return 1;
    }
    if (PAD_PRESSED(14)) {
        sound_module.play(0x800450BD);
        return -1;
    }
    return 0;
}

/* One frame of a question: 0 while it is open, 1 confirmed (*cursor), -1 cancelled. Everything is queued front to
 * back: the words, the cards (a frame, then its fill), the panel's lines, then its dark fill. */
static s32 stdwtitl_question(StdwtitlMenu *obj, const StdwtitlQuestion *q, s32 *cursor) {
    static const u8 white[3] = { 255, 255, 255 }, name_off[3] = { 176, 182, 206 }, line_off[3] = { 146, 152, 178 },
                    title[3] = { 255, 212, 72 };
    s32 i, k;

    if (def_lang() > 0 && def_lang() <= 5) {
        if (q == &stdwtitl_q_difficulty) {
            q = &stdwtitl_q_difficulty_l[def_lang() - 1];
        } else if (q == &stdwtitl_q_hero) {
            q = &stdwtitl_q_hero_l[def_lang() - 1];
        }
    }

    diff_ticks++;
    stdwtitl_question_open = 1;
    stdwtitl_diff_text(obj, DIFF_X + DIFF_W / 2, DIFF_Y + 6, DIFF_TITLE_SIZE, DIFF_W - 16, 1, q->title, title);
    stdwtitl_diff_text(obj, DIFF_X + DIFF_W / 2, DIFF_CARD_Y + DIFF_CARD_H + 9, DIFF_TEASE_SIZE, DIFF_W - 16, 1,
                       q->tease[*cursor], q->colour[*cursor]);
    for (i = 0; i < 2; i++) {
        s32 x = DIFF_X + 4 + i * DIFF_CARD_DX;
        s32 on = *cursor == i;
        const u8 *c = q->colour[i];

        stdwtitl_diff_text(obj, x + DIFF_PAD, DIFF_CARD_Y + 6, DIFF_NAME_SIZE, DIFF_CARD_W - 2 * DIFF_PAD, 0, q->names[i],
                           on ? c : name_off);
        for (k = 0; k < 2; k++) {
            stdwtitl_diff_text(obj, x + DIFF_PAD, DIFF_CARD_Y + 27 + k * 15, DIFF_LINE_SIZE, DIFF_CARD_W - 2 * DIFF_PAD, 0,
                               q->lines[i][k], on ? white : line_off);
        }
        if (on) {
            /* the chosen card: its colour's frame, two pixels, breathing; a fill of the colour, dark */
            s32 glow = 160 + ((diff_ticks & 31) < 16 ? (diff_ticks & 15) : 15 - (diff_ticks & 15)) * 6;

            stdwtitl_diff_quad(obj, x + 2, DIFF_CARD_Y + 2, DIFF_CARD_W - 4, DIFF_CARD_H - 4, -1, c[0] / 5, c[1] / 5,
                               c[2] / 4 + 8);
            stdwtitl_diff_quad(obj, x, DIFF_CARD_Y, DIFF_CARD_W, DIFF_CARD_H, -1, c[0] * glow / 255, c[1] * glow / 255,
                               c[2] * glow / 255);
        } else {
            stdwtitl_diff_quad(obj, x + 1, DIFF_CARD_Y + 1, DIFF_CARD_W - 2, DIFF_CARD_H - 2, -1, 14, 18, 36);
            stdwtitl_diff_quad(obj, x, DIFF_CARD_Y, DIFF_CARD_W, DIFF_CARD_H, -1, 64, 72, 104);
        }
    }
    stdwtitl_diff_quad(obj, DIFF_X, DIFF_Y, DIFF_W, 1, 1, 60, 130, 230);
    stdwtitl_diff_quad(obj, DIFF_X, DIFF_Y + DIFF_H - 1, DIFF_W, 1, 1, 60, 130, 230);
    stdwtitl_diff_quad(obj, DIFF_X, DIFF_Y + 1, 1, DIFF_H - 2, 1, 60, 130, 230);
    stdwtitl_diff_quad(obj, DIFF_X + DIFF_W - 1, DIFF_Y + 1, 1, DIFF_H - 2, 1, 60, 130, 230);
    stdwtitl_diff_quad(obj, DIFF_X, DIFF_Y, DIFF_W, DIFF_H, 2, 235, 228, 190);
    /* any direction: the cards sit side by side, and the old panel's rows went up and down */
    if (PAD_PRESSED(4) || PAD_REPEAT(4) || PAD_PRESSED(5) || PAD_REPEAT(5) || PAD_PRESSED(6) || PAD_REPEAT(6) ||
        PAD_PRESSED(7) || PAD_REPEAT(7)) {
        *cursor = !*cursor;
        sound_module.play(0x8004513E);
    }
    if (PAD_PRESSED(13)) {
        sound_module.play(0x8004503C);
        return 1;
    }
    if (PAD_PRESSED(14)) {
        sound_module.play(0x800450BD);
        return -1;
    }
    return 0;
}
#endif

void stdwtitl_menu_update(StdwtitlMenu *obj) {
    switch (obj->base.state) {
    case OBJECT_STATE_INIT:
    default:
        if (obj->skip_start == 0) {
            obj->base.next_state(obj);
        } else {
            obj->base.set_state(obj, OBJECT_STATE_DONE);
        }
        obj->result = 0;
        break;
    case OBJECT_STATE_RUN:
        if (obj->base.step == 0) {
            break;
        }
        switch (obj->base.step) {
        case 1:
        default:
            if (obj->ticks++ >= 6) {
                obj->cursor = 2;
                obj->ticks = 0;
                obj->cursor_shown = 1;
                obj->base.next_step(obj);
            }
            break;
        case 2:
            /* The title prompt accepts Start or any face button across pad layouts. */
            if (PAD_PRESSED(3) || PAD_PRESSED(12) || PAD_PRESSED(13) || PAD_PRESSED(14) || PAD_PRESSED(15) ||
                (gamestate_data.funcs.get_map != NULL && gamestate_data.funcs.get_map() == 0xE00 &&
                 (PAD_HELD(3) || PAD_HELD(12) || PAD_HELD(13) || PAD_HELD(14) || PAD_HELD(15)))) {
                obj->base.next_step(obj);
                obj->ticks = 0;
                sound_module.play(0x8004503C);
                obj->blink = 0;
            }
            if (++obj->ticks >= 600) {
                obj->result = 3;
            }
            break;
        case 3:
            if ((++obj->ticks & 3) == 0) {
                obj->ticks = 0;
                if (++obj->blink >= 3) {
                    obj->base.next_step(obj);
                    obj->is_open = 1;
                    obj->choice1_x = obj->choice2_x = 0x4F;
                    obj->choice1_y = obj->choice2_y = 0xA6;
                    obj->blink = 0;
                    obj->cursor_shown = 0;
                    sound_module.play(0x8004113E);
                }
            }
            break;
        case 4:
            obj->choice1_x = (stdwtitl_menu_positions[0].x - 0x4F) * obj->ticks / 15 + 0x4F;
            obj->choice1_y = (stdwtitl_menu_positions[0].y - 0xA6) * obj->ticks / 15 + 0xA6;
            obj->choice2_x = (stdwtitl_menu_positions[1].x - 0x4F) * obj->ticks / 15 + 0x4F;
            obj->choice2_y = (stdwtitl_menu_positions[1].y - 0xA6) * obj->ticks / 15 + 0xA6;
            if (++obj->ticks >= 15) {
                obj->ticks = 0;
                obj->base.next_step(obj);
            }
            break;
        case 5:
            if (++obj->ticks >= 6) {
                obj->base.set_state(obj, OBJECT_STATE_DONE);
            }
            break;
        }
        stdwtitl_menu_draw(obj);
        break;
    case OBJECT_STATE_DONE:
        switch (obj->base.step) {
        case 0:
        default:
            obj->is_open = 1;
            obj->cursor = 1;
            obj->cursor_shown = 1;
            obj->choice1_x = stdwtitl_menu_positions[0].x;
            obj->choice1_y = stdwtitl_menu_positions[0].y;
            obj->choice2_x = stdwtitl_menu_positions[1].x;
            obj->choice2_y = stdwtitl_menu_positions[1].y;
            obj->base.next_step(obj);
            break;
        case 1:
            if (PAD_PRESSED(4) || PAD_REPEAT(4)) {
                if (obj->cursor != 0) {
                    sound_module.play(0x8004513E);
                }
                obj->cursor = 0;
            }
            if (PAD_PRESSED(6) || PAD_REPEAT(6)) {
                if (obj->cursor != 1) {
                    sound_module.play(0x8004513E);
                }
                obj->cursor = 1;
            }
            if (PAD_PRESSED(13)) {
                obj->ticks = 0;
                sound_module.play(0x8004503C);
                obj->base.next_step(obj);
            }
            break;
        case 2:
            if ((++obj->ticks & 3) == 0) {
                obj->ticks = 0;
                if (++obj->blink >= 3) {
#ifdef PC_PORT
                    if (obj->cursor == 0 && def_bestiary_active()) { /* New Game: the difficulty is asked first */
                        obj->blink = 0;
                        diff_cursor = 0;
                        obj->base.set_step(obj, 10);
                        break;
                    }
#endif
                    if (obj->cursor != 0) {
                        obj->result = 2;
                    } else {
                        obj->result = 1;
                    }
                    obj->base.next_step(obj);
                    obj->blink = 0;
                }
            }
            break;
        case 3:
            break;
#ifdef PC_PORT
        case 10:
            switch (stdwtitl_question(obj, &stdwtitl_q_difficulty, &diff_cursor)) {
            case 1: /* then who the hero is */
                hero_cursor = 0;
                obj->base.set_step(obj, 11);
                break;
            case -1:
                stdwtitl_question_open = 0;
                obj->base.set_step(obj, 1);
                break;
            }
            return; /* the question stands where the title's choices are: they are not drawn under it */
        case 11:
            switch (stdwtitl_question(obj, &stdwtitl_q_hero, &hero_cursor)) {
            case 1:
                notice_ticks = 0;
                obj->base.set_step(obj, 12);
                break;
            case -1: /* back to the difficulty, as it was */
                obj->base.set_step(obj, 10);
                break;
            }
            return;
        case 12:
            switch (stdwtitl_notice(obj, &stdwtitl_notice_en, stdwtitl_notice_l)) {
            case 1:
                notice_ticks = 0;
                obj->base.set_step(obj, 13);
                break;
            case -1:
                obj->base.set_step(obj, 11);
                break;
            }
            return;
        case 13:
            switch (stdwtitl_notice(obj, &stdwtitl_notice2_en, stdwtitl_notice2_l)) {
            case 1:
                def_new_game_difficulty(diff_cursor);
                def_new_game_hero(hero_cursor == 0);
                stdwtitl_question_open = 0;
                obj->result = 1;
                obj->base.set_step(obj, 3);
                break;
            case -1:
                notice_ticks = 0;
                obj->base.set_step(obj, 12);
                break;
            }
            return;
#endif
        }
        stdwtitl_menu_draw(obj);
        break;
    case OBJECT_STATE_END:
        break;
    }
}

void stdwtitl_menu_start(StdwtitlMenu *obj) {
    if (obj->base.state == OBJECT_STATE_RUN) {
        obj->base.set_step(obj, 1);
    }
}

void stdwtitl_menu_show_press_start(StdwtitlMenu *obj) {
    if (obj->base.state == OBJECT_STATE_RUN) {
        obj->cursor = 2;
        obj->cursor_shown = 1;
        obj->ticks = 0;
        obj->base.set_step(obj, 2);
    }
}

/* The slot get_result is read as a word (stdwtitl_title_run), so this returns one: a 16-bit return leaves the upper half of
 * the register undefined on the host (the PS1's MIPS sign-extended it), and a stale half read as a choice started the
 * flash and sent the title to a wrong map: the black screen after Start. */
s32 stdwtitl_menu_get_result(StdwtitlMenu *obj) {
    return obj->result;
}

StdwtitlMenu *stdwtitl_menu_create(s16 arg0) {
    StdwtitlMenu *obj = object_new(stdwtitl_menu_update, sizeof(StdwtitlMenu), 0);

    obj->start = stdwtitl_menu_start;
    obj->show_press_start = stdwtitl_menu_show_press_start;
    obj->get_result = (s32 (*)(struct StdwtitlMenu *))stdwtitl_menu_get_result;
    obj->layer_id = 0x1000;
    obj->ot_depth = 2;
    obj->skip_start = arg0;
    return obj;
}

StdwtitlMenuPos stdwtitl_menu_positions[3] = {
    { 79, 154 },
    { 79, 174 },
    { 79, 166 },
};

u8 stdwtitl_menu_sprites[7][4] = {
    { 8, 9, 10, 0 },
    { 8, 9, 10, 0 },
    { 8, 9, 10, 0 },
    { 17, 18, 19, 0 },
    { 11, 12, 13, 0 },
    { 20, 21, 22, 0 },
    { 14, 15, 16, 0 },
};
