#pragma once

/*
 * Comprehensive App State-Space & Codec Fuzz Tests (included by app/test_core.c).
 * Exercises chunked arenas, GIF89a/BMP codecs + malformed fuzz inputs, full 28-field JSON
 * boundary + UTF-16 surrogates, multi-tab/history/jump state machine, recursive inline
 * subtrees + cycle guards, spoilers, text selection + Ctrl+C, filter + all 5 catalog sorts,
 * extreme zoom/viewport bounds, keyboard scrolling, and theme live-preview commit/revert.
 */

#include "base/base_gif.h"

static void test_chunked_arena_lifecycle(void) {
    Arena a = arena_create(256);
    CHECK(arena_capacity(&a) == 256 && arena_used(&a) == 0);

    /* Force growth across multiple chunks and verify earlier allocations remain intact */
    u32 *first = arena_push(&a, u32, 16);
    for (i32 i = 0; i < 16; ++i) first[i] = (u32)(0xA000u + (u32)i);

    ArenaTemp mark = arena_temp_begin(&a);
    isize cap_before_temp = arena_capacity(&a);
    for (i32 k = 0; k < 10; ++k) {
        u8 *blk = arena_push_raw(&a, u8, 200);
        mem_set(blk, (u8)(0x30 + k), 200);
    }
    CHECK(arena_capacity(&a) > cap_before_temp);
    CHECK(arena_used(&a) >= 2064);

    /* Rolling back ArenaTemp frees overflow chunks and restores capacity */
    arena_temp_end(mark);
    CHECK(arena_capacity(&a) == cap_before_temp);
    b32 intact = 1;
    for (i32 i = 0; i < 16; ++i) {
        if (first[i] != (u32)(0xA000u + (u32)i)) intact = 0;
    }
    CHECK(intact);

    /* Oversized single push + arena_reset collapses back to initial single chunk */
    u8 *big = arena_push(&a, u8, 4096);
    CHECK(big != 0 && big[0] == 0 && big[4095] == 0);
    CHECK(arena_capacity(&a) >= 4096);
    arena_reset(&a);
    CHECK(arena_used(&a) == 0 && arena_capacity(&a) == 256);
    arena_destroy(&a);
    CHECK(arena_capacity(&a) == 0 && arena_used(&a) == 0);
}

static void test_gif_and_bmp_codecs(void) {
    /* Spec-compliant 2-frame 4x4 animated GIF89a (frame 0 = red GCT, frame 1 = green LCT, disposal=2, 50ms/70ms) */
    static const u8 kGif2Frame[] = {
        0x47, 0x49, 0x46, 0x38, 0x39, 0x61, 0x04, 0x00, 0x04, 0x00, 0x81, 0x00, 0x00, 0xFF, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x21, 0xF9, 0x04, 0x08, 0x05, 0x00, 0x00,
        0x00, 0x21, 0xFF, 0x0B, 0x4E, 0x45, 0x54, 0x53, 0x43, 0x41, 0x50, 0x45, 0x32, 0x2E, 0x30, 0x03,
        0x01, 0x00, 0x00, 0x00, 0x2C, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x04, 0x00, 0x00, 0x08, 0x09,
        0x00, 0x01, 0x08, 0x1C, 0x48, 0xB0, 0x20, 0x80, 0x80, 0x00, 0x21, 0xF9, 0x04, 0x08, 0x07, 0x00,
        0x00, 0x00, 0x21, 0xFF, 0x0B, 0x4E, 0x45, 0x54, 0x53, 0x43, 0x41, 0x50, 0x45, 0x32, 0x2E, 0x30,
        0x03, 0x01, 0x00, 0x00, 0x00, 0x2C, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x04, 0x00, 0x81, 0x00,
        0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x09, 0x00, 0x01, 0x08,
        0x1C, 0x48, 0xB0, 0x20, 0x80, 0x80, 0x00, 0x3B,
    };

    OS_DecodedImage img = {0};
    b32 ok = base_decode_gif(kGif2Frame, (isize)sizeof(kGif2Frame), 0, 0, &img);
    CHECK(ok && img.w == 4 && img.h == 4 && img.frame_count == 2);
    CHECK(img.delays_ms != 0 && img.delays_ms[0] == 50 && img.delays_ms[1] == 70);
    CHECK(img.pixels[0] == 0xFFFF0000u);
    CHECK(img.pixels[16] == 0xFF00FF00u);

    /* Encode BMP from decoded frame 0 and validate header & RGB pixel order */
    u8 *bmp = 0;
    isize bmp_len = 0;
    CHECK(base_encode_bmp_bgra(img.pixels, img.w, img.h, &bmp, &bmp_len));
    CHECK(bmp != 0 && bmp_len == 54 + 4 * 12);
    CHECK(bmp[0] == 'B' && bmp[1] == 'M' && bmp[18] == 4 && bmp[22] == 4 && bmp[28] == 24);
    /* Red pixel in 24-bit BGR is (0, 0, 255) */
    CHECK(bmp[54] == 0 && bmp[55] == 0 && bmp[56] == 255);
    os_mem_free(bmp);
    os_mem_free(img.pixels);
    os_mem_free(img.delays_ms);

    /* On-the-fly downscaling of GIF during decode (4x4 -> 2x2) */
    OS_DecodedImage scaled = {0};
    CHECK(base_decode_gif(kGif2Frame, (isize)sizeof(kGif2Frame), 2, 2, &scaled));
    CHECK(scaled.w == 2 && scaled.h == 2 && scaled.frame_count == 2);
    CHECK(scaled.pixels[0] == 0xFFFF0000u && scaled.pixels[4] == 0xFF00FF00u);
    os_mem_free(scaled.pixels);
    os_mem_free(scaled.delays_ms);

    /* Malformed / dimension-bomb / truncated GIF fuzz checks must fail cleanly */
    static const u8 kBadHeader[] = "PNG89a1234567890";
    static const u8 kDimBomb[]   = { 'G', 'I', 'F', '8', '9', 'a', 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0x3B };
    OS_DecodedImage bad = {0};
    CHECK(!base_decode_gif(kBadHeader, (isize)sizeof(kBadHeader), 0, 0, &bad));
    CHECK(!base_decode_gif(kDimBomb, (isize)sizeof(kDimBomb), 0, 0, &bad));
    for (isize trunc = 0; trunc < 20; ++trunc) {
        CHECK(!base_decode_gif(kGif2Frame, trunc, 0, 0, &bad));
    }

    /* Standalone box downscaler preserves exact opaque alpha and averages RGB */
    u32 *grid = (u32 *)os_mem_alloc(8u * 8u * sizeof(u32));
    for (i32 i = 0; i < 64; ++i) grid[i] = (i & 1) ? 0xFF804020u : 0xFF408060u;
    OS_DecodedImage dimg = { grid, 0, 8, 8, 1 };
    base_downscale_image_if_needed(&dimg, 4, 4);
    CHECK(dimg.w == 4 && dimg.h == 4);
    CHECK((dimg.pixels[0] >> 24) == 0xFFu);
    CHECK(((dimg.pixels[0] >> 16) & 0xFFu) == 0x60u);
    os_mem_free(dimg.pixels);
}

static void test_json_boundary_all_fields_and_fuzz(void) {
    Arena a = arena_create(KB(16));
    /* Exercise all 28 Post fields, UTF-16 surrogate pair, HTML entities, and unknown skipped objects */
    const char *full_json =
        "{\"posts\":[{"
        "\"no\":42001,\"resto\":0,\"time\":1700000100,\"now\":\"12/28/26(Mon)01:02:03\","
        "\"name\":\"Anon &amp; Co\",\"trip\":\"!AbC&#039;12\",\"id\":\"XyZ12345\","
        "\"capcode\":\"mod\",\"country\":\"JP\",\"country_name\":\"Japan &amp; East\","
        "\"sub\":\"Hello \\uD83D\\uDE00 &lt;Test&gt;\",\"com\":\"&gt;greentext<br>body\","
        "\"tim\":1700000100123,\"filename\":\"pic &quot;1&quot;\",\"ext\":\".png\","
        "\"fsize\":123456,\"w\":1920,\"h\":1080,\"tn_w\":250,\"tn_h\":140,"
        "\"spoiler\":1,\"filedeleted\":0,\"sticky\":1,\"closed\":1,\"archived\":1,"
        "\"replies\":99,\"images\":44,\"unique_ips\":31,\"last_modified\":1700009999,"
        "\"unknown_nested\":{\"a\":[1,2,{\"b\":\"skip\"}],\"c\":true}"
        "}]}";

    ThreadData td = {0};
    td.arena = arena_create(KB(4));
    CHECK(boundary_parse_thread_json(&td, STR("g"), 42001, str_from_cstr(full_json)));
    CHECK(td.post_count == 1);
    const Post *p = &td.posts[0];
    CHECK(p->no == 42001 && p->resto == 0 && p->time == 1700000100);
    CHECK(str_eq(p->name, STR("Anon & Co")) && str_eq(p->trip, STR("!AbC'12")));
    CHECK(str_eq(p->poster_id, STR("XyZ12345")) && str_eq(p->capcode, STR("mod")));
    CHECK(str_eq(p->country, STR("JP")) && str_eq(p->country_name, STR("Japan & East")));
    /* Verify UTF-16 surrogate pair \uD83D\uDE00 decoded to 4-byte UTF-8 F0 9F 98 80 */
    CHECK(str_contains_nocase(p->sub, STR("\xF0\x9F\x98\x80")));
    CHECK(str_contains_nocase(p->sub, STR("<Test>")));
    CHECK(p->has_tim && p->tim == 1700000100123LL && str_eq(p->ext, STR(".png")));
    CHECK(str_eq(p->filename, STR("pic \"1\"")) && p->fsize == 123456);
    CHECK(p->w == 1920 && p->h == 1080 && p->tn_w == 250 && p->tn_h == 140);
    CHECK(p->spoiler && !p->filedeleted && p->sticky && p->closed && p->archived);
    CHECK(p->replies == 99 && p->images == 44 && p->unique_ips == 31 && p->last_modified == 1700009999);
    arena_destroy(&td.arena);

    /* Fuzz deeply nested & malformed JSON inputs */
    char deep[160];
    for (i32 i = 0; i < 70; ++i) deep[i] = '{';
    for (i32 i = 0; i < 70; ++i) deep[70 + i] = '}';
    deep[140] = 0;
    JsonReader dr = json_reader_make(str_from_cstr(deep));
    json_skip_value(&dr);
    CHECK(dr.error == 1);

    const char *bad_cases[] = {
        "", "{", "{\"posts\":[{", "{\"posts\":\"not_an_array\"}", "{\"posts\":[{\"no\":1,\"sub\":\"unterminated",
    };
    for (isize i = 0; i < countof(bad_cases); ++i) {
        ThreadData bad_td = {0};
        bad_td.arena = arena_create(KB(4));
        CHECK(!boundary_parse_thread_json(&bad_td, STR("g"), 1, str_from_cstr(bad_cases[i])));
        arena_destroy(&bad_td.arena);
    }
    arena_destroy(&a);
}

static void test_app_state_space_navigation_and_interactions(void) {
    g_mock_config_len = 0;
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);

    /* Seed catalog on /g/ with 4 varied threads for sort/filter testing */
    CatalogData *cat = app_alloc_catalog_slot(app, "g");
    cat->arena = arena_create(KB(32));
    cat->fetched_at = 100.0;
    const char *cat_json =
        "[{\"page\":1,\"threads\":["
        "{\"no\":10,\"time\":1000,\"last_modified\":2000,\"replies\":5,\"images\":1,\"sub\":\"Alpha\",\"com\":\"first\"},"
        "{\"no\":20,\"time\":3000,\"last_modified\":4000,\"replies\":50,\"images\":2,\"sub\":\"Beta\",\"com\":\"second\"},"
        "{\"no\":30,\"time\":2000,\"last_modified\":5000,\"replies\":10,\"images\":25,\"sub\":\"Gamma\",\"com\":\"third\"},"
        "{\"no\":40,\"time\":4000,\"last_modified\":3000,\"replies\":2,\"images\":0,\"sub\":\"Delta\",\"com\":\"match_me\"}"
        "]}]";
    CHECK(boundary_parse_catalog_json(cat, STR("g"), str_from_cstr(cat_json)));

    /* Multi-tab creation, switching (Ctrl+Tab / Ctrl+Shift+Tab), and closing (Ctrl+W) */
    CHECK(app->tab_count == 1 && app->active_tab == 0);
    app_create_tab(app, VIEW_CATALOG, "v", 0, STR_EMPTY, 0, 1, 0);
    app_create_tab(app, VIEW_CATALOG, "tv", 0, STR_EMPTY, 0, 1, 0);
    CHECK(app->tab_count == 3 && app->active_tab == 2);

    enum { W = 1200, H = 800 };
    u32 *fb = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    OS_Input inp = {0};
    inp.win_w = W;
    inp.win_h = H;
    inp.focused = 1;
    inp.mouse_in_window = 1;
    SwCanvas canvas = {0};

    /* Ctrl+Tab wraps 2 -> 0; Ctrl+Shift+Tab wraps 0 -> 2 */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_TAB, OS_MOD_CTRL };
    inp.key_count = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 10.0);
    CHECK(app->active_tab == 0);

    inp.keys[0] = (OS_KeyEvent){ OS_KEY_TAB, OS_MOD_CTRL | OS_MOD_SHIFT };
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 10.1);
    CHECK(app->active_tab == 2);

    /* Close tabs down to last one: closing final tab recreates a clean catalog tab */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_W, OS_MOD_CTRL };
    for (i32 k = 0; k < 3; ++k) {
        canvas_init(&canvas, fb, W, H);
        app_update_and_render(app, &inp, &canvas, 10.2 + (f64)k * 0.1);
    }
    inp.key_count = 0;
    CHECK(app->tab_count == 1 && app->active_tab == 0);

    /* Quick jump box parsing: /v/ -> thread g/123456 -> full URL -> invalid ref */
    tab_navigate_catalog(app, 0, "g", 0);
    cstr_copy_cstr(app->jump_box.buf, (isize)sizeof(app->jump_box.buf), "g/123456");
    app->jump_box.len = 8;
    app_handle_jump_submit(app);
    CHECK(tab_cur_entry_c(&app->tabs[0])->kind == VIEW_THREAD);
    CHECK(tab_cur_entry_c(&app->tabs[0])->thread_no == 123456);
    CHECK(tab_can_back(&app->tabs[0]) && !tab_can_fwd(&app->tabs[0]));

    /* Back (mouse button 8) & Forward (mouse button 9) history navigation */
    inp.btn_pressed[OS_MBTN_BACK] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 11.0);
    inp.btn_pressed[OS_MBTN_BACK] = 0;
    CHECK(tab_cur_entry_c(&app->tabs[0])->kind == VIEW_CATALOG && tab_can_fwd(&app->tabs[0]));

    inp.btn_pressed[OS_MBTN_FWD] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 11.1);
    inp.btn_pressed[OS_MBTN_FWD] = 0;
    CHECK(tab_cur_entry_c(&app->tabs[0])->kind == VIEW_THREAD && tab_cur_entry_c(&app->tabs[0])->thread_no == 123456);

    /* Load a 3-post thread with spoiler, media, quotes, and URL to exercise thread state space */
    BrowserTab *tab = &app->tabs[0];
    tab->thread.arena = arena_create(KB(32));
    const char *th_json =
        "{\"posts\":["
        "{\"no\":100,\"resto\":0,\"time\":1700000000,\"name\":\"OP\",\"sub\":\"Topic\","
        "\"tim\":1700000000001,\"filename\":\"op\",\"ext\":\".jpg\",\"w\":400,\"h\":300,\"tn_w\":200,\"tn_h\":150,"
        "\"com\":\"OP text <s>secret</s> https://youtu.be/dQw4w9WgXcQ\"},"
        "{\"no\":101,\"resto\":100,\"time\":1700000010,\"name\":\"Anonymous\","
        "\"com\":\"<a href=\\\"#p100\\\" class=\\\"quotelink\\\">&gt;&gt;100</a> reply one\"},"
        "{\"no\":102,\"resto\":100,\"time\":1700000020,\"name\":\"Anonymous\","
        "\"com\":\"<a href=\\\"#p101\\\" class=\\\"quotelink\\\">&gt;&gt;101</a> reply two\"}"
        "]}";
    CHECK(boundary_parse_thread_json(&tab->thread, STR("g"), 100, str_from_cstr(th_json)));
    tab->has_thread = 1;
    tab->fetch_state = TAB_FETCH_IDLE;
    tab->layout_gen++;

    /* Recursive inline nesting + expanded media + embed inside inline subtree, then cascade cleanup */
    tab_toggle_inline(app, tab, 1, 101, 0);
    CHECK(tab->inline_count == 1 && tab_is_inlined(tab, 1, 101));
    u64 child101_id = 0;
    for (i32 i = 0; i < MAX_INLINED_REPLIES; ++i) {
        if (tab->inlines[i].used && tab->inlines[i].target_no == 101) child101_id = tab->inlines[i].child_id;
    }
    CHECK(child101_id > 0);
    tab_toggle_inline(app, tab, child101_id, 102, 1);
    tab_expand_instance_media(app, tab, child101_id, &tab->thread.posts[0]);
    tab_toggle_embed(app, tab, 0, child101_id, 2, STR("https://youtu.be/dQw4w9WgXcQ"));
    CHECK(tab->inline_count == 2 && tab->expanded_count == 1 && app->embed_count == 1);

    /* Render nested inlines + expanded media + embed at narrow, normal, and zoomed viewports */
    app_set_zoom(app, 2.5f);
    CHECK(app->zoom >= 2.49f && app->zoom <= 2.51f);
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 11.2);
    app_set_zoom(app, 0.5f);
    CHECK(app->zoom >= 0.49f && app->zoom <= 0.51f);
    canvas_init(&canvas, fb, 480, 360);
    app_update_and_render(app, &inp, &canvas, 11.3);
    app_set_zoom(app, 1.0f);

    /* Collapsing parent inline cascades to remove child inline, expanded media, and embed */
    tab_toggle_inline(app, tab, 1, 101, 0);
    CHECK(tab->inline_count == 0 && tab->expanded_count == 0 && app->embed_count == 0);

    /* Spoiler pin/unpin toggle */
    CHECK(!tab_is_spoiler_pinned(tab, 100, 1));
    tab_toggle_spoiler(tab, 100, 1);
    CHECK(tab_is_spoiler_pinned(tab, 100, 1));
    tab_toggle_spoiler(tab, 100, 1);
    CHECK(!tab_is_spoiler_pinned(tab, 100, 1));

    /* Text selection extraction + Ctrl+C */
    Str sel = extract_selected_comment_text(&app->frame, &tab->thread.posts[0], 0, 7);
    CHECK(str_eq(sel, STR("OP text")));

    /* Keyboard scrolling (PgDn / PgUp / End / Home) */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_PAGE_DOWN, 0 };
    inp.key_count = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 11.4);
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_END, 0 };
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 11.5);
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_HOME, 0 };
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 11.6);
    inp.key_count = 0;
    CHECK(tab->scroll.target_y >= 0.0f);

    /* Theme live preview revert on Escape */
    ThemeId orig_theme = app->theme_id;
    app->preview_orig_theme = orig_theme;
    app->preview_kind = PREVIEW_THEME;
    app->theme_id = (orig_theme == THEME_TOMORROW) ? THEME_YOTSUBA : THEME_TOMORROW;
    app->popover = POP_THEME;
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_ESCAPE, 0 };
    inp.key_count = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 11.7);
    inp.key_count = 0;
    CHECK(app->popover == POP_NONE && app->theme_id == orig_theme && app->preview_kind == PREVIEW_NONE);

    /* All 5 catalog sort modes render cleanly */
    tab_navigate_catalog(app, 0, "g", 0);
    for (i32 sm = 0; sm < SORT_COUNT; ++sm) {
        tab->sort_mode = (CatalogSort)sm;
        canvas_init(&canvas, fb, W, H);
        app_update_and_render(app, &inp, &canvas, 12.0 + (f64)sm * 0.1);
    }

    /* Verify catalog toolbar Sort button stays at identical coordinates across short (/g/) and long (/tv/) titles */
    app->boards_arena = arena_create(KB(4));
    app->boards = arena_push(&app->boards_arena, Board, 2);
    app->boards[0] = (Board){ STR("g"), STR("Technology"), 1 };
    app->boards[1] = (Board){ STR("tv"), STR("Television & Film"), 1 };
    app->board_count = 2;
    i32 fixed_sort_x = 250 + 210 + os_text_width(OS_FONT_REGULAR, 12, STR("Sort:")) + 6;
    inp.mouse_x = fixed_sort_x + 20;
    inp.mouse_y = (i32)app->tw.tab_bar_h + (i32)app->tw.top_bar_h + 14;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 12.50);
    CHECK(app->popover == POP_SORT);
    app->popover = POP_NONE;
    tab_navigate_catalog(app, 0, "tv", 0);
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 12.55);
    CHECK(app->popover == POP_SORT);
    app->popover = POP_NONE;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    tab_navigate_catalog(app, 0, "g", 0);

    /* Catalog filter shrinks displayed items without errors */
    cstr_copy_cstr(tab->filter_box.buf, (isize)sizeof(tab->filter_box.buf), "match_me");
    tab->filter_box.len = 8;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 12.6);

    /* Relative time delta formatting across all time scales */
    Arena ta = arena_create(KB(4));
    CHECK(str_eq(format_time_delta(&ta, 1000, 1000), STR("just now")));
    CHECK(str_eq(format_time_delta(&ta, 1001, 1000), STR("1 second ago")));
    CHECK(str_eq(format_time_delta(&ta, 1045, 1000), STR("45 seconds ago")));
    CHECK(str_eq(format_time_delta(&ta, 1060, 1000), STR("1 minute ago")));
    CHECK(str_eq(format_time_delta(&ta, 1900, 1000), STR("15 minutes ago")));
    CHECK(str_eq(format_time_delta(&ta, 4600, 1000), STR("1 hour ago")));
    CHECK(str_eq(format_time_delta(&ta, 1000 + 86400, 1000), STR("yesterday")));
    CHECK(str_eq(format_time_delta(&ta, 1000 + 86400 * 5, 1000), STR("5 days ago")));
    CHECK(str_eq(format_time_delta(&ta, 1000 + 86400 * 40, 1000), STR("1 month ago")));
    CHECK(str_eq(format_time_delta(&ta, 1000 + 86400 * 400, 1000), STR("1 year ago")));
    arena_destroy(&ta);

    os_mem_free(fb);
    app_shutdown(app);
    os_mem_free(app);
}

static void mock_deliver_thread(AppState *app, i32 tab_idx, const char *board,
                                i64 base_no, i32 n_posts, i32 status, f64 now_s) {
    mem_zero(&g_mock_poll_res, sizeof(g_mock_poll_res));
    g_mock_poll_res.req_id = app->tabs[tab_idx].pending_req_id;
    g_mock_poll_res.kind = CHAN_HTTP_THREAD;
    g_mock_poll_res.tab_index = tab_idx;
    g_mock_poll_res.status_code = status;
    cstr_copy_cstr(g_mock_poll_res.board, (isize)sizeof(g_mock_poll_res.board), board);
    g_mock_poll_res.thread_no = base_no;
    if (status == HTTP_OK && n_posts > 0) {
        g_mock_poll_res.parsed_ok = 1;
        g_mock_poll_res.thread.arena = arena_create(KB(16));
        g_mock_poll_res.thread.posts = arena_push(&g_mock_poll_res.thread.arena, Post, n_posts);
        g_mock_poll_res.thread.post_count = n_posts;
        for (i32 pi = 0; pi < n_posts; ++pi) g_mock_poll_res.thread.posts[pi].no = base_no + pi;
    }
    g_mock_has_poll_res = 1;
    app_poll_http(app, now_s);
}

static void test_startup_scheduling_and_prefetch(void) {
    /* 1. Fresh boards.json (< 24h TTL) skips immediate boards fetch, schedules deferred prune */
    g_mock_config_len = 0;
    g_mock_prune_calls = 0;
    g_mock_fetch_calls = 0;
    g_mock_boards_count = 2;
    g_mock_boards_age_sec = 300;

    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    CHECK(app->board_count == 2);
    CHECK(app->boards_refresh_pending == 0);
    CHECK(g_mock_fetch_calls == 1); /* Only catalog.json fired! */
    CHECK(g_mock_last_fetch_kind == CHAN_HTTP_CATALOG);
    CHECK(g_mock_prune_calls == 0);

    /* Deferred prune fires only once t >= prune_at_sec */
    app_tick_background_tasks(app, app->prune_at_sec - 0.5);
    CHECK(g_mock_prune_calls == 0);
    app_tick_background_tasks(app, app->prune_at_sec + 0.1);
    CHECK(g_mock_prune_calls == 1);
    CHECK(app->prune_done == 1);

    /* 2. Catalog If-Modified-Since + 304 Not Modified clears loading & updates fetched_at */
    CatalogData *slot = app_alloc_catalog_slot(app, "g");
    slot->arena = arena_create(KB(16));
    slot->thread_count = 1;
    slot->threads = arena_push(&slot->arena, Post, 1);
    slot->threads[0].no = 12345;
    cstr_copy_cstr(slot->last_modified, (isize)sizeof(slot->last_modified), "Mon, 28 Dec 2026 12:00:00 GMT");
    slot->fetched_at = 0.0;

    tab_fetch_current(app, 0, 0);
    CHECK(cstr_eq(g_mock_last_ims, "Mon, 28 Dec 2026 12:00:00 GMT"));
    CHECK(app->tabs[0].fetch_state == TAB_FETCH_LOADING);

    mem_zero(&g_mock_poll_res, sizeof(g_mock_poll_res));
    g_mock_poll_res.req_id = app->tabs[0].pending_req_id;
    g_mock_poll_res.kind = CHAN_HTTP_CATALOG;
    g_mock_poll_res.status_code = 304;
    g_mock_poll_res.not_modified = 1;
    g_mock_poll_res.tab_index = 0;
    cstr_copy_cstr(g_mock_poll_res.board, (isize)sizeof(g_mock_poll_res.board), "g");
    g_mock_has_poll_res = 1;

    CHECK(app_poll_http(app, 42.0) == 1);
    CHECK(app->tabs[0].fetch_state == TAB_FETCH_IDLE);
    CHECK(slot->fetched_at >= 41.9);

    /* 3. Hover-intent prefetch populates pref_threads and click consumes it with 0 extra HTTP calls */
    app->last_api_req_t = 10.0;
    app_note_hover_prefetch(app, "g", 99999, 50.0);
    i32 before_pref = g_mock_fetch_calls;
    app_tick_background_tasks(app, 50.10);
    CHECK(g_mock_fetch_calls == before_pref);
    app_tick_background_tasks(app, 50.20);
    CHECK(g_mock_fetch_calls == before_pref + 1);
    CHECK(g_mock_last_fetch_kind == CHAN_HTTP_PREFETCH_THREAD);

    /* Deliver prefetched thread result */
    mem_zero(&g_mock_poll_res, sizeof(g_mock_poll_res));
    g_mock_poll_res.kind = CHAN_HTTP_PREFETCH_THREAD;
    g_mock_poll_res.status_code = 200;
    g_mock_poll_res.parsed_ok = 1;
    g_mock_poll_res.thread_no = 99999;
    cstr_copy_cstr(g_mock_poll_res.board, (isize)sizeof(g_mock_poll_res.board), "g");
    g_mock_poll_res.thread.arena = arena_create(KB(16));
    cstr_copy_cstr(g_mock_poll_res.thread.board, (isize)sizeof(g_mock_poll_res.thread.board), "g");
    g_mock_poll_res.thread.op_no = 99999;
    g_mock_poll_res.thread.post_count = 1;
    g_mock_poll_res.thread.posts = arena_push(&g_mock_poll_res.thread.arena, Post, 1);
    g_mock_poll_res.thread.posts[0].no = 99999;
    g_mock_has_poll_res = 1;
    CHECK(app_poll_http(app, 50.30) == 1);

    /* Navigating to thread 99999 should hit pref_threads with ZERO new HTTP fetches! */
    i32 before_nav = g_mock_fetch_calls;
    app->last_time_sec = 50.50;
    tab_navigate_thread(app, 0, "g", 99999, STR("Prefetched"), 0);
    CHECK(g_mock_fetch_calls == before_nav);
    CHECK(app->tabs[0].has_thread == 1);
    CHECK(app->tabs[0].thread.op_no == 99999);
    CHECK(app->tabs[0].fetch_state == TAB_FETCH_IDLE);

    app_shutdown(app);
    os_mem_free(app);

    /* 4. Stale boards.json (> 24h) defers boards refresh politely instead of firing at t = 0 */
    g_mock_fetch_calls = 0;
    g_mock_boards_count = 1;
    g_mock_boards_age_sec = 90000;
    app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    CHECK(app->boards_refresh_pending == 1);
    CHECK(g_mock_fetch_calls == 1); /* Still only catalog.json at t=0 */
    /* 5. One-shot idle memory trim evicts unused stale background catalogs and disarms timer */
    CatalogData *bg_cat = app_alloc_catalog_slot(app, "v");
    bg_cat->arena = arena_create(KB(16));
    bg_cat->fetched_at = 1.0;
    app_schedule_mem_trim(app, 8.0);
    CHECK(app->mem_trim_at_sec > 0.0);
    app_tick_background_tasks(app, app->mem_trim_at_sec + 120.0);
    CHECK(app->mem_trim_at_sec == 0.0);
    CHECK(app_find_catalog(app, "v") == 0);

    /* 6. Clicking a hovered video transfers the live OS_VideoHandle seamlessly (preserves playback time) */
    Post vp = {0};
    vp.no = 55555;
    vp.has_tim = 1;
    vp.tim = 1700000000000LL;
    vp.ext = STR(".webm");
    vp.w = 1280;
    vp.h = 720;
    vp.media_url = STR("https://i.4cdn.org/g/1700000000000.webm");
    vp.media_hash = hash64_str(vp.media_url);
    OS_Input minp = {0};
    minp.win_w = 1280;
    minp.win_h = 800;
    u32 opens_before = g_mock_vid_open_count;
    u32 closes_before = g_mock_vid_close_count;
    hover_media_trigger(app, &vp, &minp);
    CHECK(g_mock_vid_open_count == opens_before + 1);
    u32 live_vid_id = app->hover_media.video.id;
    CHECK(live_vid_id != 0);
    tab_expand_instance_media(app, &app->tabs[0], 777, &vp);
    hover_media_stop(app);
    ExpandedMedia *em = tab_find_expanded(&app->tabs[0], 777);
    CHECK(em != 0 && em->is_video == 1);
    CHECK(em->vp.video.id == live_vid_id);
    CHECK(g_mock_vid_open_count == opens_before + 1);
    CHECK(g_mock_vid_close_count == closes_before);

    /* 7. Video scrubbing mutes audio while dragging and restores user mute state on release */
    u32 *vfb = (u32 *)os_mem_calloc(640u * 400u, sizeof(u32));
    SwCanvas vc = {0};
    canvas_init(&vc, vfb, 640, 400);
    g_mock_vid_dur_sec = 30.0;
    g_mock_vid_last_muted = 0;
    app->volume = 0.5f;
    em->vp.muted = 0;
    b32 vneed = 0;
    OS_Cursor vcur = OS_CURSOR_ARROW;
    OS_Input vinp = {0};
    vinp.win_w = 640;
    vinp.win_h = 400;
    vinp.mouse_x = 180;
    vinp.mouse_y = 314;
    vinp.btn_pressed[OS_MBTN_LEFT] = 1;
    vinp.btn_down[OS_MBTN_LEFT] = 1;
    UiStyle vst = theme_to_ui_style(app_theme(app));
    ChanUi vui = {
        .app = app, .th = app_theme(app), .now_sec = 10.0,
        .f = { .c = &vc, .inp = &vinp, .style = &vst, .scale = 1.0f, .dt = 0.016f, .allow_input = 1, .cursor = &vcur, .needs_redraw = &vneed },
    };
    chan_inline_video(&vui, rect_make(20, 20, 480, 280), 28, &em->vp, vp.media_url, STR("clip.webm"),
                      "Loading", "Failed", 0, 0, 0, 0);
    CHECK(em->vp.scrub_state == VSCRUB_DRAGGING);
    CHECK(g_mock_vid_last_muted == 1);
    vinp.btn_pressed[OS_MBTN_LEFT] = 0;
    vinp.btn_down[OS_MBTN_LEFT] = 0;
    vui.now_sec = 10.2;
    chan_inline_video(&vui, rect_make(20, 20, 480, 280), 28, &em->vp, vp.media_url, STR("clip.webm"),
                      "Loading", "Failed", 0, 0, 0, 0);
    CHECK(em->vp.scrub_state == VSCRUB_GRACE);
    CHECK(g_mock_vid_last_muted == 0);
    g_mock_vid_dur_sec = 0.0;
    os_mem_free(vfb);

    /* 8. Defensive security regression tests: URL schemes, board codes, API URLs, surrogates, GIF bombs */
    CHECK(str_url_is_http("https://i.4cdn.org/g/123.webm") == 1);
    CHECK(str_url_is_http("http://example.com/path?a=1") == 1);
    CHECK(str_url_is_http("file:///etc/passwd") == 0);
    CHECK(str_url_is_http("javascript:alert(1)") == 0);
    CHECK(str_url_is_http("smb://attacker/share/a.mp4") == 0);
    CHECK(str_url_is_http("--headless") == 0);
    CHECK(str_url_is_http("https://example.com/a\nb") == 0);
    CHECK(str_url_is_http("https://example.com/a b") == 0);
    CHECK(str_url_is_http("https:///emptyhost") == 0);

    CHECK(str_is_board_code(STR("g")) == 1);
    CHECK(str_is_board_code(STR("3")) == 1);
    CHECK(str_is_board_code(STR("../etc")) == 0);
    CHECK(str_is_board_code(STR("g/../../foo")) == 0);
    CHECK(str_is_board_code(STR("")) == 0);

    /* Malicious config.ini board traversal is rejected */
    const char *bad_ini = "[settings]\nboard=../../etc\n[tab.0]\nh0=0|../foo|0|0|\n";
    cstr_copy_cstr(g_mock_config, (isize)sizeof(g_mock_config), bad_ini);
    g_mock_config_len = cstr_len(g_mock_config);
    AppState *sapp = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(sapp);
    CHECK(cstr_eq(sapp->initial_board, "g"));
    CHECK(str_is_board_code(str_from_cstr(tab_cur_entry_c(&sapp->tabs[0])->board)));
    app_shutdown(sapp);
    os_mem_free(sapp);
    g_mock_config_len = 0;

    /* Untrusted non-HTTP media URLs from external JSON APIs are stripped */
    Arena sa = arena_create(KB(16));
    EmbedMeta sm = {0};
    Str bad_fx = STR("{\"tweet\":{\"author\":{\"name\":\"x\"},\"media\":{\"videos\":[{\"url\":\"file:///etc/passwd\"}]}}}");
    boundary_parse_fxtwitter_json(&sa, bad_fx, &sm);
    CHECK(sm.media_url[0] == 0);
    Str bad_yt = STR("{\"title\":\"t\",\"thumbnail_url\":\"file:///etc/passwd\"}");
    mem_zero(&sm, sizeof(sm));
    boundary_parse_youtube_oembed_json(&sa, bad_yt, &sm);
    CHECK(sm.thumb_url[0] == 0);

    /* UTF-16 surrogates in HTML entities are rejected */
    Str sur = html_unescape(&sa, STR("a&#xD800;b"));
    CHECK(sur.len >= 2 && sur.data[0] == 'a' && sur.data[sur.len - 1] == 'b');
    for (isize i = 0; i + 2 < sur.len; ++i) {
        CHECK(!(sur.data[i] == 0xEDu && (sur.data[i + 1] & 0xE0u) == 0xA0u));
    }
    arena_destroy(&sa);

    /* Oversized GIF header (> GIF_MAX_PIXELS) rejected cleanly without OOM */
    u8 bomb_gif[14] = { 'G', 'I', 'F', '8', '9', 'a', 0x00, 0x10, 0x00, 0x10, 0x00, 0x00, 0x00, 0x3B };
    OS_DecodedImage gdec = {0};
    CHECK(base_decode_gif(bomb_gif, (isize)sizeof(bomb_gif), 200, 200, &gdec) == 0);

    /* rect_intersect handles huge coords without signed i32 overflow */
    Rect big_i = rect_intersect(rect_make(0x7FFFFF00, 0, 1000, 10), rect_make(0x7FFFFF10, 0, 50, 10));
    CHECK(big_i.x == 0x7FFFFF10 && big_i.w == 50 && big_i.h == 10);

    /* 9. Metadesk-generated ChanTweaks defaults, clamping, INI serialization & live hot-reload */
    ChanTweaks tw = chan_tweaks_defaults();
    CHECK(f32_abs(tw.catalog_card_w - 158.0f) < 0.01f);
    CHECK(chan_tweaks_apply_kv(&tw, STR("catalog_card_w"), STR("220")) == 1);
    CHECK(f32_abs(tw.catalog_card_w - 220.0f) < 0.01f);
    CHECK(chan_tweaks_apply_kv(&tw, STR("catalog_card_w"), STR("99999")) == 1);
    CHECK(f32_abs(tw.catalog_card_w - 400.0f) < 0.01f); /* clamped to max */
    CHECK(chan_tweaks_apply_kv(&tw, STR("unknown_tweak"), STR("123")) == 0);

    char tw_ini[512];
    StrBuf tw_sb = sb_from_buf(tw_ini, (isize)sizeof(tw_ini));
    chan_tweaks_write_ini(&tw_sb, &tw);
    CHECK(str_contains_nocase(str_make(tw_ini, tw_sb.len), STR("[tweaks]")));
    CHECK(str_contains_nocase(str_make(tw_ini, tw_sb.len), STR("catalog_card_w=400.000")));

    /* Live hot-reload on config.ini mtime bump updates app->tw and bumps layout_gen */
    const char *live_ini = "[settings]\ntheme=yotsuba\n[tweaks]\ncatalog_card_w=210\ntop_bar_h=36\n";
    cstr_copy_cstr(g_mock_config, (isize)sizeof(g_mock_config), live_ini);
    g_mock_config_len = cstr_len(g_mock_config);
    g_mock_config_mtime = 5000;
    u64 prev_lgen = app->tabs[0].layout_gen;
    app->last_cfg_poll_t = 0.0;
    CHECK(app_reload_config_if_changed(app, 20.0) == 1);
    CHECK(app->theme_id == THEME_YOTSUBA);
    CHECK(f32_abs(app->tw.catalog_card_w - 210.0f) < 0.01f);
    CHECK(f32_abs(app->tw.top_bar_h - 36.0f) < 0.01f);
    CHECK(app->tabs[0].layout_gen == prev_lgen + 1);
    CHECK(app_reload_config_if_changed(app, 25.0) == 0); /* unchanged mtime = no reload */
    g_mock_config_len = 0;
    g_mock_config_mtime = 0;

    /* 10. Ctrl+Shift+T reopens closed tabs (LIFO, preserving history, scroll, sort & position) */
    {
        AppState *tapp = (AppState *)os_mem_calloc(1, sizeof(AppState));
        app_init(tapp);
        CHECK(tapp->tab_count == 1 && tapp->closed_tab_count == 0);
        i32 t1 = app_create_tab(tapp, VIEW_CATALOG, "tv", 0, STR_EMPTY, 0, 1, 0);
        tapp->tabs[t1].sort_mode = SORT_REPLIES;
        tab_navigate_thread(tapp, t1, "tv", 999888, STR("Film Thread"), 0);
        tapp->tabs[t1].has_pending_restore_scroll = 0;
        tapp->tabs[t1].fetch_state = TAB_FETCH_IDLE;
        tapp->tabs[t1].scroll.cur_y = 420.0f;
        app_create_tab(tapp, VIEW_CATALOG, "v", 0, STR_EMPTY, 0, 1, 0);
        CHECK(tapp->tab_count == 3);

        app_close_tab(tapp, 1); /* close tv/999888 (index 1) */
        app_close_tab(tapp, 1); /* close v (now index 1) */
        CHECK(tapp->tab_count == 1 && tapp->closed_tab_count == 2);

        u32 *tfb = (u32 *)os_mem_calloc(640u * 400u, sizeof(u32));
        SwCanvas tcv = {0};
        canvas_init(&tcv, tfb, 640, 400);
        OS_Input tinp = {0};
        tinp.win_w = 640;
        tinp.win_h = 400;
        tinp.visible = 1;
        tinp.focused = 1;

        /* Ctrl+Shift+T -> reopens /v/ catalog at index 1 */
        tinp.keys[0] = (OS_KeyEvent){ OS_KEY_T, OS_MOD_CTRL | OS_MOD_SHIFT };
        tinp.key_count = 1;
        app_update_and_render(tapp, &tinp, &tcv, 30.0);
        CHECK(tapp->tab_count == 2 && tapp->active_tab == 1 && tapp->closed_tab_count == 1);
        CHECK(cstr_eq(tab_cur_entry_c(&tapp->tabs[1])->board, "v"));

        /* Ctrl+Shift+T again -> reopens /tv/999888 at index 1 with full history, scroll & sort */
        app_update_and_render(tapp, &tinp, &tcv, 30.5);
        CHECK(tapp->tab_count == 3 && tapp->active_tab == 1 && tapp->closed_tab_count == 0);
        BrowserTab *re = &tapp->tabs[1];
        CHECK(re->history_len == 2 && re->history_idx == 1 && re->sort_mode == SORT_REPLIES);
        CHECK(tab_cur_entry_c(re)->kind == VIEW_THREAD && tab_cur_entry_c(re)->thread_no == 999888);
        CHECK(re->has_pending_restore_scroll && f32_abs(re->pending_restore_scroll - 420.0f) < 0.01f);

        /* Ctrl+Shift+T when empty -> no new tab, status feedback */
        app_update_and_render(tapp, &tinp, &tcv, 31.0);
        CHECK(tapp->tab_count == 3 && str_contains_nocase(str_from_cstr(tapp->status_msg), STR("no closed tabs")));

        /* Plain Ctrl+T still opens a new catalog tab */
        tinp.keys[0] = (OS_KeyEvent){ OS_KEY_T, OS_MOD_CTRL };
        app_update_and_render(tapp, &tinp, &tcv, 31.5);
        CHECK(tapp->tab_count == 4);

        os_mem_free(tfb);
        app_shutdown(tapp);
        os_mem_free(tapp);
    }

    /* 11. Built-in Updater (SHA-256 NIST vectors, SemVer, INI manifest, asset resolution) */
    {
        char hex[UPD_SHA256_HEX_CAP];
        upd_sha256_hex((const u8 *)"", 0u, hex);
        CHECK(cstr_eq(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
        upd_sha256_hex((const u8 *)"abc", 3u, hex);
        CHECK(cstr_eq(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
        CHECK(upd_semver_cmp("0.1.0", "0.1.1") < 0);
        CHECK(upd_semver_cmp("v0.10.0", "0.2.9") > 0);
        CHECK(upd_semver_cmp("1.2.3", "v1.2.3") == 0);

        UpdateManifest m;
        Str mtxt = STR(
            "version = 0.2.0\n"
            "notes = Faster startup\n"
            "linux_url = chandesk-linux-x64\n"
            "linux_sha256 = deadbeef\n"
            "linux_size = 240000\n"
            "win_url = chandesk-win64.exe\n"
            "win_sha256 = cafebabe\n"
            "win_size = 230000\n");
        CHECK(upd_manifest_parse(mtxt, &m) == 1);
        CHECK(cstr_eq(m.version, "0.2.0") && m.linux_size == 240000 && m.win_size == 230000);
        char res[UPD_URL_CAP];
        upd_resolve_asset_ref("https://example.com/dist/chandesk-manifest.ini", m.linux_url, res, (isize)sizeof(res));
        CHECK(cstr_eq(res, "https://example.com/dist/chandesk-linux-x64"));
        upd_resolve_asset_ref("/media/sf_share/dist/chandesk-manifest.ini", m.win_url, res, (isize)sizeof(res));
        CHECK(cstr_eq(res, "/media/sf_share/dist/chandesk-win64.exe"));
    }

    /* 12. First-launch DPI auto-zoom, hidden threads persistence, tab reorder, unread & dead tabs */
    {
        g_mock_config_len = 0;
        g_mock_dpi_scale = 1.5f;
        AppState *uapp = (AppState *)os_mem_calloc(1, sizeof(AppState));
        app_init(uapp);
        CHECK(f32_abs(uapp->zoom - 1.5f) < 0.01f);

        /* Hidden threads + config round-trip */
        app_hide_thread(uapp, "g", 123456);
        app_hide_thread(uapp, "tv", 777888);
        CHECK(app_is_thread_hidden(uapp, "g", 123456) == 1);
        CHECK(app_count_hidden_on_board(uapp, "g") == 1);
        app_save_config(uapp);
        app_shutdown(uapp);
        os_mem_free(uapp);

        g_mock_dpi_scale = 1.0f;
        uapp = (AppState *)os_mem_calloc(1, sizeof(AppState));
        app_init(uapp);
        CHECK(f32_abs(uapp->zoom - 1.5f) < 0.01f); /* saved zoom overrides DPI */
        CHECK(app_is_thread_hidden(uapp, "g", 123456) == 1 && app_is_thread_hidden(uapp, "tv", 777888) == 1);
        app_unhide_all_threads(uapp, "g");
        CHECK(app_is_thread_hidden(uapp, "g", 123456) == 0 && app_is_thread_hidden(uapp, "tv", 777888) == 1);

        /* Drag-to-reorder tabs */
        app_create_tab(uapp, VIEW_CATALOG, "tv", 0, STR_EMPTY, 0, 1, 0);
        app_create_tab(uapp, VIEW_CATALOG, "v", 0, STR_EMPTY, 0, 1, 0);
        CHECK(uapp->tab_count == 3 && uapp->active_tab == 2);
        app_reorder_tab(uapp, 2, 0);
        CHECK(uapp->active_tab == 0 && cstr_eq(tab_cur_entry_c(&uapp->tabs[0])->board, "v"));
        app_reorder_tab(uapp, 0, 1);
        CHECK(uapp->active_tab == 1 && cstr_eq(tab_cur_entry_c(&uapp->tabs[1])->board, "v"));

        /* Automatic thread refresh, unread tracking via viewport, and dead (404) stops refresh */
        app_switch_tab(uapp, 0);
        tab_navigate_thread(uapp, 1, "tv", 555000, STR("BG Thread"), 0);
        mock_deliver_thread(uapp, 1, "tv", 555000, 2, HTTP_OK, 10.0);
        CHECK(uapp->tabs[1].has_thread && tab_unread_count(&uapp->tabs[1]) == 0);
        CHECK(tab_can_auto_refresh(&uapp->tabs[1]) && uapp->tabs[1].next_auto_refresh_t > 10.0);

        /* Second refresh adds 3 new posts while tab 1 is in background -> unread == 3 */
        tab_fetch_current(uapp, 1, 0);
        mock_deliver_thread(uapp, 1, "tv", 555000, 5, HTTP_OK, 15.0);
        CHECK(tab_unread_count(&uapp->tabs[1]) == 3 && uapp->tabs[1].is_dead == 0);

        /* Switching to tab 1 keeps unread until posts are actually rendered in viewport */
        app_switch_tab(uapp, 1);
        CHECK(tab_unread_count(&uapp->tabs[1]) == 3);
        u32 *ufb = (u32 *)os_mem_alloc((usize)800 * (usize)600 * 4);
        SwCanvas ucv;
        OS_Input uinp;
        mem_zero(&uinp, sizeof(uinp));
        canvas_init(&ucv, ufb, 800, 600);
        app_update_and_render(uapp, &uinp, &ucv, 16.0);
        CHECK(tab_unread_count(&uapp->tabs[1]) == 0 && app_find_thread_read_mark(uapp, "tv", 555000) == 555004);
        os_mem_free(ufb);

        /* 404 marks tab dead and stops auto-refresh */
        tab_fetch_current(uapp, 1, 0);
        mock_deliver_thread(uapp, 1, "tv", 555000, 0, HTTP_NOT_FOUND, 20.0);
        CHECK(uapp->tabs[1].is_dead == 1 && !tab_can_auto_refresh(&uapp->tabs[1]));
        app_shutdown(uapp);

        /* Reload saved config: reopening tv/555000 with 2 new posts jumps to first unread (555005) */
        mem_zero(uapp, sizeof(*uapp));
        app_init(uapp);
        CHECK(app_find_thread_read_mark(uapp, "tv", 555000) == 555004);
        tab_navigate_thread(uapp, 0, "tv", 555000, STR("Reopen"), 0);
        mock_deliver_thread(uapp, 0, "tv", 555000, 7, HTTP_OK, 25.0);
        CHECK(tab_unread_count(&uapp->tabs[0]) == 2 && uapp->tabs[0].thread.unread_from_idx == 5 && uapp->tabs[0].pending_scroll_post == 555005);
        app_shutdown(uapp);
        os_mem_free(uapp);
        g_mock_config_len = 0;
        g_mock_dpi_scale = 1.0f;
    }

    /* 13. TextBox word editing (Ctrl+Left/Right/Backspace/Delete/A/Shift+Sel) & strict focus hygiene */
    {
        Arena ta = arena_create(KB(16));
        TextBox tb = {0};
        textbox_set(&tb, STR("/home/munashe/Projects/Chan"));
        OS_Input ki = {0};
        b32 sub = 0;

        /* Ctrl+Backspace deletes "Chan" */
        ki.keys[0] = (OS_KeyEvent){ OS_KEY_BACKSPACE, OS_MOD_CTRL };
        ki.key_count = 1;
        CHECK(textbox_handle_input(&tb, &ki, &ta, &sub) == 1);
        CHECK(str_eq(textbox_str(&tb), STR("/home/munashe/Projects/")));

        /* Ctrl+Left skips "/" + "Projects" -> cursor before "Projects" */
        ki.keys[0] = (OS_KeyEvent){ OS_KEY_LEFT, OS_MOD_CTRL };
        textbox_handle_input(&tb, &ki, &ta, &sub);
        CHECK(tb.cursor == 14);

        /* Ctrl+Delete deletes "Projects" */
        ki.keys[0] = (OS_KeyEvent){ OS_KEY_DELETE, OS_MOD_CTRL };
        CHECK(textbox_handle_input(&tb, &ki, &ta, &sub) == 1);
        CHECK(str_eq(textbox_str(&tb), STR("/home/munashe//")));

        /* Ctrl+Right jumps to end */
        ki.keys[0] = (OS_KeyEvent){ OS_KEY_HOME, 0 };
        textbox_handle_input(&tb, &ki, &ta, &sub);
        CHECK(tb.cursor == 0);
        ki.keys[0] = (OS_KeyEvent){ OS_KEY_RIGHT, OS_MOD_CTRL };
        textbox_handle_input(&tb, &ki, &ta, &sub);
        CHECK(tb.cursor == 5); /* after "/home" */

        /* Ctrl+Shift+Right selects "/munashe" and typing replaces selection */
        ki.keys[0] = (OS_KeyEvent){ OS_KEY_RIGHT, OS_MOD_CTRL | OS_MOD_SHIFT };
        textbox_handle_input(&tb, &ki, &ta, &sub);
        CHECK(tb.has_sel == 1);
        ki.keys[0] = (OS_KeyEvent){ OS_KEY_C, OS_MOD_CTRL };
        textbox_handle_input(&tb, &ki, &ta, &sub);
        CHECK(cstr_eq(g_last_clip_text, "/munashe"));
        ki.key_count = 0;
        ki.text_utf8[0] = '/';
        ki.text_utf8[1] = 'u';
        ki.text_len = 2;
        CHECK(textbox_handle_input(&tb, &ki, &ta, &sub) == 1);
        CHECK(str_eq(textbox_str(&tb), STR("/home/u//")));

        /* Ctrl+A + Backspace clears entire box */
        ki.text_len = 0;
        ki.keys[0] = (OS_KeyEvent){ OS_KEY_A, OS_MOD_CTRL };
        ki.keys[1] = (OS_KeyEvent){ OS_KEY_BACKSPACE, 0 };
        ki.key_count = 2;
        CHECK(textbox_handle_input(&tb, &ki, &ta, &sub) == 1);
        CHECK(tb.len == 0 && tb.cursor == 0);
        arena_destroy(&ta);

        /* Focus hygiene: closing POP_UPDATER clears FOCUS_UPDATER_URL so typing never leaks */
        AppState *fapp = (AppState *)os_mem_calloc(1, sizeof(AppState));
        app_init(fapp);
        u32 *ffb = (u32 *)os_mem_calloc(640u * 400u, sizeof(u32));
        SwCanvas fcv = {0};
        canvas_init(&fcv, ffb, 640, 400);
        OS_Input finp = {0};
        finp.win_w = 640;
        finp.win_h = 400;
        finp.visible = 1;
        finp.focused = 1;

        fapp->popover = POP_UPDATER;
        fapp->focus = FOCUS_UPDATER_URL;
        app_close_popover(fapp, app_cur_tab(fapp), 0);
        CHECK(fapp->focus == FOCUS_NONE);

        /* Default update URL points to GitHub Releases manifest */
        CHECK(str_eq(str_from_cstr(fapp->update_url), STR(CHAN_DEFAULT_UPDATE_URL)));
        CHECK(str_eq(textbox_str(&fapp->updater_url_box), STR(CHAN_DEFAULT_UPDATE_URL)));
        isize orig_upd_len = fapp->updater_url_box.len;

        /* Even if stale focus were present while popover closed, input must not reach hidden box */
        fapp->popover = POP_NONE;
        fapp->focus = FOCUS_UPDATER_URL;
        finp.text_utf8[0] = 'x';
        finp.text_len = 1;
        app_update_and_render(fapp, &finp, &fcv, 40.0);
        CHECK(fapp->focus == FOCUS_NONE && fapp->updater_url_box.len == orig_upd_len);

        /* Clicking anywhere outside a focused textbox clears focus */
        fapp->focus = FOCUS_FILTER;
        finp.text_len = 0;
        finp.mouse_x = 10;
        finp.mouse_y = 10;
        finp.btn_pressed[OS_MBTN_LEFT] = 1;
        finp.btn_down[OS_MBTN_LEFT] = 1;
        app_update_and_render(fapp, &finp, &fcv, 40.5);
        CHECK(fapp->focus == FOCUS_NONE);

        os_mem_free(ffb);
        app_shutdown(fapp);
        os_mem_free(fapp);
        g_mock_config_len = 0;
    }

    app_shutdown(app);
    os_mem_free(app);

    g_mock_boards_count = 0;
    g_mock_boards_age_sec = 0;
}

static void test_explicit_state_machines(void) {
    g_mock_config_len = 0;
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    u32 *fb = (u32 *)os_mem_calloc(640u * 400u, sizeof(u32));
    SwCanvas cv = {0};
    canvas_init(&cv, fb, 640, 400);
    OS_Input inp = {0};
    inp.win_w = 640;
    inp.win_h = 400;
    inp.visible = 1;
    inp.focused = 1;
    inp.mouse_in_window = 1;

    /* 1. ConfigSaveState transitions: CLEAN -> DEBOUNCED -> IMMEDIATE -> CLEAN */
    app->config_save_state = CFG_SAVE_CLEAN;
    app->config_save_at = 0.0;
    app_mark_session_dirty(app, 0.5);
    CHECK(app->config_save_state == CFG_SAVE_DEBOUNCED && app->config_save_at > 0.0);
    app_mark_session_dirty(app, 0.0);
    CHECK(app->config_save_state == CFG_SAVE_IMMEDIATE && app->config_save_at == 0.0);
    app_update_and_render(app, &inp, &cv, 10.0);
    CHECK(app->config_save_state == CFG_SAVE_CLEAN);

    /* 2. TextSelState global mouse-up fallback when post is not drawn */
    app->selection.state = SEL_DRAGGING;
    app->selection.start_idx = 2;
    app->selection.end_idx = 8;
    inp.btn_down[OS_MBTN_LEFT] = 0;
    app_update_and_render(app, &inp, &cv, 10.1);
    CHECK(app->selection.state == SEL_ACTIVE);
    app->selection.state = SEL_DRAGGING;
    app->selection.end_idx = 2;
    app_update_and_render(app, &inp, &cv, 10.2);
    CHECK(app->selection.state == SEL_IDLE);

    /* 3. TabDragState resets cleanly when tab_count == 1 */
    app->tab_drag_state = TAB_DRAG_ACTIVE;
    app->dragging_tab_idx = 0;
    app->drag_tab_target_idx = 0;
    app_update_and_render(app, &inp, &cv, 10.3);
    CHECK(app->tab_drag_state == TAB_DRAG_IDLE && app->dragging_tab_idx == IDX_NONE);

    /* 4. HoverPrefetchState clears on focus loss */
    app_note_hover_prefetch(app, "g", 12345, 10.3);
    CHECK(app->hover_pref_state == HOVER_PREF_ARMED);
    inp.focused = 0;
    app_update_and_render(app, &inp, &cv, 10.4);
    CHECK(app->hover_pref_state == HOVER_PREF_IDLE);

    /* 5. hover_media_take_video transfers ownership and zeroes source */
    app->hover_media.active = 1;
    app->hover_media.is_video = 1;
    app->hover_media.media_hash = 0x1234u;
    app->hover_media.video.id = 77u;
    OS_VideoHandle taken = hover_media_take_video(app, 0x1234u);
    CHECK(taken.id == 77u && app->hover_media.video.id == 0);
    app->hover_media.active = 0;

    os_mem_free(fb);
    app_shutdown(app);
    os_mem_free(app);
    g_mock_config_len = 0;
}
