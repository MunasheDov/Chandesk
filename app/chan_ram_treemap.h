#pragma once

/*
 * app/chan_ram_treemap.h — Persistent RAM Treemap Floating Panel (FastC Style).
 * Pure C11, zero OS headers, zero libc.
 */

#include "app/chan_internal.h"

void ram_treemap_shutdown(AppState *app);
void ram_treemap_toggle(AppState *app, f64 now_sec);
void ram_treemap_mark_dirty(AppState *app);
f64  ram_treemap_next_refresh_sec(const AppState *app);
Rect ram_treemap_panel_rect(const AppState *app, i32 win_w, i32 win_h, i32 status_h);
void draw_ram_treemap_panel(ChanUi *ui, const ChromeAnchors *ca);
