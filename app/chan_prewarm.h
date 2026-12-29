#pragma once

/*
 * app/chan_prewarm.h — Incremental idle pre-warming of neighboring zoom levels.
 */

#include "app/chan_ui.h"

enum {
    PREWARM_BUDGET_PER_STEP = 12,
    PREWARM_NEIGHBOR_COUNT  = 4,
    PREWARM_BASE_PX_12      = 12,
    PREWARM_BASE_PX_13      = 13,
    PREWARM_BASE_PX_14      = 14,
    PREWARM_MIN_PX          = 8,
    PREWARM_MAX_PX          = 72,
    PREWARM_DOUBLE_STEP     = 2,
};

static const f32 kPrewarmZoomEps = 0.001f;
static const f32 kPrewarmRoundHalf = 0.5f;
static const f64 kPrewarmIdleDelaySec = 0.25;
enum {
    PREWARM_IDLE_WAIT_MS = 16,
};

static inline i32 app_prewarm_scale_px(f32 base_px, f32 z) {
    i32 px = (i32)(base_px * z + kPrewarmRoundHalf);
    return i32_clamp(PREWARM_MIN_PX, px, PREWARM_MAX_PX);
}

static inline b32 app_prewarm_zoom_level(const AppState *app, f32 z) {
    i32 base_txt = (app->font_size > 0) ? app->font_size : CHAN_DEFAULT_FONT_SIZE;
    i32 text_px = app_prewarm_scale_px((f32)base_txt, z);
    i32 f12     = app_prewarm_scale_px((f32)PREWARM_BASE_PX_12, z);
    i32 f13     = app_prewarm_scale_px((f32)PREWARM_BASE_PX_13, z);
    i32 f14     = app_prewarm_scale_px((f32)PREWARM_BASE_PX_14, z);

    if (os_font_prewarm_step(OS_FONT_REGULAR, text_px, PREWARM_BUDGET_PER_STEP)) return 1;
    if (os_font_prewarm_step(OS_FONT_BOLD,    text_px, PREWARM_BUDGET_PER_STEP)) return 1;
    if (os_font_prewarm_step(OS_FONT_MONO,    i32_max(PREWARM_MIN_PX, text_px - 1), PREWARM_BUDGET_PER_STEP)) return 1;
    if (os_font_prewarm_step(OS_FONT_REGULAR, f12,     PREWARM_BUDGET_PER_STEP)) return 1;
    if (os_font_prewarm_step(OS_FONT_BOLD,    f12,     PREWARM_BUDGET_PER_STEP)) return 1;
    if (os_font_prewarm_step(OS_FONT_REGULAR, f13,     PREWARM_BUDGET_PER_STEP)) return 1;
    if (os_font_prewarm_step(OS_FONT_BOLD,    f14,     PREWARM_BUDGET_PER_STEP)) return 1;
    return 0;
}

/* Pre-warms up to PREWARM_BUDGET_PER_STEP glyphs for the 4 neighboring zoom levels.
 * Returns 1 if more glyphs remain, 0 when all 4 neighbors are warm. */
static inline b32 app_idle_prewarm_zoom_step(const AppState *app) {
    if (!app) return 0;
    f32 z = app->zoom;
    f32 step = app->tw.zoom_step;
    f32 zmin = app->tw.zoom_min;
    f32 zmax = app->tw.zoom_max;
    f32 targets[PREWARM_NEIGHBOR_COUNT] = {
        f32_clamp(zmin, z + step, zmax),
        f32_clamp(zmin, z - step, zmax),
        f32_clamp(zmin, z + step * (f32)PREWARM_DOUBLE_STEP, zmax),
        f32_clamp(zmin, z - step * (f32)PREWARM_DOUBLE_STEP, zmax),
    };
    for (i32 i = 0; i < PREWARM_NEIGHBOR_COUNT; ++i) {
        f32 tz = targets[i];
        if (f32_abs(tz - z) < kPrewarmZoomEps) continue;
        b32 dup = 0;
        for (i32 j = 0; j < i; ++j) {
            if (f32_abs(targets[j] - tz) < kPrewarmZoomEps) {
                dup = 1;
                break;
            }
        }
        if (dup) continue;
        if (app_prewarm_zoom_level(app, tz)) return 1;
    }
    return 0;
}
