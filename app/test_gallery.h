#pragma once

/*
 * Unit tests for 4chan X-Style Thread Media Gallery Mode (included by app/test_core.c).
 */

#include "app/chan_gallery.h"

static void test_gallery_mode(void) {
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    CHECK(app != 0);
    g_mock_config_len = 0;
    app_init(app);

    /* Seed a thread with mixed images, a text-only post, a deleted file, and a video */
    app_create_tab(app, VIEW_THREAD, "g", 9001, STR("Gallery Test Thread"), 0, 1, 0);
    BrowserTab *tab = app_cur_tab(app);
    CHECK(tab != 0);
    tab->thread.arena = arena_create(KB(128));
    Str th_json = STR(
        "{\"posts\":["
        "{\"no\":9001,\"resto\":0,\"time\":1700000000,\"now\":\"12/29/26(Tue)10:00:00\",\"name\":\"Anon\",\"sub\":\"Gallery Test\",\"com\":\"OP img\",\"tim\":50001,\"filename\":\"first\",\"ext\":\".png\",\"fsize\":12000,\"w\":1280,\"h\":720,\"tn_w\":250,\"tn_h\":140},"
        "{\"no\":9002,\"resto\":9001,\"time\":1700000100,\"now\":\"12/29/26(Tue)10:01:00\",\"name\":\"Anon\",\"com\":\"Text only post\"},"
        "{\"no\":9003,\"resto\":9001,\"time\":1700000200,\"now\":\"12/29/26(Tue)10:02:00\",\"name\":\"Anon\",\"com\":\"Deleted file\",\"tim\":50003,\"filename\":\"gone\",\"ext\":\".jpg\",\"filedeleted\":1},"
        "{\"no\":9004,\"resto\":9001,\"time\":1700000300,\"now\":\"12/29/26(Tue)10:03:00\",\"name\":\"Anon\",\"com\":\"Video clip\",\"tim\":50004,\"filename\":\"clip\",\"ext\":\".webm\",\"fsize\":900000,\"w\":640,\"h\":480,\"tn_w\":125,\"tn_h\":94},"
        "{\"no\":9005,\"resto\":9001,\"time\":1700000400,\"now\":\"12/29/26(Tue)10:04:00\",\"name\":\"Anon\",\"com\":\"Last img\",\"tim\":50005,\"filename\":\"last\",\"ext\":\".jpg\",\"fsize\":50000,\"w\":800,\"h\":600,\"tn_w\":125,\"tn_h\":94}"
        "]}");
    CHECK(boundary_parse_thread_json(&tab->thread, STR("g"), 9001, th_json));
    tab->has_thread = 1;
    tab->fetch_state = TAB_FETCH_IDLE;

    /* Count skips text-only and filedeleted posts */
    CHECK(gallery_count_media(tab) == 3);

    /* Open via G key from thread view */
    i32 fb_w = 1024;
    i32 fb_h = 640;
    u32 *fb = (u32 *)os_mem_calloc((usize)(fb_w * fb_h), sizeof(u32));
    CHECK(fb != 0);
    SwCanvas cv = {0};
    canvas_init(&cv, fb, fb_w, fb_h);

    OS_Input inp = {0};
    inp.win_w = fb_w;
    inp.win_h = fb_h;
    inp.focused = 1;
    inp.visible = 1;
    inp.mouse_in_window = 1;
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_G, 0 };
    inp.key_count = 1;
    (void)app_update_and_render(app, &inp, &cv, 10.0);
    CHECK(app->gallery.open == 1);
    CHECK(app->gallery.cur_post_no == 9001);

    /* Next (Right arrow) steps 9001 -> 9004 (skips text-only 9002 & deleted 9003) */
    inp.key_count = 1;
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_RIGHT, 0 };
    (void)app_update_and_render(app, &inp, &cv, 10.1);
    CHECK(app->gallery.open == 1);
    CHECK(app->gallery.cur_post_no == 9004);
    CHECK(app->gallery.vid_opened == 1);
    CHECK(app->gallery.vid_post_no == 9004);

    /* Next (J) steps 9004 -> 9005 and closes video cleanly */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_J, 0 };
    (void)app_update_and_render(app, &inp, &cv, 10.2);
    CHECK(app->gallery.cur_post_no == 9005);
    CHECK(app->gallery.vp.video.id == 0);

    /* Wrapping Next steps 9005 -> 9001 */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_RIGHT, 0 };
    (void)app_update_and_render(app, &inp, &cv, 10.3);
    CHECK(app->gallery.cur_post_no == 9001);

    /* Wrapping Prev (K) steps 9001 -> 9005 */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_K, 0 };
    (void)app_update_and_render(app, &inp, &cv, 10.4);
    CHECK(app->gallery.cur_post_no == 9005);

    /* Home -> first (9001), End -> last (9005) */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_HOME, 0 };
    (void)app_update_and_render(app, &inp, &cv, 10.5);
    CHECK(app->gallery.cur_post_no == 9001);
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_END, 0 };
    (void)app_update_and_render(app, &inp, &cv, 10.6);
    CHECK(app->gallery.cur_post_no == 9005);

    /* Fit mode cycle (F) & Hide thumbnails (H) persist to config.ini */
    CHECK(app->gallery_fit_mode == GAL_FIT_BOTH);
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_F, 0 };
    (void)app_update_and_render(app, &inp, &cv, 10.7);
    CHECK(app->gallery_fit_mode == GAL_FIT_WIDTH);
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_H, 0 };
    (void)app_update_and_render(app, &inp, &cv, 10.8);
    CHECK(app->gallery_hide_thumbs == 1);
    app_save_config(app);
    AppState *reloaded = (AppState *)os_mem_calloc(1, sizeof(AppState));
    CHECK(reloaded != 0);
    app_init(reloaded);
    CHECK(reloaded->gallery_fit_mode == GAL_FIT_WIDTH);
    CHECK(reloaded->gallery_hide_thumbs == 1);
    app_shutdown(reloaded);
    os_mem_free(reloaded);

    /* Slideshow (S) auto-advances static image once gallery_slide_sec elapses */
    static u32 dummy_px[16];
    g_mock_img_override = (ChanImageView){ .pixels = dummy_px, .w = 4, .h = 4, .ready = 1 };
    g_mock_img_override_non_thumb = 1;
    /* At 9005 with last_dir == -1, adjacent item is 9004 (.webm): never preloaded! */
    g_mock_prefetch_media_calls = 0;
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_S, 0 };
    (void)app_update_and_render(app, &inp, &cv, 20.0);
    CHECK(app->gallery.slideshow == 1);
    CHECK(gallery_next_timer_sec(app) > 20.0);
    CHECK(g_mock_prefetch_media_calls == 0);
    /* Advance slideshow: 9005 -> 9001 (+1 direction) */
    inp.key_count = 0;
    (void)app_update_and_render(app, &inp, &cv, 20.0 + app->tw.gallery_slide_sec + 0.1);
    CHECK(app->gallery.cur_post_no == 9001);
    /* Stepping backward 9001 -> 9005 sets dir=-1; stepping forward to 9005 sets dir=+1 -> preloads 9001 (.png) */
    app->gallery.last_dir = 1;
    app->gallery.cur_post_no = 9005;
    app->gallery.preloaded_hash = 0;
    (void)app_update_and_render(app, &inp, &cv, 26.0);
    CHECK(g_mock_prefetch_media_calls == 1);
    g_mock_img_override_non_thumb = 0;

    /* Esc closes gallery cleanly */
    inp.key_count = 1;
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_ESCAPE, 0 };
    (void)app_update_and_render(app, &inp, &cv, 30.0);
    CHECK(app->gallery.open == 0);
    CHECK(app->gallery.vp.video.id == 0);

    /* Open directly on a specific post (9004 video) and verify tab switch closes gallery + video */
    gallery_open(app, tab, 9004, 31.0);
    inp.key_count = 0;
    (void)app_update_and_render(app, &inp, &cv, 31.1);
    CHECK(app->gallery.open == 1);
    CHECK(app->gallery.cur_post_no == 9004);
    CHECK(app->gallery.vp.video.id != 0);

    app_switch_tab(app, 0);
    CHECK(app->gallery.open == 0);
    CHECK(app->gallery.vp.video.id == 0);

    os_mem_free(fb);
    app_shutdown(app);
    os_mem_free(app);
}
