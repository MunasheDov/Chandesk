#pragma once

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

    /* Open Catalog Sort dropdown -> pick item 2 (SORT_REPLIES) */
    i32 sort_btn_y = pop_y + 8 + 20 + 26 + 26 + 7 + 20 + 21 + 23 + 17 + 26;
    inp.mouse_x = dd_x + 20;
    inp.mouse_y = sort_btn_y + 10;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    CHECK(app_update_and_render(app, &inp, &cv, 2.2) == 1 && app->settings_sub_open == SETTINGS_SUB_SORT);
    i32 sort_sub_x = dd_x + 136 - 150;
    i32 sort_sub_y = sort_btn_y + 22 + 2;
    inp.mouse_x = sort_sub_x + 30;
    inp.mouse_y = sort_sub_y + 4 + 2 * 21 + 8;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    CHECK(app_update_and_render(app, &inp, &cv, 2.25) == 1 && app->tabs[0].sort_mode == SORT_REPLIES);
    CHECK(app->settings_sub_open == SETTINGS_SUB_NONE);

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

    /* Hover stats string to the left of Expand -> tooltip explains Posts / Files / IPs / Page */
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.mouse_x = exp_x - 20;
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
