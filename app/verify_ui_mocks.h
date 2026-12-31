#pragma once

/*
 * Headless Window/Network/Media Stubs for app/verify_ui.c.
 * Real OS memory, filesystem, and FreeType2 bundled fonts come from
 * platform/os_linux_sys.c and platform/os_linux_font.c (zero X11 window required!).
 */

static b32                g_vui_custom_chrome = 1;
static b32                g_vui_maximized = 0;
static b32                g_vui_fullscreen = 0;
static OS_WindowPlacement g_vui_placement = {0};
static char               g_vui_clip[512];
static char               g_vui_config[32768];
static isize              g_vui_config_len = 0;
static u32                g_vui_thumb_px[160 * 120];
static b32                g_vui_thumb_ready = 0;

static void vui_init_synthetic_thumb(void) {
    if (g_vui_thumb_ready) return;
    for (i32 y = 0; y < 120; ++y) {
        for (i32 x = 0; x < 160; ++x) {
            u32 r = (u32)(50 + (x * 120) / 160);
            u32 g = (u32)(70 + (y * 120) / 120);
            u32 b = (u32)(110 + ((x + y) * 90) / 280);
            g_vui_thumb_px[y * 160 + x] = 0xFF000000u | (r << 16) | (g << 8) | b;
        }
    }
    g_vui_thumb_ready = 1;
}

f32  os_detect_dpi_scale(void) { return 1.0f; }
void os_window_set_initial_placement(const OS_WindowPlacement *p) { if (p) g_vui_placement = *p; }
b32  os_window_get_placement(OS_WindowPlacement *out) {
    if (out) *out = g_vui_placement;
    return 0;
}
void os_window_set_custom_chrome(b32 enabled) { g_vui_custom_chrome = enabled ? 1 : 0; }
b32  os_window_has_custom_chrome(void) { return g_vui_custom_chrome; }
void os_window_set_caption_rect(i32 x, i32 y, i32 w, i32 h) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}
void os_window_set_frame_theme(b32 is_dark, u32 border_rgb) {
    (void)is_dark;
    (void)border_rgb;
}
void os_window_set_bg_color(u32 bg_rgb) { (void)bg_rgb; }
void os_window_minimize(void) {}
void os_window_toggle_maximize(void) { g_vui_maximized = !g_vui_maximized; }
b32  os_window_is_maximized(void) { return g_vui_maximized && !g_vui_fullscreen; }
void os_window_request_quit(void) {}
void os_window_toggle_fullscreen(void) { g_vui_fullscreen = !g_vui_fullscreen; }
b32  os_window_is_fullscreen(void) { return g_vui_fullscreen; }
void os_set_window_title(const char *t) { (void)t; }
void os_set_window_icon(const OS_IconImage *icons, isize count) {
    (void)icons;
    (void)count;
}
void os_set_cursor(OS_Cursor cur) { (void)cur; }
void os_window_wait_event(i32 ms) { (void)ms; }
void os_window_poll(OS_Input *inp) { (void)inp; }
f32  os_window_refresh_hz(void) { return 60.0f; }
b32  os_window_wait_vsync(void) { return 0; }
u64  os_window_fb_bytes(i32 *cnt, i32 *w, i32 *h) {
    if (cnt) *cnt = 1;
    if (w) *w = 1280;
    if (h) *h = 720;
    return 1280u * 720u * 4u;
}
void os_wake_event_loop(void) {}
b32 os_window_take_drop(char *o, isize c, i32 *ox, i32 *oy) {
    if (o && c > 0) o[0] = 0;
    if (ox) *ox = 0;
    if (oy) *oy = 0;
    return 0;
}
b32 os_window_is_drop_hovering(i32 *ox, i32 *oy) {
    if (ox) *ox = 0;
    if (oy) *oy = 0;
    return 0;
}

void os_clipboard_set(Str s) { cstr_copy(g_vui_clip, (isize)sizeof(g_vui_clip), s); }
Str  os_clipboard_get(Arena *a) {
    return g_vui_clip[0] ? str_clone(a, str_from_cstr(g_vui_clip)) : STR_EMPTY;
}

void os_http_preconnect(const char *u) { (void)u; }
void os_http_get_batch(OS_HttpBatchPullFn p, OS_HttpBatchDoneFn d, void *c) {
    (void)p;
    (void)d;
    (void)c;
}
void os_http_batch_wake(void) {}

u64 os_video_ram_bytes(i32 *out_cnt) {
    if (out_cnt) *out_cnt = 0;
    return 0;
}
void os_video_prewarm(void) {}
void os_video_set_cache_dir(const char *dir) {
    (void)dir;
}
b32 os_video_is_cached(const char *url) {
    (void)url;
    return 1;
}
OS_VideoHandle os_video_open(const char *url, f32 vol, b32 loop) {
    (void)url;
    (void)vol;
    (void)loop;
    return (OS_VideoHandle){ 1 };
}
OS_VideoFrame os_video_poll(OS_VideoHandle h, b32 *out_new) {
    (void)h;
    if (out_new) *out_new = 0;
    vui_init_synthetic_thumb();
    return (OS_VideoFrame){
        .pixels = g_vui_thumb_px, .w = 160, .h = 120,
        .pos_sec = 4.0, .dur_sec = 18.0, .ready = 1, .playing = 1, .has_audio = 1,
    };
}
void os_video_set_playing(OS_VideoHandle h, b32 p) {
    (void)h;
    (void)p;
}
void os_video_set_volume(OS_VideoHandle h, f32 v, b32 m) {
    (void)h;
    (void)v;
    (void)m;
}
void os_video_set_loop(OS_VideoHandle h, b32 l) {
    (void)h;
    (void)l;
}
void os_video_seek(OS_VideoHandle h, f64 s, b32 a) {
    (void)h;
    (void)s;
    (void)a;
}
void os_video_close(OS_VideoHandle h) { (void)h; }

ChanNetStats chan_net_stats(void) { return (ChanNetStats){.starts = 120, .active = 2, .cdn_until = 120}; }
void chan_net_allow_retry(const char *url) { (void)url; }
void chan_jobs_init(void) {}
void chan_jobs_shutdown(void) {}
void chan_schedule_cache_prune(void) {}
void chan_clipboard_copy_media_async(const char *u) { (void)u; }
b32  chan_clipboard_poll_status(char out_msg[ERR_CAP]) {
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
Str chan_read_config_file(Arena *a) {
    return g_vui_config_len > 0 ? str_clone(a, str_make(g_vui_config, g_vui_config_len)) : STR_EMPTY;
}
i64  chan_config_mtime_sec(void) { return 0; }
void os_decoded_image_free(OS_DecodedImage *img) {
    if (!img) return;
    os_mem_free(img->pixels);
    os_mem_free(img->delays_ms);
    mem_zero(img, sizeof(*img));
}
void chan_qr_event_free(ChanQrEvent *ev) {
    if (!ev) return;
    os_decoded_image_free(&ev->preview);
    os_decoded_image_free(&ev->cap_img);
    os_decoded_image_free(&ev->cap_bg);
    mem_zero(ev, sizeof(*ev));
}
u64 chan_qr_pick_file_async(void) { return 1; }
u64 chan_qr_load_file_async(const char *p) {
    (void)p;
    return 1;
}
u64 chan_qr_fetch_captcha_async(const char *b, i64 t, const char *pc) {
    (void)b;
    (void)t;
    (void)pc;
    return 1;
}
static ChanQrEvent g_vui_qr_ev = {0};
static b32         g_vui_qr_has_ev = 0;
u64 chan_qr_submit_post_async(const ChanPostForm *f) {
    (void)f;
    return 1;
}
b32 chan_qr_poll_event(ChanQrEvent *out) {
    if (!g_vui_qr_has_ev || !out) return 0;
    *out = g_vui_qr_ev;
    mem_zero(&g_vui_qr_ev, sizeof(g_vui_qr_ev));
    g_vui_qr_has_ev = 0;
    return 1;
}
void chan_write_config_file(Str s) {
    isize n = isize_min(s.len, (isize)sizeof(g_vui_config) - 1);
    if (n > 0) mem_copy(g_vui_config, s.data, (usize)n);
    g_vui_config[n] = 0;
    g_vui_config_len = n;
}
u64 chan_http_fetch_async(ChanHttpKind k, const char *u, const char *i, const char *b, i64 t, i32 ti) {
    (void)k;
    (void)u;
    (void)i;
    (void)b;
    (void)t;
    (void)ti;
    return 1;
}
b32  chan_http_poll_result(ChanHttpResult *out) {
    (void)out;
    return 0;
}
void chan_http_result_free(ChanHttpResult *res) { (void)res; }
ChanImageView chan_image_request(u64 kh, const char *u, i32 mw, i32 mh, b32 is_t, f64 now, b32 *nr) {
    (void)kh;
    (void)u;
    (void)mw;
    (void)mh;
    (void)is_t;
    (void)now;
    (void)nr;
    vui_init_synthetic_thumb();
    return (ChanImageView){ .pixels = g_vui_thumb_px, .w = 160, .h = 120, .ready = 1 };
}
void chan_image_prefetch_batch(const ChanThumbPrefetchItem *items, i32 count, ChanThumbUrgency urg) {
    (void)items;
    (void)count;
    (void)urg;
}
void chan_image_bump_view_gen(void) {}
void chan_prefetch_catalog_thumbs(const CatalogData *c, i32 tm, i32 mc) {
    (void)c;
    (void)tm;
    (void)mc;
}
void chan_prefetch_thread_thumbs(const ThreadData *td, i32 om, i32 rm, i32 mc) {
    (void)td;
    (void)om;
    (void)rm;
    (void)mc;
}
void chan_prefetch_thread_images(const ThreadData *td, i32 mw, i32 mh, i32 mc) {
    (void)td;
    (void)mw;
    (void)mh;
    (void)mc;
}
void chan_image_prefetch_media(u64 kh, const char *u, i32 mw, i32 mh) {
    (void)kh;
    (void)u;
    (void)mw;
    (void)mh;
}
void chan_image_evict_idle(f64 n, f64 mm, f64 mt) {
    (void)n;
    (void)mm;
    (void)mt;
}
void chan_image_end_frame(void) {}
void chan_image_flush_retired(void) {}
void chan_image_clear_ram_cache(void) {}
isize chan_image_ram_snapshot(ChanImgRamItem *out, isize cap, u64 *ret) {
    (void)out;
    (void)cap;
    if (ret) *ret = 0;
    return 0;
}
void chan_save_media_async(const char *u, const char *fn) {
    (void)u;
    (void)fn;
}
isize chan_load_cached_boards(Arena *a, Board **out, i64 *age) {
    (void)a;
    (void)out;
    (void)age;
    return 0;
}
b32 chan_load_cached_catalog(const char *b, CatalogData *c, char lm[LM_CAP]) {
    (void)b;
    (void)c;
    if (lm) lm[0] = 0;
    return 0;
}
