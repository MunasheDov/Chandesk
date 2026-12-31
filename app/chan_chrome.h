#pragma once

/*
 * app/chan_chrome.h — Top Chrome Bar & Draggable Tab Strip (with Unread & Dead Indicators).
 * Included by app/chan_views.c so each file stays well under 1,000 LOC.
 */

enum {
    CHROME_TOP_NAV_COUNT = 4,
    CHROME_MIN_SORT_W    = 76,
    CHROME_MIN_VIEW_W    = 66,
    CHROME_MIN_BTN_PAD   = 8,
};
static const f32 CHROME_SORT_W_DP  = 118.0f;
static const f32 CHROME_VIEW_W_DP  = 96.0f;
static const f32 CHROME_BTN_PAD_DP = 14.0f;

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
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);

    Rect bar = rect_make(0, top_y, c->w, top_h);
    chan_surface_begin(c, CHAN_WT_CHROME_BAR, STR("top_bar"), bar, UI_WF_NONE);
    draw_rect_fill(c, bar, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(bar, 1), th->bar_border);

    UiFrame top_f = ui->f;
    top_f.allow_input = !ca->autoscroll_swallow;

    i32 pad_y = ui_sc(z, VW_BAR_PAD_Y_DP, VW_MIN_BAR_PAD_Y);
    i32 nav_w = ui_sc(z, VW_NAV_W_DP, VW_MIN_NAV_W);
    i32 gap_s = ui_sc(z, VW_GAP_S_DP, VW_MIN_GAP_S);
    i32 gap_l = ui_sc(z, VW_GAP_L_DP, VW_MIN_GAP_L);
    Rect row = rect_pad_xy(bar, gap_l, pad_y);
    row.h = i32_max(VW_MIN_BTN_H, row.h);

    if (ui_icon_button(&top_f, rect_cut_left(&row, nav_w), DRAW_ICON_ARROW_LEFT,
                       tab_can_back(tab), 0, 0, 0).clicked)
        app_go_back(app);
    (void)rect_cut_left(&row, gap_s);

    if (ui_icon_button(&top_f, rect_cut_left(&row, nav_w), DRAW_ICON_ARROW_RIGHT,
                       tab_can_fwd(tab), 0, 0, 0).clicked)
        app_go_forward(app);
    (void)rect_cut_left(&row, gap_s);

    if (ui_icon_button(&top_f, rect_cut_left(&row, nav_w), DRAW_ICON_REFRESH,
                       cur_entry != 0 && tab->fetch_state != TAB_FETCH_LOADING, 0, 0, 0).clicked) {
        tab_fetch_current(app, app->active_tab, 1);
    }
    (void)rect_cut_left(&row, gap_s);

    b32 can_home = (cur_entry != 0 && cur_entry->kind == VIEW_THREAD && cur_entry->board[0] != 0);
    ca->home_btn = rect_cut_left(&row, nav_w);
    UiBtnResult home_res = ui_icon_button(&top_f, ca->home_btn, DRAW_ICON_HOME, can_home, 0, 0, 0);
    if (home_res.clicked && can_home) {
        tab_navigate_catalog(app, app->active_tab, cur_entry->board, 0);
        *ui->f.needs_redraw = 1;
    }
    if (top_f.allow_input && (home_res.hovered || ui_region_contains(ca->home_btn, inp->mouse_x, inp->mouse_y))) {
        Str htip = can_home ? str_fmt(&app->frame, "Back to /%s/", cur_entry->board) : STR("Board index");
        chan_set_tooltip_below(ui, ca, ca->home_btn, htip);
    }
    (void)rect_cut_left(&row, gap_l);

    /* Right-aligned controls (left to right): [Stats] [Expand] [Prefetch] [Settings] */
    i32 icon_w = nav_w;

    ca->settings_btn = rect_cut_right(&row, icon_w);
    UiBtnResult set_res = ui_icon_button(&top_f, ca->settings_btn, DRAW_ICON_GEAR, 1, app->popover == POP_SETTINGS, 0, 0);
    if (set_res.clicked) {
        app_toggle_popover(app, tab, POP_SETTINGS);
        ca->clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
    }
    if (set_res.hovered) chan_set_tooltip_below(ui, ca, ca->settings_btn, STR("Settings"));

    b32 in_thread = (tab && cur_entry && cur_entry->kind == VIEW_THREAD && tab->has_thread);

    (void)rect_cut_right(&row, gap_s);
    Rect pref_r = rect_cut_right(&row, icon_w);
    b32 pref_on = (in_thread && tab->prefetch_images);
    UiBtnResult pref_res = ui_icon_toggle_button(&top_f, pref_r, DRAW_ICON_BOLT, in_thread, pref_on);
    if (pref_res.clicked && in_thread) {
        tab->prefetch_images = !tab->prefetch_images;
        if (tab->prefetch_images) {
            chan_prefetch_thread_images(&tab->thread, VW_PREF_IMG_W, VW_PREF_IMG_H, VW_PREF_IMG_MAX);
            app_set_status(app, "Prefetching thread images…");
        } else {
            app_set_status(app, "Image prefetch off");
        }
        *ui->f.needs_redraw = 1;
    }
    if (top_f.allow_input && (pref_res.hovered || ui_region_contains(pref_r, inp->mouse_x, inp->mouse_y))) {
        Str ptip = !in_thread ? STR("Prefetch thread images (open a thread)")
                              : (pref_on ? STR("Prefetch thread images: On (click to disable)")
                                         : STR("Prefetch thread images: Off (preload full images)"));
        chan_set_tooltip_below(ui, ca, pref_r, ptip);
    }

    (void)rect_cut_right(&row, gap_s);
    Rect exp_r = rect_cut_right(&row, icon_w);
    b32 expand_on = (in_thread && (tab->images_expanded || tab->expanded_count > 0));
    UiBtnResult exp_res = ui_icon_toggle_button(&top_f, exp_r, DRAW_ICON_EXPAND, in_thread, expand_on);
    if (exp_res.clicked && in_thread) {
        if (expand_on) {
            tab_collapse_all_media(app, tab);
            tab->images_expanded = 0;
        } else {
            tab_expand_all_images(app, tab);
            tab->images_expanded = 1;
        }
        *ui->f.needs_redraw = 1;
    }
    if (top_f.allow_input && (exp_res.hovered || ui_region_contains(exp_r, inp->mouse_x, inp->mouse_y))) {
        Str etip = !in_thread ? STR("Expand all images (open a thread)")
                              : (expand_on ? STR("Collapse all expanded images")
                                           : STR("Expand all images in thread"));
        chan_set_tooltip_below(ui, ca, exp_r, etip);
    }

    (void)rect_cut_right(&row, gap_s);
    Rect gal_r = rect_cut_right(&row, icon_w);
    i32 gal_files = in_thread ? gallery_count_media(tab) : 0;
    b32 gal_en = (in_thread && gal_files > 0);
    b32 gal_on = (in_thread && app->gallery.open);
    UiBtnResult gal_res = ui_icon_toggle_button(&top_f, gal_r, DRAW_ICON_GALLERY, gal_en || gal_on, gal_on);
    if (gal_res.clicked && (gal_en || gal_on)) {
        gallery_toggle(app, tab, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    if (top_f.allow_input && (gal_res.hovered || ui_region_contains(gal_r, inp->mouse_x, inp->mouse_y))) {
        Str gtip = !in_thread ? STR("Gallery mode (open a thread)")
                              : (gal_on ? STR("Close gallery (G / Esc)")
                                        : (gal_files > 0 ? str_fmt(&app->frame, "Open gallery (G) — %d files", gal_files)
                                                         : STR("Gallery (no media in thread)")));
        chan_set_tooltip_below(ui, ca, gal_r, gtip);
    }

    (void)rect_cut_right(&row, gap_s);
    Rect qr_r = rect_cut_right(&row, icon_w);
    b32 qr_en = (cur_entry && cur_entry->board[0] != 0);
    UiBtnResult qr_res = ui_icon_toggle_button(&top_f, qr_r, DRAW_ICON_REPLY, qr_en || app->qr_open, app->qr_open);
    if (qr_res.clicked && (qr_en || app->qr_open)) {
        qr_toggle(app, tab, cur_entry);
        ca->clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
    }
    if (top_f.allow_input && (qr_res.hovered || ui_region_contains(qr_r, inp->mouse_x, inp->mouse_y))) {
        Str qtip = !qr_en ? STR("Quick Reply (open a board or thread)")
                          : (app->qr_open ? STR("Close Quick Reply (Q)")
                                          : (in_thread ? STR("Reply to thread (Q)")
                                                       : str_fmt(&app->frame, "New thread on /%s/ (Q)", cur_entry->board)));
        chan_set_tooltip_below(ui, ca, qr_r, qtip);
    }

    /* Thread/Catalog stats immediately to the left of Expand / Prefetch / Settings */
    Str stats_s = STR_EMPTY;
    Str stats_tip = STR_EMPTY;
    if (in_thread && tab->thread.post_count > 0) {
        i32 posts = (i32)tab->thread.post_count;
        i32 files = 0;
        for (isize pi = 0; pi < tab->thread.post_count; ++pi) {
            if (post_has_media(&tab->thread.posts[pi])) files++;
        }
        i32 ips = tab->thread.posts[0].unique_ips;
        i32 page_no = 0;
        CatalogData *cat = app_find_catalog(app, cur_entry->board);
        if (cat) {
            for (isize ci = 0; ci < cat->thread_count; ++ci) {
                if (cat->threads[ci].no == cur_entry->thread_no) {
                    page_no = cat->threads[ci].page_no;
                    break;
                }
            }
        }
        Str ips_s  = (ips > 0) ? str_fmt(&app->frame, "%d", ips) : STR("?");
        Str page_s = (page_no > 0) ? str_fmt(&app->frame, "%d", page_no) : STR("?");
        stats_s = str_fmt(&app->frame, "%d / %d / %.*s / %.*s",
                          posts, files, (i32)ips_s.len, ips_s.cdata, (i32)page_s.len, page_s.cdata);
        stats_tip = STR("Posts / Files / IPs / Page");
    } else if (cur_entry && cur_entry->kind == VIEW_CATALOG) {
        CatalogData *cat = app_find_catalog(app, cur_entry->board);
        if (cat && cat->thread_count > 0) {
            stats_s = str_fmt(&app->frame, "%lld threads", (i64)cat->thread_count);
            stats_tip = STR("Threads in catalog");
        }
    }
    if (stats_s.len > 0) {
        i32 st_w = os_text_width(OS_FONT_REGULAR, f12, stats_s);
        if (row.w - gap_l - st_w > VW_MIN_JUMP_W) {
            (void)rect_cut_right(&row, gap_l);
            Rect st_r = rect_cut_right(&row, st_w);
            i32 st_ty = st_r.y + (st_r.h - fm12.line_height) / 2;
            draw_text(c, OS_FONT_REGULAR, f12, st_r.x, st_ty, stats_s, th->muted_text);
            if (top_f.allow_input && ui_region_contains(st_r, inp->mouse_x, inp->mouse_y)) {
                chan_set_tooltip_below(ui, ca, st_r, stats_tip);
            }
        }
    }

    b32 on_board_view = (tab != 0 && cur_entry != 0 && cur_entry->kind == VIEW_CATALOG);
    i32 boards_btn_w = ui_sc(z, VW_SET_W_DP, VW_MIN_SET_W);
    Str sort_lbl = STR_EMPTY;
    Str view_lbl = STR_EMPTY;
    b32 is_classic = 0;
    i32 sort_btn_w = 0;
    i32 view_btn_w = 0;
    i32 mid_btns_w = boards_btn_w;
    if (on_board_view) {
        sort_lbl = str_from_cstr(kSortLabels[i32_clamp(0, (i32)tab->sort_mode, SORT_COUNT - 1)]);
        sort_btn_w = i32_max(ui_sc(z, CHROME_SORT_W_DP, CHROME_MIN_SORT_W),
                             os_text_width(OS_FONT_REGULAR, f12, sort_lbl) + ui_sc(z, CHROME_BTN_PAD_DP, CHROME_MIN_BTN_PAD));
        is_classic = (app->board_view_mode == BOARD_DISP_CLASSIC);
        view_lbl = is_classic ? STR("View: Classic") : STR("View: Catalog");
        view_btn_w = i32_max(ui_sc(z, CHROME_VIEW_W_DP, CHROME_MIN_VIEW_W),
                             os_text_width(OS_FONT_REGULAR, f12, view_lbl) + ui_sc(z, CHROME_BTN_PAD_DP, CHROME_MIN_BTN_PAD));
        mid_btns_w = boards_btn_w + gap_s + sort_btn_w + gap_s + view_btn_w;
    }

    i32 addr_def = ui_sc(z, VW_JUMP_DEF_DP, VW_MIN_JUMP_DEF);
    i32 addr_w = i32_min(addr_def, row.w - mid_btns_w - gap_l * 2);
    if (addr_w >= VW_MIN_JUMP_W) {
        Rect addr_r = rect_cut_left(&row, addr_w);
        b32 was_focused = (app->focus == FOCUS_JUMP);
        if (ui_textbox(&top_f, addr_r, &app->jump_box,
                       STR("https://boards.4chan.org/board/ (Ctrl+L)"), was_focused)) {
            ca->textbox_clicked = 1;
            app_close_popover(app, tab, 0);
            app->focus = FOCUS_JUMP;
            if (!was_focused) textbox_select_all(&app->jump_box);
            *ui->f.needs_redraw = 1;
        } else if (ui_region_contains(addr_r, inp->mouse_x, inp->mouse_y) && inp->btn_pressed[OS_MBTN_RIGHT]) {
            app_open_addr_context_menu(app, inp->mouse_x, inp->mouse_y);
            ca->opened_ctx = 1;
            *ui->f.needs_redraw = 1;
        }
        (void)rect_cut_left(&row, gap_l);
    }

    i32 qb_ty = row.y + (row.h - fm12.line_height) / 2;
    i32 qb_pad = ui_sc(z, VW_QB_PAD_DP, VW_MIN_QB_PAD);
    i32 qb_max_w = row.w - mid_btns_w - qb_pad;
    if (row.w >= mid_btns_w && ui_sc(z, VW_QB_ROOM_DP, VW_MIN_QB_ROOM) < qb_max_w) {
        Rect qb_r = rect_cut_left(&row, qb_max_w);
        i32 open_w = draw_text(c, OS_FONT_REGULAR, f12, qb_r.x, qb_ty, STR("["), th->muted_text);
        (void)rect_cut_left(&qb_r, open_w + ui_sc(z, VW_GAP_XS_DP, 1));
        Str qb_src = str_from_cstr(app->quick_boards);
        isize qp = 0;
        isize drawn_qb = 0;
        while (qp < qb_src.len) {
            while (qp < qb_src.len) {
                char ch = qb_src.data[qp];
                if (ch == ' ' || ch == '\t' || ch == ',' || ch == '/') qp++;
                else break;
            }
            isize qs = qp;
            while (qp < qb_src.len) {
                char ch = qb_src.data[qp];
                if (ch == ' ' || ch == '\t' || ch == ',' || ch == '/') break;
                qp++;
            }
            if (qp <= qs) continue;
            Str tok = str_slice(qb_src, qs, qp);
            if (!str_is_board_code(tok) || tok.len >= BOARD_CODE_CAP) continue;
            if (app->sfw_only && app_is_board_nsfw(app, tok)) continue;

            char code_buf[BOARD_CODE_CAP];
            cstr_copy(code_buf, (isize)sizeof(code_buf), tok);
            i32 cw = os_text_width(OS_FONT_BOLD, f12, tok) + ui_sc(z, VW_GAP_L_DP, VW_MIN_QB_CW);
            if (cw + qb_pad > qb_r.w) break;
            if (drawn_qb > 0) {
                i32 sl_w = draw_text(c, OS_FONT_REGULAR, f12, qb_r.x, qb_ty, STR("/"), th->muted_text);
                (void)rect_cut_left(&qb_r, sl_w);
            }
            b32 is_cur_b = (cur_entry && str_eq_nocase(str_from_cstr(cur_entry->board), tok));
            Rect qr = rect_cut_left(&qb_r, cw);
            UiBtnResult qres = chan_quick_board_link(&top_f, qr, tok, f12, ui_sc(z, VW_GAP_S_DP, VW_MIN_GAP_S),
                                                     qb_ty, is_cur_b, th->subject, th->link, th->quotelink);
            if (qres.hovered && !is_cur_b) app_note_hover_prefetch(app, code_buf, 0, ui->now_sec);
            if (qres.clicked) {
                tab_navigate_catalog(app, app->active_tab, code_buf, 0);
                *ui->f.needs_redraw = 1;
            } else if (qres.middle_clicked) {
                app_create_tab(app, VIEW_CATALOG, code_buf, 0, STR_EMPTY, 0, 0, 1);
                *ui->f.needs_redraw = 1;
            }
            drawn_qb++;
        }
        i32 close_w = draw_text(c, OS_FONT_REGULAR, f12, qb_r.x + ui_sc(z, VW_GAP_XS_DP, 1), qb_ty, STR("]"), th->muted_text);
        (void)rect_cut_left(&qb_r, close_w + ui_sc(z, VW_QB_END_DP, VW_MIN_QB_END));
        row.x = qb_r.x;
        row.w += qb_r.w;
    }

    i32 min_mid_x = nav_w * CHROME_TOP_NAV_COUNT + gap_s * (CHROME_TOP_NAV_COUNT - 1) + gap_l * 2;
    i32 gx = i32_min(row.x, row.x + row.w - mid_btns_w - gap_l);
    if (gx < min_mid_x) gx = min_mid_x;
    Rect mid_r = rect_make(gx, row.y, mid_btns_w, row.h);

    ca->boards_btn = rect_cut_left(&mid_r, boards_btn_w);
    if (ui_button(&top_f, ca->boards_btn, STR("Boards"), f12, 1, app->popover == POP_BOARDS, 0, 0).clicked) {
        app_toggle_popover(app, tab, POP_BOARDS);
        ca->clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_left(&mid_r, gap_s);

    if (on_board_view) {
        ca->sort_btn = rect_cut_left(&mid_r, sort_btn_w);
        UiBtnResult sort_res = ui_button(&top_f, ca->sort_btn, sort_lbl, f12, 1, app->popover == POP_SORT, 0, 0);
        if (sort_res.clicked) {
            app_toggle_popover(app, tab, POP_SORT);
            ca->clicked_chrome_toggle = 1;
            *ui->f.needs_redraw = 1;
        }
        if (sort_res.hovered) chan_set_tooltip_below(ui, ca, ca->sort_btn, STR("Sort order"));
        (void)rect_cut_left(&mid_r, gap_s);

        ca->view_btn = rect_cut_left(&mid_r, view_btn_w);
        UiBtnResult view_res = ui_button(&top_f, ca->view_btn, view_lbl, f12, 1, is_classic, 0, 0);
        if (view_res.clicked) {
            app->board_view_mode = is_classic ? BOARD_DISP_CATALOG : BOARD_DISP_CLASSIC;
            tab->scroll.cur_y = 0.0f;
            tab->scroll.target_y = 0.0f;
            tab->layout_gen++;
            app->config_save_state = CFG_SAVE_IMMEDIATE;
            *ui->f.needs_redraw = 1;
        }
        if (view_res.hovered) {
            chan_set_tooltip_below(ui, ca, ca->view_btn,
                                is_classic ? STR("Board view: Classic (click for Catalog)")
                                           : STR("Board view: Catalog (click for Classic)"));
        }
    } else {
        ca->sort_btn = rect_make(0, 0, 0, 0);
        ca->view_btn = rect_make(0, 0, 0, 0);
    }
    chan_surface_end(c);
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

    static const char *const kWinBtnNames[VW_WIN_BTN_COUNT] = { "min", "max", "close" };
    Rect ctrl = rect_make(x0, 0, i32_max(btn_w * VW_WIN_BTN_COUNT, c->w - x0), bar_h);
    for (i32 bi = 0; bi < VW_WIN_BTN_COUNT; ++bi) {
        Rect hit_r = rect_cut_left(&ctrl, bi == VW_WIN_BTN_COUNT - 1 ? ctrl.w : btn_w);
        Rect vis_r = rect_get_top(hit_r, draw_h);
        b32 hot = chan_win_btn_begin(c, inp, in_win, str_from_cstr(kWinBtnNames[bi]), hit_r);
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
        chan_win_btn_end(c);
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

    Rect bar = rect_make(0, 0, c->w, tabs_h);
    chan_surface_begin(c, CHAN_WT_CHROME_BAR, STR("tab_bar"), bar, UI_WF_NONE);
    draw_rect_fill(c, bar, th->tab_bg);
    draw_rect_fill(c, rect_get_bottom(bar, 1), th->bar_border);

    i32 gap_s = ui_sc(z, VW_GAP_S_DP, VW_MIN_GAP_S);
    i32 gap_m = ui_sc(z, VW_GAP_M_DP, VW_MIN_GAP_M);
    i32 tab_start_x = flush_top ? 0 : gap_m;
    i32 tab_top_pad = flush_top ? 0 : ui_sc(z, VW_TAB_TOP_PAD_DP, VW_MIN_TAB_TOP_PAD);
    i32 win_btn_w = tabs_h;
    i32 win_ctrl_w = custom_chrome ? (win_btn_w * VW_WIN_BTN_COUNT) : 0;
    Rect win_ctrl_r = rect_cut_right(&bar, win_ctrl_w);
    i32 win_ctrl_x0 = win_ctrl_r.x;
    i32 drag_min_w = custom_chrome ? ui_sc(z, VW_WIN_DRAG_MIN_DP, VW_MIN_WIN_DRAG_W) : 0;

    i32 new_tab_w = ui_sc(z, VW_ZPM_W_DP, VW_MIN_ZPM_W);
    i32 tab_x_w = ui_sc(z, VW_TAB_XW_DP, VW_MIN_TAB_XW);
    i32 tab_x_off = ui_sc(z, VW_TAB_XOFF_DP, VW_MIN_TAB_XOFF);
    i32 tab_txt_pad = ui_sc(z, VW_TAB_TPAD_DP, VW_MIN_TAB_TPAD);
    i32 plus_reserve = new_tab_w + gap_m + gap_s;
    i32 tab_area_max = i32_max(0, bar.w - tab_start_x - plus_reserve);
    i32 right_reserve = drag_min_w + new_tab_w + ui_sc(z, VW_TAB_RES_DP, VW_MIN_TAB_RES);
    i32 avail_tabs_w = i32_max(VW_MIN_TAB_W, bar.w - tab_start_x - right_reserve);
    i32 tab_slot_cap = i32_max(VW_MIN_TAB_W, avail_tabs_w / i32_max(1, app->tab_count) - gap_s);
    i32 per_tab_fit = (app->tab_count > 0) ? (tab_area_max / app->tab_count - gap_s) : tab_area_max;
    if (per_tab_fit < tab_slot_cap) {
        tab_slot_cap = i32_max(tab_x_w + gap_s * 2, per_tab_fit);
    }
    i32 tab_max_w = i32_min(ui_sc(z, VW_TAB_CAP_DP, VW_MIN_TAB_CAP), tab_slot_cap);
    i32 tab_min_w = i32_min(ui_sc(z, VW_TAB_MIN_W_DP, VW_MIN_TAB_W), tab_max_w);

    (void)rect_cut_left(&bar, tab_start_x);
    (void)rect_cut_top(&bar, tab_top_pad);
    Rect strip = bar;
    strip.w = i32_min(strip.w, tab_area_max);
    i32 close_tab_idx = IDX_NONE;
    i32 switch_tab_idx = IDX_NONE;

    Rect tab_rects[MAX_TABS];
    mem_zero(tab_rects, sizeof(tab_rects));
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
        Rect tr = rect_cut_left(&strip, tw);
        if (tr.w <= 0) break;
        (void)rect_cut_left(&strip, gap_s);
        tab_rects[ti] = tr;
        b32 is_act = (ti == app->active_tab);
        b32 is_drag_src = (drag_vis && ti == app->dragging_tab_idx);

        Rect tab_in = rect_pad_xy(tr, 0, gap_s);
        (void)rect_cut_right(&tab_in, i32_max(0, tab_x_off - tab_x_w));
        Rect xr = rect_cut_right(&tab_in, tab_x_w);
        xr.h = i32_max(VW_MIN_TAB_X_H, xr.h);
        b32 show_close = (xr.w >= tab_x_w / 2);
        b32 thot = chan_tab_begin(c, inp, ui->f.allow_input, tlabel, tr);
        b32 xhot = show_close && ui->f.allow_input && rect_contains_raw(xr, inp->mouse_x, inp->mouse_y);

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
        if (show_close) {
            i32 x_tw = os_text_width(OS_FONT_BOLD, f12, STR("x"));
            Color x_col = xhot ? th->quotelink : th->muted_text;
            if (is_drag_src) x_col.a = VW_TAB_DRAG_DIM_A;
            (void)chan_tab_close_hit(c, inp, ui->f.allow_input, xr);
            draw_text(c, OS_FONT_BOLD, f12, xr.x + i32_max(1, (xr.w - x_tw) / 2),
                      xr.y + (xr.h - fm12.line_height) / 2,
                      STR("x"), x_col);
            chan_tab_close_end(c);
        }
        chan_tab_end(c);
    }

    i32 plus_x = i32_min(strip.x, i32_max(tab_start_x, win_ctrl_x0 - new_tab_w - gap_m));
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
    chan_surface_end(c);
}
