#pragma once

/*
 * Video Hover Latency & Per-Frame Screenshot Benchmark (--video-hover-bench <dir>).
 * Compiled ONLY under -DCHANDESK_BENCH=1. Included from app/chan_bench.h.
 * Pure C11, zero libc headers, zero OS headers.
 */

enum {
    VHB_MAX_FRAMES      = 48,
    VHB_READY_STOP_CNT  = 3,
    VHB_MAX_PROBE_STEPS = 8,
    VHB_PROBE_STEP_PX   = 24,
    VHB_OP_X            = 84,
    VHB_REPLY_X         = 92,
    VHB_BASE_Y_OFF      = 88,
    VHB_WAIT_MS         = 4,
    VHB_PATH_CAP        = 600,
    VHB_URL_CAP         = 512,
    VHB_IDLE_MOUSE_XY   = 10,
};

static const f64 VHB_THUMB_SETTLE_SEC  = 1.2;
static const f64 VHB_CACHE_WAIT_SEC    = 6.0;
static const f64 VHB_PASS_TIMEOUT_SEC  = 8.0;
static const f64 VHB_TOTAL_TIMEOUT_SEC = 30.0;
static const f64 VHB_MS_PER_SEC        = 1000.0;

typedef struct {
    u32 *pixels;
    i32  w;
    i32  h;
    f64  t_ms;
    f64  work_ms;
    b32  hm_active;
    b32  vid_ready;
    i32  vid_w;
    i32  vid_h;
    f64  vid_pos;
} VhbFrameSnap;

typedef u8 VhbStage;
enum {
    VHB_ST_NAV_WSG     = 0,
    VHB_ST_WAIT_CAT    = 1,
    VHB_ST_WAIT_THREAD = 2,
    VHB_ST_SETTLE      = 3,
    VHB_ST_COLD_HOVER  = 4,
    VHB_ST_WAIT_CACHE  = 5,
    VHB_ST_COOLDOWN    = 6,
    VHB_ST_WARM_HOVER  = 7,
    VHB_ST_DONE        = 8,
};

typedef struct {
    VhbStage     stage;
    f64          stage_t;
    f64          hover_t0;
    i64          thread_no;
    i64          post_no;
    isize        post_idx;
    char         webm_url[VHB_URL_CAP];
    char         cache_path[VHB_PATH_CAP];
    i32          target_x;
    i32          target_y;
    i32          probe_step;
    i32          cooldown_frames;
    i32          ready_frames;
    VhbFrameSnap cold[VHB_MAX_FRAMES];
    i32          cold_count;
    VhbFrameSnap warm[VHB_MAX_FRAMES];
    i32          warm_count;
} VidHoverBench;

static inline void vhb_free_snaps(VhbFrameSnap *arr, i32 count) {
    for (i32 i = 0; i < count; ++i) {
        os_mem_free(arr[i].pixels);
        arr[i].pixels = 0;
    }
}

static inline void vhb_save_snaps(const char *dir, const char *prefix,
                                  const VhbFrameSnap *arr, i32 count, BenchState *st) {
    for (i32 i = 0; i < count; ++i) {
        const VhbFrameSnap *f = &arr[i];
        bench_append_log(st, "  %s_f%03d t=%7.2fms work=%5.2fms hm=%d ready=%d vid=%dx%d pos=%.3fs\n",
                         prefix, i, f->t_ms, f->work_ms, f->hm_active,
                         f->vid_ready, f->vid_w, f->vid_h, f->vid_pos);
        if (f->pixels && f->w > 0 && f->h > 0) {
            u8 *png = 0;
            isize png_len = 0;
            if (os_encode_png(f->pixels, f->w, f->h, &png, &png_len) && png && png_len > 0) {
                char path[VHB_PATH_CAP];
                cstr_fmt(path, (isize)sizeof(path), "%s/%s_f%03d.png", dir, prefix, i);
                os_fs_write_file_atomic(path, png, png_len);
                os_mem_free(png);
            }
        }
    }
}

static inline void vhb_capture_snap(VhbFrameSnap *dst, const u32 *fb, i32 w, i32 h,
                                    f64 t_ms, f64 work_ms, const HoverMediaState *hm,
                                    const OS_VideoFrame *vf) {
    mem_zero(dst, sizeof(*dst));
    usize bytes = (usize)w * (usize)h * sizeof(u32);
    u32 *copy = (u32 *)os_mem_alloc(bytes);
    if (copy && fb) {
        mem_copy(copy, fb, bytes);
    }
    dst->pixels = copy;
    dst->w = w;
    dst->h = h;
    dst->t_ms = t_ms;
    dst->work_ms = work_ms;
    dst->hm_active = hm ? hm->active : 0;
    dst->vid_ready = vf ? vf->ready : 0;
    dst->vid_w = vf ? vf->w : 0;
    dst->vid_h = vf ? vf->h : 0;
    dst->vid_pos = vf ? vf->pos_sec : 0.0;
}

static inline const Post *vhb_pick_vtuber_thread(const CatalogData *cat) {
    if (!cat || cat->thread_count <= 0) return 0;
    for (isize i = 0; i < cat->thread_count; ++i) {
        const Post *p = &cat->threads[i];
        if (str_contains_nocase(p->sub, STR("virtual youtuber")) ||
            str_contains_nocase(p->sub, STR("vtuber")) ||
            str_contains_nocase(p->com_raw, STR("virtual youtuber")) ||
            str_contains_nocase(p->sub, STR("/vt/"))) {
            return p;
        }
    }
    return &cat->threads[0];
}

static inline isize vhb_pick_webm_post(const ThreadData *td) {
    if (!td || td->post_count <= 0) return -1;
    for (isize i = 0; i < td->post_count; ++i) {
        const Post *p = &td->posts[i];
        if (post_has_media(p) && post_is_video(p) && str_eq_nocase(p->ext, STR(".webm"))) {
            return i;
        }
    }
    for (isize i = 0; i < td->post_count; ++i) {
        const Post *p = &td->posts[i];
        if (post_has_media(p) && post_is_video(p)) return i;
    }
    return -1;
}

static inline void vhb_finish(const char *bench_dir, BenchState *st, VidHoverBench *vh) {
    os_fs_mkdir_p(bench_dir);
    bench_append_log(st, "VID_HOVER_BENCH thread=/wsg/#%lld post=#%lld idx=%lld url=%s\n",
                     vh->thread_no, vh->post_no, (i64)vh->post_idx, vh->webm_url);
    bench_append_log(st, "COLD_PASS frames=%d\n", vh->cold_count);
    vhb_save_snaps(bench_dir, "cold", vh->cold, vh->cold_count, st);
    bench_append_log(st, "WARM_PASS frames=%d\n", vh->warm_count);
    vhb_save_snaps(bench_dir, "warm", vh->warm, vh->warm_count, st);
    bench_flush_log(bench_dir, st);
    vhb_free_snaps(vh->cold, vh->cold_count);
    vhb_free_snaps(vh->warm, vh->warm_count);
    vh->cold_count = 0;
    vh->warm_count = 0;
    vh->stage = VHB_ST_DONE;
    os_window_request_quit();
}

static inline void bench_vid_pre_render(AppState *app, OS_Input *inp, f64 now, f64 start_t,
                                        BenchState *st, VidHoverBench *vh, b32 *dirty) {
    (void)st;
    if (vh->stage == VHB_ST_DONE) return;
    if (now - start_t > VHB_TOTAL_TIMEOUT_SEC) return;

    BrowserTab *tab = app_cur_tab(app);
    if (!tab) return;

    if (vh->stage == VHB_ST_NAV_WSG) {
        tab_navigate_catalog(app, app->active_tab, "wsg", 0);
        vh->stage = VHB_ST_WAIT_CAT;
        vh->stage_t = now;
        *dirty = 1;
        return;
    }

    if (vh->stage == VHB_ST_WAIT_CAT) {
        CatalogData *cat = app_find_catalog(app, "wsg");
        if (cat && cat->thread_count > 0) {
            const Post *th = vhb_pick_vtuber_thread(cat);
            if (th) {
                vh->thread_no = th->no;
                tab_navigate_thread(app, app->active_tab, "wsg", th->no, th->sub, 0);
                vh->stage = VHB_ST_WAIT_THREAD;
                vh->stage_t = now;
                *dirty = 1;
            }
        }
        return;
    }

    if (vh->stage == VHB_ST_WAIT_THREAD) {
        if (tab->has_thread && tab->thread.post_count > 0) {
            vh->stage = VHB_ST_SETTLE;
            vh->stage_t = now;
            *dirty = 1;
        }
        return;
    }

    if (vh->stage == VHB_ST_SETTLE) {
        if (now - vh->stage_t < VHB_THUMB_SETTLE_SEC) return;
        isize pidx = vhb_pick_webm_post(&tab->thread);
        if (pidx < 0) return;
        const Post *p = &tab->thread.posts[pidx];
        vh->post_idx = pidx;
        vh->post_no = p->no;
        cstr_copy(vh->webm_url, (isize)sizeof(vh->webm_url), p->media_url);

        char cdir[PATH_CAP] = {0};
        os_get_app_dir(OS_DIR_CACHE, "chandesk", cdir, (isize)sizeof(cdir));
        if (cdir[0]) {
            char mdir[VHB_PATH_CAP];
            cstr_fmt(mdir, (isize)sizeof(mdir), "%s/media", cdir);
            base_url_cache_path(mdir, vh->webm_url, vh->cache_path, (isize)sizeof(vh->cache_path));
            if (vh->cache_path[0]) os_fs_remove(vh->cache_path);
        }

        i32 scroll_y = 0;
        if (pidx > 0 && tab->post_heights && tab->post_heights_cap >= tab->thread.post_count) {
            i32 gap = (i32)(app->tw.post_reply_gap * app->zoom);
            for (isize k = 0; k < pidx; ++k) {
                scroll_y += tab->post_heights[k] + gap;
            }
        }
        tab->scroll.cur_y = (f32)scroll_y;
        tab->scroll.target_y = (f32)scroll_y;
        tab->scroll.vel_y = 0.0f;

        i32 content_y = (i32)((app->tw.tab_bar_h + app->tw.top_bar_h + app->tw.tool_bar_h) * app->zoom);
        vh->target_x = (pidx == 0) ? VHB_OP_X : VHB_REPLY_X;
        vh->target_y = content_y + VHB_BASE_Y_OFF;
        vh->probe_step = 0;
        vh->ready_frames = 0;
        vh->hover_t0 = 0.0;
        vh->stage = VHB_ST_COLD_HOVER;
        vh->stage_t = now;
        inp->mouse_x = vh->target_x;
        inp->mouse_y = vh->target_y;
        inp->mouse_in_window = 1;
        inp->focused = 1;
        *dirty = 1;
        return;
    }

    if (vh->stage == VHB_ST_COLD_HOVER || vh->stage == VHB_ST_WARM_HOVER) {
        inp->mouse_x = vh->target_x;
        inp->mouse_y = vh->target_y + vh->probe_step * VHB_PROBE_STEP_PX;
        inp->mouse_in_window = 1;
        inp->focused = 1;
        *dirty = 1;
        return;
    }

    if (vh->stage == VHB_ST_WAIT_CACHE) {
        inp->mouse_x = vh->target_x;
        inp->mouse_y = vh->target_y + vh->probe_step * VHB_PROBE_STEP_PX;
        inp->mouse_in_window = 1;
        inp->focused = 1;
        return;
    }

    if (vh->stage == VHB_ST_COOLDOWN) {
        inp->mouse_x = VHB_IDLE_MOUSE_XY;
        inp->mouse_y = VHB_IDLE_MOUSE_XY;
        inp->mouse_in_window = 1;
        inp->focused = 1;
        *dirty = 1;
    }
}

static inline void bench_vid_post_render(const char *bench_dir, AppState *app,
                                         const u32 *fb, i32 fb_w, i32 fb_h,
                                         f64 frame_t0, f64 frame_t1, f64 start_t,
                                         BenchState *st, VidHoverBench *vh) {
    if (vh->stage == VHB_ST_DONE) return;
    if (frame_t1 - start_t > VHB_TOTAL_TIMEOUT_SEC) {
        bench_append_log(st, "VID_HOVER_BENCH timeout at stage=%d\n", (i32)vh->stage);
        vhb_finish(bench_dir, st, vh);
        return;
    }

    if (vh->stage == VHB_ST_COLD_HOVER || vh->stage == VHB_ST_WARM_HOVER) {
        b32 is_cold = (vh->stage == VHB_ST_COLD_HOVER);
        if (!app->hover_media.active || !app->hover_media.is_video) {
            if (vh->probe_step < VHB_MAX_PROBE_STEPS) {
                vh->probe_step++;
            } else if (frame_t1 - vh->stage_t > VHB_PASS_TIMEOUT_SEC) {
                bench_append_log(st, "VID_HOVER_BENCH missed thumbnail at (%d,%d)\n", vh->target_x, vh->target_y);
                vhb_finish(bench_dir, st, vh);
            }
            return;
        }
        if (vh->hover_t0 == 0.0) vh->hover_t0 = frame_t0;
        OS_VideoFrame vf = {0};
        vf.ready = app->hover_media.vid_ready;
        vf.w = app->hover_media.vid_w;
        vf.h = app->hover_media.vid_h;
        vf.pos_sec = app->hover_media.vid_pos;
        f64 t_ms = (frame_t1 - vh->hover_t0) * VHB_MS_PER_SEC;
        f64 work_ms = (frame_t1 - frame_t0) * VHB_MS_PER_SEC;
        VhbFrameSnap *arr = is_cold ? vh->cold : vh->warm;
        i32 *cnt = is_cold ? &vh->cold_count : &vh->warm_count;
        if (*cnt < VHB_MAX_FRAMES) {
            vhb_capture_snap(&arr[(*cnt)++], fb, fb_w, fb_h, t_ms, work_ms, &app->hover_media, &vf);
        }
        if (vf.ready) vh->ready_frames++;

        b32 done_pass = (vh->ready_frames >= VHB_READY_STOP_CNT) ||
                        (*cnt >= VHB_MAX_FRAMES) ||
                        ((frame_t1 - vh->hover_t0) > VHB_PASS_TIMEOUT_SEC);
        if (done_pass) {
            if (is_cold) {
                vh->stage = VHB_ST_WAIT_CACHE;
                vh->stage_t = frame_t1;
            } else {
                vhb_finish(bench_dir, st, vh);
            }
        }
        return;
    }

    if (vh->stage == VHB_ST_WAIT_CACHE) {
        b32 cached = (vh->cache_path[0] && os_fs_mtime_sec(vh->cache_path) > 0) ? 1 : 0;
        if (cached || (frame_t1 - vh->stage_t) >= VHB_CACHE_WAIT_SEC) {
            vh->stage = VHB_ST_COOLDOWN;
            vh->stage_t = frame_t1;
            vh->cooldown_frames = 0;
        }
        return;
    }

    if (vh->stage == VHB_ST_COOLDOWN) {
        vh->cooldown_frames++;
        if (vh->cooldown_frames >= VHB_READY_STOP_CNT && !app->hover_media.active) {
            vh->ready_frames = 0;
            vh->hover_t0 = 0.0;
            vh->stage = VHB_ST_WARM_HOVER;
            vh->stage_t = frame_t1;
        }
    }
}
