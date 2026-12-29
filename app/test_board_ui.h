#pragma once

/*
 * Unit tests for Rect cut/layout primitives, main bar Home/Sort/View buttons,
 * SORT_PPM (posts per minute), and Classic board view rendering.
 * Included by app/test_core.c. Pure C11, zero libc, zero OS headers.
 */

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
