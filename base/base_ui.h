#pragma once

/*
 * Reusable Immediate-Mode UI Primitives (Casey Muratori API Design, Pure C11).
 * Flat caller-owned POD state, zero hidden widget trees, zero app-domain dependencies.
 */

#include "base_draw.h"

/* ---- Scale Helpers ---- */

enum {
    UI_FONT_PX_MIN       = 8,
    UI_FONT_PX_MAX       = 44,
    UI_BTN_DISABLED_A    = 110,
    UI_BTN_PAD_X_MIN     = 3,
    UI_LINK_HIT_PAD      = 2,
    UI_PLACEHOLDER_A     = 135,
    UI_CARET_MIN_H       = 4,
    UI_CHECK_BOX_MIN     = 10,
    UI_CHECK_BOX_PAD     = 4,
    UI_CHECK_INS_MIN     = 2,
    UI_CHECK_GAP_MIN     = 4,
    UI_SLIDER_TRK_MIN    = 3,
    UI_SLIDER_KNOB_MIN   = 5,
    UI_SLIDER_KNOB_HMIN  = 8,
    UI_SCROLL_THUMB_MIN  = 16,
    UI_SCROLL_THUMB_HMIN = 8,
    UI_MENU_TEXT_PAD_MIN = 6,
};

static const f32 UI_SCROLL_SETTLE_PX  = 0.35f;
static const f32 UI_SCROLL_DT_MIN     = 0.001f;
static const f32 UI_SCROLL_DT_DEF     = 0.016667f;
static const f32 UI_SCROLL_DT_MAX     = 0.05f;
static const f32 UI_SCROLL_EXP_RATE   = 22.0f;
static const f32 UI_SCROLL_MAX_GLIDE  = 900.0f;
static const f32 UI_TB_FONT_PX        = 13.0f;
static const f32 UI_TB_PAD_X          = 6.0f;
static const f32 UI_TB_CLIP_X         = 4.0f;
static const f32 UI_TB_CARET_PAD      = 3.0f;
static const f32 UI_CARET_ROUND       = 0.25f;
static const f32 UI_CHECK_BOX_SZ      = 14.0f;
static const f32 UI_CHECK_PAD_X       = 4.0f;
static const f32 UI_CHECK_INS         = 3.0f;
static const f32 UI_CHECK_GAP         = 8.0f;
static const f32 UI_SLIDER_EPS        = 0.0001f;
static const f32 UI_SLIDER_TRK_HOT    = 6.0f;
static const f32 UI_SLIDER_TRK_H      = 4.0f;
static const f32 UI_SLIDER_KNOB_W     = 8.0f;
static const f32 UI_SLIDER_KNOB_H     = 12.0f;
static const f32 UI_SCROLL_THUMB_BASE = 26.0f;
static const f32 UI_SCROLL_INSET_BASE = 2.0f;
static const f32 UI_MENU_TEXT_PAD     = 10.0f;

static inline i32 ui_sc(f32 scale, f32 base, i32 min_px) {
    return i32_max(min_px, (i32)(base * scale + 0.5f));
}

static inline i32 ui_font_px(f32 scale, f32 base_px) {
    return i32_clamp(UI_FONT_PX_MIN, (i32)(base_px * scale + 0.5f), UI_FONT_PX_MAX);
}

/* ---- Generic Widget Style & Per-Frame Context ---- */

typedef struct {
    Color text;
    Color muted;
    Color panel_bg;
    Color panel_border;
    Color hover_bg;
    Color active_bg;
    Color active_border;
    Color accent_bg;
    Color accent_fg;
    Color highlight;
    Color input_bg;
    Color input_border;
    Color scroll_track;
    Color scroll_thumb;
    Color scroll_thumb_hot;
} UiStyle;

typedef struct {
    SwCanvas       *c;
    const OS_Input *inp;
    const UiStyle  *style;
    f32             scale;
    f32             dt;
    b32             allow_input;
    OS_Cursor      *cursor;
    b32            *needs_redraw;
} UiFrame;

typedef struct {
    b32 clicked;
    b32 middle_clicked;
    b32 hovered;
} UiBtnResult;

typedef struct {
    i32 hovered_idx;
    i32 clicked_idx;
} UiMenuResult;

/* ---- Single-Line POD TextBox ---- */

enum {
    BASE_TEXTBOX_CAP = 256,
};

typedef struct {
    char  buf[BASE_TEXTBOX_CAP];
    isize len;
    isize cursor;
} TextBox;

static inline void textbox_clear(TextBox *tb) {
    tb->buf[0] = 0;
    tb->len = 0;
    tb->cursor = 0;
}

static inline void textbox_set(TextBox *tb, Str s) {
    isize n = isize_min(s.len, (isize)BASE_TEXTBOX_CAP - 1);
    if (n > 0) mem_copy(tb->buf, s.data, (usize)n);
    tb->buf[n] = 0;
    tb->len = n;
    tb->cursor = n;
}

static inline Str textbox_str(const TextBox *tb) {
    return str_make(tb->buf, tb->len);
}

static inline b32 textbox_insert(TextBox *tb, const u8 *bytes, isize len) {
    isize add = isize_min(len, (isize)BASE_TEXTBOX_CAP - 1 - tb->len);
    if (add <= 0) return 0;
    mem_move(tb->buf + tb->cursor + add, tb->buf + tb->cursor, (usize)(tb->len - tb->cursor));
    mem_copy(tb->buf + tb->cursor, bytes, (usize)add);
    tb->len += add;
    tb->cursor += add;
    tb->buf[tb->len] = 0;
    return 1;
}

static inline b32 textbox_handle_input(TextBox *tb, const OS_Input *inp, Arena *scratch, b32 *out_submit) {
    b32 changed = 0;
    if (out_submit) *out_submit = 0;
    if (inp->text_len > 0) changed |= textbox_insert(tb, inp->text_utf8, inp->text_len);

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        if (k == OS_KEY_RETURN) {
            if (out_submit) *out_submit = 1;
        } else if (k == OS_KEY_BACKSPACE && tb->cursor > 0) {
            isize del = 1;
            while (del < tb->cursor && (tb->buf[tb->cursor - del] & UTF8_CONT_MASK) == UTF8_CONT_TAG) del++;
            mem_move(tb->buf + tb->cursor - del, tb->buf + tb->cursor, (usize)(tb->len - tb->cursor));
            tb->len -= del;
            tb->cursor -= del;
            tb->buf[tb->len] = 0;
            changed = 1;
        } else if (k == OS_KEY_DELETE && tb->cursor < tb->len) {
            isize del = 1;
            while (tb->cursor + del < tb->len && (tb->buf[tb->cursor + del] & UTF8_CONT_MASK) == UTF8_CONT_TAG) del++;
            mem_move(tb->buf + tb->cursor, tb->buf + tb->cursor + del, (usize)(tb->len - tb->cursor - del));
            tb->len -= del;
            tb->buf[tb->len] = 0;
            changed = 1;
        } else if (k == OS_KEY_LEFT && tb->cursor > 0) {
            tb->cursor--;
            while (tb->cursor > 0 && (tb->buf[tb->cursor] & UTF8_CONT_MASK) == UTF8_CONT_TAG) tb->cursor--;
        } else if (k == OS_KEY_RIGHT && tb->cursor < tb->len) {
            tb->cursor++;
            while (tb->cursor < tb->len && (tb->buf[tb->cursor] & UTF8_CONT_MASK) == UTF8_CONT_TAG) tb->cursor++;
        } else if (k == OS_KEY_HOME) {
            tb->cursor = 0;
        } else if (k == OS_KEY_END) {
            tb->cursor = tb->len;
        } else if ((m & OS_MOD_CTRL) && k == OS_KEY_V) {
            Str clip = os_clipboard_get(scratch);
            if (clip.len > 0) changed |= textbox_insert(tb, clip.data, clip.len);
        } else if ((m & OS_MOD_CTRL) && k == OS_KEY_C) {
            os_clipboard_set(textbox_str(tb));
        } else if ((m & OS_MOD_CTRL) && k == OS_KEY_X) {
            os_clipboard_set(textbox_str(tb));
            textbox_clear(tb);
            changed = 1;
        }
    }
    return changed;
}

/* ---- Smooth Sub-Pixel Scroll Physics (Pade 1-exp(-22*dt), 0% idle CPU when settled) ---- */

typedef struct {
    f32 cur_y;
    f32 target_y;
    b32 dragging_bar;
    i32 drag_grab_y;
} ScrollState;

static inline b32 smooth_scroll_step(ScrollState *sc, f32 max_y, f32 dt, b32 smooth) {
    f32 lim = f32_max(0.0f, max_y);
    sc->target_y = f32_clamp(0.0f, sc->target_y, lim);
    sc->cur_y    = f32_clamp(0.0f, sc->cur_y, lim);
    if (!smooth) {
        sc->cur_y = sc->target_y;
        return 0;
    }
    f32 diff = sc->target_y - sc->cur_y;
    if (diff > -UI_SCROLL_SETTLE_PX && diff < UI_SCROLL_SETTLE_PX) {
        sc->cur_y = sc->target_y;
        return 0;
    }
    f32 step_dt = f32_clamp(UI_SCROLL_DT_MIN, dt > 0.0f ? dt : UI_SCROLL_DT_DEF, UI_SCROLL_DT_MAX);
    f32 k = step_dt * UI_SCROLL_EXP_RATE;
    f32 alpha = f32_clamp(0.0f, 1.0f - 1.0f / (1.0f + k + 0.5f * k * k), 1.0f);
    f32 next_y = sc->cur_y + diff * alpha;
    if (next_y == sc->cur_y) {
        sc->cur_y = sc->target_y;
        return 0;
    }
    sc->cur_y = next_y;
    f32 rem = sc->target_y - sc->cur_y;
    if (rem > -UI_SCROLL_SETTLE_PX && rem < UI_SCROLL_SETTLE_PX) {
        sc->cur_y = sc->target_y;
        return 0;
    }
    return 1;
}

static inline void smooth_scroll_jump(ScrollState *sc, f32 dest_y, f32 max_y, b32 smooth) {
    f32 lim = f32_max(0.0f, max_y);
    f32 dst = f32_clamp(0.0f, dest_y, lim);
    sc->target_y = dst;
    if (!smooth) {
        sc->cur_y = dst;
    } else {
        f32 max_glide = UI_SCROLL_MAX_GLIDE;
        f32 diff = dst - sc->cur_y;
        if (diff > max_glide) sc->cur_y = dst - max_glide;
        else if (diff < -max_glide) sc->cur_y = dst + max_glide;
    }
}

/* ---- Immediate-Mode Widgets ---- */

static inline UiBtnResult ui_button(const UiFrame *ui, Rect r, Str label, i32 font_px,
                                    b32 enabled, b32 active, b32 accent, b32 flat) {
    UiBtnResult res = {0};
    const UiStyle *st = ui->style;
    b32 hot = ui->allow_input && enabled && rect_contains(r, ui->inp->mouse_x, ui->inp->mouse_y);
    res.hovered = hot;
    if (hot) {
        if (ui->cursor) *ui->cursor = OS_CURSOR_HAND;
        if (ui->inp->btn_pressed[OS_MBTN_LEFT])   res.clicked = 1;
        if (ui->inp->btn_pressed[OS_MBTN_MIDDLE]) res.middle_clicked = 1;
    }

    Color fill = rgba(0, 0, 0, 0);
    Color border = rgba(0, 0, 0, 0);
    Color fg = st->text;
    if (flat) {
        fill = (active || hot) ? st->hover_bg : rgba(0, 0, 0, 0);
    } else if (accent) {
        fill = (active || hot) ? st->accent_bg : st->panel_bg;
        border = st->panel_border;
        fg = active ? st->accent_fg : st->text;
    } else {
        fill = (active || hot) ? st->active_bg : st->panel_bg;
        border = st->panel_border;
    }
    if (!enabled) fg.a = UI_BTN_DISABLED_A;
    if (fill.a > 0) draw_rect_fill(ui->c, r, fill);
    if (border.a > 0) draw_rect_outline(ui->c, r, border, 1);

    OS_FontStyle fst = active ? OS_FONT_BOLD : OS_FONT_REGULAR;
    OS_FontMetrics fm = os_font_metrics(fst, font_px);
    i32 tw = os_text_width(fst, font_px, label);
    i32 tx = r.x + i32_max(UI_BTN_PAD_X_MIN, (r.w - tw) / 2);
    i32 ty = r.y + (r.h - fm.line_height) / 2;
    canvas_push_clip(ui->c, r);
    draw_text(ui->c, fst, font_px, tx, ty, label, fg);
    canvas_pop_clip(ui->c);
    return res;
}

static inline b32 ui_link_text(const UiFrame *ui, i32 x, i32 y, i32 font_px, Str label,
                               Color normal_col, Color hot_col, b32 underline_always, i32 *out_w) {
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, font_px);
    i32 tw = os_text_width(OS_FONT_REGULAR, font_px, label);
    if (out_w) *out_w = tw;
    Rect hit = rect_make(x, y, tw, fm.line_height + UI_LINK_HIT_PAD);
    b32 hot = ui->allow_input && rect_contains(hit, ui->inp->mouse_x, ui->inp->mouse_y);
    if (hot && ui->cursor) *ui->cursor = OS_CURSOR_HAND;
    Color col = hot ? hot_col : normal_col;
    TextDeco deco = (underline_always || hot) ? DECO_UNDERLINE : DECO_NONE;
    draw_text_deco(ui->c, OS_FONT_REGULAR, font_px, x, y, label, col, deco);
    return hot && ui->inp->btn_pressed[OS_MBTN_LEFT];
}

static inline b32 ui_textbox(const UiFrame *ui, Rect r, const TextBox *tb, Str placeholder, b32 focused) {
    const UiStyle *st = ui->style;
    f32 z = ui->scale;
    b32 clicked = 0;
    b32 hot = ui->allow_input && rect_contains(r, ui->inp->mouse_x, ui->inp->mouse_y);
    if (hot) {
        if (ui->cursor) *ui->cursor = OS_CURSOR_IBEAM;
        if (ui->inp->btn_pressed[OS_MBTN_LEFT]) clicked = 1;
    }
    draw_rect_fill(ui->c, r, st->input_bg);
    draw_rect_outline(ui->c, r, focused ? st->active_border : st->input_border, 1);

    i32 px = ui_font_px(z, UI_TB_FONT_PX);
    i32 pad_x = ui_sc(z, UI_TB_PAD_X, UI_BTN_PAD_X_MIN);
    i32 clip_x = ui_sc(z, UI_TB_CLIP_X, UI_CHECK_INS_MIN);
    i32 caret_pad = ui_sc(z, UI_TB_CARET_PAD, UI_CHECK_INS_MIN);
    i32 caret_w = i32_max(1, (i32)(z + UI_CARET_ROUND));
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, px);
    i32 ty = r.y + (r.h - fm.line_height) / 2;
    canvas_push_clip(ui->c, rect_make(r.x + clip_x, r.y + 1, i32_max(0, r.w - clip_x * 2), i32_max(0, r.h - 2)));
    if (tb->len > 0) {
        draw_text(ui->c, OS_FONT_REGULAR, px, r.x + pad_x, ty, textbox_str(tb), st->text);
        if (focused) {
            i32 cx = r.x + pad_x + os_text_width(OS_FONT_REGULAR, px, str_make(tb->buf, tb->cursor));
            draw_rect_fill(ui->c, rect_make(cx, r.y + caret_pad, caret_w, i32_max(UI_CARET_MIN_H, r.h - caret_pad * 2)), st->text);
        }
    } else {
        Color ph = st->muted;
        ph.a = UI_PLACEHOLDER_A;
        draw_text(ui->c, OS_FONT_REGULAR, px, r.x + pad_x, ty, placeholder, ph);
        if (focused) {
            draw_rect_fill(ui->c, rect_make(r.x + pad_x, r.y + caret_pad, caret_w, i32_max(UI_CARET_MIN_H, r.h - caret_pad * 2)), st->text);
        }
    }
    canvas_pop_clip(ui->c);
    return clicked;
}

static inline b32 ui_checkbox(const UiFrame *ui, Rect r, Str label, i32 font_px, b32 checked) {
    const UiStyle *st = ui->style;
    f32 z = ui->scale;
    b32 hot = ui->allow_input && rect_contains(r, ui->inp->mouse_x, ui->inp->mouse_y);
    if (hot) {
        if (ui->cursor) *ui->cursor = OS_CURSOR_HAND;
        draw_rect_fill(ui->c, r, st->hover_bg);
    }
    i32 box_sz = i32_clamp(UI_CHECK_BOX_MIN, ui_sc(z, UI_CHECK_BOX_SZ, UI_CHECK_BOX_MIN), i32_max(UI_CHECK_BOX_MIN, r.h - UI_CHECK_BOX_PAD));
    i32 bx = r.x + ui_sc(z, UI_CHECK_PAD_X, UI_CHECK_INS_MIN);
    i32 by = r.y + (r.h - box_sz) / 2;
    Rect box = rect_make(bx, by, box_sz, box_sz);
    draw_rect_fill(ui->c, box, checked ? st->accent_bg : st->input_bg);
    draw_rect_outline(ui->c, box, hot ? st->active_border : st->input_border, 1);
    if (checked) {
        i32 ins = i32_max(UI_CHECK_INS_MIN, ui_sc(z, UI_CHECK_INS, UI_CHECK_INS_MIN));
        draw_rect_fill(ui->c, rect_make(box.x + ins, box.y + ins,
                                        i32_max(2, box.w - ins * 2), i32_max(2, box.h - ins * 2)),
                       st->highlight);
    }
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, font_px);
    i32 tx = bx + box_sz + ui_sc(z, UI_CHECK_GAP, UI_CHECK_GAP_MIN);
    i32 ty = r.y + (r.h - fm.line_height) / 2;
    draw_text(ui->c, OS_FONT_REGULAR, font_px, tx, ty, label, st->text);
    return hot && ui->inp->btn_pressed[OS_MBTN_LEFT];
}

static inline b32 ui_slider(const UiFrame *ui, Rect r, f32 value, f32 min_v, f32 max_v,
                            b32 *dragging, f32 *out_new_val) {
    const UiStyle *st = ui->style;
    f32 z = ui->scale;
    f32 span = f32_max(UI_SLIDER_EPS, max_v - min_v);
    f32 norm = f32_clamp(0.0f, (value - min_v) / span, 1.0f);
    b32 hot = ui->allow_input && rect_contains(r, ui->inp->mouse_x, ui->inp->mouse_y);
    if (hot && ui->cursor) *ui->cursor = OS_CURSOR_HAND;

    b32 changed = 0;
    if (hot && ui->inp->btn_pressed[OS_MBTN_LEFT]) {
        if (dragging) *dragging = 1;
        f32 f = f32_clamp(0.0f, (f32)(ui->inp->mouse_x - r.x) / (f32)i32_max(1, r.w), 1.0f);
        norm = f;
        if (out_new_val) *out_new_val = min_v + f * span;
        changed = 1;
    }
    if (dragging && *dragging) {
        if (ui->inp->btn_down[OS_MBTN_LEFT]) {
            f32 f = f32_clamp(0.0f, (f32)(ui->inp->mouse_x - r.x) / (f32)i32_max(1, r.w), 1.0f);
            norm = f;
            if (out_new_val) *out_new_val = min_v + f * span;
            changed = 1;
        } else {
            *dragging = 0;
        }
    }

    i32 trk_h = ui_sc(z, (hot || (dragging && *dragging)) ? UI_SLIDER_TRK_HOT : UI_SLIDER_TRK_H, UI_SLIDER_TRK_MIN);
    i32 trk_y = r.y + (r.h - trk_h) / 2;
    draw_rect_fill(ui->c, rect_make(r.x, trk_y, r.w, trk_h), st->input_bg);
    i32 fill_w = (i32)(norm * (f32)r.w + 0.5f);
    if (fill_w > 0) draw_rect_fill(ui->c, rect_make(r.x, trk_y, fill_w, trk_h), st->highlight);

    i32 knob_w = ui_sc(z, UI_SLIDER_KNOB_W, UI_SLIDER_KNOB_MIN);
    i32 knob_h = i32_min(r.h, ui_sc(z, UI_SLIDER_KNOB_H, UI_SLIDER_KNOB_HMIN));
    i32 knob_x = i32_clamp(r.x, r.x + fill_w - knob_w / 2, r.x + r.w - knob_w);
    draw_rect_fill(ui->c, rect_make(knob_x, r.y + (r.h - knob_h) / 2, knob_w, knob_h), st->text);
    return changed;
}

static inline void ui_scrollbar(const UiFrame *ui, Rect bar, f32 content_h, f32 view_h, ScrollState *sc) {
    const UiStyle *st = ui->style;
    f32 z = ui->scale;
    f32 max_y = f32_max(0.0f, content_h - view_h);
    if (max_y <= 1.0f || bar.w <= 0 || bar.h <= 0) {
        sc->dragging_bar = 0;
        return;
    }
    i32 min_thumb = i32_min(bar.h, ui_sc(z, UI_SCROLL_THUMB_BASE, UI_SCROLL_THUMB_MIN));
    i32 thumb_h = i32_clamp(min_thumb, (i32)(bar.h * (view_h / f32_max(1.0f, content_h)) + 0.5f), bar.h);
    i32 travel = i32_max(1, bar.h - thumb_h);
    i32 thumb_y = bar.y + (i32)((f32)travel * f32_clamp(0.0f, sc->cur_y / max_y, 1.0f) + 0.5f);

    b32 over = ui->allow_input && rect_contains(bar, ui->inp->mouse_x, ui->inp->mouse_y);
    if (over && ui->inp->btn_pressed[OS_MBTN_LEFT]) {
        sc->dragging_bar = 1;
        b32 on_thumb = (ui->inp->mouse_y >= thumb_y && ui->inp->mouse_y < thumb_y + thumb_h);
        sc->drag_grab_y = on_thumb ? (ui->inp->mouse_y - thumb_y) : (thumb_h / 2);
    }
    if (sc->dragging_bar) {
        if (ui->inp->btn_down[OS_MBTN_LEFT]) {
            i32 pos = i32_clamp(0, ui->inp->mouse_y - bar.y - sc->drag_grab_y, travel);
            f32 ny = ((f32)pos / (f32)travel) * max_y;
            sc->cur_y = ny;
            sc->target_y = ny;
            thumb_y = bar.y + pos;
        } else {
            sc->dragging_bar = 0;
        }
    }

    draw_rect_fill(ui->c, bar, st->scroll_track);
    Color tc = (sc->dragging_bar || over) ? st->scroll_thumb_hot : st->scroll_thumb;
    i32 inset = ui_sc(z, UI_SCROLL_INSET_BASE, 1);
    draw_rect_fill(ui->c, rect_make(bar.x + inset, thumb_y + 1,
                                    i32_max(2, bar.w - inset * 2), i32_max(UI_SCROLL_THUMB_HMIN, thumb_h - 2)), tc);
}

static inline UiMenuResult ui_menu_list(const UiFrame *ui, Rect pop_rect, i32 pad, i32 row_h, i32 font_px,
                                        const char *const *labels, i32 count, i32 selected_idx, b32 allow_click) {
    UiMenuResult res = { -1, -1 };
    const UiStyle *st = ui->style;
    i32 inner_x = pop_rect.x + pad;
    i32 inner_w = i32_max(1, pop_rect.w - pad * 2);

    for (i32 i = 0; i < count; ++i) {
        Rect row = rect_make(inner_x, pop_rect.y + pad + i * row_h, inner_w, row_h);
        if (ui->allow_input && rect_contains(row, ui->inp->mouse_x, ui->inp->mouse_y)) {
            res.hovered_idx = i;
            if (ui->cursor) *ui->cursor = OS_CURSOR_HAND;
            if (allow_click && ui->inp->btn_pressed[OS_MBTN_LEFT]) {
                res.clicked_idx = i;
            }
            break;
        }
    }

    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, font_px);
    i32 text_pad = ui_sc(ui->scale, UI_MENU_TEXT_PAD, UI_MENU_TEXT_PAD_MIN);
    for (i32 i = 0; i < count; ++i) {
        Rect row = rect_make(inner_x, pop_rect.y + pad + i * row_h, inner_w, row_h);
        b32 is_hov = (i == res.hovered_idx);
        b32 is_sel = (i == selected_idx && res.hovered_idx < 0);
        if (is_hov) {
            draw_rect_fill(ui->c, row, st->active_bg);
        } else if (is_sel) {
            draw_rect_fill(ui->c, row, st->accent_bg);
        }
        Color fg = is_sel ? st->accent_fg : st->text;
        draw_text(ui->c, is_sel ? OS_FONT_BOLD : OS_FONT_REGULAR, font_px,
                  row.x + text_pad, row.y + (row.h - fm.line_height) / 2,
                  str_from_cstr(labels[i]), fg);
    }
    return res;
}
