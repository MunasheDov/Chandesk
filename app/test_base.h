#pragma once

/*
 * Base Layer, Generated Container & OS_Loop Pacing Unit Tests (included by app/test_core.c).
 */

static void test_arena_and_str(void) {
    Arena a = arena_create(KB(64));
    Str s = str_clone(&a, STR("hello world"));
    CHECK(str_eq(s, STR("hello world")));
    Cut c = str_cut(s, ' ');
    CHECK(c.ok && str_eq(c.head, STR("hello")) && str_eq(c.tail, STR("world")));
    CHECK(str_contains_nocase(STR("Hello World"), STR("WORLD")));
    CHECK(!str_contains_nocase(STR("Hello"), STR("xyz")));
    i64 num = 0;
    CHECK(str_parse_i64(STR("  110721640 "), &num) && num == 110721640);
    CHECK(!str_parse_i64(STR("12abc"), &num));
    arena_destroy(&a);
}

static void test_scratch_arena_pair(void) {
    /* Verify alternating TLS scratch arena pair avoids coloring/aliasing */
    ArenaTemp s1 = scratch_begin(0, 0);
    CHECK(s1.arena != 0);
    u8 *buf1 = arena_push(s1.arena, u8, 256);
    CHECK(buf1 != 0);
    for (i32 i = 0; i < 256; ++i) buf1[i] = (u8)(i ^ 0x5A);

    /* Passing s1.arena as a conflict MUST pick the other arena in the pair */
    ArenaTemp s2 = scratch_begin(&s1.arena, 1);
    CHECK(s2.arena != 0 && s2.arena != s1.arena);
    u8 *buf2 = arena_push(s2.arena, u8, 1024);
    CHECK(buf2 != 0);
    mem_set(buf2, 0xCC, 1024);

    /* Nested non-conflicting scratch on s2's arena rewinds cleanly */
    isize s2_before_s3 = arena_used(s2.arena);
    ArenaTemp s3 = scratch_begin(&s1.arena, 1);
    CHECK(s3.arena == s2.arena);
    u8 *buf3 = arena_push(s3.arena, u8, 512);
    CHECK(buf3 != 0);
    mem_set(buf3, 0x33, 512);
    scratch_end(s3);
    CHECK(arena_used(s2.arena) == s2_before_s3);

    scratch_end(s2);
    CHECK(arena_used(s2.arena) == 0);

    /* s1's data must remain completely intact after s2 allocated & rewound */
    b32 intact = 1;
    for (i32 i = 0; i < 256; ++i) {
        if (buf1[i] != (u8)(i ^ 0x5A)) intact = 0;
    }
    CHECK(intact);

    /* Passing s2.arena as conflict picks s1.arena */
    ArenaTemp s4 = scratch_begin(&s2.arena, 1);
    CHECK(s4.arena == s1.arena);
    scratch_end(s4);

    scratch_end(s1);
    CHECK(arena_used(s1.arena) == 0);
}

static void test_generated_containers(void) {
    Arena a = arena_create(KB(256));

    PostSlice ps = {0};
    for (i32 i = 0; i < 20; ++i) {
        Post *slot = post_slice_push(&a, &ps);
        slot->no = 1000 + i;
        slot->replies = i * 3;
    }
    CHECK(ps.len == 20 && ps.cap >= 32);
    CHECK(post_slice_at(ps, 0)->no == 1000 && post_slice_at(ps, 19)->no == 1019);
    arena_push(&a, u64, 4);
    for (i32 i = 20; i < 40; ++i) {
        Post p = {0};
        p.no = 1000 + i;
        post_slice_append(&a, &ps, p);
    }
    CHECK(ps.len == 40 && ps.cap >= 64);
    CHECK(post_slice_at(ps, 0)->no == 1000 && post_slice_at(ps, 39)->no == 1039);
    PostSlice pv = post_slice_view(ps.data + 5, 10);
    CHECK(pv.len == 10 && post_slice_at(pv, 0)->no == 1005 && post_slice_at(pv, 9)->no == 1014);

    StrSlice ss = {0};
    for (i32 i = 0; i < 24; ++i) {
        Str s = str_fmt(&a, "item_%d", i);
        str_slice_arr_append(&a, &ss, s);
    }
    CHECK(ss.len == 24 && ss.cap >= 32);
    CHECK(str_eq(*str_slice_arr_at(ss, 0), STR("item_0")));
    CHECK(str_eq(*str_slice_arr_at(ss, 23), STR("item_23")));
    StrSlice sv = str_slice_arr_view(ss.data + 10, 5);
    CHECK(sv.len == 5 && str_eq(*str_slice_arr_at(sv, 4), STR("item_14")));

    CommentTokenSlice ts = {0};
    for (i32 i = 0; i < 18; ++i) {
        CommentToken tok = {0};
        tok.kind = (i % 2 == 0) ? TOK_TEXT : TOK_QUOTELINK;
        tok.target_no = 500 + i;
        tok.text = str_fmt(&a, "tok%d", i);
        ctok_slice_append(&a, &ts, tok);
    }
    CHECK(ts.len == 18 && ts.cap >= 32);
    CHECK(ctok_slice_at(ts, 1)->kind == TOK_QUOTELINK && ctok_slice_at(ts, 1)->target_no == 501);
    CHECK(str_eq(ctok_slice_at(ts, 17)->text, STR("tok17")));

    PostIdxMap map = {0};
    post_idx_map_init(&a, &map, 64);
    CHECK(map.cap >= 128 && map.len == 0);
    for (i32 i = 0; i < 64; ++i) {
        CHECK(post_idx_map_put(&map, 100000 + (i64)i * 7, i));
    }
    CHECK(map.len == 64);
    for (i32 i = 0; i < 64; ++i) {
        i32 *got = post_idx_map_get(&map, 100000 + (i64)i * 7);
        CHECK(got != 0 && *got == i);
    }
    CHECK(post_idx_map_put(&map, 100000, 999));
    CHECK(map.len == 64);
    i32 *upd = post_idx_map_get(&map, 100000);
    CHECK(upd != 0 && *upd == 999);
    CHECK(post_idx_map_get(&map, 999999999) == 0);

    arena_destroy(&a);
}

static void test_os_loop_pacing(void) {
    /* 1. Default OS_LoopConfig{0}: reactive, visibility-based, display VSync, 0-wakeup idle */
    OS_LoopConfig cfg = {0};
    OS_Loop lp = {0};
    OS_Input inp = {0};
    inp.visible = 1;
    inp.focused = 1;
    inp.refresh_hz = 144.0f;
    g_mock_refresh_hz = 144.0f;
    g_mock_has_hw_vsync = 0;
    g_mock_now_sec = 10.0;
    g_mock_wait_calls = 0;
    g_mock_last_wait_ms = -999;

    f64 now = 0.0;
    CHECK(os_loop_step(&lp, &cfg, &inp, 0, 0.0, &now) == OS_STEP_RENDER);
    CHECK(g_mock_wait_calls == 0);

    /* Idle with no timers -> blocks infinitely (-1) and returns OS_STEP_NONE */
    g_mock_now_sec += 1.0;
    CHECK(os_loop_step(&lp, &cfg, &inp, 0, 0.0, &now) == OS_STEP_NONE);
    CHECK(g_mock_wait_calls == 1 && g_mock_last_wait_ms == -1);

    /* Idle with a timer deadline 2.5s away -> sleeps exact ~2500 ms */
    CHECK(os_loop_step(&lp, &cfg, &inp, 0, g_mock_now_sec + 2.5, &now) == OS_STEP_NONE);
    CHECK(g_mock_last_wait_ms >= 2499 && g_mock_last_wait_ms <= 2501);

    /* Animating while visible (even if unfocused!) paces at 144Hz (~7ms) */
    lp.animating = 1;
    inp.focused = 0;
    g_mock_now_sec = lp.last_present_t + 0.001;
    g_mock_wait_calls = 0;
    OS_StepAction a_early = os_loop_step(&lp, &cfg, &inp, 0, 0.0, &now);
    CHECK(g_mock_wait_calls == 1 && g_mock_last_wait_ms >= 5 && g_mock_last_wait_ms <= 7);
    CHECK(a_early == OS_STEP_NONE);
    g_mock_now_sec = lp.last_present_t + (1.0 / 144.0);
    CHECK(os_loop_step(&lp, &cfg, &inp, 0, 0.0, &now) == OS_STEP_RENDER);

    /* Minimized / occluded -> pauses completely (infinite -1 wait, OS_STEP_NONE even while animating) */
    inp.visible = 0;
    inp.minimized = 1;
    g_mock_last_wait_ms = -999;
    CHECK(os_loop_step(&lp, &cfg, &inp, 0, 0.0, &now) == OS_STEP_NONE);
    CHECK(g_mock_last_wait_ms == -1);

    /* Hidden + timer due -> OS_STEP_TIMER_ONLY (flush config without rasterizing) */
    CHECK(os_loop_step(&lp, &cfg, &inp, 0, g_mock_now_sec - 0.1, &now) == OS_STEP_TIMER_ONLY);

    /* Strict unfocused policy pauses unfocused-but-visible animations */
    inp.visible = 1;
    inp.minimized = 0;
    inp.focused = 0;
    OS_LoopConfig strict_cfg = { .bg_policy = OS_BG_PAUSE_UNFOCUSED };
    g_mock_now_sec = lp.last_present_t + 0.5;
    os_loop_snap(&lp, &inp);
    lp.dirty = 0;
    CHECK(os_loop_step(&lp, &strict_cfg, &inp, 0, 0.0, &now) == OS_STEP_NONE);

    /* Game mode: OS_LOOP_CONTINUOUS + hardware VSync (DwmFlush) */
    OS_LoopConfig game_cfg = { .mode = OS_LOOP_CONTINUOUS };
    inp.focused = 1;
    lp.animating = 0;
    g_mock_has_hw_vsync = 1;
    g_mock_vsync_calls = 0;
    CHECK(os_loop_step(&lp, &game_cfg, &inp, 0, 0.0, &now) == OS_STEP_RENDER);
    CHECK(g_mock_vsync_calls == 1);

    /* Uncapped game / benchmark mode: renders even when hidden + zero VSync waits */
    OS_LoopConfig bench_cfg = { .mode = OS_LOOP_UNCAPPED, .bg_policy = OS_BG_ALWAYS_RUN, .no_vsync = 1 };
    inp.visible = 0;
    g_mock_vsync_calls = 0;
    g_mock_wait_calls = 0;
    CHECK(os_loop_step(&lp, &bench_cfg, &inp, 0, 0.0, &now) == OS_STEP_RENDER);
    CHECK(g_mock_vsync_calls == 0 && g_mock_wait_calls == 0);

    g_mock_now_sec = 0.0;
    g_mock_has_hw_vsync = 0;
}

static void test_draw_simd_accuracy(void) {
    /* 1. Verify zero-div SWAR blend_xrgb matches exact (s*a + d*(255-a) + 127)/255 across all alpha 0..255 */
    static const u32 samples[] = { 0, 1, 37, 127, 128, 200, 254, 255 };
    b32 all_exact = 1;
    for (i32 a = 0; a <= 255; ++a) {
        u32 sa = (u32)a;
        u32 inv = 255u - sa;
        for (isize si = 0; si < countof(samples); ++si) {
            for (isize di = 0; di < countof(samples); ++di) {
                u32 sr = samples[si];
                u32 sg = samples[(si + 3) % countof(samples)];
                u32 sb = samples[(si + 5) % countof(samples)];
                u32 dr = samples[di];
                u32 dg = samples[(di + 2) % countof(samples)];
                u32 db = samples[(di + 4) % countof(samples)];
                u32 dst = 0xFF000000u | (dr << 16) | (dg << 8) | db;
                u32 got = blend_xrgb(dst, sr, sg, sb, sa);
                u32 er = (sr * sa + dr * inv + 127u) / 255u;
                u32 eg = (sg * sa + dg * inv + 127u) / 255u;
                u32 eb = (sb * sa + db * inv + 127u) / 255u;
                u32 exp = 0xFF000000u | (er << 16) | (eg << 8) | eb;
                if (got != exp) all_exact = 0;
            }
        }
    }
    CHECK(all_exact);

    /* 2. Verify SSE2 canvas_clear, opaque & alpha draw_rect_fill, and 1:1 + 2-px bilinear draw_image_scaled */
    enum { TW = 37, TH = 23 };
    u32 fb[TW * TH];
    SwCanvas c = {0};
    canvas_init(&c, fb, TW, TH);
    Color bg = rgb_hex(0x1D1F21);
    canvas_clear(&c, bg);
    u32 bg_px = color_pack_xrgb(bg);
    b32 clr_ok = 1;
    for (i32 i = 0; i < TW * TH; ++i) {
        if (fb[i] != bg_px) clr_ok = 0;
    }
    CHECK(clr_ok);

    draw_rect_fill(&c, rect_make(3, 4, 19, 7), rgba(200, 100, 50, 128));
    u32 expected_alpha = blend_xrgb(bg_px, 200, 100, 50, 128);
    CHECK(fb[4 * TW + 3] == expected_alpha && fb[10 * TW + 21] == expected_alpha);
    CHECK(fb[4 * TW + 2] == bg_px && fb[11 * TW + 3] == bg_px);

    /* 1:1 opaque image blit (width=11 exercises SSE2 4-px loop + scalar tail) */
    u32 img11[11 * 5];
    for (i32 i = 0; i < 11 * 5; ++i) img11[i] = 0xFF000000u | ((u32)(i * 3) << 8) | (u32)(i & 0xFF);
    draw_image_scaled(&c, img11, 11, 5, rect_make(2, 12, 11, 5));
    CHECK(fb[12 * TW + 2] == img11[0] && fb[16 * TW + 12] == img11[4 * 11 + 10]);

    /* Bilinear scaled image blit (odd dst width=15 exercises 2-px SSE2 loop + 1-px tail) */
    u32 img4[4 * 4];
    for (i32 i = 0; i < 16; ++i) img4[i] = 0xFF4080C0u;
    draw_image_scaled(&c, img4, 4, 4, rect_make(16, 12, 15, 9));
    CHECK(fb[12 * TW + 16] == 0xFF4080C0u && fb[20 * TW + 30] == 0xFF4080C0u);

    /* Semi-transparent bilinear image blit preserves alpha blending without overflow */
    u32 img_a[4 * 4];
    for (i32 i = 0; i < 16; ++i) img_a[i] = 0x80FF0000u;
    canvas_clear(&c, rgb_hex(0x000000));
    draw_image_scaled(&c, img_a, 4, 4, rect_make(1, 1, 9, 5));
    u32 r_ch = (fb[2 * TW + 3] >> 16) & 0xFFu;
    CHECK(r_ch >= 126u && r_ch <= 130u);

    /* Uncached blit for live video buffers ignores ImgScaleCache even on same pointer + static edges */
    ImgScaleCache scache = {0};
    u32 *vbuf = (u32 *)os_mem_calloc(64u * 64u, sizeof(u32));
    u32 *vfb = (u32 *)os_mem_calloc(40u * 40u, sizeof(u32));
    for (i32 i = 0; i < 64 * 64; ++i) vbuf[i] = 0xFF102030u;
    SwCanvas vc = {0};
    canvas_init(&vc, vfb, 40, 40);
    vc.img_cache = &scache;
    draw_image_scaled_uncached(&vc, vbuf, 64, 64, rect_make(0, 0, 40, 40));
    CHECK(vfb[20 * 40 + 20] == 0xFF102030u && scache.used_bytes == 0);
    for (i32 y = 16; y < 48; ++y) for (i32 x = 16; x < 48; ++x) vbuf[y * 64 + x] = 0xFFAA4422u;
    draw_image_scaled_uncached(&vc, vbuf, 64, 64, rect_make(0, 0, 40, 40));
    CHECK(vfb[20 * 40 + 20] == 0xFFAA4422u && scache.used_bytes == 0);
    img_scale_cache_shutdown(&scache);
    os_mem_free(vbuf);
    os_mem_free(vfb);
}

static void test_address_bar_and_link_copying(void) {
    /* 1. Browser 4chan URL parsing (full, slug+anchor, scheme-less, catalog, API, crosslink) */
    Str b = STR_EMPTY;
    i64 t = 0, p = 0;
    CHECK(parse_4chan_ref(STR("https://boards.4chan.org/g/thread/110721640/some-slug#p110721999"), 1, &b, &t, &p));
    CHECK(str_eq(b, STR("g")) && t == 110721640 && p == 110721999);
    CHECK(parse_4chan_ref(STR("boards.4channel.org/v/thread/555123#p555999"), 1, &b, &t, &p));
    CHECK(str_eq(b, STR("v")) && t == 555123 && p == 555999);
    CHECK(parse_4chan_ref(STR("https://boards.4chan.org/tv/catalog"), 0, &b, &t, &p));
    CHECK(str_eq(b, STR("tv")) && t == 0 && p == 0);
    CHECK(parse_4chan_ref(STR("https://a.4cdn.org/g/thread/424242.json"), 1, &b, &t, &p));
    CHECK(str_eq(b, STR("g")) && t == 424242 && p == 424242);
    CHECK(parse_4chan_ref(STR(">>>/vg/998877"), 1, &b, &t, &p));
    CHECK(str_eq(b, STR("vg")) && t == 998877 && p == 998877);
    CHECK(!parse_4chan_ref(STR("https://example.com/g/thread/12345"), 1, &b, &t, &p));

    /* 2. Address bar sync, click-to-select-all, paste-with-newline, Copy button & Paste & Go */
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    CHECK(str_eq(textbox_str(&app->jump_box), STR("https://boards.4chan.org/g/catalog")));

    i32 W = 1280, H = 720;
    u32 *fb = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    SwCanvas canvas = {0};
    OS_Input inp = {0};
    inp.win_w = W;
    inp.win_h = H;
    inp.focused = 1;
    inp.mouse_in_window = 1;

    /* First click on address bar focuses & selects all */
    i32 nav_y = (i32)app->tw.tab_bar_h + 16;
    inp.mouse_x = 150;
    inp.mouse_y = nav_y;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.0);
    CHECK(app->focus == FOCUS_JUMP && app->jump_box.has_sel);

    /* Paste browser URL with trailing CRLF and press Return -> navigates & syncs canonical URL */
    cstr_copy_cstr(g_last_clip_text, (isize)sizeof(g_last_clip_text),
                   "https://boards.4chan.org/v/thread/888111/slug-here#p888222\r\n");
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_V, OS_MOD_CTRL };
    inp.keys[1] = (OS_KeyEvent){ OS_KEY_RETURN, 0 };
    inp.key_count = 2;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.05);
    inp.key_count = 0;
    CHECK(app->focus == FOCUS_NONE);
    CHECK(str_eq(str_from_cstr(tab_cur_entry_c(app_cur_tab(app))->board), STR("v")));
    CHECK(tab_cur_entry_c(app_cur_tab(app))->thread_no == 888111);
    CHECK(app_cur_tab(app)->pending_scroll_post == 888222);
    CHECK(str_eq(textbox_str(&app->jump_box), STR("https://boards.4chan.org/v/thread/888111")));

    /* Verify padded Back/Forward/Refresh icon buttons render, have no tooltips, and clicking Refresh triggers fetch */
    {
        u32 bg_px = color_pack_xrgb(app_theme(app)->reply_bg);
        i32 btn_y0 = (i32)app->tw.tab_bar_h + 4;
        i32 ref_x0 = 6 + 26 + 3 + 26 + 3;
        i32 drawn_px = 0;
        for (i32 py = btn_y0; py < btn_y0 + 18; ++py) {
            for (i32 px = ref_x0 + 2; px < ref_x0 + 24; ++px) {
                if (fb[py * W + px] != bg_px) drawn_px++;
            }
        }
        CHECK(drawn_px > 10);
        app_cur_tab(app)->fetch_state = TAB_FETCH_IDLE;
        inp.mouse_x = ref_x0 + 13;
        inp.mouse_y = nav_y;
        inp.btn_down[OS_MBTN_LEFT] = 1;
        inp.btn_pressed[OS_MBTN_LEFT] = 1;
        canvas_init(&canvas, fb, W, H);
        app_update_and_render(app, &inp, &canvas, 1.12);
        CHECK(app_cur_tab(app)->fetch_state == TAB_FETCH_LOADING);
        CHECK(!app->hover_tooltip.active);
        /* Hovering Back button shows no tooltip */
        inp.btn_down[OS_MBTN_LEFT] = 0;
        inp.btn_pressed[OS_MBTN_LEFT] = 0;
        inp.mouse_x = 6 + 13;
        inp.mouse_y = nav_y;
        canvas_init(&canvas, fb, W, H);
        app_update_and_render(app, &inp, &canvas, 1.13);
        CHECK(!app->hover_tooltip.active);
    }

    /* Right-click address bar -> Paste & Go (item 2) */
    cstr_copy_cstr(g_last_clip_text, (isize)sizeof(g_last_clip_text), "boards.4chan.org/tv/thread/777");
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.mouse_x = 150;
    inp.mouse_y = nav_y;
    inp.btn_down[OS_MBTN_RIGHT] = 1;
    inp.btn_pressed[OS_MBTN_RIGHT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.15);
    CHECK(app->popover == POP_CONTEXT && app->ctx_menu.kind == CTX_KIND_ADDR);

    inp.btn_down[OS_MBTN_RIGHT] = 0;
    inp.btn_pressed[OS_MBTN_RIGHT] = 0;
    inp.mouse_x = app->ctx_menu.x + 30;
    inp.mouse_y = app->ctx_menu.y + 4 + 2 * 26 + 10;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.2);
    CHECK(app->popover == POP_NONE);
    CHECK(str_eq(str_from_cstr(tab_cur_entry_c(app_cur_tab(app))->board), STR("tv")));
    CHECK(tab_cur_entry_c(app_cur_tab(app))->thread_no == 777);
    CHECK(str_eq(textbox_str(&app->jump_box), STR("https://boards.4chan.org/tv/thread/777")));

    /* 3. Right-click post link & comment link helper opens CTX_KIND_LINK with exact URL */
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_RIGHT] = 1;
    app_cur_tab(app)->has_thread = 1;
    cstr_copy_cstr(app_cur_tab(app)->thread.board, (isize)sizeof(app_cur_tab(app)->thread.board), "tv");
    app_cur_tab(app)->thread.op_no = 777;
    CHECK(chan_post_link_ctx_if_rclick(app, app_cur_tab(app), &inp, 779, 1, 0, 0));
    CHECK(app->popover == POP_CONTEXT && app->ctx_menu.kind == CTX_KIND_LINK);
    CHECK(str_eq(str_from_cstr(app->ctx_menu.link_url), STR("https://boards.4chan.org/tv/thread/777#p779")));

    CommentToken url_tok = { .kind = TOK_URL, .url = STR("https://example.org/foo") };
    CHECK(chan_tok_link_ctx_if_rclick(app, &inp, &url_tok, 0, 0));
    CHECK(str_eq(str_from_cstr(app->ctx_menu.link_url), STR("https://example.org/foo")));
    CHECK(!app->ctx_menu.can_open_new_tab);

    /* 4. In-thread Ctrl+F behaves like conventional websearch: no post filtering, per-occurrence
     *    matching, highlights matched strings, excludes "Anonymous" names, and connects flush to top chrome */
    app->popover = POP_NONE;
    app->scroll_smooth = 0;
    inp.btn_pressed[OS_MBTN_RIGHT] = 0;
    BrowserTab *ftab = app_cur_tab(app);
    Arena *ta = &ftab->thread.arena;
    *ta = arena_create(KB(64));
    StrBuf jb = sb_from_buf(arena_push_raw(ta, char, KB(16)), KB(16));
    sb_cstr(&jb, "{\"posts\":[{\"no\":777,\"resto\":0,\"time\":1000,\"name\":\"Anonymous\",\"sub\":\"OP subj\",\"com\":\"op needle one and needle two\"}");
    for (i32 pi = 1; pi <= 25; ++pi) {
        if (pi == 3) {
            sb_fmt(&jb, ",{\"no\":%d,\"resto\":777,\"time\":%d,\"name\":\"AnonHero\",\"com\":\"reply line %d needle_match\"}",
                   777 + pi, 1000 + pi, pi);
        } else if (pi == 20) {
            sb_fmt(&jb, ",{\"no\":%d,\"resto\":777,\"time\":%d,\"name\":\"Anonymous\",\"com\":\"far reply needle_tail\"}",
                   777 + pi, 1000 + pi);
        } else {
            sb_fmt(&jb, ",{\"no\":%d,\"resto\":777,\"time\":%d,\"name\":\"Anonymous\",\"com\":\"reply line %d filler text block\"}",
                   777 + pi, 1000 + pi, pi);
        }
    }
    sb_cstr(&jb, "]}");
    CHECK(boundary_parse_thread_json(&ftab->thread, STR("tv"), 777, str_make(jb.buf, jb.len)));
    ftab->has_thread = 1;
    ftab->layout_gen++;

    /* Initial layout + scroll down to y=420 */
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 2.0);
    ftab->scroll.cur_y = 420.0f;
    ftab->scroll.target_y = 420.0f;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 2.05);
    CHECK(f32_abs(ftab->scroll.cur_y - 420.0f) < 1.0f);

    /* Ctrl+F + type "needle": all 26 posts stay visible (NOT filtered), 4 occurrences total */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_F, OS_MOD_CTRL };
    inp.key_count = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 2.1);
    inp.key_count = 0;
    CHECK(app->focus == FOCUS_FILTER && app->find_open == 1);

    mem_copy(inp.text_utf8, "needle", 6);
    inp.text_len = 6;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 2.15);
    inp.text_len = 0;
    CHECK(ftab->find_match_count == 4);
    for (isize pi = 0; pi < ftab->thread.post_count; ++pi) {
        CHECK(ftab->post_heights[pi] > 0);
    }
    /* Scrolled to y=420: nearest match at/below viewport is match #3 (post 20), NOT y=0 */
    CHECK(ftab->find_match_idx == 3);
    CHECK(ftab->scroll.cur_y > 420.0f);

    /* Enter wraps forward to match 0 (OP) while staying focused in find bar; Shift+Enter wraps back to 3 */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_RETURN, 0 };
    inp.key_count = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 2.2);
    inp.key_count = 0;
    CHECK(app->focus == FOCUS_FILTER && app->find_open == 1);
    CHECK(ftab->find_match_idx == 0);
    CHECK(ftab->scroll.cur_y < 50.0f);

    /* Let find widget finish animating open and verify it connects flush to top chrome (seam erased) */
    for (i32 ai = 0; ai < 25; ++ai) {
        canvas_init(&canvas, fb, W, H);
        app_update_and_render(app, &inp, &canvas, 2.21 + (f64)ai * 0.03);
    }
    CHECK(app->find_anim == 1.0f);
    const ThemePalette *cur_th = app_theme(app);
    i32 top_seam_y = (i32)app->tw.tab_bar_h + (i32)app->tw.top_bar_h - 1;
    i32 sbar_w = (i32)app->tw.sbar_w;
    i32 find_x = (W - sbar_w) - 320 - 8;
    CHECK(fb[(usize)top_seam_y * (usize)W + (usize)(find_x + 40)] == color_pack_xrgb(cur_th->bar_bg));
    CHECK(fb[(usize)top_seam_y * (usize)W + (usize)find_x] == color_pack_xrgb(cur_th->bar_border));

    /* Verify highlighted pixels (active orange + passive yellow) are actually rendered in the viewport */
    u32 px_cur = color_pack_xrgb(cur_th->find_cur_bg);
    u32 px_hl  = color_pack_xrgb(cur_th->find_hl_bg);
    i32 cnt_cur = 0, cnt_hl = 0;
    for (i32 yy = top_seam_y + 1; yy < H - (i32)app->tw.status_bar_h; ++yy) {
        for (i32 xx = 0; xx < W - sbar_w; ++xx) {
            u32 px = fb[(usize)yy * (usize)W + (usize)xx];
            if (px == px_cur) cnt_cur++;
            else if (px == px_hl) cnt_hl++;
        }
    }
    CHECK(cnt_cur > 10 && cnt_hl > 10);

    /* Shift+Enter moves backward to match 3 */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_RETURN, OS_MOD_SHIFT };
    inp.key_count = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 3.0);
    inp.key_count = 0;
    CHECK(ftab->find_match_idx == 3 && app->focus == FOCUS_FILTER);

    /* Poster names: "Anonymous" is excluded, while custom name "AnonHero" IS included */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_A, OS_MOD_CTRL };
    inp.key_count = 1;
    mem_copy(inp.text_utf8, "anon", 4);
    inp.text_len = 4;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 3.05);
    inp.key_count = 0;
    inp.text_len = 0;
    /* Note: Ctrl+A happens after text_utf8 in textbox_handle_input; replace cleanly via clear + type */
    textbox_clear(&ftab->filter_box);
    mem_copy(inp.text_utf8, "anon", 4);
    inp.text_len = 4;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 3.10);
    inp.text_len = 0;
    CHECK(ftab->find_match_count == 1); /* Only post 3's custom name "AnonHero", none of the 25 "Anonymous" posts! */

    /* Escape closes find bar & clears highlights without yanking scroll back to 420 */
    f32 scroll_before_esc = ftab->scroll.cur_y;
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_ESCAPE, 0 };
    inp.key_count = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 3.15);
    inp.key_count = 0;
    CHECK(app->focus == FOCUS_NONE && app->find_open == 0 && ftab->filter_box.len == 0);
    CHECK(f32_abs(ftab->scroll.cur_y - scroll_before_esc) < 1.0f);

    os_mem_free(fb);
    app_shutdown(app);
    os_mem_free(app);
}

static void test_window_placement_and_fullscreen(void) {
    g_mock_config_len = 0;
    g_mock_has_win_placement = 0;
    g_mock_fullscreen = 0;
    g_mock_fs_toggle_calls = 0;

    /* 1. Multi-monitor negative position, size, and maximized state round-trip through config.ini */
    AppState *a1 = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(a1);
    CHECK(a1->saved_win.has_pos == 0 && a1->saved_win.maximized == 0);

    OS_WindowPlacement moved = { -1600, 120, 1440, 900, 1, 1 };
    os_window_set_initial_placement(&moved);

    u32 *fb = (u32 *)os_mem_calloc(640u * 400u, sizeof(u32));
    SwCanvas cv = {0};
    canvas_init(&cv, fb, 640, 400);
    OS_Input inp = {0};
    inp.win_w = 1920;
    inp.win_h = 1080;
    inp.visible = 1;
    inp.focused = 1;
    inp.mouse_in_window = 1;

    g_mock_now_sec = 5.0;
    a1->config_save_state = CFG_SAVE_CLEAN;
    app_update_and_render(a1, &inp, &cv, 5.0);
    CHECK(a1->saved_win.has_pos == 1);
    CHECK(a1->saved_win.x == -1600 && a1->saved_win.y == 120);
    CHECK(a1->saved_win.w == 1440 && a1->saved_win.h == 900);
    CHECK(a1->saved_win.maximized == 1);
    CHECK(a1->config_save_state == CFG_SAVE_DEBOUNCED);

    /* 2. F11 toggles fullscreen cleanly without overwriting saved normal placement */
    g_mock_now_sec = 5.1;
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_F11, 0 };
    inp.key_count = 1;
    app_update_and_render(a1, &inp, &cv, 5.1);
    CHECK(g_mock_fullscreen == 1 && g_mock_fs_toggle_calls == 1);
    CHECK(a1->saved_win.w == 1440 && a1->saved_win.h == 900 && a1->saved_win.maximized == 1);

    g_mock_now_sec = 5.2;
    app_update_and_render(a1, &inp, &cv, 5.2);
    CHECK(g_mock_fullscreen == 0 && g_mock_fs_toggle_calls == 2);

    /* Debounced save flushes cleanly once debounce window elapses */
    g_mock_now_sec = 5.6;
    inp.key_count = 0;
    app_update_and_render(a1, &inp, &cv, 5.6);
    CHECK(a1->config_save_state == CFG_SAVE_CLEAN);

    app_shutdown(a1);
    os_mem_free(a1);

    /* 3. Reloading config restores exact x, y, w, h, has_pos, maximized */
    AppState *a2 = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(a2);
    CHECK(a2->saved_win.has_pos == 1);
    CHECK(a2->saved_win.x == -1600 && a2->saved_win.y == 120);
    CHECK(a2->saved_win.w == 1440 && a2->saved_win.h == 900);
    CHECK(a2->saved_win.maximized == 1);

    /* 4. Live config hot-reload preserves live placement instead of resetting it */
    a2->saved_win = (OS_WindowPlacement){ 200, 150, 1280, 720, 1, 0 };
    g_mock_config_mtime += 10;
    CHECK(app_reload_config_if_changed(a2, 100.0) == 1);
    CHECK(a2->saved_win.x == 200 && a2->saved_win.y == 150 &&
          a2->saved_win.w == 1280 && a2->saved_win.h == 720 &&
          a2->saved_win.maximized == 0);

    os_mem_free(fb);
    app_shutdown(a2);
    os_mem_free(a2);
    g_mock_has_win_placement = 0;
    g_mock_fullscreen = 0;
    g_mock_config_len = 0;
}

static void test_custom_chrome_fitts_law(void) {
    g_mock_config_len = 0;
    g_mock_custom_chrome = 1;
    g_mock_maximized = 1;
    g_mock_fullscreen = 0;
    g_mock_minimize_calls = 0;
    g_mock_maximize_calls = 0;
    g_mock_quit_calls = 0;
    g_mock_caption_rect = rect_make(0, 0, 0, 0);

    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    app->zoom = 1.0f;
    app_create_tab(app, VIEW_CATALOG, "a", 0, STR("/a/"), 0, 1, 0);
    CHECK(app->tab_count == 2 && app->active_tab == 1);

    const i32 W = 1280;
    const i32 H = 720;
    u32 *fb = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    SwCanvas cv = {0};
    OS_Input inp = {0};
    inp.win_w = W;
    inp.win_h = H;
    inp.focused = 1;
    inp.mouse_in_window = 1;

    /* 1. Fitts's Law when maximized: clicking (0, 0) switches directly to tab 0 */
    inp.mouse_x = 0;
    inp.mouse_y = 0;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.0);
    CHECK(app->active_tab == 0);

    /* 2. Caption drag rect covers empty space between '+' and window controls when idle */
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.05);
    i32 win_btn_w = (i32)app->tw.tab_bar_h;
    i32 win_ctrl_w = win_btn_w * 3;
    CHECK(g_mock_caption_rect.y == 0 && g_mock_caption_rect.h == win_btn_w);
    CHECK(g_mock_caption_rect.w > 200 && g_mock_caption_rect.x + g_mock_caption_rect.w == W - win_ctrl_w);

    /* 3. Fitts's Law top-right corner (W - 1, 0) hits Close, plus Minimize & Maximize buttons */
    inp.mouse_x = W - win_ctrl_w + 10;
    inp.mouse_y = 0;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.1);
    CHECK(g_mock_minimize_calls == 1);

    inp.mouse_x = W - win_btn_w * 2 + 10;
    inp.mouse_y = 0;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.15);
    CHECK(g_mock_maximize_calls == 1 && g_mock_maximized == 0);

    inp.mouse_x = W - 1;
    inp.mouse_y = 0;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.2);
    CHECK(g_mock_quit_calls == 1);

    /* 4. Open popover clears caption drag rect so clicks dismiss popover instead of dragging */
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    app->popover = POP_SETTINGS;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.25);
    CHECK(g_mock_caption_rect.w == 0);

    os_mem_free(fb);
    app_shutdown(app);
    os_mem_free(app);
    g_mock_custom_chrome = 0;
    g_mock_maximized = 0;
    g_mock_caption_rect = rect_make(0, 0, 0, 0);
}

static void test_tab_drag_placement_regions(void) {
    AppState *app = (AppState *)os_mem_alloc(sizeof(AppState));
    app_init(app);
    app->tw.font_ui_sm = 12;
    app->zoom = 1.0f;
    app_create_tab(app, VIEW_CATALOG, "a", 0, STR("/a/"), 0, 0, 0);
    app_create_tab(app, VIEW_CATALOG, "tv", 0, STR("/tv/"), 0, 0, 0);
    CHECK(app->tab_count == 3);

    const i32 W = 900, H = 600;
    u32 *fb = (u32 *)os_mem_alloc((usize)W * (usize)H * 4);
    SwCanvas canvas;
    OS_Input inp;
    mem_zero(&inp, sizeof(inp));
    i32 tab_y = 14;

    /* At zoom=1.0, 3 catalog tabs (w=118, gap=3):
       tab0=[4..122] mid=63, tab1=[125..243] mid=184, tab2=[246..364] mid=305 */
    inp.mouse_x = 50;
    inp.mouse_y = tab_y;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.0);
    CHECK(app->tab_drag_state == TAB_DRAG_PRESSED && app->dragging_tab_idx == 0);

    /* Drag tab 0 into left half of tab 1 (before mid=184) -> must stay no-op (target=0) */
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.mouse_x = 170;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.05);
    CHECK(app->tab_drag_state == TAB_DRAG_ACTIVE && app->drag_tab_target_idx == 0);

    /* Drag tab 0 past tab 1 midpoint (220 > 184) -> target=1 */
    inp.mouse_x = 220;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.10);
    CHECK(app->drag_tab_target_idx == 1);

    /* Drag tab 0 past tab 2 midpoint (350 > 305) -> target=2 */
    inp.mouse_x = 350;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.15);
    CHECK(app->drag_tab_target_idx == 2);

    /* Move back to gap 2 (x=220) and drop -> [a, g, tv] */
    inp.mouse_x = 220;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.20);
    inp.btn_down[OS_MBTN_LEFT] = 0;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.25);
    CHECK(app->tab_drag_state == TAB_DRAG_IDLE);
    CHECK(cstr_eq(tab_cur_entry_c(&app->tabs[0])->board, "a"));
    CHECK(cstr_eq(tab_cur_entry_c(&app->tabs[1])->board, "g"));
    CHECK(cstr_eq(tab_cur_entry_c(&app->tabs[2])->board, "tv"));

    /* Symmetric right-to-left: drag tab 2 into right half of tab 1 (x=240 > 184) -> no-op (target=2) */
    inp.mouse_x = 330;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.30);
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.mouse_x = 240;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.35);
    CHECK(app->tab_drag_state == TAB_DRAG_ACTIVE && app->drag_tab_target_idx == 2);

    /* Past tab 1 midpoint (x=180 < 184) -> target=1; past tab 0 midpoint (x=50 < 63) -> target=0 */
    inp.mouse_x = 180;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.40);
    CHECK(app->drag_tab_target_idx == 1);
    inp.mouse_x = 50;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.45);
    CHECK(app->drag_tab_target_idx == 0);

    /* Drop at gap 1 (x=180) -> [a, tv, g] */
    inp.mouse_x = 180;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.50);
    inp.btn_down[OS_MBTN_LEFT] = 0;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.55);
    CHECK(cstr_eq(tab_cur_entry_c(&app->tabs[0])->board, "a"));
    CHECK(cstr_eq(tab_cur_entry_c(&app->tabs[1])->board, "tv"));
    CHECK(cstr_eq(tab_cur_entry_c(&app->tabs[2])->board, "g"));

    os_mem_free(fb);
    app_shutdown(app);
    os_mem_free(app);
}

static void test_middle_click_autoscroll(void) {
    g_mock_config_len = 0;
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    app->zoom = 1.0f;

    /* Populate a tall catalog so max_scroll > 0 */
    CatalogData *cat = app_alloc_catalog_slot(app, "g");
    cat->arena = arena_create(KB(256));
    u8 *jmem = (u8 *)os_mem_alloc(KB(64));
    StrBuf sb = { jmem, KB(64), 0 };
    sb_fmt(&sb, "[{\"page\":1,\"threads\":[");
    for (i32 i = 0; i < 30; ++i) {
        if (i > 0) sb_fmt(&sb, ",");
        sb_fmt(&sb, "{\"no\":%d,\"resto\":0,\"time\":1,\"now\":\"01/01\",\"sub\":\"S%d\",\"com\":\"Hello %d\",\"replies\":1,\"images\":0}", 1000 + i, i, i);
    }
    sb_fmt(&sb, "]}]");
    CHECK(boundary_parse_catalog_json(cat, STR("g"), str_make(jmem, sb.len)));
    os_mem_free(jmem);
    cat->fetched_at = 1.0;

    const i32 W = 900, H = 500;
    u32 *fb = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    SwCanvas cv = {0};
    OS_Input inp = {0};
    inp.win_w = W;
    inp.win_h = H;
    inp.focused = 1;
    inp.mouse_in_window = 1;
    i32 vp_y = (i32)app->tw.tab_bar_h + (i32)app->tw.top_bar_h;

    /* 1. Middle-click on empty margin starts AUTOSCROLL_PRESSED; hold-drag scrolls and stops on release */
    inp.mouse_x = 4;
    inp.mouse_y = vp_y + 100;
    inp.btn_down[OS_MBTN_MIDDLE] = 1;
    inp.btn_pressed[OS_MBTN_MIDDLE] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.0);
    CHECK(app->autoscroll.mode == AUTOSCROLL_PRESSED && app->autoscroll.dragged == 0);

    inp.btn_pressed[OS_MBTN_MIDDLE] = 0;
    inp.mouse_y = vp_y + 220;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.05);
    CHECK(app->autoscroll.mode == AUTOSCROLL_PRESSED && app->autoscroll.dragged == 1);
    f32 scrolled_y = app->tabs[0].scroll.cur_y;
    CHECK(scrolled_y > 10.0f);

    inp.btn_down[OS_MBTN_MIDDLE] = 0;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.10);
    CHECK(app->autoscroll.mode == AUTOSCROLL_IDLE);

    /* 2. Quick middle-click release in place enters AUTOSCROLL_LOCKED; mouse up scrolls back up; left-click cancels & swallows */
    inp.mouse_x = 4;
    inp.mouse_y = vp_y + 200;
    inp.btn_down[OS_MBTN_MIDDLE] = 1;
    inp.btn_pressed[OS_MBTN_MIDDLE] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.15);
    CHECK(app->autoscroll.mode == AUTOSCROLL_PRESSED);

    inp.btn_pressed[OS_MBTN_MIDDLE] = 0;
    inp.btn_down[OS_MBTN_MIDDLE] = 0;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.20);
    CHECK(app->autoscroll.mode == AUTOSCROLL_LOCKED);

    inp.mouse_y = vp_y + 80;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.25);
    CHECK(app->tabs[0].scroll.cur_y < scrolled_y);

    /* Left-click over a catalog card while locked cancels autoscroll WITHOUT opening the thread */
    inp.mouse_x = 110;
    inp.mouse_y = vp_y + 70;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.30);
    CHECK(app->autoscroll.mode == AUTOSCROLL_IDLE);
    CHECK(tab_cur_entry_c(&app->tabs[0])->kind == VIEW_CATALOG);

    /* 3. Middle-click directly on a catalog card opens a new tab instead of autoscrolling */
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.btn_down[OS_MBTN_MIDDLE] = 1;
    inp.btn_pressed[OS_MBTN_MIDDLE] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.35);
    CHECK(app->tab_count == 2);
    CHECK(app->autoscroll.mode == AUTOSCROLL_IDLE);

    os_mem_free(fb);
    app_shutdown(app);
    os_mem_free(app);
}

static void test_selection_context_menu(void) {
    /* 1. URL query percent-encoding */
    char surl[URL_CAP];
    CHECK(chan_build_search_url(STR("  C++ & 100%\n #1  "), surl, (isize)sizeof(surl)));
    CHECK(str_eq(str_from_cstr(surl), STR("https://www.google.com/search?q=C%2B%2B+%26+100%25+%231")));
    CHECK(!chan_build_search_url(STR("   \t\n "), surl, (isize)sizeof(surl)));

    /* 2. Right-click active post selection -> Copy & Search in browser */
    g_mock_config_len = 0;
    g_last_clip_text[0] = 0;
    g_last_opened_url[0] = 0;
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    app->zoom = 1.0f;

    Str tjson = STR("{\"posts\":[{\"no\":700,\"resto\":0,\"time\":1000,\"now\":\"12/28/26\",\"com\":\"Hello C++ & world\"}]}");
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
    i32 content_y = (i32)app->tw.tab_bar_h + (i32)app->tw.top_bar_h;

    /* Initial layout frame, then activate selection covering "C++ & world" (chars 6..17) */
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.0);
    app->selection.state = SEL_ACTIVE;
    app->selection.instance_id = 1;
    app->selection.post_no = 700;
    app->selection.start_idx = 6;
    app->selection.end_idx = 17;

    /* Right-click inside the comment bounds -> opens CTX_KIND_SELECTION */
    i32 com_x = 8 + 10 + 36 + 20;
    i32 com_y = content_y + 6 + 6 + 20 + 14;
    inp.mouse_x = com_x;
    inp.mouse_y = com_y;
    inp.btn_down[OS_MBTN_RIGHT] = 1;
    inp.btn_pressed[OS_MBTN_RIGHT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.05);
    CHECK(app->popover == POP_CONTEXT && app->ctx_menu.kind == CTX_KIND_SELECTION);

    /* Click item 0 ("Copy") */
    inp.btn_down[OS_MBTN_RIGHT] = 0;
    inp.btn_pressed[OS_MBTN_RIGHT] = 0;
    inp.mouse_x = app->ctx_menu.x + 30;
    inp.mouse_y = app->ctx_menu.y + 4 + 10;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.10);
    CHECK(app->popover == POP_NONE);
    CHECK(str_eq(str_from_cstr(g_last_clip_text), STR("C++ & world")));

    /* Re-open context menu and click item 1 ("Search in browser") */
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.mouse_x = com_x;
    inp.mouse_y = com_y;
    inp.btn_down[OS_MBTN_RIGHT] = 1;
    inp.btn_pressed[OS_MBTN_RIGHT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.15);
    CHECK(app->popover == POP_CONTEXT && app->ctx_menu.kind == CTX_KIND_SELECTION);

    inp.btn_down[OS_MBTN_RIGHT] = 0;
    inp.btn_pressed[OS_MBTN_RIGHT] = 0;
    inp.mouse_x = app->ctx_menu.x + 30;
    inp.mouse_y = app->ctx_menu.y + 4 + 26 + 10;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.20);
    CHECK(app->popover == POP_NONE);
    CHECK(str_eq(str_from_cstr(g_last_opened_url), STR("https://www.google.com/search?q=C%2B%2B+%26+world")));

    os_mem_free(fb);
    app_shutdown(app);
    os_mem_free(app);
}
