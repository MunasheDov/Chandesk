#pragma once

/*
 * app/chan_updater_pop.h — Updater Popover with Scrollable Multi-Version Changelog (Pure C11).
 * Included by app/chan_popovers.c. Zero libc, zero OS headers.
 */

enum {
    UPOP_W_MIN          = 260,
    UPOP_BOX_H_MIN      = 110,
    UPOP_BOX_EMPTY_MIN  = 38,
    UPOP_PAD_X_MIN      = 6,
    UPOP_PAD_Y_MIN      = 5,
    UPOP_BOX_PAD_MIN    = 5,
    UPOP_BULLET_IND_MIN = 10,
    UPOP_LINE_GAP_MIN   = 2,
    UPOP_SEC_GAP_MIN    = 6,
    UPOP_BADGE_PAD_MIN  = 4,
    UPOP_SBAR_MIN_W     = 8,
    UPOP_SRC_ROW_MIN    = 16,
    UPOP_GAP_MIN        = 4,
};

static const f32 UPOP_W_DP          = 420.0f;
static const f32 UPOP_BOX_H_DP      = 210.0f;
static const f32 UPOP_BOX_EMPTY_DP  = 44.0f;
static const f32 UPOP_BOX_PAD_DP    = 8.0f;
static const f32 UPOP_BULLET_IND_DP = 12.0f;
static const f32 UPOP_LINE_GAP_DP   = 3.0f;
static const f32 UPOP_SEC_GAP_DP    = 8.0f;
static const f32 UPOP_BADGE_PAD_DP  = 5.0f;
static const f32 UPOP_SBAR_W_DP     = 10.0f;
static const f32 UPOP_SRC_ROW_DP    = 18.0f;
static const f32 UPOP_GAP_DP        = 6.0f;
static const f32 UPOP_WHEEL_STEP    = 44.0f;

static b32 updater_popover_source_visible(const AppState *app) {
    if (!app) return 0;
    if (app->updater_source_open || app->focus == FOCUS_UPDATER_URL) return 1;
    if (app->updater.stage == UPD_STAGE_ERROR) return 1;
    if (app->update_url[0] && !cstr_eq(app->update_url, CHAN_DEFAULT_UPDATE_URL)) return 1;
    return 0;
}

static Rect updater_popover_calc_rect(const AppState *app, i32 win_w, i32 win_h, i32 status_h, f32 z) {
    i32 pad_y   = ui_sc(z, POP_SET_PAD_Y_DP, POP_SET_PAD_Y_MIN);
    i32 hdr_s   = ui_sc(z, POP_SET_HDR_DP, POP_SET_HDR_MIN);
    i32 spd_s   = ui_sc(z, POP_SET_SPD_DP, POP_SET_SPD_MIN);
    i32 btn_h   = ui_sc(z, POP_SET_BTN_H_DP, POP_SET_BTN_MIN_H);
    i32 gap     = ui_sc(z, UPOP_GAP_DP, UPOP_GAP_MIN);
    i32 src_h   = ui_sc(z, UPOP_SRC_ROW_DP, UPOP_SRC_ROW_MIN);
    b32 has_cl  = (app->updater.changelog[0] != 0);
    i32 box_h   = has_cl ? ui_sc(z, UPOP_BOX_H_DP, UPOP_BOX_H_MIN)
                         : ui_sc(z, UPOP_BOX_EMPTY_DP, UPOP_BOX_EMPTY_MIN);
    b32 show_src = updater_popover_source_visible(app);

    i32 total_h = pad_y + hdr_s + spd_s + gap + box_h + gap + src_h +
                  (show_src ? (gap + btn_h) : 0) + gap + btn_h + pad_y;
    i32 pw = i32_min(ui_sc(z, UPOP_W_DP, UPOP_W_MIN), i32_max(UPOP_W_MIN, win_w - POP_EDGE_PAD));
    i32 ph = i32_min(total_h, i32_max(POP_BOARDS_MIN_CL, win_h - status_h - POP_EDGE_PAD));
    i32 px = win_w - pw - POP_CLAMP_MARGIN;
    i32 py = win_h - status_h - ph - POP_UPD_BOT_GAP;
    Rect bounds = rect_make(0, 0, win_w, win_h);
    return rect_clamp_in(rect_make(px, py, pw, ph), bounds, POP_CLAMP_MARGIN);
}

/* Measures or renders markdown changelog lines inside inner_r, returning total content height. */
static i32 updater_changelog_layout(SwCanvas *c, const ThemePalette *th, Str changelog,
                                    const char *cur_ver, i32 f12, i32 f11, f32 z,
                                    Rect inner_r, i32 scroll_px, b32 draw) {
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_BOLD, f11);
    i32 line_step = fm12.line_height + ui_sc(z, UPOP_LINE_GAP_DP, UPOP_LINE_GAP_MIN);
    i32 sec_gap   = ui_sc(z, UPOP_SEC_GAP_DP, UPOP_SEC_GAP_MIN);
    i32 bul_ind   = ui_sc(z, UPOP_BULLET_IND_DP, UPOP_BULLET_IND_MIN);
    i32 badge_pad = ui_sc(z, UPOP_BADGE_PAD_DP, UPOP_BADGE_PAD_MIN);

    i32 y = 0;
    i32 cur_tier = 1; /* 1 = newer than installed, 0 = current, -1 = older */
    b32 saw_newer = 0;
    b32 drew_prev_div = 0;
    b32 first_sec = 1;

    Str rem = changelog;
    while (rem.len > 0) {
        Cut ln = str_cut(rem, '\n');
        rem = ln.ok ? ln.tail : STR_EMPTY;
        Str raw = ln.head;
        if (raw.len > 0 && raw.data[raw.len - 1] == '\r') raw.len--;
        Str line = str_trim(raw);
        if (line.len == 0) continue;

        char ver_buf[UPD_VER_CAP] = {0};
        Str hdr_lbl = STR_EMPTY;
        if (upd_changelog_parse_header(line, ver_buf, &hdr_lbl)) {
            i32 cmp = upd_semver_cmp(ver_buf, cur_ver);
            cur_tier = (cmp > 0) ? 1 : ((cmp == 0) ? 0 : -1);
            if (cur_tier > 0) saw_newer = 1;

            if (!first_sec) {
                y += sec_gap;
                if (saw_newer && cur_tier <= 0 && !drew_prev_div) {
                    drew_prev_div = 1;
                    i32 dy = inner_r.y + y - scroll_px;
                    if (draw && dy >= inner_r.y - 2 && dy <= inner_r.y + inner_r.h + 2) {
                        draw_rect_fill(c, rect_make(inner_r.x, dy, inner_r.w, 1), th->bar_border);
                    }
                    y += sec_gap;
                }
            }
            first_sec = 0;

            i32 dy = inner_r.y + y - scroll_px;
            if (draw && dy + line_step > inner_r.y && dy < inner_r.y + inner_r.h) {
                Color hcol = (cur_tier > 0) ? th->greentext : ((cur_tier == 0) ? th->subject : th->muted_text);
                i32 hw = draw_text(c, OS_FONT_BOLD, f12, inner_r.x, dy, hdr_lbl, hcol);
                if (cur_tier > 0) {
                    Str tag = STR("NEW");
                    i32 tw = os_text_width(OS_FONT_BOLD, f11, tag) + badge_pad * 2;
                    i32 th_b = fm11.line_height + 2;
                    i32 bx = inner_r.x + hw + badge_pad;
                    i32 by = dy + (fm12.line_height - th_b) / 2;
                    if (bx + tw <= inner_r.x + inner_r.w) {
                        draw_rect_fill(c, rect_make(bx, by, tw, th_b), th->accent_bg);
                        draw_text(c, OS_FONT_BOLD, f11, bx + badge_pad, by + 1, tag, th->accent_fg);
                    }
                }
            }
            y += line_step;
            continue;
        }

        b32 is_bullet = (line.len >= 2 && (line.data[0] == '-' || line.data[0] == '*') && line.data[1] == ' ');
        Str body = is_bullet ? str_trim(str_slice(line, 2, line.len)) : line;
        i32 tx = inner_r.x + (is_bullet ? bul_ind : 0);
        i32 wrap_w = i32_max(UPOP_BOX_EMPTY_MIN, inner_r.w - (is_bullet ? bul_ind : 0));
        Color bcol = (cur_tier >= 0) ? th->text : th->muted_text;

        isize pos = 0;
        b32 first_line = 1;
        while (pos < body.len) {
            i32 lw = 0;
            isize end = wrap_next_line(body, pos, OS_FONT_REGULAR, f12, wrap_w, 0, &lw);
            if (end <= pos) break;
            Str seg = str_trim(str_slice(body, pos, end));
            i32 dy = inner_r.y + y - scroll_px;
            if (draw && dy + line_step > inner_r.y && dy < inner_r.y + inner_r.h) {
                if (is_bullet && first_line) {
                    draw_text(c, OS_FONT_BOLD, f12, inner_r.x + 1, dy, STR("•"), th->muted_text);
                }
                if (seg.len > 0) {
                    draw_text(c, OS_FONT_REGULAR, f12, tx, dy, seg, bcol);
                }
            }
            y += line_step;
            first_line = 0;
            pos = end;
        }
    }
    return y;
}

static void draw_updater_popover(ChanUi *ui, UiFrame *puf, ChromeAnchors *ca, Rect pop_rect) {
    AppState *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f14 = ui_font_px(z, app->tw.font_ui_lg);
    i32 pad_x   = ui_sc(z, POP_SET_PAD_X_DP, POP_SET_PAD_X_MIN);
    i32 pad_y   = ui_sc(z, POP_SET_PAD_Y_DP, POP_SET_PAD_Y_MIN);
    i32 hdr_s   = ui_sc(z, POP_SET_HDR_DP, POP_SET_HDR_MIN);
    i32 spd_s   = ui_sc(z, POP_SET_SPD_DP, POP_SET_SPD_MIN);
    i32 btn_h   = ui_sc(z, POP_SET_BTN_H_DP, POP_SET_BTN_MIN_H);
    i32 gap     = ui_sc(z, UPOP_GAP_DP, UPOP_GAP_MIN);
    i32 src_h   = ui_sc(z, UPOP_SRC_ROW_DP, UPOP_SRC_ROW_MIN);
    i32 box_pad = ui_sc(z, UPOP_BOX_PAD_DP, UPOP_BOX_PAD_MIN);
    i32 sbar_w  = ui_sc(z, UPOP_SBAR_W_DP, UPOP_SBAR_MIN_W);

    canvas_push_clip(c, rect_pad(pop_rect, 1));

    Rect body = rect_pad_xy(pop_rect, pad_x, pad_y);
    Rect title_r = rect_cut_top(&body, hdr_s);
    Str title = str_fmt(&app->frame, "ChanDesk v%s", CHAN_VERSION_STR);
    draw_text(c, OS_FONT_BOLD, f14, title_r.x, title_r.y, title, th->subject);

    Str st_txt = STR("Idle");
    Color st_col = th->muted_text;
    switch (app->updater.stage) {
        case UPD_STAGE_CHECKING:      st_txt = STR("Checking…"); break;
        case UPD_STAGE_UP_TO_DATE:    st_txt = STR("Up to date"); st_col = th->greentext; break;
        case UPD_STAGE_AVAILABLE:
            st_txt = str_fmt(&app->frame, "v%s available (%lld KB)", app->updater.available_version,
                             (i64)(app->updater.expected_size / POP_BYTES_PER_KB));
            st_col = th->greentext;
            break;
        case UPD_STAGE_DOWNLOADING:   st_txt = STR("Downloading…"); break;
        case UPD_STAGE_READY_RESTART: st_txt = STR("Ready — Restart to apply"); st_col = th->greentext; break;
        case UPD_STAGE_ERROR:
            st_txt = app->updater.error[0] ? str_from_cstr(app->updater.error) : STR("Update error");
            st_col = th->quotelink;
            break;
        default: break;
    }
    b32 st_bold = (app->updater.stage == UPD_STAGE_AVAILABLE || app->updater.stage == UPD_STAGE_READY_RESTART);
    Rect st_r = rect_cut_top(&body, spd_s);
    draw_text(c, st_bold ? OS_FONT_BOLD : OS_FONT_REGULAR, f12, st_r.x, st_r.y, st_txt, st_col);
    (void)rect_cut_top(&body, gap);

    b32 show_src = updater_popover_source_visible(app);
    Rect act_row = rect_cut_bottom(&body, btn_h);
    (void)rect_cut_bottom(&body, gap);
    Rect url_r = {0};
    if (show_src) {
        url_r = rect_cut_bottom(&body, btn_h);
        (void)rect_cut_bottom(&body, gap);
    }
    Rect src_toggle_r = rect_cut_bottom(&body, src_h);
    (void)rect_cut_bottom(&body, gap);

    Rect box_r = body;
    if (box_r.h < UPOP_BOX_EMPTY_MIN) box_r.h = UPOP_BOX_EMPTY_MIN;
    draw_rect_fill(c, box_r, th->reply_bg);
    draw_rect_outline(c, box_r, th->bar_border, 1);

    Str cl = str_from_cstr(app->updater.changelog);
    if (cl.len > 0) {
        Rect inner = rect_pad(box_r, box_pad);
        if (inner.w < UPOP_BOX_EMPTY_MIN) inner.w = UPOP_BOX_EMPTY_MIN;
        if (inner.h < 1) inner.h = 1;
        i32 content_h = updater_changelog_layout(c, th, cl, CHAN_VERSION_STR, f12, f11, z, inner, 0, 0);
        b32 need_sb = (content_h > inner.h);
        if (need_sb) {
            (void)rect_cut_right(&inner, sbar_w + 2);
            if (inner.w < UPOP_BOX_EMPTY_MIN) inner.w = UPOP_BOX_EMPTY_MIN;
            content_h = updater_changelog_layout(c, th, cl, CHAN_VERSION_STR, f12, f11, z, inner, 0, 0);
        }
        f32 max_s = f32_max(0.0f, (f32)(content_h - inner.h));
        if (puf->allow_input && inp->scroll_y != 0.0f && rect_contains(box_r, inp->mouse_x, inp->mouse_y)) {
            app->updater_pop_scroll.target_y = f32_clamp(0.0f,
                app->updater_pop_scroll.target_y + inp->scroll_y * UPOP_WHEEL_STEP * app_effective_scroll_mult(app),
                max_s);
        }
        if (smooth_scroll_step(&app->updater_pop_scroll, max_s, ui->f.dt, app->scroll_smooth)) {
            *ui->f.needs_redraw = 1;
        }
        i32 sc_px = (i32)(app->updater_pop_scroll.cur_y + 0.5f);
        canvas_push_clip(c, inner);
        (void)updater_changelog_layout(c, th, cl, CHAN_VERSION_STR, f12, f11, z, inner, sc_px, 1);
        canvas_pop_clip(c);
        if (need_sb) {
            Rect sbr = rect_get_right(rect_pad(box_r, 1), sbar_w);
            ui_scrollbar(puf, sbr, (f32)content_h, (f32)inner.h, &app->updater_pop_scroll);
        }
    } else {
        Str fallback = (app->updater.stage == UPD_STAGE_CHECKING)
                           ? STR("Checking for release notes…")
                           : (app->updater.notes[0] ? str_from_cstr(app->updater.notes)
                                                    : STR("No changelog available."));
        Rect inner = rect_pad(box_r, box_pad);
        if (inner.w < 1) inner.w = 1;
        if (inner.h < 1) inner.h = 1;
        canvas_push_clip(c, inner);
        draw_text(c, OS_FONT_REGULAR, f12, inner.x, inner.y, fallback, th->muted_text);
        canvas_pop_clip(c);
    }

    b32 src_hot = puf->allow_input && rect_contains(src_toggle_r, inp->mouse_x, inp->mouse_y);
    if (src_hot) {
        *ui->f.cursor = OS_CURSOR_HAND;
        if (inp->btn_pressed[OS_MBTN_LEFT]) {
            app->updater_source_open = !app->updater_source_open;
            if (!app->updater_source_open && app->focus == FOCUS_UPDATER_URL) app->focus = FOCUS_NONE;
            *ui->f.needs_redraw = 1;
        }
    }
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    Str src_lbl = show_src ? STR("▾ Update source") : STR("▸ Update source");
    draw_text(c, OS_FONT_REGULAR, f12, src_toggle_r.x, src_toggle_r.y + (src_toggle_r.h - fm12.line_height) / 2,
              src_lbl, src_hot ? th->text : th->muted_text);

    if (show_src) {
        if (ui_textbox(puf, url_r, &app->updater_url_box,
                       STR("https://…/manifest.ini or /path/to/dir"),
                       app->focus == FOCUS_UPDATER_URL)) {
            ca->textbox_clicked = 1;
            app->focus = FOCUS_UPDATER_URL;
            *ui->f.needs_redraw = 1;
        }
    }

    i32 btn_w = ui_sc(z, POP_UPD_BTN_W_DP, POP_UPD_BTN_MIN_W);
    b32 busy = (app->updater.stage == UPD_STAGE_CHECKING || app->updater.stage == UPD_STAGE_DOWNLOADING);
    Rect check_r = rect_cut_left(&act_row, btn_w);
    if (ui_button(puf, check_r, STR("Check Now"), f12, !busy, 0, 0, 0).clicked) {
        const char *ref = app->update_url[0] ? app->update_url : CHAN_DEFAULT_UPDATE_URL;
        chan_updater_check_async(ref, CHAN_VERSION_STR);
        *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_left(&act_row, gap);
    if (app->updater.stage == UPD_STAGE_AVAILABLE) {
        if (ui_button(puf, act_row, STR("Download & Stage"), f12, 1, 0, 1, 0).clicked) {
            chan_updater_download_async(app->updater.download_url, app->updater.expected_sha256,
                                        app->updater.available_version, app->updater.expected_size);
            *ui->f.needs_redraw = 1;
        }
    } else if (app->updater.stage == UPD_STAGE_READY_RESTART) {
        if (ui_button(puf, act_row, STR("Restart Now"), f12, 1, 0, 1, 0).clicked) {
            app_save_config(app);
            os_self_replace_and_restart(app->updater.staged_path);
        }
    }
    canvas_pop_clip(c);
}
