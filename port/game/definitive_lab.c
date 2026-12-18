#include <string.h>

#include "common.h"

#include "cdload.h"
#include "gamestate.h"
#include "gfx.h"
#include "message.h"
#include "object.h"
#include "pad.h"
#include "psyq/libgpu.h"
#include "records.h"
#include "sound.h"
#include "stgdglab.h"

#include "definitive.h"
#include "port.h"
#include "port_runtime.h"

/* gamestate.h declares these function pointers without a prototype (the decomp's); calling them with arguments is an error
 * for clang under C23 (-Wdeprecated-non-prototype, -Werror: the Windows and Android builds). Called through their real types. */
#define DL_PARTY_DIGIMON(m) (((s32(*)(s32))gamestate_data.funcs.get_party_digimon)(m))
#define DL_LIST_FORMS(m, out) (((s32(*)(s32, s16 *))gamestate_data.funcs.list_forms)((m), (out)))
#define DL_SET_CHOSEN(m, forms) (((void (*)(s32, s16 *))gamestate_data.funcs.set_chosen_forms)((m), (forms)))
#define DL_PUT_FORM(m, id, rec) (((s32(*)(s32, s32, GamestateForm *))gamestate_data.funcs.put_form)((m), (id), (rec)))

#define DL_LAYER 0x1000
#define DL_SND_MOVE 0x8004513E
#define DL_SND_OK 0x8004503C
#define DL_SND_BACK 0x800450BD
#define DL_SND_SWITCH 0x4001B

#define DL_PAL_WHITE 0
#define DL_PAL_YELLOW 1
#define DL_PAL_CYAN 3
#define DL_PAL_GREEN 4
#define DL_PAL_RED 6
#define DL_PAL_GRAY 7

#define DL_FORM_ROWS 9
#define DL_MAX_FORMS 44
#define DL_TEXT_CAP 96

enum {
    DL_VIEW_HUB = 0,
    DL_VIEW_FORMS,
    DL_VIEW_TECHS,
};

enum {
    DL_MODAL_NONE = 0,
    DL_MODAL_EQUIP_BENCH,
    DL_MODAL_EQUIP_ACTIVE,
    DL_MODAL_PARTY_SLOT,
};

typedef struct DefLab {
    StgdglabMenu compat;
    s32 view;
    s32 modal;
    s32 modal_return_view;
    s32 evohint_open;
    s32 swap_card_shown;
    s32 ignore_input;
    s32 dirty;
    s32 hub_cursor;
    s32 form_count;
    s32 active_count;
    s16 set_forms[3];
    s16 ordered_forms[DL_MAX_FORMS];
    s32 form_sel;
    s32 form_top;
    s32 right_stats;
    s32 tech_cursor;
    s32 tech_form_idx;
    GamestateForm tech_rec;
    s32 tech_set_count;
    s32 tech_feedback_timer;
    s32 tech_feedback_kind;
    s32 modal_cursor;
    s32 modal_lead_on;
    s32 modal_swap_targets[2];
    s32 modal_swap_count;
    s32 open_anim;
    s32 tab_anim;
    s32 modal_anim;
    s32 pulse_anim;
    s32 pulse_row;
    s32 stamp_anim;
    s32 spr_time;
    s32 spr_frame;
    s32 was_chosen;
    unsigned char hdr_buf[DL_TEXT_CAP];
    unsigned char sub_buf[DL_TEXT_CAP];
    unsigned char foot_buf[DL_TEXT_CAP];
    unsigned char lv_buf[32];
    unsigned char hp_buf[32];
    unsigned char mp_buf[32];
    unsigned char deck_cnt_buf[3][16];
    unsigned char hub_act_buf[4][48];
    unsigned char stat_lbl_buf[13][16];
    unsigned char stat_val_buf[13][16];
    unsigned char form_cnt_buf[DL_FORM_ROWS][16];
    unsigned char form_lv_buf[32];
    unsigned char tech_mp_buf[6][16];
    unsigned char tech_desc_hdr[DL_TEXT_CAP];
    unsigned char tech_fb_buf[DL_TEXT_CAP];
    unsigned char modal_hdr_buf[DL_TEXT_CAP];
    unsigned char modal_row_buf[4][64];
    unsigned char modal_cnt_buf[3][16];
    unsigned char modal_foot_buf[DL_TEXT_CAP];
} DefLab;

typedef struct DefLabData {
    MessageWindow *hdr;
    MessageWindow *hdr_name;
    MessageWindow *sub;
    MessageWindow *sub_left;
    MessageWindow *foot;
    MessageWindow *p_name;
    MessageWindow *p_lv;
    MessageWindow *p_hp;
    MessageWindow *p_mp;
    MessageWindow *deck_names[3];
    MessageWindow *deck_cnts[3];
    MessageWindow *hub_acts[4];
    MessageWindow *stat_lbls[13];
    MessageWindow *stat_vals[13];
    MessageWindow *form_names[DL_FORM_ROWS];
    MessageWindow *form_cnts[DL_FORM_ROWS];
    MessageWindow *detail_name;
    MessageWindow *detail_lv;
    MessageWindow *tech_names[6];
    MessageWindow *tech_icons[6];
    MessageWindow *tech_mps[6];
    MessageWindow *tech_desc;
    MessageWindow *tech_desc_title;
    MessageWindow *tech_fb;
    MessageWindow *modal_hdr;
    MessageWindow *modal_rows[4];
    MessageWindow *modal_cnts[3];
    MessageWindow *modal_foot;
} DefLabData;

static void dl_ascii_to_glyph(const char *s, unsigned char *out, int cap) {
    int n = 0;

    while (*s != '\0' && n + 3 < cap) {
        unsigned char c = (unsigned char)*s++;
        if (c == ' ') {
            out[n++] = 0x01;
            out[n++] = 0x01;
        } else if (c >= '0' && c <= '9') {
            out[n++] = (unsigned char)(0x04 + (c - '0'));
        } else if (c >= 'A' && c <= 'Z') {
            out[n++] = (unsigned char)(0x0E + (c - 'A'));
        } else if (c >= 'a' && c <= 'z') {
            out[n++] = (unsigned char)(0x28 + (c - 'a'));
        } else if (c == ',') {
            out[n++] = 0x01;
            out[n++] = 0x04;
        } else if (c == '.') {
            out[n++] = 0x01;
            out[n++] = 0x05;
        } else if (c == ':') {
            out[n++] = 0x01;
            out[n++] = 0x07;
        } else if (c == '?') {
            out[n++] = 0x01;
            out[n++] = 0x09;
        } else if (c == '-') {
            out[n++] = 0x01;
            out[n++] = 0x0D;
        } else if (c == '/') {
            out[n++] = 0x01;
            out[n++] = 0x0F;
        } else if (c == '(') {
            out[n++] = 0x01;
            out[n++] = 0x15;
        } else if (c == ')') {
            out[n++] = 0x01;
            out[n++] = 0x16;
        } else if (c == '!') {
            out[n++] = 0xE7;
        } else if (c == 0x80) {
            out[n++] = 0x01;
            out[n++] = 0x1B;
        } else if (c == 0x81) {
            out[n++] = 0x01;
            out[n++] = 0x32;
        } else if (c == 0x82) {
            out[n++] = 0x01;
            out[n++] = 0x34;
        } else if (c == 0x83) {
            out[n++] = 0x01;
            out[n++] = 0x39;
        } else if (c == 0x84) {
            out[n++] = 0x01;
            out[n++] = 0x3A;
        } else {
            out[n++] = 0x01;
            out[n++] = 0x01;
        }
    }
    out[n] = 0;
}

static void dl_glyph_append_ascii(unsigned char *buf, int *p, int cap, const char *s) {
    unsigned char tmp[DL_TEXT_CAP];

    dl_ascii_to_glyph(s, tmp, (int)sizeof(tmp));
    def_glyph_put(buf, p, cap, tmp);
}

static void dl_rect_ot(s32 depth, s32 x, s32 y, s32 w, s32 h, s32 abr, u8 r, u8 g, u8 b) {
    GfxLayer *layer = gfx_module.funcs.get_layer(DL_LAYER);
    POLY_F4 *poly;

    if (layer == NULL || w <= 0 || h <= 0) {
        return;
    }
    poly = gfx_module.funcs.get_packet();
    setPolyF4(poly);
    setRGB0(poly, r, g, b);
    setXY4(poly, (s16)x, (s16)y, (s16)(x + w), (s16)y, (s16)x, (s16)(y + h), (s16)(x + w), (s16)(y + h));
    if (abr >= 0) {
        DR_TPAGE *tp = (DR_TPAGE *)(poly + 1);
        setSemiTrans(poly, 1);
        addPrim(layer->get_ot_entry(layer, depth), poly);
        SetDrawTPage(tp, 0, 1, getTPage(1, abr, 0, 0));
        addPrim(layer->get_ot_entry(layer, depth), tp);
        gfx_module.funcs.set_packet(tp + 1);
    } else {
        addPrim(layer->get_ot_entry(layer, depth), poly);
        gfx_module.funcs.set_packet(poly + 1);
    }
}

static void dl_slant_ot(s32 depth, s32 x, s32 y, s32 w, s32 h, s32 skew, s32 abr, u8 r, u8 g, u8 b) {
    GfxLayer *layer = gfx_module.funcs.get_layer(DL_LAYER);
    POLY_F4 *poly;

    if (layer == NULL || w <= 0 || h <= 0) {
        return;
    }
    poly = gfx_module.funcs.get_packet();
    setPolyF4(poly);
    setRGB0(poly, r, g, b);
    setXY4(poly, (s16)(x + skew), (s16)y, (s16)(x + w + skew), (s16)y, (s16)x, (s16)(y + h), (s16)(x + w),
           (s16)(y + h));
    if (abr >= 0) {
        DR_TPAGE *tp = (DR_TPAGE *)(poly + 1);
        setSemiTrans(poly, 1);
        addPrim(layer->get_ot_entry(layer, depth), poly);
        SetDrawTPage(tp, 0, 1, getTPage(1, abr, 0, 0));
        addPrim(layer->get_ot_entry(layer, depth), tp);
        gfx_module.funcs.set_packet(tp + 1);
    } else {
        addPrim(layer->get_ot_entry(layer, depth), poly);
        gfx_module.funcs.set_packet(poly + 1);
    }
}

static void dl_panel(s32 depth, s32 x, s32 y, s32 w, s32 h, s32 band) {
    if (band) {
        dl_rect_ot(depth, x + 2, y + 2, w - 4, 17, -1, 18, 30, 48);
    }
    dl_rect_ot(depth, x, y, 2, h, -1, 56, 212, 236);
    dl_rect_ot(depth, x, y, 2, h < 12 ? h : 12, -1, 220, 250, 255);
    dl_rect_ot(depth, x + 2, y, w - 2, 1, -1, 64, 156, 196);
    dl_rect_ot(depth, x + 2, y + h - 1, w - 2, 1, -1, 34, 82, 112);
    dl_rect_ot(depth, x + 2, y + 1, w - 2, h - 2, -1, 12, 16, 28);
}

static void dl_pill(s32 depth, s32 x, s32 y, s32 w, s32 h, const char *word, u8 br, u8 bg, u8 bb, u8 tr, u8 tg, u8 tb) {
    GfxLayer *layer = gfx_module.funcs.get_layer(DL_LAYER);
    u8 txt[3] = { tr, tg, tb };
    u8 shd[3] = { 10, 14, 22 };
    s32 size = 112;
    s32 tw = def_poly_text_width(size, word);
    s32 tx = x + (w - tw) / 2;
    s32 ty = y + (h - 7) / 2;

    if (layer == NULL) {
        return;
    }
    def_poly_text(layer, depth, tx, ty, size, word, txt);
    def_poly_text(layer, depth, tx + 1, ty + 1, size, word, shd);
    dl_slant_ot(depth, x, y, w, h, -2, -1, br, bg, bb);
}

static void dl_draw_stamp(s32 cx, s32 cy, const char *word, u8 r, u8 g, u8 b, s32 scale_pct) {
    GfxLayer *layer = gfx_module.funcs.get_layer(DL_LAYER);
    s32 size = 148 * scale_pct / 100;
    s32 tw = def_poly_text_width(size, word);
    s32 pad_x = 7 * scale_pct / 100;
    s32 pad_y = 4 * scale_pct / 100;
    s32 bw = tw + pad_x * 2;
    s32 bh = (10 * scale_pct / 100) + pad_y * 2;
    s32 x = cx - bw / 2;
    s32 y = cy - bh / 2;
    u8 txt[3] = { 248, 255, 250 };
    u8 shd[3] = { 10, 32, 24 };

    if (layer == NULL) {
        return;
    }
    def_poly_text(layer, 0, x + pad_x - 2, y + pad_y - 1, size, word, txt);
    def_poly_text(layer, 0, x + pad_x - 1, y + pad_y, size, word, shd);
    dl_slant_ot(0, x + 2, y + 2, bw - 4, bh - 4, -3, -1, r, g, b);
    dl_slant_ot(0, x, y, bw, bh, -3, -1, 220, 255, 240);
}

static void dl_bar(s32 depth, s32 x, s32 y, s32 w, s32 h, s32 cur, s32 maxv, u8 r, u8 g, u8 b) {
    s32 fill = 0;

    if (maxv > 0 && cur > 0) {
        fill = cur * w / maxv;
        if (fill < 1) {
            fill = 1;
        }
        if (fill > w) {
            fill = w;
        }
    }
    if (fill > 0) {
        dl_rect_ot(depth, x, y, fill, h, -1, r, g, b);
    }
    dl_rect_ot(depth, x, y, w, h, -1, 20, 26, 40);
    dl_rect_ot(depth, x - 1, y - 1, w + 2, h + 2, -1, 56, 128, 160);
}

static s32 dl_count_loaded(s32 digimon, s32 form_id) {
    GamestateForm form;
    s32 i, c = 0;

    if (form_id < 3 || gamestate_data.funcs.get_form(digimon, form_id, &form) < 0) {
        return 0;
    }
    for (i = 0; i < 6; i++) {
        if (form.techniques[i] != 0 && (form.techniques[i] & 0x4000)) {
            c++;
        }
    }
    return c;
}

static s32 dl_find_deck_slot(DefLab *obj, s32 form_id) {
    s32 i;

    for (i = 0; i < 3; i++) {
        if (obj->set_forms[i] >= 3 && obj->set_forms[i] == form_id) {
            return i;
        }
    }
    return -1;
}

static void dl_clamp_member(DefLab *obj) {
    obj->compat.main->pack_party(obj->compat.main);
    if (obj->compat.main->member_count <= 0) {
        obj->compat.main->member = 0;
    } else if (obj->compat.main->member >= obj->compat.main->member_count) {
        obj->compat.main->member = obj->compat.main->member_count - 1;
    } else if (obj->compat.main->member < 0) {
        obj->compat.main->member = 0;
    }
}

static void dl_rebuild_forms(DefLab *obj) {
    s32 member = gamestate_data.funcs.get_party_member(obj->compat.main->member);
    s16 all[DL_MAX_FORMS];
    s32 i, n = 0;

    obj->active_count = 0;
    obj->form_count = 0;
    for (i = 0; i < 3; i++) {
        obj->set_forms[i] = -1;
    }
    if (member < 0) {
        return;
    }
    obj->active_count = gamestate_data.funcs.get_chosen_forms(member, obj->set_forms);
    for (i = 0; i < obj->active_count; i++) {
        if (obj->set_forms[i] >= 3) {
            obj->ordered_forms[n++] = obj->set_forms[i];
        }
    }
    DL_LIST_FORMS(member, all);
    for (i = 0; i < DL_MAX_FORMS; i++) {
        if (all[i] >= 3 && dl_find_deck_slot(obj, all[i]) < 0 && n < DL_MAX_FORMS) {
            obj->ordered_forms[n++] = all[i];
        }
    }
    obj->form_count = n;
    if (obj->form_sel >= obj->form_count) {
        obj->form_sel = obj->form_count > 0 ? obj->form_count - 1 : 0;
    }
    if (obj->form_top > obj->form_sel) {
        obj->form_top = obj->form_sel;
    }
}

static void dl_load_tech_record(DefLab *obj, s32 form_idx) {
    s32 member = gamestate_data.funcs.get_party_member(obj->compat.main->member);
    s32 i;

    obj->tech_form_idx = form_idx;
    obj->tech_set_count = 0;
    memset(&obj->tech_rec, 0, sizeof(obj->tech_rec));
    if (member < 0 || form_idx < 0 || form_idx >= obj->form_count) {
        return;
    }
    gamestate_data.funcs.get_form(member, obj->ordered_forms[form_idx], &obj->tech_rec);
    for (i = 0; i < 6; i++) {
        if (obj->tech_rec.techniques[i] != 0 && (obj->tech_rec.techniques[i] & 0x4000)) {
            obj->tech_set_count++;
        }
    }
}

static void dl_save_tech_record(DefLab *obj) {
    s32 member = gamestate_data.funcs.get_party_member(obj->compat.main->member);

    if (member >= 0 && obj->tech_rec.id >= 3) {
        DL_PUT_FORM(member, obj->tech_rec.id, &obj->tech_rec);
    }
}

static void dl_hide_all(DefLab *obj, DefLabData *data) {
    MessageWindow **w = (MessageWindow **)data;
    s32 count = (s32)(sizeof(DefLabData) / sizeof(MessageWindow *));
    s32 i;

    (void)obj;
    for (i = 0; i < count; i++) {
        if (w[i] != NULL) {
            w[i]->set_visible(w[i], 0);
        }
    }
}

static void dl_create_windows(DefLab *obj, DefLabData *data) {
    s32 i;

    data->hdr = message_create_window(DL_LAYER, 1, 8, 5);
    data->hdr_name = message_create_window(DL_LAYER, 1, 34, 5);
    data->sub = message_create_window(DL_LAYER, 1, 8, 28);
    data->sub_left = message_create_window(DL_LAYER, 1, 10, 30);
    data->foot = message_create_window(DL_LAYER, 1, 8, 220);
    data->p_name = message_create_window(DL_LAYER, 1, 44, 30);
    data->p_lv = message_create_window(DL_LAYER, 1, 44, 45);
    data->p_hp = message_create_window(DL_LAYER, 1, 10, 62);
    data->p_mp = message_create_window(DL_LAYER, 1, 10, 82);
    for (i = 0; i < 3; i++) {
        data->deck_names[i] = message_create_window(DL_LAYER, 1, 154, 46 + i * 16);
        data->deck_cnts[i] = message_create_window(DL_LAYER, 1, 286, 46 + i * 16);
    }
    for (i = 0; i < 4; i++) {
        data->hub_acts[i] = message_create_window(DL_LAYER, 1, 142, 126 + i * 18);
    }
    for (i = 0; i < 13; i++) {
        data->stat_lbls[i] = message_create_window(DL_LAYER, 1, 10, 110);
        data->stat_vals[i] = message_create_window(DL_LAYER, 1, 40, 110);
    }
    for (i = 0; i < DL_FORM_ROWS; i++) {
        data->form_names[i] = message_create_window(DL_LAYER, 1, 26, 46 + i * 17);
        data->form_cnts[i] = message_create_window(DL_LAYER, 1, 130, 46 + i * 17);
    }
    data->detail_name = message_create_window(DL_LAYER, 1, 166, 30);
    data->detail_lv = message_create_window(DL_LAYER, 1, 274, 30);
    for (i = 0; i < 6; i++) {
        data->tech_icons[i] = message_create_window(DL_LAYER, 1, 166, 76 + i * 16);
        data->tech_names[i] = message_create_window(DL_LAYER, 1, 180, 76 + i * 16);
        data->tech_mps[i] = message_create_window(DL_LAYER, 1, 206, 48 + i * 15);
    }
    data->tech_desc_title = message_create_window(DL_LAYER, 1, 12, 148);
    data->tech_desc = message_create_window(DL_LAYER, 1, 12, 164);
    data->tech_desc->set_page_lines(data->tech_desc, 2);
    data->tech_fb = message_create_window(DL_LAYER, 1, 12, 194);

    data->modal_hdr = message_create_window(DL_LAYER, 1, 48, 56);
    for (i = 0; i < 4; i++) {
        data->modal_rows[i] = message_create_window(DL_LAYER, 1, 66, 80 + i * 18);
    }
    for (i = 0; i < 3; i++) {
        data->modal_cnts[i] = message_create_window(DL_LAYER, 1, 246, 80 + i * 18);
    }
    data->modal_foot = message_create_window(DL_LAYER, 1, 48, 166);

    {
        MessageWindow **w = (MessageWindow **)data;
        s32 count = (s32)(sizeof(DefLabData) / sizeof(MessageWindow *));
        for (i = 0; i < count; i++) {
            if (w[i] != NULL) {
                w[i]->set_ot_depth(w[i], 3);
            }
        }
    }
    data->modal_hdr->set_ot_depth(data->modal_hdr, 0);
    for (i = 0; i < 4; i++) {
        data->modal_rows[i]->set_ot_depth(data->modal_rows[i], 0);
    }
    for (i = 0; i < 3; i++) {
        data->modal_cnts[i]->set_ot_depth(data->modal_cnts[i], 0);
    }
    data->modal_foot->set_ot_depth(data->modal_foot, 0);
    dl_hide_all(obj, data);
}

static void dl_fill_partner_card(DefLab *obj, DefLabData *data, s32 x, s32 y, s32 ot) {
    s32 member = gamestate_data.funcs.get_party_member(obj->compat.main->member);
    GamestateStats stats;
    int p;

    data->p_name->set_ot_depth(data->p_name, ot);
    data->p_lv->set_ot_depth(data->p_lv, ot);
    data->p_hp->set_ot_depth(data->p_hp, ot);
    data->p_mp->set_ot_depth(data->p_mp, ot);
    data->p_name->set_pos(data->p_name, x + 36, y + 4);
    data->p_lv->set_pos(data->p_lv, x + 36, y + 18);
    data->p_hp->set_pos(data->p_hp, x + 6, y + 32);
    data->p_mp->set_pos(data->p_mp, x + 6, y + 51);
    if (member < 0) {
        dl_ascii_to_glyph("---", obj->lv_buf, sizeof(obj->lv_buf));
        data->p_name->set_text(data->p_name, obj->lv_buf, -1);
        data->p_name->set_palette(data->p_name, DL_PAL_GRAY);
        data->p_lv->set_visible(data->p_lv, 0);
        data->p_hp->set_visible(data->p_hp, 0);
        data->p_mp->set_visible(data->p_mp, 0);
        return;
    }
    gamestate_data.funcs.get_stats(member, &stats);
    data->p_name->set_text(data->p_name, (u8 *)gamestate_data.funcs.get_record(member)->name, -1);
    data->p_name->set_palette(data->p_name, DL_PAL_WHITE);
    p = 0;
    obj->lv_buf[0] = 0;
    dl_glyph_append_ascii(obj->lv_buf, &p, sizeof(obj->lv_buf), "LV ");
    def_glyph_number(obj->lv_buf, &p, sizeof(obj->lv_buf), stats.values[0]);
    data->p_lv->set_text(data->p_lv, obj->lv_buf, -1);
    data->p_lv->set_palette(data->p_lv, DL_PAL_YELLOW);

    p = 0;
    obj->hp_buf[0] = 0;
    dl_glyph_append_ascii(obj->hp_buf, &p, sizeof(obj->hp_buf), "HP ");
    def_glyph_number(obj->hp_buf, &p, sizeof(obj->hp_buf), stats.values[2]);
    dl_glyph_append_ascii(obj->hp_buf, &p, sizeof(obj->hp_buf), "/");
    def_glyph_number(obj->hp_buf, &p, sizeof(obj->hp_buf), stats.values[3]);
    data->p_hp->set_text(data->p_hp, obj->hp_buf, -1);
    data->p_hp->set_palette(data->p_hp, DL_PAL_WHITE);

    p = 0;
    obj->mp_buf[0] = 0;
    dl_glyph_append_ascii(obj->mp_buf, &p, sizeof(obj->mp_buf), "MP ");
    def_glyph_number(obj->mp_buf, &p, sizeof(obj->mp_buf), stats.values[4]);
    dl_glyph_append_ascii(obj->mp_buf, &p, sizeof(obj->mp_buf), "/");
    def_glyph_number(obj->mp_buf, &p, sizeof(obj->mp_buf), stats.values[5]);
    data->p_mp->set_text(data->p_mp, obj->mp_buf, -1);
    data->p_mp->set_palette(data->p_mp, DL_PAL_WHITE);
}

static void dl_fill_stats(DefLab *obj, DefLabData *data, s32 member, s32 form_id, s32 x0, s32 x1, s32 y0, s32 dy) {
    static const char *const lbls[13] = {
        "STR", "DEF", "SPI", "WIS", "SPD", "CHA", "FIR", "WAT", "ICE", "WND", "THN", "MCH", "DRK",
    };
    GamestateStats stats;
    RecordsDigimon *rd = form_id >= 3 ? records_get_digimon_func(form_id) : NULL;
    s32 i;

    if (member < 0) {
        return;
    }
    gamestate_data.funcs.get_stats(member, &stats);
    for (i = 0; i < 13; i++) {
        s32 col = i < 6 ? 0 : 1;
        s32 row = i < 6 ? i : i - 6;
        s32 x = col == 0 ? x0 : x1;
        s32 y = y0 + row * dy;
        s32 base_v = i < 6 ? stats.stats[i] : stats.resists[i - 6];
        s32 bonus = rd != NULL ? (i < 6 ? rd->stats[i] : rd->resists[i - 6]) : 0;
        s32 v = base_v + bonus;
        s32 pal = DL_PAL_WHITE;
        int p = 0;

        if (v > 999) {
            v = 999;
        }
        if ((i == 0 && stats.penalties[0] != 0) || (i == 1 && stats.penalties[1] != 0) ||
            (i == 4 && stats.penalties[2] != 0)) {
            pal = DL_PAL_RED;
        } else if (bonus > 0) {
            pal = DL_PAL_GREEN;
        }
        dl_ascii_to_glyph(lbls[i], obj->stat_lbl_buf[i], sizeof(obj->stat_lbl_buf[i]));
        obj->stat_val_buf[i][0] = 0;
        def_glyph_number(obj->stat_val_buf[i], &p, sizeof(obj->stat_val_buf[i]), v);
        data->stat_lbls[i]->set_pos(data->stat_lbls[i], x, y);
        data->stat_lbls[i]->set_text(data->stat_lbls[i], obj->stat_lbl_buf[i], -1);
        data->stat_lbls[i]->set_palette(data->stat_lbls[i], DL_PAL_CYAN);
        data->stat_vals[i]->set_pos(data->stat_vals[i], x + 28, y);
        data->stat_vals[i]->set_text(data->stat_vals[i], obj->stat_val_buf[i], -1);
        data->stat_vals[i]->set_palette(data->stat_vals[i], pal);
    }
}

static void dl_fill_hub(DefLab *obj, DefLabData *data) {
    s32 member = gamestate_data.funcs.get_party_member(obj->compat.main->member);
    GamestateDigimon *dg = member >= 0 ? &gamestate_data.digimon[member] : NULL;
    s32 i;
    int p;

    dl_hide_all(obj, data);
    p = 0;
    obj->hdr_buf[0] = 0;
    dl_glyph_append_ascii(obj->hdr_buf, &p, sizeof(obj->hdr_buf), "DIGI-LAB   ");
    if (obj->compat.main->member_count > 1) {
        dl_glyph_append_ascii(obj->hdr_buf, &p, sizeof(obj->hdr_buf), "L1 (");
        def_glyph_count(obj->hdr_buf, &p, sizeof(obj->hdr_buf), obj->compat.main->member + 1);
        dl_glyph_append_ascii(obj->hdr_buf, &p, sizeof(obj->hdr_buf), "/");
        def_glyph_count(obj->hdr_buf, &p, sizeof(obj->hdr_buf), obj->compat.main->member_count);
        dl_glyph_append_ascii(obj->hdr_buf, &p, sizeof(obj->hdr_buf), ") R1");
    }
    data->hdr->set_pos(data->hdr, 10, 5);
    data->hdr->set_text(data->hdr, obj->hdr_buf, -1);
    data->hdr->set_palette(data->hdr, DL_PAL_WHITE);

    dl_fill_partner_card(obj, data, 6, 28, 3);

    dl_ascii_to_glyph(def_pick("ACTIVE DECK", "DECK ATIVO", "DECK ACTIF", "AKTIVES DECK", "DECK ATTIVO", "MAZO ACTIVO"),
                      obj->sub_buf, sizeof(obj->sub_buf));
    data->sub->set_pos(data->sub, 138, 29);
    data->sub->set_text(data->sub, obj->sub_buf, -1);
    data->sub->set_palette(data->sub, DL_PAL_CYAN);

    for (i = 0; i < 3; i++) {
        if (obj->set_forms[i] >= 3) {
            s32 c = dl_count_loaded(member, obj->set_forms[i]);
            data->deck_names[i]->set_pos(data->deck_names[i], 158, 47 + i * 17);
            data->deck_names[i]->set_text(data->deck_names[i], cdload_module.files.get_file(records_language + 0x4E),
                                          records_get_digimon_func(obj->set_forms[i])->name_id);
            data->deck_names[i]->set_palette(data->deck_names[i],
                                             (dg != NULL && dg->shown_form == obj->set_forms[i]) ? DL_PAL_YELLOW
                                                                                                  : DL_PAL_WHITE);
            p = 0;
            obj->deck_cnt_buf[i][0] = 0;
            def_glyph_count(obj->deck_cnt_buf[i], &p, sizeof(obj->deck_cnt_buf[i]), c);
            dl_glyph_append_ascii(obj->deck_cnt_buf[i], &p, sizeof(obj->deck_cnt_buf[i]), "/3");
            data->deck_cnts[i]->set_pos(data->deck_cnts[i], 292, 47 + i * 17);
            data->deck_cnts[i]->set_text(data->deck_cnts[i], obj->deck_cnt_buf[i], -1);
            data->deck_cnts[i]->set_palette(data->deck_cnts[i], c > 0 ? DL_PAL_GREEN : DL_PAL_GRAY);
        } else {
            dl_ascii_to_glyph("---", obj->deck_cnt_buf[i], sizeof(obj->deck_cnt_buf[i]));
            data->deck_names[i]->set_pos(data->deck_names[i], 158, 47 + i * 17);
            data->deck_names[i]->set_text(data->deck_names[i], obj->deck_cnt_buf[i], -1);
            data->deck_names[i]->set_palette(data->deck_names[i], DL_PAL_GRAY);
        }
    }

    dl_fill_stats(obj, data, member, 0, 8, 68, 108, 14);

    {
        const char *acts[4];
        acts[0] = def_pick("Evolutions / Techs", "Evolucoes / Techs", "Evolutions", "Digitationen",
                           "Evoluzioni", "Evoluciones");
        acts[1] = def_pick("Next Forms (Reqs)", "Proximas Formas", "Formes Suiv.", "Naechste Form",
                           "Prossime Forme", "Siguientes Formas");
        acts[2] = def_pick("Change Party", "Trocar Equipe", "Changer Equipe", "Team Wechseln",
                           "Cambia Squadra", "Cambiar Equipo");
        acts[3] = def_pick("Evolution Chart", "Arvore Evolucao", "Arbre Evol.", "Evol. Baum",
                           "Albero Evol.", "Arbol Evol.");
        for (i = 0; i < 4; i++) {
            s32 disabled = (i == 0 && obj->form_count == 0) || (i == 1 && !def_evohint_enabled());
            dl_ascii_to_glyph(acts[i], obj->hub_act_buf[i], sizeof(obj->hub_act_buf[i]));
            data->hub_acts[i]->set_pos(data->hub_acts[i], 144, 120 + i * 21);
            data->hub_acts[i]->set_text(data->hub_acts[i], obj->hub_act_buf[i], -1);
            data->hub_acts[i]->set_palette(data->hub_acts[i], disabled ? DL_PAL_GRAY : DL_PAL_WHITE);
        }
    }

    dl_ascii_to_glyph(def_pick("L1/R1:Partner  Back:Exit", "L1/R1:Parceiro  Voltar:Sair",
                               "L1/R1:Partenaire  Retour", "L1/R1:Partner  Zurueck",
                               "L1/R1:Partner  Indietro", "L1/R1:Companero  Salir"),
                      obj->foot_buf, sizeof(obj->foot_buf));
    data->foot->set_pos(data->foot, 8, 220);
    data->foot->set_text(data->foot, obj->foot_buf, -1);
    data->foot->set_palette(data->foot, DL_PAL_WHITE);
}

static void dl_fill_forms(DefLab *obj, DefLabData *data) {
    s32 member = gamestate_data.funcs.get_party_member(obj->compat.main->member);
    GamestateDigimon *dg = member >= 0 ? &gamestate_data.digimon[member] : NULL;
    s32 i, sel_id;
    GamestateForm form;
    int p;

    dl_hide_all(obj, data);
    p = 0;
    obj->hdr_buf[0] = 0;
    dl_glyph_append_ascii(obj->hdr_buf, &p, sizeof(obj->hdr_buf),
                          def_pick("EVOLUTIONS // ", "EVOLUCOES // ", "EVOLUTIONS // ", "DIGITATION // ",
                                   "EVOLUZIONI // ", "EVOLUCIONES // "));
    if (member >= 0) {
        def_glyph_put(obj->hdr_buf, &p, sizeof(obj->hdr_buf), (const u8 *)gamestate_data.funcs.get_record(member)->name);
    }
    dl_glyph_append_ascii(obj->hdr_buf, &p, sizeof(obj->hdr_buf), " (");
    def_glyph_count(obj->hdr_buf, &p, sizeof(obj->hdr_buf), obj->form_count);
    dl_glyph_append_ascii(obj->hdr_buf, &p, sizeof(obj->hdr_buf), ")");
    data->hdr->set_pos(data->hdr, 10, 5);
    data->hdr->set_text(data->hdr, obj->hdr_buf, -1);
    data->hdr->set_palette(data->hdr, DL_PAL_WHITE);

    p = 0;
    obj->lv_buf[0] = 0;
    dl_glyph_append_ascii(obj->lv_buf, &p, sizeof(obj->lv_buf),
                          def_pick("FORMS (", "FORMAS (", "FORMES (", "FORMEN (", "FORME (", "FORMAS ("));
    def_glyph_count(obj->lv_buf, &p, sizeof(obj->lv_buf), obj->form_sel + 1);
    dl_glyph_append_ascii(obj->lv_buf, &p, sizeof(obj->lv_buf), "/");
    def_glyph_count(obj->lv_buf, &p, sizeof(obj->lv_buf), obj->form_count);
    dl_glyph_append_ascii(obj->lv_buf, &p, sizeof(obj->lv_buf), ")");
    data->sub_left->set_pos(data->sub_left, 10, 29);
    data->sub_left->set_text(data->sub_left, obj->lv_buf, -1);
    data->sub_left->set_palette(data->sub_left, DL_PAL_CYAN);

    for (i = 0; i < DL_FORM_ROWS; i++) {
        s32 idx = obj->form_top + i;
        if (idx < obj->form_count) {
            s32 id = obj->ordered_forms[idx];
            s32 slot = dl_find_deck_slot(obj, id);
            s32 c = dl_count_loaded(member, id);
            s32 y = 44 + i * 18;
            data->form_names[i]->set_pos(data->form_names[i], slot >= 0 ? 28 : 14, y);
            data->form_names[i]->set_text(data->form_names[i], cdload_module.files.get_file(records_language + 0x4E),
                                          records_get_digimon_func(id)->name_id);
            data->form_names[i]->set_palette(data->form_names[i],
                                             (dg != NULL && dg->shown_form == id) ? DL_PAL_YELLOW : DL_PAL_WHITE);
            p = 0;
            obj->form_cnt_buf[i][0] = 0;
            def_glyph_count(obj->form_cnt_buf[i], &p, sizeof(obj->form_cnt_buf[i]), c);
            dl_glyph_append_ascii(obj->form_cnt_buf[i], &p, sizeof(obj->form_cnt_buf[i]), "/3");
            data->form_cnts[i]->set_pos(data->form_cnts[i], 130, y);
            data->form_cnts[i]->set_text(data->form_cnts[i], obj->form_cnt_buf[i], -1);
            data->form_cnts[i]->set_palette(data->form_cnts[i],
                                            c == 0 ? DL_PAL_GRAY : slot >= 0 ? DL_PAL_GREEN : DL_PAL_YELLOW);
        }
    }

    sel_id = obj->form_count > 0 ? obj->ordered_forms[obj->form_sel] : 0;
    if (sel_id >= 3 && gamestate_data.funcs.get_form(member, sel_id, &form) >= 0) {
        s32 slot = dl_find_deck_slot(obj, sel_id);
        data->detail_name->set_pos(data->detail_name, 166, 30);
        data->detail_name->set_text(data->detail_name, cdload_module.files.get_file(records_language + 0x4E),
                                    records_get_digimon_func(sel_id)->name_id);
        data->detail_name->set_palette(data->detail_name,
                                       (dg != NULL && dg->shown_form == sel_id) ? DL_PAL_YELLOW : DL_PAL_WHITE);
        p = 0;
        obj->form_lv_buf[0] = 0;
        dl_glyph_append_ascii(obj->form_lv_buf, &p, sizeof(obj->form_lv_buf), "Lv");
        def_glyph_count(obj->form_lv_buf, &p, sizeof(obj->form_lv_buf), form.level);
        data->detail_lv->set_pos(data->detail_lv, 282, 30);
        data->detail_lv->set_text(data->detail_lv, obj->form_lv_buf, -1);
        data->detail_lv->set_palette(data->detail_lv, DL_PAL_CYAN);

        if (obj->right_stats) {
            dl_ascii_to_glyph(def_pick("STATS  (\x82 Techs)", "STATS  (\x82 Techs)", "STATS  (\x82 Techs)",
                                       "WERTE  (\x82 Tech)", "STATS  (\x82 Tech)", "STATS  (\x82 Tech)"),
                              obj->sub_buf, sizeof(obj->sub_buf));
            data->sub->set_pos(data->sub, 166, 68);
            data->sub->set_text(data->sub, obj->sub_buf, -1);
            data->sub->set_palette(data->sub, DL_PAL_CYAN);
            dl_fill_stats(obj, data, member, sel_id, 166, 240, 88, 16);
        } else {
            dl_ascii_to_glyph(def_pick("TECHS  (\x82 Stats)", "TECHS  (\x82 Stats)", "TECHS  (\x82 Stats)",
                                       "TECHS  (\x82 Werte)", "TECHS  (\x82 Stats)", "TECHS  (\x82 Stats)"),
                              obj->sub_buf, sizeof(obj->sub_buf));
            data->sub->set_pos(data->sub, 166, 68);
            data->sub->set_text(data->sub, obj->sub_buf, -1);
            data->sub->set_palette(data->sub, DL_PAL_CYAN);
            for (i = 0; i < 6; i++) {
                u16 tech = (u16)form.techniques[i];
                s32 y = 88 + i * 19;
                if (tech != 0) {
                    s32 pal = (tech & 0x4000) ? (slot >= 0 ? DL_PAL_GREEN : DL_PAL_YELLOW)
                              : (tech & 0x8000) ? DL_PAL_CYAN
                              : !(tech & 0x2000) ? DL_PAL_GRAY
                                                 : DL_PAL_WHITE;
                    data->tech_icons[i]->set_pos(data->tech_icons[i], 166, y);
                    def_tech_icon(data->tech_icons[i], tech, pal);
                    data->tech_names[i]->set_pos(data->tech_names[i], 180, y);
                    data->tech_names[i]->set_text(data->tech_names[i],
                                                  cdload_module.files.get_file(records_language + 0xA2), tech & 0x1FFF);
                    data->tech_names[i]->set_palette(data->tech_names[i], pal);
                } else {
                    def_tech_icon(data->tech_icons[i], 0, 0);
                }
            }
        }
    }

    dl_ascii_to_glyph(def_pick("\x80:Techs  \x81:Deck  \x82:Stats  L1/R1:Prt", "\x80:Techs  \x81:Deck  \x82:Stats  L1/R1:Prc",
                               "\x80:Tech  \x81:Deck  \x82:Stats  L1/R1:Prt", "\x80:Tech  \x81:Deck  \x82:Werte  L1/R1:Prt",
                               "\x80:Tech  \x81:Deck  \x82:Stats  L1/R1:Prt", "\x80:Tech  \x81:Mazo  \x82:Stats  L1/R1:Prt"),
                      obj->foot_buf, sizeof(obj->foot_buf));
    data->foot->set_pos(data->foot, 8, 220);
    data->foot->set_text(data->foot, obj->foot_buf, -1);
    data->foot->set_palette(data->foot, DL_PAL_WHITE);
}

static void dl_fill_techs(DefLab *obj, DefLabData *data) {
    s32 i;
    s32 form_id = obj->tech_rec.id;
    s32 slot = dl_find_deck_slot(obj, form_id);
    u16 cur_tech;
    int p;

    dl_hide_all(obj, data);
    p = 0;
    obj->hdr_buf[0] = 0;
    dl_glyph_append_ascii(obj->hdr_buf, &p, sizeof(obj->hdr_buf), "L1");
    data->hdr->set_pos(data->hdr, 10, 5);
    data->hdr->set_text(data->hdr, obj->hdr_buf, -1);
    data->hdr->set_palette(data->hdr, DL_PAL_CYAN);

    if (form_id >= 3) {
        data->hdr_name->set_pos(data->hdr_name, 34, 5);
        data->hdr_name->set_text(data->hdr_name, cdload_module.files.get_file(records_language + 0x4E),
                                 records_get_digimon_func(form_id)->name_id);
        data->hdr_name->set_palette(data->hdr_name, DL_PAL_WHITE);
    }

    p = 0;
    obj->lv_buf[0] = 0;
    dl_glyph_append_ascii(obj->lv_buf, &p, sizeof(obj->lv_buf), "(");
    def_glyph_count(obj->lv_buf, &p, sizeof(obj->lv_buf), obj->tech_form_idx + 1);
    dl_glyph_append_ascii(obj->lv_buf, &p, sizeof(obj->lv_buf), "/");
    def_glyph_count(obj->lv_buf, &p, sizeof(obj->lv_buf), obj->form_count);
    dl_glyph_append_ascii(obj->lv_buf, &p, sizeof(obj->lv_buf), ")  R1");
    data->sub_left->set_pos(data->sub_left, 236, 5);
    data->sub_left->set_text(data->sub_left, obj->lv_buf, -1);
    data->sub_left->set_palette(data->sub_left, DL_PAL_CYAN);

    p = 0;
    obj->sub_buf[0] = 0;
    if (slot >= 0) {
        dl_glyph_append_ascii(obj->sub_buf, &p, sizeof(obj->sub_buf),
                              def_pick("ACTIVE DECK - LOAD ", "DECK ATIVO - LOAD ", "DECK ACTIF - LOAD ",
                                       "AKTIV DECK - LOAD ", "DECK ATTIVO - LOAD ", "MAZO ACTIVO - LOAD "));
    } else {
        dl_glyph_append_ascii(obj->sub_buf, &p, sizeof(obj->sub_buf),
                              def_pick("BENCH - SAVED ", "BANCO - SALVAS ", "BANC - SAUVE ", "BANK - GESPEICH. ",
                                       "PANCHINA - SALV. ", "BANCA - GUARD. "));
    }
    def_glyph_count(obj->sub_buf, &p, sizeof(obj->sub_buf), obj->tech_set_count);
    dl_glyph_append_ascii(obj->sub_buf, &p, sizeof(obj->sub_buf), "/3");
    data->sub->set_pos(data->sub, 12, 30);
    data->sub->set_text(data->sub, obj->sub_buf, -1);
    data->sub->set_palette(data->sub, slot >= 0 ? DL_PAL_GREEN : DL_PAL_YELLOW);

    for (i = 0; i < 6; i++) {
        u16 tech = (u16)obj->tech_rec.techniques[i];
        s32 y = 49 + i * 15;
        if (tech != 0) {
            s32 id = tech & 0x1FFF;
            s32 pal = (tech & 0x4000) ? (slot >= 0 ? DL_PAL_GREEN : DL_PAL_YELLOW)
                      : (tech & 0x8000) ? DL_PAL_CYAN
                      : !(tech & 0x2000) ? DL_PAL_GRAY
                                         : DL_PAL_WHITE;
            data->tech_icons[i]->set_pos(data->tech_icons[i], 20, y);
            def_tech_icon(data->tech_icons[i], tech, pal);
            data->tech_names[i]->set_pos(data->tech_names[i], 36, y);
            data->tech_names[i]->set_text(data->tech_names[i], cdload_module.files.get_file(records_language + 0xA2), id);
            data->tech_names[i]->set_palette(data->tech_names[i], pal);

            p = 0;
            obj->tech_mp_buf[i][0] = 0;
            dl_glyph_append_ascii(obj->tech_mp_buf[i], &p, sizeof(obj->tech_mp_buf[i]), "MP ");
            def_glyph_number(obj->tech_mp_buf[i], &p, sizeof(obj->tech_mp_buf[i]), records_techniques[id - 1].mp_cost);
            data->tech_mps[i]->set_pos(data->tech_mps[i], 208, y);
            data->tech_mps[i]->set_text(data->tech_mps[i], obj->tech_mp_buf[i], -1);
            data->tech_mps[i]->set_palette(data->tech_mps[i], pal);
        } else {
            def_tech_icon(data->tech_icons[i], 0, 0);
        }
    }

    cur_tech = (u16)obj->tech_rec.techniques[obj->tech_cursor];
    if (cur_tech != 0) {
        s32 id = cur_tech & 0x1FFF;
        data->tech_desc_title->set_pos(data->tech_desc_title, 12, 148);
        data->tech_desc_title->set_text(data->tech_desc_title, cdload_module.files.get_file(records_language + 0xA2), id);
        data->tech_desc_title->set_palette(data->tech_desc_title, DL_PAL_CYAN);

        data->tech_desc->set_pos(data->tech_desc, 12, 164);
        data->tech_desc->set_text(data->tech_desc, cdload_module.files.get_file(records_language + 0x9B), id);
        data->tech_desc->set_palette(data->tech_desc, DL_PAL_WHITE);
    }

    if (obj->tech_feedback_timer > 0) {
        const char *fb = obj->tech_feedback_kind == 1
                             ? def_pick("Signature tech cannot be loaded.", "Tecnica exclusiva nao carregavel.",
                                        "Tech exclusive non chargeable.", "Spezialtech nicht ladbar.",
                                        "Tech esclusiva non caricabile.", "Tech exclusiva no cargable.")
                         : obj->tech_feedback_kind == 2
                             ? def_pick("This tech cannot be loaded.", "Esta tecnica nao pode ser carregada.",
                                        "Cette tech ne peut etre chargee.", "Diese Tech ist nicht ladbar.",
                                        "Questa tech non e caricabile.", "Esta tech no se puede cargar.")
                             : def_pick("Max 3 loaded techs per form.", "Maximo de 3 tecnicas por forma.",
                                        "Max 3 techs chargees par forme.", "Max. 3 geladene Techs pro Form.",
                                        "Max 3 tech caricate per forma.", "Max 3 techs cargadas por forma.");
        dl_ascii_to_glyph(fb, obj->tech_fb_buf, sizeof(obj->tech_fb_buf));
        data->tech_fb->set_pos(data->tech_fb, 12, 194);
        data->tech_fb->set_text(data->tech_fb, obj->tech_fb_buf, -1);
        data->tech_fb->set_palette(data->tech_fb, DL_PAL_RED);
    } else if (slot < 0) {
        dl_ascii_to_glyph(def_pick("Saved now - equip form to use in battle.", "Salvo - equipe a forma para usar.",
                                   "Sauve - equipez pour utiliser.", "Gespeichert - zum Nutzen ausruesten.",
                                   "Salvato - equipaggia per usare.", "Guardado - equipa para usar."),
                          obj->tech_fb_buf, sizeof(obj->tech_fb_buf));
        data->tech_fb->set_pos(data->tech_fb, 12, 194);
        data->tech_fb->set_text(data->tech_fb, obj->tech_fb_buf, -1);
        data->tech_fb->set_palette(data->tech_fb, DL_PAL_YELLOW);
    }

    dl_ascii_to_glyph(def_pick("\x80:Load  L1/R1:Form  \x81:Deck  Back", "\x80:Load  L1/R1:Forma  \x81:Deck  Voltar",
                               "\x80:Load  L1/R1:Forme  \x81:Deck  Retour", "\x80:Load  L1/R1:Form  \x81:Deck  Zurueck",
                               "\x80:Load  L1/R1:Forma  \x81:Deck  Indietro", "\x80:Load  L1/R1:Forma  \x81:Mazo  Volver"),
                      obj->foot_buf, sizeof(obj->foot_buf));
    data->foot->set_pos(data->foot, 8, 220);
    data->foot->set_text(data->foot, obj->foot_buf, -1);
    data->foot->set_palette(data->foot, DL_PAL_WHITE);
}

static void dl_fill_modal(DefLab *obj, DefLabData *data) {
    s32 member = gamestate_data.funcs.get_party_member(obj->compat.main->member);
    GamestateDigimon *dg = member >= 0 ? &gamestate_data.digimon[member] : NULL;
    s32 i;
    int p;

    if (obj->modal == DL_MODAL_NONE) {
        data->modal_hdr->set_visible(data->modal_hdr, 0);
        for (i = 0; i < 4; i++) {
            data->modal_rows[i]->set_visible(data->modal_rows[i], 0);
        }
        for (i = 0; i < 3; i++) {
            data->modal_cnts[i]->set_visible(data->modal_cnts[i], 0);
        }
        data->modal_foot->set_visible(data->modal_foot, 0);
        return;
    }

    if (obj->modal == DL_MODAL_EQUIP_BENCH) {
        s32 fid = obj->ordered_forms[obj->modal_return_view == DL_VIEW_TECHS ? obj->tech_form_idx : obj->form_sel];
        if (fid >= 3) {
            data->modal_hdr->set_text(data->modal_hdr, cdload_module.files.get_file(records_language + 0x4E),
                                      records_get_digimon_func(fid)->name_id);
        } else {
            dl_ascii_to_glyph("EQUIP", obj->modal_hdr_buf, sizeof(obj->modal_hdr_buf));
            data->modal_hdr->set_text(data->modal_hdr, obj->modal_hdr_buf, -1);
        }
        data->modal_hdr->set_palette(data->modal_hdr, DL_PAL_CYAN);

        for (i = 0; i < 3; i++) {
            if (obj->set_forms[i] >= 3) {
                s32 c = dl_count_loaded(member, obj->set_forms[i]);
                data->modal_rows[i]->set_text(data->modal_rows[i], cdload_module.files.get_file(records_language + 0x4E),
                                              records_get_digimon_func(obj->set_forms[i])->name_id);
                data->modal_rows[i]->set_palette(data->modal_rows[i],
                                                 (dg != NULL && dg->shown_form == obj->set_forms[i]) ? DL_PAL_YELLOW
                                                                                                     : DL_PAL_WHITE);
                p = 0;
                obj->modal_cnt_buf[i][0] = 0;
                def_glyph_count(obj->modal_cnt_buf[i], &p, sizeof(obj->modal_cnt_buf[i]), c);
                dl_glyph_append_ascii(obj->modal_cnt_buf[i], &p, sizeof(obj->modal_cnt_buf[i]), "/3");
                data->modal_cnts[i]->set_text(data->modal_cnts[i], obj->modal_cnt_buf[i], -1);
                data->modal_cnts[i]->set_palette(data->modal_cnts[i], c > 0 ? DL_PAL_GREEN : DL_PAL_GRAY);
            } else {
                dl_ascii_to_glyph(def_pick("Empty Slot", "Slot Vazio", "Vide", "Leer", "Vuoto", "Vacio"),
                                  obj->modal_row_buf[i], sizeof(obj->modal_row_buf[i]));
                data->modal_rows[i]->set_text(data->modal_rows[i], obj->modal_row_buf[i], -1);
                data->modal_rows[i]->set_palette(data->modal_rows[i], DL_PAL_GRAY);
                data->modal_cnts[i]->set_visible(data->modal_cnts[i], 0);
            }
        }
        dl_ascii_to_glyph(obj->modal_lead_on ? def_pick("\x82 Set as Lead: ON", "\x82 Forma Lider: SIM",
                                                        "\x82 Forme Leader: OUI", "\x82 Fuehrer-Form: AN",
                                                        "\x82 Forma Leader: SI", "\x82 Forma Lider: SI")
                                             : def_pick("\x82 Set as Lead: OFF", "\x82 Forma Lider: NAO",
                                                        "\x82 Forme Leader: NON", "\x82 Fuehrer-Form: AUS",
                                                        "\x82 Forma Leader: NO", "\x82 Forma Lider: NO"),
                          obj->modal_row_buf[3], sizeof(obj->modal_row_buf[3]));
        data->modal_rows[3]->set_text(data->modal_rows[3], obj->modal_row_buf[3], -1);
        data->modal_rows[3]->set_palette(data->modal_rows[3], obj->modal_lead_on ? DL_PAL_YELLOW : DL_PAL_GRAY);
        dl_ascii_to_glyph(def_pick("\x80:Equip  \x82:Lead  Back:Cancel", "\x80:Equipar  \x82:Lider  Voltar",
                                   "\x80:Equiper  \x82:Leader  Retour", "\x80:Ausr.  \x82:Fuehrer  Zurueck",
                                   "\x80:Equip  \x82:Leader  Indietro", "\x80:Equipar  \x82:Lider  Volver"),
                          obj->modal_foot_buf, sizeof(obj->modal_foot_buf));
        data->modal_foot->set_text(data->modal_foot, obj->modal_foot_buf, -1);
        data->modal_foot->set_palette(data->modal_foot, DL_PAL_WHITE);
    } else if (obj->modal == DL_MODAL_EQUIP_ACTIVE) {
        s32 fid = obj->ordered_forms[obj->modal_return_view == DL_VIEW_TECHS ? obj->tech_form_idx : obj->form_sel];
        s32 slot = dl_find_deck_slot(obj, fid);
        s32 is_lead = (dg != NULL && dg->shown_form == fid);

        p = 0;
        obj->modal_hdr_buf[0] = 0;
        dl_glyph_append_ascii(obj->modal_hdr_buf, &p, sizeof(obj->modal_hdr_buf), "DECK SLOT ");
        def_glyph_count(obj->modal_hdr_buf, &p, sizeof(obj->modal_hdr_buf), slot + 1);
        data->modal_hdr->set_text(data->modal_hdr, obj->modal_hdr_buf, -1);
        data->modal_hdr->set_palette(data->modal_hdr, DL_PAL_CYAN);

        dl_ascii_to_glyph(is_lead ? def_pick("Clear Lead (Rookie)", "Remover Lider (Base)", "Retirer Leader",
                                             "Fuehrer Entfernen", "Rimuovi Leader", "Quitar Lider")
                                  : def_pick("Set as Lead Form", "Definir Forma Lider", "Definir Leader",
                                             "Als Fuehrer Setzen", "Imposta Leader", "Fijar Forma Lider"),
                          obj->modal_row_buf[0], sizeof(obj->modal_row_buf[0]));
        data->modal_rows[0]->set_text(data->modal_rows[0], obj->modal_row_buf[0], -1);
        data->modal_rows[0]->set_palette(data->modal_rows[0], DL_PAL_YELLOW);
        data->modal_cnts[0]->set_visible(data->modal_cnts[0], 0);

        for (i = 0; i < 2; i++) {
            if (i < obj->modal_swap_count) {
                p = 0;
                obj->modal_row_buf[i + 1][0] = 0;
                dl_glyph_append_ascii(obj->modal_row_buf[i + 1], &p, sizeof(obj->modal_row_buf[i + 1]),
                                      def_pick("Swap with Slot ", "Trocar com Slot ", "Echanger Slot ",
                                               "Tauschen Slot ", "Scambia Slot ", "Cambiar Slot "));
                def_glyph_count(obj->modal_row_buf[i + 1], &p, sizeof(obj->modal_row_buf[i + 1]),
                                obj->modal_swap_targets[i] + 1);
                data->modal_rows[i + 1]->set_text(data->modal_rows[i + 1], obj->modal_row_buf[i + 1], -1);
                data->modal_rows[i + 1]->set_palette(data->modal_rows[i + 1], DL_PAL_WHITE);
            } else {
                data->modal_rows[i + 1]->set_visible(data->modal_rows[i + 1], 0);
            }
            data->modal_cnts[i + 1]->set_visible(data->modal_cnts[i + 1], 0);
        }
        data->modal_rows[3]->set_visible(data->modal_rows[3], 0);
        dl_ascii_to_glyph(def_pick("\x80:Confirm   Back:Cancel", "\x80:Confirmar   Voltar", "\x80:Confirmer  Retour",
                                   "\x80:Bestaetigen  Zurueck", "\x80:Conferma  Indietro", "\x80:Confirmar  Volver"),
                          obj->modal_foot_buf, sizeof(obj->modal_foot_buf));
        data->modal_foot->set_text(data->modal_foot, obj->modal_foot_buf, -1);
        data->modal_foot->set_palette(data->modal_foot, DL_PAL_WHITE);
    } else if (obj->modal == DL_MODAL_PARTY_SLOT) {
        dl_ascii_to_glyph(def_pick("SELECT PARTY SLOT", "ESCOLHA SLOT DA EQUIPE", "CHOISIR SLOT EQUIPE",
                                   "TEAM-SLOT WAEHLEN", "SCEGLI SLOT SQUADRA", "ELIGE SLOT EQUIPO"),
                          obj->modal_hdr_buf, sizeof(obj->modal_hdr_buf));
        data->modal_hdr->set_text(data->modal_hdr, obj->modal_hdr_buf, -1);
        data->modal_hdr->set_palette(data->modal_hdr, DL_PAL_CYAN);

        for (i = 0; i < 3; i++) {
            s32 pm = gamestate_data.funcs.get_party_member(i);
            s32 locked = def_hard_slot_closed(i);
            if (locked) {
                dl_ascii_to_glyph(def_pick("LOCKED (Hard Mode)", "BLOQUEADO (Dificil)", "VERROUILLE", "GESPERRT",
                                           "BLOCCATO", "BLOQUEADO"),
                                  obj->modal_row_buf[i], sizeof(obj->modal_row_buf[i]));
                data->modal_rows[i]->set_text(data->modal_rows[i], obj->modal_row_buf[i], -1);
                data->modal_rows[i]->set_palette(data->modal_rows[i], DL_PAL_GRAY);
            } else if (pm >= 0) {
                data->modal_rows[i]->set_text(data->modal_rows[i], (u8 *)gamestate_data.funcs.get_record(pm)->name, -1);
                data->modal_rows[i]->set_palette(data->modal_rows[i], DL_PAL_WHITE);
            } else {
                dl_ascii_to_glyph(def_pick("Empty (Add Partner)", "Vazio (Adicionar)", "Vide (Ajouter)",
                                           "Leer (Hinzufuegen)", "Vuoto (Aggiungi)", "Vacio (Anadir)"),
                                  obj->modal_row_buf[i], sizeof(obj->modal_row_buf[i]));
                data->modal_rows[i]->set_text(data->modal_rows[i], obj->modal_row_buf[i], -1);
                data->modal_rows[i]->set_palette(data->modal_rows[i], DL_PAL_GREEN);
            }
            data->modal_cnts[i]->set_visible(data->modal_cnts[i], 0);
        }
        data->modal_rows[3]->set_visible(data->modal_rows[3], 0);
        dl_ascii_to_glyph(def_pick("\x80:Change   Back:Cancel", "\x80:Trocar   Voltar", "\x80:Changer  Retour",
                                   "\x80:Wechseln  Zurueck", "\x80:Cambia  Indietro", "\x80:Cambiar  Volver"),
                          obj->modal_foot_buf, sizeof(obj->modal_foot_buf));
        data->modal_foot->set_text(data->modal_foot, obj->modal_foot_buf, -1);
        data->modal_foot->set_palette(data->modal_foot, DL_PAL_WHITE);
    }
}

static void dl_open_equip_modal(DefLab *obj, s32 return_view) {
    s32 fid = obj->ordered_forms[return_view == DL_VIEW_TECHS ? obj->tech_form_idx : obj->form_sel];
    s32 slot = dl_find_deck_slot(obj, fid);
    s32 i;

    obj->modal_return_view = return_view;
    obj->modal_anim = 0;
    obj->modal_cursor = 0;
    if (slot < 0) {
        obj->modal = DL_MODAL_EQUIP_BENCH;
        obj->modal_lead_on = 0;
        for (i = 0; i < 3; i++) {
            if (obj->set_forms[i] < 3) {
                obj->modal_cursor = i;
                break;
            }
        }
    } else {
        obj->modal = DL_MODAL_EQUIP_ACTIVE;
        obj->modal_swap_count = 0;
        for (i = 0; i < 3; i++) {
            if (i != slot && obj->set_forms[i] >= 3) {
                obj->modal_swap_targets[obj->modal_swap_count++] = i;
            }
        }
    }
    obj->dirty = 1;
}

static void dl_update_partner_sprite(DefLab *obj) {
    s32 digimon = DL_PARTY_DIGIMON(obj->compat.main->member);

    if (gfx_module.funcs.get_time() - obj->spr_time >= 12) {
        obj->spr_time = gfx_module.funcs.get_time();
        if (digimon >= 0) {
            StgdglabAnim *anim = &stgdglab_funcs.anims[digimon];
            if (anim->sprite[++obj->spr_frame] == -1 || obj->spr_frame >= 7) {
                obj->spr_frame = 0;
            }
        }
    }
}

static void dl_draw_partner_sprite(DefLab *obj, s32 x, s32 y, s32 depth) {
    s32 digimon = DL_PARTY_DIGIMON(obj->compat.main->member);
    Sprite spr;

    if (digimon < 0) {
        return;
    }
    sprite_init(&spr);
    spr.set_vram_pos(0x280, 0x100);
    spr.set_layer_id(DL_LAYER, depth);
    spr.draw(cdload_module.get_subfile_by_id(0x02C50000), stgdglab_funcs.anims[digimon].sprite[obj->spr_frame], x, y);
}

/* A technique's picture (def_tech_icon) only covers physical and magic; healing and support techniques keep the game's own
 * class sprite, which the stock Digi-Lab drew itself. The list windows leave it empty, so draw it where the picture goes. */
static void dl_draw_class_sprite(u16 tech, s32 x, s32 y) {
    s32 id = tech & 0x1FFF;
    Sprite spr;

    if (id == 0 || !def_tech_class_sprite(id)) {
        return;
    }
    sprite_init(&spr);
    spr.set_vram_pos(0x140, 0);
    spr.set_layer_id(DL_LAYER, 3);
    spr.draw(cdload_module.get_subfile_by_id(0x02860000), records_techniques[id - 1].element + 0x37, x, y);
}

static void dl_draw_backdrop(void) {
    s32 wide = port_video_widescreen_pad();

    dl_slant_ot(6, 218, 0, 70, 240, -38, -1, 16, 28, 52);
    dl_slant_ot(6, 74, 0, 44, 240, -38, -1, 12, 20, 38);
    dl_rect_ot(6, -wide, 0, 320 + wide * 2, 240, -1, 7, 11, 20);
}

static void dl_draw_modal(DefLab *obj, DefLabData *data) {
    s32 wide = port_video_widescreen_pad();
    s32 p = obj->modal_anim < 8 ? obj->modal_anim : 8;
    s32 slide = (8 - p) * (8 - p) * 2;
    s32 shake_x = 0, shake_y = 0;
    s32 mx = 40 + slide;
    s32 my = 48;
    s32 mw = 240;
    s32 mh = 140;
    s32 i;
    s32 rows = obj->modal == DL_MODAL_EQUIP_BENCH ? 3
               : obj->modal == DL_MODAL_EQUIP_ACTIVE ? (1 + obj->modal_swap_count)
                                                     : 3;

    if (obj->stamp_anim > 0 && obj->stamp_anim <= 10 && obj->stamp_anim >= 6) {
        shake_x = (obj->stamp_anim & 1) ? 3 : -3;
        shake_y = (obj->stamp_anim & 2) ? 2 : -2;
    }
    mx += shake_x;
    my += shake_y;

    data->modal_hdr->set_pos(data->modal_hdr, mx + 10, my + 8);
    for (i = 0; i < 3; i++) {
        s32 ry = my + 32 + i * 20;
        data->modal_rows[i]->set_pos(data->modal_rows[i], mx + (obj->modal == DL_MODAL_EQUIP_ACTIVE ? 16 : 34), ry);
        data->modal_cnts[i]->set_pos(data->modal_cnts[i], mx + mw - 34, ry);
    }
    data->modal_rows[3]->set_pos(data->modal_rows[3], mx + 12, my + 98);
    data->modal_foot->set_pos(data->modal_foot, mx + 10, my + mh - 20);

    if (p >= 8 && obj->modal_cursor >= 0 && obj->modal_cursor < rows) {
        s32 ry = my + 31 + obj->modal_cursor * 20;
        dl_slant_ot(1, mx + 4, ry, 8, 16, 2, -1, 44, 210, 140);
        dl_rect_ot(1, mx + 10, ry, mw - 16, 16, 1, 20, 74, 96);
        dl_rect_ot(1, mx + 10, ry, mw - 16, 1, -1, 120, 240, 255);
    }

    if (obj->modal == DL_MODAL_EQUIP_BENCH || obj->modal == DL_MODAL_PARTY_SLOT) {
        for (i = 0; i < 3; i++) {
            char tag[4] = { (char)('1' + i), 0, 0, 0 };
            dl_pill(1, mx + 14, my + 32 + i * 20, 14, 13, tag, 210, 154, 42, 255, 250, 224);
        }
    }

    dl_rect_ot(1, mx + 8, my + 93, mw - 16, 1, -1, 56, 128, 160);
    dl_panel(1, mx, my, mw, mh, 1);
    dl_rect_ot(2, -wide, 0, 320 + wide * 2, 240, 2, 140, 140, 140);
}

static void dl_draw(DefLab *obj, DefLabData *data) {
    s32 op = obj->open_anim < 10 ? obj->open_anim : 10;
    s32 hdr_dx = -((10 - op) * (10 - op));
    s32 tab_dx = obj->tab_anim * 3;
    s32 member = gamestate_data.funcs.get_party_member(obj->compat.main->member);
    GamestateDigimon *dg = member >= 0 ? &gamestate_data.digimon[member] : NULL;
    s32 i;

    dl_draw_backdrop();
    data->hdr->set_pos(data->hdr, 10 + hdr_dx, 5);
    dl_panel(5, hdr_dx, 0, 320, 22, 1);
    dl_panel(5, 0, 214, 320, 26, 0);

    if (obj->view == DL_VIEW_HUB) {
        GamestateStats stats;
        s32 top_h = 76 * op / 10;
        s32 bot_h = 104 * op / 10;
        if (top_h > 4) {
            dl_panel(5, 4 + tab_dx, 26, 122, top_h, 0);
            dl_panel(5, 130 + tab_dx, 26, 186, top_h, 0);
        }
        if (bot_h > 4) {
            dl_panel(5, 4 + tab_dx, 106, 122, bot_h, 0);
            dl_panel(5, 130, 106, 186, bot_h, 0);
            if (op < 10) {
                dl_rect_ot(5, 4, 106 + bot_h - 2, 312, 2, -1, 140, 244, 255);
            }
        }
        if (op >= 10 && member >= 0) {
            gamestate_data.funcs.get_stats(member, &stats);
            dl_draw_partner_sprite(obj, 12 + tab_dx, 32, 4);
            dl_bar(4, 12 + tab_dx, 74, 108, 4, stats.values[2], stats.values[3], 56, 208, 120);
            dl_bar(4, 12 + tab_dx, 93, 108, 4, stats.values[4], stats.values[5], 72, 176, 244);
            for (i = 0; i < 3; i++) {
                char tag[4] = { (char)('1' + i), 0, 0, 0 };
                u8 r = (dg != NULL && obj->set_forms[i] >= 3 && dg->shown_form == obj->set_forms[i]) ? 248 : 204;
                u8 g = (dg != NULL && obj->set_forms[i] >= 3 && dg->shown_form == obj->set_forms[i]) ? 196 : 148;
                dl_pill(4, 138 + tab_dx, 47 + i * 17, 14, 13, tag, r, g, 44, 255, 250, 224);
            }
        }
        if (op >= 10) {
            s32 ry = 119 + obj->hub_cursor * 21;
            dl_slant_ot(4, 134, ry, 8, 16, 2, -1, 44, 210, 140);
            dl_rect_ot(4, 140, ry, 172, 16, 1, 20, 74, 96);
            dl_rect_ot(4, 140, ry, 172, 1, -1, 120, 240, 255);
        }
    } else if (obj->view == DL_VIEW_FORMS) {
        s32 body_h = 184 * op / 10;
        if (body_h > 4) {
            dl_panel(5, 4 + tab_dx, 26, 152, body_h, 0);
            dl_panel(5, 160, 26, 156, body_h, 0);
            if (op < 10) {
                dl_rect_ot(5, 4, 26 + body_h - 2, 312, 2, -1, 140, 244, 255);
            }
        }
        if (op >= 10 && obj->form_count > 0) {
            s32 row = obj->form_sel - obj->form_top;
            if (row >= 0 && row < DL_FORM_ROWS) {
                s32 ry = 43 + row * 18;
                dl_slant_ot(4, 6 + tab_dx, ry, 7, 16, 2, -1, 44, 210, 140);
                dl_rect_ot(4, 11 + tab_dx, ry, 142, 16, 1, 20, 74, 96);
                dl_rect_ot(4, 11 + tab_dx, ry, 142, 1, -1, 120, 240, 255);
            }
            for (i = 0; i < DL_FORM_ROWS; i++) {
                s32 idx = obj->form_top + i;
                if (idx < obj->form_count) {
                    s32 id = obj->ordered_forms[idx];
                    s32 slot = dl_find_deck_slot(obj, id);
                    if (slot >= 0) {
                        char tag[4] = { (char)('1' + slot), 0, 0, 0 };
                        dl_pill(4, 12 + tab_dx, 44 + i * 18, 13, 13, tag, 210, 154, 42, 255, 250, 224);
                    }
                    if (idx == obj->active_count && obj->active_count > 0) {
                        dl_rect_ot(5, 10 + tab_dx, 42 + i * 18, 140, 1, -1, 64, 120, 152);
                    }
                }
            }
            {
                s32 sel_id = obj->ordered_forms[obj->form_sel];
                s32 slot = dl_find_deck_slot(obj, sel_id);
                if (slot >= 0) {
                    char btxt[12] = { 'D', 'E', 'C', 'K', ' ', (char)('1' + slot), 0 };
                    dl_pill(4, 166, 48, 52, 13, btxt, 36, 156, 88, 240, 255, 244);
                } else {
                    dl_pill(4, 166, 48, 48, 13, "BENCH", 132, 96, 36, 255, 244, 214);
                }
                if (dg != NULL && dg->shown_form == sel_id) {
                    dl_pill(4, 224, 48, 38, 13, "LEAD", 224, 168, 48, 255, 252, 224);
                }
            }
            dl_rect_ot(5, 164, 64, 148, 1, -1, 56, 128, 160);
            if (!obj->right_stats && member >= 0) {
                GamestateForm sform;
                s32 fid = obj->ordered_forms[obj->form_sel];
                if (fid >= 3 && gamestate_data.funcs.get_form(member, fid, &sform) >= 0) {
                    for (i = 0; i < 6; i++) {
                        dl_draw_class_sprite((u16)sform.techniques[i], 166, 88 + i * 19);
                    }
                }
            }
        }
    } else if (obj->view == DL_VIEW_TECHS) {
        s32 top_h = 114 * op / 10;
        s32 bot_h = 66 * op / 10;
        s32 slot = dl_find_deck_slot(obj, obj->tech_rec.id);

        if (top_h > 4) {
            dl_panel(5, 4 + tab_dx, 26, 312, top_h, 1);
        }
        if (bot_h > 4) {
            dl_panel(5, 4, 144, 312, bot_h, 0);
        }
        if (op >= 10) {
            s32 ry = 48 + obj->tech_cursor * 15;
            dl_slant_ot(4, 8 + tab_dx, ry, 8, 14, 2, -1, 44, 210, 140);
            dl_rect_ot(4, 14 + tab_dx, ry, 296, 14, 1, 20, 74, 96);
            dl_rect_ot(4, 14 + tab_dx, ry, 296, 1, -1, 120, 240, 255);

            for (i = 0; i < 6; i++) {
                u16 tech = (u16)obj->tech_rec.techniques[i];
                s32 by = 49 + i * 15;
                dl_draw_class_sprite(tech, 20, by);
                if (tech == 0) {
                    continue;
                }
                if (tech & 0x8000) {
                    dl_pill(4, 262 + tab_dx, by, 44, 12, "SIG", 118, 58, 164, 245, 232, 255);
                } else if (tech & 0x4000) {
                    s32 pulse = (obj->pulse_anim > 0 && obj->pulse_row == i) ? 40 : 0;
                    if (slot >= 0) {
                        dl_pill(4, 262 + tab_dx, by, 44, 12, "SET", (u8)(36 + pulse), (u8)(156 + pulse),
                                (u8)(88 + pulse), 245, 255, 248);
                    } else {
                        dl_pill(4, 262 + tab_dx, by, 44, 12, "SAVED", (u8)(132 + pulse), (u8)(96 + pulse),
                                (u8)(36 + pulse), 255, 246, 220);
                    }
                }
            }
        }
    }

    if (obj->modal != DL_MODAL_NONE) {
        dl_draw_modal(obj, data);
    }

    if (obj->stamp_anim > 0) {
        s32 sc = obj->stamp_anim > 10 ? (100 + (obj->stamp_anim - 10) * 24) : (obj->stamp_anim > 6 ? 92 : 100);
        dl_draw_stamp(252, 54, "EQUIPPED!", 36, 168, 96, sc);
        if (obj->stamp_anim >= 8 && obj->stamp_anim <= 11) {
            dl_rect_ot(0, 0, 0, 320, 240, 1, 36, 96, 84);
        }
    }
}

static void dl_draw_mini_partner_card(DefLab *obj, DefLabData *data, s32 x, s32 y, s32 w, s32 h) {
    dl_panel(5, x, y, w, h, 0);
    dl_draw_partner_sprite(obj, x + 8, y + 1, 4); /* higher than the hub's: the card's HP row starts at y + 32 */
    dl_fill_partner_card(obj, data, x, y, 3);
}

static void dl_handle_modal_input(DefLab *obj) {
    s32 member = gamestate_data.funcs.get_party_member(obj->compat.main->member);
    GamestateDigimon *dg = member >= 0 ? &gamestate_data.digimon[member] : NULL;
    s32 rows = obj->modal == DL_MODAL_EQUIP_BENCH ? 3
               : obj->modal == DL_MODAL_EQUIP_ACTIVE ? (1 + obj->modal_swap_count)
                                                     : 3;

    if (PAD_PRESSED(4) || PAD_REPEAT(4)) {
        if (--obj->modal_cursor < 0) {
            obj->modal_cursor = rows - 1;
        }
        sound_module.play(DL_SND_MOVE);
        obj->dirty = 1;
    } else if (PAD_PRESSED(6) || PAD_REPEAT(6)) {
        if (++obj->modal_cursor >= rows) {
            obj->modal_cursor = 0;
        }
        sound_module.play(DL_SND_MOVE);
        obj->dirty = 1;
    } else if (obj->modal == DL_MODAL_EQUIP_BENCH && PAD_PRESSED(0xC)) {
        obj->modal_lead_on = !obj->modal_lead_on;
        sound_module.play(DL_SND_MOVE);
        obj->dirty = 1;
    } else if (PAD_PRESSED(0xE)) {
        sound_module.play(DL_SND_BACK);
        obj->modal = DL_MODAL_NONE;
        obj->ignore_input = 1;
        obj->dirty = 1;
    } else if (PAD_PRESSED(0xD)) {
        if (obj->modal == DL_MODAL_EQUIP_BENCH && member >= 0) {
            s32 fid = obj->ordered_forms[obj->modal_return_view == DL_VIEW_TECHS ? obj->tech_form_idx : obj->form_sel];
            s32 old_id = obj->set_forms[obj->modal_cursor];
            s32 i;
            if (obj->modal_return_view == DL_VIEW_TECHS) {
                dl_save_tech_record(obj);
            }
            obj->set_forms[obj->modal_cursor] = (s16)fid;
            DL_SET_CHOSEN(member, obj->set_forms);
            if (dg != NULL) {
                if (obj->modal_lead_on) {
                    dg->shown_form = fid;
                } else if (old_id >= 3 && dg->shown_form == old_id) {
                    dg->shown_form = 0;
                }
            }
            dl_rebuild_forms(obj);
            for (i = 0; i < obj->form_count; i++) {
                if (obj->ordered_forms[i] == fid) {
                    obj->form_sel = i;
                    if (obj->modal_return_view == DL_VIEW_TECHS) {
                        dl_load_tech_record(obj, i);
                    }
                    break;
                }
            }
            if (obj->form_sel < obj->form_top) {
                obj->form_top = obj->form_sel;
            } else if (obj->form_sel >= obj->form_top + DL_FORM_ROWS) {
                obj->form_top = obj->form_sel - DL_FORM_ROWS + 1;
            }
            sound_module.play(DL_SND_OK);
            obj->stamp_anim = 14;
            obj->modal = DL_MODAL_NONE;
            obj->ignore_input = 1;
            obj->dirty = 1;
        } else if (obj->modal == DL_MODAL_EQUIP_ACTIVE && member >= 0) {
            s32 fid = obj->ordered_forms[obj->modal_return_view == DL_VIEW_TECHS ? obj->tech_form_idx : obj->form_sel];
            s32 slot = dl_find_deck_slot(obj, fid);
            if (obj->modal_cursor == 0 && dg != NULL) {
                dg->shown_form = (dg->shown_form == fid) ? 0 : fid;
                sound_module.play(DL_SND_OK);
            } else if (slot >= 0 && obj->modal_cursor - 1 < obj->modal_swap_count) {
                s32 other = obj->modal_swap_targets[obj->modal_cursor - 1];
                s16 tmp = obj->set_forms[slot];
                s32 i;
                if (obj->modal_return_view == DL_VIEW_TECHS) {
                    dl_save_tech_record(obj);
                }
                obj->set_forms[slot] = obj->set_forms[other];
                obj->set_forms[other] = tmp;
                DL_SET_CHOSEN(member, obj->set_forms);
                dl_rebuild_forms(obj);
                for (i = 0; i < obj->form_count; i++) {
                    if (obj->ordered_forms[i] == fid) {
                        obj->form_sel = i;
                        if (obj->modal_return_view == DL_VIEW_TECHS) {
                            dl_load_tech_record(obj, i);
                        }
                        break;
                    }
                }
                sound_module.play(DL_SND_OK);
            }
            obj->modal = DL_MODAL_NONE;
            obj->ignore_input = 1;
            obj->dirty = 1;
        } else if (obj->modal == DL_MODAL_PARTY_SLOT) {
            if (def_hard_slot_closed(obj->modal_cursor)) {
                sound_module.play(DL_SND_BACK);
            } else {
                sound_module.play(DL_SND_OK);
                obj->compat.main->member = obj->modal_cursor;
                obj->modal = DL_MODAL_NONE;
                obj->compat.entry = 0;
                obj->compat.chosen = 1;
                obj->swap_card_shown = 1;
                obj->was_chosen = 1;
            }
        }
    }
}

static void dl_switch_partner(DefLab *obj, s32 dir) {
    if (obj->compat.main->member_count <= 1) {
        return;
    }
    obj->compat.main->member += dir;
    if (obj->compat.main->member < 0) {
        obj->compat.main->member = obj->compat.main->member_count - 1;
    } else if (obj->compat.main->member >= obj->compat.main->member_count) {
        obj->compat.main->member = 0;
    }
    obj->spr_frame = 0;
    obj->tab_anim = dir > 0 ? 8 : -8;
    obj->form_sel = 0;
    obj->form_top = 0;
    dl_rebuild_forms(obj);
    sound_module.play(DL_SND_SWITCH);
    obj->dirty = 1;
}

static void dl_handle_hub_input(DefLab *obj, DefLabData *data) {
    if (PAD_PRESSED(0xA) || PAD_PRESSED(7)) {
        dl_switch_partner(obj, -1);
    } else if (PAD_PRESSED(0xB) || PAD_PRESSED(5)) {
        dl_switch_partner(obj, 1);
    } else if (PAD_PRESSED(4) || PAD_REPEAT(4)) {
        if (--obj->hub_cursor < 0) {
            obj->hub_cursor = 3;
        }
        sound_module.play(DL_SND_MOVE);
    } else if (PAD_PRESSED(6) || PAD_REPEAT(6)) {
        if (++obj->hub_cursor >= 4) {
            obj->hub_cursor = 0;
        }
        sound_module.play(DL_SND_MOVE);
    } else if (PAD_PRESSED(0xD) && obj->hub_cursor == 1) {
        if (def_evohint_enabled()) {
            sound_module.play(DL_SND_OK);
            dl_hide_all(obj, data);
            def_evohint_open(DL_LAYER, obj->compat.main->member);
            obj->evohint_open = 1;
        } else {
            sound_module.play(DL_SND_BACK);
        }
    } else if (PAD_PRESSED(0xD) && obj->hub_cursor == 2) {
        sound_module.play(DL_SND_OK);
        obj->modal = DL_MODAL_PARTY_SLOT;
        obj->modal_cursor = obj->compat.main->member;
        obj->modal_anim = 0;
        obj->dirty = 1;
    } else if (PAD_PRESSED(0xD) && obj->hub_cursor == 3) {
        sound_module.play(DL_SND_OK);
        dl_hide_all(obj, data);
        obj->compat.entry = 2;
        obj->compat.chosen = 1;
        obj->was_chosen = 1;
    } else if (PAD_PRESSED(0xD) && obj->hub_cursor == 0) {
        if (obj->form_count == 0) {
            sound_module.play(DL_SND_BACK);
        } else {
            sound_module.play(DL_SND_OK);
            obj->view = DL_VIEW_FORMS;
            obj->open_anim = 0;
            obj->dirty = 1;
        }
    } else if (PAD_PRESSED(0xE)) {
        sound_module.play(DL_SND_BACK);
        dl_hide_all(obj, data);
        obj->compat.main->fade_out(obj->compat.main);
        ((void (*)(Object *, s32))obj->compat.base.set_state)((Object *)obj, OBJECT_STATE_END);
    }
}

static void dl_handle_forms_input(DefLab *obj) {
    if (PAD_PRESSED(0xA)) {
        dl_switch_partner(obj, -1);
        if (obj->form_count == 0) {
            obj->view = DL_VIEW_HUB;
            obj->open_anim = 0;
        }
    } else if (PAD_PRESSED(0xB)) {
        dl_switch_partner(obj, 1);
        if (obj->form_count == 0) {
            obj->view = DL_VIEW_HUB;
            obj->open_anim = 0;
        }
    } else if (PAD_PRESSED(4) || PAD_REPEAT(4)) {
        if (obj->form_sel > 0) {
            obj->form_sel--;
            if (obj->form_sel < obj->form_top) {
                obj->form_top = obj->form_sel;
            }
            sound_module.play(DL_SND_MOVE);
            obj->dirty = 1;
        }
    } else if (PAD_PRESSED(6) || PAD_REPEAT(6)) {
        if (obj->form_sel + 1 < obj->form_count) {
            obj->form_sel++;
            if (obj->form_sel >= obj->form_top + DL_FORM_ROWS) {
                obj->form_top = obj->form_sel - DL_FORM_ROWS + 1;
            }
            sound_module.play(DL_SND_MOVE);
            obj->dirty = 1;
        }
    } else if (PAD_PRESSED(7) || PAD_REPEAT(7)) {
        if (obj->form_sel > 0) {
            obj->form_sel = obj->form_sel > DL_FORM_ROWS ? obj->form_sel - DL_FORM_ROWS : 0;
            obj->form_top = obj->form_sel;
            sound_module.play(DL_SND_MOVE);
            obj->dirty = 1;
        }
    } else if (PAD_PRESSED(5) || PAD_REPEAT(5)) {
        if (obj->form_sel + 1 < obj->form_count) {
            obj->form_sel += DL_FORM_ROWS;
            if (obj->form_sel >= obj->form_count) {
                obj->form_sel = obj->form_count - 1;
            }
            if (obj->form_sel >= obj->form_top + DL_FORM_ROWS) {
                obj->form_top = obj->form_sel - DL_FORM_ROWS + 1;
            }
            sound_module.play(DL_SND_MOVE);
            obj->dirty = 1;
        }
    } else if (PAD_PRESSED(0xC)) {
        obj->right_stats = !obj->right_stats;
        sound_module.play(DL_SND_MOVE);
        obj->dirty = 1;
    } else if (PAD_PRESSED(0xF)) {
        sound_module.play(DL_SND_OK);
        dl_open_equip_modal(obj, DL_VIEW_FORMS);
    } else if (PAD_PRESSED(0xD)) {
        sound_module.play(DL_SND_OK);
        obj->tech_cursor = 0;
        obj->tech_feedback_timer = 0;
        dl_load_tech_record(obj, obj->form_sel);
        obj->view = DL_VIEW_TECHS;
        obj->open_anim = 0;
        obj->dirty = 1;
    } else if (PAD_PRESSED(0xE)) {
        sound_module.play(DL_SND_BACK);
        obj->view = DL_VIEW_HUB;
        obj->open_anim = 0;
        obj->dirty = 1;
    }
}

static void dl_handle_techs_input(DefLab *obj) {
    if (PAD_PRESSED(4) || PAD_REPEAT(4)) {
        if (obj->tech_cursor > 0) {
            obj->tech_cursor--;
            sound_module.play(DL_SND_MOVE);
            obj->dirty = 1;
        }
    } else if (PAD_PRESSED(6) || PAD_REPEAT(6)) {
        if (obj->tech_cursor < 5) {
            obj->tech_cursor++;
            sound_module.play(DL_SND_MOVE);
            obj->dirty = 1;
        }
    } else if (PAD_PRESSED(0xA) || PAD_PRESSED(0xB)) {
        if (obj->form_count > 1) {
            s32 dir = PAD_PRESSED(0xB) ? 1 : -1;
            s32 next = obj->tech_form_idx + dir;
            if (next < 0) {
                next = obj->form_count - 1;
            } else if (next >= obj->form_count) {
                next = 0;
            }
            dl_save_tech_record(obj);
            dl_load_tech_record(obj, next);
            obj->form_sel = next;
            if (obj->form_sel < obj->form_top) {
                obj->form_top = obj->form_sel;
            } else if (obj->form_sel >= obj->form_top + DL_FORM_ROWS) {
                obj->form_top = obj->form_sel - DL_FORM_ROWS + 1;
            }
            obj->tech_feedback_timer = 0;
            obj->tab_anim = dir > 0 ? 8 : -8;
            sound_module.play(DL_SND_SWITCH);
            obj->dirty = 1;
        }
    } else if (PAD_PRESSED(0xD)) {
        u16 tech = (u16)obj->tech_rec.techniques[obj->tech_cursor];
        if (tech == 0) {
            sound_module.play(DL_SND_BACK);
        } else if (tech & 0x4000) {
            obj->tech_rec.techniques[obj->tech_cursor] &= ~0x4000;
            obj->tech_set_count--;
            dl_save_tech_record(obj);
            obj->pulse_anim = 5;
            obj->pulse_row = obj->tech_cursor;
            obj->tech_feedback_timer = 0;
            sound_module.play(DL_SND_OK);
            obj->dirty = 1;
        } else if (tech & 0x8000) {
            obj->tech_feedback_kind = 1;
            obj->tech_feedback_timer = 90;
            sound_module.play(DL_SND_BACK);
            obj->dirty = 1;
        } else if (!(tech & 0x2000)) {
            obj->tech_feedback_kind = 2;
            obj->tech_feedback_timer = 90;
            sound_module.play(DL_SND_BACK);
            obj->dirty = 1;
        } else if (obj->tech_set_count >= 3) {
            obj->tech_feedback_kind = 3;
            obj->tech_feedback_timer = 90;
            sound_module.play(DL_SND_BACK);
            obj->dirty = 1;
        } else {
            obj->tech_rec.techniques[obj->tech_cursor] |= 0x4000;
            obj->tech_set_count++;
            dl_save_tech_record(obj);
            obj->pulse_anim = 5;
            obj->pulse_row = obj->tech_cursor;
            obj->tech_feedback_timer = 0;
            sound_module.play(DL_SND_OK);
            obj->dirty = 1;
        }
    } else if (PAD_PRESSED(0xF)) {
        sound_module.play(DL_SND_OK);
        dl_open_equip_modal(obj, DL_VIEW_TECHS);
    } else if (PAD_PRESSED(0xE)) {
        dl_save_tech_record(obj);
        sound_module.play(DL_SND_BACK);
        obj->view = DL_VIEW_FORMS;
        obj->open_anim = 0;
        obj->dirty = 1;
    }
}

static void def_lab_open(StgdglabMenu *m) {
    DefLab *obj = (DefLab *)m;
    obj->swap_card_shown = 1;
}

static void def_lab_close(StgdglabMenu *m) {
    DefLab *obj = (DefLab *)m;
    obj->swap_card_shown = 0;
}

static void def_lab_update(DefLab *obj, DefLabData *data) {
    switch (obj->compat.base.state) {
    case OBJECT_STATE_INIT:
    default:
        ((void (*)(Object *))obj->compat.base.next_state)((Object *)obj);
        dl_create_windows(obj, data);
        dl_clamp_member(obj);
        dl_rebuild_forms(obj);
        obj->open_anim = 0;
        obj->dirty = 1;
        break;
    case OBJECT_STATE_RUN:
        dl_update_partner_sprite(obj);

        if (obj->evohint_open) {
            if (def_evohint_slot() != obj->compat.main->member) {
                obj->compat.main->member = def_evohint_slot();
                obj->spr_frame = 0;
            }
            dl_draw_mini_partner_card(obj, data, 4, 4, 222, 68);
            if (def_evohint_frame()) {
                obj->evohint_open = 0;
                dl_clamp_member(obj);
                dl_rebuild_forms(obj);
                obj->open_anim = 0;
                obj->ignore_input = 1;
                obj->dirty = 1;
            }
            break;
        }

        if (obj->compat.chosen != 0) {
            if (obj->compat.entry == 0 && obj->swap_card_shown) {
                dl_hide_all(obj, data);
                dl_draw_mini_partner_card(obj, data, 0, 19, 144, 58);
            } else {
                dl_hide_all(obj, data);
            }
            break;
        }

        if (obj->was_chosen) {
            obj->was_chosen = 0;
            dl_clamp_member(obj);
            dl_rebuild_forms(obj);
            obj->open_anim = 0;
            obj->ignore_input = 1;
            obj->dirty = 1;
        }

        if (obj->open_anim < 10) {
            obj->open_anim++;
        }
        if (obj->tab_anim > 0) {
            obj->tab_anim--;
        } else if (obj->tab_anim < 0) {
            obj->tab_anim++;
        }
        if (obj->modal != DL_MODAL_NONE && obj->modal_anim < 8) {
            obj->modal_anim++;
        }
        if (obj->pulse_anim > 0) {
            obj->pulse_anim--;
        }
        if (obj->stamp_anim > 0) {
            obj->stamp_anim--;
        }
        if (obj->tech_feedback_timer > 0) {
            obj->tech_feedback_timer--;
            if (obj->tech_feedback_timer == 0) {
                obj->dirty = 1;
            }
        }

        if (obj->ignore_input) {
            obj->ignore_input = 0;
        } else if (obj->open_anim >= 10) {
            if (obj->modal != DL_MODAL_NONE) {
                if (obj->modal_anim >= 8) {
                    dl_handle_modal_input(obj);
                }
            } else if (obj->view == DL_VIEW_HUB) {
                dl_handle_hub_input(obj, data);
            } else if (obj->view == DL_VIEW_FORMS) {
                dl_handle_forms_input(obj);
            } else if (obj->view == DL_VIEW_TECHS) {
                dl_handle_techs_input(obj);
            }
        }

        if (obj->compat.base.state != OBJECT_STATE_RUN || obj->evohint_open || obj->compat.chosen != 0) {
            break;
        }

        if (obj->dirty) {
            obj->dirty = 0;
            if (obj->view == DL_VIEW_HUB) {
                dl_fill_hub(obj, data);
            } else if (obj->view == DL_VIEW_FORMS) {
                dl_fill_forms(obj, data);
            } else if (obj->view == DL_VIEW_TECHS) {
                dl_fill_techs(obj, data);
            }
            dl_fill_modal(obj, data);
        }

        dl_draw(obj, data);
        break;
    case OBJECT_STATE_DONE:
    case OBJECT_STATE_END:
        break;
    }
}

StgdglabMenu *def_lab_create(StgdglabMain *main) {
    DefLab *obj = object_new(def_lab_update, sizeof(DefLab), sizeof(DefLabData));

    obj->compat.open = def_lab_open;
    obj->compat.close = def_lab_close;
    obj->compat.layer_id = DL_LAYER;
    obj->compat.ot_depth = 2;
    obj->compat.main = main;
    return &obj->compat;
}
