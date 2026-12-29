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
}
