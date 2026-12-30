/*
 * Core Module: ChanDesk-Specific Widgets (Scroll Handler, Inline Video Player,
 * Hover Media Trigger & UTF-8 Word Wrapper).
 * Generic immediate-mode primitives live in base/base_ui.h.
 * Pure C11, zero JSON, zero libc, zero OS headers.
 */

#include "app/chan_internal.h"
#include "base/base_prof.h"

enum {
    WID_VOL_LBL_CAP     = 20,
    WID_TIME_LBL_CAP    = 32,
    WID_SEC_PER_MIN     = 60,
    WID_BAR_MIN_H       = 12,
    WID_BTN_PAD_MIN     = 2,
    WID_BTN_PLAY_MIN_W  = 18,
    WID_BTN_X_MIN_W     = 16,
    WID_BTN_VOL_MIN_W   = 30,
    WID_TIME_PAD_MIN    = 4,
    WID_SCR_MIN_W       = 24,
    WID_SCR_GAP_MIN     = 3,
    WID_TRK_H_HOT_MIN   = 4,
    WID_TRK_H_MIN       = 3,
    WID_SCR_CURSOR_PAD  = 4,
    WID_SCR_CURSOR_A    = 110,
    WID_KNOB_W_MIN      = 5,
    WID_KNOB_H_MIN      = 8,
    WID_WRAP_MIN_W      = 40,
    WID_ASCII_SPACE     = 32u,
    WID_ASCII_DEL       = 128u,
    WID_AS_DEAD_MIN     = 8,
    WID_AS_BG_A         = 240,
    WID_AS_BORDER_A     = 175,
    WID_AS_SHADOW_A     = 32,
    WID_AS_CACHE_MAX    = 96,
    WID_AS_CACHE_PAD    = 4,
    WID_AS_KEY_SCALE    = 100,
    WID_DIV255_MUL      = 257u,
    WID_RGB_MASK        = 0x00FFFFFFu,
    WID_SHIFT_A         = 24,
    WID_SHIFT_R         = 16,
    WID_SHIFT_G         = 8,
    WID_HEX_NIB_MASK    = 0x0Fu,
    WID_HEX_SHIFT       = 4,
    WID_URL_ENC_NEED    = 4,
    WID_SEL_CLICK_DIST  = 6,
    WID_SEL_CLICK_WORD  = 2,
    WID_SEL_CLICK_LINE  = 3,
};

static const f32 WID_SCROLL_SMOOTH_STEP = 60.0f;
static const f32 WID_SCROLL_PAGE_MIN    = 120.0f;
static const f32 WID_SCROLL_PAGE_FRAC   = 0.85f;
static const f64 WID_SESSION_DIRTY_SEC  = 1.5;
static const f32 WID_VOL_MUTE_EPS       = 0.001f;
static const f32 WID_PCT_SCALE          = 100.0f;
static const f32 WID_BTN_PAD_DP         = 4.0f;
static const f32 WID_BTN_YPAD_DP        = 3.0f;
static const f32 WID_BTN_PLAY_W_DP      = 26.0f;
static const f32 WID_BTN_X_W_DP         = 24.0f;
static const f32 WID_BTN_VOL_W_DP       = 44.0f;
static const f32 WID_TIME_PAD_DP        = 8.0f;
static const f32 WID_SCR_MIN_W_DP       = 40.0f;
static const f32 WID_SCR_GAP_DP         = 6.0f;
static const f32 WID_TRK_H_HOT_DP       = 6.0f;
static const f32 WID_TRK_H_DP           = 4.0f;
static const f64 WID_DUR_MIN_EPS        = 0.01;
static const f32 WID_KNOB_W_DP          = 8.0f;
static const f32 WID_KNOB_H_DP          = 12.0f;
static const f32 WID_TIME_PAD_X_DP      = 2.0f;
static const f32 WID_AS_DEAD_DP         = 12.0f;
static const f32 WID_AS_RAD_DP          = 14.0f;
static const f32 WID_AS_RAD_MIN_F       = 11.0f;
static const f32 WID_AS_BORDER_DP       = 1.35f;
static const f32 WID_AS_BORDER_MIN_F    = 1.15f;
static const f32 WID_AS_DOT_R_DP        = 2.25f;
static const f32 WID_AS_DOT_R_MIN_F     = 1.8f;
static const f32 WID_AS_TRI_W_FRAC      = 0.34f;
static const f32 WID_AS_TRI_H_FRAC      = 0.26f;
static const f32 WID_AS_TRI_OFF_FRAC    = 0.35f;
static const f32 WID_AS_SHAD_RAD_PAD    = 1.4f;
static const f32 WID_AS_SHAD_Y_OFF      = 1.0f;
static const f32 WID_AS_LIN_SPD         = 4.5f;
static const f32 WID_AS_QUAD_SPD        = 0.045f;
static const f32 WID_AS_MAX_SPD         = 16000.0f;
static const f32 WID_AS_EPS             = 0.01f;
static const f32 WID_AS_WHEEL_EPS       = 0.001f;
static const f64 WID_SEL_MULTICLICK_SEC   = 0.45;
static const f64 WID_HOVER_LOAD_GRACE_S   = 0.30;

b32 chan_tick_autoscroll(AppState *app, const BrowserTab *tab, const OS_Input *inp, b32 *out_needs_redraw) {
    if (app->autoscroll.mode == AUTOSCROLL_IDLE) return 0;
    if (!inp->focused || !tab || tab->tab_id != app->autoscroll.tab_id ||
        tab->history_idx != app->autoscroll.history_idx || app->popover != POP_NONE) {
        app->autoscroll.mode = AUTOSCROLL_IDLE;
        if (out_needs_redraw) *out_needs_redraw = 1;
        return 0;
    }
    if (app->autoscroll.mode == AUTOSCROLL_PRESSED) {
        if (!inp->btn_down[OS_MBTN_MIDDLE]) {
            app->autoscroll.mode = app->autoscroll.dragged ? AUTOSCROLL_IDLE : AUTOSCROLL_LOCKED;
            if (out_needs_redraw) *out_needs_redraw = 1;
        } else if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT]) {
            app->autoscroll.mode = AUTOSCROLL_IDLE;
            if (out_needs_redraw) *out_needs_redraw = 1;
            return 1;
        }
    } else if (app->autoscroll.mode == AUTOSCROLL_LOCKED) {
        if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_MIDDLE] ||
            inp->btn_pressed[OS_MBTN_RIGHT] || inp->btn_pressed[OS_MBTN_BACK] || inp->btn_pressed[OS_MBTN_FWD]) {
            app->autoscroll.mode = AUTOSCROLL_IDLE;
            if (out_needs_redraw) *out_needs_redraw = 1;
            return 1;
        }
        if (f32_abs(inp->scroll_y) > WID_AS_WHEEL_EPS) {
            app->autoscroll.mode = AUTOSCROLL_IDLE;
            if (out_needs_redraw) *out_needs_redraw = 1;
        }
    }
    return 0;
}

void chan_handle_scroll(ChanUi *ui, ScrollState *sc, Rect viewport, f32 max_scroll,
                        i32 key_scroll_dir, b32 scroll_consumed, b32 on_wheel_clear_hovers) {
    AppState *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    f32 prev_target = sc->target_y;

    if (app->autoscroll.mode != AUTOSCROLL_IDLE) {
        if (max_scroll <= 0.5f) {
            app->autoscroll.mode = AUTOSCROLL_IDLE;
        } else {
            i32 dy = inp->mouse_y - app->autoscroll.anchor_y;
            i32 dead = ui_sc(ui->f.scale, WID_AS_DEAD_DP, WID_AS_DEAD_MIN);
            if (i32_abs(dy) > dead) {
                if (app->autoscroll.mode == AUTOSCROLL_PRESSED) app->autoscroll.dragged = 1;
                f32 eff = (f32)(i32_abs(dy) - dead);
                f32 spd = f32_min(WID_AS_MAX_SPD, eff * WID_AS_LIN_SPD + eff * eff * WID_AS_QUAD_SPD);
                f32 dir = (dy > 0) ? 1.0f : -1.0f;
                f32 next_y = f32_clamp(0.0f, sc->cur_y + dir * spd * ui->f.dt, max_scroll);
                if (f32_abs(next_y - sc->cur_y) > WID_AS_EPS) {
                    sc->cur_y = next_y;
                    sc->target_y = next_y;
                    sc->vel_y = 0.0f;
                    if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
                }
            }
            if (ui->f.cursor) {
                if (dy < -dead) *ui->f.cursor = OS_CURSOR_SCROLL_UP;
                else if (dy > dead) *ui->f.cursor = OS_CURSOR_SCROLL_DOWN;
                else *ui->f.cursor = OS_CURSOR_NS;
            }
        }
    } else if (ui->f.allow_input && !scroll_consumed && inp->scroll_y != 0.0f &&
               ui_region_contains(viewport, inp->mouse_x, inp->mouse_y)) {
        f32 mult = app_effective_scroll_mult(app);
        f32 step = inp->scroll_is_smooth ? WID_SCROLL_SMOOTH_STEP : app->tw.scroll_step_px;
        sc->target_y = f32_clamp(0.0f, sc->target_y + inp->scroll_y * step * mult, max_scroll);
        if (on_wheel_clear_hovers) {
            app->hover_quote.active = 0;
            app->hover_yt.active = 0;
            hover_media_stop(app);
        }
    }

    if (key_scroll_dir != 0) {
        f32 page = f32_max(WID_SCROLL_PAGE_MIN, (f32)viewport.h * WID_SCROLL_PAGE_FRAC);
        if (key_scroll_dir == -1) smooth_scroll_jump(sc, sc->target_y - page, max_scroll, app->scroll_smooth);
        else if (key_scroll_dir == 1) smooth_scroll_jump(sc, sc->target_y + page, max_scroll, app->scroll_smooth);
        else if (key_scroll_dir == -2) smooth_scroll_jump(sc, 0.0f, max_scroll, app->scroll_smooth);
        else if (key_scroll_dir == 2) smooth_scroll_jump(sc, max_scroll, max_scroll, app->scroll_smooth);
    }

    if (smooth_scroll_step(sc, max_scroll, ui->f.dt, app->scroll_smooth)) {
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    if (f32_abs(sc->target_y - prev_target) > 0.5f) {
        app_mark_session_dirty(app, WID_SESSION_DIRTY_SEC);
    }
}

void chan_maybe_start_autoscroll(ChanUi *ui, const BrowserTab *tab, Rect viewport, f32 max_scroll) {
    AppState *app = ui->app;
    const OS_Input *inp = ui->f.inp;
    if (!tab || !ui->f.allow_input || app->autoscroll.mode != AUTOSCROLL_IDLE) return;
    if (max_scroll <= 0.5f || !inp->btn_pressed[OS_MBTN_MIDDLE]) return;
    if (!ui_region_contains(viewport, inp->mouse_x, inp->mouse_y)) return;
    if (ui->f.cursor && *ui->f.cursor == OS_CURSOR_HAND) return;

    app->autoscroll.mode = AUTOSCROLL_PRESSED;
    app->autoscroll.anchor_x = inp->mouse_x;
    app->autoscroll.anchor_y = inp->mouse_y;
    app->autoscroll.dragged = 0;
    app->autoscroll.tab_id = tab->tab_id;
    app->autoscroll.history_idx = tab->history_idx;
    hover_media_stop(app);
    app->hover_quote.active = 0;
    app->hover_yt.active = 0;
    app->hover_tooltip.active = 0;
    if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_NS;
    if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
}

typedef struct {
    i32 scale_key;
    u32 bg_key;
    u32 txt_key;
    i32 sz;
    u32 pixels[WID_AS_CACHE_MAX * WID_AS_CACHE_MAX];
} AutoScrollSpriteCache;

static AutoScrollSpriteCache g_as_sprite = {0};

void draw_autoscroll_anchor(ChanUi *ui, Rect viewport) {
    AppState *app = ui->app;
    if (app->autoscroll.mode == AUTOSCROLL_IDLE) return;
    f32 z = ui->f.scale;
    i32 dead = ui_sc(z, WID_AS_DEAD_DP, WID_AS_DEAD_MIN);
    i32 mdy = ui->f.inp->mouse_y - app->autoscroll.anchor_y;
    /* Hide the origin badge once the cursor leaves the deadzone and is actively scrolling */
    if (i32_abs(mdy) > dead) return;

    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    i32 scale_key = (i32)(z * (f32)WID_AS_KEY_SCALE + DRAW_AA_ROUND);
    u32 bg_key = color_pack_xrgb(th->bar_bg);
    u32 txt_key = color_pack_xrgb(th->text);

    if (g_as_sprite.sz <= 0 || g_as_sprite.scale_key != scale_key ||
        g_as_sprite.bg_key != bg_key || g_as_sprite.txt_key != txt_key) {
        f32 r = f32_max(WID_AS_RAD_MIN_F, WID_AS_RAD_DP * z);
        i32 half_sz = (i32)f32_floor(r) + WID_AS_CACHE_PAD;
        i32 sz = i32_min(WID_AS_CACHE_MAX, half_sz * 2 + 1);
        if ((sz & 1) == 0) sz--;
        mem_zero(g_as_sprite.pixels, (usize)sz * (usize)sz * sizeof(u32));

        f32 cx = (f32)(sz / 2) + DRAW_AA_HALF;
        f32 cy = (f32)(sz / 2) + DRAW_AA_HALF;
        f32 bw = f32_max(WID_AS_BORDER_MIN_F, WID_AS_BORDER_DP * z);
        f32 dot_r = f32_max(WID_AS_DOT_R_MIN_F, WID_AS_DOT_R_DP * z);
        Color bg = th->bar_bg;
        bg.a = WID_AS_BG_A;
        Color bd = th->text;
        bd.a = WID_AS_BORDER_A;
        Color shadow = rgba(0, 0, 0, WID_AS_SHADOW_A);
        Color clear = rgba(0, 0, 0, 0);
        f32 tw = r * WID_AS_TRI_W_FRAC;
        f32 th_a = r * WID_AS_TRI_H_FRAC;
        f32 y_off = r * WID_AS_TRI_OFF_FRAC;

        SwCanvas sc;
        canvas_init(&sc, g_as_sprite.pixels, sz, sz);
        draw_circle_premul_aa(&sc, cx, cy + WID_AS_SHAD_Y_OFF, r + WID_AS_SHAD_RAD_PAD, shadow, clear, 0.0f);
        draw_circle_premul_aa(&sc, cx, cy, r, bg, bd, bw);
        draw_circle_premul_aa(&sc, cx, cy, dot_r, th->text, clear, 0.0f);
        draw_tri_premul_aa(&sc, cx, cy - y_off - th_a, cx - tw, cy - y_off, cx + tw, cy - y_off, th->text);
        draw_tri_premul_aa(&sc, cx, cy + y_off + th_a, cx - tw, cy + y_off, cx + tw, cy + y_off, th->text);

        g_as_sprite.scale_key = scale_key;
        g_as_sprite.bg_key = bg_key;
        g_as_sprite.txt_key = txt_key;
        g_as_sprite.sz = sz;
    }

    i32 sz = g_as_sprite.sz;
    i32 ox = app->autoscroll.anchor_x - sz / 2;
    i32 oy = app->autoscroll.anchor_y - sz / 2;
    canvas_push_clip(c, viewport);
    i32 x0 = i32_max(c->clip.x, ox);
    i32 y0 = i32_max(c->clip.y, oy);
    i32 x1 = i32_min(c->clip.x + c->clip.w, ox + sz);
    i32 y1 = i32_min(c->clip.y + c->clip.h, oy + sz);
    if (x0 < x1 && y0 < y1) canvas_note_dirty_y(c, y0);
    for (i32 y = y0; y < y1; ++y) {
        const u32 *srow = g_as_sprite.pixels + (usize)(y - oy) * (usize)sz;
        u32 *drow = c->pixels + (usize)y * (usize)c->w;
        for (i32 x = x0; x < x1; ++x) {
            u32 sp = srow[x - ox];
            u32 sa = (sp >> WID_SHIFT_A) & BYTE_MASK;
            if (sa == 0u) continue;
            if (sa >= RGBA_MAX) {
                drow[x] = ARGB_ALPHA_MASK | (sp & WID_RGB_MASK);
            } else {
                u32 inv = RGBA_MAX - sa;
                u32 dp = drow[x];
                u32 sr = (sp >> WID_SHIFT_R) & BYTE_MASK;
                u32 sg = (sp >> WID_SHIFT_G) & BYTE_MASK;
                u32 sb = sp & BYTE_MASK;
                u32 dr = (dp >> WID_SHIFT_R) & BYTE_MASK;
                u32 dg = (dp >> WID_SHIFT_G) & BYTE_MASK;
                u32 db = dp & BYTE_MASK;
                u32 rr = sr + (((dr * inv + SWAR_ROUND) * WID_DIV255_MUL) >> WID_SHIFT_R);
                u32 rg = sg + (((dg * inv + SWAR_ROUND) * WID_DIV255_MUL) >> WID_SHIFT_R);
                u32 rb = sb + (((db * inv + SWAR_ROUND) * WID_DIV255_MUL) >> WID_SHIFT_R);
                if (rr > RGBA_MAX) rr = RGBA_MAX;
                if (rg > RGBA_MAX) rg = RGBA_MAX;
                if (rb > RGBA_MAX) rb = RGBA_MAX;
                drow[x] = ARGB_ALPHA_MASK | (rr << WID_SHIFT_R) | (rg << WID_SHIFT_G) | rb;
            }
        }
    }
    canvas_pop_clip(c);
}

void app_open_selection_context_menu(AppState *app, i32 x, i32 y) {
    app_close_popover(app, app_cur_tab(app), 0);
    hover_media_stop(app);
    app->hover_quote.active = 0;
    app->hover_yt.active = 0;
    mem_zero(&app->ctx_menu, sizeof(app->ctx_menu));
    app->ctx_menu.x = x;
    app->ctx_menu.y = y;
    app->ctx_menu.kind = CTX_KIND_SELECTION;
    app->popover = POP_CONTEXT;
}

b32 chan_build_search_url(Str query, char *out, isize out_cap) {
    static const char kHex[] = "0123456789ABCDEF";
    static const char kPrefix[] = "https://www.google.com/search?q=";
    if (!out || out_cap <= (isize)sizeof(kPrefix)) return 0;
    Str q = str_trim(query);
    if (q.len <= 0) {
        out[0] = 0;
        return 0;
    }
    isize pos = cstr_copy_cstr(out, out_cap, kPrefix);
    b32 prev_space = 0;
    for (isize i = 0; i < q.len; ++i) {
        u8 ch = q.data[i];
        if (ascii_is_space(ch)) {
            if (!prev_space && pos + 1 < out_cap) {
                out[pos++] = '+';
                prev_space = 1;
            }
            continue;
        }
        prev_space = 0;
        if (ascii_is_alnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~') {
            if (pos + 1 >= out_cap) break;
            out[pos++] = (char)ch;
        } else {
            if (pos + WID_URL_ENC_NEED > out_cap) break;
            out[pos++] = '%';
            out[pos++] = kHex[(ch >> WID_HEX_SHIFT) & WID_HEX_NIB_MASK];
            out[pos++] = kHex[ch & WID_HEX_NIB_MASK];
        }
    }
    out[pos] = 0;
    return pos > (isize)sizeof(kPrefix) - 1;
}

void chan_exec_selection_ctx(AppState *app, const BrowserTab *tab, b32 is_search) {
    if (!app || !tab || !tab->has_thread || app->selection.state == SEL_IDLE) return;
    const Post *sp = thread_find_post(&tab->thread, app->selection.post_no);
    if (!sp) return;
    Str sel = extract_selected_comment_text(&app->frame, sp, app->selection.start_idx, app->selection.end_idx);
    if (sel.len <= 0) return;
    if (is_search) {
        char url[URL_CAP];
        if (chan_build_search_url(sel, url, (isize)sizeof(url))) {
            os_open_url(url);
            app_set_status(app, "Searching web in browser");
        }
    } else {
        os_clipboard_set(sel);
        app_set_status(app, "Copied %lld bytes to clipboard", (i64)sel.len);
    }
}

static Str chan_post_flat_text(Arena *a, const Post *p) {
    if (!p || p->token_count <= 0) return STR_EMPTY;
    i32 total = 0;
    for (isize i = 0; i < p->token_count; ++i) total += (i32)p->tokens[i].text.len;
    if (total <= 0) return STR_EMPTY;
    return extract_selected_comment_text(a, p, 0, total);
}

static void chan_sel_expand_unit(Str full, TextSelGran gran, i32 idx, i32 *out_lo, i32 *out_hi) {
    isize lo = idx;
    isize hi = idx;
    if (gran == SEL_GRAN_WORD) {
        str_expand_word_at(full, (isize)idx, &lo, &hi);
    } else if (gran == SEL_GRAN_LINE) {
        str_expand_line_at(full, (isize)idx, &lo, &hi);
    }
    *out_lo = (i32)lo;
    *out_hi = (i32)hi;
}

void chan_selection_press(AppState *app, const Post *p, u64 instance_id,
                          i32 hit_idx, i32 mx, i32 my, u32 mods, f64 now_sec) {
    TextSelection *sel = &app->selection;
    if ((mods & OS_MOD_SHIFT) && sel->state == SEL_ACTIVE && sel->instance_id == instance_id) {
        sel->state = SEL_DRAGGING;
        sel->granularity = SEL_GRAN_CHAR;
        sel->end_idx = hit_idx;
        sel->click_count = 1;
        return;
    }

    b32 same_post = (sel->instance_id == instance_id && sel->click_count > 0);
    b32 same_spot = (i32_abs(mx - sel->last_click_x) <= WID_SEL_CLICK_DIST &&
                     i32_abs(my - sel->last_click_y) <= WID_SEL_CLICK_DIST);
    f64 dt = now_sec - sel->last_click_t;
    if (same_post && same_spot && dt >= 0.0 && dt <= WID_SEL_MULTICLICK_SEC) {
        sel->click_count = (sel->click_count >= WID_SEL_CLICK_LINE) ? 1 : (sel->click_count + 1);
    } else {
        sel->click_count = 1;
    }
    sel->last_click_t = now_sec;
    sel->last_click_x = mx;
    sel->last_click_y = my;
    sel->state = SEL_DRAGGING;
    sel->instance_id = instance_id;
    sel->post_no = p ? p->no : 0;

    if (sel->click_count == WID_SEL_CLICK_WORD) {
        sel->granularity = SEL_GRAN_WORD;
        Str full = chan_post_flat_text(&app->frame, p);
        i32 lo = hit_idx, hi = hit_idx;
        chan_sel_expand_unit(full, SEL_GRAN_WORD, hit_idx, &lo, &hi);
        sel->anchor_lo = lo;
        sel->anchor_hi = hi;
        sel->start_idx = lo;
        sel->end_idx = hi;
    } else if (sel->click_count >= WID_SEL_CLICK_LINE) {
        sel->granularity = SEL_GRAN_LINE;
        Str full = chan_post_flat_text(&app->frame, p);
        i32 lo = hit_idx, hi = hit_idx;
        chan_sel_expand_unit(full, SEL_GRAN_LINE, hit_idx, &lo, &hi);
        sel->anchor_lo = lo;
        sel->anchor_hi = hi;
        sel->start_idx = lo;
        sel->end_idx = hi;
    } else {
        sel->granularity = SEL_GRAN_CHAR;
        sel->anchor_lo = hit_idx;
        sel->anchor_hi = hit_idx;
        sel->start_idx = hit_idx;
        sel->end_idx = hit_idx;
    }
}

void chan_selection_drag(AppState *app, const Post *p, i32 hit_idx, b32 btn_down) {
    TextSelection *sel = &app->selection;
    if (!btn_down) {
        sel->state = (sel->start_idx != sel->end_idx) ? SEL_ACTIVE : SEL_IDLE;
        return;
    }
    if (sel->granularity == SEL_GRAN_CHAR) {
        sel->end_idx = hit_idx;
        return;
    }
    Str full = chan_post_flat_text(&app->frame, p);
    i32 u0 = hit_idx, u1 = hit_idx;
    chan_sel_expand_unit(full, sel->granularity, hit_idx, &u0, &u1);
    if (u0 < sel->anchor_lo) {
        sel->start_idx = sel->anchor_hi;
        sel->end_idx = u0;
    } else if (u1 > sel->anchor_hi) {
        sel->start_idx = sel->anchor_lo;
        sel->end_idx = u1;
    } else {
        sel->start_idx = sel->anchor_lo;
        sel->end_idx = sel->anchor_hi;
    }
}

const ThreadData *chan_find_cross_thread_data(const AppState *app, const char *board,
                                              i64 thread_no, f64 now_sec, i32 *out_failed_status) {
    if (out_failed_status) *out_failed_status = 0;
    if (!app || !board || !board[0] || thread_no <= 0) return 0;
    Str b = str_from_cstr(board);
    for (i32 i = 0; i < app->tab_count; ++i) {
        const BrowserTab *t = &app->tabs[i];
        if (t->has_thread && t->thread.op_no == thread_no &&
            str_eq_nocase(str_from_cstr(t->thread.board), b)) {
            return &t->thread;
        }
    }
    for (i32 i = 0; i < MAX_PREF_THREADS; ++i) {
        const PrefThreadSlot *s = &app->pref_threads[i];
        if (s->state == PREF_SLOT_EMPTY || s->thread_no != thread_no) continue;
        if (!str_eq_nocase(str_from_cstr(s->board), b)) continue;
        if (s->state == PREF_SLOT_READY) return &s->thread;
        if (s->state == PREF_SLOT_FAILED) {
            b32 fresh_err = (s->status_code == HTTP_NOT_FOUND) ||
                            ((now_sec - s->fetched_at) < app->tw.pref_thread_ttl_sec);
            if (fresh_err) {
                if (out_failed_status) *out_failed_status = s->status_code ? s->status_code : -1;
                return 0;
            }
        }
    }
    return 0;
}

void chan_hover_quote_set(AppState *app, Str board_opt, i64 thread_no, i64 target_no,
                          i64 origin_no, const OS_Input *inp, f64 now_sec, b32 *out_hit_quote) {
    if (out_hit_quote) *out_hit_quote = 1;
    b32 is_cross = (thread_no > 0 && board_opt.len > 0);
    i64 eff_target = (target_no > 0) ? target_no : thread_no;
    HoverQuoteState *hq = &app->hover_quote;
    b32 same = hq->active && hq->target_no == eff_target && hq->origin_no == origin_no &&
               hq->target_thread == (is_cross ? thread_no : 0) &&
               ((!is_cross && !hq->target_board[0]) ||
                (is_cross && str_eq_nocase(str_from_cstr(hq->target_board), board_opt)));
    if (!same) {
        hq->active = 1;
        hq->target_no = eff_target;
        hq->origin_no = origin_no;
        hq->target_thread = is_cross ? thread_no : 0;
        if (is_cross) cstr_copy(hq->target_board, (isize)sizeof(hq->target_board), board_opt);
        else hq->target_board[0] = 0;
    }
    hq->anchor_x = inp->mouse_x;
    hq->anchor_y = inp->mouse_y;
    if (is_cross) {
        i32 failed_status = 0;
        if (!chan_find_cross_thread_data(app, hq->target_board, hq->target_thread, now_sec, &failed_status) &&
            !failed_status) {
            app_note_hover_prefetch(app, hq->target_board, hq->target_thread, now_sec);
        }
    }
}

const Post *chan_resolve_hover_quote(AppState *app, const BrowserTab *tab, f64 now_sec, Str *out_fallback_msg) {
    if (out_fallback_msg) *out_fallback_msg = STR_EMPTY;
    if (!app || !app->hover_quote.active) return 0;
    const HoverQuoteState *hq = &app->hover_quote;
    if (hq->target_thread > 0 && hq->target_board[0]) {
        i32 failed_status = 0;
        const ThreadData *ctd = chan_find_cross_thread_data(app, hq->target_board, hq->target_thread,
                                                            now_sec, &failed_status);
        if (ctd) {
            const Post *p = thread_find_post(ctd, hq->target_no);
            if (!p && out_fallback_msg) {
                *out_fallback_msg = str_fmt(&app->frame, ">>>/%s/%lld — Post not found in thread #%lld",
                                            hq->target_board, hq->target_no, hq->target_thread);
            }
            return p;
        }
        if (out_fallback_msg) {
            if (failed_status == HTTP_NOT_FOUND) {
                *out_fallback_msg = str_fmt(&app->frame, ">>>/%s/%lld — 404 Thread not found",
                                            hq->target_board, hq->target_no);
            } else if (failed_status != 0) {
                *out_fallback_msg = str_fmt(&app->frame, ">>>/%s/%lld — Failed to load thread",
                                            hq->target_board, hq->target_no);
            } else {
                *out_fallback_msg = str_fmt(&app->frame, "Loading >>>/%s/%lld…",
                                            hq->target_board, hq->target_no);
            }
        }
        return 0;
    }
    const Post *p = (tab && tab->has_thread) ? thread_find_post(&tab->thread, hq->target_no) : 0;
    if (!p && out_fallback_msg) {
        *out_fallback_msg = str_fmt(&app->frame, ">>%lld — Post not found in this thread", hq->target_no);
    }
    return p;
}

b32 chan_inline_video(ChanUi *ui, Rect vid_r, i32 ctrl_h, VideoPlayerState *vp,
                      Str link_url, Str filename, const char *loading_lbl, const char *failed_lbl,
                      b32 *out_scroll_consumed, b32 *out_opened_ctx,
                      i32 *out_vid_w, i32 *out_vid_h) {
    AppState *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    b32 close_clicked = 0;

    b32 new_vf = 0;
    OS_VideoFrame vf = os_video_poll(vp->video, &new_vf);
    if (vf.failed && vf.http_status == HTTP_TOO_MANY_REQUESTS) {
        app_record_vid_failure(app, 0, vf.http_status, vf.retry_after_sec, ui->now_sec);
    }
    if (vf.ready && !vf.playing && !vp->loop) vp->playing = 0;
    if (vp->scrub_state == VSCRUB_GRACE && ui->now_sec >= vp->seek_grace_until) vp->scrub_state = VSCRUB_IDLE;
    if (new_vf && ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    if (vp->playing && !vf.failed && ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    if (out_vid_w) *out_vid_w = vf.w;
    if (out_vid_h) *out_vid_h = vf.h;

    UI_VERIFY_SCOPE_BEGIN(c, CHAN_WT_VIDEO_PLAYER, UI_WK_INTERACTIVE, STR("video"), vid_r,
                          UI_WF_ENABLED | UI_WF_ALLOW_OVERFLOW, __FILE__, __FILE__, __LINE__);
    if (vf.ready && vf.pixels && vf.w > 0 && vf.h > 0) {
        draw_image_scaled_uncached(c, vf.pixels, vf.w, vf.h, vid_r);
    } else {
        draw_rect_fill(c, vid_r, th->inline_bg);
        Str lbl_s;
        i32 px = ui_font_px(z, app->tw.font_ui_sm);
        OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, px);
        if (vf.failed && vf.http_status == HTTP_TOO_MANY_REQUESTS) {
            f64 cdn_until = app_cdn_rate_limit_until(app);
            i32 rem = cdn_until > ui->now_sec ? (i32)(cdn_until - ui->now_sec) : vf.retry_after_sec;
            lbl_s = (rem > 0)
                        ? str_fmt(&app->frame, "CDN rate limited (HTTP 429, %dm %ds)",
                                  rem / WID_SEC_PER_MIN, rem % WID_SEC_PER_MIN)
                        : STR("CDN rate limited (HTTP 429)");
            if (os_text_width(OS_FONT_REGULAR, px, lbl_s) > vid_r.w - WID_TIME_PAD_MIN * 2) {
                lbl_s = (rem > 0) ? str_fmt(&app->frame, "HTTP 429 (%dm %ds)", rem / WID_SEC_PER_MIN, rem % WID_SEC_PER_MIN) : STR("HTTP 429");
            }
        } else {
            lbl_s = str_from_cstr(vf.failed ? failed_lbl : loading_lbl);
        }
        i32 tw = os_text_width(OS_FONT_REGULAR, px, lbl_s);
        canvas_push_clip(c, vid_r);
        draw_text(c, OS_FONT_REGULAR, px, vid_r.x + (vid_r.w - tw) / 2, vid_r.y + (vid_r.h - fm.line_height) / 2, lbl_s, th->muted_text);
        canvas_pop_clip(c);
    }
    draw_rect_outline(c, vid_r, th->preview_border, 1);

    if (ui->f.allow_input && rect_contains(vid_r, inp->mouse_x, inp->mouse_y)) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        if (inp->btn_pressed[OS_MBTN_RIGHT]) {
            app_open_media_context_menu(app, inp->mouse_x, inp->mouse_y, STR_EMPTY, link_url, link_url, filename, 0, 0);
            if (out_opened_ctx) *out_opened_ctx = 1;
        } else if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_MIDDLE]) {
            close_clicked = 1;
        } else if (inp->scroll_y != 0.0f && vf.has_audio) {
            app_set_volume(app, app->volume - inp->scroll_y * app->tw.vol_step);
            vp->muted = (app->volume <= WID_VOL_MUTE_EPS);
            os_video_set_volume(vp->video, app->volume, vp->muted);
            if (out_scroll_consumed) *out_scroll_consumed = 1;
        }
    }
    UI_VERIFY_SCOPE_END(c);

    /* Classic video control bar + scrubber directly below */
    Rect cbar = rect_make(vid_r.x, vid_r.y + vid_r.h, vid_r.w, ctrl_h);
    draw_rect_fill(c, cbar, th->bar_bg);
    draw_rect_outline(c, cbar, th->bar_border, 1);

    i32 cpad = ui_sc(z, WID_BTN_PAD_DP, WID_BTN_PAD_MIN);
    i32 cgap = ui_sc(z, WID_BTN_PAD_DP, WID_BTN_PAD_MIN);
    i32 cy_pad = ui_sc(z, WID_BTN_YPAD_DP, WID_BTN_PAD_MIN);
    i32 bh = i32_max(WID_BAR_MIN_H, cbar.h - cy_pad * 2);
    Rect row = rect_center_y(rect_pad_xy(cbar, cpad, 0), bh);
    i32 vf12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 vf11 = ui_font_px(z, app->tw.font_ui_xs);

    i32 play_w = ui_sc(z, WID_BTN_PLAY_W_DP, WID_BTN_PLAY_MIN_W);
    Rect play_r = rect_cut_left(&row, play_w);
    rect_cut_left(&row, cgap);
    if (ui_button(&ui->f, play_r, vp->playing ? STR("||") : STR(">"), vf12, 1, 0, 0, 0).clicked) {
        vp->playing = !vp->playing;
        os_video_set_playing(vp->video, vp->playing);
    }

    i32 xbtn_w = ui_sc(z, WID_BTN_X_W_DP, WID_BTN_X_MIN_W);
    Rect close_r = rect_cut_right(&row, xbtn_w);
    rect_cut_right(&row, cgap);
    if (ui_button(&ui->f, close_r, STR("x"), vf12, 1, 0, 0, 0).clicked) {
        close_clicked = 1;
    }

    Rect loop_r = rect_cut_right(&row, xbtn_w);
    rect_cut_right(&row, cgap);
    if (ui_button(&ui->f, loop_r, STR("R"), vf11, 1, vp->loop, 0, 0).clicked) {
        vp->loop = !vp->loop;
        os_video_set_loop(vp->video, vp->loop);
    }

    char vlbl[WID_VOL_LBL_CAP];
    i32 vpct = (i32)(app->volume * WID_PCT_SCALE + 0.5f);
    if (vp->muted || vpct == 0) {
        cstr_copy(vlbl, (isize)sizeof(vlbl), STR("Mute"));
    } else {
        cstr_fmt(vlbl, (isize)sizeof(vlbl), "%d%%", vpct);
    }
    i32 vol_w = ui_sc(z, WID_BTN_VOL_W_DP, WID_BTN_VOL_MIN_W);
    Rect vol_r = rect_cut_right(&row, vol_w);
    if (ui_button(&ui->f, vol_r, str_from_cstr(vlbl), vf11, 1, vp->muted, 0, 0).clicked) {
        vp->muted = !vp->muted;
        os_video_set_volume(vp->video, app->volume, vp->muted);
    }

    f64 disp_pos = (vp->scrub_state != VSCRUB_IDLE) ? vp->scrub_val_sec : vf.pos_sec;
    char tlbl[WID_TIME_LBL_CAP];
    i32 p_s = i32_max(0, (i32)disp_pos);
    i32 d_s = i32_max(0, (i32)vf.dur_sec);
    cstr_fmt(tlbl, (isize)sizeof(tlbl), "%d:%02d/%d:%02d",
             p_s / WID_SEC_PER_MIN, p_s % WID_SEC_PER_MIN,
             d_s / WID_SEC_PER_MIN, d_s % WID_SEC_PER_MIN);
    OS_FontMetrics fm_vt = os_font_metrics(OS_FONT_REGULAR, vf11);
    i32 tw = os_text_width(OS_FONT_REGULAR, vf11, str_from_cstr(tlbl)) + ui_sc(z, WID_TIME_PAD_DP, WID_TIME_PAD_MIN);
    Rect time_r = rect_cut_right(&row, tw);
    draw_text(c, OS_FONT_REGULAR, vf11, time_r.x + ui_sc(z, WID_TIME_PAD_X_DP, 1), time_r.y + (time_r.h - fm_vt.line_height) / 2,
              str_from_cstr(tlbl), th->muted_text);

    i32 scr_w = i32_max(ui_sc(z, WID_SCR_MIN_W_DP, WID_SCR_MIN_W), row.w - ui_sc(z, WID_SCR_GAP_DP, WID_SCR_GAP_MIN));
    Rect scr = rect_make(row.x + 2, row.y, scr_w, row.h);
    UI_VERIFY_SCOPE_BEGIN(c, CHAN_WT_VIDEO_SCRUBBER, UI_WK_INTERACTIVE, STR("scrubber"), scr,
                          UI_WF_ENABLED | UI_WF_ALLOW_OVERFLOW, __FILE__, __FILE__, __LINE__);
    b32 scr_hot = ui->f.allow_input && rect_contains(scr, inp->mouse_x, inp->mouse_y);
    if (scr_hot && ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
    if (scr_hot && inp->btn_pressed[OS_MBTN_LEFT] && vf.dur_sec > 0.0) {
        vp->scrub_state = VSCRUB_DRAGGING;
        os_video_set_volume(vp->video, app->volume, 1);
        f64 frac = f64_clamp(0.0, (f64)(inp->mouse_x - scr.x) / (f64)i32_max(1, scr.w), 1.0);
        vp->scrub_val_sec = frac * vf.dur_sec;
        vp->last_seek_t = ui->now_sec;
        os_video_seek(vp->video, vp->scrub_val_sec, 0);
    }
    if (vp->scrub_state == VSCRUB_DRAGGING) {
        if (inp->btn_down[OS_MBTN_LEFT] && vf.dur_sec > 0.0) {
            f64 frac = f64_clamp(0.0, (f64)(inp->mouse_x - scr.x) / (f64)i32_max(1, scr.w), 1.0);
            vp->scrub_val_sec = frac * vf.dur_sec;
            if (ui->now_sec - vp->last_seek_t >= app->tw.seek_throttle_sec) {
                vp->last_seek_t = ui->now_sec;
                os_video_seek(vp->video, vp->scrub_val_sec, 0);
            }
        } else {
            vp->scrub_state = VSCRUB_GRACE;
            vp->seek_grace_until = ui->now_sec + app->tw.seek_grace_sec;
            os_video_seek(vp->video, vp->scrub_val_sec, 1);
            os_video_set_volume(vp->video, app->volume, vp->muted);
        }
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }

    i32 trk_h = (scr_hot || vp->scrub_state == VSCRUB_DRAGGING) ? ui_sc(z, WID_TRK_H_HOT_DP, WID_TRK_H_HOT_MIN) : ui_sc(z, WID_TRK_H_DP, WID_TRK_H_MIN);
    Rect trk = rect_center_y(scr, trk_h);
    draw_rect_fill(c, trk, th->input_bg);
    f64 frac = (vf.dur_sec > WID_DUR_MIN_EPS) ? f64_clamp(0.0, disp_pos / vf.dur_sec, 1.0) : 0.0;
    i32 fill_w = (i32)(frac * (f64)scr.w + 0.5);
    if (fill_w > 0) draw_rect_fill(c, rect_get_left(trk, fill_w), th->quotelink);
    if (scr_hot && vp->scrub_state != VSCRUB_DRAGGING) {
        draw_rect_fill(c, rect_make(inp->mouse_x, scr.y + 2, 1, scr.h - WID_SCR_CURSOR_PAD), rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, WID_SCR_CURSOR_A));
    }
    i32 knob_w = ui_sc(z, WID_KNOB_W_DP, WID_KNOB_W_MIN);
    i32 knob_h = i32_min(scr.h, ui_sc(z, WID_KNOB_H_DP, WID_KNOB_H_MIN));
    i32 knob_x = i32_clamp(scr.x, scr.x + fill_w - knob_w / 2, scr.x + scr.w - knob_w);
    draw_rect_fill(c, rect_center_y(rect_make(knob_x, scr.y, knob_w, scr.h), knob_h), th->text);
    UI_VERIFY_SCOPE_END(c);
    return close_clicked;
}

isize wrap_next_line(Str text, isize start, OS_FontStyle st, i32 px, i32 max_w,
                     isize bold_end, i32 *out_w) {
    if (out_w) *out_w = 0;
    if (start >= text.len) return text.len;
    max_w = i32_max(WID_WRAP_MIN_W, max_w);

    const OS_FontPage *pg_reg  = os_font_page(st, px);
    const OS_FontPage *pg_bold = (bold_end > start) ? os_font_page(OS_FONT_BOLD, px) : 0;

    isize end = start;
    isize last_sp = -1;
    i32 lw = 0;
    i32 lw_26_6 = 0;
    u32 prev_cp = 0;
    b32 prev_bold = 0;
    i32 last_sp_trim_w = 0;
    const u8 *p = text.data + start;
    const u8 *pe = text.data + text.len;
    while (p < pe) {
        u8 b0 = *p;
        if (b0 == '\n' || b0 == '\r') break;
        isize byte_off = (isize)(p - text.data);
        b32 is_bold = (bold_end > 0 && byte_off < bold_end);
        const OS_FontPage *pg = is_bold ? pg_bold : pg_reg;
        OS_FontStyle cur_st = is_bold ? OS_FONT_BOLD : st;
        u32 cp = 0;
        i32 adv_26_6 = 0;
        i32 kern_26_6 = 0;
        if (pg && b0 >= WID_ASCII_SPACE && b0 < WID_ASCII_DEL) {
            cp = b0;
            i32 idx = (i32)b0 - WID_ASCII_SPACE;
            adv_26_6 = (i32)pg->ascii_adv_26_6[idx];
            if (is_bold == prev_bold && prev_cp >= WID_ASCII_SPACE && prev_cp < WID_ASCII_DEL) {
                kern_26_6 = (i32)pg->ascii_kern_26_6[(i32)prev_cp - WID_ASCII_SPACE][idx];
            }
            p++;
        } else {
            cp = utf8_next(&p, pe);
            adv_26_6 = os_font_glyph(cur_st, px, cp).adv_26_6;
            if (is_bold == prev_bold && prev_cp) {
                kern_26_6 = os_font_kerning_26_6(cur_st, px, prev_cp, cp);
            }
        }
        i32 next_w_26_6 = lw_26_6 + kern_26_6 + adv_26_6;
        i32 next_w = (next_w_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
        if (next_w > max_w && end > start) {
            if (last_sp > start) {
                end = last_sp;
                lw = last_sp_trim_w;
            }
            break;
        }
        i32 prev_lw = lw;
        lw_26_6 = next_w_26_6;
        lw = next_w;
        prev_cp = cp;
        prev_bold = is_bold;
        end = (isize)(p - text.data);
        if (cp == ' ' || cp == '/' || cp == '-') {
            last_sp = end;
            last_sp_trim_w = (cp == ' ') ? prev_lw : next_w;
        }
    }
    if (end == start) {
        const u8 *p2 = text.data + start;
        b32 is_bold = (bold_end > 0 && start < bold_end);
        u32 cp = utf8_next(&p2, pe);
        end = (isize)(p2 - text.data);
        lw = os_font_glyph(is_bold ? OS_FONT_BOLD : st, px, cp).advance;
    }
    if (out_w) *out_w = lw;
    return end;
}

WrappedTextLines wrap_plain_text_lines(Arena *a, Str text, OS_FontStyle st, i32 px, i32 max_w, isize max_lines) {
    WrappedTextLines out = {0};
    if (text.len <= 0 || max_lines <= 0) return out;
    StrSlice lines = {0};
    isize pos = 0;
    while (pos < text.len && lines.len < max_lines) {
        if (text.data[pos] == '\r') {
            pos++;
            continue;
        }
        if (text.data[pos] == '\n') {
            str_slice_arr_append(a, &lines, STR_EMPTY);
            pos++;
            continue;
        }
        i32 lw = 0;
        isize end = wrap_next_line(text, pos, st, px, max_w, 0, &lw);
        Str ln = str_trim(str_slice(text, pos, end));
        str_slice_arr_append(a, &lines, ln);
        if (lw > out.max_w) out.max_w = lw;
        pos = end;
        while (pos < text.len && text.data[pos] == ' ') pos++;
        if (pos < text.len && text.data[pos] == '\r') pos++;
        if (pos < text.len && text.data[pos] == '\n') pos++;
    }
    out.lines = lines.data;
    out.count = lines.len;
    return out;
}

void draw_hover_media_overlay(AppState *app, SwCanvas *c, f64 now_sec, b32 *out_needs_redraw) {
    HoverMediaState *hm = &app->hover_media;
    if (!hm->active) return;
    PROF_BEGIN("draw_hover_media_overlay");

    i32 gap = HOVER_MEDIA_GAP;
    i32 right_avail = c->w - hm->anchor_x - gap - HOVER_MEDIA_PAD_X;
    i32 left_avail  = hm->anchor_x - gap - HOVER_MEDIA_PAD_X;
    i32 max_w = i32_max(HOVER_MEDIA_MIN_W, hm->place_right ? right_avail : left_avail);
    i32 max_h = i32_max(HOVER_MEDIA_MIN_H, c->h - HOVER_MEDIA_PAD_V);

    const u32 *pixels = 0;
    i32 src_w = 0, src_h = 0;
    b32 ready = 0, failed = hm->failed;
    i32 fail_status = hm->fail_http_status;
    i32 fail_retry = hm->fail_retry_after;

    if (!failed && hm->is_video) {
        if (hm->vid_open_pending) {
            *out_needs_redraw = 1;
            if ((now_sec - hm->started_at) < HOVER_COLD_DEBOUNCE_SEC) {
                PROF_END();
                return;
            }
            hm->vid_open_pending = 0;
            PROF_BEGIN("os_video_open");
            hm->video = os_video_open(hm->url, app->volume, 1);
            PROF_END();
        }
        b32 new_vf = 0;
        OS_VideoFrame vf = os_video_poll(hm->video, &new_vf);
        if (vf.has_audio && !hm->has_audio) {
            hm->has_audio = 1;
            hm->hud_until = now_sec + kHoverMediaHudSec;
        }
        ready = vf.ready;
        failed = vf.failed;
        fail_status = vf.http_status;
        fail_retry = vf.retry_after_sec;
        pixels = vf.pixels;
        src_w = vf.w;
        src_h = vf.h;
        hm->vid_ready = vf.ready;
        hm->vid_w = vf.w;
        hm->vid_h = vf.h;
        hm->vid_pos = vf.pos_sec;
        if (!failed) *out_needs_redraw = 1;
    } else if (!failed) {
        b32 probing = now_sec - hm->started_at < HOVER_COLD_DEBOUNCE_SEC;
        ChanImageView iv = chan_image_request(hm->media_hash, probing ? 0 : hm->url,
                                              max_w, max_h, 0, now_sec, out_needs_redraw);
        if (probing && !iv.ready) {
            *out_needs_redraw = 1;
            PROF_END();
            return;
        }
        ready = iv.ready;
        failed = iv.failed;
        pixels = iv.pixels;
        src_w = iv.w;
        src_h = iv.h;
    }

    if (failed) {
        if (!hm->failed) {
            if (hm->video.id != 0) {
                os_video_close(hm->video);
                hm->video.id = 0;
            }
            hm->vid_open_pending = 0;
            hm->failed = 1;
            hm->fail_http_status = fail_status;
            hm->fail_retry_after = fail_retry;
            if (hm->is_video) {
                app_record_vid_failure(app, hm->media_hash, fail_status, fail_retry, now_sec);
                if (fail_status == HTTP_TOO_MANY_REQUESTS) {
                    f64 cdn_until = app_cdn_rate_limit_until(app);
                    i32 rem = (cdn_until > now_sec) ? (i32)(cdn_until - now_sec) : fail_retry;
                    app_set_status(app, "CDN rate limited (HTTP 429) — cached media still works (retry in %dm %ds)",
                                   rem / WID_SEC_PER_MIN, rem % WID_SEC_PER_MIN);
                }
            }
        }
    }

    f32 z = app->zoom;
    i32 ov_px = ui_font_px(z, app->tw.font_ui_md);
    OS_FontMetrics fm_ov = os_font_metrics(OS_FONT_REGULAR, ov_px);
    i32 disp_w = 0, disp_h = 0;
    Str status_badge = STR_EMPTY;
    if (hm->failed && hm->fail_http_status == HTTP_TOO_MANY_REQUESTS) {
        f64 cdn_until = app_cdn_rate_limit_until(app);
        i32 rem = (cdn_until > now_sec) ? (i32)(cdn_until - now_sec) : hm->fail_retry_after;
        status_badge = (rem > 0) ? str_fmt(&app->frame, "CDN rate limited (HTTP 429, %dm %ds)", rem / WID_SEC_PER_MIN, rem % WID_SEC_PER_MIN) : STR("CDN rate limited (HTTP 429)");
    } else if (hm->failed) {
        status_badge = (hm->fail_http_status == HTTP_NOT_FOUND) ? STR("Media not found (HTTP 404)")
                     : (hm->fail_http_status >= HTTP_BAD_REQUEST) ? str_fmt(&app->frame, "Media unavailable (HTTP %d)", hm->fail_http_status)
                     : (hm->is_video ? STR("Video unavailable") : STR("Image unavailable"));
    } else if (ready && src_w > 0 && src_h > 0) {
        f32 sc = f32_min(1.0f, f32_min((f32)max_w / (f32)src_w, (f32)max_h / (f32)src_h));
        disp_w = i32_max(HOVER_MEDIA_DISP_MIN, (i32)((f32)src_w * sc + 0.5f));
        disp_h = i32_max(HOVER_MEDIA_DISP_MIN, (i32)((f32)src_h * sc + 0.5f));
    } else {
        if (hm->started_at > 0.0 && (now_sec - hm->started_at) < WID_HOVER_LOAD_GRACE_S) {
            PROF_END();
            return;
        }
        status_badge = str_fmt(&app->frame, "Loading %s (%dx%d)…",
                               hm->is_video ? "video" : "image", hm->nat_w, hm->nat_h);
    }
    if (status_badge.len > 0) {
        disp_w = os_text_width(OS_FONT_REGULAR, ov_px, status_badge) + ui_sc(z, kHoverMediaLoadPadW, HOVER_MEDIA_LOAD_PAD_W);
        disp_w = i32_min(disp_w, i32_max(HOVER_MEDIA_DISP_MIN, c->w - HOVER_MEDIA_CLAMP_X * 2 - 2));
        disp_h = fm_ov.line_height + ui_sc(z, kHoverMediaLoadPadH, HOVER_MEDIA_LOAD_PAD_H);
    }

    i32 px = hm->place_right ? (hm->anchor_x + gap) : (hm->anchor_x - gap - disp_w);
    px = i32_clamp(HOVER_MEDIA_CLAMP_X, px, i32_max(HOVER_MEDIA_CLAMP_X, c->w - (disp_w + 2) - HOVER_MEDIA_CLAMP_X));
    i32 py = i32_clamp(HOVER_MEDIA_CLAMP_Y, hm->anchor_y - disp_h / 2, i32_max(HOVER_MEDIA_CLAMP_Y, c->h - disp_h - HOVER_MEDIA_CLAMP_Y));

    Rect box = rect_make(px, py, disp_w + 2, disp_h + 2);
    chan_surface_begin(c, CHAN_WT_HOVERCARD, STR("hover_media"), box, UI_WF_NONE);
    draw_rect_fill(c, rect_make(box.x + HOVER_MEDIA_SHADOW_OFF, box.y + HOVER_MEDIA_SHADOW_OFF, box.w, box.h), rgba(0, 0, 0, HOVER_MEDIA_SHADOW_A));
    draw_rect_fill(c, box, rgb_hex(HOVER_MEDIA_BG_HEX));

    if (ready && pixels) {
        if (hm->is_video) draw_image_scaled_uncached(c, pixels, src_w, src_h, rect_make(px + 1, py + 1, disp_w, disp_h));
        else draw_image_scaled(c, pixels, src_w, src_h, rect_make(px + 1, py + 1, disp_w, disp_h));
    } else {
        canvas_push_clip(c, rect_pad(box, 1));
        draw_text(c, OS_FONT_REGULAR, ov_px, px + ui_sc(z, kHoverMediaTextX, HOVER_MEDIA_TEXT_X_MIN), py + 1 + (disp_h - fm_ov.line_height) / 2, status_badge, rgb_hex(HOVER_MEDIA_FG_HEX));
        canvas_pop_clip(c);
    }
    draw_rect_outline(c, box, app_theme(app)->bar_border, 1);

    if (hm->is_video && hm->has_audio && now_sec < hm->hud_until) {
        i32 pct = (i32)(app->volume * kHoverMediaVolPct + 0.5f);
        Str hud = str_fmt(&app->frame, "Vol: %d%%", pct);
        OS_FontMetrics fm_hb = os_font_metrics(OS_FONT_BOLD, ov_px);
        i32 hpad = ui_sc(z, kHoverMediaHudPad, HOVER_MEDIA_HUD_PAD_MIN);
        i32 hw = os_text_width(OS_FONT_BOLD, ov_px, hud) + hpad * 2;
        i32 hh = fm_hb.line_height + ui_sc(z, kHoverMediaHudPad, HOVER_MEDIA_HUD_PAD_MIN);
        Rect hr = rect_make(box.x + box.w - hw - hpad, box.y + hpad, hw, hh);
        draw_rect_fill(c, hr, rgba(0, 0, 0, HOVER_MEDIA_HUD_BG_A));
        draw_text(c, OS_FONT_BOLD, ov_px, hr.x + hpad, hr.y + (hh - fm_hb.line_height) / 2,
                  hud, rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, RGBA_MAX));
        *out_needs_redraw = 1;
    }
    chan_surface_end(c);
    PROF_END();
}
