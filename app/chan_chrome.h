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
    i32 top_y = ca->tabs_h;
    i32 top_h = ca->top_h;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f13 = ui_font_px(z, app->tw.font_ui_md);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);

    draw_rect_fill(c, rect_make(0, top_y, c->w, top_h), th->bar_bg);
    draw_rect_fill(c, rect_make(0, top_y + top_h - 1, c->w, 1), th->bar_border);

    UiFrame top_f = ui->f;
    top_f.allow_input = !ca->autoscroll_swallow;

    i32 bx = ui_sc(z, VW_GAP_L_DP, VW_MIN_GAP_L);
    i32 pad_y = ui_sc(z, VW_GAP_M_DP, VW_MIN_GAP_M);
    i32 by = top_y + pad_y;
    i32 bh = i32_max(VW_MIN_BTN_H, top_h - pad_y * 2);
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
        app->config_save_state = CFG_SAVE_IMMEDIATE;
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
    i32 copy_w = ui_sc(z, VW_COPY_W_DP, VW_MIN_COPY_W);
    i32 addr_room = rx - bx - boards_btn_w - gap_l * 2;
    b32 show_copy = (addr_room >= VW_MIN_JUMP_W + copy_w + gap_s);
    i32 addr_avail = addr_room - (show_copy ? (copy_w + gap_s) : 0);
    i32 addr_def = ui_sc(z, VW_JUMP_DEF_DP, VW_MIN_JUMP_DEF);
    i32 addr_w = i32_min(addr_def, addr_avail);
    if (addr_w >= VW_MIN_JUMP_W) {
        Rect addr_r = rect_make(bx, by, addr_w, bh);
        b32 was_focused = (app->focus == FOCUS_JUMP);
        if (ui_textbox(&top_f, addr_r, &app->jump_box,
                       STR("https://boards.4chan.org/board/ (Ctrl+L)"), was_focused)) {
            ca->textbox_clicked = 1;
            app_close_popover(app, tab, 0);
            app->focus = FOCUS_JUMP;
            if (!was_focused) textbox_select_all(&app->jump_box);
            *ui->f.needs_redraw = 1;
        } else if (rect_contains(addr_r, inp->mouse_x, inp->mouse_y) && inp->btn_pressed[OS_MBTN_RIGHT]) {
            app_open_addr_context_menu(app, inp->mouse_x, inp->mouse_y);
            ca->opened_ctx = 1;
            *ui->f.needs_redraw = 1;
        }
        bx += addr_w + gap_s;
        if (show_copy) {
            if (ui_button(&top_f, rect_make(bx, by, copy_w, bh), STR("Copy"), f12, cur_entry != 0, 0, 0, 0).clicked) {
                char cur_url[EMBED_URL_CAP];
                app_format_entry_url(cur_entry, cur_url, (isize)sizeof(cur_url));
                if (cur_url[0]) {
                    os_clipboard_set(str_from_cstr(cur_url));
                    app_set_status(app, "Copied %s", cur_url);
                    *ui->f.needs_redraw = 1;
                }
            }
            bx += copy_w;
        }
        bx += gap_l;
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

    ca->boards_btn = rect_make(i32_min(bx, rx - boards_btn_w - gap_l), by, boards_btn_w, bh);
    if (ca->boards_btn.x < nav_w * 2 + gap_s + gap_l * 2) ca->boards_btn.x = nav_w * 2 + gap_s + gap_l * 2;
    if (ui_button(&top_f, ca->boards_btn, STR("Boards"), f12, 1, app->popover == POP_BOARDS, 0, 0).clicked) {
        app_toggle_popover(app, tab, POP_BOARDS);
        ca->clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
    }
}

static void draw_window_controls(ChanUi *ui, i32 x0, i32 bar_h, i32 btn_w, b32 is_restorable, b32 allow_input) {
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 icon_sz = ui_sc(z, VW_WIN_ICON_DP, VW_MIN_WIN_ICON);
    i32 stroke = i32_max(1, (i32)(z + VW_WIN_STROKE_BIAS));
    i32 draw_h = i32_max(1, bar_h - 1);
    b32 in_win = allow_input && inp->mouse_in_window;

    Color base_fg = th->text;
    if (!inp->focused) base_fg.a = VW_WIN_UNFOCUSED_A;

    for (i32 bi = 0; bi < VW_WIN_BTN_COUNT; ++bi) {
        i32 bx = x0 + bi * btn_w;
        i32 bw = (bi == VW_WIN_BTN_COUNT - 1) ? i32_max(btn_w, c->w - bx) : btn_w;
        Rect hit_r = rect_make(bx, 0, bw, bar_h);
        Rect vis_r = rect_make(bx, 0, bw, draw_h);
        b32 hot = in_win && rect_contains(hit_r, inp->mouse_x, inp->mouse_y);
        b32 is_close = (bi == VW_WIN_BTN_COUNT - 1);

        if (hot) {
            draw_rect_fill(c, vis_r, is_close ? rgb_hex(VW_WIN_CLOSE_HEX) : th->card_hover_bg);
            if (inp->btn_pressed[OS_MBTN_LEFT]) {
                if (bi == 0) os_window_minimize();
                else if (bi == 1) os_window_toggle_maximize();
                else os_window_request_quit();
                *ui->f.needs_redraw = 1;
            }
        }

        Color fg = (hot && is_close) ? rgb_hex(VW_WIN_CLOSE_FG_HEX) : base_fg;
        i32 cx = vis_r.x + vis_r.w / 2;
        i32 cy = vis_r.y + vis_r.h / 2;
        i32 half = icon_sz / 2;
        if (bi == 0) {
            draw_rect_fill(c, rect_make(cx - half, cy, icon_sz, stroke), fg);
        } else if (bi == 1) {
            if (is_restorable) {
                i32 off = ui_sc(z, (f32)VW_WIN_RESTORE_OFF, VW_WIN_RESTORE_OFF);
                i32 sq = i32_max(VW_MIN_WIN_ICON - VW_WIN_RESTORE_OFF, icon_sz - off);
                i32 fx = cx - half;
                i32 fy = cy - half + off;
                draw_rect_outline(c, rect_make(fx, fy, sq, sq), fg, stroke);
                draw_rect_fill(c, rect_make(fx + off, fy - off, sq, stroke), fg);
                draw_rect_fill(c, rect_make(fx + off + sq - stroke, fy - off, stroke, sq), fg);
                draw_rect_fill(c, rect_make(fx + off, fy - off, stroke, off), fg);
                draw_rect_fill(c, rect_make(fx + sq, fy + sq - off - stroke, off, stroke), fg);
            } else {
                draw_rect_outline(c, rect_make(cx - half, cy - half, icon_sz, icon_sz), fg, stroke);
            }
        } else {
            f32 x0_f = (f32)(cx - half) + 0.5f;
            f32 y0_f = (f32)(cy - half) + 0.5f;
            f32 x1_f = (f32)(cx - half + icon_sz - 1) + 0.5f;
            f32 y1_f = (f32)(cy - half + icon_sz - 1) + 0.5f;
            f32 lth = f32_max(VW_WIN_CLOSE_THICK, (f32)stroke);
            draw_line_aa(c, x0_f, y0_f, x1_f, y1_f, lth, fg);
            draw_line_aa(c, x1_f, y0_f, x0_f, y1_f, lth, fg);
        }
    }
}

void draw_tab_bar(ChanUi *ui, const HistoryEntry *cur_entry, ChromeAnchors *ca) {
    AppState *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 tabs_h = ca->tabs_h;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f14 = ui_font_px(z, app->tw.font_ui_lg);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);

    b32 custom_chrome = os_window_has_custom_chrome();
    b32 is_max = os_window_is_maximized();
    b32 is_fs = os_window_is_fullscreen();
    b32 flush_top = (is_max || is_fs) ? 1 : 0;

    draw_rect_fill(c, rect_make(0, 0, c->w, tabs_h), th->tab_bg);
    draw_rect_fill(c, rect_make(0, tabs_h - 1, c->w, 1), th->bar_border);

    i32 gap_s = ui_sc(z, VW_GAP_S_DP, VW_MIN_GAP_S);
    i32 gap_m = ui_sc(z, VW_GAP_M_DP, VW_MIN_GAP_M);
    i32 tab_start_x = flush_top ? 0 : gap_m;
    i32 tab_top_pad = flush_top ? 0 : ui_sc(z, VW_TAB_TOP_PAD_DP, VW_MIN_TAB_TOP_PAD);
    i32 win_btn_w = ui_sc(z, VW_WIN_BTN_W_DP, VW_MIN_WIN_BTN_W);
    i32 win_ctrl_w = custom_chrome ? (win_btn_w * VW_WIN_BTN_COUNT) : 0;
    i32 win_ctrl_x0 = c->w - win_ctrl_w;
    i32 drag_min_w = custom_chrome ? ui_sc(z, VW_WIN_DRAG_MIN_DP, VW_MIN_WIN_DRAG_W) : 0;

    i32 new_tab_w = ui_sc(z, VW_ZPM_W_DP, VW_MIN_ZPM_W);
    i32 right_reserve = win_ctrl_w + drag_min_w + new_tab_w + ui_sc(z, VW_TAB_RES_DP, VW_MIN_TAB_RES);
    i32 avail_tabs_w = i32_max(VW_MIN_TAB_W, c->w - tab_start_x - right_reserve);
    i32 tab_slot_cap = i32_max(VW_MIN_TAB_W, avail_tabs_w / i32_max(1, app->tab_count) - gap_s);
    i32 tab_max_w = i32_min(ui_sc(z, VW_TAB_CAP_DP, VW_MIN_TAB_CAP), tab_slot_cap);
    i32 tab_min_w = i32_min(ui_sc(z, VW_TAB_MIN_W_DP, VW_MIN_TAB_W), tab_max_w);

    i32 tx = tab_start_x;
    i32 close_tab_idx = IDX_NONE;
    i32 switch_tab_idx = IDX_NONE;
    i32 tab_x_w = ui_sc(z, VW_TAB_XW_DP, VW_MIN_TAB_XW);
    i32 tab_x_off = ui_sc(z, VW_TAB_XOFF_DP, VW_MIN_TAB_XOFF);
    i32 tab_txt_pad = ui_sc(z, VW_TAB_TPAD_DP, VW_MIN_TAB_TPAD);

    Rect tab_rects[MAX_TABS];
    Str tab_labels[MAX_TABS];
    Str tab_badges[MAX_TABS];
    Color tab_badge_cols[MAX_TABS];
    b32 drag_vis = (app->tab_drag_state == TAB_DRAG_ACTIVE && app->tab_count > 1 &&
                    app->dragging_tab_idx >= 0 && app->dragging_tab_idx < app->tab_count &&
                    inp->btn_down[OS_MBTN_LEFT]);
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
        Color dead_col = rgba(VW_TAB_DEAD_R, VW_TAB_DEAD_G, VW_TAB_DEAD_B, RGBA_MAX);
        i32 unread = tab_unread_count(bt);
        if (bt->is_dead && unread > 0) {
            badge_s = str_fmt(&app->frame, "[404] (%d)", unread);
            badge_col = dead_col;
        } else if (bt->is_dead) {
            badge_s = STR("[404]");
            badge_col = dead_col;
        } else if (unread > 0) {
            badge_s = str_fmt(&app->frame, "(%d)", unread);
            badge_col = th->greentext;
        }
        tab_labels[ti] = tlabel;
        tab_badges[ti] = badge_s;
        tab_badge_cols[ti] = badge_col;
        i32 badge_w = badge_s.len > 0 ? os_text_width(OS_FONT_BOLD, f12, badge_s) + gap_s : 0;
        i32 tw = (te && te->kind == VIEW_CATALOG)
                     ? i32_clamp(tab_min_w, ui_sc(z, VW_CAT_TAB_W_DP, VW_MIN_CAT_TAB_W) + badge_w, tab_max_w)
                     : i32_clamp(tab_min_w,
                                 os_text_width(OS_FONT_BOLD, f12, tlabel) + badge_w + ui_sc(z, VW_TAB_TW_PAD_DP, VW_MIN_TAB_TW_PAD), tab_max_w);
        Rect tr = rect_make(tx, tab_top_pad, tw, tabs_h - tab_top_pad);
        tab_rects[ti] = tr;
        b32 is_act = (ti == app->active_tab);
        b32 is_drag_src = (drag_vis && ti == app->dragging_tab_idx);

        Rect xr = rect_make(tr.x + tr.w - tab_x_off, tr.y + gap_s,
                            tab_x_w, i32_max(VW_MIN_TAB_X_H, tr.h - gap_s * 2));
        b32 xhot = ui->f.allow_input && rect_contains(xr, inp->mouse_x, inp->mouse_y);
        b32 thot = ui->f.allow_input && rect_contains(tr, inp->mouse_x, inp->mouse_y);

        draw_rect_fill(c, tr, is_drag_src ? th->input_bg : (is_act ? th->bar_bg : th->tab_bg));
        if (thot && !is_act && !is_drag_src) {
            draw_rect_fill(c, tr, th->card_hover_bg);
        }
        draw_rect_outline(c, tr, th->bar_border, 1);
        if (is_act && !is_drag_src) {
            draw_rect_fill(c, rect_make(tr.x + 1, tabs_h - 1, tr.w - 2, 1), th->bar_bg);
        }
        if ((bt->is_dead || unread > 0) && tr.w > 2) {
            Color sc = bt->is_dead ? dead_col : th->greentext;
            if (is_drag_src) sc.a = VW_TAB_DRAG_DIM_A;
            draw_rect_fill(c, rect_make(tr.x + 1, tr.y + (flush_top ? 0 : 1), tr.w - 2, VW_TAB_STRIPE_H), sc);
        }

        if (xhot) {
            *ui->f.cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_LEFT]) close_tab_idx = ti;
        } else if (thot) {
            *ui->f.cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_MIDDLE]) close_tab_idx = ti;
            else if (inp->btn_pressed[OS_MBTN_RIGHT] && te) {
                char turl[EMBED_URL_CAP];
                app_format_entry_url(te, turl, (isize)sizeof(turl));
                app_open_link_context_menu(app, inp->mouse_x, inp->mouse_y, str_from_cstr(turl),
                                           te->board, te->thread_no, 0, 0, 0);
                ca->opened_ctx = 1;
                *ui->f.needs_redraw = 1;
            } else if (inp->btn_pressed[OS_MBTN_LEFT]) {
                switch_tab_idx = ti;
                app->dragging_tab_idx = ti;
                app->drag_tab_start_x = inp->mouse_x;
                app->tab_drag_state = TAB_DRAG_PRESSED;
                app->drag_tab_target_idx = ti;
            }
        }

        i32 tab_ty = tr.y + (tr.h - fm12.line_height) / 2;
        canvas_push_clip(c, rect_make(tr.x + ui_sc(z, VW_GAP_L_DP, VW_MIN_GAP_L), tr.y,
                                      i32_max(0, tr.w - ui_sc(z, VW_TAB_CLIP_DP, VW_MIN_TAB_CLIP)), tr.h));
        i32 lx = tr.x + tab_txt_pad;
        if (badge_s.len > 0) {
            Color bc = badge_col;
            if (is_drag_src) bc.a = VW_TAB_DRAG_DIM_A;
            lx += draw_text(c, OS_FONT_BOLD, f12, lx, tab_ty, badge_s, bc) + gap_s;
        }
        Color title_col = bt->is_dead ? th->muted_text : (is_act ? th->text : th->muted_text);
        if (is_drag_src) title_col.a = VW_TAB_DRAG_DIM_A;
        draw_text(c, is_act ? OS_FONT_BOLD : OS_FONT_REGULAR, f12, lx, tab_ty, tlabel, title_col);
        canvas_pop_clip(c);
        i32 x_tw = os_text_width(OS_FONT_BOLD, f12, STR("x"));
        Color x_col = xhot ? th->quotelink : th->muted_text;
        if (is_drag_src) x_col.a = VW_TAB_DRAG_DIM_A;
        draw_text(c, OS_FONT_BOLD, f12, xr.x + i32_max(1, (xr.w - x_tw) / 2),
                  xr.y + (xr.h - fm12.line_height) / 2,
                  STR("x"), x_col);
        tx += tw + gap_s;
    }

    i32 plus_x = i32_min(tx, i32_max(tab_start_x, win_ctrl_x0 - new_tab_w - gap_m));
    i32 plus_y = flush_top ? 0 : tab_top_pad;
    i32 plus_h = flush_top ? i32_max(VW_MIN_NEW_TAB_H, tabs_h - 1)
                           : i32_max(VW_MIN_NEW_TAB_H, tabs_h - tab_top_pad - gap_s);
    Rect new_tab_r = rect_make(plus_x, plus_y, new_tab_w, plus_h);
    if (ui_button(&ui->f, new_tab_r, STR("+"), f14, 1, 0, 0, 1).clicked) {
        const char *b = (cur_entry && cur_entry->board[0]) ? cur_entry->board : "g";
        app_create_tab(app, VIEW_CATALOG, b, 0, STR_EMPTY, 0, 1, 0);
        *ui->f.needs_redraw = 1;
    }

    if (custom_chrome) {
        draw_window_controls(ui, win_ctrl_x0, tabs_h, win_btn_w, is_max || is_fs,
                             app->tab_drag_state != TAB_DRAG_ACTIVE);
    }

    if (app->tab_drag_state != TAB_DRAG_IDLE) {
        if (app->tab_count <= 1 || !inp->btn_down[OS_MBTN_LEFT]) {
            if (app->tab_count > 1 && app->tab_drag_state == TAB_DRAG_ACTIVE && app->drag_tab_target_idx >= 0 && app->drag_tab_target_idx != app->dragging_tab_idx) {
                app_reorder_tab(app, app->dragging_tab_idx, app->drag_tab_target_idx);
                *ui->f.needs_redraw = 1;
            }
            app->tab_drag_state = TAB_DRAG_IDLE;
            app->dragging_tab_idx = IDX_NONE;
            app->drag_tab_target_idx = IDX_NONE;
        } else {
            if (i32_abs(inp->mouse_x - app->drag_tab_start_x) >= VW_DRAG_TAB_THRESH) {
                app->tab_drag_state = TAB_DRAG_ACTIVE;
            }
            if (app->tab_drag_state == TAB_DRAG_ACTIVE &&
                app->dragging_tab_idx >= 0 && app->dragging_tab_idx < app->tab_count) {
                /* Map cursor X to one of the N+1 insertion gaps [0..tab_count] */
                i32 gap = app->tab_count;
                for (i32 ti = 0; ti < app->tab_count; ++ti) {
                    if (inp->mouse_x < tab_rects[ti].x + tab_rects[ti].w / 2) {
                        gap = ti;
                        break;
                    }
                }
                i32 from = app->dragging_tab_idx;
                i32 target = (gap < from) ? gap : ((gap > from + 1) ? (gap - 1) : from);
                app->drag_tab_target_idx = target;

                /* Floating ghost tab following the cursor */
                Rect src_r = tab_rects[from];
                i32 min_gx = tab_start_x;
                i32 max_gx = i32_max(min_gx, win_ctrl_x0 - gap_s - src_r.w);
                i32 gx = i32_clamp(min_gx, src_r.x + (inp->mouse_x - app->drag_tab_start_x), max_gx);
                Rect gr = rect_make(gx, i32_max(0, src_r.y - 1), src_r.w, src_r.h);
                draw_rect_fill(c, rect_make(gr.x + 2, gr.y + 2, gr.w, gr.h), rgba(0, 0, 0, VW_TAB_DRAG_SHADOW_A));
                Color gbg = th->bar_bg;
                gbg.a = VW_TAB_DRAG_GHOST_A;
                draw_rect_fill(c, gr, gbg);
                draw_rect_outline(c, gr, th->quotelink, 1);

                i32 gty = gr.y + (gr.h - fm12.line_height) / 2;
                canvas_push_clip(c, rect_make(gr.x + ui_sc(z, VW_GAP_L_DP, VW_MIN_GAP_L), gr.y,
                                              i32_max(0, gr.w - ui_sc(z, VW_TAB_CLIP_DP, VW_MIN_TAB_CLIP)), gr.h));
                i32 glx = gr.x + tab_txt_pad;
                Str gb = tab_badges[from];
                if (gb.len > 0) {
                    glx += draw_text(c, OS_FONT_BOLD, f12, glx, gty, gb, tab_badge_cols[from]) + gap_s;
                }
                draw_text(c, OS_FONT_BOLD, f12, glx, gty, tab_labels[from], th->text);
                canvas_pop_clip(c);

                /* High-contrast vertical insertion marker + top cap at target gap */
                if (target != from) {
                    i32 ind_x = 0;
                    if (gap <= 0) {
                        ind_x = i32_max(0, tab_rects[0].x - VW_TAB_IND_W / 2 - 1);
                    } else if (gap >= app->tab_count) {
                        Rect last_r = tab_rects[app->tab_count - 1];
                        ind_x = last_r.x + last_r.w - VW_TAB_IND_W / 2 + 1;
                    } else {
                        Rect lr = tab_rects[gap - 1];
                        ind_x = ((lr.x + lr.w) + tab_rects[gap].x) / 2 - VW_TAB_IND_W / 2;
                    }
                    i32 ind_y = tab_top_pad;
                    i32 ind_h = tabs_h - tab_top_pad;
                    draw_rect_fill(c, rect_make(ind_x, ind_y, VW_TAB_IND_W, ind_h), th->quotelink);
                    draw_rect_fill(c, rect_make(ind_x - (VW_TAB_IND_CAP_W - VW_TAB_IND_W) / 2,
                                                ind_y, VW_TAB_IND_CAP_W, VW_TAB_IND_CAP_H), th->quotelink);
                }
                *ui->f.cursor = OS_CURSOR_HAND;
                *ui->f.needs_redraw = 1;
            }
        }
    }

    if (custom_chrome) {
        i32 cap_x0 = new_tab_r.x + new_tab_r.w;
        i32 cap_w = i32_max(0, win_ctrl_x0 - cap_x0);
        if (app->popover == POP_NONE && app->tab_drag_state == TAB_DRAG_IDLE && cap_w > 0) {
            os_window_set_caption_rect(cap_x0, 0, cap_w, tabs_h);
        } else {
            os_window_set_caption_rect(0, 0, 0, 0);
        }
    }

    if (close_tab_idx >= 0) {
        app_close_tab(app, close_tab_idx);
        *ui->f.needs_redraw = 1;
    } else if (switch_tab_idx >= 0 && switch_tab_idx != app->active_tab) {
        app_switch_tab(app, switch_tab_idx);
        *ui->f.needs_redraw = 1;
    }
}
