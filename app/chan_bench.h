#pragma once

/*
 * Optional verification & benchmark harness (compiled only with -DCHANDESK_BENCH).
 * Pure C11 built strictly on base/base_os.h, app/chan_jobs.h, and app/chan_ui.h.
 * Zero libc headers, zero OS headers.
 */

#include "base/base_os.h"
#include "base/base_prof.h"
#include "app/chan_jobs.h"
#include "app/chan_ui.h"

typedef struct {
    f64  cat_ready_t;
    f64  th_ready_t;
    b32  dumped_catalog;
    b32  dumped_thread;
    b32  dumped_hover;
    char log_buf[4096];
    isize log_len;
} BenchState;

static inline void bench_append_log(BenchState *st, const char *fmt, ...) BASE_PRINTF(2, 3);
static inline void bench_append_log(BenchState *st, const char *fmt, ...) {
    if (!st) return;
    StrBuf sb = { (u8 *)st->log_buf, (isize)sizeof(st->log_buf), st->log_len };
    va_list ap;
    va_start(ap, fmt);
    sb_vfmt(&sb, fmt, ap);
    va_end(ap);
    st->log_len = sb.len;
}

static inline void bench_flush_log(const char *bench_dir, const BenchState *st) {
    if (!bench_dir || !bench_dir[0] || !st || st->log_len <= 0) return;
    char p[512];
    cstr_fmt(p, (isize)sizeof(p), "%s/bench.log", bench_dir);
    os_fs_write_file_atomic(p, (const u8 *)st->log_buf, st->log_len);
}

static inline b32 bench_write_ppm(const char *path, const u32 *pixels, i32 w, i32 h) {
    if (!path || !pixels || w <= 0 || h <= 0) return 0;
    char hdr[64];
    isize hlen = cstr_fmt(hdr, (isize)sizeof(hdr), "P6\n%d %d\n255\n", w, h);
    usize rgb_bytes = (usize)w * (usize)h * 3u;
    usize total = (usize)hlen + rgb_bytes;
    u8 *buf = (u8 *)os_mem_alloc(total);
    if (!buf) return 0;

    mem_copy(buf, hdr, (usize)hlen);
    u8 *dst = buf + hlen;
    for (i32 y = 0; y < h; ++y) {
        const u32 *src = pixels + (usize)y * (usize)w;
        for (i32 x = 0; x < w; ++x) {
            u32 p = src[x];
            dst[0] = (u8)((p >> 16) & 0xFFu);
            dst[1] = (u8)((p >> 8)  & 0xFFu);
            dst[2] = (u8)(p & 0xFFu);
            dst += 3;
        }
    }
    b32 ok = os_fs_write_file_atomic(path, buf, (isize)total);
    os_mem_free(buf);
    return ok;
}

/* Returns 1 if a one-shot CLI mode (--verify-img / --verify-vid) handled execution and main should exit. */
static inline b32 bench_handle_cli(int argc, char **argv, const char **out_bench_dir,
                                   b32 *out_startup_only, int *out_exit_code) {
    *out_bench_dir = 0;
    if (out_startup_only) *out_startup_only = 0;
    *out_exit_code = 0;
    const char *verify_img = 0;
    const char *verify_vid = 0;

    for (int i = 1; i < argc; ++i) {
        if (cstr_eq(argv[i], "--verify-dump") && i + 1 < argc) {
            *out_bench_dir = argv[++i];
        } else if (cstr_eq(argv[i], "--startup-trace") && i + 1 < argc) {
            *out_bench_dir = argv[++i];
            if (out_startup_only) *out_startup_only = 1;
        } else if (cstr_eq(argv[i], "--verify-img") && i + 1 < argc) {
            verify_img = argv[++i];
        } else if (cstr_eq(argv[i], "--verify-vid") && i + 1 < argc) {
            verify_vid = argv[++i];
        }
    }

    if (verify_img) {
        u8 *buf = 0;
        isize sz = 0;
        if (!os_fs_read_file(verify_img, MB(64), &buf, &sz) || !buf || sz <= 0) {
            os_mem_free(buf);
            *out_exit_code = 1;
            return 1;
        }
        OS_DecodedImage img = {0};
        b32 ok = os_decode_image(buf, sz, 800, 800, &img);
        os_decoded_image_free(&img);

        OS_DecodedImage bad = {0};
        b32 bad_ok = os_decode_image(buf, isize_min(23, sz), 800, 800, &bad);
        os_decoded_image_free(&bad);
        (void)bad_ok;

        os_mem_free(buf);
        *out_exit_code = ok ? 0 : 1;
        return 1;
    }

    if (verify_vid) {
        char uri[600];
        cstr_fmt(uri, (isize)sizeof(uri), "file://%s", verify_vid);
        OS_VideoHandle vh = os_video_open(uri, 0.5f, 1);
        b32 got_frame = 0;
        b32 sought = 0;
        OS_VideoFrame last = {0};
        f64 deadline = os_now_sec() + 3.0;
        while (os_now_sec() < deadline) {
            b32 nf = 0;
            last = os_video_poll(vh, &nf);
            if (last.ready && !got_frame) {
                got_frame = 1;
                if (last.dur_sec > 0.5) {
                    os_video_seek(vh, last.dur_sec * 0.5, 1);
                    sought = 1;
                }
            } else if (got_frame && (!sought || last.pos_sec > 0.2)) {
                break;
            } else if (last.failed) {
                break;
            }
            f64 step_end = os_now_sec() + 0.025;
            while (os_now_sec() < step_end) {
                os_window_wait_event(25);
            }
        }
        os_video_close(vh);
        *out_exit_code = (last.ready && !last.failed) ? 0 : 1;
        return 1;
    }

    return 0;
}

static inline void bench_step(const char *bench_dir, AppState *app, OS_Input *inp,
                              f64 now, f64 start_t, BenchState *st, b32 *dirty, b32 *animating) {
    BrowserTab *tab = app_cur_tab(app);
    CatalogData *cat = app_find_catalog(app, app->initial_board);
    f64 elapsed = now - start_t;
    i32 fb_w = 0;
    i32 fb_h = 0;
    (void)os_window_pixels(&fb_w, &fb_h);

    if (cat && cat->thread_count > 0 && st->cat_ready_t == 0.0) st->cat_ready_t = now;
    if (tab && tab->has_thread && tab->thread.post_count > 10 && st->th_ready_t == 0.0) st->th_ready_t = now;
    if (!st->dumped_catalog && tab && tab_cur_entry_c(tab) && tab_cur_entry_c(tab)->kind != VIEW_CATALOG) {
        tab_navigate_catalog(app, app->active_tab, app->initial_board, 0);
        *dirty = 1;
        return;
    }

    if (!st->dumped_catalog && st->cat_ready_t > 0.0 && (now - st->cat_ready_t) > 0.9) {
        os_fs_mkdir_p(bench_dir);
        f64 ct0 = os_now_sec();
        for (i32 s = 0; s < 30; ++s) {
            f32 y = (f32)(s * 40);
            tab->scroll.cur_y = y;
            tab->scroll.target_y = y;
            u32 *px = os_window_pixels(&fb_w, &fb_h);
            SwCanvas sc = {0};
            canvas_init(&sc, px, fb_w, fb_h);
            PROF_BEGIN("bench_catalog_frame");
            app_update_and_render(app, inp, &sc, os_now_sec());
            PROF_BEGIN("os_window_present");
            os_window_present();
            PROF_END();
            PROF_END();
        }
        f64 cat_scroll_ms = (os_now_sec() - ct0) * 1000.0;
        tab->scroll.cur_y = 0.0f;
        tab->scroll.target_y = 0.0f;
        u32 *cpx = os_window_pixels(&fb_w, &fb_h);
        SwCanvas csc = {0};
        canvas_init(&csc, cpx, fb_w, fb_h);
        app_update_and_render(app, inp, &csc, os_now_sec());
        char p1[512];
        cstr_fmt(p1, (isize)sizeof(p1), "%s/catalog.ppm", bench_dir);
        bench_write_ppm(p1, csc.pixels, fb_w, fb_h);
        bench_append_log(st, "BENCH catalog_threads=%lld scroll_30_frames_ms=%.2f avg_ms_per_frame=%.2f rss_mb=%.1f\n",
                         (i64)cat->thread_count, cat_scroll_ms, cat_scroll_ms / 30.0, os_rss_mb());
        st->dumped_catalog = 1;

        const Post *best = &cat->threads[0];
        for (isize i = 1; i < cat->thread_count; ++i) {
            if (cat->threads[i].replies > best->replies) best = &cat->threads[i];
        }
        tab_navigate_thread(app, app->active_tab, cat->board, best->no, best->sub, 0);
        *dirty = 1;
    } else if (st->dumped_catalog && !st->dumped_thread && st->th_ready_t > 0.0 && (now - st->th_ready_t) > 0.8) {
        f64 st0 = os_now_sec();
        for (i32 s = 0; s < 30; ++s) {
            f32 y = (f32)(s * 75);
            tab->scroll.cur_y = y;
            tab->scroll.target_y = y;
            u32 *px = os_window_pixels(&fb_w, &fb_h);
            SwCanvas sc = {0};
            canvas_init(&sc, px, fb_w, fb_h);
            PROF_BEGIN("bench_thread_frame");
            app_update_and_render(app, inp, &sc, os_now_sec());
            PROF_BEGIN("os_window_present");
            os_window_present();
            PROF_END();
            PROF_END();
        }
        f64 scroll_ms = (os_now_sec() - st0) * 1000.0;
        CatalogData *cat0 = app_find_catalog(app, app->initial_board);
        isize boards_u = arena_used(&app->boards_arena);
        isize boards_c = arena_capacity(&app->boards_arena);
        isize cat_u = cat0 ? arena_used(&cat0->arena) : 0;
        isize cat_c = cat0 ? arena_capacity(&cat0->arena) : 0;
        isize th_u  = arena_used(&tab->thread.arena);
        isize th_c  = arena_capacity(&tab->thread.arena);
        bench_append_log(st, "MEM sizeof_AppState=%lldKB frame_cap=%lldKB boards=%lld/%lldKB cat=%lld/%lldKB thread=%lld/%lldKB\n",
                         (i64)(sizeof(AppState) / 1024),
                         (i64)(arena_capacity(&app->frame) / 1024),
                         (i64)(boards_u / 1024), (i64)(boards_c / 1024),
                         (i64)(cat_u / 1024), (i64)(cat_c / 1024),
                         (i64)(th_u / 1024), (i64)(th_c / 1024));
        bench_append_log(st, "BENCH thread_posts=%lld scroll_30_frames_ms=%.2f avg_ms_per_frame=%.2f rss_mb=%.1f\n",
                         (i64)tab->thread.post_count, scroll_ms, scroll_ms / 30.0, os_rss_mb());

        const Post *with_bl = 0;
        isize with_bl_idx = -1;
        for (isize i = 1; i < tab->thread.post_count; ++i) {
            if (tab->thread.posts[i].backlink_count >= 1) {
                with_bl = &tab->thread.posts[i];
                with_bl_idx = i;
                break;
            }
        }
        if (with_bl) {
            tab_toggle_inline(app, tab, (u64)(with_bl_idx + 1), with_bl->backlinks[0], 0);
            tab->pending_scroll_post = with_bl->no;
        }
        tab->scroll.cur_y = 0.0f;
        tab->scroll.target_y = 0.0f;
        u32 *px2 = os_window_pixels(&fb_w, &fb_h);
        SwCanvas sc2 = {0};
        canvas_init(&sc2, px2, fb_w, fb_h);
        app_update_and_render(app, inp, &sc2, os_now_sec());
        tab->scroll.cur_y = tab->scroll.target_y;
        app_update_and_render(app, inp, &sc2, os_now_sec());
        char p2[512];
        cstr_fmt(p2, (isize)sizeof(p2), "%s/thread_inline.ppm", bench_dir);
        bench_write_ppm(p2, sc2.pixels, fb_w, fb_h);
        st->dumped_thread = 1;

        const Post *hv = &tab->thread.posts[isize_min(1, tab->thread.post_count - 1)];
        for (isize i = 1; i < tab->thread.post_count; ++i) {
            if (tab->thread.posts[i].backlink_count >= 2 && tab->thread.posts[i].token_count > 0) {
                hv = &tab->thread.posts[i];
                break;
            }
        }
        app->hover_quote.active = 1;
        app->hover_quote.target_no = hv->no;
        app->hover_quote.origin_no = hv->backlink_count > 0 ? hv->backlinks[0] : 0;
        app->hover_quote.anchor_x = fb_w - 60;
        app->hover_quote.anchor_y = 420;
        canvas_init(&sc2, sc2.pixels, fb_w, fb_h);
        draw_quote_hovercard(app, tab, &sc2, rect_make(0, 0, fb_w, fb_h), inp, os_now_sec(), animating);
        char p3[512];
        cstr_fmt(p3, (isize)sizeof(p3), "%s/hovercard.ppm", bench_dir);
        bench_write_ppm(p3, sc2.pixels, fb_w, fb_h);
        st->dumped_hover = 1;

        f64 bt0 = os_now_sec();
        app_go_back(app);
        u32 *px3 = os_window_pixels(&fb_w, &fb_h);
        canvas_init(&sc2, px3, fb_w, fb_h);
        app_update_and_render(app, inp, &sc2, os_now_sec());
        os_window_present();
        f64 back_ms = (os_now_sec() - bt0) * 1000.0;
        bench_append_log(st, "BENCH go_back_ms=%.2f\n", back_ms);
        bench_flush_log(bench_dir, st);
        os_window_request_quit();
    } else if (elapsed > 10.0) {
        os_fs_mkdir_p(bench_dir);
        bench_append_log(st, "BENCH timeout (dumped_catalog=%d dumped_thread=%d dumped_hover=%d)\n",
                         st->dumped_catalog, st->dumped_thread, st->dumped_hover);
        bench_flush_log(bench_dir, st);
        os_window_request_quit();
    }
}
