#pragma once

/*
 * Deterministic Self-Tests for base/base_ui_verify.h (Pure C11).
 * Verifies every violation detector and anti-handrolling rule works as expected
 * (no silent false-negatives or false-positives).
 */

static b32 vui_has_viol(const UiVerify *v, UiViolCode code) {
    if (!v) return 0;
    for (i32 i = 0; i < v->violation_count; ++i) {
        if (v->violations[i].code == code) return 1;
    }
    return 0;
}

static i32 vui_run_self_tests(void) {
    enum { W = 320, H = 200 };
    u32 *px = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    UiVerify *v = ui_verify_create();
    if (!px || !v) {
        os_mem_free(px);
        ui_verify_destroy(v);
        return 1;
    }
    chan_ui_verify_register_app(v);

    UiStyle st = {
        .text = rgb_hex(0xEEEEEE), .muted = rgb_hex(0x999999),
        .panel_bg = rgb_hex(0x222222), .panel_border = rgb_hex(0x555555),
        .hover_bg = rgb_hex(0x333333), .active_bg = rgb_hex(0x444444),
        .active_border = rgb_hex(0x6699FF), .accent_bg = rgb_hex(0x3366CC),
        .accent_fg = rgb_hex(0xFFFFFF), .highlight = rgb_hex(0x88BBFF),
        .input_bg = rgb_hex(0x181818), .input_border = rgb_hex(0x555555),
        .scroll_track = rgb_hex(0x181818), .scroll_thumb = rgb_hex(0x666666),
        .scroll_thumb_hot = rgb_hex(0x888888),
    };
    OS_Input inp = {0};
    inp.mouse_x = 5;
    inp.mouse_y = 5;
    SwCanvas c = {0};
    UiFrame uf = { .c = &c, .inp = &inp, .style = &st, .scale = 1.0f, .allow_input = 1 };
    i32 fails = 0;

    /* 1. Clean frame: surface + two non-overlapping buttons + higher-layer popover -> 0 violations */
    canvas_init(&c, px, W, H);
    c.verify = v;
    ui_verify_begin_frame(v, W, H, inp.mouse_x, inp.mouse_y, 1);
    UI_VERIFY_LAYER(&c, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), rect_make(0, 0, W, H), UI_WF_NONE);
    draw_rect_fill(&c, rect_make(0, 0, W, H), rgb_hex(0x181818));
    (void)ui_button(&uf, rect_make(10, 10, 80, 26), STR("Alpha"), 12, 1, 0, 0, 0);
    (void)ui_button(&uf, rect_make(100, 10, 80, 26), STR("Beta"), 12, 1, 0, 0, 0);
    ui_surface_end(&c);
    UI_VERIFY_LAYER(&c, UI_LAYER_POPOVER);
    ui_surface_begin(&c, STR("pop"), rect_make(10, 10, 120, 40), UI_WF_NONE);
    draw_rect_fill(&c, rect_make(10, 10, 120, 40), rgb_hex(0x282828));
    ui_surface_end(&c);
    if (ui_verify_end_frame(v) != 0) {
        vui_printf(1, "SELF_TEST_FAIL clean_frame expected 0 violations, got %d\n", v->frame_violations);
        fails++;
    }
    i32 fx = 0, fy = 0;
    if (!ui_verify_find_widget(v, STR("Beta"), &fx, &fy, 0) || fx != 140 || fy != 23) {
        vui_printf(1, "SELF_TEST_FAIL find_widget expected (140,23) got (%d,%d)\n", fx, fy);
        fails++;
    }

    /* 2. Handrolled ad-hoc widget via raw rect_contains -> UNOFFICIAL_WIDGET */
    canvas_init(&c, px, W, H);
    c.verify = v;
    ui_verify_begin_frame(v, W, H, inp.mouse_x, inp.mouse_y, 1);
    UI_VERIFY_LAYER(&c, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), rect_make(0, 0, W, H), UI_WF_NONE);
    (void)rect_contains(rect_make(20, 20, 60, 24), inp.mouse_x, inp.mouse_y);
    ui_surface_end(&c);
    (void)ui_verify_end_frame(v);
    if (!vui_has_viol(v, UI_VIOL_UNOFFICIAL_WIDGET)) {
        vui_printf(1, "SELF_TEST_FAIL raw_hit did not trigger UNOFFICIAL_WIDGET\n");
        fails++;
    }

    /* 3. Unowned draw pixels outside any widget/surface -> UNOFFICIAL_WIDGET */
    canvas_init(&c, px, W, H);
    c.verify = v;
    ui_verify_begin_frame(v, W, H, inp.mouse_x, inp.mouse_y, 1);
    UI_VERIFY_LAYER(&c, UI_LAYER_CONTENT);
    draw_rect_fill(&c, rect_make(20, 20, 40, 20), rgb_hex(0xFF0000));
    (void)ui_verify_end_frame(v);
    if (!vui_has_viol(v, UI_VIOL_UNOFFICIAL_WIDGET)) {
        vui_printf(1, "SELF_TEST_FAIL unowned_draw did not trigger UNOFFICIAL_WIDGET\n");
        fails++;
    }

    /* 4. Inline widget declared outside official widget files -> UNREGISTERED_WIDGET_SITE */
    canvas_init(&c, px, W, H);
    c.verify = v;
    ui_verify_begin_frame(v, W, H, inp.mouse_x, inp.mouse_y, 1);
    UI_VERIFY_LAYER(&c, UI_LAYER_CONTENT);
    UI_VERIFY_SCOPE_BEGIN(&c, UI_WT_BUTTON, UI_WK_INTERACTIVE, STR("rogue"), rect_make(10, 10, 50, 24),
                          UI_WF_ENABLED, __FILE__, __FILE__, __LINE__);
    draw_rect_fill(&c, rect_make(10, 10, 50, 24), rgb_hex(0x333333));
    UI_VERIFY_SCOPE_END(&c);
    (void)ui_verify_end_frame(v);
    if (!vui_has_viol(v, UI_VIOL_UNREGISTERED_SITE)) {
        vui_printf(1, "SELF_TEST_FAIL rogue_site did not trigger UNREGISTERED_WIDGET_SITE\n");
        fails++;
    }

    /* 5. Same-layer sibling interactive overlap -> ILLEGAL_OVERLAP */
    canvas_init(&c, px, W, H);
    c.verify = v;
    ui_verify_begin_frame(v, W, H, inp.mouse_x, inp.mouse_y, 1);
    UI_VERIFY_LAYER(&c, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), rect_make(0, 0, W, H), UI_WF_NONE);
    (void)ui_button(&uf, rect_make(10, 10, 80, 26), STR("One"), 12, 1, 0, 0, 0);
    (void)ui_button(&uf, rect_make(50, 10, 80, 26), STR("Two"), 12, 1, 0, 0, 0);
    ui_surface_end(&c);
    (void)ui_verify_end_frame(v);
    if (!vui_has_viol(v, UI_VIOL_ILLEGAL_OVERLAP)) {
        vui_printf(1, "SELF_TEST_FAIL sibling_overlap did not trigger ILLEGAL_OVERLAP\n");
        fails++;
    }

    /* 6. Same-layer complete occlusion -> HIDDEN_WIDGET */
    canvas_init(&c, px, W, H);
    c.verify = v;
    ui_verify_begin_frame(v, W, H, inp.mouse_x, inp.mouse_y, 1);
    UI_VERIFY_LAYER(&c, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), rect_make(0, 0, W, H), UI_WF_NONE);
    (void)ui_button(&uf, rect_make(20, 20, 50, 22), STR("Buried"), 12, 1, 0, 0, 0);
    (void)ui_button(&uf, rect_make(10, 10, 90, 40), STR("Cover"), 12, 1, 0, 0, 0);
    ui_surface_end(&c);
    (void)ui_verify_end_frame(v);
    if (!vui_has_viol(v, UI_VIOL_HIDDEN_WIDGET)) {
        vui_printf(1, "SELF_TEST_FAIL same_layer_occlude did not trigger HIDDEN_WIDGET\n");
        fails++;
    }

    /* 7. Viewport overflow -> VIEWPORT_OVERFLOW */
    canvas_init(&c, px, W, H);
    c.verify = v;
    ui_verify_begin_frame(v, W, H, inp.mouse_x, inp.mouse_y, 1);
    UI_VERIFY_LAYER(&c, UI_LAYER_CHROME);
    ui_surface_begin(&c, STR("bar"), rect_make(0, 0, W, 30), UI_WF_NONE);
    (void)ui_button(&uf, rect_make(W - 20, 2, 80, 24), STR("Offscreen"), 12, 1, 0, 0, 0);
    ui_surface_end(&c);
    (void)ui_verify_end_frame(v);
    if (!vui_has_viol(v, UI_VIOL_VIEWPORT_OVERFLOW)) {
        vui_printf(1, "SELF_TEST_FAIL offscreen_btn did not trigger VIEWPORT_OVERFLOW\n");
        fails++;
    }

    /* 8. Text overflow inside narrow button -> TEXT_OVERFLOW */
    canvas_init(&c, px, W, H);
    c.verify = v;
    ui_verify_begin_frame(v, W, H, inp.mouse_x, inp.mouse_y, 1);
    UI_VERIFY_LAYER(&c, UI_LAYER_CHROME);
    ui_surface_begin(&c, STR("bar"), rect_make(0, 0, W, 30), UI_WF_NONE);
    (void)ui_button(&uf, rect_make(10, 2, 24, 24), STR("WayTooWideLabel"), 12, 1, 0, 0, 0);
    ui_surface_end(&c);
    (void)ui_verify_end_frame(v);
    if (!vui_has_viol(v, UI_VIOL_TEXT_OVERFLOW)) {
        vui_printf(1, "SELF_TEST_FAIL clipped_text did not trigger TEXT_OVERFLOW\n");
        fails++;
    }

    /* 9. Corrupt UTF-8 -> CORRUPT_TEXT */
    canvas_init(&c, px, W, H);
    c.verify = v;
    ui_verify_begin_frame(v, W, H, inp.mouse_x, inp.mouse_y, 1);
    UI_VERIFY_LAYER(&c, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), rect_make(0, 0, W, H), UI_WF_NONE);
    static const char kBadUtf8[4] = { 'A', (char)0xFF, 'B', 0 };
    draw_text(&c, OS_FONT_REGULAR, 12, 10, 10, str_make(kBadUtf8, 3), st.text);
    ui_surface_end(&c);
    (void)ui_verify_end_frame(v);
    if (!vui_has_viol(v, UI_VIOL_CORRUPT_TEXT)) {
        vui_printf(1, "SELF_TEST_FAIL bad_utf8 did not trigger CORRUPT_TEXT\n");
        fails++;
    }

    /* 10. Excessive overdraw -> EXCESSIVE_OVERDRAW */
    canvas_init(&c, px, W, H);
    c.verify = v;
    ui_verify_begin_frame(v, W, H, inp.mouse_x, inp.mouse_y, 1);
    UI_VERIFY_LAYER(&c, UI_LAYER_CONTENT);
    ui_surface_begin(&c, STR("root"), rect_make(0, 0, W, H), UI_WF_NONE);
    for (i32 k = 0; k < 24; ++k) draw_rect_fill(&c, rect_make(10, 10, 20, 20), rgb_hex(0x222222));
    ui_surface_end(&c);
    (void)ui_verify_end_frame(v);
    if (!vui_has_viol(v, UI_VIOL_EXCESSIVE_OVERDRAW)) {
        vui_printf(1, "SELF_TEST_FAIL overdraw did not trigger EXCESSIVE_OVERDRAW\n");
        fails++;
    }

    /* 11. Unbalanced clip stack -> STACK_IMBALANCE */
    canvas_init(&c, px, W, H);
    c.verify = v;
    ui_verify_begin_frame(v, W, H, inp.mouse_x, inp.mouse_y, 1);
    UI_VERIFY_LAYER(&c, UI_LAYER_CONTENT);
    canvas_push_clip(&c, rect_make(0, 0, W, H));
    (void)ui_verify_end_frame(v);
    if (!vui_has_viol(v, UI_VIOL_STACK_IMBALANCE)) {
        vui_printf(1, "SELF_TEST_FAIL clip_leak did not trigger STACK_IMBALANCE\n");
        fails++;
    }

    os_mem_free(px);
    ui_verify_destroy(v);
    if (fails == 0) vui_printf(0, "UI_VERIFY_SELFTEST 11/11 PASS\n");
    return fails;
}
