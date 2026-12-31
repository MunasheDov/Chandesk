#pragma once

/*
 * app/chan_qr_warn.h — Quick Reply "Not Working" Warning Overlay & Browser Fallback (Pure C11).
 * Included by app/chan_qr.c. Zero OS headers, zero libc.
 */

enum {
    QR_WARN_SCRIM_ALPHA = 148,
    QR_WARN_CARD_PAD    = 12,
    QR_WARN_CARD_MIN_H  = 148,
    QR_WARN_BTN_GAP     = 8,
    QR_WARN_BTN_PAD     = 18,
    QR_WARN_LINE_GAP    = 4,
    QR_WARN_DIM_COUNT   = 4,
};

static void qr_open_in_browser(QuickReplyState *qr) {
    if (!qr || !qr->board[0]) return;
    if (qr->comment_area.len > 0) {
        os_clipboard_set(textarea_str(&qr->comment_area));
    }
    char url[URL_CAP];
    if (qr->thread_no > 0) {
        cstr_fmt(url, (isize)sizeof(url), "https://boards.4chan.org/%s/thread/%lld", qr->board, qr->thread_no);
    } else {
        cstr_fmt(url, (isize)sizeof(url), "https://boards.4chan.org/%s/", qr->board);
    }
    os_open_url(url);
    qr_set_status(qr, 0, qr->comment_area.len > 0 ? "Copied draft & opened browser" : "Opened in browser");
}

static void qr_draw_warning_overlay(ChanUi *ui, QuickReplyState *qr, UiFrame *qf,
                                    Rect body, i32 f11, i32 f12, i32 gap, i32 row_h) {
    AppState *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);

    /* Non-interactive dimmed field outlines behind the overlay so the reply box silhouette is visible */
    Rect skel = body;
    for (i32 i = 0; i < QR_WARN_DIM_COUNT && skel.h > row_h; ++i) {
        i32 sh = (i == 1) ? i32_min(skel.h, row_h * QR_WARN_DIM_COUNT) : row_h;
        Rect sr = rect_cut_top(&skel, sh);
        draw_rect_fill(c, sr, th->input_bg);
        draw_rect_outline(c, sr, th->bar_border, 1);
        if (skel.h > gap) (void)rect_cut_top(&skel, gap);
    }

    /* Translucent scrim over the reply box body */
    draw_rect_fill(c, body, rgba(0, 0, 0, QR_WARN_SCRIM_ALPHA));

    /* Centered warning card */
    i32 card_w = i32_max(1, body.w - QR_WARN_CARD_PAD * 2);
    i32 card_h = i32_min(body.h - QR_WARN_CARD_PAD * 2,
                         i32_max(QR_WARN_CARD_MIN_H,
                                 QR_WARN_CARD_PAD * 2 + fm12.line_height +
                                 fm11.line_height * QR_WARN_LINE_GAP + row_h + QR_WARN_BTN_GAP * 2));
    Rect card = rect_make(body.x + (body.w - card_w) / 2,
                          body.y + i32_max(0, (body.h - card_h) / 2),
                          card_w, i32_max(row_h * 2, card_h));
    draw_rect_fill(c, card, th->bar_bg);
    draw_rect_outline(c, card, th->capcode, 2);

    Rect inner = rect_pad(card, QR_WARN_CARD_PAD);
    Rect btn_row = rect_cut_bottom(&inner, row_h);

    Str hdr_s = STR("Posting Not Working");
    Str msg1  = STR("Posting is not working at this time.");
    Str msg2  = STR("4chan / Cloudflare blocks native CAPTCHA");
    Str msg3  = STR("and post requests. Use your browser instead.");

    canvas_push_clip(c, inner);
    i32 ty = inner.y;
    i32 hw = os_text_width(OS_FONT_BOLD, f12, hdr_s);
    draw_text(c, OS_FONT_BOLD, f12, inner.x + i32_max(0, (inner.w - hw) / 2), ty, hdr_s, th->capcode);
    ty += fm12.line_height + QR_WARN_BTN_GAP;

    i32 w1 = os_text_width(OS_FONT_REGULAR, f11, msg1);
    draw_text(c, OS_FONT_REGULAR, f11, inner.x + i32_max(0, (inner.w - w1) / 2), ty, msg1, th->text);
    ty += fm11.line_height + QR_WARN_LINE_GAP;

    i32 w2 = os_text_width(OS_FONT_REGULAR, f11, msg2);
    draw_text(c, OS_FONT_REGULAR, f11, inner.x + i32_max(0, (inner.w - w2) / 2), ty, msg2, th->muted_text);
    ty += fm11.line_height + 2;

    i32 w3 = os_text_width(OS_FONT_REGULAR, f11, msg3);
    draw_text(c, OS_FONT_REGULAR, f11, inner.x + i32_max(0, (inner.w - w3) / 2), ty, msg3, th->muted_text);
    canvas_pop_clip(c);

    Str open_lbl = STR("Open in Browser");
    Str dism_lbl = STR("Dismiss");
    i32 open_w = os_text_width(OS_FONT_BOLD, f11, open_lbl) + QR_WARN_BTN_PAD;
    i32 dism_w = os_text_width(OS_FONT_REGULAR, f11, dism_lbl) + QR_WARN_BTN_PAD;
    i32 tot_w = open_w + QR_WARN_BTN_GAP + dism_w;
    i32 bx = btn_row.x + i32_max(0, (btn_row.w - tot_w) / 2);
    Rect open_r = rect_make(bx, btn_row.y, i32_min(open_w, btn_row.w), btn_row.h);
    Rect dism_r = rect_make(open_r.x + open_r.w + QR_WARN_BTN_GAP, btn_row.y,
                            i32_max(0, i32_min(dism_w, btn_row.x + btn_row.w - (open_r.x + open_r.w + QR_WARN_BTN_GAP))),
                            btn_row.h);

    if (ui_button(qf, open_r, open_lbl, f11, qr->board[0] != 0, 0, 1, 0).clicked) {
        qr_open_in_browser(qr);
        *ui->f.needs_redraw = 1;
    }
    if (dism_r.w > QR_WARN_BTN_GAP && ui_button(qf, dism_r, dism_lbl, f11, 1, 0, 0, 0).clicked) {
        qr->warn_dismissed = 1;
        app->focus = FOCUS_QR_COMMENT;
        qr->just_focused = 1;
        *ui->f.needs_redraw = 1;
    }
}
