#pragma once

/*
 * app/test_ram_treemap.h — Unit & Headless UI Integration Tests for the RAM Treemap.
 */

#include "app/chan_ram_snap.h"

static void test_ram_treemap(void) {
    /* 1. Oklab/Oklch round-trip & adjustment sanity */
    {
        Color src = rgba(95, 137, 172, 255);
        Oklab lab = oklab_from_srgb(src);
        Color rt = oklab_to_srgb(lab, 255);
        CHECK(i32_abs((i32)rt.r - (i32)src.r) <= 2);
        CHECK(i32_abs((i32)rt.g - (i32)src.g) <= 2);
        CHECK(i32_abs((i32)rt.b - (i32)src.b) <= 2);
        Color bright = oklab_adjust(src, 0.12f, 1.15f);
        CHECK((i32)bright.r + (i32)bright.g + (i32)bright.b > (i32)src.r + (i32)src.g + (i32)src.b);
        Color c_img = ram_cat_leaf_color(RAM_CAT_IMAGES, 1, 0);
        Color c_tab = ram_cat_leaf_color(RAM_CAT_TABS, 1, 0);
        CHECK(c_img.r != c_tab.r || c_img.g != c_tab.g || c_img.b != c_tab.b);
    }

    /* 2. Pure squarified hierarchical layout + flat mode */
    {
        TreemapNode nodes[5] = {
            { 1, -1,  1, -1, 1, 0.0 },
            { 2,  0,  3,  2, 1, 0.0 },
            { 3,  0, -1, -1, 0, 100.0 },
            { 4,  1, -1,  4, 0, 200.0 },
            { 5,  1, -1, -1, 0, 100.0 },
        };
        f64 agg[5];
        i32 vis[5], ord[5];
        TreemapItem items[5];
        TreemapRect rects[5];
        TreemapWorkFrame work[16];
        TreemapTreeScratch sc = { agg, vis, ord, items, rects, work, 16 };
        TreemapTile tiles[16];
        TreemapConfig cfg = { .header_h = 20.0f, .inset = 3.0f, .min_size = 24.0f, .max_depth = 8 };
        i32 n = treemap_layout_tree(nodes, 5, 0, 0.0f, 0.0f, 400.0f, 300.0f, cfg, tiles, 16, &sc);
        CHECK(n == 4);
        CHECK(agg[0] == 400.0);
        CHECK(agg[1] == 300.0);
        b32 saw_hdr = 0;
        for (i32 i = 0; i < n; ++i) {
            if (tiles[i].id == 2 && tiles[i].header_h > 0.0f) saw_hdr = 1;
        }
        CHECK(saw_hdr);

        cfg.flat_files = 1;
        i32 fn = treemap_layout_tree(nodes, 5, 0, 0.0f, 0.0f, 400.0f, 300.0f, cfg, tiles, 16, &sc);
        CHECK(fn == 3);
        f64 area = 0.0;
        for (i32 i = 0; i < fn; ++i) {
            CHECK(!tiles[i].is_dir);
            area += (f64)tiles[i].w * (f64)tiles[i].h;
        }
        CHECK(f64_abs(area - 400.0 * 300.0) < 2.0);
    }

    /* 3. End-to-end RAM treemap UI: toggle, persistence, OS split, flat mode, drill-down, arenas */
    {
        AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
        CHECK(app != 0);
        app_init(app);

        /* Seed realistic memory sources */
        g_mock_mem_info.rss_bytes = MB(90);
        g_mock_mem_info.private_bytes = MB(60);
        g_mock_mem_info.shared_bytes = MB(30);
        g_mock_mem_info.has_split = 1;
        g_mock_fb_bytes = 2u * 1280u * 800u * 4u;
        g_mock_fb_count = 2;
        g_mock_fb_w = 1280;
        g_mock_fb_h = 800;
        g_mock_font_stat_count = 2;
        g_mock_font_stats[0] = (OS_FontAtlasStat){ OS_FONT_REGULAR, 13, KB(32), KB(20) };
        g_mock_font_stats[1] = (OS_FontAtlasStat){ OS_FONT_BOLD, 13, KB(16), KB(12) };
        g_mock_img_ram_count = 2;
        g_mock_img_ram[0] = (ChanImgRamItem){ 0x1111, MB(2), 125, 94, 1, 1, "g/1735001s.jpg" };
        g_mock_img_ram[1] = (ChanImgRamItem){ 0x2222, MB(8), 1920, 1080, 12, 0, "g/1735001.gif" };
        g_mock_img_retired_bytes = 0;

        /* Give active tab a thread arena so arena utilization is exercised */
        app->tabs[0].has_thread = 1;
        cstr_copy_cstr(app->tabs[0].thread.board, CHAN_BOARD_CAP, "g");
        app->tabs[0].thread.op_no = 123456;
        app->tabs[0].thread.arena = arena_create(KB(256));
        app->tabs[0].thread.posts = arena_push(&app->tabs[0].thread.arena, Post, 2);
        app->tabs[0].thread.post_count = 2;
        app->tabs[0].thread.posts[0].no = 123456;
        (void)arena_push(&app->tabs[0].thread.arena, u8, KB(96));

        const i32 W = 1280, H = 800;
        u32 *fb = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
        SwCanvas canvas;
        canvas_init(&canvas, fb, W, H);
        OS_Input inp = {0};
        inp.win_w = W;
        inp.win_h = H;
        inp.focused = 1;
        inp.visible = 1;
        inp.mouse_in_window = 1;

        /* Initial frame: closed, next refresh is 0 (zero idle wakeups) */
        app->rss_mb = 90.0;
        app_update_and_render(app, &inp, &canvas, 10.0);
        CHECK(!app->ram_treemap_open);
        CHECK(app_ram_treemap_next_refresh_sec(app) == 0.0);

        /* Click the RAM button on the bottom-right status bar */
        i32 status_h = ui_sc(app->zoom, app->tw.status_bar_h, 15);
        inp.mouse_x = W - 28;
        inp.mouse_y = H - status_h / 2;
        inp.btn_pressed[OS_MBTN_LEFT] = 1;
        app_update_and_render(app, &inp, &canvas, 10.1);
        inp.btn_pressed[OS_MBTN_LEFT] = 0;

        CHECK(app->ram_treemap_open);
        CHECK(app->ram_treemap != 0);
        CHECK(!app->ram_treemap->show_os_overhead);
        CHECK(!app->ram_treemap->flat_mode);
        CHECK(app->ram_treemap->tile_count > 0);
        CHECK(app_ram_treemap_next_refresh_sec(app) > 10.5);

        /* Verify arena node reports has_used == 1 and used < cap */
        b32 found_arena = 0;
        b32 found_os = 0;
        for (i32 i = 0; i < app->ram_treemap->node_count; ++i) {
            const RamNodeMeta *m = &app->ram_treemap->meta[i];
            if (m->cat == RAM_CAT_TABS && m->has_used && m->bytes_cap >= (u64)KB(256)) {
                found_arena = (m->bytes_used >= (u64)KB(96) && m->bytes_used < m->bytes_cap);
            }
            if (m->cat == RAM_CAT_OS) found_os = 1;
        }
        CHECK(found_arena);
        CHECK(!found_os); /* OS overhead OFF by default */

        /* Click outside the popup (top-left of content area) -> stays open (persistent!) */
        inp.mouse_x = 40;
        inp.mouse_y = 140;
        inp.btn_pressed[OS_MBTN_LEFT] = 1;
        app_update_and_render(app, &inp, &canvas, 10.2);
        inp.btn_pressed[OS_MBTN_LEFT] = 0;
        CHECK(app->ram_treemap_open);

        /* Toggle OS button inside popup header -> shows Shared Libs + Private Unattributed split */
        Rect pr = ram_treemap_panel_rect(app, W, H, status_h);
        i32 hdr_h = ui_sc(app->zoom, kRamTmHdrHDp, RAM_TM_HDR_MIN_H);
        i32 pad = ui_sc(app->zoom, kRamTmPadDp, RAM_TM_PAD_MIN);
        i32 bh = i32_max(RAM_TM_BTN_MIN_H, hdr_h - pad * 2);
        i32 close_w = i32_max(RAM_TM_CLOSE_MIN_W, bh);
        i32 os_x = pr.x + pr.w - pad - close_w - pad - 14;
        inp.mouse_x = os_x;
        inp.mouse_y = pr.y + 1 + hdr_h / 2;
        inp.btn_pressed[OS_MBTN_LEFT] = 1;
        b32 anim_after_os = app_update_and_render(app, &inp, &canvas, 10.3);
        inp.btn_pressed[OS_MBTN_LEFT] = 0;
        CHECK(app->ram_treemap->show_os_overhead);
        CHECK(anim_after_os); /* FastC transition animation active */

        b32 saw_shared = 0, saw_priv = 0;
        for (i32 i = 0; i < app->ram_treemap->node_count; ++i) {
            const RamNodeMeta *m = &app->ram_treemap->meta[i];
            if (m->cat == RAM_CAT_OS && cstr_eq(m->name, "Shared Libs")) saw_shared = 1;
            if (m->cat == RAM_CAT_OS && cstr_eq(m->name, "Private Unattributed")) saw_priv = 1;
        }
        CHECK(saw_shared && saw_priv);

        /* Seed browser tab navigation history so we verify treemap captures Back/Forward */
        app->tabs[0].history_len = 2;
        app->tabs[0].history_idx = 1;
        app->tabs[0].history[0].kind = VIEW_CATALOG;
        cstr_copy_cstr(app->tabs[0].history[0].board, CHAN_BOARD_CAP, "g");
        app->tabs[0].history[1].kind = VIEW_THREAD;
        cstr_copy_cstr(app->tabs[0].history[1].board, CHAN_BOARD_CAP, "g");
        app->tabs[0].history[1].thread_no = 123456;

        /* Drill-down into a top-level group by clicking its header, then zoom back/forward via Mouse Back/Fwd */
        i32 img_tile = IDX_NONE;
        for (i32 i = 0; i < app->ram_treemap->tile_count; ++i) {
            const TreemapTile *t = &app->ram_treemap->tiles[i];
            if (t->is_dir && app->ram_treemap->meta[t->node_index].cat == RAM_CAT_IMAGES &&
                cstr_eq(app->ram_treemap->meta[t->node_index].name, "Image Cache")) {
                img_tile = i;
                break;
            }
        }
        CHECK(img_tile >= 0);
        if (img_tile >= 0) {
            const TreemapTile *t = &app->ram_treemap->tiles[img_tile];
            inp.mouse_x = (i32)(t->x + 12.0f);
            inp.mouse_y = (i32)(t->y + 8.0f);
            inp.btn_pressed[OS_MBTN_LEFT] = 1;
            app_update_and_render(app, &inp, &canvas, 10.6);
            inp.btn_pressed[OS_MBTN_LEFT] = 0;
            CHECK(app->ram_treemap->zoom_chain_len == 2);

            inp.btn_pressed[OS_MBTN_BACK] = 1;
            app_update_and_render(app, &inp, &canvas, 10.7);
            inp.btn_pressed[OS_MBTN_BACK] = 0;
            CHECK(app->ram_treemap->zoom_chain_len == 1);
            CHECK(app->tabs[0].history_idx == 1); /* Browser tab history untouched */

            inp.btn_pressed[OS_MBTN_FWD] = 1;
            app_update_and_render(app, &inp, &canvas, 10.8);
            inp.btn_pressed[OS_MBTN_FWD] = 0;
            CHECK(app->ram_treemap->zoom_chain_len == 2);
            CHECK(app->tabs[0].history_idx == 1); /* Browser tab history untouched */

            /* Return to root so following tests see the full treemap */
            inp.btn_pressed[OS_MBTN_BACK] = 1;
            app_update_and_render(app, &inp, &canvas, 10.9);
            inp.btn_pressed[OS_MBTN_BACK] = 0;
            CHECK(app->ram_treemap->zoom_chain_len == 1);
        }

        /* Toggle "Usage bar" checkbox in header and verify arena tile renders solid vs split */
        {
            i32 f11 = ui_font_px(app->zoom, app->tw.font_ui_xs);
            i32 os_w = i32_max(ui_sc(app->zoom, kRamTmOsBtnWDp, RAM_TM_OS_MIN_W),
                               os_text_width(OS_FONT_REGULAR, f11, STR("OS")) + pad * RAM_TM_BTN_PAD_MULT);
            i32 grp_w = i32_max(ui_sc(app->zoom, kRamTmGrpBtnWDp, RAM_TM_GROUP_MIN_W),
                                os_text_width(OS_FONT_REGULAR, f11, STR("Groups")) + pad * RAM_TM_BTN_PAD_MULT);
            Str usage_lbl = STR("Usage bar");
            i32 usage_w = ui_sc(app->zoom, UI_CHECK_BOX_SZ, UI_CHECK_BOX_MIN) +
                          ui_sc(app->zoom, UI_CHECK_PAD_X, UI_CHECK_INS_MIN) * 2 +
                          ui_sc(app->zoom, UI_CHECK_GAP, UI_CHECK_GAP_MIN) +
                          os_text_width(OS_FONT_REGULAR, f11, usage_lbl) + pad;
            i32 usage_x = pr.x + pr.w - pad - close_w - pad - os_w - pad - grp_w - pad - usage_w / 2;
            i32 usage_y = pr.y + 1 + hdr_h / 2;

            CHECK(!app->ram_treemap->hide_usage);
            inp.mouse_x = usage_x;
            inp.mouse_y = usage_y;
            inp.btn_pressed[OS_MBTN_LEFT] = 1;
            app_update_and_render(app, &inp, &canvas, 11.0);
            inp.btn_pressed[OS_MBTN_LEFT] = 0;
            CHECK(app->ram_treemap->hide_usage);

            /* After animation settles, find a wide arena tile and check solid fill */
            inp.mouse_x = 0;
            inp.mouse_y = 0;
            app_update_and_render(app, &inp, &canvas, 11.5);
            for (i32 i = 0; i < app->ram_treemap->tile_count; ++i) {
                const TreemapTile *t = &app->ram_treemap->tiles[i];
                const RamNodeMeta *m = &app->ram_treemap->meta[t->node_index];
                if (!m->is_dir && m->has_used && m->bytes_cap > 0 &&
                    m->bytes_used > 0 && m->bytes_used < m->bytes_cap && t->w >= 20.0f && t->h >= 20.0f) {
                    i32 py = (i32)(t->y + t->h - 4.0f);
                    u32 px_l = fb[py * W + (i32)(t->x + 3.0f)];
                    u32 px_r = fb[py * W + (i32)(t->x + t->w - 4.0f)];
                    CHECK(px_l == px_r); /* Solid fill when hide_usage == 1 */
                    break;
                }
            }

            /* Toggle back to showing usage bar */
            inp.mouse_x = usage_x;
            inp.mouse_y = usage_y;
            inp.btn_pressed[OS_MBTN_LEFT] = 1;
            app_update_and_render(app, &inp, &canvas, 11.6);
            inp.btn_pressed[OS_MBTN_LEFT] = 0;
            CHECK(!app->ram_treemap->hide_usage);
            for (i32 i = 0; i < app->ram_treemap->tile_count; ++i) {
                const TreemapTile *t = &app->ram_treemap->tiles[i];
                const RamNodeMeta *m = &app->ram_treemap->meta[t->node_index];
                if (!m->is_dir && m->has_used && m->bytes_cap > 0 &&
                    m->bytes_used > 0 && m->bytes_used < m->bytes_cap && t->w >= 20.0f && t->h >= 20.0f) {
                    i32 py = (i32)(t->y + t->h - 4.0f);
                    u32 px_l = fb[py * W + (i32)(t->x + 3.0f)];
                    u32 px_r = fb[py * W + (i32)(t->x + t->w - 4.0f)];
                    CHECK(px_l != px_r); /* Split usage bar when hide_usage == 0 */
                    break;
                }
            }
        }

        /* Light theme rendering check (Yotsuba B) */
        app->theme_id = THEME_YOTSUBA_B;
        app_update_and_render(app, &inp, &canvas, 12.6);
        CHECK(app->ram_treemap->last_theme_id == THEME_YOTSUBA_B);
        CHECK(app->ram_treemap->last_snapshot_sec >= 12.6); /* 1s live update fired */

        /* Close via header X button */
        inp.mouse_x = pr.x + pr.w - pad - close_w / 2;
        inp.mouse_y = pr.y + 1 + hdr_h / 2;
        inp.btn_pressed[OS_MBTN_LEFT] = 1;
        app_update_and_render(app, &inp, &canvas, 12.7);
        inp.btn_pressed[OS_MBTN_LEFT] = 0;
        CHECK(!app->ram_treemap_open);

        /* Re-open and close via clicking RAM button again */
        inp.mouse_x = W - 28;
        inp.mouse_y = H - status_h / 2;
        inp.btn_pressed[OS_MBTN_LEFT] = 1;
        app_update_and_render(app, &inp, &canvas, 12.8);
        CHECK(app->ram_treemap_open);
        app_update_and_render(app, &inp, &canvas, 12.9);
        inp.btn_pressed[OS_MBTN_LEFT] = 0;
        CHECK(!app->ram_treemap_open);

        /* Cleanup mocks & app */
        mem_zero(&g_mock_mem_info, sizeof(g_mock_mem_info));
        g_mock_fb_bytes = 0;
        g_mock_font_stat_count = 0;
        g_mock_img_ram_count = 0;
        app_shutdown(app);
        os_mem_free(fb);
        os_mem_free(app);
    }
}
