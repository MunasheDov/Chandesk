#pragma once

/*
 * Unit tests for Rect cut/layout primitives, main bar Home/Sort/View buttons,
 * SORT_PPM (posts per minute), and Classic board view rendering.
 * Included by app/test_core.c. Pure C11, zero libc, zero OS headers.
 */

#include "base/base_prof.h"
#include "app/chan_scroll_blit.h"

static void test_rect_cut_primitives(void) {
    Rect r = rect_make(10, 20, 100, 80);

    Rect l = rect_cut_left(&r, 30);
    CHECK(l.x == 10 && l.y == 20 && l.w == 30 && l.h == 80);
    CHECK(r.x == 40 && r.y == 20 && r.w == 70 && r.h == 80);

    Rect rt = rect_cut_right(&r, 20);
    CHECK(rt.x == 90 && rt.y == 20 && rt.w == 20 && rt.h == 80);
    CHECK(r.x == 40 && r.y == 20 && r.w == 50 && r.h == 80);

    Rect t = rect_cut_top(&r, 15);
    CHECK(t.x == 40 && t.y == 20 && t.w == 50 && t.h == 15);
    CHECK(r.x == 40 && r.y == 35 && r.w == 50 && r.h == 65);

    Rect b = rect_cut_bottom(&r, 25);
    CHECK(b.x == 40 && b.y == 75 && b.w == 50 && b.h == 25);
    CHECK(r.x == 40 && r.y == 35 && r.w == 50 && r.h == 40);

    /* Over-cut clamping: w/h must never go negative */
    Rect big_l = rect_cut_left(&r, 999);
    CHECK(big_l.x == 40 && big_l.w == 50 && r.w == 0 && r.x == 90);
    r = rect_make(10, 20, 40, 30);
    Rect big_r = rect_cut_right(&r, 999);
    CHECK(big_r.x == 10 && big_r.w == 40 && r.w == 0);
    r = rect_make(10, 20, 40, 30);
    Rect big_t = rect_cut_top(&r, 999);
    CHECK(big_t.y == 20 && big_t.h == 30 && r.h == 0 && r.y == 50);
    r = rect_make(10, 20, 40, 30);
    Rect big_b = rect_cut_bottom(&r, 999);
    CHECK(big_b.y == 20 && big_b.h == 30 && r.h == 0);

    /* Getters, padding, and centers */
    Rect g = rect_make(10, 20, 100, 60);
    Rect gl = rect_get_left(g, 12);
    CHECK(gl.x == 10 && gl.y == 20 && gl.w == 12 && gl.h == 60);
    Rect gr = rect_get_right(g, 12);
    CHECK(gr.x == 98 && gr.y == 20 && gr.w == 12 && gr.h == 60);
    Rect gt = rect_get_top(g, 8);
    CHECK(gt.x == 10 && gt.y == 20 && gt.w == 100 && gt.h == 8);
    Rect gb = rect_get_bottom(g, 8);
    CHECK(gb.x == 10 && gb.y == 72 && gb.w == 100 && gb.h == 8);

    Rect p = rect_pad(g, 5);
    CHECK(p.x == 15 && p.y == 25 && p.w == 90 && p.h == 50);
    Rect pxy = rect_pad_xy(g, 10, 5);
    CHECK(pxy.x == 20 && pxy.y == 25 && pxy.w == 80 && pxy.h == 50);
    Rect pbig = rect_pad(g, 500);
    CHECK(pbig.w == 0 && pbig.h == 0);

    Rect cx = rect_center_x(g, 40);
    CHECK(cx.x == 40 && cx.y == 20 && cx.w == 40 && cx.h == 60);
    Rect cy = rect_center_y(g, 20);
    CHECK(cy.x == 10 && cy.y == 40 && cy.w == 100 && cy.h == 20);
}

static void test_main_bar_home_sort_and_classic_view(void) {
    enum { W = 1280, H = 720, NAV_BTN_W = 26, NAV_GAP = 3, NAV_X0 = 6 };
    u32 *fb = (u32 *)os_mem_calloc((isize)W * (isize)H, sizeof(u32));
    SwCanvas cv;
    canvas_init(&cv, fb, W, H);

    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    app->theme_id = THEME_YOTSUBA_B;
    app->board_view_mode = BOARD_DISP_CATALOG;

    i64 prev_time = g_mock_unix_time;
    g_mock_unix_time = 10000;

    CatalogData *cat = app_alloc_catalog_slot(app, "g");
    cat->arena = arena_create(KB(64));
    Str cjson = STR(
        "[{\"page\":1,\"threads\":["
        "{\"no\":101,\"resto\":0,\"time\":4000,\"now\":\"01/01\",\"sub\":\"Slow\",\"com\":\"OP 101\",\"replies\":100,\"images\":5,"
         "\"omitted_posts\":98,\"omitted_images\":5,"
         "\"last_replies\":[{\"no\":111,\"resto\":101,\"time\":9900,\"now\":\"01/01\",\"com\":\"r101a\"},"
                           "{\"no\":112,\"resto\":101,\"time\":9950,\"now\":\"01/01\",\"com\":\"r101b\"}]},"
        "{\"no\":102,\"resto\":0,\"time\":9400,\"now\":\"01/01\",\"sub\":\"Fast\",\"com\":\"OP 102\",\"replies\":50,\"images\":2,"
         "\"omitted_posts\":48,\"omitted_images\":2,"
         "\"last_replies\":[{\"no\":121,\"resto\":102,\"time\":9910,\"now\":\"01/01\",\"com\":\"r102a\"},"
                           "{\"no\":122,\"resto\":102,\"time\":9960,\"now\":\"01/01\",\"com\":\"r102b\"}]},"
        "{\"no\":103,\"resto\":0,\"time\":9700,\"now\":\"01/01\",\"sub\":\"Mid\",\"com\":\"OP 103\",\"replies\":10,\"images\":1,"
         "\"omitted_posts\":8,\"omitted_images\":1,"
         "\"last_replies\":[{\"no\":131,\"resto\":103,\"time\":9920,\"now\":\"01/01\",\"com\":\"r103a\"},"
                           "{\"no\":132,\"resto\":103,\"time\":9970,\"now\":\"01/01\",\"com\":\"r103b\"}]}"
        "]}]");
    CHECK(boundary_parse_catalog_json(cat, STR("g"), cjson));
    CHECK(cat->thread_count == 3);
    CHECK(cat->threads[0].omitted_posts == 98 && cat->threads[0].omitted_images == 5);
    CHECK(cat->threads[0].last_reply_count == 2 && cat->threads[0].last_replies[0].no == 111);

    BrowserTab *tab = &app->tabs[0];
    tab->history_len = 1;
    tab->history_idx = 0;
    tab->history[0].kind = VIEW_CATALOG;
    cstr_copy_cstr(tab->history[0].board, (isize)sizeof(tab->history[0].board), "g");
    tab->history[0].thread_no = 0;
    tab->sort_mode = SORT_BUMP;

    OS_Input inp;
    mem_zero(&inp, sizeof(inp));
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 0.1);

    /* Home button disabled on /g/ board view */
    i32 home_x = NAV_X0 + (NAV_BTN_W + NAV_GAP) * 3 + NAV_BTN_W / 2;
    i32 bar_mid_y = (i32)app->tw.tab_bar_h + 14;
    inp.mouse_x = home_x;
    inp.mouse_y = bar_mid_y;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 0.15);
    CHECK(tab->history_len == 1 && tab->history_idx == 0);
    CHECK(tab->history[0].kind == VIEW_CATALOG);

    /* Open Sort popover via POP_SORT, set SORT_REPLIES then SORT_PPM */
    app_toggle_popover(app, tab, POP_SORT);
    CHECK(app->popover == POP_SORT);
    tab->sort_mode = SORT_REPLIES;
    CHECK(tab->sort_mode == SORT_REPLIES);
    tab->sort_mode = SORT_PPM;
    CHECK(tab->sort_mode == SORT_PPM);
    app_close_popover(app, tab, 1);
    CHECK(tab->sort_mode == SORT_PPM);

    /* Render in Catalog view with SORT_PPM */
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 0.2);

    /* Verify non-blank canvas */
    CHECK(fb[(H / 2) * W + (W / 2)] != 0);

    /* Render in Classic board view with SORT_PPM */
    app->board_view_mode = BOARD_DISP_CLASSIC;
    tab->layout_gen++;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 0.25);
    CHECK(tab->post_heights[0] > 0);
    CHECK(cat->threads[1].token_count > 0 || cat->threads[0].token_count > 0);

    /* Switch back to Catalog and click first card -> should open thread 102 (highest PPM) */
    app->board_view_mode = BOARD_DISP_CATALOG;
    tab->layout_gen++;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 0.3);

    inp.mouse_x = 80;
    inp.mouse_y = (i32)app->tw.tab_bar_h + (i32)app->tw.top_bar_h + 120;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 0.35);
    CHECK(tab->history[tab->history_idx].kind == VIEW_THREAD);
    CHECK(tab->history[tab->history_idx].thread_no == 102);

    /* On thread view, POP_SORT closes / cannot remain open */
    app->popover = POP_SORT;
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 0.4);
    CHECK(app->popover == POP_NONE);

    /* Click Home icon button on thread view -> returns to /g/ catalog */
    inp.mouse_x = home_x;
    inp.mouse_y = bar_mid_y;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 0.45);
    CHECK(tab->history[tab->history_idx].kind == VIEW_CATALOG);
    CHECK(cstr_eq(tab->history[tab->history_idx].board, "g"));

    /* Catalog search via URL / shorthand (vg/egg, /vg/egg, catalog#s=..., percent-decoding) */
    {
        Str sb = STR_EMPTY;
        Str sq = STR_EMPTY;
        i64 st = 0;
        i64 sp = 0;
        CHECK(parse_4chan_ref_ex(STR("vg/egg"), 1, &sb, &st, &sp, &sq));
        CHECK(str_eq(sb, STR("vg")) && st == 0 && str_eq(sq, STR("egg")));

        CHECK(parse_4chan_ref_ex(STR("/vg/egg"), 1, &sb, &st, &sp, &sq));
        CHECK(str_eq(sb, STR("vg")) && st == 0 && str_eq(sq, STR("egg")));

        CHECK(parse_4chan_ref_ex(STR("https://boards.4chan.org/vg/egg"), 1, &sb, &st, &sp, &sq));
        CHECK(str_eq(sb, STR("vg")) && st == 0 && str_eq(sq, STR("egg")));

        CHECK(parse_4chan_ref_ex(STR("https://boards.4chan.org/vg/catalog#s=elden%20ring"), 1, &sb, &st, &sp, &sq));
        CHECK(str_eq(sb, STR("vg")) && st == 0 && str_eq(sq, STR("elden%20ring")));

        CHECK(parse_4chan_ref_ex(STR("vg/catalog/egg"), 1, &sb, &st, &sp, &sq));
        CHECK(str_eq(sb, STR("vg")) && st == 0 && str_eq(sq, STR("egg")));

        CHECK(parse_4chan_ref_ex(STR(">>>/vg/egg"), 1, &sb, &st, &sp, &sq));
        CHECK(str_eq(sb, STR("vg")) && st == 0 && str_eq(sq, STR("egg")));

        CHECK(parse_4chan_ref_ex(STR("g/c++"), 1, &sb, &st, &sp, &sq));
        CHECK(str_eq(sb, STR("g")) && st == 0 && str_eq(sq, STR("c++")));

        CHECK(parse_4chan_ref_ex(STR("vg/123456"), 1, &sb, &st, &sp, &sq));
        CHECK(str_eq(sb, STR("vg")) && st == 123456 && sq.len == 0);

        /* Seed /vg/ catalog with 2 threads: only #202 matches "egg" */
        CatalogData *vg_cat = app_alloc_catalog_slot(app, "vg");
        vg_cat->arena = arena_create(KB(32));
        Str vg_json = STR(
            "[{\"page\":1,\"threads\":["
            "{\"no\":201,\"resto\":0,\"time\":9000,\"now\":\"01/01\",\"sub\":\"Other\",\"com\":\"unrelated\",\"replies\":10,\"images\":1},"
            "{\"no\":202,\"resto\":0,\"time\":9001,\"now\":\"01/01\",\"sub\":\"/egg/ - Elden\",\"com\":\"egg general\",\"replies\":5,\"images\":1}"
            "]}]");
        CHECK(boundary_parse_catalog_json(vg_cat, STR("vg"), vg_json));

        textbox_set(&app->jump_box, STR("vg/egg"));
        app_handle_jump_submit(app);
        CHECK(tab_cur_entry_c(tab)->kind == VIEW_CATALOG);
        CHECK(cstr_eq(tab_cur_entry_c(tab)->board, "vg"));
        CHECK(str_eq(textbox_str(&tab->filter_box), STR("egg")));
        CHECK(app->find_open == 1);
        CHECK(str_eq(textbox_str(&app->jump_box), STR("https://boards.4chan.org/vg/catalog#s=egg")));

        /* Render filtered /vg/ catalog after dirtying scrollbar strip -> stale hover pixels must clear */
        app->board_view_mode = BOARD_DISP_CATALOG;
        tab->sort_mode = SORT_BUMP;
        inp.btn_down[OS_MBTN_LEFT] = 0;
        inp.btn_pressed[OS_MBTN_LEFT] = 0;
        i32 dirty_y = (i32)app->tw.tab_bar_h + (i32)app->tw.top_bar_h + 100;
        fb[dirty_y * W + (W - 2)] = 0xFF55AAFFu;
        canvas_init(&cv, fb, W, H);
        app_update_and_render(app, &inp, &cv, 0.5);
        CHECK(fb[dirty_y * W + (W - 2)] == color_pack_xrgb(app_theme(app)->page_bg));

        inp.mouse_x = 80;
        inp.mouse_y = (i32)app->tw.tab_bar_h + (i32)app->tw.top_bar_h + 120;
        inp.btn_down[OS_MBTN_LEFT] = 1;
        inp.btn_pressed[OS_MBTN_LEFT] = 1;
        canvas_init(&cv, fb, W, H);
        app_update_and_render(app, &inp, &cv, 0.55);
        CHECK(tab_cur_entry_c(tab)->kind == VIEW_THREAD && tab_cur_entry_c(tab)->thread_no == 202);

        /* Percent-encoded #s=elden%20ring decodes spaces */
        textbox_set(&app->jump_box, STR("https://boards.4chan.org/vg/catalog#s=elden%20ring"));
        app_handle_jump_submit(app);
        CHECK(tab_cur_entry_c(tab)->kind == VIEW_CATALOG);
        CHECK(str_eq(textbox_str(&tab->filter_box), STR("elden ring")));
        CHECK(app->find_open == 1);

        /* Submitting plain "vg" clears catalog search and closes find bar */
        textbox_set(&app->jump_box, STR("vg"));
        app_handle_jump_submit(app);
        CHECK(tab_cur_entry_c(tab)->kind == VIEW_CATALOG);
        CHECK(textbox_str(&tab->filter_box).len == 0);
        CHECK(app->find_open == 0);
        CHECK(str_eq(textbox_str(&app->jump_box), STR("https://boards.4chan.org/vg/catalog")));
    }

    g_mock_unix_time = prev_time;
    app_shutdown(app);
    os_mem_free(app);
    os_mem_free(fb);
}

static void test_aggressive_thumb_prefetch(void) {
    g_mock_config_len = 0;
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    CHECK(app->tw.catalog_prefetch_n == 36);
    CHECK(app->tw.idle_thumb_evict_sec >= 180.0);

    /* Build a 60-thread catalog with media on every OP and on every last_reply */
    CatalogData *cat = app_alloc_catalog_slot(app, "g");
    cat->arena = arena_create(KB(512));
    cat->threads = arena_push(&cat->arena, Post, 60);
    cat->thread_count = 60;
    cat->fetched_at = 1.0;
    for (i32 i = 0; i < 60; ++i) {
        Post *p = &cat->threads[i];
        p->no = 1000 + i;
        p->resto = 0;
        p->board = STR("g");
        p->tim = 9000000 + i;
        p->has_tim = 1;
        p->ext = STR(".jpg");
        p->w = 800;
        p->h = 600;
        p->tn_w = 200;
        p->tn_h = 150;
        p->thumb_url = str_fmt(&cat->arena, "https://i.4cdn.org/g/%llds.jpg", (i64)p->tim);
        p->thumb_hash = hash64_str(p->thumb_url);
        p->media_url = str_fmt(&cat->arena, "https://i.4cdn.org/g/%lld.jpg", (i64)p->tim);
        p->media_hash = hash64_str(p->media_url);
        p->sub = str_fmt(&cat->arena, "Thread %d", i);
        p->teaser = STR("body");
        p->search_blob = p->sub;
        p->last_replies = arena_push(&cat->arena, Post, 1);
        p->last_reply_count = 1;
        Post *rp = &p->last_replies[0];
        rp->no = 2000 + i;
        rp->resto = p->no;
        rp->board = STR("g");
        rp->tim = 9500000 + i;
        rp->has_tim = 1;
        rp->ext = STR(".jpg");
        rp->w = 640;
        rp->h = 480;
        rp->tn_w = 125;
        rp->tn_h = 94;
        rp->thumb_url = str_fmt(&cat->arena, "https://i.4cdn.org/g/%llds.jpg", (i64)rp->tim);
        rp->thumb_hash = hash64_str(rp->thumb_url);
    }

    i32 W = 1280;
    i32 H = 720;
    u32 *fb = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    SwCanvas cv = {0};
    OS_Input inp = {0};
    inp.win_w = W;
    inp.win_h = H;
    inp.focused = 1;
    BrowserTab *tab = app_cur_tab(app);

    /* 1. Catalog grid lookahead prefetches far beyond the old 2 rows */
    app->board_view_mode = BOARD_DISP_CATALOG;
    mock_reset_prefetch_counters();
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.0);
    CHECK(g_mock_prefetch_batch_calls >= 1);
    CHECK(g_mock_prefetch_batch_items >= 12);
    CHECK(g_mock_prefetch_last_urg == CHAN_THUMB_URG_NEAR);
    CHECK(app->scroll_blit.had_pending_media == 1);

    /* Upward scroll prioritizes rows above viewport first */
    tab->scroll.cur_y = 1200.0f;
    tab->scroll.target_y = 800.0f;
    mock_reset_prefetch_counters();
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.05);
    CHECK(g_mock_prefetch_batch_calls >= 1 && g_mock_prefetch_batch_items > 0);
    CHECK(g_mock_prefetch_first_hash != 0);

    /* 2. Classic board view prefetches both OP and last_reply thumbnails ahead */
    app->board_view_mode = BOARD_DISP_CLASSIC;
    tab->scroll.cur_y = 0.0f;
    tab->scroll.target_y = 0.0f;
    mock_reset_prefetch_counters();
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.1);
    CHECK(g_mock_prefetch_batch_calls >= 1);
    CHECK(g_mock_prefetch_batch_items >= 6);
    CHECK(g_mock_prefetch_last_urg == CHAN_THUMB_URG_NEAR);

    /* 3. Thread view prefetches off-screen post thumbnails ahead and behind */
    tab_navigate_thread(app, app->active_tab, "g", 5555, STR("T"), 0);
    tab = app_cur_tab(app);
    tab->thread.arena = arena_create(KB(256));
    tab->thread.op_no = 5555;
    cstr_copy_cstr(tab->thread.board, (isize)sizeof(tab->thread.board), "g");
    tab->thread.posts = arena_push(&tab->thread.arena, Post, 40);
    tab->thread.post_count = 40;
    for (i32 i = 0; i < 40; ++i) {
        Post *p = &tab->thread.posts[i];
        p->no = 5555 + i;
        p->resto = (i == 0) ? 0 : 5555;
        p->board = STR("g");
        p->tim = 8800000 + i;
        p->has_tim = 1;
        p->ext = STR(".jpg");
        p->w = 800;
        p->h = 600;
        p->tn_w = 125;
        p->tn_h = 94;
        p->thumb_url = str_fmt(&tab->thread.arena, "https://i.4cdn.org/g/%llds.jpg", (i64)p->tim);
        p->thumb_hash = hash64_str(p->thumb_url);
        p->com_plain = STR("Post text");
    }
    tab->has_thread = 1;
    tab->layout_gen++;
    mock_reset_prefetch_counters();
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.2);
    CHECK(g_mock_prefetch_batch_calls >= 1);
    CHECK(g_mock_prefetch_batch_items >= 8);
    CHECK(g_mock_prefetch_last_urg == CHAN_THUMB_URG_NEAR);

    app_shutdown(app);
    os_mem_free(app);
    os_mem_free(fb);
}

static b32 test_pixels_eq(const u32 *a, const u32 *b, usize count) {
    for (usize i = 0; i < count; ++i) {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

static void test_chrome_dirty_overlap_cleanup(void) {
    g_mock_now_sec = 50.0;
    g_mock_config_len = 0;
    g_mock_dpi_scale = 1.0f;
    g_mock_custom_chrome = 1;
    g_mock_maximized = 0;
    g_mock_fullscreen = 0;

    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    app->board_view_mode = BOARD_DISP_CATALOG;

    /* 2 catalog threads: [0] tall image (.jpg), [1] tall video (.webm) */
    CatalogData *cat = app_alloc_catalog_slot(app, "g");
    cat->arena = arena_create(KB(64));
    cat->threads = arena_push(&cat->arena, Post, 2);
    cat->thread_count = 2;
    cat->fetched_at = 50.0;
    for (i32 i = 0; i < 2; ++i) {
        Post *p = &cat->threads[i];
        p->no = 7000 + i;
        p->board = STR("g");
        p->tim = 7700000 + i;
        p->has_tim = 1;
        p->ext = (i == 0) ? STR(".jpg") : STR(".webm");
        p->w = 600;
        p->h = 900;
        p->tn_w = 180;
        p->tn_h = 140;
        p->thumb_url = str_fmt(&cat->arena, "https://i.4cdn.org/g/%llds.jpg", (i64)p->tim);
        p->thumb_hash = hash64_str(p->thumb_url);
        p->media_url = str_fmt(&cat->arena, "https://i.4cdn.org/g/%lld%.*s",
                               (i64)p->tim, (i32)p->ext.len, p->ext.cdata);
        p->media_hash = hash64_str(p->media_url);
        p->sub = (i == 0) ? STR("Image thread") : STR("Video thread");
        p->teaser = STR("hover chrome cleanup test");
        p->search_blob = p->sub;
    }

    i32 W = 1024;
    i32 H = 640;
    u32 *fb0 = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    u32 *fb1 = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    u32 *clean_chrome = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    i32 media_w = 400;
    i32 media_h = 600;
    u32 *media_px = (u32 *)os_mem_calloc((usize)media_w * (usize)media_h, sizeof(u32));
    for (i32 i = 0; i < media_w * media_h; ++i) media_px[i] = 0xFFFF00FFu;

    i32 chrome_h = ui_sc(app->zoom, app->tw.tab_bar_h, 17) + ui_sc(app->zoom, app->tw.top_bar_h, 18);
    usize chrome_px_cnt = (usize)W * (usize)chrome_h;
    CHECK(chrome_h > 30 && chrome_h < H);

    OS_Input inp = {0};
    inp.win_w = W;
    inp.win_h = H;
    inp.focused = 1;
    inp.visible = 1;
    inp.mouse_in_window = 1;
    inp.mouse_x = W - 20;
    inp.mouse_y = H - 80;

    /* Warm both double-buffered slots so chrome_valid == 1 on fb0 and fb1 */
    SwCanvas cv = {0};
    canvas_init(&cv, fb0, W, H);
    app_update_and_render(app, &inp, &cv, 50.0);
    canvas_init(&cv, fb1, W, H);
    app_update_and_render(app, &inp, &cv, 50.02);
    mem_copy(clean_chrome, fb0, chrome_px_cnt * sizeof(u32));
    CHECK(test_pixels_eq(fb0, fb1, chrome_px_cnt));
    CHECK(app->scroll_blit.slots[0].chrome_valid == 1);
    CHECK(app->scroll_blit.slots[1].chrome_valid == 1);

    /* Compute thumbnail hit coordinates for card 0 (image) and card 1 (video) */
    i32 margin_x  = i32_max(8, (i32)(app->tw.catalog_margin_x * app->zoom));
    i32 col_gap   = i32_max(8, (i32)(app->tw.catalog_col_gap * app->zoom));
    i32 card_w    = i32_max(105, (i32)(app->tw.catalog_card_w * app->zoom));
    i32 sbar_w    = ui_sc(app->zoom, app->tw.sbar_w, 8);
    i32 vp_w      = W - sbar_w;
    i32 avail_w   = i32_max(card_w, vp_w - margin_x * 2);
    i32 cols      = i32_max(1, (avail_w + col_gap) / (card_w + col_gap));
    i32 grid_w    = cols * card_w + (cols - 1) * col_gap;
    i32 grid_x0   = margin_x + i32_max(0, (avail_w - grid_w) / 2);
    i32 card0_x   = grid_x0 + card_w / 2;
    i32 card1_x   = grid_x0 + (card_w + col_gap) + card_w / 2;
    i32 thumb_y   = chrome_h + margin_x + 40;

    /* 1. Hover image overlaps top chrome (full height preserved), then cleans up immediately */
    g_mock_img_override = (ChanImageView){ .pixels = media_px, .w = media_w, .h = media_h, .ready = 1, .failed = 0 };
    g_mock_img_override_non_thumb = 1;
    inp.mouse_x = card0_x;
    inp.mouse_y = thumb_y;
    canvas_init(&cv, fb0, W, H);
    app_update_and_render(app, &inp, &cv, 50.04);
    CHECK(app->hover_media.active == 1 && !app->hover_media.is_video);
    /* Verify hover image actually overlapped top chrome (full vertical space kept) */
    CHECK(!test_pixels_eq(fb0, clean_chrome, chrome_px_cnt));
    CHECK(app->scroll_blit.slots[0].chrome_valid == 0);

    /* Shrink hover image below chrome while still hovering: exposed top chrome must clean up */
    g_mock_img_override.h = 40;
    canvas_init(&cv, fb0, W, H);
    app_update_and_render(app, &inp, &cv, 50.05);
    CHECK(app->hover_media.active == 1 && !app->hover_media.is_video);
    CHECK(test_pixels_eq(fb0, clean_chrome, chrome_px_cnt));
    CHECK(app->scroll_blit.slots[0].chrome_valid == 1);

    /* Restore tall image overlapping chrome, then move mouse off thumbnail (staying in viewport) */
    g_mock_img_override.h = media_h;
    canvas_init(&cv, fb0, W, H);
    app_update_and_render(app, &inp, &cv, 50.055);
    CHECK(!test_pixels_eq(fb0, clean_chrome, chrome_px_cnt));
    CHECK(app->scroll_blit.slots[0].chrome_valid == 0);

    inp.mouse_x = W - 20;
    inp.mouse_y = H - 80;
    canvas_init(&cv, fb0, W, H);
    app_update_and_render(app, &inp, &cv, 50.06);
    CHECK(app->hover_media.active == 0);
    CHECK(test_pixels_eq(fb0, clean_chrome, chrome_px_cnt));
    CHECK(app->scroll_blit.slots[0].chrome_valid == 1);
    g_mock_img_override_non_thumb = 0;

    /* 2. Hover video overlaps top chrome across BOTH double-buffered slots (fb0 & fb1) */
    g_mock_vid_frame_override = (OS_VideoFrame){ .pixels = media_px, .w = media_w, .h = media_h, .ready = 1, .playing = 1 };
    g_mock_vid_frame_use_override = 1;
    inp.mouse_x = card1_x;
    inp.mouse_y = thumb_y;
    canvas_init(&cv, fb0, W, H);
    app_update_and_render(app, &inp, &cv, 50.08);
    CHECK(app->hover_media.active == 1 && app->hover_media.is_video);
    CHECK(!test_pixels_eq(fb0, clean_chrome, chrome_px_cnt));
    CHECK(app->scroll_blit.slots[0].chrome_valid == 0);

    canvas_init(&cv, fb1, W, H);
    app_update_and_render(app, &inp, &cv, 50.10);
    CHECK(app->hover_media.active == 1 && app->hover_media.is_video);
    CHECK(!test_pixels_eq(fb1, clean_chrome, chrome_px_cnt));
    CHECK(app->scroll_blit.slots[1].chrome_valid == 0);

    /* Leave thumbnail (still in viewport): BOTH fb0 and fb1 must clean up their chrome */
    inp.mouse_x = W - 20;
    inp.mouse_y = H - 80;
    canvas_init(&cv, fb0, W, H);
    app_update_and_render(app, &inp, &cv, 50.12);
    CHECK(app->hover_media.active == 0);
    CHECK(test_pixels_eq(fb0, clean_chrome, chrome_px_cnt));
    CHECK(app->scroll_blit.slots[0].chrome_valid == 1);

    canvas_init(&cv, fb1, W, H);
    app_update_and_render(app, &inp, &cv, 50.14);
    CHECK(test_pixels_eq(fb1, clean_chrome, chrome_px_cnt));
    CHECK(app->scroll_blit.slots[1].chrome_valid == 1);

    /* 3. Verify chrome skip fast-path still works once clean */
    {
        u64 sig = 0;
        const BrowserTab *ctab = app_cur_tab(app);
        canvas_init(&cv, fb0, W, H);
        CHECK(scroll_blit_can_skip_chrome(app, &cv, ctab, tab_cur_entry_c(ctab), &inp, chrome_h, &sig) == 1);
    }

    /* 4. Find bar erases 1px border at viewport.y - 1; closing it cleanly restores top chrome */
    app->find_open = 1;
    app->find_anim = 1.0f;
    canvas_init(&cv, fb0, W, H);
    app_update_and_render(app, &inp, &cv, 50.16);
    CHECK(!test_pixels_eq(fb0, clean_chrome, chrome_px_cnt));
    CHECK(app->scroll_blit.slots[0].chrome_valid == 0);

    app->find_open = 0;
    app->find_anim = 0.0f;
    canvas_init(&cv, fb0, W, H);
    app_update_and_render(app, &inp, &cv, 50.18);
    CHECK(test_pixels_eq(fb0, clean_chrome, chrome_px_cnt));
    CHECK(app->scroll_blit.slots[0].chrome_valid == 1);

    g_mock_vid_frame_use_override = 0;
    app_shutdown(app);
    os_mem_free(app);
    os_mem_free(fb0);
    os_mem_free(fb1);
    os_mem_free(clean_chrome);
    os_mem_free(media_px);
}

static void test_url_cache_path(void) {
    char p1[256] = {0};
    char p2[256] = {0};
    char p3[256] = {0};

    CHECK(!base_url_cache_path("", "https://i.4cdn.org/g/123.webm", p1, (isize)sizeof(p1)));
    CHECK(!base_url_cache_path("/tmp/cache", "", p1, (isize)sizeof(p1)));
    CHECK(base_url_cache_path("/tmp/cache", "https://i.4cdn.org/g/123.webm", p1, (isize)sizeof(p1)));
    CHECK(base_url_cache_path("/tmp/cache", "https://i.4cdn.org/g/123.webm", p2, (isize)sizeof(p2)));
    CHECK(str_eq(str_from_cstr(p1), str_from_cstr(p2)));
    CHECK(str_starts_with(str_from_cstr(p1), STR("/tmp/cache/")));
    CHECK(str_ends_with(str_from_cstr(p1), STR(".webm")));

    /* Query string and fragment stripped for extension detection while URL hash stays unique */
    CHECK(base_url_cache_path("/tmp/cache", "https://i.4cdn.org/g/123.mp4?tag=1#top", p3, (isize)sizeof(p3)));
    CHECK(str_ends_with(str_from_cstr(p3), STR(".mp4")));
    CHECK(!str_eq(str_from_cstr(p1), str_from_cstr(p3)));

    /* Extensionless or unsafe extension falls back cleanly to .bin */
    CHECK(base_url_cache_path("/tmp/cache", "https://cdn.example/video/12345", p3, (isize)sizeof(p3)));
    CHECK(str_ends_with(str_from_cstr(p3), STR(".bin")));
    CHECK(base_url_cache_path("/tmp/cache", "https://cdn.example/video/a.toolongext", p3, (isize)sizeof(p3)));
    CHECK(str_ends_with(str_from_cstr(p3), STR(".bin")));

    /* Regression: cold video hover debounce, zero retry storm on failure, and HTTP 429 backoff */
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    i32 W = 800, H = 600;
    u32 *fb = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    SwCanvas cv = {0};
    OS_Input inp = {0};
    inp.win_w = W;
    inp.win_h = H;
    inp.focused = 1;
    inp.mouse_in_window = 1;
    inp.mouse_x = 120;
    inp.mouse_y = 200;

    Post vp1 = {0};
    vp1.has_tim = 1;
    vp1.tim = 1001;
    vp1.ext = STR(".webm");
    vp1.w = 640;
    vp1.h = 480;
    vp1.media_url = STR("https://i.4cdn.org/wsg/1001.webm");
    vp1.media_hash = hash64_str(vp1.media_url);

    Post vp2 = vp1;
    vp2.tim = 1002;
    vp2.media_url = STR("https://i.4cdn.org/wsg/1002.webm");
    vp2.media_hash = hash64_str(vp2.media_url);

    /* 1. Cold video hover debounces for 85ms before calling os_video_open */
    g_mock_vid_is_cached = 0;
    g_mock_vid_frame_use_override = 1;
    g_mock_vid_frame_override = (OS_VideoFrame){ .failed = 1, .http_status = HTTP_NOT_FOUND };
    u32 opens0 = g_mock_vid_open_count;
    app->last_time_sec = 10.0;
    hover_media_trigger(app, &vp1, &inp);
    CHECK(app->hover_media.active == 1 && app->hover_media.vid_open_pending == 1);
    CHECK(g_mock_vid_open_count == opens0);
    b32 nr = 0;
    canvas_init(&cv, fb, W, H);
    draw_hover_media_overlay(app, &cv, 10.04, &nr);
    CHECK(g_mock_vid_open_count == opens0); /* Still debouncing at 40ms */
    draw_hover_media_overlay(app, &cv, 10.10, &nr);
    CHECK(g_mock_vid_open_count == opens0 + 1); /* Fired once at 100ms, immediately saw 404 */
    CHECK(app->hover_media.active == 1 && app->hover_media.failed == 1);

    /* 2. Staying hovered for 10 frames MUST NOT re-open (fixes 60 FPS retry storm) */
    for (i32 f = 0; f < 10; ++f) {
        app->last_time_sec = 10.12 + (f64)f * 0.016;
        hover_media_trigger(app, &vp1, &inp);
        canvas_init(&cv, fb, W, H);
        draw_hover_media_overlay(app, &cv, app->last_time_sec, &nr);
    }
    CHECK(g_mock_vid_open_count == opens0 + 1);

    /* Leaving and re-hovering same failed video within 30s cooldown also stays quiet */
    hover_media_stop(app);
    app->last_time_sec = 15.0;
    hover_media_trigger(app, &vp1, &inp);
    CHECK(app->hover_media.failed == 1 && g_mock_vid_open_count == opens0 + 1);

    /* 3. HTTP 429 latches global CDN backoff while still allowing cached videos to play */
    hover_media_stop(app);
    g_mock_vid_frame_override = (OS_VideoFrame){
        .failed = 1, .http_status = HTTP_TOO_MANY_REQUESTS, .retry_after_sec = 120,
    };
    app->last_time_sec = 20.0;
    hover_media_trigger(app, &vp2, &inp);
    canvas_init(&cv, fb, W, H);
    draw_hover_media_overlay(app, &cv, 20.10, &nr);
    CHECK(g_mock_vid_open_count == opens0 + 2);
    CHECK(app->cdn_rate_limit_until >= 139.0);
    CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR("429")));

    /* Another uncached video during 429 window makes 0 network opens */
    hover_media_stop(app);
    Post vp3 = vp1;
    vp3.tim = 1003;
    vp3.media_url = STR("https://i.4cdn.org/wsg/1003.webm");
    vp3.media_hash = hash64_str(vp3.media_url);
    app->last_time_sec = 25.0;
    hover_media_trigger(app, &vp3, &inp);
    CHECK(app->hover_media.failed == 1 && app->hover_media.fail_http_status == HTTP_TOO_MANY_REQUESTS);
    CHECK(g_mock_vid_open_count == opens0 + 2);

    /* Cached video during 429 window opens immediately (0ms, no network hit) */
    hover_media_stop(app);
    g_mock_vid_is_cached = 1;
    g_mock_vid_frame_override = (OS_VideoFrame){ .ready = 1, .playing = 1, .w = 320, .h = 240 };
    app->last_time_sec = 26.0;
    hover_media_trigger(app, &vp3, &inp);
    CHECK(app->hover_media.failed == 0 && app->hover_media.vid_open_pending == 0);
    CHECK(g_mock_vid_open_count == opens0 + 3);

    g_mock_vid_frame_use_override = 0;
    g_mock_vid_is_cached = 1;
    app_shutdown(app);
    os_mem_free(app);
    os_mem_free(fb);
}
