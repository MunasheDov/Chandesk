/*
 * Shared Cross-Platform ChanDesk Entry Point (Pure C11).
 *
 * Uses the platform layer's OS_LoopConfig / os_loop_step for display VSync pacing
 * while animating, visibility-based background pause, and true 0-wakeup idle sleep.
 */

#define BASE_PROF_IMPLEMENTATION
#include "base/base_os.h"
#include "base/base_prof.h"
#include "app/chan_jobs.h"
#include "app/chan_ui.h"
#include "app/chan_prewarm.h"
#ifndef _WIN32
#include "gen/icon_data.h"
#endif

#ifdef CHANDESK_BENCH
#include "app/chan_bench.h"
#endif

extern b32 chan_jobs_take_wakeup(void);

static f64 chan_next_timer_deadline(const AppState *app) {
    f64 next_t = 0.0;
    if (app->config_save_state == CFG_SAVE_DEBOUNCED && app->config_save_at > 0.0) {
        next_t = app->config_save_at;
    }
    for (i32 i = 0; i < app->tab_count; ++i) {
        const BrowserTab *t = &app->tabs[i];
        f64 r_at = 0.0;
        if (tab_needs_bg_hydrate(t)) {
            r_at = (app->last_api_req_t > 0.0)
                       ? (app->last_api_req_t + app->tw.api_min_interval_sec)
                       : (app->last_time_sec + app->tw.api_min_interval_sec);
        } else if (tab_can_auto_refresh(t)) {
            r_at = (t->next_auto_refresh_t > 0.0)
                       ? t->next_auto_refresh_t
                       : (app->last_time_sec + tab_auto_refresh_interval(app, i));
        } else {
            continue;
        }
        if (app->last_api_req_t > 0.0 && app->last_api_req_t + app->tw.api_min_interval_sec > r_at) {
            r_at = app->last_api_req_t + app->tw.api_min_interval_sec;
        }
        if (r_at > 0.0 && (next_t <= 0.0 || r_at < next_t)) {
            next_t = r_at;
        }
    }
    if (!app->prune_done && app->prune_at_sec > 0.0) {
        if (next_t <= 0.0 || app->prune_at_sec < next_t) {
            next_t = app->prune_at_sec;
        }
    }
    if (app->mem_trim_at_sec > 0.0) {
        if (next_t <= 0.0 || app->mem_trim_at_sec < next_t) {
            next_t = app->mem_trim_at_sec;
        }
    }
    if (app->boards_refresh_pending) {
        f64 b_at = app->boards_refresh_at_sec;
        if (app->last_api_req_t > 0.0 && app->last_api_req_t + app->tw.api_min_interval_sec > b_at) {
            b_at = app->last_api_req_t + app->tw.api_min_interval_sec;
        }
        if (b_at > 0.0 && (next_t <= 0.0 || b_at < next_t)) {
            next_t = b_at;
        }
    }
    if (app->hover_pref_state == HOVER_PREF_ARMED) {
        f64 pref_at = app->hover_pref_since + app->tw.hover_prefetch_sec;
        if (app->last_api_req_t > 0.0 && app->last_api_req_t + app->tw.api_min_interval_sec > pref_at) {
            pref_at = app->last_api_req_t + app->tw.api_min_interval_sec;
        }
        if (next_t <= 0.0 || pref_at < next_t) {
            next_t = pref_at;
        }
    }
    if (app->page_cat_pending_board[0]) {
        f64 p_at = app->last_api_req_t + app->tw.api_min_interval_sec;
        if (next_t <= 0.0 || p_at < next_t) next_t = p_at;
    }
    ChanNetStats stats = chan_net_stats();
    f64 now = app->last_time_sec;
    if (stats.active || stats.api_until > now || stats.cdn_until > now || stats.other_until > now ||
        app->cdn_rate_limit_until > now) {
        if (next_t <= 0.0 || now + 1.0 < next_t) next_t = now + 1.0;
    }
    f64 ram_at = app_ram_treemap_next_refresh_sec(app);
    if (ram_at > 0.0 && (next_t <= 0.0 || ram_at < next_t)) {
        next_t = ram_at;
    }
    f64 gal_at = app_gallery_next_timer_sec(app);
    if (gal_at > 0.0 && (next_t <= 0.0 || gal_at < next_t)) {
        next_t = gal_at;
    }
    f64 qr_at = app_qr_next_timer_sec(app);
    if (qr_at > 0.0 && (next_t <= 0.0 || qr_at < next_t)) {
        next_t = qr_at;
    }
    return next_t;
}

static i32 chan_run_app(const char *bench_dir, b32 startup_only, b32 scroll_bench, b32 live_trace, b32 vid_bench) {
    char exe_dir[PATH_CAP];
    exe_dir[0] = 0;
    os_get_app_dir(OS_DIR_EXE, "chandesk", exe_dir, (isize)sizeof(exe_dir));

    if (bench_dir) {
        os_fs_mkdir_p(bench_dir);
        char spall_path[PATH_CAP];
        cstr_fmt(spall_path, (isize)sizeof(spall_path), "%s/trace.spall", bench_dir);
        prof_init(spall_path, "chandesk", "Main");
    }

    PROF_BEGIN("startup_total");
    PROF_BEGIN("os_font_init");
    os_font_init(exe_dir);
    PROF_END();
    PROF_BEGIN("chan_jobs_init");
    chan_jobs_init();
    PROF_END();

    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    if (!app) {
        chan_jobs_shutdown();
        os_font_shutdown();
        return 1;
    }
    PROF_BEGIN("app_init");
    app_init(app);
    PROF_END();

    i32 init_w = app->saved_win.w > 0 ? app->saved_win.w : app->tw.default_win_w;
    i32 init_h = app->saved_win.h > 0 ? app->saved_win.h : app->tw.default_win_h;
    os_window_set_initial_placement(&app->saved_win);
    os_window_set_custom_chrome(1);
    app_sync_frame_theme(app, app_theme(app));
    PROF_BEGIN("os_window_init");
    b32 win_ok = os_window_init(init_w, init_h, "ChanDesk");
    PROF_END();
    PROF_END(); /* startup_total */
    if (!win_ok) {
        OS_WindowPlacement final_wp = {0};
    if (os_window_get_placement(&final_wp)) {
        app->saved_win = final_wp;
    }
    app_shutdown(app);
        chan_jobs_shutdown();
        os_font_shutdown();
        os_mem_free(app);
        return 1;
    }
#ifndef _WIN32
    os_set_window_icon(kChanWindowIcons, countof(kChanWindowIcons));
#endif
    os_font_refresh_screen_info();

    i32 fb_w = 0;
    i32 fb_h = 0;
    (void)os_window_pixels(&fb_w, &fb_h);

    OS_Input inp = {0};
    inp.win_w = fb_w;
    inp.win_h = fb_h;
    inp.focused = 1;
    inp.visible = 1;
    inp.mouse_in_window = 1;
    inp.refresh_hz = os_window_refresh_hz();

    /* Default desktop policy: VSync when animating, visibility-based pause, 0-wakeup idle */
    OS_LoopConfig loop_cfg = {0};
    if (bench_dir && !startup_only && !scroll_bench && !live_trace && !vid_bench) {
        loop_cfg.mode = OS_LOOP_UNCAPPED;
        loop_cfg.bg_policy = OS_BG_ALWAYS_RUN;
        loop_cfg.no_vsync = 1;
    } else if (scroll_bench || live_trace || vid_bench) {
        loop_cfg.bg_policy = OS_BG_ALWAYS_RUN;
    }
    OS_Loop loop = {0};
    loop.dirty = 1;
    b32 prewarm_pending = 1;
    f32 prev_zoom = app->zoom;
    f64 last_activity_t = os_now_sec();

#ifdef CHANDESK_BENCH
    static const f64 kBenchStartupSec = 1.8;
    f64 start_t = os_now_sec();
    BenchState bench = {0};
    VidHoverBench vid_bench_st = {0};
#endif

    while (!os_window_should_close()) {
        f64 now = 0.0;
        f64 next_timer = chan_next_timer_deadline(app);
        loop_cfg.max_wait_ms = (prewarm_pending && !loop.animating) ? PREWARM_IDLE_WAIT_MS : 0;
#ifdef CHANDESK_BENCH
        if (startup_only) {
            f64 stop_at = start_t + kBenchStartupSec;
            if (next_timer <= 0.0 || stop_at < next_timer) next_timer = stop_at;
        }
#endif
#ifdef CHANDESK_BENCH
        if (scroll_bench) {
            loop_cfg.max_wait_ms = bench_scroll_wait_ms(&bench, os_now_sec());
        } else if (vid_bench) {
            loop_cfg.max_wait_ms = VHB_WAIT_MS;
        }
#endif
        b32 woke = chan_jobs_take_wakeup();
        if (woke && app->scroll_blit.had_pending_media) {
            scroll_blit_invalidate_cache(&app->scroll_blit);
        }
        OS_StepAction act = os_loop_step(&loop, &loop_cfg, &inp, woke, next_timer, &now);
        if (os_window_should_close()) break;

#ifdef CHANDESK_BENCH
        if (scroll_bench) {
            bench_scroll_pre_render(app, &inp, now, start_t, &bench, &loop.dirty);
            if (loop.dirty && act != OS_STEP_RENDER) {
                act = OS_STEP_RENDER;
                loop.dirty = 0;
            }
        } else if (vid_bench) {
            bench_vid_pre_render(app, &inp, now, start_t, &bench, &vid_bench_st, &loop.dirty);
            if (loop.dirty && act != OS_STEP_RENDER) {
                act = OS_STEP_RENDER;
                loop.dirty = 0;
            }
        }
#endif

        if (act == OS_STEP_RENDER) {
            last_activity_t = now;
            f64 frame_t0 = os_now_sec();
            u32 *pixels = os_window_pixels(&fb_w, &fb_h);
            if (pixels && fb_w > 0 && fb_h > 0) {
                PROF_BEGIN("frame_total");
                SwCanvas canvas = {0};
                canvas_init(&canvas, pixels, fb_w, fb_h);
                loop.animating = app_update_and_render(app, &inp, &canvas, now);
                PROF_BEGIN("os_window_present");
                os_window_present();
                PROF_END();
                chan_image_flush_retired();
                if (f32_abs(app->zoom - prev_zoom) >= kPrewarmZoomEps) {
                    prev_zoom = app->zoom;
                    prewarm_pending = 1;
                }
                PROF_END();
#ifdef CHANDESK_BENCH
                if (scroll_bench) {
                    bench_scroll_post_render(bench_dir, app, frame_t0, os_now_sec(), start_t, &bench);
                } else if (vid_bench) {
                    bench_vid_post_render(bench_dir, app, pixels, fb_w, fb_h, frame_t0, os_now_sec(),
                                          start_t, &bench, &vid_bench_st);
                }
#endif
            }
            (void)frame_t0;
        } else if (act == OS_STEP_TIMER_ONLY) {
            app->last_time_sec = now;
            if (app_poll_http(app, now)) loop.dirty = 1;
            if (chan_updater_poll(&app->updater)) loop.dirty = 1;
            app_tick_auto_refresh(app, now);
            if (app->config_save_state == CFG_SAVE_DEBOUNCED && app->config_save_at > 0.0 && now >= app->config_save_at) {
                app_save_config(app);
                app->config_save_state = CFG_SAVE_CLEAN;
                app->config_save_at = 0.0;
            }
            if ((!app->prune_done && app->prune_at_sec > 0.0 && now >= app->prune_at_sec) ||
                (app->mem_trim_at_sec > 0.0 && now >= app->mem_trim_at_sec) ||
                app->page_cat_pending_board[0] ||
                app->boards_refresh_pending ||
                app->hover_pref_state == HOVER_PREF_ARMED) {
                app_tick_background_tasks(app, now);
            }
            ChanNetStats stats = chan_net_stats();
            if (stats.active || stats.api_until > now || stats.cdn_until > now || stats.other_until > now ||
                app->cdn_rate_limit_until > now || app_qr_next_timer_sec(app) > 0.0) {
                loop.dirty = 1;
            }
        } else if (prewarm_pending && !loop.animating && !loop.dirty &&
                   (now - last_activity_t) >= kPrewarmIdleDelaySec) {
            prewarm_pending = app_idle_prewarm_zoom_step(app);
        }

#ifdef CHANDESK_BENCH
        if (bench_dir && startup_only) {
            if (now - start_t >= kBenchStartupSec) {
                os_window_request_quit();
            }
        } else if (bench_dir && !scroll_bench && !live_trace && !vid_bench) {
            bench_step(bench_dir, app, &inp, now, start_t, &bench, &loop.dirty, &loop.animating);
        }
#endif
    }

    OS_WindowPlacement final_wp = {0};
    if (os_window_get_placement(&final_wp)) {
        app->saved_win = final_wp;
    }
    app_shutdown(app);
    chan_jobs_shutdown();
    prof_shutdown();
    os_font_shutdown();
    os_window_shutdown();
    os_mem_free(app);
    os_scratch_release();
    return 0;
}

#ifdef _WIN32
void __stdcall ExitProcess(u32 exit_code);

void WinMainCRTStartup(void) {
    i32 rc = chan_run_app(0, 0, 0, 0, 0);
    ExitProcess((u32)rc);
}
#else
int main(int argc, char **argv) {
    const char *bench_dir = 0;
    b32 startup_only = 0;
    b32 scroll_bench = 0;
    b32 live_trace = 0;
    b32 vid_bench = 0;
#ifdef CHANDESK_BENCH
    int cli_rc = 0;
    if (bench_handle_cli(argc, argv, &bench_dir, &startup_only, &scroll_bench, &live_trace, &vid_bench, &cli_rc)) {
        return cli_rc;
    }
#else
    (void)argc;
    (void)argv;
#endif
    return (int)chan_run_app(bench_dir, startup_only, scroll_bench, live_trace, vid_bench);
}
#endif
