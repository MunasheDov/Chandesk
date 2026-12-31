#pragma once

/*
 * app/chan_gallery.h — 4chan X-Style Thread Media Gallery Mode (Pure C11).
 * Zero OS headers, zero libc, zero JSON.
 */

#include "app/chan_internal.h"

i32  gallery_count_media(const BrowserTab *tab);
void gallery_open(AppState *app, BrowserTab *tab, i64 start_post_no, f64 now_sec);
void gallery_close(AppState *app);
void gallery_toggle(AppState *app, BrowserTab *tab, f64 now_sec);
b32  gallery_handle_keys(AppState *app, BrowserTab *tab, const OS_Input *inp, f64 now_sec, b32 *out_needs_redraw);
void gallery_sync_volume(AppState *app, b32 is_muted);
f64  gallery_next_timer_sec(const AppState *app);
void draw_gallery_view(ChanUi *ui, BrowserTab *tab, const HistoryEntry *cur_entry, ChromeAnchors *ca, Rect area);
