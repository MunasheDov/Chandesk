#pragma once

/*
 * app/chan_qr.h — 4chan X-Style Floating Quick Reply & Posting Panel (Pure C11).
 * Zero OS headers, zero libc, zero JSON.
 */

#include "app/chan_internal.h"

void qr_shutdown(AppState *app);
void qr_open_for_tab(AppState *app, BrowserTab *tab, const HistoryEntry *cur_entry, b32 focus_comment);
void qr_close(AppState *app);
void qr_toggle(AppState *app, BrowserTab *tab, const HistoryEntry *cur_entry);
void qr_dismiss_warning(AppState *app);
void qr_quote_post(AppState *app, BrowserTab *tab, i64 post_no, f64 now_sec);
b32  qr_poll_events(AppState *app, BrowserTab *tab, const HistoryEntry *cur_entry, f64 now_sec);
b32  qr_handle_input(AppState *app, BrowserTab *tab, const OS_Input *inp, f64 now_sec, b32 *out_needs_redraw);
Rect qr_panel_rect(const AppState *app, i32 win_w, i32 win_h, i32 top_y, i32 status_h);
void draw_qr_panel(ChanUi *ui, BrowserTab *tab, const HistoryEntry *cur_entry, ChromeAnchors *ca);
