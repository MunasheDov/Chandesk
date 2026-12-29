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
    SPOP_TH_ROW_MIN     = 15,
    SPOP_SORT_ROW_MIN   = 15,
    SPOP_CLAMP_MARGIN   = 6,
    SPOP_SHADOW_ALPHA   = 55,
    SPOP_EDGE_PAD       = 12,
};

static const f32 SPOP_ROW_H_DP      = 22.0f;
static const f32 SPOP_ROW_STEP_DP   = 26.0f;
static const f32 SPOP_DD_W_DP       = 136.0f;
static const f32 SPOP_ZOOM_BTN_DP   = 26.0f;
static const f32 SPOP_ZOOM_RST_DP   = 54.0f;
static const f32 SPOP_GAP_DP        = 4.0f;
static const f32 SPOP_HALF_PCT      = 0.5f;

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
    /* Appearance: header + theme row + zoom row */
    h += set_hdr_s + set_row_s + set_row_s;
    /* Divider + Boards & Display */
    h += set_div_s + set_hdr_s + set_chk1_s + set_chk2_s + set_spd_s + set_btn_s;
    if (tab != 0) h += set_row_s;
    /* Divider + Thread */
    h += set_div_s + set_hdr_s + set_btn_s;
    if (app->hidden_thread_count > 0) h += set_btn_s;
    /* Divider + Scrolling */
    h += set_div_s + set_hdr_s + set_chk1_s + set_chk2_s + set_spd_s + set_sld_s + set_btn_s;
    h += set_pad_y;
    return h;
}

static Rect settings_popover_sub_rect(const AppState *app, const BrowserTab *tab,
                                      Rect pop_rect, Rect bounds, f32 z, i32 c_w) {
    Rect empty = {0};
    if (app->settings_sub_open == SETTINGS_SUB_NONE) return empty;
    if (app->settings_sub_open == SETTINGS_SUB_SORT && !tab) return empty;

    i32 set_pad_x  = ui_sc(z, POP_SET_PAD_X_DP, POP_SET_PAD_X_MIN);
    i32 set_pad_y  = ui_sc(z, POP_SET_PAD_Y_DP, POP_SET_PAD_Y_MIN);
    i32 set_hdr_s  = ui_sc(z, POP_SET_HDR_DP, POP_SET_HDR_MIN);
    i32 set_chk1_s = ui_sc(z, POP_SET_CHK1_DP, POP_SET_CHK1_MIN);
    i32 set_chk2_s = ui_sc(z, POP_SET_CHK2_DP, POP_SET_CHK2_MIN);
    i32 set_spd_s  = ui_sc(z, POP_SET_SPD_DP, POP_SET_SPD_MIN);
    i32 set_btn_s  = ui_sc(z, POP_SET_BTN_S_DP, POP_SET_BTN_MIN_S);
    i32 set_div_s  = ui_sc(z, POP_SET_DIV_DP, POP_SET_DIV_MIN);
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

    i32 sort_row_h = ui_sc(z, POP_SORT_ROW_DP, SPOP_SORT_ROW_MIN);
    i32 sy = pop_rect.y + set_pad_y + set_hdr_s + set_row_s + set_row_s +
             set_div_s + set_hdr_s + set_chk1_s + set_chk2_s + set_spd_s + set_btn_s +
             set_row_h + 2;
    i32 sw = i32_min(i32_max(dd_w, ui_sc(z, POP_SORT_W_DP, SPOP_SORT_MIN_W)),
                     i32_max(SPOP_SORT_MIN_W, c_w - SPOP_EDGE_PAD));
    i32 sh = SORT_COUNT * sort_row_h + pop_pad_s * 2;
    return rect_clamp_in(rect_make(dd_x + dd_w - sw, sy, sw, sh), bounds, SPOP_CLAMP_MARGIN);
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

    canvas_push_clip(c, rect_make(pop_rect.x + 1, pop_rect.y + 1,
                                  i32_max(0, pop_rect.w - 2), i32_max(0, pop_rect.h - 2)));
    i32 px = pop_rect.x + set_pad_x;
    i32 py = pop_rect.y + set_pad_y;
    i32 pw = pop_rect.w - set_pad_x * 2;
    i32 dd_x = px + pw - dd_w;
    i32 lbl_dy = (set_row_h - fm12.line_height) / 2;

    /* ---- Appearance ---- */
    draw_text(c, OS_FONT_BOLD, f14, px, py, STR("Appearance"), th->subject);
    py += set_hdr_s;

    draw_text(c, OS_FONT_REGULAR, f12, px, py + lbl_dy, STR("Theme:"), th->muted_text);
    Str th_lbl = str_from_cstr(th->label);
    b32 sub_toggled = 0;
    if (ui_button(&base_puf, rect_make(dd_x, py, dd_w, set_row_h), th_lbl, f12, 1,
                  app->settings_sub_open == SETTINGS_SUB_THEME, 0, 0).clicked) {
        if (app->settings_sub_open == SETTINGS_SUB_THEME) {
            if (app->preview_kind == PREVIEW_THEME) {
                app->theme_id = app->preview_orig_theme;
                app->preview_kind = PREVIEW_NONE;
                ui->th = app_theme(app);
            }
            app->settings_sub_open = SETTINGS_SUB_NONE;
        } else {
            if (app->preview_kind == PREVIEW_SORT && tab) {
                tab->sort_mode = app->preview_orig_sort;
            }
            app->preview_kind = PREVIEW_THEME;
            app->preview_orig_theme = app->theme_id;
            app->settings_sub_open = SETTINGS_SUB_THEME;
        }
        sub_toggled = 1;
        if (out_sub_handled) *out_sub_handled = 1;
        *ui->f.needs_redraw = 1;
    }
    py += set_row_s;

    draw_text(c, OS_FONT_REGULAR, f12, px, py + lbl_dy, STR("Zoom:"), th->muted_text);
    i32 zbtn_w = ui_sc(z, SPOP_ZOOM_BTN_DP, SPOP_ZOOM_BTN_MIN);
    i32 zrst_w = ui_sc(z, SPOP_ZOOM_RST_DP, SPOP_ZOOM_RST_MIN);
    i32 ztot_w = zbtn_w * 2 + zrst_w + gap_s * 2;
    i32 zx = px + pw - ztot_w;
    i32 zoom_pct = (i32)(app->zoom * (f32)SPOP_PCT_ROUND + SPOP_HALF_PCT);
    if (ui_button(&base_puf, rect_make(zx, py, zbtn_w, set_row_h), STR("-"), f12, 1, 0, 0, 0).clicked) {
        app_set_zoom(app, app->zoom - app->tw.zoom_step);
        *ui->f.needs_redraw = 1;
    }
    zx += zbtn_w + gap_s;
    Str z_str = str_fmt(&app->frame, "%d%%", zoom_pct);
    if (ui_button(&base_puf, rect_make(zx, py, zrst_w, set_row_h), z_str, f12, 1, 0, 0, 0).clicked) {
        app_set_zoom(app, 1.0f);
        *ui->f.needs_redraw = 1;
    }
    zx += zrst_w + gap_s;
    if (ui_button(&base_puf, rect_make(zx, py, zbtn_w, set_row_h), STR("+"), f12, 1, 0, 0, 0).clicked) {
        app_set_zoom(app, app->zoom + app->tw.zoom_step);
        *ui->f.needs_redraw = 1;
    }
    py += set_row_s;

    /* ---- Boards & Display ---- */
    draw_rect_fill(c, rect_make(px, py, pw, 1), th->bar_border);
    py += set_div_s;
    draw_text(c, OS_FONT_BOLD, f14, px, py, STR("Boards & Display"), th->subject);
    py += set_hdr_s;

    if (ui_checkbox(&base_puf, rect_make(px, py, pw, set_chk_h), STR("SFW boards only"), f13, app->sfw_only)) {
        app->sfw_only = !app->sfw_only;
        app->config_save_state = CFG_SAVE_IMMEDIATE;
        *ui->f.needs_redraw = 1;
    }
    py += set_chk1_s;

    if (ui_checkbox(&base_puf, rect_make(px, py, pw, set_chk_h), STR("Show video type"), f13, app->show_video_type)) {
        app->show_video_type = !app->show_video_type;
        app->config_save_state = CFG_SAVE_IMMEDIATE;
        *ui->f.needs_redraw = 1;
    }
    py += set_chk2_s;

    draw_text(c, OS_FONT_REGULAR, f12, px, py, STR("Top bar boards:"), th->muted_text);
    py += set_spd_s;
    if (ui_textbox(&base_puf, rect_make(px, py, pw, set_btn_h), &app->quick_boards_box,
                   STR("g v vg a tv…"), app->focus == FOCUS_QUICK_BOARDS)) {
        ca->textbox_clicked = 1;
        app->focus = FOCUS_QUICK_BOARDS;
        app->settings_sub_open = SETTINGS_SUB_NONE;
        *ui->f.needs_redraw = 1;
    }
    py += set_btn_s;

    if (tab != 0) {
        draw_text(c, OS_FONT_REGULAR, f12, px, py + lbl_dy, STR("Catalog sort:"), th->muted_text);
        Str sort_lbl = str_from_cstr(kSortLabels[i32_clamp(0, (i32)tab->sort_mode, SORT_COUNT - 1)]);
        if (ui_button(&base_puf, rect_make(dd_x, py, dd_w, set_row_h), sort_lbl, f12, 1,
                      app->settings_sub_open == SETTINGS_SUB_SORT, 0, 0).clicked) {
            if (app->settings_sub_open == SETTINGS_SUB_SORT) {
                if (app->preview_kind == PREVIEW_SORT) {
                    tab->sort_mode = app->preview_orig_sort;
                    app->preview_kind = PREVIEW_NONE;
                }
                app->settings_sub_open = SETTINGS_SUB_NONE;
            } else {
                if (app->preview_kind == PREVIEW_THEME) {
                    app->theme_id = app->preview_orig_theme;
                    ui->th = app_theme(app);
                }
                app->preview_kind = PREVIEW_SORT;
                app->preview_orig_sort = tab->sort_mode;
                app->settings_sub_open = SETTINGS_SUB_SORT;
            }
            sub_toggled = 1;
            if (out_sub_handled) *out_sub_handled = 1;
            *ui->f.needs_redraw = 1;
        }
        py += set_row_s;
    }

    /* ---- Thread ---- */
    draw_rect_fill(c, rect_make(px, py, pw, 1), th->bar_border);
    py += set_div_s;
    draw_text(c, OS_FONT_BOLD, f14, px, py, STR("Thread"), th->subject);
    py += set_hdr_s;

    b32 in_thread = (tab && cur_entry && cur_entry->kind == VIEW_THREAD && tab->has_thread);
    i32 col_w = (pw - gap_s) / 2;
    if (ui_button(&base_puf, rect_make(px, py, col_w, set_btn_h), STR("Expand Images"), f12, in_thread, 0, 0, 0).clicked) {
        tab_expand_all_images(app, tab);
        *ui->f.needs_redraw = 1;
    }
    if (ui_button(&base_puf, rect_make(px + col_w + gap_s, py, pw - col_w - gap_s, set_btn_h),
                  STR("Collapse All"), f12, in_thread, 0, 0, 0).clicked) {
        tab_collapse_all_media(app, tab);
        *ui->f.needs_redraw = 1;
    }
    py += set_btn_s;

    if (app->hidden_thread_count > 0) {
        Str unhid_lbl = str_fmt(&app->frame, "Unhide all threads (%d)", app->hidden_thread_count);
        if (ui_button(&base_puf, rect_make(px, py, pw, set_btn_h), unhid_lbl, f12, 1, 0, 0, 0).clicked) {
            app_unhide_all_threads(app, 0);
            *ui->f.needs_redraw = 1;
        }
        py += set_btn_s;
    }

    /* ---- Scrolling ---- */
    draw_rect_fill(c, rect_make(px, py, pw, 1), th->bar_border);
    py += set_div_s;
    draw_text(c, OS_FONT_BOLD, f14, px, py, STR("Scrolling"), th->subject);
    py += set_hdr_s;

    if (ui_checkbox(&base_puf, rect_make(px, py, pw, set_chk_h), STR("Smooth scrolling"), f13, app->scroll_smooth)) {
        app->scroll_smooth = !app->scroll_smooth;
        app->config_save_state = CFG_SAVE_IMMEDIATE;
        *ui->f.needs_redraw = 1;
    }
    py += set_chk1_s;

    if (ui_checkbox(&base_puf, rect_make(px, py, pw, set_chk_h), STR("Override OS scroll speed"), f13, app->scroll_override)) {
        app->scroll_override = !app->scroll_override;
        app->config_save_state = CFG_SAVE_IMMEDIATE;
        *ui->f.needs_redraw = 1;
    }
    py += set_chk2_s;

    Str vstr = app->scroll_override
                   ? str_fmt(&app->frame, "%.2fx (Custom)", (f64)app->scroll_speed)
                   : str_fmt(&app->frame, "%.2fx (OS)", (f64)app->os_scroll_mult);
    draw_text(c, OS_FONT_REGULAR, f12, px, py, STR("Speed:"), th->muted_text);
    draw_text(c, OS_FONT_BOLD, f12, px + pw - os_text_width(OS_FONT_BOLD, f12, vstr), py, vstr, th->text);
    py += set_spd_s;

    f32 cur_spd = app->scroll_override ? app->scroll_speed : app->os_scroll_mult;
    f32 new_spd = cur_spd;
    if (ui_slider(&base_puf, rect_make(px, py, pw, set_sld_h), cur_spd,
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
    py += set_sld_s;

    if (ui_button(&base_puf, rect_make(px, py, pw, set_btn_h), STR("Use OS Default"), f12, 1, 0, 0, 0).clicked) {
        app->scroll_override = 0;
        app->scroll_speed = 1.0f;
        app->config_save_state = CFG_SAVE_IMMEDIATE;
        *ui->f.needs_redraw = 1;
    }

    canvas_pop_clip(c);

    /* ---- Floating sub-menu for Theme / Sort dropdowns ---- */
    if (!sub_open) return;
    if (pop_allow_click && !in_sub && !sub_toggled &&
        (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        if (app->preview_kind == PREVIEW_THEME) {
            app->theme_id = app->preview_orig_theme;
            ui->th = app_theme(app);
        } else if (app->preview_kind == PREVIEW_SORT && tab) {
            tab->sort_mode = app->preview_orig_sort;
        }
        app->preview_kind = PREVIEW_NONE;
        app->settings_sub_open = SETTINGS_SUB_NONE;
        *ui->f.needs_redraw = 1;
        return;
    }

    i32 sh_off = ui_sc(z, POP_SHADOW_DP, POP_PAD_MIN);
    draw_rect_fill(c, rect_make(sub_r.x + sh_off, sub_r.y + sh_off, sub_r.w, sub_r.h),
                   rgba(0, 0, 0, SPOP_SHADOW_ALPHA));
    draw_rect_fill(c, sub_r, th->bar_bg);
    draw_rect_outline(c, sub_r, th->bar_border, 1);

    if (app->settings_sub_open == SETTINGS_SUB_THEME) {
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
    } else if (app->settings_sub_open == SETTINGS_SUB_SORT && tab) {
        i32 sort_row_h = ui_sc(z, POP_SORT_ROW_DP, SPOP_SORT_ROW_MIN);
        i32 orig_idx = (i32)(app->preview_kind == PREVIEW_SORT ? app->preview_orig_sort : tab->sort_mode);
        UiMenuResult mr = ui_menu_list(puf, sub_r, pop_pad_s, sort_row_h, f12, kSortLabels, SORT_COUNT,
                                       orig_idx, pop_allow_click);
        if (app->preview_kind == PREVIEW_SORT) {
            CatalogSort want = (mr.hovered_idx >= 0) ? (CatalogSort)mr.hovered_idx
                                                     : (in_sub ? tab->sort_mode : app->preview_orig_sort);
            if (want != tab->sort_mode) {
                tab->sort_mode = want;
                *ui->f.needs_redraw = 1;
            }
        }
        if (mr.clicked_idx >= 0) {
            tab->sort_mode = (CatalogSort)mr.clicked_idx;
            tab->scroll.cur_y = 0.0f;
            tab->scroll.target_y = 0.0f;
            app->preview_kind = PREVIEW_NONE;
            app->settings_sub_open = SETTINGS_SUB_NONE;
            app_mark_session_dirty(app, SPOP_HALF_PCT);
            if (out_sub_handled) *out_sub_handled = 1;
            *ui->f.needs_redraw = 1;
        }
    }
}
