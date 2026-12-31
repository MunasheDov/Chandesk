#pragma once

/*
 * app/test_mocks.h — Minimal Headless OS & Domain Job Stubs for app/test_core.c.
 * Keeps app/test_core.c cleanly under 1,000 LOC.
 */

static Arena g_test_scratch[BASE_SCRATCH_COUNT];
Arena *os_scratch_pool(void) { return g_test_scratch; }
void   os_scratch_release(void) {
    for (isize i = 0; i < BASE_SCRATCH_COUNT; ++i) arena_destroy(&g_test_scratch[i]);
}

static f64 g_mock_now_sec = 0.0;
static f32 g_mock_refresh_hz = 60.0f;
static f32 g_mock_dpi_scale = 1.0f;
static i32 g_mock_last_wait_ms = -999;
static i32 g_mock_wait_calls = 0;
static i32 g_mock_vsync_calls = 0;
static b32 g_mock_has_hw_vsync = 0;
static i64 g_mock_unix_time = 1700000000;

static char g_mock_font_family[OS_FONT_NAME_CAP] = "Arimo";
static i32  g_mock_font_set_calls = 0;
static OS_FontRenderMode g_mock_font_render_mode = OS_FONT_RENDER_AUTO;
static i32  g_mock_font_render_calls = 0;
static OS_ScreenFontInfo g_mock_screen_info = {
    OS_FONT_RENDER_RGB, OS_SCREEN_REASON_DEFAULT, 96, 0, 0
};

b32 os_font_set_family(const char *family_name) {
    const char *t = (family_name && family_name[0]) ? family_name : "Arimo";
    cstr_copy_cstr(g_mock_font_family, (isize)sizeof(g_mock_font_family), t);
    g_mock_font_set_calls++;
    return 1;
}
void os_font_set_render_mode(OS_FontRenderMode mode) {
    g_mock_font_render_mode = mode;
    g_mock_font_render_calls++;
}
OS_FontRenderMode os_font_get_render_mode(void) { return g_mock_font_render_mode; }
OS_FontRenderMode os_font_effective_render_mode(void) {
    return g_mock_font_render_mode == OS_FONT_RENDER_AUTO
        ? g_mock_screen_info.detected_mode
        : g_mock_font_render_mode;
}
OS_ScreenFontInfo os_font_screen_info(void) { return g_mock_screen_info; }
void os_font_refresh_screen_info(void) {}
isize os_font_list_families(OS_FontFamily *out_families, isize max_families) {
    static const char *const kMockFonts[] = { "Arimo", "Roboto", "DejaVu Sans", "Liberation Sans", "Noto Sans" };
    isize n = isize_min((isize)countof(kMockFonts), max_families);
    for (isize i = 0; i < n; ++i) {
        cstr_copy_cstr(out_families[i].name, (isize)OS_FONT_NAME_CAP, kMockFonts[i]);
    }
    return n;
}
OS_FontMetrics os_font_metrics(OS_FontStyle st, i32 px) { return (OS_FontMetrics){ (px * 4) / 5, px / 5, px + 3 }; }
OS_Glyph os_font_glyph(OS_FontStyle st, i32 px, u32 cp) {
    (void)st;
    (void)cp;
    i32 adv = i32_max(5, px / 2);
    return (OS_Glyph){ 0, 0, 0, 0, 0, adv, adv << OS_FONT_ADV_SHIFT, OS_GLYPH_GRAY };
}
OS_Glyph os_font_glyph_subpx(OS_FontStyle st, i32 px, u32 cp, i32 phase) {
    (void)phase;
    return os_font_glyph(st, px, cp);
}
i32 os_font_kerning_26_6(OS_FontStyle st, i32 px, u32 prev_cp, u32 cur_cp) {
    (void)st;
    (void)px;
    (void)prev_cp;
    (void)cur_cp;
    return 0;
}
const OS_FontPage *os_font_page(OS_FontStyle st, i32 px) {
    (void)st;
    (void)px;
    return 0;
}
i32 os_text_width(OS_FontStyle st, i32 px, Str text) { return (i32)text.len * i32_max(5, px / 2); }
f64 os_now_sec(void) { return g_mock_now_sec; }
u64 os_now_ns(void) { return (u64)(g_mock_now_sec * 1e9); }
void os_window_wait_event(i32 timeout_ms) {
    g_mock_last_wait_ms = timeout_ms;
    g_mock_wait_calls++;
}
void os_window_poll(OS_Input *inp) { (void)inp; }
f32  os_window_refresh_hz(void) { return g_mock_refresh_hz; }
b32  os_window_wait_vsync(void) {
    if (!g_mock_has_hw_vsync) return 0;
    g_mock_vsync_calls++;
    g_mock_now_sec += 1.0 / (f64)g_mock_refresh_hz;
    return 1;
}
i64  os_unix_time_sec(void) { return g_mock_unix_time; }
static OS_MemInfo g_mock_mem_info = {0};
static u64 g_mock_fb_bytes = 0;
static i32 g_mock_fb_count = 0;
static i32 g_mock_fb_w = 0;
static i32 g_mock_fb_h = 0;
static OS_FontAtlasStat g_mock_font_stats[8];
static isize g_mock_font_stat_count = 0;
static u64 g_mock_video_ram_bytes = 0;
static i32 g_mock_video_ram_count = 0;

f64  os_rss_mb(void) { return (f64)g_mock_mem_info.rss_bytes / (1024.0 * 1024.0); }
b32  os_mem_info(OS_MemInfo *out) {
    if (!out || g_mock_mem_info.rss_bytes == 0) return 0;
    *out = g_mock_mem_info;
    return 1;
}
u64  os_window_fb_bytes(i32 *out_buf_count, i32 *out_w, i32 *out_h) {
    if (out_buf_count) *out_buf_count = g_mock_fb_count;
    if (out_w) *out_w = g_mock_fb_w;
    if (out_h) *out_h = g_mock_fb_h;
    return g_mock_fb_bytes;
}
isize os_font_atlas_stats(OS_FontAtlasStat *out, isize cap) {
    isize n = isize_min(g_mock_font_stat_count, cap);
    if (out && n > 0) mem_copy(out, g_mock_font_stats, (usize)n * sizeof(OS_FontAtlasStat));
    return g_mock_font_stat_count;
}
u64  os_video_ram_bytes(i32 *out_active_count) {
    if (out_active_count) *out_active_count = g_mock_video_ram_count;
    return g_mock_video_ram_bytes;
}
void os_mem_trim(void) {}
void os_decoded_image_free(OS_DecodedImage *img) {
    if (!img) return;
    os_mem_free(img->pixels);
    os_mem_free(img->delays_ms);
    mem_zero(img, sizeof(*img));
}
f32  os_detect_scroll_multiplier(void) { return 1.0f; }
f32  os_detect_dpi_scale(void) { return g_mock_dpi_scale; }
static OS_WindowPlacement g_mock_win_placement = {0};
static b32                g_mock_has_win_placement = 0;
static b32                g_mock_fullscreen = 0;
static i32                g_mock_fs_toggle_calls = 0;
static b32                g_mock_custom_chrome = 0;
static b32                g_mock_maximized = 0;
static i32                g_mock_minimize_calls = 0;
static i32                g_mock_maximize_calls = 0;
static i32                g_mock_quit_calls = 0;
static Rect               g_mock_caption_rect = {0};
static b32                g_mock_frame_is_dark = 0;
static u32                g_mock_frame_border_rgb = 0;
static u32                g_mock_bg_rgb = 0;

void os_window_set_initial_placement(const OS_WindowPlacement *p) {
    if (p) {
        g_mock_win_placement = *p;
        g_mock_has_win_placement = 1;
    } else {
        mem_zero(&g_mock_win_placement, sizeof(g_mock_win_placement));
        g_mock_has_win_placement = 0;
    }
}
b32 os_window_get_placement(OS_WindowPlacement *out) {
    if (!out || !g_mock_has_win_placement) return 0;
    *out = g_mock_win_placement;
    return 1;
}
void os_window_set_custom_chrome(b32 enabled) { g_mock_custom_chrome = enabled ? 1 : 0; }
b32  os_window_has_custom_chrome(void) { return g_mock_custom_chrome; }
void os_window_set_caption_rect(i32 x, i32 y, i32 w, i32 h) {
    g_mock_caption_rect = rect_make(x, y, i32_max(0, w), i32_max(0, h));
}
void os_window_set_frame_theme(b32 is_dark, u32 border_rgb) {
    g_mock_frame_is_dark = is_dark ? 1 : 0;
    g_mock_frame_border_rgb = border_rgb;
}
void os_window_set_bg_color(u32 bg_rgb) { g_mock_bg_rgb = bg_rgb; }
void os_window_minimize(void) { g_mock_minimize_calls++; }
void os_window_toggle_maximize(void) {
    g_mock_maximize_calls++;
    if (g_mock_fullscreen) {
        os_window_toggle_fullscreen();
    } else {
        g_mock_maximized = !g_mock_maximized;
    }
}
b32  os_window_is_maximized(void) { return (g_mock_maximized && !g_mock_fullscreen) ? 1 : 0; }
void os_window_request_quit(void) { g_mock_quit_calls++; }
void os_window_toggle_fullscreen(void) {
    g_mock_fullscreen = !g_mock_fullscreen;
    g_mock_fs_toggle_calls++;
}
b32 os_window_is_fullscreen(void) { return g_mock_fullscreen; }
void os_set_window_title(const char *title) { (void)title; }
void os_set_window_icon(const OS_IconImage *icons, isize count) {
    (void)icons;
    (void)count;
}
void os_set_cursor(OS_Cursor cur) { (void)cur; }
b32  os_get_exe_path(char *out, isize cap) {
    if (out && cap > 0) cstr_copy_cstr(out, cap, "./bin/chandesk");
    return 1;
}
b32  os_self_replace_and_restart(const char *staged_path) {
    (void)staged_path;
    return 1;
}

static char g_last_clip_text[512];
static char g_last_clip_media_url[512];
void os_clipboard_set(Str s) { cstr_copy(g_last_clip_text, (isize)sizeof(g_last_clip_text), s); }
Str os_clipboard_get(Arena *a) {
    if (!g_last_clip_text[0]) return STR_EMPTY;
    return str_clone(a, str_from_cstr(g_last_clip_text));
}

static char g_last_opened_url[512];
void os_open_url(const char *u) { cstr_fmt(g_last_opened_url, (isize)sizeof(g_last_opened_url), "%s", u ? u : ""); }
b32 os_dialog_save_file(const char *t, const char *d, const char *n, char *o, isize c) {
    (void)t;
    (void)d;
    (void)n;
    if (o && c > 0) o[0] = 0;
    return 0;
}
b32 os_dialog_open_file(const char *t, const char *d, char *o, isize c) {
    (void)t;
    (void)d;
    if (o && c > 0) o[0] = 0;
    return 0;
}
static char g_mock_drop_path[PATH_CAP];
static b32  g_mock_has_drop = 0;
static i32  g_mock_drop_x = 0;
static i32  g_mock_drop_y = 0;
b32 os_window_take_drop(char *out_path, isize out_cap, i32 *out_x, i32 *out_y) {
    if (!g_mock_has_drop) return 0;
    g_mock_has_drop = 0;
    if (out_path && out_cap > 0) cstr_copy_cstr(out_path, out_cap, g_mock_drop_path);
    if (out_x) *out_x = g_mock_drop_x;
    if (out_y) *out_y = g_mock_drop_y;
    g_mock_drop_path[0] = 0;
    return 1;
}
b32 os_window_is_drop_hovering(i32 *out_x, i32 *out_y) {
    if (out_x) *out_x = 0;
    if (out_y) *out_y = 0;
    return 0;
}
b32 os_http_get_sync_hdr(const char *u, const char *h, isize mb, u8 **ob, isize *ol, i32 *os, char oe[ERR_CAP]) {
    (void)u;
    (void)h;
    (void)mb;
    if (ob) *ob = 0;
    if (ol) *ol = 0;
    if (os) *os = 0;
    if (oe) oe[0] = 0;
    return 0;
}
b32 os_http_post_sync(const char *u, const char *ct, const char *h, const u8 *b, isize bl,
                      isize mb, u8 **ob, isize *ol, i32 *os, char oe[ERR_CAP]) {
    (void)u;
    (void)ct;
    (void)h;
    (void)b;
    (void)bl;
    (void)mb;
    if (ob) *ob = 0;
    if (ol) *ol = 0;
    if (os) *os = 0;
    if (oe) oe[0] = 0;
    return 0;
}
void os_wake_event_loop(void) {}

static char  g_mock_config[65536];
static isize g_mock_config_len = 0;
static i64 g_mock_config_mtime = 0;
static i32 g_mock_prune_calls = 0, g_mock_fetch_calls = 0;
static ChanHttpKind g_mock_last_fetch_kind = 0;
static char g_mock_last_ims[96];
static i64 g_mock_boards_age_sec = 0;
static isize g_mock_boards_count = 0;
static ChanHttpResult g_mock_poll_res = {0};
static b32 g_mock_has_poll_res = 0;

ChanNetStats chan_net_stats(void) { return (ChanNetStats){0}; }
void chan_net_allow_retry(const char *url) { (void)url; }
void chan_jobs_init(void) {}
void chan_jobs_shutdown(void) {}
void chan_schedule_cache_prune(void) { g_mock_prune_calls++; }
void chan_clipboard_copy_media_async(const char *u) { cstr_fmt(g_last_clip_media_url, (isize)sizeof(g_last_clip_media_url), "%s", u ? u : ""); }
b32 chan_clipboard_poll_status(char out_msg[ERR_CAP]) {
    (void)out_msg;
    return 0;
}
void chan_updater_check_async(const char *ref, const char *ver) {
    (void)ref;
    (void)ver;
}
void chan_updater_download_async(const char *ref, const char *sha, const char *ver, i64 sz) {
    (void)ref;
    (void)sha;
    (void)ver;
    (void)sz;
}
b32 chan_updater_poll(UpdaterInfo *out_info) {
    (void)out_info;
    return 0;
}
Str  chan_read_config_file(Arena *a) { return g_mock_config_len > 0 ? str_clone(a, str_make(g_mock_config, g_mock_config_len)) : STR_EMPTY; }
i64  chan_config_mtime_sec(void) { return g_mock_config_mtime; }
static i32 g_mock_qr_pick_calls = 0;
static i32 g_mock_qr_load_calls = 0;
static char g_mock_qr_last_file[PATH_CAP];
static i32 g_mock_qr_captcha_calls = 0;
static i32 g_mock_qr_post_calls = 0;
static ChanPostForm g_mock_qr_last_form = {0};
static ChanQrEvent g_mock_qr_ev = {0};
static b32 g_mock_qr_has_ev = 0;
void chan_qr_event_free(ChanQrEvent *ev) {
    if (!ev) return;
    os_decoded_image_free(&ev->preview);
    os_decoded_image_free(&ev->cap_img);
    os_decoded_image_free(&ev->cap_bg);
    mem_zero(ev, sizeof(*ev));
}
u64 chan_qr_pick_file_async(void) { return (u64)(++g_mock_qr_pick_calls); }
u64 chan_qr_load_file_async(const char *path) {
    g_mock_qr_load_calls++;
    if (path) cstr_copy_cstr(g_mock_qr_last_file, (isize)sizeof(g_mock_qr_last_file), path);
    return (u64)g_mock_qr_load_calls;
}
u64 chan_qr_fetch_captcha_async(const char *board, i64 thread_no, const char *pass_cookie) {
    (void)board;
    (void)thread_no;
    (void)pass_cookie;
    return (u64)(++g_mock_qr_captcha_calls);
}
u64 chan_qr_submit_post_async(const ChanPostForm *form) {
    g_mock_qr_post_calls++;
    if (form) g_mock_qr_last_form = *form;
    return (u64)g_mock_qr_post_calls;
}
b32 chan_qr_poll_event(ChanQrEvent *out) {
    if (!g_mock_qr_has_ev || !out) return 0;
    *out = g_mock_qr_ev;
    mem_zero(&g_mock_qr_ev, sizeof(g_mock_qr_ev));
    g_mock_qr_has_ev = 0;
    return 1;
}
void chan_write_config_file(Str s) {
    isize n = isize_min(s.len, (isize)sizeof(g_mock_config) - 1);
    if (n > 0) mem_copy(g_mock_config, s.data, (usize)n);
    g_mock_config[n] = 0;
    g_mock_config_len = n;
}

u64 chan_http_fetch_async(ChanHttpKind kind, const char *url, const char *ims,
                          const char *board, i64 thread_no, i32 tab_idx) {
    (void)url;
    (void)board;
    (void)thread_no;
    (void)tab_idx;
    g_mock_fetch_calls++;
    g_mock_last_fetch_kind = kind;
    cstr_copy_cstr(g_mock_last_ims, (isize)sizeof(g_mock_last_ims), ims ? ims : "");
    return (u64)g_mock_fetch_calls;
}
b32 chan_http_poll_result(ChanHttpResult *out) {
    if (!g_mock_has_poll_res || !out) return 0;
    *out = g_mock_poll_res;
    g_mock_has_poll_res = 0;
    return 1;
}
void chan_http_result_free(ChanHttpResult *res) { (void)res; }
static ChanImageView g_mock_img_override = {0};
static b32           g_mock_img_override_non_thumb = 0;

ChanImageView chan_image_request(u64 key_hash, const char *url, i32 max_w, i32 max_h,
                                 b32 is_thumb, f64 now_sec, b32 *out_needs_redraw) {
    (void)key_hash;
    (void)url;
    (void)max_w;
    (void)max_h;
    (void)now_sec;
    (void)out_needs_redraw;
    if (g_mock_img_override_non_thumb && !is_thumb) return g_mock_img_override;
    return (ChanImageView){0};
}
void chan_image_bump_view_gen(void) {}
static i32 g_mock_prefetch_thread_imgs_calls = 0;
static i32 g_mock_prefetch_thread_thumbs_calls = 0;
static i32 g_mock_prefetch_batch_calls = 0;
static i32 g_mock_prefetch_batch_items = 0;
static u64 g_mock_prefetch_first_hash = 0;
static u64 g_mock_prefetch_last_hash = 0;
static ChanThumbUrgency g_mock_prefetch_last_urg = CHAN_THUMB_URG_BG;
static void mock_reset_prefetch_counters(void) {
    g_mock_prefetch_thread_thumbs_calls = 0;
    g_mock_prefetch_batch_calls = 0;
    g_mock_prefetch_batch_items = 0;
    g_mock_prefetch_first_hash = 0;
    g_mock_prefetch_last_hash = 0;
    g_mock_prefetch_last_urg = CHAN_THUMB_URG_BG;
}
void chan_image_prefetch_batch(const ChanThumbPrefetchItem *items, i32 count, ChanThumbUrgency urgency) {
    g_mock_prefetch_batch_calls++;
    g_mock_prefetch_batch_items += count;
    g_mock_prefetch_last_urg = urgency;
    if (items && count > 0) {
        if (g_mock_prefetch_first_hash == 0) g_mock_prefetch_first_hash = items[0].key_hash;
        g_mock_prefetch_last_hash = items[count - 1].key_hash;
    }
}
void chan_prefetch_catalog_thumbs(const CatalogData *cat, i32 thumb_max, i32 max_count) {
    (void)cat;
    (void)thumb_max;
    (void)max_count;
}
void chan_prefetch_thread_thumbs(const ThreadData *td, i32 op_thumb_max, i32 reply_thumb_max, i32 max_count) {
    (void)td;
    (void)op_thumb_max;
    (void)reply_thumb_max;
    (void)max_count;
    g_mock_prefetch_thread_thumbs_calls++;
}
void chan_prefetch_thread_images(const ThreadData *td, i32 max_w, i32 max_h, i32 max_count) {
    (void)td;
    (void)max_w;
    (void)max_h;
    (void)max_count;
    g_mock_prefetch_thread_imgs_calls++;
}
static i32 g_mock_prefetch_media_calls = 0;
static u64 g_mock_prefetch_media_last_hash = 0;
void chan_image_prefetch_media(u64 key_hash, const char *url, i32 max_w, i32 max_h) {
    (void)url;
    (void)max_w;
    (void)max_h;
    g_mock_prefetch_media_calls++;
    g_mock_prefetch_media_last_hash = key_hash;
}
void chan_image_evict_idle(f64 now_sec, f64 max_media_idle_sec, f64 max_thumb_idle_sec) {
    (void)now_sec;
    (void)max_media_idle_sec;
    (void)max_thumb_idle_sec;
}
static ChanImgRamItem g_mock_img_ram[16];
static isize g_mock_img_ram_count = 0;
static u64 g_mock_img_retired_bytes = 0;

void chan_image_end_frame(void) {}
void chan_image_flush_retired(void) {}
void chan_image_clear_ram_cache(void) {
    g_mock_img_ram_count = 0;
    g_mock_img_retired_bytes = 0;
}
isize chan_image_ram_snapshot(ChanImgRamItem *out, isize cap, u64 *out_retired_bytes) {
    if (out_retired_bytes) *out_retired_bytes = g_mock_img_retired_bytes;
    isize n = isize_min(g_mock_img_ram_count, cap);
    if (out && n > 0) mem_copy(out, g_mock_img_ram, (usize)n * sizeof(ChanImgRamItem));
    return g_mock_img_ram_count;
}
void chan_save_media_async(const char *url, const char *fn) {
    (void)url;
    (void)fn;
}
isize chan_load_cached_boards(Arena *a, Board **out_boards, i64 *out_age_sec) {
    if (out_age_sec) *out_age_sec = g_mock_boards_age_sec;
    if (out_boards) *out_boards = 0;
    if (g_mock_boards_count > 0 && a && out_boards) {
        *out_boards = arena_push(a, Board, g_mock_boards_count);
        for (isize i = 0; i < g_mock_boards_count; ++i) {
            (*out_boards)[i] = (Board){ STR("g"), STR("Tech"), 1 };
        }
    }
    return g_mock_boards_count;
}
b32 chan_load_cached_catalog(const char *board, CatalogData *out_cat, char out_lm[LM_CAP]) {
    (void)board;
    (void)out_cat;
    if (out_lm) out_lm[0] = 0;
    return 0;
}
i64 os_fs_mtime_sec(const char *path) {
    (void)path;
    return 0;
}
void os_http_preconnect(const char *origin_url) { (void)origin_url; }
void os_http_get_batch(OS_HttpBatchPullFn pull_fn, OS_HttpBatchDoneFn done_fn, void *ctx) {
    (void)pull_fn;
    (void)done_fn;
    (void)ctx;
}
void os_http_batch_wake(void) {}

static u32 g_mock_vid_open_count = 0;
static u32 g_mock_vid_close_count = 0;
static b32 g_mock_vid_last_muted = 0;
static f64 g_mock_vid_dur_sec = 0.0;
static OS_VideoFrame g_mock_vid_frame_override = {0};
static b32           g_mock_vid_frame_use_override = 0;
b32 os_font_prewarm_step(OS_FontStyle st, i32 px, i32 max_glyphs) {
    (void)st;
    (void)px;
    (void)max_glyphs;
    return 0;
}
static b32 g_mock_vid_is_cached = 1;
void os_video_prewarm(void) {}
void os_video_set_cache_dir(const char *dir) {
    (void)dir;
}
b32 os_video_is_cached(const char *url) {
    (void)url;
    return g_mock_vid_is_cached;
}
OS_VideoHandle os_video_open(const char *url, f32 vol, b32 loop) {
    (void)url;
    (void)vol;
    (void)loop;
    return (OS_VideoHandle){ ++g_mock_vid_open_count };
}
OS_VideoFrame os_video_poll(OS_VideoHandle h, b32 *out_new) {
    (void)h;
    if (g_mock_vid_frame_use_override) {
        if (out_new) *out_new = 1;
        return g_mock_vid_frame_override;
    }
    (void)out_new;
    return (OS_VideoFrame){ .dur_sec = g_mock_vid_dur_sec, .playing = 1 };
}
void os_video_set_playing(OS_VideoHandle h, b32 p) {
    (void)h;
    (void)p;
}
void os_video_set_volume(OS_VideoHandle h, f32 v, b32 m) {
    (void)h;
    (void)v;
    g_mock_vid_last_muted = m;
}
void os_video_set_loop(OS_VideoHandle h, b32 l) {
    (void)h;
    (void)l;
}
void os_video_seek(OS_VideoHandle h, f64 s, b32 acc) {
    (void)h;
    (void)s;
    (void)acc;
}
void os_video_close(OS_VideoHandle h) { if (h.id) g_mock_vid_close_count++; }
