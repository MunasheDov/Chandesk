#pragma once

/*
 * app/chan_chrome.h — Top Chrome Bar & Draggable Tab Strip (with Unread & Dead Indicators).
 * Included by app/chan_views.c so each file stays well under 1,000 LOC.
 */

void draw_top_bar(ChanUi *ui, BrowserTab *tab, const HistoryEntry *cur_entry, ChromeAnchors *ca) {
    AppState *app = ui->app;
    app_tick_background_tasks(app, ui->now_sec);
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 top_h = ca->top_h;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f13 = ui_font_px(z, app->tw.font_ui_md);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);

    draw_rect_fill(c, rect_make(0, 0, c->w, top_h), th->bar_bg);
    draw_rect_fill(c, rect_make(0, top_h - 1, c->w, 1), th->bar_border);

    UiFrame top_f = ui->f;
    top_f.allow_input = 1;

    i32 bx = ui_sc(z, VW_GAP_L_DP, VW_MIN_GAP_L);
    i32 by = ui_sc(z, VW_GAP_M_DP, VW_MIN_GAP_M);
    i32 bh = i32_max(VW_MIN_BTN_H, top_h - by * 2);
    i32 nav_w = ui_sc(z, VW_NAV_W_DP, VW_MIN_NAV_W);
    i32 gap_s = ui_sc(z, VW_GAP_S_DP, VW_MIN_GAP_S);
    i32 gap_m = ui_sc(z, VW_GAP_M_DP, VW_MIN_GAP_M);
    i32 gap_l = ui_sc(z, VW_GAP_L_DP, VW_MIN_GAP_L);

    if (ui_button(&top_f, rect_make(bx, by, nav_w, bh), STR("<"), f13, tab_can_back(tab), 0, 0, 0).clicked)
        app_go_back(app);
    bx += nav_w + gap_s;
    if (ui_button(&top_f, rect_make(bx, by, nav_w, bh), STR(">"), f13, tab_can_fwd(tab), 0, 0, 0).clicked)
        app_go_forward(app);
    bx += nav_w + gap_l;

    /* Right-aligned controls first so we know max space for quick boards */
    i32 rx = c->w - gap_l;

    Str theme_lbl = str_from_cstr(th->label);
    i32 theme_w = ui_sc(z, VW_THEME_W_DP, VW_MIN_THEME_W);
    rx -= theme_w;
    ca->theme_btn = rect_make(rx, by, theme_w, bh);
    if (ui_button(&top_f, ca->theme_btn, theme_lbl, f12, 1, app->popover == POP_THEME, 0, 0).clicked) {
        app_toggle_popover(app, tab, POP_THEME);
        ca->clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
    }

    i32 sfw_w = ui_sc(z, VW_SFW_W_DP, VW_MIN_SFW_W);
    rx -= (sfw_w + gap_m);
    if (ui_button(&top_f, rect_make(rx, by, sfw_w, bh), STR("SFW"), f12, 1, app->sfw_only, app->sfw_only, 0).clicked) {
        app->sfw_only = !app->sfw_only;
        app->config_dirty = 1;
        *ui->f.needs_redraw = 1;
    }

    i32 settings_w = ui_sc(z, VW_SET_W_DP, VW_MIN_SET_W);
    rx -= (settings_w + gap_m);
    ca->settings_btn = rect_make(rx, by, settings_w, bh);
    if (ui_button(&top_f, ca->settings_btn, STR("Settings"), f12, 1, app->popover == POP_SETTINGS, 0, 0).clicked) {
        app_toggle_popover(app, tab, POP_SETTINGS);
        ca->clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
    }

    i32 zpm_w = ui_sc(z, VW_ZPM_W_DP, VW_MIN_ZPM_W);
    i32 zpct_w = ui_sc(z, VW_ZPCT_W_DP, VW_MIN_ZPCT_W);
    i32 zgap = ui_sc(z, VW_GAP_XS_DP, 1);
    rx -= (zpm_w + zgap);
    if (ui_button(&top_f, rect_make(rx, by, zpm_w, bh), STR("+"), f13, 1, 0, 0, 0).clicked)
        app_set_zoom(app, app->zoom + app->tw.zoom_step);
    rx -= (zpct_w + zgap);
    Str z_lbl = str_fmt(&app->frame, "%d%%", (i32)(app->zoom * VW_PCT_SCALE + 0.5f));
    if (ui_button(&top_f, rect_make(rx, by, zpct_w, bh), z_lbl, f12, 1, 0, 0, 0).clicked)
        app_set_zoom(app, 1.0f);
    rx -= (zpm_w + zgap);
    if (ui_button(&top_f, rect_make(rx, by, zpm_w, bh), STR("-"), f13, 1, 0, 0, 0).clicked)
        app_set_zoom(app, app->zoom - app->tw.zoom_step);

    i32 boards_btn_w = ui_sc(z, VW_SET_W_DP, VW_MIN_SET_W);
    i32 jump_avail = rx - bx - boards_btn_w - gap_l * VW_MIN_GAP_L;
    i32 jump_w = i32_clamp(ui_sc(z, VW_JUMP_MIN_DP, VW_MIN_JUMP_W), ui_sc(z, VW_JUMP_DEF_DP, VW_MIN_JUMP_DEF), i32_max(ui_sc(z, VW_JUMP_MIN_DP, VW_MIN_JUMP_W), jump_avail));
    if (rx - (jump_w + gap_l) >= bx + boards_btn_w + gap_m) {
        rx -= (jump_w + gap_l);
        if (ui_textbox(&top_f, rect_make(rx, by, jump_w, bh), &app->jump_box,
                       STR("/board/ or g/12345 (Ctrl+L)"), app->focus == FOCUS_JUMP)) {
            ca->jump_clicked = 1;
            app_close_popover(app, tab, 0);
            app->focus = FOCUS_JUMP;
            *ui->f.needs_redraw = 1;
        }
    }

    i32 qb_ty = by + (bh - fm12.line_height) / 2;
    i32 qb_limit = rx - boards_btn_w - ui_sc(z, VW_QB_PAD_DP, VW_MIN_QB_PAD);
    if (bx + ui_sc(z, VW_QB_ROOM_DP, VW_MIN_QB_ROOM) < qb_limit) {
        bx += draw_text(c, OS_FONT_REGULAR, f12, bx, qb_ty, STR("["), th->muted_text) + ui_sc(z, VW_GAP_XS_DP, 1);
        isize total_qb = countof(kQuickBoardsSFW) + (app->sfw_only ? 0 : countof(kQuickBoardsNSFW));
        for (isize qi = 0; qi < total_qb; ++qi) {
            const char *code = (qi < countof(kQuickBoardsSFW)) ? kQuickBoardsSFW[qi]
                                                               : kQuickBoardsNSFW[qi - countof(kQuickBoardsSFW)];
            Str cs = str_from_cstr(code);
            i32 cw = os_text_width(OS_FONT_BOLD, f12, cs) + ui_sc(z, VW_GAP_L_DP, VW_MIN_QB_CW);
            if (bx + cw + ui_sc(z, VW_QB_PAD_DP, VW_MIN_QB_PAD) > qb_limit) break;
            if (qi > 0) bx += draw_text(c, OS_FONT_REGULAR, f12, bx, qb_ty, STR("/"), th->muted_text);
            b32 is_cur_b = (cur_entry && str_eq_nocase(str_from_cstr(cur_entry->board), cs));
            Rect qr = rect_make(bx, by, cw, bh);
            b32 qhot = rect_contains(qr, inp->mouse_x, inp->mouse_y);
            if (qhot) {
                *ui->f.cursor = OS_CURSOR_HAND;
                if (!is_cur_b) {
                    app_note_hover_prefetch(app, code, 0, ui->now_sec);
                }
                if (inp->btn_pressed[OS_MBTN_LEFT]) {
                    tab_navigate_catalog(app, app->active_tab, code, 0);
                    *ui->f.needs_redraw = 1;
                } else if (inp->btn_pressed[OS_MBTN_MIDDLE]) {
                    app_create_tab(app, VIEW_CATALOG, code, 0, STR_EMPTY, 0, 0, 1);
                    *ui->f.needs_redraw = 1;
                }
            }
            draw_text_deco(c, is_cur_b ? OS_FONT_BOLD : OS_FONT_REGULAR, f12, bx + ui_sc(z, VW_GAP_S_DP, VW_MIN_GAP_S), qb_ty, cs,
                           is_cur_b ? th->subject : (qhot ? th->quotelink : th->link),
                           qhot ? DECO_UNDERLINE : DECO_NONE);
            bx += cw;
        }
        bx += draw_text(c, OS_FONT_REGULAR, f12, bx + ui_sc(z, VW_GAP_XS_DP, 1), qb_ty, STR("]"), th->muted_text) +
              ui_sc(z, VW_QB_END_DP, VW_MIN_QB_END);
    }

    ca->boards_btn = rect_make(i32_max(bx, i32_min(bx, rx - boards_btn_w - gap_l)), by, boards_btn_w, bh);
    ca->boards_btn.x = i32_clamp(nav_w * 2 + gap_s + gap_l * 2, i32_min(bx, rx - boards_btn_w - gap_l),
                                 i32_max(nav_w * 2 + gap_s + gap_l * 2, rx - boards_btn_w - gap_l));
    if (ui_button(&top_f, ca->boards_btn, STR("Boards"), f12, 1, app->popover == POP_BOARDS, 0, 0).clicked) {
        app_toggle_popover(app, tab, POP_BOARDS);
        ca->clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
    }
}

void draw_tab_bar(ChanUi *ui, const HistoryEntry *cur_entry, ChromeAnchors *ca) {
    AppState *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 top_h = ca->top_h;
    i32 tabs_h = ca->tabs_h;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f14 = ui_font_px(z, app->tw.font_ui_lg);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);

    draw_rect_fill(c, rect_make(0, top_h, c->w, tabs_h), th->bar_bg);
    draw_rect_fill(c, rect_make(0, top_h + tabs_h - 1, c->w, 1), th->bar_border);

    i32 tx = ui_sc(z, VW_GAP_M_DP, VW_MIN_GAP_M);
    i32 tab_top_pad = ui_sc(z, VW_GAP_S_DP, VW_MIN_GAP_S);
    i32 gap_s = ui_sc(z, VW_GAP_S_DP, VW_MIN_GAP_S);
    i32 new_tab_w = ui_sc(z, VW_ZPM_W_DP, VW_MIN_ZPM_W);
    i32 new_tab_reserve = new_tab_w + ui_sc(z, VW_TAB_RES_DP, VW_MIN_TAB_RES);
    i32 tab_max_w = i32_max(ui_sc(z, VW_TAB_MIN_MAX_DP, VW_MIN_TAB_MAX),
                            i32_min(ui_sc(z, VW_TAB_CAP_DP, VW_MIN_TAB_CAP), (c->w - new_tab_reserve) / i32_max(1, app->tab_count)));
    i32 close_tab_idx = IDX_NONE;
    i32 switch_tab_idx = IDX_NONE;
    i32 tab_x_w = ui_sc(z, VW_TAB_XW_DP, VW_MIN_TAB_XW);
    i32 tab_x_off = ui_sc(z, VW_TAB_XOFF_DP, VW_MIN_TAB_XOFF);
    i32 tab_txt_pad = ui_sc(z, VW_TAB_TPAD_DP, VW_MIN_TAB_TPAD);

    Rect tab_rects[MAX_TABS];
    for (i32 ti = 0; ti < app->tab_count; ++ti) {
        const BrowserTab *bt = &app->tabs[ti];
        const HistoryEntry *te = tab_cur_entry_c(bt);
        Str tlabel = STR("/g/");
        if (te) {
            if (te->kind == VIEW_CATALOG) tlabel = str_fmt(&app->frame, "/%s/ Catalog", te->board);
            else tlabel = str_fmt(&app->frame, "/%s/ %s", te->board, te->title[0] ? te->title : "Thread");
        }
        Str badge_s = STR_EMPTY;
        Color badge_col = th->muted_text;
        if (bt->is_dead) {
            badge_s = STR("[404]");
            badge_col = rgba(VW_TAB_DEAD_R, VW_TAB_DEAD_G, VW_TAB_DEAD_B, RGBA_MAX);
        } else if (bt->unread_count > 0) {
            badge_s = str_fmt(&app->frame, "(%d)", bt->unread_count);
            badge_col = th->greentext;
        }
        i32 badge_w = badge_s.len > 0 ? os_text_width(OS_FONT_BOLD, f12, badge_s) + gap_s : 0;
        i32 tw = (te && te->kind == VIEW_CATALOG)
                     ? i32_clamp(ui_sc(z, VW_TAB_MIN_W_DP, VW_MIN_TAB_W), ui_sc(z, VW_CAT_TAB_W_DP, VW_MIN_CAT_TAB_W) + badge_w, tab_max_w)
                     : i32_clamp(ui_sc(z, VW_TAB_MIN_W_DP, VW_MIN_TAB_W),
                                 os_text_width(OS_FONT_BOLD, f12, tlabel) + badge_w + ui_sc(z, VW_TAB_TW_PAD_DP, VW_MIN_TAB_TW_PAD), tab_max_w);
        Rect tr = rect_make(tx, top_h + tab_top_pad, tw, tabs_h - tab_top_pad);
        tab_rects[ti] = tr;
        b32 is_act = (ti == app->active_tab);
        draw_rect_fill(c, tr, is_act ? th->tab_active_bg : th->tab_bg);
        draw_rect_outline(c, tr, th->bar_border, 1);
        if (is_act) {
            draw_rect_fill(c, rect_make(tr.x + 1, top_h + tabs_h - 1, tr.w - 2, 1), th->tab_active_bg);
        }

        Rect xr = rect_make(tr.x + tr.w - tab_x_off, tr.y + tab_top_pad,
                            tab_x_w, i32_max(VW_MIN_TAB_X_H, tr.h - tab_top_pad * 2));
        b32 xhot = ui->f.allow_input && rect_contains(xr, inp->mouse_x, inp->mouse_y);
        b32 thot = ui->f.allow_input && rect_contains(tr, inp->mouse_x, inp->mouse_y);

        if (xhot) {
            *ui->f.cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_LEFT]) close_tab_idx = ti;
        } else if (thot) {
            *ui->f.cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_MIDDLE]) close_tab_idx = ti;
            else if (inp->btn_pressed[OS_MBTN_LEFT]) {
                switch_tab_idx = ti;
                app->dragging_tab_idx = ti;
                app->drag_tab_start_x = inp->mouse_x;
                app->drag_tab_active = 0;
                app->drag_tab_target_idx = ti;
            }
        }

        i32 tab_ty = tr.y + (tr.h - fm12.line_height) / 2;
        canvas_push_clip(c, rect_make(tr.x + ui_sc(z, VW_GAP_L_DP, VW_MIN_GAP_L), tr.y,
                                      i32_max(0, tr.w - ui_sc(z, VW_TAB_CLIP_DP, VW_MIN_TAB_CLIP)), tr.h));
        i32 lx = tr.x + tab_txt_pad;
        if (badge_s.len > 0) {
            lx += draw_text(c, OS_FONT_BOLD, f12, lx, tab_ty, badge_s, badge_col) + gap_s;
        }
        Color title_col = bt->is_dead ? th->muted_text : (is_act ? th->text : th->muted_text);
        draw_text(c, is_act ? OS_FONT_BOLD : OS_FONT_REGULAR, f12, lx, tab_ty, tlabel, title_col);
        canvas_pop_clip(c);
        i32 x_tw = os_text_width(OS_FONT_BOLD, f12, STR("x"));
        draw_text(c, OS_FONT_BOLD, f12, xr.x + i32_max(1, (xr.w - x_tw) / 2),
                  xr.y + (xr.h - fm12.line_height) / 2,
                  STR("x"), xhot ? th->quotelink : th->muted_text);
        tx += tw + gap_s;
    }

    if (app->dragging_tab_idx >= 0 && app->tab_count > 1) {
        if (inp->btn_down[OS_MBTN_LEFT]) {
            if (i32_abs(inp->mouse_x - app->drag_tab_start_x) >= VW_DRAG_TAB_THRESH) app->drag_tab_active = 1;
            if (app->drag_tab_active) {
                i32 target = app->tab_count - 1;
                for (i32 ti = 0; ti < app->tab_count; ++ti) {
                    if (inp->mouse_x < tab_rects[ti].x + tab_rects[ti].w / 2) {
                        target = ti;
                        break;
                    }
                }
                app->drag_tab_target_idx = target;
                i32 ind_x = (target <= app->dragging_tab_idx) ? tab_rects[target].x - 1 : tab_rects[target].x + tab_rects[target].w;
                draw_rect_fill(c, rect_make(ind_x, top_h + tab_top_pad, VW_TAB_IND_W, tabs_h - tab_top_pad), th->accent_bg);
                *ui->f.cursor = OS_CURSOR_HAND;
                *ui->f.needs_redraw = 1;
            }
        } else {
            if (app->drag_tab_active && app->drag_tab_target_idx >= 0 && app->drag_tab_target_idx != app->dragging_tab_idx) {
                app_reorder_tab(app, app->dragging_tab_idx, app->drag_tab_target_idx);
                *ui->f.needs_redraw = 1;
            }
            app->dragging_tab_idx = IDX_NONE;
            app->drag_tab_active = 0;
            app->drag_tab_target_idx = IDX_NONE;
        }
    }

    Rect new_tab_r = rect_make(c->w - new_tab_w - ui_sc(z, VW_GAP_M_DP, VW_MIN_GAP_M), top_h + tab_top_pad,
                               new_tab_w, i32_max(VW_MIN_NEW_TAB_H, tabs_h - tab_top_pad * 2));
    if (ui_button(&ui->f, new_tab_r, STR("+"), f14, 1, 0, 0, 1).clicked) {
        const char *b = (cur_entry && cur_entry->board[0]) ? cur_entry->board : "g";
        app_create_tab(app, VIEW_CATALOG, b, 0, STR_EMPTY, 0, 1, 0);
        *ui->f.needs_redraw = 1;
    }

    if (close_tab_idx >= 0) {
        app_close_tab(app, close_tab_idx);
        *ui->f.needs_redraw = 1;
    } else if (switch_tab_idx >= 0 && switch_tab_idx != app->active_tab) {
        app_switch_tab(app, switch_tab_idx);
        *ui->f.needs_redraw = 1;
    }
}
