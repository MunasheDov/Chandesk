#pragma once

/*
 * Settings Popover Helpers (included by app/chan_popovers.c).
 * Pure C11, zero JSON, zero libc, zero OS headers.
 */

enum {
    SPOP_ROW_MIN_H      = 18,
    SPOP_DD_MIN_W       = 96,
    SPOP_ZOOM_BTN_MIN   = 22,
    SPOP_ZOOM_RST_MIN   = 44,
    SPOP_GAP_MIN        = 3,
    SPOP_PCT_ROUND      = 100,
    SPOP_THEME_MIN_W    = 84,
    SPOP_SORT_MIN_W     = 96,
    SPOP_FONT_MIN_W     = 170,
    SPOP_FONT_MIN_H     = 160,
    SPOP_FONT_MIN_CL    = 100,
    SPOP_TH_ROW_MIN     = 15,
    SPOP_SORT_ROW_MIN   = 15,
    SPOP_APPEAR_ROWS    = 5,
    SPOP_RENDER_ROW_IDX = 3,
    SPOP_CLAMP_MARGIN   = 6,
    SPOP_SHADOW_ALPHA   = 55,
    SPOP_EDGE_PAD       = 12,
};

static const f32 SPOP_ROW_H_DP      = 22.0f;
static const f32 SPOP_ROW_STEP_DP   = 26.0f;
static const f32 SPOP_DD_W_DP       = 136.0f;
static const f32 SPOP_FONT_W_DP     = 224.0f;
static const f32 SPOP_FONT_H_DP     = 260.0f;
static const f32 SPOP_ZOOM_BTN_DP   = 26.0f;
static const f32 SPOP_ZOOM_RST_DP   = 54.0f;
static const f32 SPOP_GAP_DP        = 4.0f;
static const f32 SPOP_HALF_PCT      = 0.5f;

static void settings_revert_preview(AppState *app, BrowserTab *tab, const ThemePalette **io_th) {
    if (app->preview_kind == PREVIEW_THEME) {
        app->theme_id = app->preview_orig_theme;
        if (io_th) *io_th = app_theme(app);
    } else if (app->preview_kind == PREVIEW_SORT && tab) {
        tab->sort_mode = app->preview_orig_sort;
    } else if (app->preview_kind == PREVIEW_FONT) {
        app_apply_font_family_live(app, app->preview_orig_font);
    } else if (app->preview_kind == PREVIEW_FONT_RENDER) {
        app_apply_font_render_live(app, app->preview_orig_font_render);
    }
    app->preview_kind = PREVIEW_NONE;
}

static i32 font_filter_tier(const char *name, Str q) {
    if (!name || !name[0]) return -1;
    if (q.len == 0) return 0;
    Str s = str_from_cstr(name);
    if (str_eq_nocase(s, q)) return 0;
    if (str_starts_with_nocase(s, q)) return 1;
    if (str_contains_nocase(s, q)) return 2;
    return -1;
}

static const char *find_top_matching_font(const AppState *app) {
    Str q = str_trim(textbox_str(&app->font_search_box));
    i32 max_tier = q.len > 0 ? 2 : 0;
    for (i32 tier = 0; tier <= max_tier; ++tier) {
        for (isize i = 0; i < app->font_family_count; ++i) {
            if (font_filter_tier(app->font_families[i].name, q) == tier) {
                return app->font_families[i].name;
            }
        }
    }
    return 0;
}

static void settings_handle_font_search_input(AppState *app, const OS_Input *inp, b32 *out_needs_redraw) {
    b32 submit = 0;
    if (textbox_handle_input(&app->font_search_box, inp, &app->frame, &submit)) {
        mem_zero(&app->font_pop_scroll, sizeof(app->font_pop_scroll));
        *out_needs_redraw = 1;
    }
    if (submit && app->popover == POP_SETTINGS && app->settings_sub_open == SETTINGS_SUB_FONT) {
        const char *top = find_top_matching_font(app);
        if (top) {
            app_set_font_family(app, top);
            app->preview_kind = PREVIEW_NONE;
            app->settings_sub_open = SETTINGS_SUB_NONE;
            app->focus = FOCUS_NONE;
            *out_needs_redraw = 1;
        }
    }
}

static Str settings_font_render_btn_label(Arena *a, OS_FontRenderMode mode) {
    (void)a;
    if (mode != OS_FONT_RENDER_AUTO && mode < OS_FONT_RENDER_COUNT) {
        return str_from_cstr(kFontRenderLabels[mode]);
    }
    OS_ScreenFontInfo si = os_font_screen_info();
    if (si.detected_mode == OS_FONT_RENDER_RGB) return STR("Auto (RGB)");
    if (si.detected_mode == OS_FONT_RENDER_BGR) return STR("Auto (BGR)");
    if (si.reason == OS_SCREEN_REASON_OLED)    return STR("Auto (Gray · OLED)");
    if (si.reason == OS_SCREEN_REASON_HIDPI)   return STR("Auto (Gray · HiDPI)");
    if (si.reason == OS_SCREEN_REASON_ROTATED) return STR("Auto (Gray · Rot)");
    return STR("Auto (Gray)");
}

static i32 settings_popover_calc_h(const AppState *app, const BrowserTab *tab,
                                   const HistoryEntry *cur_entry, f32 z) {
    (void)cur_entry;
    i32 set_pad_y  = ui_sc(z, POP_SET_PAD_Y_DP, POP_SET_PAD_Y_MIN);
    i32 set_hdr_s  = ui_sc(z, POP_SET_HDR_DP, POP_SET_HDR_MIN);
    i32 set_chk1_s = ui_sc(z, POP_SET_CHK1_DP, POP_SET_CHK1_MIN);
    i32 set_chk2_s = ui_sc(z, POP_SET_CHK2_DP, POP_SET_CHK2_MIN);
    i32 set_spd_s  = ui_sc(z, POP_SET_SPD_DP, POP_SET_SPD_MIN);
    i32 set_sld_s  = ui_sc(z, POP_SET_SLD_DP, POP_SET_SLD_MIN);
    i32 set_btn_s  = ui_sc(z, POP_SET_BTN_S_DP, POP_SET_BTN_MIN_S);
    i32 set_div_s  = ui_sc(z, POP_SET_DIV_DP, POP_SET_DIV_MIN);
    i32 set_row_s  = ui_sc(z, SPOP_ROW_STEP_DP, SPOP_ROW_MIN_H);

    i32 h = set_pad_y;
    /* Appearance: header + theme + font + font size + zoom */
    h += set_hdr_s + set_row_s * SPOP_APPEAR_ROWS;
    /* Divider + Boards & Display */
    h += set_div_s + set_hdr_s + set_chk1_s + set_chk1_s + set_chk2_s + set_spd_s + set_btn_s;
    if (app->hidden_thread_count > 0) h += set_btn_s;
    /* Divider + Scrolling */
    h += set_div_s + set_hdr_s + set_chk1_s + set_chk2_s + set_spd_s + set_sld_s + set_btn_s;
    h += set_pad_y;
    return h;
}

static Rect settings_popover_sub_rect(const AppState *app, const BrowserTab *tab,
                                      Rect pop_rect, Rect bounds, f32 z, i32 c_w) {
    (void)tab;
    Rect empty = {0};
    if (app->settings_sub_open == SETTINGS_SUB_NONE) return empty;

    i32 set_pad_x  = ui_sc(z, POP_SET_PAD_X_DP, POP_SET_PAD_X_MIN);
    i32 set_pad_y  = ui_sc(z, POP_SET_PAD_Y_DP, POP_SET_PAD_Y_MIN);
    i32 set_hdr_s  = ui_sc(z, POP_SET_HDR_DP, POP_SET_HDR_MIN);
    i32 set_row_h  = ui_sc(z, SPOP_ROW_H_DP, SPOP_ROW_MIN_H);
    i32 set_row_s  = ui_sc(z, SPOP_ROW_STEP_DP, SPOP_ROW_MIN_H);
    i32 dd_w       = ui_sc(z, SPOP_DD_W_DP, SPOP_DD_MIN_W);
    i32 pop_pad_s  = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);

    i32 px = pop_rect.x + set_pad_x;
    i32 pw = pop_rect.w - set_pad_x * 2;
    i32 dd_x = px + pw - dd_w;

    if (app->settings_sub_open == SETTINGS_SUB_THEME) {
        i32 th_row_h = ui_sc(z, POP_TH_ROW_DP, SPOP_TH_ROW_MIN);
        i32 ay = pop_rect.y + set_pad_y + set_hdr_s + set_row_h + 2;
        i32 sw = i32_min(i32_max(dd_w, ui_sc(z, POP_THEME_W_DP, SPOP_THEME_MIN_W)),
                         i32_max(SPOP_THEME_MIN_W, c_w - SPOP_EDGE_PAD));
        i32 sh = THEME_COUNT * th_row_h + pop_pad_s * 2;
        return rect_clamp_in(rect_make(dd_x + dd_w - sw, ay, sw, sh), bounds, SPOP_CLAMP_MARGIN);
    }

    if (app->settings_sub_open == SETTINGS_SUB_FONT) {
        i32 fy = pop_rect.y + set_pad_y + set_hdr_s + set_row_s + set_row_h + 2;
        i32 sw = i32_min(i32_max(dd_w, ui_sc(z, SPOP_FONT_W_DP, SPOP_FONT_MIN_W)),
                         i32_max(SPOP_FONT_MIN_W, c_w - SPOP_EDGE_PAD));
        i32 sh = i32_min(ui_sc(z, SPOP_FONT_H_DP, SPOP_FONT_MIN_H),
                         i32_max(SPOP_FONT_MIN_CL, bounds.h - SPOP_EDGE_PAD));
        return rect_clamp_in(rect_make(dd_x + dd_w - sw, fy, sw, sh), bounds, SPOP_CLAMP_MARGIN);
    }

    if (app->settings_sub_open == SETTINGS_SUB_FONT_RENDER) {
        i32 th_row_h = ui_sc(z, POP_TH_ROW_DP, SPOP_TH_ROW_MIN);
        i32 ry = pop_rect.y + set_pad_y + set_hdr_s + set_row_s * SPOP_RENDER_ROW_IDX + set_row_h + 2;
        i32 sw = i32_min(i32_max(dd_w, ui_sc(z, POP_THEME_W_DP, SPOP_THEME_MIN_W)),
                         i32_max(SPOP_THEME_MIN_W, c_w - SPOP_EDGE_PAD));
        i32 sh = OS_FONT_RENDER_COUNT * th_row_h + pop_pad_s * 2;
        return rect_clamp_in(rect_make(dd_x + dd_w - sw, ry, sw, sh), bounds, SPOP_CLAMP_MARGIN);
    }

    return empty;
}

static void draw_settings_font_submenu(ChanUi *ui, ChromeAnchors *ca, Rect sub_r, UiFrame *puf,
                                       b32 pop_allow_click, b32 in_sub, b32 *out_sub_handled) {
    AppState *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 pad = ui_sc(z, POP_BOARD_PAD_DP, POP_SEARCH_GAP_MIN);
    i32 sbox_h = ui_sc(z, POP_SEARCH_H_DP, POP_SEARCH_MIN_H);
    i32 list_gap = ui_sc(z, POP_LIST_GAP_DP, POP_SEARCH_GAP_MIN);
    i32 sb_w = ui_sc(z, POP_SB_W_DP, POP_SB_MIN_W);
    i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
    i32 text_pad = ui_sc(z, POP_ROW_PAD_DP, POP_ROW_PAD_MIN);

    Rect inner = rect_pad(sub_r, pad);
    Rect sbox_r = rect_cut_top(&inner, sbox_h);
    if (ui_textbox(puf, sbox_r, &app->font_search_box, STR("Search fonts…"),
                   app->focus == FOCUS_FONT_SEARCH)) {
        ca->textbox_clicked = 1;
        app->focus = FOCUS_FONT_SEARCH;
        *ui->f.needs_redraw = 1;
    }

    (void)rect_cut_top(&inner, list_gap);
    Rect list_sb = rect_cut_right(&inner, sb_w);
    (void)rect_cut_right(&inner, 2);
    Rect list_r = rect_make(inner.x, inner.y, i32_max(POP_LIST_MIN_SZ, inner.w),
                            i32_max(POP_LIST_MIN_SZ, inner.h));
    list_sb = rect_make(list_r.x + list_r.w + 2, list_r.y, sb_w, list_r.h);

    Str q = str_trim(textbox_str(&app->font_search_box));
    i32 max_tier = q.len > 0 ? 2 : 0;
    isize match_cnt = 0;
    for (isize i = 0; i < app->font_family_count; ++i) {
        if (font_filter_tier(app->font_families[i].name, q) >= 0) match_cnt++;
    }
    f32 tot_h = (f32)(match_cnt * row_h);
    f32 max_s = f32_max(0.0f, tot_h - (f32)list_r.h);
    if (rect_contains(list_r, inp->mouse_x, inp->mouse_y) && f32_abs(inp->scroll_y) > POP_EPS_TINY) {
        app->font_pop_scroll.target_y = f32_clamp(0.0f, app->font_pop_scroll.target_y + inp->scroll_y * POP_WHEEL_STEP_DP * z, max_s);
        *ui->f.needs_redraw = 1;
    }
    if (smooth_scroll_step(&app->font_pop_scroll, max_s, ui->f.dt, app->scroll_smooth)) {
        *ui->f.needs_redraw = 1;
    }

    b32 any_row_hot = rect_contains(list_r, inp->mouse_x, inp->mouse_y);
    const char *orig_name = (app->preview_kind == PREVIEW_FONT && app->preview_orig_font[0])
                                ? app->preview_orig_font : app->font_family;
    const char *hovered_name = 0;
    const char *clicked_name = 0;

    canvas_push_clip(c, list_r);
    if (match_cnt == 0) {
        draw_text(c, OS_FONT_REGULAR, f12, list_r.x + text_pad,
                  list_r.y + (row_h - fm12.line_height) / 2, STR("No matching fonts"), th->muted_text);
    }
    i32 draw_i = 0;
    for (i32 tier = 0; tier <= max_tier; ++tier) {
        for (isize i = 0; i < app->font_family_count; ++i) {
            const char *fname = app->font_families[i].name;
            if (font_filter_tier(fname, q) != tier) continue;
            i32 ry = list_r.y + draw_i * row_h - (i32)app->font_pop_scroll.cur_y;
            b32 is_top = (draw_i == 0);
            draw_i++;
            if (ry + row_h < list_r.y || ry > list_r.y + list_r.h) continue;
            Rect rr = rect_make(list_r.x, ry, list_r.w, row_h);
            b32 hot = any_row_hot && rect_contains(rr, inp->mouse_x, inp->mouse_y);
            b32 is_sel = str_eq_nocase(str_from_cstr(fname), str_from_cstr(orig_name));
            if (hot) {
                hovered_name = fname;
                *ui->f.cursor = OS_CURSOR_HAND;
                draw_rect_fill(c, rr, th->reply_hl_bg);
                if (pop_allow_click && inp->btn_pressed[OS_MBTN_LEFT]) {
                    clicked_name = fname;
                }
            } else if (is_sel) {
                draw_rect_fill(c, rr, th->accent_bg);
            } else if (q.len > 0 && is_top && !any_row_hot) {
                draw_rect_fill(c, rr, th->reply_hl_bg);
            }
            Color fg = (is_sel && !hot) ? th->accent_fg : th->text;
            draw_text(c, is_sel ? OS_FONT_BOLD : OS_FONT_REGULAR, f12,
                      rr.x + text_pad, rr.y + (row_h - fm12.line_height) / 2,
                      str_from_cstr(fname), fg);
        }
    }
    canvas_pop_clip(c);
    ui_scrollbar(puf, list_sb, tot_h, (f32)list_r.h, &app->font_pop_scroll);

    if (clicked_name) {
        app_set_font_family(app, clicked_name);
        app->preview_kind = PREVIEW_NONE;
        app->settings_sub_open = SETTINGS_SUB_NONE;
        if (app->focus == FOCUS_FONT_SEARCH) app->focus = FOCUS_NONE;
        if (out_sub_handled) *out_sub_handled = 1;
        *ui->f.needs_redraw = 1;
    } else if (app->preview_kind == PREVIEW_FONT) {
        const char *want = hovered_name ? hovered_name : (in_sub ? app->font_family : app->preview_orig_font);
        if (want && want[0] && !cstr_eq(want, app->font_family)) {
            app_apply_font_family_live(app, want);
            *ui->f.needs_redraw = 1;
        }
    }
}

static void draw_settings_popover(ChanUi *ui, BrowserTab *tab, const HistoryEntry *cur_entry,
                                  ChromeAnchors *ca, Rect pop_rect, UiFrame *puf,
                                  b32 pop_allow_click, b32 *out_sub_handled) {
    AppState *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f13 = ui_font_px(z, app->tw.font_ui_md);
    i32 f14 = ui_font_px(z, app->tw.font_ui_lg);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);

    i32 set_pad_x  = ui_sc(z, POP_SET_PAD_X_DP, POP_SET_PAD_X_MIN);
    i32 set_pad_y  = ui_sc(z, POP_SET_PAD_Y_DP, POP_SET_PAD_Y_MIN);
    i32 set_hdr_s  = ui_sc(z, POP_SET_HDR_DP, POP_SET_HDR_MIN);
    i32 set_chk_h  = ui_sc(z, POP_SET_CHK_H_DP, POP_SET_CHK_MIN_H);
    i32 set_chk1_s = ui_sc(z, POP_SET_CHK1_DP, POP_SET_CHK1_MIN);
    i32 set_chk2_s = ui_sc(z, POP_SET_CHK2_DP, POP_SET_CHK2_MIN);
    i32 set_spd_s  = ui_sc(z, POP_SET_SPD_DP, POP_SET_SPD_MIN);
    i32 set_sld_h  = ui_sc(z, POP_SET_SPD_DP, POP_SET_SPD_MIN);
    i32 set_sld_s  = ui_sc(z, POP_SET_SLD_DP, POP_SET_SLD_MIN);
    i32 set_btn_h  = ui_sc(z, POP_SET_BTN_H_DP, POP_SET_BTN_MIN_H);
    i32 set_btn_s  = ui_sc(z, POP_SET_BTN_S_DP, POP_SET_BTN_MIN_S);
    i32 set_div_s  = ui_sc(z, POP_SET_DIV_DP, POP_SET_DIV_MIN);
    i32 set_row_h  = ui_sc(z, SPOP_ROW_H_DP, SPOP_ROW_MIN_H);
    i32 set_row_s  = ui_sc(z, SPOP_ROW_STEP_DP, SPOP_ROW_MIN_H);
    i32 dd_w       = ui_sc(z, SPOP_DD_W_DP, SPOP_DD_MIN_W);
    i32 gap_s      = ui_sc(z, SPOP_GAP_DP, SPOP_GAP_MIN);
    i32 pop_pad_s  = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);

    Rect bounds = rect_make(0, 0, c->w, c->h);
    Rect sub_r = settings_popover_sub_rect(app, tab, pop_rect, bounds, z, c->w);
    b32 sub_open = (app->settings_sub_open != SETTINGS_SUB_NONE && sub_r.w > 0);
    b32 in_sub = sub_open && rect_contains(sub_r, inp->mouse_x, inp->mouse_y);

    UiFrame base_puf = *puf;
    if (in_sub) base_puf.allow_input = 0;

    canvas_push_clip(c, rect_pad(pop_rect, 1));
    Rect body = rect_pad_xy(pop_rect, set_pad_x, set_pad_y);
    i32 lbl_dy = (set_row_h - fm12.line_height) / 2;

    /* ---- Appearance ---- */
    Rect app_hdr_r = rect_cut_top(&body, set_hdr_s);
    draw_text(c, OS_FONT_BOLD, f14, app_hdr_r.x, app_hdr_r.y, STR("Appearance"), th->subject);

    Rect th_row = rect_get_top(rect_cut_top(&body, set_row_s), set_row_h);
    Rect th_dd = rect_cut_right(&th_row, dd_w);
    draw_text(c, OS_FONT_REGULAR, f12, th_row.x, th_row.y + lbl_dy, STR("Theme:"), th->muted_text);
    Str th_lbl = str_from_cstr(th->label);
    b32 sub_toggled = 0;
    if (ui_button(&base_puf, th_dd, th_lbl, f12, 1,
                  app->settings_sub_open == SETTINGS_SUB_THEME, 0, 0).clicked) {
        if (app->settings_sub_open == SETTINGS_SUB_THEME) {
            settings_revert_preview(app, tab, &ui->th);
            app->settings_sub_open = SETTINGS_SUB_NONE;
        } else {
            settings_revert_preview(app, tab, &ui->th);
            app->preview_kind = PREVIEW_THEME;
            app->preview_orig_theme = app->theme_id;
            app->settings_sub_open = SETTINGS_SUB_THEME;
            if (app->focus == FOCUS_FONT_SEARCH) app->focus = FOCUS_NONE;
        }
        sub_toggled = 1;
        if (out_sub_handled) *out_sub_handled = 1;
        *ui->f.needs_redraw = 1;
    }

    Rect fn_row = rect_get_top(rect_cut_top(&body, set_row_s), set_row_h);
    Rect fn_dd = rect_cut_right(&fn_row, dd_w);
    draw_text(c, OS_FONT_REGULAR, f12, fn_row.x, fn_row.y + lbl_dy, STR("Font:"), th->muted_text);
    Str font_lbl = str_from_cstr(app->font_family[0] ? app->font_family : CHAN_DEFAULT_FONT_FAMILY);
    if (ui_button(&base_puf, fn_dd, font_lbl, f12, 1,
                  app->settings_sub_open == SETTINGS_SUB_FONT, 0, 0).clicked) {
        if (app->settings_sub_open == SETTINGS_SUB_FONT) {
            settings_revert_preview(app, tab, &ui->th);
            app->settings_sub_open = SETTINGS_SUB_NONE;
            if (app->focus == FOCUS_FONT_SEARCH) app->focus = FOCUS_NONE;
        } else {
            settings_revert_preview(app, tab, &ui->th);
            app_ensure_font_families(app);
            cstr_copy_cstr(app->preview_orig_font, (isize)sizeof(app->preview_orig_font), app->font_family);
            app->preview_kind = PREVIEW_FONT;
            textbox_clear(&app->font_search_box);
            mem_zero(&app->font_pop_scroll, sizeof(app->font_pop_scroll));
            app->settings_sub_open = SETTINGS_SUB_FONT;
            app->focus = FOCUS_FONT_SEARCH;
            ca->textbox_clicked = 1;
        }
        sub_toggled = 1;
        if (out_sub_handled) *out_sub_handled = 1;
        *ui->f.needs_redraw = 1;
    }

    i32 zbtn_w = ui_sc(z, SPOP_ZOOM_BTN_DP, SPOP_ZOOM_BTN_MIN);
    i32 zrst_w = ui_sc(z, SPOP_ZOOM_RST_DP, SPOP_ZOOM_RST_MIN);

    Rect fsz_row = rect_get_top(rect_cut_top(&body, set_row_s), set_row_h);
    Rect fsz_plus = rect_cut_right(&fsz_row, zbtn_w);
    (void)rect_cut_right(&fsz_row, gap_s);
    Rect fsz_mid = rect_cut_right(&fsz_row, zrst_w);
    (void)rect_cut_right(&fsz_row, gap_s);
    Rect fsz_minus = rect_cut_right(&fsz_row, zbtn_w);
    draw_text(c, OS_FONT_REGULAR, f12, fsz_row.x, fsz_row.y + lbl_dy, STR("Font size:"), th->muted_text);
    i32 cur_fsz = app->font_size > 0 ? app->font_size : CHAN_DEFAULT_FONT_SIZE;
    if (ui_button(&base_puf, fsz_minus, STR("-"), f12,
                  cur_fsz > CHAN_FONT_SIZE_MIN, 0, 0, 0).clicked) {
        app_set_font_size(app, cur_fsz - 1);
        *ui->f.needs_redraw = 1;
    }
    Str fsz_str = str_fmt(&app->frame, "%dpx", cur_fsz);
    if (ui_button(&base_puf, fsz_mid, fsz_str, f12, 1, 0, 0, 0).clicked) {
        app_set_font_size(app, CHAN_DEFAULT_FONT_SIZE);
        *ui->f.needs_redraw = 1;
    }
    if (ui_button(&base_puf, fsz_plus, STR("+"), f12,
                  cur_fsz < CHAN_FONT_SIZE_MAX, 0, 0, 0).clicked) {
        app_set_font_size(app, cur_fsz + 1);
        *ui->f.needs_redraw = 1;
    }

    Rect fr_row = rect_get_top(rect_cut_top(&body, set_row_s), set_row_h);
    Rect fr_dd = rect_cut_right(&fr_row, dd_w);
    draw_text(c, OS_FONT_REGULAR, f12, fr_row.x, fr_row.y + lbl_dy, STR("Rendering:"), th->muted_text);
    Str fr_lbl = settings_font_render_btn_label(&app->frame, app->font_render_mode);
    if (ui_button(&base_puf, fr_dd, fr_lbl, f12, 1,
                  app->settings_sub_open == SETTINGS_SUB_FONT_RENDER, 0, 0).clicked) {
        if (app->settings_sub_open == SETTINGS_SUB_FONT_RENDER) {
            settings_revert_preview(app, tab, &ui->th);
            app->settings_sub_open = SETTINGS_SUB_NONE;
        } else {
            settings_revert_preview(app, tab, &ui->th);
            app->preview_kind = PREVIEW_FONT_RENDER;
            app->preview_orig_font_render = app->font_render_mode;
            app->settings_sub_open = SETTINGS_SUB_FONT_RENDER;
            if (app->focus == FOCUS_FONT_SEARCH) app->focus = FOCUS_NONE;
        }
        sub_toggled = 1;
        if (out_sub_handled) *out_sub_handled = 1;
        *ui->f.needs_redraw = 1;
    }

    Rect zm_row = rect_get_top(rect_cut_top(&body, set_row_s), set_row_h);
    Rect zm_plus = rect_cut_right(&zm_row, zbtn_w);
    (void)rect_cut_right(&zm_row, gap_s);
    Rect zm_mid = rect_cut_right(&zm_row, zrst_w);
    (void)rect_cut_right(&zm_row, gap_s);
    Rect zm_minus = rect_cut_right(&zm_row, zbtn_w);
    draw_text(c, OS_FONT_REGULAR, f12, zm_row.x, zm_row.y + lbl_dy, STR("Zoom:"), th->muted_text);
    i32 zoom_pct = (i32)(app->zoom * (f32)SPOP_PCT_ROUND + SPOP_HALF_PCT);
    if (ui_button(&base_puf, zm_minus, STR("-"), f12, 1, 0, 0, 0).clicked) {
        app_set_zoom(app, app->zoom - app->tw.zoom_step);
        *ui->f.needs_redraw = 1;
    }
    Str z_str = str_fmt(&app->frame, "%d%%", zoom_pct);
    if (ui_button(&base_puf, zm_mid, z_str, f12, 1, 0, 0, 0).clicked) {
        app_set_zoom(app, 1.0f);
        *ui->f.needs_redraw = 1;
    }
    if (ui_button(&base_puf, zm_plus, STR("+"), f12, 1, 0, 0, 0).clicked) {
        app_set_zoom(app, app->zoom + app->tw.zoom_step);
        *ui->f.needs_redraw = 1;
    }

    /* ---- Boards & Display ---- */
    draw_rect_fill(c, rect_get_top(rect_cut_top(&body, set_div_s), 1), th->bar_border);
    Rect bd_hdr_r = rect_cut_top(&body, set_hdr_s);
    draw_text(c, OS_FONT_BOLD, f14, bd_hdr_r.x, bd_hdr_r.y, STR("Boards & Display"), th->subject);

    if (ui_checkbox(&base_puf, rect_get_top(rect_cut_top(&body, set_chk1_s), set_chk_h), STR("SFW boards only"), f13, app->sfw_only)) {
        app->sfw_only = !app->sfw_only;
        app->config_save_state = CFG_SAVE_IMMEDIATE;
        *ui->f.needs_redraw = 1;
    }

    if (ui_checkbox(&base_puf, rect_get_top(rect_cut_top(&body, set_chk1_s), set_chk_h), STR("Show video type"), f13, app->show_video_type)) {
        app->show_video_type = !app->show_video_type;
        app->config_save_state = CFG_SAVE_IMMEDIATE;
        *ui->f.needs_redraw = 1;
    }

    if (ui_checkbox(&base_puf, rect_get_top(rect_cut_top(&body, set_chk2_s), set_chk_h), STR("Classic board view"), f13,
                    app->board_view_mode == BOARD_DISP_CLASSIC)) {
        app->board_view_mode = (app->board_view_mode == BOARD_DISP_CLASSIC) ? BOARD_DISP_CATALOG : BOARD_DISP_CLASSIC;
        if (tab && cur_entry && cur_entry->kind == VIEW_CATALOG) {
            tab->scroll.cur_y = 0.0f;
            tab->scroll.target_y = 0.0f;
            tab->layout_gen++;
        }
        app->config_save_state = CFG_SAVE_IMMEDIATE;
        *ui->f.needs_redraw = 1;
    }

    Rect tb_lbl_r = rect_cut_top(&body, set_spd_s);
    draw_text(c, OS_FONT_REGULAR, f12, tb_lbl_r.x, tb_lbl_r.y, STR("Top bar boards:"), th->muted_text);
    if (ui_textbox(&base_puf, rect_get_top(rect_cut_top(&body, set_btn_s), set_btn_h), &app->quick_boards_box,
                   STR("g v vg a tv…"), app->focus == FOCUS_QUICK_BOARDS)) {
        ca->textbox_clicked = 1;
        settings_revert_preview(app, tab, &ui->th);
        app->focus = FOCUS_QUICK_BOARDS;
        app->settings_sub_open = SETTINGS_SUB_NONE;
        *ui->f.needs_redraw = 1;
    }

    if (app->hidden_thread_count > 0) {
        Str unhid_lbl = str_fmt(&app->frame, "Unhide all threads (%d)", app->hidden_thread_count);
        if (ui_button(&base_puf, rect_get_top(rect_cut_top(&body, set_btn_s), set_btn_h), unhid_lbl, f12, 1, 0, 0, 0).clicked) {
            app_unhide_all_threads(app, 0);
            *ui->f.needs_redraw = 1;
        }
    }

    /* ---- Scrolling ---- */
    draw_rect_fill(c, rect_get_top(rect_cut_top(&body, set_div_s), 1), th->bar_border);
    Rect sc_hdr_r = rect_cut_top(&body, set_hdr_s);
    draw_text(c, OS_FONT_BOLD, f14, sc_hdr_r.x, sc_hdr_r.y, STR("Scrolling"), th->subject);

    if (ui_checkbox(&base_puf, rect_get_top(rect_cut_top(&body, set_chk1_s), set_chk_h), STR("Smooth scrolling"), f13, app->scroll_smooth)) {
        app->scroll_smooth = !app->scroll_smooth;
        app->config_save_state = CFG_SAVE_IMMEDIATE;
        *ui->f.needs_redraw = 1;
    }

    if (ui_checkbox(&base_puf, rect_get_top(rect_cut_top(&body, set_chk2_s), set_chk_h), STR("Override OS scroll speed"), f13, app->scroll_override)) {
        app->scroll_override = !app->scroll_override;
        app->config_save_state = CFG_SAVE_IMMEDIATE;
        *ui->f.needs_redraw = 1;
    }

    Rect spd_r = rect_cut_top(&body, set_spd_s);
    Str vstr = app->scroll_override
                   ? str_fmt(&app->frame, "%.2fx (Custom)", (f64)app->scroll_speed)
                   : str_fmt(&app->frame, "%.2fx (OS)", (f64)app->os_scroll_mult);
    draw_text(c, OS_FONT_REGULAR, f12, spd_r.x, spd_r.y, STR("Speed:"), th->muted_text);
    draw_text(c, OS_FONT_BOLD, f12, spd_r.x + spd_r.w - os_text_width(OS_FONT_BOLD, f12, vstr), spd_r.y, vstr, th->text);

    f32 cur_spd = app->scroll_override ? app->scroll_speed : app->os_scroll_mult;
    f32 new_spd = cur_spd;
    if (ui_slider(&base_puf, rect_get_top(rect_cut_top(&body, set_sld_s), set_sld_h), cur_spd,
                  app->tw.scroll_speed_min, app->tw.scroll_speed_max,
                  &app->dragging_scroll_slider, &new_spd)) {
        f32 snapped = f32_floor(new_spd * POP_SPD_SNAP + SPOP_HALF_PCT) / POP_SPD_SNAP;
        if (f32_abs(snapped - app->scroll_speed) > POP_EPS_TINY || !app->scroll_override) {
            app->scroll_speed = snapped;
            app->scroll_override = 1;
            app->config_save_state = CFG_SAVE_IMMEDIATE;
            *ui->f.needs_redraw = 1;
        }
    }

    if (ui_button(&base_puf, rect_get_top(rect_cut_top(&body, set_btn_s), set_btn_h), STR("Use OS Default"), f12, 1, 0, 0, 0).clicked) {
        app->scroll_override = 0;
        app->scroll_speed = 1.0f;
        app->config_save_state = CFG_SAVE_IMMEDIATE;
        *ui->f.needs_redraw = 1;
    }

    canvas_pop_clip(c);

    /* ---- Floating sub-menu for Theme / Font / Sort dropdowns ---- */
    if (!sub_open) return;
    if (pop_allow_click && !in_sub && !sub_toggled &&
        (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        settings_revert_preview(app, tab, &ui->th);
        app->settings_sub_open = SETTINGS_SUB_NONE;
        if (app->focus == FOCUS_FONT_SEARCH) app->focus = FOCUS_NONE;
        *ui->f.needs_redraw = 1;
        return;
    }

    if (in_sub && app->settings_sub_open == SETTINGS_SUB_FONT) {
        ca->textbox_clicked = 1;
    }

    i32 sh_off = ui_sc(z, POP_SHADOW_DP, POP_PAD_MIN);
    draw_rect_fill(c, rect_make(sub_r.x + sh_off, sub_r.y + sh_off, sub_r.w, sub_r.h),
                   rgba(0, 0, 0, SPOP_SHADOW_ALPHA));
    draw_rect_fill(c, sub_r, th->bar_bg);
    draw_rect_outline(c, sub_r, th->bar_border, 1);

    if (app->settings_sub_open == SETTINGS_SUB_FONT) {
        draw_settings_font_submenu(ui, ca, sub_r, puf, pop_allow_click, in_sub, out_sub_handled);
    } else if (app->settings_sub_open == SETTINGS_SUB_THEME) {
        i32 th_row_h = ui_sc(z, POP_TH_ROW_DP, SPOP_TH_ROW_MIN);
        const char *labels[THEME_COUNT];
        for (i32 i = 0; i < THEME_COUNT; ++i) labels[i] = kThemes[i].label;
        i32 orig_idx = (i32)(app->preview_kind == PREVIEW_THEME ? app->preview_orig_theme : app->theme_id);
        UiMenuResult mr = ui_menu_list(puf, sub_r, pop_pad_s, th_row_h, f13, labels, THEME_COUNT,
                                       orig_idx, pop_allow_click);
        if (app->preview_kind == PREVIEW_THEME) {
            ThemeId want = (mr.hovered_idx >= 0) ? kThemes[mr.hovered_idx].id
                                                 : (in_sub ? app->theme_id : app->preview_orig_theme);
            if (want != app->theme_id) {
                app->theme_id = want;
                ui->th = app_theme(app);
                *ui->f.needs_redraw = 1;
            }
        }
        if (mr.clicked_idx >= 0) {
            app->theme_id = kThemes[mr.clicked_idx].id;
            app->config_save_state = CFG_SAVE_IMMEDIATE;
            app->preview_kind = PREVIEW_NONE;
            app->settings_sub_open = SETTINGS_SUB_NONE;
            if (out_sub_handled) *out_sub_handled = 1;
            *ui->f.needs_redraw = 1;
        }
    } else if (app->settings_sub_open == SETTINGS_SUB_FONT_RENDER) {
        i32 th_row_h = ui_sc(z, POP_TH_ROW_DP, SPOP_TH_ROW_MIN);
        i32 orig_idx = (i32)(app->preview_kind == PREVIEW_FONT_RENDER
                             ? app->preview_orig_font_render
                             : app->font_render_mode);
        UiMenuResult mr = ui_menu_list(puf, sub_r, pop_pad_s, th_row_h, f12,
                                       kFontRenderLabels, OS_FONT_RENDER_COUNT,
                                       orig_idx, pop_allow_click);
        if (app->preview_kind == PREVIEW_FONT_RENDER) {
            OS_FontRenderMode want = (mr.hovered_idx >= 0)
                ? (OS_FontRenderMode)mr.hovered_idx
                : (in_sub ? app->font_render_mode : app->preview_orig_font_render);
            if (want != app->font_render_mode) {
                app_apply_font_render_live(app, want);
                *ui->f.needs_redraw = 1;
            }
        }
        if (mr.clicked_idx >= 0) {
            app_set_font_render_mode(app, (OS_FontRenderMode)mr.clicked_idx);
            app->preview_kind = PREVIEW_NONE;
            app->settings_sub_open = SETTINGS_SUB_NONE;
            if (out_sub_handled) *out_sub_handled = 1;
            *ui->f.needs_redraw = 1;
        }
    }
}
