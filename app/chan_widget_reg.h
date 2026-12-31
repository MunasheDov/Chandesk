#pragma once

/*
 * ChanDesk Official Domain Widget Registry & Reusable Domain Primitives (Pure C11).
 *
 * Architectural Rule (enforced by base/base_ui_verify.h + ./nob verify-ui):
 *   - Generic controls MUST use base/base_ui.h (ui_button, ui_icon_button, ui_list_row,
 *     ui_link_text, ui_checkbox, ui_slider, ui_textbox, ui_scrollbar, ui_menu_list).
 *   - Domain-specific interactive widgets MUST be registered here (or in app/chan_widgets.c)
 *     and exposed as typed reusable functions—never handrolled ad-hoc in view/popover files.
 */

#include "base/base_ui.h"

enum {
    CHAN_WT_CHROME_BAR     = UI_WT_APP_BASE + 0,
    CHAN_WT_VIEWPORT       = UI_WT_APP_BASE + 1,
    CHAN_WT_POPOVER        = UI_WT_APP_BASE + 2,
    CHAN_WT_HOVERCARD      = UI_WT_APP_BASE + 3,
    CHAN_WT_TAB            = UI_WT_APP_BASE + 4,
    CHAN_WT_TAB_CLOSE      = UI_WT_APP_BASE + 5,
    CHAN_WT_WIN_BTN        = UI_WT_APP_BASE + 6,
    CHAN_WT_QUICK_BOARD    = UI_WT_APP_BASE + 7,
    CHAN_WT_CATALOG_CARD   = UI_WT_APP_BASE + 8,
    CHAN_WT_POST_CARD      = UI_WT_APP_BASE + 9,
    CHAN_WT_MEDIA_SLOT     = UI_WT_APP_BASE + 10,
    CHAN_WT_COMMENT_SPAN   = UI_WT_APP_BASE + 11,
    CHAN_WT_VIDEO_PLAYER   = UI_WT_APP_BASE + 12,
    CHAN_WT_VIDEO_SCRUBBER = UI_WT_APP_BASE + 13,
    CHAN_WT_CODEBLOCK      = UI_WT_APP_BASE + 14,
    CHAN_WT_TREEMAP_CANVAS = UI_WT_APP_BASE + 15,
    CHAN_WT_GALLERY_STAGE  = UI_WT_APP_BASE + 16,
    CHAN_WT_GALLERY_THUMB  = UI_WT_APP_BASE + 17,
    CHAN_WT_QR_PANEL       = UI_WT_APP_BASE + 18,
    CHAN_WT_QR_DRAG        = UI_WT_APP_BASE + 19,
    CHAN_WT_QR_DROPZONE    = UI_WT_APP_BASE + 20,
    CHAN_WT_QR_CAPTCHA     = UI_WT_APP_BASE + 21,
};

#if defined(BASE_UI_VERIFY) && BASE_UI_VERIFY

static inline void chan_ui_verify_register_app(UiVerify *v) {
    if (!v) return;
    ui_verify_register_origin(v, "app/chan_widget_reg.h");
    ui_verify_register_origin(v, "app/chan_widgets.c");
    ui_verify_register_type(v, CHAN_WT_CHROME_BAR,     "chrome_bar",   UI_WK_SURFACE);
    ui_verify_register_type(v, CHAN_WT_VIEWPORT,       "viewport",     UI_WK_SURFACE);
    ui_verify_register_type(v, CHAN_WT_POPOVER,        "popover",      UI_WK_SURFACE);
    ui_verify_register_type(v, CHAN_WT_HOVERCARD,      "hovercard",    UI_WK_SURFACE);
    ui_verify_register_type(v, CHAN_WT_TAB,            "tab",          UI_WK_INTERACTIVE);
    ui_verify_register_type(v, CHAN_WT_TAB_CLOSE,      "tab_close",    UI_WK_INTERACTIVE);
    ui_verify_register_type(v, CHAN_WT_WIN_BTN,        "win_btn",      UI_WK_INTERACTIVE);
    ui_verify_register_type(v, CHAN_WT_QUICK_BOARD,    "quick_board",  UI_WK_INTERACTIVE);
    ui_verify_register_type(v, CHAN_WT_CATALOG_CARD,   "catalog_card", UI_WK_INTERACTIVE);
    ui_verify_register_type(v, CHAN_WT_POST_CARD,      "post_card",    UI_WK_SURFACE);
    ui_verify_register_type(v, CHAN_WT_MEDIA_SLOT,     "media",        UI_WK_INTERACTIVE);
    ui_verify_register_type(v, CHAN_WT_COMMENT_SPAN,   "span",         UI_WK_INTERACTIVE);
    ui_verify_register_type(v, CHAN_WT_VIDEO_PLAYER,   "video_player", UI_WK_INTERACTIVE);
    ui_verify_register_type(v, CHAN_WT_VIDEO_SCRUBBER, "vid_scrubber", UI_WK_INTERACTIVE);
    ui_verify_register_type(v, CHAN_WT_CODEBLOCK,      "codeblock",    UI_WK_SURFACE);
    ui_verify_register_type(v, CHAN_WT_TREEMAP_CANVAS, "treemap",      UI_WK_INTERACTIVE);
    ui_verify_register_type(v, CHAN_WT_GALLERY_STAGE,  "gal_stage",    UI_WK_INTERACTIVE);
    ui_verify_register_type(v, CHAN_WT_GALLERY_THUMB,  "gal_thumb",    UI_WK_INTERACTIVE);
    ui_verify_register_type(v, CHAN_WT_QR_PANEL,       "qr_panel",     UI_WK_SURFACE);
    ui_verify_register_type(v, CHAN_WT_QR_DRAG,        "qr_drag",      UI_WK_INTERACTIVE);
    ui_verify_register_type(v, CHAN_WT_QR_DROPZONE,    "qr_drop",      UI_WK_INTERACTIVE);
    ui_verify_register_type(v, CHAN_WT_QR_CAPTCHA,     "qr_captcha",   UI_WK_INTERACTIVE);
}

#define CHAN_REG_BEGIN(c, wt, kind, lbl, r, fl, cf, cl) \
    UI_VERIFY_SCOPE_BEGIN((c), (wt), (kind), (lbl), (r), (fl), __FILE__, (cf), (cl))
#define CHAN_REG_END(c) UI_VERIFY_SCOPE_END(c)

#else

static inline void chan_ui_verify_register_app(UiVerify *v) { (void)v; }
#define CHAN_REG_BEGIN(c, wt, kind, lbl, r, fl, cf, cl) ((void)0)
#define CHAN_REG_END(c) ((void)0)

#endif

/* ---- Official Surface Containers (Non-Interactive: Never Authorize Raw Hits) ---- */

static inline void chan_surface_begin_impl(SwCanvas *c, UiWidgetType wt, Str name, Rect r,
                                           UiWidgetFlags fl UI_SRC_PARAMS) {
    (void)c;
    (void)wt;
    (void)name;
    (void)r;
    (void)fl;
    CHAN_REG_BEGIN(c, wt, UI_WK_SURFACE, name, r, fl, ui_f_, ui_l_);
}

static inline void chan_surface_end(SwCanvas *c) {
    (void)c;
    CHAN_REG_END(c);
}

/* ---- Official Domain Interactive Widgets ---- */

static inline UiBtnResult chan_quick_board_link_impl(const UiFrame *ui, Rect r, Str code, i32 font_px,
                                                     i32 pad_x, i32 text_y, b32 is_cur,
                                                     Color cur_col, Color normal_col, Color hot_col UI_SRC_PARAMS) {
    CHAN_REG_BEGIN(ui->c, CHAN_WT_QUICK_BOARD, UI_WK_INTERACTIVE, code, r, UI_WF_ENABLED, ui_f_, ui_l_);
    UiBtnResult res = {0};
    b32 hot = ui->allow_input && rect_contains_raw(r, ui->inp->mouse_x, ui->inp->mouse_y);
    res.hovered = hot;
    if (hot) {
        if (ui->cursor) *ui->cursor = OS_CURSOR_HAND;
        if (ui->inp->btn_pressed[OS_MBTN_LEFT])   res.clicked = 1;
        if (ui->inp->btn_pressed[OS_MBTN_MIDDLE]) res.middle_clicked = 1;
    }
    draw_text_deco(ui->c, is_cur ? OS_FONT_BOLD : OS_FONT_REGULAR, font_px,
                   r.x + pad_x, text_y, code,
                   is_cur ? cur_col : (hot ? hot_col : normal_col),
                   hot ? DECO_UNDERLINE : DECO_NONE);
    CHAN_REG_END(ui->c);
    return res;
}

static inline b32 chan_win_btn_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                          Str name, Rect hit_r UI_SRC_PARAMS) {
    CHAN_REG_BEGIN(c, CHAN_WT_WIN_BTN, UI_WK_INTERACTIVE, name, hit_r, UI_WF_ENABLED, ui_f_, ui_l_);
    (void)c;
    (void)name;
    return allow && rect_contains_raw(hit_r, inp->mouse_x, inp->mouse_y);
}

static inline void chan_win_btn_end(SwCanvas *c) {
    (void)c;
    CHAN_REG_END(c);
}

static inline b32 chan_tab_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                      Str label, Rect tr UI_SRC_PARAMS) {
    CHAN_REG_BEGIN(c, CHAN_WT_TAB, UI_WK_INTERACTIVE, label, tr,
                   UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP, ui_f_, ui_l_);
    (void)c;
    (void)label;
    return allow && rect_contains_raw(tr, inp->mouse_x, inp->mouse_y);
}

static inline b32 chan_tab_close_hit_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                          Rect xr UI_SRC_PARAMS) {
    CHAN_REG_BEGIN(c, CHAN_WT_TAB_CLOSE, UI_WK_INTERACTIVE, STR("x"), xr, UI_WF_ENABLED, ui_f_, ui_l_);
    (void)c;
    return allow && rect_contains_raw(xr, inp->mouse_x, inp->mouse_y);
}

static inline void chan_tab_close_end(SwCanvas *c) {
    (void)c;
    CHAN_REG_END(c);
}

static inline void chan_tab_end(SwCanvas *c) {
    (void)c;
    CHAN_REG_END(c);
}

static inline b32 chan_catalog_card_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                               Str label, Rect cr UI_SRC_PARAMS) {
    CHAN_REG_BEGIN(c, CHAN_WT_CATALOG_CARD, UI_WK_INTERACTIVE, label, cr,
                   UI_WF_ENABLED | UI_WF_ALLOW_OVERFLOW | UI_WF_ALLOW_TEXT_CLIP, ui_f_, ui_l_);
    (void)c;
    (void)label;
    return allow && rect_contains_raw(cr, inp->mouse_x, inp->mouse_y);
}

static inline void chan_catalog_card_end(SwCanvas *c) {
    (void)c;
    CHAN_REG_END(c);
}

static inline b32 chan_media_slot_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                             Str label, Rect mr UI_SRC_PARAMS) {
    CHAN_REG_BEGIN(c, CHAN_WT_MEDIA_SLOT, UI_WK_INTERACTIVE, label, mr,
                   UI_WF_ENABLED | UI_WF_ALLOW_OVERFLOW | UI_WF_ALLOW_TEXT_CLIP, ui_f_, ui_l_);
    (void)c;
    (void)label;
    return allow && rect_contains_raw(mr, inp->mouse_x, inp->mouse_y);
}

static inline void chan_media_slot_end(SwCanvas *c) {
    (void)c;
    CHAN_REG_END(c);
}

static inline b32 chan_span_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                       Str label, Rect sr UI_SRC_PARAMS) {
    CHAN_REG_BEGIN(c, CHAN_WT_COMMENT_SPAN, UI_WK_INTERACTIVE, label, sr,
                   UI_WF_ENABLED | UI_WF_ALLOW_OVERFLOW | UI_WF_ALLOW_TEXT_CLIP, ui_f_, ui_l_);
    (void)c;
    (void)label;
    return allow && rect_contains_raw(sr, inp->mouse_x, inp->mouse_y);
}

static inline void chan_span_end(SwCanvas *c) {
    (void)c;
    CHAN_REG_END(c);
}

static inline b32 chan_treemap_canvas_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                                 Rect cv UI_SRC_PARAMS) {
    CHAN_REG_BEGIN(c, CHAN_WT_TREEMAP_CANVAS, UI_WK_INTERACTIVE, STR("ram"), cv,
                   UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP, ui_f_, ui_l_);
    (void)c;
    return allow && rect_contains_raw(cv, inp->mouse_x, inp->mouse_y);
}

static inline void chan_treemap_canvas_end(SwCanvas *c) {
    (void)c;
    CHAN_REG_END(c);
}

static inline b32 chan_gallery_stage_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                                Rect sr UI_SRC_PARAMS) {
    CHAN_REG_BEGIN(c, CHAN_WT_GALLERY_STAGE, UI_WK_INTERACTIVE, STR("gallery_stage"), sr,
                   UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP, ui_f_, ui_l_);
    (void)c;
    return allow && rect_contains_raw(sr, inp->mouse_x, inp->mouse_y);
}

static inline void chan_gallery_stage_end(SwCanvas *c) {
    (void)c;
    CHAN_REG_END(c);
}

static inline b32 chan_gallery_thumb_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                                Str label, Rect tr UI_SRC_PARAMS) {
    CHAN_REG_BEGIN(c, CHAN_WT_GALLERY_THUMB, UI_WK_INTERACTIVE, label, tr,
                   UI_WF_ENABLED | UI_WF_ALLOW_OVERFLOW | UI_WF_ALLOW_TEXT_CLIP, ui_f_, ui_l_);
    (void)c;
    (void)label;
    return allow && rect_contains_raw(tr, inp->mouse_x, inp->mouse_y);
}

static inline void chan_gallery_thumb_end(SwCanvas *c) {
    (void)c;
    CHAN_REG_END(c);
}

static inline b32 chan_video_player_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                               Rect vr UI_SRC_PARAMS) {
    CHAN_REG_BEGIN(c, CHAN_WT_VIDEO_PLAYER, UI_WK_INTERACTIVE, STR("video"), vr,
                   UI_WF_ENABLED | UI_WF_ALLOW_OVERFLOW | UI_WF_ALLOW_TEXT_CLIP, ui_f_, ui_l_);
    (void)c;
    return allow && rect_contains_raw(vr, inp->mouse_x, inp->mouse_y);
}

static inline void chan_video_player_end(SwCanvas *c) {
    (void)c;
    CHAN_REG_END(c);
}

static inline b32 chan_video_scrubber_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                                 Rect scr UI_SRC_PARAMS) {
    CHAN_REG_BEGIN(c, CHAN_WT_VIDEO_SCRUBBER, UI_WK_INTERACTIVE, STR("scrubber"), scr,
                   UI_WF_ENABLED | UI_WF_ALLOW_OVERFLOW, ui_f_, ui_l_);
    (void)c;
    return allow && rect_contains_raw(scr, inp->mouse_x, inp->mouse_y);
}

static inline void chan_video_scrubber_end(SwCanvas *c) {
    (void)c;
    CHAN_REG_END(c);
}

static inline b32 chan_qr_drag_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                          Rect r UI_SRC_PARAMS) {
    CHAN_REG_BEGIN(c, CHAN_WT_QR_DRAG, UI_WK_INTERACTIVE, STR("qr_drag"), r,
                   UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP, ui_f_, ui_l_);
    (void)c;
    return allow && rect_contains_raw(r, inp->mouse_x, inp->mouse_y);
}

static inline void chan_qr_drag_end(SwCanvas *c) {
    (void)c;
    CHAN_REG_END(c);
}

static inline b32 chan_qr_dropzone_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                              Rect r UI_SRC_PARAMS) {
    CHAN_REG_BEGIN(c, CHAN_WT_QR_DROPZONE, UI_WK_INTERACTIVE, STR("qr_attach"), r,
                   UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP, ui_f_, ui_l_);
    (void)c;
    return allow && rect_contains_raw(r, inp->mouse_x, inp->mouse_y);
}

static inline void chan_qr_dropzone_end(SwCanvas *c) {
    (void)c;
    CHAN_REG_END(c);
}

static inline b32 chan_qr_captcha_begin_impl(SwCanvas *c, const OS_Input *inp, b32 allow,
                                             Rect r UI_SRC_PARAMS) {
    CHAN_REG_BEGIN(c, CHAN_WT_QR_CAPTCHA, UI_WK_INTERACTIVE, STR("qr_captcha"), r,
                   UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP, ui_f_, ui_l_);
    (void)c;
    return allow && rect_contains_raw(r, inp->mouse_x, inp->mouse_y);
}

static inline void chan_qr_captcha_end(SwCanvas *c) {
    (void)c;
    CHAN_REG_END(c);
}

#if defined(BASE_UI_VERIFY) && BASE_UI_VERIFY
#define chan_surface_begin(c, wt, nm, r, fl) \
    chan_surface_begin_impl((c), (wt), (nm), (r), (fl), __FILE__, __LINE__)
#define chan_quick_board_link(ui, r, cd, px, px0, ty, ic, cc, nc, hc) \
    chan_quick_board_link_impl((ui), (r), (cd), (px), (px0), (ty), (ic), (cc), (nc), (hc), __FILE__, __LINE__)
#define chan_win_btn_begin(c, inp, al, nm, r) \
    chan_win_btn_begin_impl((c), (inp), (al), (nm), (r), __FILE__, __LINE__)
#define chan_tab_begin(c, inp, al, lb, r) \
    chan_tab_begin_impl((c), (inp), (al), (lb), (r), __FILE__, __LINE__)
#define chan_tab_close_hit(c, inp, al, r) \
    chan_tab_close_hit_impl((c), (inp), (al), (r), __FILE__, __LINE__)
#define chan_catalog_card_begin(c, inp, al, lb, r) \
    chan_catalog_card_begin_impl((c), (inp), (al), (lb), (r), __FILE__, __LINE__)
#define chan_media_slot_begin(c, inp, al, lb, r) \
    chan_media_slot_begin_impl((c), (inp), (al), (lb), (r), __FILE__, __LINE__)
#define chan_span_begin(c, inp, al, lb, r) \
    chan_span_begin_impl((c), (inp), (al), (lb), (r), __FILE__, __LINE__)
#define chan_treemap_canvas_begin(c, inp, al, r) \
    chan_treemap_canvas_begin_impl((c), (inp), (al), (r), __FILE__, __LINE__)
#define chan_gallery_stage_begin(c, inp, al, r) \
    chan_gallery_stage_begin_impl((c), (inp), (al), (r), __FILE__, __LINE__)
#define chan_gallery_thumb_begin(c, inp, al, lb, r) \
    chan_gallery_thumb_begin_impl((c), (inp), (al), (lb), (r), __FILE__, __LINE__)
#define chan_video_player_begin(c, inp, al, r) \
    chan_video_player_begin_impl((c), (inp), (al), (r), __FILE__, __LINE__)
#define chan_video_scrubber_begin(c, inp, al, r) \
    chan_video_scrubber_begin_impl((c), (inp), (al), (r), __FILE__, __LINE__)
#define chan_qr_drag_begin(c, inp, al, r) \
    chan_qr_drag_begin_impl((c), (inp), (al), (r), __FILE__, __LINE__)
#define chan_qr_dropzone_begin(c, inp, al, r) \
    chan_qr_dropzone_begin_impl((c), (inp), (al), (r), __FILE__, __LINE__)
#define chan_qr_captcha_begin(c, inp, al, r) \
    chan_qr_captcha_begin_impl((c), (inp), (al), (r), __FILE__, __LINE__)
#else
#define chan_surface_begin        chan_surface_begin_impl
#define chan_quick_board_link     chan_quick_board_link_impl
#define chan_win_btn_begin        chan_win_btn_begin_impl
#define chan_tab_begin            chan_tab_begin_impl
#define chan_tab_close_hit        chan_tab_close_hit_impl
#define chan_catalog_card_begin   chan_catalog_card_begin_impl
#define chan_media_slot_begin     chan_media_slot_begin_impl
#define chan_span_begin           chan_span_begin_impl
#define chan_treemap_canvas_begin chan_treemap_canvas_begin_impl
#define chan_gallery_stage_begin  chan_gallery_stage_begin_impl
#define chan_gallery_thumb_begin  chan_gallery_thumb_begin_impl
#define chan_video_player_begin   chan_video_player_begin_impl
#define chan_video_scrubber_begin chan_video_scrubber_begin_impl
#define chan_qr_drag_begin        chan_qr_drag_begin_impl
#define chan_qr_dropzone_begin    chan_qr_dropzone_begin_impl
#define chan_qr_captcha_begin     chan_qr_captcha_begin_impl
#endif
