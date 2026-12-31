#pragma once

#include "platform/os_display_edid.h"
#include "platform/os_font_gpos.h"

/*
 * Additional unit tests included by app/test_core.c:
 * - Cross-thread reply link parsing ("  (Cross-thread)" suffix) & hover card lifecycle
 * - Clearing active text selection when clicking anywhere outside selection / context menu
 */

static void test_cross_thread_links_and_hovercard(void) {
    /* 1. Parsing all cross-thread reply link forms vs same-thread & board-only links */
    Arena a = arena_create(KB(64));
    Str html = STR(
        "<a href=\"/v/thread/555#p556\" class=\"quotelink\">&gt;&gt;&gt;/v/556</a> "
        "<a href=\"//boards.4chan.org/a/thread/777#p778\" class=\"quotelink\">&gt;&gt;&gt;/a/778</a> "
        "<a href=\"/g/res/888#p889\" class=\"quotelink\">&gt;&gt;889</a> "
        "<a href=\"999#p1001\" class=\"quotelink\">&gt;&gt;1001</a> "
        "<a href=\"/g/thread/100#p101\" class=\"quotelink\">&gt;&gt;101</a> "
        "<a href=\"/v/\" class=\"quotelink\">&gt;&gt;&gt;/v/</a>");
    CommentToken *toks = 0;
    isize n = 0;
    parse_comment_tokens(&a, html, STR("g"), 100, &toks, &n);

    b32 saw_v = 0, saw_proto = 0, saw_res = 0, saw_rel = 0, saw_local = 0, saw_board = 0;
    for (isize i = 0; i < n; ++i) {
        if (toks[i].kind == TOK_CROSSLINK && toks[i].target_thread == 555) {
            saw_v = 1;
            CHECK(str_eq(toks[i].target_board, STR("v")));
            CHECK(toks[i].target_no == 556);
            CHECK(str_eq(toks[i].text, STR(">>>/v/556  (Cross-thread)")));
        } else if (toks[i].kind == TOK_CROSSLINK && toks[i].target_thread == 777) {
            saw_proto = 1;
            CHECK(str_eq(toks[i].target_board, STR("a")));
            CHECK(toks[i].target_no == 778);
            CHECK(str_eq(toks[i].text, STR(">>>/a/778  (Cross-thread)")));
        } else if (toks[i].kind == TOK_CROSSLINK && toks[i].target_thread == 888) {
            saw_res = 1;
            CHECK(str_eq(toks[i].target_board, STR("g")));
            CHECK(toks[i].target_no == 889);
            CHECK(str_eq(toks[i].text, STR(">>889  (Cross-thread)")));
        } else if (toks[i].kind == TOK_CROSSLINK && toks[i].target_thread == 999) {
            saw_rel = 1;
            CHECK(str_eq(toks[i].target_board, STR("g")));
            CHECK(toks[i].target_no == 1001);
            CHECK(str_eq(toks[i].text, STR(">>1001  (Cross-thread)")));
        } else if (toks[i].kind == TOK_QUOTELINK && toks[i].target_no == 101) {
            saw_local = 1;
            CHECK(str_eq(toks[i].text, STR(">>101")));
        } else if (toks[i].kind == TOK_CROSSLINK && toks[i].target_thread == 0) {
            saw_board = 1;
            CHECK(str_eq(toks[i].target_board, STR("v")));
            CHECK(str_eq(toks[i].text, STR(">>>/v/")));
        }
    }
    CHECK(saw_v && saw_proto && saw_res && saw_rel && saw_local && saw_board);
    arena_destroy(&a);

    /* 2. Cross-thread hover card: armed prefetch, cancel on leave, fetch -> render, 404 cache, open-tab hit */
    g_mock_config_len = 0;
    g_mock_fetch_calls = 0;
    g_mock_has_poll_res = 0;
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    app->zoom = 1.0f;
    app->last_api_req_t = 0.0;

    Str tjson = STR(
        "{\"posts\":[{\"no\":100,\"resto\":0,\"time\":1000,\"now\":\"12/28/26\","
        "\"com\":\"<a href=\\\"/v/thread/555#p556\\\" class=\\\"quotelink\\\">&gt;&gt;&gt;/v/556</a>\"}]}");
    app->tabs[0].history[0].kind = VIEW_THREAD;
    cstr_copy_cstr(app->tabs[0].history[0].board, (isize)sizeof(app->tabs[0].history[0].board), "g");
    app->tabs[0].history[0].thread_no = 100;
    app->tabs[0].thread.arena = arena_create(KB(64));
    CHECK(boundary_parse_thread_json(&app->tabs[0].thread, STR("g"), 100, tjson));
    app->tabs[0].has_thread = 1;
    app->tabs[0].layout_gen++;

    const i32 W = 900, H = 500;
    u32 *fb = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    SwCanvas cv = {0};
    OS_Input inp = {0};
    inp.win_w = W;
    inp.win_h = H;
    inp.focused = 1;
    inp.mouse_in_window = 1;
    i32 content_y = (i32)app->tw.tab_bar_h + (i32)app->tw.top_bar_h;

    /* Initial layout pass */
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 10.0);

    /* Hover over the cross-thread link inside OP comment */
    i32 link_x = 8 + 10 + 36 + 20;
    i32 link_y = content_y + 6 + 6 + 20 + 14;
    inp.mouse_x = link_x;
    inp.mouse_y = link_y;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 10.05);
    CHECK(app->hover_quote.active == 1);
    CHECK(app->hover_quote.target_thread == 555 && app->hover_quote.target_no == 556);
    CHECK(str_eq(str_from_cstr(app->hover_quote.target_board), STR("v")));
    CHECK(app->hover_pref_state == HOVER_PREF_ARMED);

    Str fb_msg = STR_EMPTY;
    CHECK(chan_resolve_hover_quote(app, &app->tabs[0], 10.05, &fb_msg) == 0);
    CHECK(str_eq(fb_msg, STR("Loading >>>/v/556…")));

    /* Moving cursor off the link before 0.18s cancels the armed prefetch */
    inp.mouse_x = 850;
    inp.mouse_y = 450;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 10.10);
    CHECK(app->hover_quote.active == 0);
    CHECK(app->hover_pref_state == HOVER_PREF_IDLE);

    /* Hover again and wait past hover_prefetch_sec -> triggers CHAN_HTTP_PREFETCH_THREAD */
    i32 before_fetch = g_mock_fetch_calls;
    inp.mouse_x = link_x;
    inp.mouse_y = link_y;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 12.0);
    CHECK(app->hover_pref_state == HOVER_PREF_ARMED);
    app_tick_background_tasks(app, 12.25);
    CHECK(g_mock_fetch_calls == before_fetch + 1);
    CHECK(g_mock_last_fetch_kind == CHAN_HTTP_PREFETCH_THREAD);

    /* Deliver fetched thread /v/555 with post 556 -> hover card resolves post 556 */
    Str vjson = STR(
        "{\"posts\":["
        "{\"no\":555,\"resto\":0,\"time\":1000,\"now\":\"12/28/26\",\"sub\":\"Vidya\",\"com\":\"OP\"},"
        "{\"no\":556,\"resto\":555,\"time\":1010,\"now\":\"12/28/26\",\"com\":\"Cross-thread reply body\"}"
        "]}");
    mem_zero(&g_mock_poll_res, sizeof(g_mock_poll_res));
    g_mock_poll_res.kind = CHAN_HTTP_PREFETCH_THREAD;
    g_mock_poll_res.status_code = 200;
    g_mock_poll_res.parsed_ok = 1;
    g_mock_poll_res.thread_no = 555;
    cstr_copy_cstr(g_mock_poll_res.board, (isize)sizeof(g_mock_poll_res.board), "v");
    g_mock_poll_res.thread.arena = arena_create(KB(32));
    CHECK(boundary_parse_thread_json(&g_mock_poll_res.thread, STR("v"), 555, vjson));
    g_mock_has_poll_res = 1;

    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 12.35);
    const Post *resolved = chan_resolve_hover_quote(app, &app->tabs[0], 12.35, &fb_msg);
    CHECK(resolved != 0 && resolved->no == 556);

    /* Open-tab hit resolves immediately with 0 HTTP calls */
    i32 t2 = app_create_tab(app, VIEW_THREAD, "a", 777, STR("Anime"), 0, 0, 0);
    app->tabs[t2].thread.arena = arena_create(KB(32));
    Str ajson = STR("{\"posts\":[{\"no\":777,\"resto\":0,\"com\":\"OP\"},{\"no\":778,\"resto\":777,\"com\":\"From tab\"}]}");
    CHECK(boundary_parse_thread_json(&app->tabs[t2].thread, STR("a"), 777, ajson));
    app->tabs[t2].has_thread = 1;
    app->hover_pref_state = HOVER_PREF_IDLE;
    b32 hit_q = 0;
    chan_hover_quote_set(app, STR("a"), 777, 778, 100, &inp, 13.0, &hit_q);
    CHECK(hit_q == 1 && app->hover_pref_state == HOVER_PREF_IDLE);
    const Post *tab_post = chan_resolve_hover_quote(app, &app->tabs[0], 13.0, &fb_msg);
    CHECK(tab_post != 0 && tab_post->no == 778);

    /* 404 thread caches PREF_SLOT_FAILED and does not re-arm prefetch */
    mem_zero(&g_mock_poll_res, sizeof(g_mock_poll_res));
    g_mock_poll_res.kind = CHAN_HTTP_PREFETCH_THREAD;
    g_mock_poll_res.status_code = HTTP_NOT_FOUND;
    g_mock_poll_res.parsed_ok = 0;
    g_mock_poll_res.thread_no = 4040;
    cstr_copy_cstr(g_mock_poll_res.board, (isize)sizeof(g_mock_poll_res.board), "b");
    g_mock_has_poll_res = 1;
    CHECK(app_poll_http(app, 14.0) == 1);

    app->hover_pref_state = HOVER_PREF_IDLE;
    chan_hover_quote_set(app, STR("b"), 4040, 4041, 100, &inp, 14.5, &hit_q);
    CHECK(app->hover_pref_state == HOVER_PREF_IDLE);
    CHECK(chan_resolve_hover_quote(app, &app->tabs[0], 14.5, &fb_msg) == 0);
    CHECK(str_eq(fb_msg, STR(">>>/b/4041 — 404 Thread not found")));

    os_mem_free(fb);
    app_shutdown(app);
    os_mem_free(app);
}

static void test_selection_clear_on_outside_click(void) {
    g_mock_config_len = 0;
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    app->zoom = 1.0f;

    Str tjson = STR("{\"posts\":[{\"no\":700,\"resto\":0,\"time\":1000,\"now\":\"12/28/26\",\"com\":\"Hello selection world\"}]}");
    app->tabs[0].history[0].kind = VIEW_THREAD;
    app->tabs[0].history[0].thread_no = 700;
    app->tabs[0].thread.arena = arena_create(KB(64));
    CHECK(boundary_parse_thread_json(&app->tabs[0].thread, STR("g"), 700, tjson));
    app->tabs[0].has_thread = 1;
    app->tabs[0].layout_gen++;

    const i32 W = 900, H = 500;
    u32 *fb = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    SwCanvas cv = {0};
    OS_Input inp = {0};
    inp.win_w = W;
    inp.win_h = H;
    inp.focused = 1;
    inp.mouse_in_window = 1;

    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.0);

    /* Left-clicking non-post background dead space clears active selection */
    app->selection.state = SEL_ACTIVE;
    app->selection.instance_id = 1;
    app->selection.post_no = 700;
    app->selection.start_idx = 6;
    app->selection.end_idx = 15;
    app->selection.click_count = 2;

    inp.mouse_x = 820;
    inp.mouse_y = 420;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.1);
    CHECK(app->selection.state == SEL_IDLE && app->selection.click_count == 0);

    /* Right-clicking background dead space also clears active selection */
    app->selection.state = SEL_ACTIVE;
    app->selection.start_idx = 6;
    app->selection.end_idx = 15;
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.btn_down[OS_MBTN_RIGHT] = 1;
    inp.btn_pressed[OS_MBTN_RIGHT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.2);
    CHECK(app->selection.state == SEL_IDLE);

    /* Left-clicking non-comment chrome area clears active selection */
    app->selection.state = SEL_ACTIVE;
    app->selection.start_idx = 0;
    app->selection.end_idx = 5;
    inp.btn_down[OS_MBTN_RIGHT] = 0;
    inp.btn_pressed[OS_MBTN_RIGHT] = 0;
    inp.mouse_x = 700;
    inp.mouse_y = 10;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.3);
    CHECK(app->selection.state == SEL_IDLE);

    os_mem_free(fb);
    app_shutdown(app);
    os_mem_free(app);
}

static void test_large_image_bounds_and_fit(void) {
    /* 6780x7049 (47.8 MP) and 10000x10000 (100 MP) are valid; decompression bombs are rejected */
    CHECK(base_img_dims_valid(6780, 7049));
    CHECK(base_img_dims_valid(10000, 10000));
    CHECK(!base_img_dims_valid(0, 100));
    CHECK(!base_img_dims_valid(16384, 16384));
    CHECK(base_img_src_dims_valid(1200, 20000));
    CHECK(!base_img_src_dims_valid(40000, 40000));

    i32 fw = 0, fh = 0;
    base_img_fit_size(6780, 7049, 1000, 1000, &fw, &fh);
    CHECK(fw == 962 && fh == 1000);
    base_img_fit_size(6780, 7049, 0, 0, &fw, &fh);
    CHECK(fw == 6780 && fh == 7049);
    base_img_fit_size(400, 300, 1000, 1000, &fw, &fh);
    CHECK(fw == 400 && fh == 300);
}

static void test_embed_evict_owner_layout_gen(void) {
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    i32 t2 = app_create_tab(app, VIEW_CATALOG, "g", 0, STR_EMPTY, 0, 1, 0);
    CHECK(t2 == 1 && app->tab_count == 2);

    BrowserTab *tab0 = &app->tabs[0];
    BrowserTab *tab1 = &app->tabs[1];
    app->embeds[0].used = 1;
    app->embeds[0].tab_id = tab0->tab_id;
    app->embed_count = 1;

    u32 gen0 = tab0->layout_gen;
    u32 gen1 = tab1->layout_gen;
    app_close_embed(app, tab1, &app->embeds[0]);
    CHECK(!app->embeds[0].used && app->embed_count == 0);
    CHECK(tab0->layout_gen == gen0 + 1);
    CHECK(tab1->layout_gen == gen1);

    /* Deferred background thread tab auto-hydrates without being clicked */
    tab0->history_len = 1;
    tab0->history_idx = 0;
    tab0->history[0].kind = VIEW_THREAD;
    cstr_copy_cstr(tab0->history[0].board, (isize)sizeof(tab0->history[0].board), "tv");
    tab0->history[0].thread_no = 777123;
    tab0->fetch_state = TAB_FETCH_DEFERRED;
    tab0->has_thread = 0;
    tab0->is_dead = 0;
    CHECK(tab_needs_bg_hydrate(tab0));
    app->last_api_req_t = 10.0;
    app_tick_auto_refresh(app, 10.5);
    CHECK(tab0->fetch_state == TAB_FETCH_DEFERRED); /* respects api_min_interval_sec */
    app_tick_auto_refresh(app, 12.0);
    CHECK(tab0->fetch_state == TAB_FETCH_LOADING && tab0->pending_req_id > 0);
    CHECK(!tab_needs_bg_hydrate(tab0));

    app_shutdown(app);
    os_mem_free(app);
}

static void test_settings_quick_boards_and_find_overlay(void) {
    /* 1. Custom quick_boards config.ini roundtrip & FOCUS_QUICK_BOARDS sync */
    g_mock_config_len = 0;
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    cstr_copy_cstr(app->quick_boards, (isize)sizeof(app->quick_boards), "g v a");
    app_save_config(app);
    app_shutdown(app);
    os_mem_free(app);

    app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    CHECK(str_eq(str_from_cstr(app->quick_boards), STR("g v a")));
    CHECK(str_eq(textbox_str(&app->quick_boards_box), STR("g v a")));

    /* 2. Animated Ctrl+F Find Overlay */
    const i32 W = 900, H = 500;
    u32 *fb = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    SwCanvas cv = {0};
    OS_Input inp = {0};
    inp.win_w = W;
    inp.win_h = H;
    inp.focused = 1;
    inp.mouse_in_window = 1;

    CHECK(app->find_open == 0 && app->find_anim == 0.0f);
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_F, OS_MOD_CTRL };
    inp.key_count = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.0);
    inp.key_count = 0;
    CHECK(app->find_open == 1 && app->focus == FOCUS_FILTER);

    for (i32 i = 1; i <= 10; ++i) {
        canvas_init(&cv, fb, W, H);
        app_update_and_render(app, &inp, &cv, 1.0 + (f64)i * 0.03);
    }
    CHECK(app->find_anim > 0.5f);

    /* Click outside with empty query -> closes find_open & animates find_anim back toward 0.0f */
    inp.mouse_x = 100;
    inp.mouse_y = 300;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.5);
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    CHECK(app->find_open == 0);
    f32 anim_before = app->find_anim;
    for (i32 i = 1; i <= 15; ++i) {
        canvas_init(&cv, fb, W, H);
        app_update_and_render(app, &inp, &cv, 1.5 + (f64)i * 0.03);
    }
    CHECK(app->find_anim < anim_before && app->find_anim == 0.0f);

    /* 3. Settings popover: Theme & Sort dropdown sub-menus (live preview + Escape revert + commit) */
    i32 gear_x = W - 6 - 26;
    i32 nav_bot = (i32)app->tw.tab_bar_h + (i32)app->tw.top_bar_h;
    inp.mouse_x = gear_x + 13;
    inp.mouse_y = (i32)app->tw.tab_bar_h + 14;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.0);
    CHECK(app->popover == POP_SETTINGS);

    i32 sp_x = i32_clamp(6, gear_x + 26 - 270, i32_max(6, W - 270 - 6));
    i32 pop_y = nav_bot + 2;
    i32 dd_x = sp_x + 270 - 12 - 136;

    /* Open Theme dropdown -> hover row 1 (Yotsuba B) -> Escape reverts */
    inp.mouse_x = dd_x + 20;
    inp.mouse_y = pop_y + 8 + 20 + 10;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    CHECK(app_update_and_render(app, &inp, &cv, 2.05) == 1 && app->settings_sub_open == SETTINGS_SUB_THEME);
    i32 th_sub_x = dd_x;
    i32 th_sub_y = pop_y + 8 + 20 + 22 + 2;
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.mouse_x = th_sub_x + 20;
    inp.mouse_y = th_sub_y + 4 + 23 + 5;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.1);
    CHECK(app->theme_id == THEME_YOTSUBA_B);
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_ESCAPE, 0 };
    inp.key_count = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.15);
    inp.key_count = 0;
    CHECK(app->settings_sub_open == SETTINGS_SUB_NONE && app->theme_id == THEME_TOMORROW);

    /* Default font is Arimo and default font_size is 13 */
    CHECK(cstr_eq(app->font_family, "Arimo") && app->font_size == CHAN_DEFAULT_FONT_SIZE);

    /* Open Font searchable dropdown -> hover row 1 (Roboto) -> Escape reverts */
    i32 font_btn_y = pop_y + 8 + 20 + 26;
    inp.mouse_x = dd_x + 20;
    inp.mouse_y = font_btn_y + 10;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    CHECK(app_update_and_render(app, &inp, &cv, 2.16) == 1);
    CHECK(app->settings_sub_open == SETTINGS_SUB_FONT && app->focus == FOCUS_FONT_SEARCH);
    CHECK(app->font_family_count >= 5 && cstr_eq(app->font_families[0].name, "Arimo"));

    i32 font_sub_x = dd_x + 136 - 224;
    i32 font_sub_y = font_btn_y + 22 + 2;
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.mouse_x = font_sub_x + 30;
    inp.mouse_y = font_sub_y + 8 + 20 + 5 + 20 + 5; /* row 1 = Roboto */
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.17);
    CHECK(cstr_eq(app->font_family, "Roboto"));

    inp.keys[0] = (OS_KeyEvent){ OS_KEY_ESCAPE, 0 };
    inp.key_count = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.175);
    inp.key_count = 0;
    CHECK(app->settings_sub_open == SETTINGS_SUB_NONE && app->focus == FOCUS_NONE);
    CHECK(cstr_eq(app->font_family, "Arimo"));

    /* Re-open Font dropdown, type "lib" to search, press Enter -> commits "Liberation Sans" */
    inp.mouse_x = dd_x + 20;
    inp.mouse_y = font_btn_y + 10;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.18);
    CHECK(app->settings_sub_open == SETTINGS_SUB_FONT && app->focus == FOCUS_FONT_SEARCH);
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    mem_copy(inp.text_utf8, "lib", 3);
    inp.text_len = 3;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.185);
    inp.text_len = 0;
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_RETURN, 0 };
    inp.key_count = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.19);
    inp.key_count = 0;
    CHECK(app->settings_sub_open == SETTINGS_SUB_NONE && app->focus == FOCUS_NONE);
    CHECK(cstr_eq(app->font_family, "Liberation Sans") && cstr_eq(g_mock_font_family, "Liberation Sans"));

    /* Font size stepper (matches dd_w width): +, -, - */
    i32 fsz_y = pop_y + 8 + 20 + 26 * 2;
    inp.mouse_x = dd_x + 136 - 10; /* "+" button */
    inp.mouse_y = fsz_y + 10;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.192);
    CHECK(app->font_size == CHAN_DEFAULT_FONT_SIZE + 1);
    inp.mouse_x = dd_x + 10; /* "-" button aligned with dropdown left edge */
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.194);
    CHECK(app->font_size == CHAN_DEFAULT_FONT_SIZE);
    inp.mouse_x = dd_x + 10; /* "-" again -> 12px */
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.196);
    CHECK(app->font_size == CHAN_DEFAULT_FONT_SIZE - 1);

    /* Zoom stepper (matches dd_w width): "-" button at dropdown left edge */
    inp.mouse_x = dd_x + 10;
    inp.mouse_y = pop_y + 8 + 20 + 26 * 4 + 10;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.1962);
    CHECK(app->zoom < 0.99f);
    app_set_zoom(app, 1.0f);

    /* Font rendering dropdown: open -> hover BGR live preview -> Escape revert -> reopen & commit Grayscale -> persist */
    CHECK(app->font_render_mode == OS_FONT_RENDER_AUTO);
    i32 rnd_btn_y = pop_y + 8 + 20 + 26 * 3;
    inp.mouse_x = dd_x + 20;
    inp.mouse_y = rnd_btn_y + 10;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    CHECK(app_update_and_render(app, &inp, &cv, 2.197) == 1 && app->settings_sub_open == SETTINGS_SUB_FONT_RENDER);
    i32 rnd_sub_y = rnd_btn_y + 22 + 2;
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.mouse_x = dd_x + 20;
    inp.mouse_y = rnd_sub_y + 4 + 2 * 22 + 8; /* item 2 = Subpixel BGR */
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.1975);
    CHECK(app->font_render_mode == OS_FONT_RENDER_BGR && g_mock_font_render_mode == OS_FONT_RENDER_BGR);
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_ESCAPE, 0 };
    inp.key_count = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.198);
    inp.key_count = 0;
    CHECK(app->settings_sub_open == SETTINGS_SUB_NONE && app->font_render_mode == OS_FONT_RENDER_AUTO);
    inp.mouse_x = dd_x + 20;
    inp.mouse_y = rnd_btn_y + 10;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.1985);
    CHECK(app->settings_sub_open == SETTINGS_SUB_FONT_RENDER);
    inp.mouse_y = rnd_sub_y + 4 + 3 * 22 + 8; /* item 3 = Grayscale */
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.199);
    CHECK(app->settings_sub_open == SETTINGS_SUB_NONE && app->font_render_mode == OS_FONT_RENDER_GRAYSCALE);

    /* Verify font + font_size + font_render persist through config save & reload */
    app_save_config(app);
    {
        AppState *reloaded = (AppState *)os_mem_calloc(1, sizeof(AppState));
        app_init(reloaded);
        CHECK(cstr_eq(reloaded->font_family, "Liberation Sans"));
        CHECK(reloaded->font_size == CHAN_DEFAULT_FONT_SIZE - 1);
        CHECK(reloaded->font_render_mode == OS_FONT_RENDER_GRAYSCALE);
        app_shutdown(reloaded);
        os_mem_free(reloaded);
    }
    app_set_font_family(app, "Arimo");
    app_set_font_size(app, CHAN_DEFAULT_FONT_SIZE);
    app_set_font_render_mode(app, OS_FONT_RENDER_AUTO);

    /* Click "Classic board view" checkbox in Settings popover -> BOARD_DISP_CLASSIC */
    i32 classic_chk_y = pop_y + 8 + 20 + 26 * 5 + 7 + 20 + 21 + 21;
    inp.mouse_x = dd_x + 20;
    inp.mouse_y = classic_chk_y + 8;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    CHECK(app_update_and_render(app, &inp, &cv, 2.2) == 1 && app->board_view_mode == BOARD_DISP_CLASSIC);

    /* Verify board_view=classic persists through config save & reload */
    app_save_config(app);
    {
        AppState *reloaded = (AppState *)os_mem_calloc(1, sizeof(AppState));
        app_init(reloaded);
        CHECK(reloaded->board_view_mode == BOARD_DISP_CLASSIC);
        app_shutdown(reloaded);
        os_mem_free(reloaded);
    }

    /* Click again -> back to BOARD_DISP_CATALOG */
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    CHECK(app_update_and_render(app, &inp, &cv, 2.25) == 1 && app->board_view_mode == BOARD_DISP_CATALOG);

    /* Close Settings, load catalog with page=2 + thread with images & unique_ips */
    app_close_popover(app, &app->tabs[0], 0);
    CatalogData *cat = app_alloc_catalog_slot(app, "g");
    cat->arena = arena_create(KB(32));
    Str cjson = STR("[{\"page\":2,\"threads\":[{\"no\":900,\"resto\":0,\"time\":1,\"now\":\"01/01\",\"sub\":\"S\",\"com\":\"OP\",\"replies\":1,\"images\":1}]}]");
    CHECK(boundary_parse_catalog_json(cat, STR("g"), cjson));
    CHECK(cat->thread_count == 1 && cat->threads[0].page_no == 2);

    BrowserTab *tt = &app->tabs[0];
    tt->history[0].kind = VIEW_THREAD;
    cstr_copy_cstr(tt->history[0].board, (isize)sizeof(tt->history[0].board), "g");
    tt->history[0].thread_no = 900;
    tt->thread.arena = arena_create(KB(32));
    Str tjson = STR("{\"posts\":["
                    "{\"no\":900,\"resto\":0,\"time\":1000,\"now\":\"01/01\",\"unique_ips\":17,\"tim\":111,\"filename\":\"a\",\"ext\":\".jpg\",\"w\":400,\"h\":300,\"tn_w\":125,\"tn_h\":90},"
                    "{\"no\":901,\"resto\":900,\"time\":1005,\"now\":\"01/01\",\"tim\":222,\"filename\":\"b\",\"ext\":\".png\",\"w\":500,\"h\":400,\"tn_w\":125,\"tn_h\":100}]}");
    CHECK(boundary_parse_thread_json(&tt->thread, STR("g"), 900, tjson));
    tt->has_thread = 1;

    i32 pref_x = gear_x - 26 - 3;
    i32 exp_x  = pref_x - 26 - 3;
    i32 btn_y  = (i32)app->tw.tab_bar_h + 14;

    /* Hover Settings gear -> tooltip below top bar */
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.mouse_x = gear_x + 13;
    inp.mouse_y = btn_y;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.30);
    CHECK(app->hover_tooltip.active && app->hover_tooltip.place_below);
    CHECK(str_eq(str_from_cstr(app->hover_tooltip.text), STR("Settings")));

    /* Hover & click Expand toggle -> ON (expands images), click again -> OFF (collapses) */
    inp.mouse_x = exp_x + 13;
    inp.mouse_y = btn_y;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.35);
    CHECK(app->hover_tooltip.active && str_contains_nocase(str_from_cstr(app->hover_tooltip.text), STR("Expand")));
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.40);
    CHECK(tt->images_expanded == 1 && tt->expanded_count == 2);
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.45);
    CHECK(str_contains_nocase(str_from_cstr(app->hover_tooltip.text), STR("Collapse")));
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.50);
    CHECK(tt->images_expanded == 0 && tt->expanded_count == 0);

    /* Click Prefetch lightning toggle -> ON (calls chan_prefetch_thread_images), click again -> OFF */
    g_mock_prefetch_thread_imgs_calls = 0;
    inp.mouse_x = pref_x + 13;
    inp.mouse_y = btn_y;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.55);
    CHECK(tt->prefetch_images == 1 && g_mock_prefetch_thread_imgs_calls == 1);
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.60);
    CHECK(str_contains_nocase(str_from_cstr(app->hover_tooltip.text), STR("Prefetch")));
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.65);
    CHECK(tt->prefetch_images == 0);

    /* Hover stats string to the left of Quick Reply -> tooltip explains Posts / Files / IPs / Page */
    i32 gal_x = exp_x - 26 - 3;
    i32 qr_x = gal_x - 26 - 3;
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.mouse_x = qr_x - 20;
    inp.mouse_y = btn_y;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.70);
    CHECK(app->hover_tooltip.active && str_eq(str_from_cstr(app->hover_tooltip.text), STR("Posts / Files / IPs / Page")));

    /* Expanding media adjusts scroll instantly with minimal motion (or top-aligned if taller than viewport) */
    {
        Arena *ma = &tt->thread.arena;
        arena_destroy(ma);
        *ma = arena_create(KB(64));
        StrBuf sb = sb_from_buf(arena_push_raw(ma, char, KB(16)), KB(16));
        sb_cstr(&sb, "{\"posts\":[{\"no\":1000,\"resto\":0,\"time\":1000,\"now\":\"01/01\",\"com\":\"OP text\"}");
        for (i32 pi = 1; pi <= 10; ++pi) {
            i32 mh = (pi == 9) ? 1400 : 300;
            sb_fmt(&sb, ",{\"no\":%d,\"resto\":1000,\"time\":%d,\"now\":\"01/01\",\"com\":\"reply %d\",\"tim\":%d,\"filename\":\"f\",\"ext\":\".jpg\",\"w\":400,\"h\":%d,\"tn_w\":125,\"tn_h\":90}",
                   1000 + pi, 1000 + pi, pi, 5000 + pi, mh);
        }
        sb_cstr(&sb, "]}");
        tab_collapse_all_media(app, tt);
        CHECK(boundary_parse_thread_json(&tt->thread, STR("g"), 1000, str_make(sb.buf, sb.len)));
        tt->has_thread = 1;
        tt->scroll.cur_y = 0.0f;
        tt->scroll.target_y = 0.0f;
        tt->layout_gen++;
        i32 sh = 420; /* viewport_h = 420 - 26 - 27 - 21 = 346 */
        inp.win_h = sh;
        canvas_init(&cv, fb, W, sh);
        app_update_and_render(app, &inp, &cv, 2.75);

        /* Case 1: Image fits in viewport (h=300 < 346) and is already fully visible -> 0 motion */
        tab_expand_instance_media(app, tt, 2, &tt->thread.posts[1]);
        tt->pending_scroll_media_inst = 2;
        tt->pending_scroll_embed_tok = IDX_NONE;
        tt->scroll.cur_y = 100.0f;
        tt->scroll.target_y = 100.0f;
        canvas_init(&cv, fb, W, sh);
        app_update_and_render(app, &inp, &cv, 2.80);
        CHECK(tt->scroll.cur_y == tt->scroll.target_y && f32_abs(tt->scroll.cur_y - 100.0f) < 1.0f);

        /* Case 2: Image fits in viewport (h=300 < 346) but bottom extends below viewport -> minimal downward shift */
        tab_collapse_all_media(app, tt);
        tt->scroll.cur_y = 0.0f;
        tt->scroll.target_y = 0.0f;
        canvas_init(&cv, fb, W, sh);
        app_update_and_render(app, &inp, &cv, 2.85);
        tab_expand_instance_media(app, tt, 4, &tt->thread.posts[3]);
        tt->pending_scroll_media_inst = 4;
        tt->pending_scroll_embed_tok = IDX_NONE;
        canvas_init(&cv, fb, W, sh);
        app_update_and_render(app, &inp, &cv, 2.90);
        CHECK(tt->scroll.cur_y == tt->scroll.target_y && tt->scroll.cur_y > 0.0f);
        /* Scroll moved by less than jumping m_top to 0 (m_bot - vp_h < m_top) */
        i32 p3_y = 6 + tt->post_heights[0] + 6 + tt->post_heights[1] + 6 + tt->post_heights[2] + 6;
        CHECK(tt->scroll.cur_y < (f32)(p3_y + 40));

        /* Case 3: Image fits in viewport but top is clipped above viewport -> minimal upward shift to m_top */
        tt->scroll.cur_y = (f32)(p3_y + 120);
        tt->scroll.target_y = tt->scroll.cur_y;
        tt->pending_scroll_media_inst = 4;
        tt->pending_scroll_embed_tok = IDX_NONE;
        canvas_init(&cv, fb, W, sh);
        app_update_and_render(app, &inp, &cv, 2.95);
        CHECK(tt->scroll.cur_y == tt->scroll.target_y && tt->scroll.cur_y > (f32)p3_y && tt->scroll.cur_y < (f32)(p3_y + 80));

        /* Case 4: Media taller than viewport (post 9: h=1400 -> scaled to 700 > 346) -> snaps top of media to top of viewport */
        tab_collapse_all_media(app, tt);
        tt->scroll.cur_y = 0.0f;
        tt->scroll.target_y = 0.0f;
        tab_expand_instance_media(app, tt, 10, &tt->thread.posts[9]);
        tt->pending_scroll_media_inst = 10;
        tt->pending_scroll_embed_tok = IDX_NONE;
        canvas_init(&cv, fb, W, sh);
        app_update_and_render(app, &inp, &cv, 3.00);
        i32 p9_y = 6;
        for (i32 k = 0; k < 9; ++k) p9_y += tt->post_heights[k] + 6;
        CHECK(tt->scroll.cur_y == tt->scroll.target_y && tt->scroll.cur_y > (f32)p9_y && tt->scroll.cur_y < (f32)(p9_y + 80));
        inp.win_h = H;
    }

    os_mem_free(fb);
    app_shutdown(app);
    os_mem_free(app);
}

static void test_make_edid(u8 out[128], u8 w_cm, u8 h_cm, const char *name) {
    mem_zero(out, 128);
    static const u8 kMagic[8] = { 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00 };
    mem_copy(out, kMagic, 8);
    out[21] = w_cm;
    out[22] = h_cm;
    if (name && name[0]) {
        u8 *d = out + 54;
        d[3] = 0xFC;
        isize i = 0;
        while (name[i] && i < 13) {
            d[5 + i] = (u8)name[i];
            i++;
        }
        if (i < 13) d[5 + i] = 0x0A;
    }
}

static void test_font_rendering_and_screen_detection(void) {
    /* 1. Exact IEC 61966-2-1 sRGB <-> 12-bit linear roundtrip */
    b32 rt_ok = 1;
    for (u32 v = 0; v < 256u; ++v) {
        if (kTextLin12ToSrgb[kTextSrgbToLin12[v]] != (u8)v) {
            rt_ok = 0;
            break;
        }
    }
    CHECK(rt_ok);

    /* 2. Polarity-aware enhanced contrast: dark text boosted, bright text pure linear */
    const u8 *clut_dark  = text_select_contrast_lut(rgba(0, 0, 0, 255));
    const u8 *clut_light = text_select_contrast_lut(rgba(230, 230, 230, 255));
    CHECK(clut_light[128] == 128);
    CHECK(clut_dark[128] > 128 && clut_dark[0] == 0 && clut_dark[255] == 255);

    /* 3. True RGB subpixel linear blending updates R, G, B independently in linear light */
    u32 px_buf[4] = { 0xFF000000u, 0xFF000000u, 0xFF000000u, 0xFF000000u };
    u8 subpx_cov[3] = { 255, 128, 0 }; /* R=100%, G=50%, B=0% */
    OS_Glyph sg = { subpx_cov, 1, 1, 0, 0, 1, 64, OS_GLYPH_SUBPX_RGB };
    text_blit_glyph_subpx_linear(px_buf, 2, rect_make(0, 0, 2, 2), &sg, 0, 0, rgba(255, 255, 255, 255), clut_light);
    u32 r_out = (px_buf[0] >> 16) & 0xFFu;
    u32 g_out = (px_buf[0] >> 8) & 0xFFu;
    u32 b_out = px_buf[0] & 0xFFu;
    /* In linear light, 50% coverage of white on black is ~187 sRGB (vs 128 in non-linear sRGB) */
    CHECK(r_out == 255u && g_out >= 184u && g_out <= 190u && b_out == 0u);

    /* 3b. 1/3-px shifted LCD blitting (shift=1 moves [255,128,0] -> px0=[0,255,128], px1=[0,0,0] for RGB) */
    u32 sh_buf[4] = { 0xFF000000u, 0xFF000000u, 0xFF000000u, 0xFF000000u };
    u8 sh_cov[3] = { 255, 128, 64 };
    OS_Glyph shg = { sh_cov, 1, 1, 0, 0, 1, 64, OS_GLYPH_SUBPX_RGB };
    text_blit_glyph_subpx_shifted(sh_buf, 2, rect_make(0, 0, 2, 1), &shg, 0, 0, 1, rgba(255, 255, 255, 255), clut_light);
    CHECK(((sh_buf[0] >> 16) & 0xFFu) == 0u && ((sh_buf[0] >> 8) & 0xFFu) == 255u && (sh_buf[0] & 0xFFu) >= 184u);
    CHECK(((sh_buf[1] >> 16) & 0xFFu) > 120u && ((sh_buf[1] >> 8) & 0xFFu) == 0u && (sh_buf[1] & 0xFFu) == 0u);

    /* 3c. BGR subpixel order swaps physical left/right into B/R channels */
    u32 bgr_buf[2] = { 0xFF000000u, 0xFF000000u };
    OS_Glyph bgrg = { subpx_cov, 1, 1, 0, 0, 1, 64, OS_GLYPH_SUBPX_BGR };
    text_blit_glyph_subpx_shifted(bgr_buf, 2, rect_make(0, 0, 2, 1), &bgrg, 0, 0, 0, rgba(255, 255, 255, 255), clut_light);
    CHECK(((bgr_buf[0] >> 16) & 0xFFu) == 0u && ((bgr_buf[0] >> 8) & 0xFFu) >= 184u && (bgr_buf[0] & 0xFFu) == 255u);

    /* 4. Screen-type EDID parser & auto-detection: never degrade OLED / HiDPI / rotated / flat screens */
    u8 edid_1080p[128];
    test_make_edid(edid_1080p, 53, 30, "DELL U2415");
    OS_ScreenFontInfo si = os_screen_decide_render_mode(1.0f, 1920, 1080, 0, OS_SUBPX_PREF_UNKNOWN, edid_1080p, 128, 0);
    CHECK(si.detected_mode == OS_FONT_RENDER_RGB && si.reason == OS_SCREEN_REASON_DEFAULT && si.ppi >= 88 && si.ppi <= 96 && !si.is_oled);

    /* OS preference BGR on standard LCD */
    si = os_screen_decide_render_mode(1.0f, 1920, 1080, 0, OS_SUBPX_PREF_BGR, edid_1080p, 128, 0);
    CHECK(si.detected_mode == OS_FONT_RENDER_BGR && si.reason == OS_SCREEN_REASON_OS_PREF);

    /* 180-degree flipped RGB panel -> BGR */
    si = os_screen_decide_render_mode(1.0f, 1920, 1080, 180, OS_SUBPX_PREF_RGB, edid_1080p, 128, 0);
    CHECK(si.detected_mode == OS_FONT_RENDER_BGR && si.reason == OS_SCREEN_REASON_OS_PREF);

    /* 90-degree portrait rotated monitor -> Grayscale (vertical stripes) */
    si = os_screen_decide_render_mode(1.0f, 1080, 1920, 90, OS_SUBPX_PREF_RGB, edid_1080p, 128, 0);
    CHECK(si.detected_mode == OS_FONT_RENDER_GRAYSCALE && si.reason == OS_SCREEN_REASON_ROTATED && si.is_rotated);

    /* 27" 4K HiDPI monitor (163 PPI) even at 1.0x logical DPI -> Grayscale */
    u8 edid_4k[128];
    test_make_edid(edid_4k, 60, 34, "DELL U2723QE");
    si = os_screen_decide_render_mode(1.0f, 3840, 2160, 0, OS_SUBPX_PREF_RGB, edid_4k, 128, 0);
    CHECK(si.detected_mode == OS_FONT_RENDER_GRAYSCALE && si.reason == OS_SCREEN_REASON_HIDPI && si.ppi >= 155);

    /* Logical 1.5x DPI scale -> Grayscale */
    si = os_screen_decide_render_mode(1.5f, 1920, 1080, 0, OS_SUBPX_PREF_RGB, edid_1080p, 128, 0);
    CHECK(si.detected_mode == OS_FONT_RENDER_GRAYSCALE && si.reason == OS_SCREEN_REASON_HIDPI);

    /* OLED / QD-OLED panel EDID (109 PPI) -> Grayscale */
    u8 edid_oled[128];
    test_make_edid(edid_oled, 80, 34, "AW3423DW");
    si = os_screen_decide_render_mode(1.0f, 3440, 1440, 0, OS_SUBPX_PREF_RGB, edid_oled, 128, 0);
    CHECK(si.detected_mode == OS_FONT_RENDER_GRAYSCALE && si.reason == OS_SCREEN_REASON_OLED && si.is_oled);

    /* OS ClearType / Xft disabled (FLAT/NONE) or vertical subpixel order -> Grayscale */
    si = os_screen_decide_render_mode(1.0f, 1920, 1080, 0, OS_SUBPX_PREF_NONE, edid_1080p, 128, 0);
    CHECK(si.detected_mode == OS_FONT_RENDER_GRAYSCALE && si.reason == OS_SCREEN_REASON_FLAT);
    si = os_screen_decide_render_mode(1.0f, 1920, 1080, 0, OS_SUBPX_PREF_VERTICAL, edid_1080p, 128, 0);
    CHECK(si.detected_mode == OS_FONT_RENDER_GRAYSCALE && si.reason == OS_SCREEN_REASON_VERTICAL);

    /* 5. OpenType GPOS PairPos Format 1 kerning parser (synthetic minimal GPOS table: gid 36 + gid 57 -> -100 funits) */
    static const u8 kMiniGpos[] = {
        /* GPOS Header (10B): major=1, minor=0, scriptList=10, featureList=12, lookupList=26 */
        0x00, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x0C, 0x00, 0x1A,
        /* ScriptList @10 (2B): count=0 */
        0x00, 0x00,
        /* FeatureList @12 (14B): count=1, tag='kern', off=8 -> FeatureTable @20: params=0, lcnt=1, lidx=0 */
        0x00, 0x01, 'k', 'e', 'r', 'n', 0x00, 0x08,
        0x00, 0x00, 0x00, 0x01, 0x00, 0x00,
        /* LookupList @26 (4B): count=1, off=4 -> Lookup @30 */
        0x00, 0x01, 0x00, 0x04,
        /* Lookup @30 (8B): type=2 (PairPos), flag=0, subCount=1, subOff=8 -> PairPos @38 */
        0x00, 0x02, 0x00, 0x00, 0x00, 0x01, 0x00, 0x08,
        /* PairPos Format 1 @38 (12B): fmt=1, covOff=12 (@50), vf1=4 (XAdv), vf2=0, pairSetCnt=1, pairSetOff=18 (@56) */
        0x00, 0x01, 0x00, 0x0C, 0x00, 0x04, 0x00, 0x00, 0x00, 0x01, 0x00, 0x12,
        /* Coverage Format 1 @50 (6B): fmt=1, count=1, gid=36 ('A') */
        0x00, 0x01, 0x00, 0x01, 0x00, 0x24,
        /* PairSet @56 (6B): pairValCnt=1, secondGlyph=57 ('V'), xAdv=-100 (0xFF9C) */
        0x00, 0x01, 0x00, 0x39, 0xFF, 0x9C,
    };
    u16 gids[OS_ASCII_GLYPH_CAP] = {0};
    gids['A' - ASCII_SPACE] = 36;
    gids['V' - ASCII_SPACE] = 57;
    i16 kern_tbl[OS_ASCII_GLYPH_CAP][OS_ASCII_GLYPH_CAP];
    mem_zero(kern_tbl, sizeof(kern_tbl));
    CHECK(os_gpos_fill_ascii_kern(kMiniGpos, (isize)sizeof(kMiniGpos), gids, 1000, 20, kern_tbl));
    /* -100 funits / 1000 upem * 20 px * 64 = -128 (-2.00 px in 26.6) */
    CHECK(kern_tbl['A' - ASCII_SPACE]['V' - ASCII_SPACE] == -128);
    CHECK(kern_tbl['V' - ASCII_SPACE]['A' - ASCII_SPACE] == 0);
    CHECK(os_gpos_lookup_pair_26_6(kMiniGpos, (isize)sizeof(kMiniGpos), 36, 57, 1000, 20) == -128);
}

static void test_find_border_bbox(const u32 *fb, i32 w, i32 h, u32 border_px,
                                  i32 *out_x0, i32 *out_y0, i32 *out_x1, i32 *out_y1) {
    i32 x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (i32 y = 0; y < h; ++y) {
        for (i32 x = 0; x < w; ++x) {
            if (fb[y * w + x] == border_px) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
        }
    }
    *out_x0 = x0;
    *out_y0 = y0;
    *out_x1 = x1;
    *out_y1 = y1;
}

static void test_hovercard_mouse_tracking_and_offsets(void) {
    g_mock_config_len = 0;
    g_mock_dpi_scale = 1.0f;
    AppState *app = (AppState *)os_mem_alloc(sizeof(AppState));
    app_init(app);
    app->theme_id = THEME_TOMORROW;
    app->zoom = 1.0f;

    const i32 W = 1360, H = 860;
    Rect vp = rect_make(0, 53, W - 12, H - 53 - 21);
    u32 *fb = (u32 *)os_mem_alloc((usize)W * (usize)H * sizeof(u32));
    SwCanvas canvas = {0};
    OS_Input inp = {0};
    inp.win_w = W;
    inp.win_h = H;
    inp.focused = 1;
    inp.mouse_in_window = 1;

    Str tjson = STR(
        "{\"posts\":["
        "{\"no\":100,\"resto\":0,\"time\":1000,\"now\":\"12/28/26(Mon)16:39:44\",\"com\":\"OP post\"},"
        "{\"no\":101,\"resto\":100,\"time\":1005,\"now\":\"12/28/26(Mon)16:39:44\","
        "\"com\":\"Wrong. He simply has amnesia, and that treacherous zombie dragged him away to her pack.\"},"
        "{\"no\":102,\"resto\":100,\"time\":1010,\"now\":\"12/28/26(Mon)16:40:00\","
        "\"com\":\"Line 1<br>Line 2<br>Line 3<br>Line 4<br>Line 5<br>Line 6<br>Line 7<br>Line 8<br>Line 9<br>Line 10\"}"
        "]}");
    app->tabs[0].thread.arena = arena_create(KB(64));
    CHECK(boundary_parse_thread_json(&app->tabs[0].thread, STR("a"), 100, tjson));
    app->tabs[0].has_thread = 1;

    /* 1. Continuous mouse tracking on same quote target updates anchor_x/anchor_y */
    b32 hit_q = 0;
    inp.mouse_x = 200;
    inp.mouse_y = 300;
    chan_hover_quote_set(app, STR_EMPTY, 0, 101, 100, &inp, 1.0, &hit_q);
    CHECK(hit_q == 1 && app->hover_quote.active == 1);
    CHECK(app->hover_quote.anchor_x == 200 && app->hover_quote.anchor_y == 300);

    inp.mouse_x = 237;
    inp.mouse_y = 342;
    chan_hover_quote_set(app, STR_EMPTY, 0, 101, 100, &inp, 1.016, &hit_q);
    CHECK(app->hover_quote.anchor_x == 237 && app->hover_quote.anchor_y == 342);

    /* 2. Exact (+45, -120) offset at 1.0x zoom */
    i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    b32 rd = 0;
    canvas_init(&canvas, fb, W, H);
    canvas_clear(&canvas, rgb_hex(0x1D1F21));
    draw_quote_hovercard(app, &app->tabs[0], &canvas, vp, &inp, 1.02, &rd);
    test_find_border_bbox(fb, W, H, 0xFF000000u, &x0, &y0, &x1, &y1);
    CHECK(x0 == 237 + 45);
    CHECK(y0 == 342 - 120);
    /* Solid 1px black outline with no drop shadow outside right/bottom edges */
    CHECK(fb[(y0 + 2) * W + (x1 + 1)] == 0xFF1D1F21u);
    CHECK(fb[(y0 + 2) * W + (x1 + 2)] == 0xFF1D1F21u);
    CHECK(fb[(y1 + 1) * W + (x0 + 2)] == 0xFF1D1F21u);
    CHECK(fb[(y1 + 2) * W + (x0 + 2)] == 0xFF1D1F21u);

    /* 3. Exact (+68, -180) offset at 1.5x zoom */
    app->zoom = 1.5f;
    inp.mouse_x = 235;
    inp.mouse_y = 300;
    chan_hover_quote_set(app, STR_EMPTY, 0, 101, 100, &inp, 1.04, &hit_q);
    canvas_init(&canvas, fb, W, H);
    canvas_clear(&canvas, rgb_hex(0x1D1F21));
    draw_quote_hovercard(app, &app->tabs[0], &canvas, vp, &inp, 1.04, &rd);
    test_find_border_bbox(fb, W, H, 0xFF000000u, &x0, &y0, &x1, &y1);
    CHECK(x0 == 235 + 68);
    CHECK(y0 == 300 - 180);

    /* 4. Pushed down flush to top of viewport (vp.y) when mouse is near top */
    app->zoom = 1.0f;
    inp.mouse_x = 160;
    inp.mouse_y = vp.y + 40;
    chan_hover_quote_set(app, STR_EMPTY, 0, 101, 100, &inp, 1.06, &hit_q);
    canvas_init(&canvas, fb, W, H);
    canvas_clear(&canvas, rgb_hex(0x1D1F21));
    draw_quote_hovercard(app, &app->tabs[0], &canvas, vp, &inp, 1.06, &rd);
    test_find_border_bbox(fb, W, H, 0xFF000000u, &x0, &y0, &x1, &y1);
    CHECK(x0 == 160 + 45);
    CHECK(y0 == vp.y);

    /* 5. Clamped flush to bottom of viewport when a tall card would clip the bottom */
    inp.mouse_x = 160;
    inp.mouse_y = vp.y + vp.h - 10;
    chan_hover_quote_set(app, STR_EMPTY, 0, 102, 100, &inp, 1.08, &hit_q);
    canvas_init(&canvas, fb, W, H);
    canvas_clear(&canvas, rgb_hex(0x1D1F21));
    draw_quote_hovercard(app, &app->tabs[0], &canvas, vp, &inp, 1.08, &rd);
    test_find_border_bbox(fb, W, H, 0xFF000000u, &x0, &y0, &x1, &y1);
    CHECK(x0 == 160 + 45);
    CHECK(y1 == vp.y + vp.h - 1);

    /* 6. Flipped to left side of mouse (right edge at mouse_x - 45) when within 400px of right edge */
    inp.mouse_x = vp.w - 300;
    inp.mouse_y = 350;
    chan_hover_quote_set(app, STR_EMPTY, 0, 101, 100, &inp, 1.10, &hit_q);
    canvas_init(&canvas, fb, W, H);
    canvas_clear(&canvas, rgb_hex(0x1D1F21));
    draw_quote_hovercard(app, &app->tabs[0], &canvas, vp, &inp, 1.10, &rd);
    test_find_border_bbox(fb, W, H, 0xFF000000u, &x0, &y0, &x1, &y1);
    CHECK(x1 == inp.mouse_x - 45 - 1);
    CHECK(y0 == 350 - 120);

    /* 7. Solid 1px black outline and no shadow on light theme too */
    app->theme_id = THEME_YOTSUBA_B;
    canvas_init(&canvas, fb, W, H);
    canvas_clear(&canvas, rgb_hex(0xEEF2FF));
    draw_quote_hovercard(app, &app->tabs[0], &canvas, vp, &inp, 1.12, &rd);
    CHECK(fb[y0 * W + x0] == 0xFF000000u && fb[y1 * W + x1] == 0xFF000000u);
    CHECK(fb[(y0 + 2) * W + (x1 + 1)] == 0xFFEEF2FFu);
    CHECK(fb[(y1 + 1) * W + (x0 + 2)] == 0xFFEEF2FFu);

    os_mem_free(fb);
    app_shutdown(app);
    os_mem_free(app);
}
