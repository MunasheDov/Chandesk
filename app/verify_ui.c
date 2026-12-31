/*
 * ChanDesk Headless Widget-Tree & G-Buffer UI Verifier CLI (Pure C11, Zero X11).
 *
 * Uses real bundled FreeType2 fonts (platform/os_linux_font.c + os_linux_sys.c)
 * and base/base_ui_verify.h to validate every rendered frame for:
 *   - UNOFFICIAL_WIDGET / UNREGISTERED_WIDGET_SITE (anti-handrolling enforcement)
 *   - ILLEGAL_OVERLAP (same-layer sibling interactive widget overlap)
 *   - HIDDEN_WIDGET (same-layer occlusion)
 *   - VIEWPORT_OVERFLOW (unclipped widgets extending off-screen)
 *   - TEXT_OVERFLOW (clipped labels inside non-scrollable controls)
 *   - CORRUPT_TEXT (invalid UTF-8 / control bytes)
 *   - EXCESSIVE_OVERDRAW / STACK_IMBALANCE / BOUNDS_EXCEEDED
 */

#define _POSIX_C_SOURCE 200809L
#define BASE_UI_VERIFY 1
#define BASE_UI_VERIFY_IMPLEMENTATION

#include "base/base.h"
#include "app/chan_types.h"
#include "app/chan_parse.h"
#include "app/chan_ui.h"
#include "app/chan_internal.h"
#include "app/chan_api.h"
#include "app/chan_ram_treemap.h"
#include "app/chan_gallery.h"
#include "app/chan_qr.h"
#include "app/verify_ui_mocks.h"

#include <stdlib.h>
#include <unistd.h>

static void vui_write(b32 is_err, const char *s, isize n) {
    if (n > 0) {
        isize r = write(is_err ? 2 : 1, s, (usize)n);
        (void)r;
    }
}

static void vui_printf(b32 is_err, const char *fmt, ...) BASE_PRINTF(2, 3);
static void vui_printf(b32 is_err, const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    isize n = cstr_vfmt(buf, (isize)sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) vui_write(is_err, buf, isize_min(n, (isize)sizeof(buf) - 1));
}

#include "app/verify_ui_selftest.h"

typedef struct {
    AppState  *app;
    UiVerify  *verify;
    u32       *fb;
    i32        fb_cap;
    i32        w;
    i32        h;
    OS_Input   inp;
    f64        now_sec;
    b32        dump_tree;
    const char *dump_on_fail_dir;
    i32        scenarios_run;
    i32        failed_scenarios;
    b32        dumped_fail;
} VuiSession;

static void vui_ensure_fb(VuiSession *s, i32 w, i32 h) {
    w = i32_clamp(320, w, 3840);
    h = i32_clamp(240, h, 2160);
    i32 need = w * h;
    if (need > s->fb_cap) {
        os_mem_free(s->fb);
        s->fb = (u32 *)os_mem_calloc((usize)need, sizeof(u32));
        s->fb_cap = s->fb ? need : 0;
    }
    s->w = w;
    s->h = h;
    s->inp.win_w = w;
    s->inp.win_h = h;
}

static void vui_seed_fixtures(AppState *app) {
    app->theme_id = THEME_TOMORROW;
    app->zoom = 1.0f;
    app->scroll_smooth = 0;
    app->board_view_mode = BOARD_DISP_CATALOG;
    app->show_video_type = 1;

    Str bjson = STR(
        "{\"boards\":["
        "{\"board\":\"g\",\"title\":\"Technology\",\"ws_board\":1},"
        "{\"board\":\"v\",\"title\":\"Video Games\",\"ws_board\":1},"
        "{\"board\":\"vg\",\"title\":\"Video Game Generals\",\"ws_board\":1},"
        "{\"board\":\"a\",\"title\":\"Anime & Manga\",\"ws_board\":1},"
        "{\"board\":\"tv\",\"title\":\"Television & Film\",\"ws_board\":1},"
        "{\"board\":\"pol\",\"title\":\"Politically Incorrect\",\"ws_board\":0}"
        "]}");
    arena_destroy(&app->boards_arena);
    app->boards_arena = arena_create(KB(32));
    app->board_count = boundary_parse_boards_json(&app->boards_arena, bjson, &app->boards);

    CatalogData *cat = app_alloc_catalog_slot(app, "g");
    arena_destroy(&cat->arena);
    cat->arena = arena_create(KB(256));
    Str cjson = STR(
        "[{\"page\":1,\"threads\":["
        "{\"no\":100,\"resto\":0,\"time\":1700000000,\"now\":\"12/29/26(Tue)10:00:00\",\"sticky\":1,\"sub\":\"/c11/ C11 Native Desktop General\",\"com\":\"Zero-dependency C11 software rendering and UI verification thread.\",\"replies\":142,\"images\":38,\"tim\":10001,\"filename\":\"arch_diagram\",\"ext\":\".png\",\"fsize\":128400,\"w\":1280,\"h\":720,\"tn_w\":250,\"tn_h\":140,\"omitted_posts\":140,\"omitted_images\":36,"
         "\"last_replies\":[{\"no\":101,\"resto\":100,\"time\":1700001000,\"now\":\"12/29/26(Tue)10:15:00\",\"com\":\"<a href=\\\"#p100\\\" class=\\\"quotelink\\\">&gt;&gt;100</a> Looks super clean!\"}]},"
        "{\"no\":102,\"resto\":0,\"time\":1700000500,\"now\":\"12/29/26(Tue)10:08:00\",\"sub\":\"Linux Wayland & X11 Perf\",\"com\":\"Comparing frame pacing and scroll-blit latency across monitors.\",\"replies\":87,\"images\":19,\"tim\":10002,\"filename\":\"bench_clip\",\"ext\":\".webm\",\"fsize\":984000,\"w\":1920,\"h\":1080,\"tn_w\":250,\"tn_h\":140,\"omitted_posts\":85,\"omitted_images\":18,"
         "\"last_replies\":[{\"no\":121,\"resto\":102,\"time\":1700001200,\"now\":\"12/29/26(Tue)10:20:00\",\"com\":\"Sub-millisecond scroll on software canvas.\"}]},"
        "{\"no\":103,\"resto\":0,\"time\":1700000700,\"now\":\"12/29/26(Tue)10:12:00\",\"closed\":1,\"sub\":\"Old Archive Thread\",\"com\":\"Closed discussion thread with animated preview.\",\"replies\":310,\"images\":64,\"tim\":10003,\"filename\":\"anim\",\"ext\":\".gif\",\"fsize\":420000,\"w\":640,\"h\":480,\"tn_w\":250,\"tn_h\":187},"
        "{\"no\":104,\"resto\":0,\"time\":1700000900,\"now\":\"12/29/26(Tue)10:15:00\",\"sub\":\"Font Hinting & Subpixel LCD\",\"com\":\"FreeType RGB subpixel rendering vs grayscale comparison.\",\"replies\":54,\"images\":12,\"tim\":10004,\"filename\":\"fonts\",\"ext\":\".jpg\",\"fsize\":64000,\"w\":800,\"h\":600,\"tn_w\":250,\"tn_h\":187},"
        "{\"no\":105,\"resto\":0,\"time\":1700001100,\"now\":\"12/29/26(Tue)10:18:00\",\"sub\":\"ThinkPad Hardware Thread\",\"com\":\"Post your setups and battery tuning configs.\",\"replies\":73,\"images\":21,\"tim\":10005,\"filename\":\"tp\",\"ext\":\".jpg\",\"fsize\":88000,\"w\":1024,\"h\":768,\"tn_w\":250,\"tn_h\":187},"
        "{\"no\":106,\"resto\":0,\"time\":1700001300,\"now\":\"12/29/26(Tue)10:22:00\",\"sub\":\"Home Server Storage\",\"com\":\"ZFS vs Btrfs vs plain ext4 for media backups.\",\"replies\":41,\"images\":7,\"tim\":10006,\"filename\":\"nas\",\"ext\":\".png\",\"fsize\":72000,\"w\":800,\"h\":600,\"tn_w\":250,\"tn_h\":187}"
        "]}]");
    (void)boundary_parse_catalog_json(cat, STR("g"), cjson);

    /* Tab 0: /g/ Catalog; Tab 1: /g/ Thread #100 */
    BrowserTab *t0 = &app->tabs[0];
    t0->history_len = 1;
    t0->history_idx = 0;
    t0->history[0].kind = VIEW_CATALOG;
    cstr_copy_cstr(t0->history[0].board, (isize)sizeof(t0->history[0].board), "g");
    t0->history[0].thread_no = 0;

    app_create_tab(app, VIEW_THREAD, "g", 100, STR("/c11/ C11 Native Desktop General"), 0, 0, 0);
    BrowserTab *t1 = &app->tabs[1];
    t1->thread.arena = arena_create(KB(256));
    Str thjson = STR(
        "{\"posts\":["
        "{\"no\":100,\"resto\":0,\"time\":1700000000,\"now\":\"12/29/26(Tue)10:00:00\",\"name\":\"Anonymous\",\"sub\":\"/c11/ C11 Native Desktop General\",\"com\":\"Welcome to the C11 thread.<br><span class=\\\"quote\\\">&gt;zero dependencies</span><br>Check https://youtu.be/dQw4w9WgXcQ for demo.\",\"tim\":10001,\"filename\":\"arch_diagram\",\"ext\":\".png\",\"fsize\":128400,\"w\":1280,\"h\":720,\"tn_w\":250,\"tn_h\":140,\"unique_ips\":42},"
        "{\"no\":101,\"resto\":100,\"time\":1700000300,\"now\":\"12/29/26(Tue)10:05:00\",\"name\":\"Anonymous\",\"trip\":\"!C11Dev\",\"com\":\"<a href=\\\"#p100\\\" class=\\\"quotelink\\\">&gt;&gt;100</a><br><span class=\\\"quote\\\">&gt;testing codeblocks and spoilers</span><br><s>secret spoiler text</s><br><pre class=\\\"prettyprint\\\">int main(void) {\\n    return 0;\\n}</pre>\"},"
        "{\"no\":102,\"resto\":100,\"time\":1700000600,\"now\":\"12/29/26(Tue)10:10:00\",\"name\":\"Anonymous\",\"com\":\"<a href=\\\"#p100\\\" class=\\\"quotelink\\\">&gt;&gt;100</a> <a href=\\\"#p101\\\" class=\\\"quotelink\\\">&gt;&gt;101</a><br>Cross-thread ref: <a href=\\\"/v/thread/555#p556\\\" class=\\\"quotelink\\\">&gt;&gt;&gt;/v/556</a> and <span class=\\\"deadlink\\\">&gt;&gt;999</span>\",\"tim\":10002,\"filename\":\"clip\",\"ext\":\".webm\",\"fsize\":480000,\"w\":640,\"h\":480,\"tn_w\":125,\"tn_h\":94},"
        "{\"no\":103,\"resto\":100,\"time\":1700000900,\"now\":\"12/29/26(Tue)10:15:00\",\"name\":\"Anonymous\",\"id\":\"AbCdEf12\",\"com\":\"<a href=\\\"#p101\\\" class=\\\"quotelink\\\">&gt;&gt;101</a> Inline reply expansion works cleanly with nested widget trees.\"}"
        "]}");
    if (boundary_parse_thread_json(&t1->thread, STR("g"), 100, thjson)) {
        t1->has_thread = 1;
        t1->fetch_state = TAB_FETCH_IDLE;
    }

    cstr_copy_cstr(app->updater.changelog, (isize)sizeof(app->updater.changelog),
                   "## v0.1.8\n- Solid 1px hovercard border\n- Widget-tree G-buffer verifier\n\n## v0.1.7\n- Classic board view\n- Subpixel font rendering\n");
    cstr_copy_cstr(app->updater.available_version, (isize)sizeof(app->updater.available_version), "0.1.9");
    app->updater.stage = UPD_STAGE_AVAILABLE;
    chan_yt_meta_cache_store(app, "dQw4w9WgXcQ",
                             "Rick Astley - Never Gonna Give You Up (Official Video)",
                             "Rick Astley");
    app_sync_address_bar(app);
}

static i32 vui_step_frame(VuiSession *s, const char *label) {
    vui_ensure_fb(s, s->w, s->h);
    s->now_sec += 0.016;
    s->inp.focused = 1;
    s->inp.visible = 1;
    s->inp.mouse_in_window = 1;

    SwCanvas cv = {0};
    canvas_init(&cv, s->fb, s->w, s->h);
    cv.verify = s->verify;

    if (!ui_verify_begin_frame(s->verify, s->w, s->h, s->inp.mouse_x, s->inp.mouse_y, 1)) {
        vui_printf(1, "ERR ui_verify_begin_frame failed (%dx%d)\n", s->w, s->h);
        return 1;
    }
    (void)app_update_and_render(s->app, &s->inp, &cv, s->now_sec);
    i32 viols = ui_verify_end_frame(s->verify);

    /* Clear single-frame edge events after dispatch */
    for (i32 i = 0; i < OS_MBTN_COUNT; ++i) {
        s->inp.btn_pressed[i] = 0;
        s->inp.btn_released[i] = 0;
    }
    s->inp.scroll_y = 0.0f;
    s->inp.key_count = 0;
    s->inp.text_len = 0;

    if (viols > 0) {
        for (i32 i = 0; i < s->verify->violation_count; ++i) {
            char line[512];
            isize n = ui_verify_format_violation(&s->verify->violations[i], line, (isize)sizeof(line));
            vui_write(1, line, n);
        }
        if (s->dump_on_fail_dir && !s->dumped_fail) {
            char pfx[96];
            cstr_fmt(pfx, (isize)sizeof(pfx), "fail_%s_f%d", label ? label : "run", s->verify->frames_checked);
            ui_verify_dump_debug_bundle(s->verify, s->fb, s->dump_on_fail_dir, pfx);
            vui_printf(1, "DUMPED_FAIL dir=%s prefix=%s\n", s->dump_on_fail_dir, pfx);
            s->dumped_fail = 1;
        }
    }
    return viols;
}

static void vui_dump_tree_stdout(const VuiSession *s) {
    isize cap = KB(256);
    char *buf = (char *)os_mem_alloc((usize)cap);
    if (!buf) return;
    isize n = ui_verify_dump_tree(s->verify, buf, cap);
    vui_write(0, buf, n);
    os_mem_free(buf);
}

static void vui_reset_app(VuiSession *s, i32 w, i32 h, f32 zoom) {
    if (s->app) {
        app_shutdown(s->app);
        os_mem_free(s->app);
    }
    s->app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(s->app);
    vui_seed_fixtures(s->app);
    s->app->zoom = zoom;
    mem_zero(&s->inp, sizeof(s->inp));
    s->inp.mouse_x = -1;
    s->inp.mouse_y = -1;
    s->now_sec = 1.0;
    s->dumped_fail = 0;
    vui_ensure_fb(s, w, h);
}

static i32 vui_run_scenario(VuiSession *s, const char *name, i32 w, i32 h, f32 zoom) {
    s->scenarios_run++;
    vui_reset_app(s, w, h, zoom);
    AppState *app = s->app;
    i32 viols = 0;

    if (cstr_eq(name, "catalog")) {
        app_switch_tab(app, 0);
        app->board_view_mode = BOARD_DISP_CATALOG;
        viols += vui_step_frame(s, name);
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "classic")) {
        app_switch_tab(app, 0);
        app->board_view_mode = BOARD_DISP_CLASSIC;
        app_cur_tab(app)->layout_gen++;
        viols += vui_step_frame(s, name);
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "thread")) {
        app_switch_tab(app, 1);
        viols += vui_step_frame(s, name);
        tab_toggle_inline(app, app_cur_tab(app), 2, 103, 0);
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "gallery")) {
        app_switch_tab(app, 1);
        viols += vui_step_frame(s, name);
        gallery_open(app, app_cur_tab(app), 0, s->now_sec);
        viols += vui_step_frame(s, name);
        s->inp.keys[0].key = OS_KEY_RIGHT;
        s->inp.keys[0].mods = 0;
        s->inp.key_count = 1;
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "quick-reply") || cstr_eq(name, "quick-reply-new")) {
        b32 is_new = cstr_eq(name, "quick-reply-new");
        app_switch_tab(app, is_new ? 0 : 1);
        viols += vui_step_frame(s, name);
        if (is_new) {
            s->inp.keys[0].key = OS_KEY_Q;
            s->inp.key_count = 1;
            viols += vui_step_frame(s, name);
        } else {
            qr_quote_post(app, app_cur_tab(app), 100, s->now_sec);
            qr_quote_post(app, app_cur_tab(app), 101, s->now_sec);
            viols += vui_step_frame(s, name);
            qr_dismiss_warning(app);
            viols += vui_step_frame(s, name);
            mem_zero(&g_vui_qr_ev, sizeof(g_vui_qr_ev));
            g_vui_qr_ev.kind = CHAN_QR_EV_FILE;
            g_vui_qr_ev.ok = 1;
            g_vui_qr_ev.file_size = 512 * 1024;
            cstr_copy_cstr(g_vui_qr_ev.file_path, (isize)sizeof(g_vui_qr_ev.file_path), "/tmp/sample.png");
            cstr_copy_cstr(g_vui_qr_ev.file_name, (isize)sizeof(g_vui_qr_ev.file_name), "sample_upload.png");
            g_vui_qr_ev.preview.w = 64;
            g_vui_qr_ev.preview.h = 48;
            g_vui_qr_ev.preview.pixels = (u32 *)os_mem_alloc(64u * 48u * sizeof(u32));
            if (g_vui_qr_ev.preview.pixels) {
                for (i32 py = 0; py < 48; ++py) {
                    for (i32 px = 0; px < 64; ++px) {
                        u32 r = (u32)(px * 4) & 0xFFu;
                        u32 g = (u32)(py * 5) & 0xFFu;
                        g_vui_qr_ev.preview.pixels[py * 64 + px] = 0xFF000000u | (r << 16) | (g << 8) | 0x90u;
                    }
                }
            }
            g_vui_qr_has_ev = 1;
            viols += vui_step_frame(s, name);

            mem_zero(&g_vui_qr_ev, sizeof(g_vui_qr_ev));
            g_vui_qr_ev.kind = CHAN_QR_EV_CAPTCHA;
            g_vui_qr_ev.ok = 1;
            g_vui_qr_ev.ttl_sec = 118;
            cstr_copy_cstr(g_vui_qr_ev.challenge, (isize)sizeof(g_vui_qr_ev.challenge), "vui_chal");
            g_vui_qr_ev.cap_img.w = 200;
            g_vui_qr_ev.cap_img.h = 64;
            g_vui_qr_ev.cap_img.pixels = (u32 *)os_mem_calloc(200u * 64u, sizeof(u32));
            g_vui_qr_ev.cap_bg.w = 260;
            g_vui_qr_ev.cap_bg.h = 64;
            g_vui_qr_ev.cap_bg.pixels = (u32 *)os_mem_calloc(260u * 64u, sizeof(u32));
            if (g_vui_qr_ev.cap_bg.pixels && g_vui_qr_ev.cap_img.pixels) {
                for (i32 py = 0; py < 64; ++py) {
                    for (i32 px = 0; px < 260; ++px) {
                        u32 stripe = (((px + py) / 10) & 1) ? 0xFFD8DEE9u : 0xFFECEFF4u;
                        g_vui_qr_ev.cap_bg.pixels[py * 260 + px] = stripe;
                    }
                    for (i32 px = 0; px < 200; ++px) {
                        b32 bar = (py >= 16 && py < 48 && ((px / 18) & 1));
                        g_vui_qr_ev.cap_img.pixels[py * 200 + px] = bar ? 0xFF1E222Au : 0x00000000u;
                    }
                }
            }
            g_vui_qr_has_ev = 1;
            viols += vui_step_frame(s, name);
        }
    } else if (cstr_eq(name, "find")) {
        app_switch_tab(app, 1);
        app->find_open = 1;
        app->find_anim = 1.0f;
        app->focus = FOCUS_FILTER;
        textbox_set(&app_cur_tab(app)->filter_box, STR("int"));
        app_cur_tab(app)->pending_find_action = FIND_ACT_QUERY;
        viols += vui_step_frame(s, name);
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "settings")) {
        app_switch_tab(app, 0);
        viols += vui_step_frame(s, name);
        app_toggle_popover(app, app_cur_tab(app), POP_SETTINGS);
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "settings-font")) {
        app_switch_tab(app, 0);
        viols += vui_step_frame(s, name);
        app_toggle_popover(app, app_cur_tab(app), POP_SETTINGS);
        app->settings_sub_open = SETTINGS_SUB_FONT;
        app_ensure_font_families(app);
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "boards")) {
        app_switch_tab(app, 0);
        viols += vui_step_frame(s, name);
        app_toggle_popover(app, app_cur_tab(app), POP_BOARDS);
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "sort")) {
        app_switch_tab(app, 0);
        viols += vui_step_frame(s, name);
        app_toggle_popover(app, app_cur_tab(app), POP_SORT);
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "context")) {
        app_switch_tab(app, 0);
        viols += vui_step_frame(s, name);
        app_open_thread_context_menu(app, 200, 200, "g", 100, STR("https://i.4cdn.org/g/10001.png"),
                                     STR("https://i.4cdn.org/g/10001.png"), STR("arch.png"), 1, 0);
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "updater")) {
        app_switch_tab(app, 0);
        viols += vui_step_frame(s, name);
        app_toggle_popover(app, app_cur_tab(app), POP_UPDATER);
        app->updater_source_open = 1;
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "treemap")) {
        app_switch_tab(app, 0);
        viols += vui_step_frame(s, name);
        ram_treemap_toggle(app, s->now_sec);
        viols += vui_step_frame(s, name);
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "hovercard")) {
        app_switch_tab(app, 1);
        viols += vui_step_frame(s, name);
        app->hover_quote.active = 1;
        app->hover_quote.target_no = 101;
        app->hover_quote.origin_no = 100;
        app->hover_quote.anchor_x = 420;
        app->hover_quote.anchor_y = 260;
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "hover-yt")) {
        app_switch_tab(app, 1);
        viols += vui_step_frame(s, name);
        i32 cx = 0, cy = 0;
        if (ui_verify_find_widget(s->verify, STR("youtu.be"), &cx, &cy, 0)) {
            s->inp.mouse_x = cx;
            s->inp.mouse_y = cy;
        }
        viols += vui_step_frame(s, name);
    } else if (cstr_eq(name, "many-tabs")) {
        app_switch_tab(app, 0);
        for (i32 ti = 0; ti < 12 && app->tab_count < MAX_TABS; ++ti) {
            app_create_tab(app, VIEW_THREAD, "g", 100 + ti, STR("/c11/ Extra Tab"), 0, 0, 0);
        }
        viols += vui_step_frame(s, name);
        viols += vui_step_frame(s, name);
    } else {
        vui_printf(1, "ERR unknown scenario '%s' (try --list-scenarios)\n", name);
        s->failed_scenarios++;
        return 1;
    }

    if (s->dump_tree) vui_dump_tree_stdout(s);
    if (viols > 0) {
        s->failed_scenarios++;
        vui_printf(1, "SCENARIO_FAIL name=%s viewport=%dx%d zoom=%.2f violations=%d\n",
                   name, w, h, (f64)zoom, viols);
    }
    return viols;
}

static i32 vui_run_fuzz(VuiSession *s, i32 steps, u64 seed) {
    if (steps <= 0) return 0;
    if (steps > 2000) steps = 2000;
    vui_reset_app(s, 1280, 720, 1.0f);
    i32 total_viols = vui_step_frame(s, "fuzz_init");
    total_viols += vui_step_frame(s, "fuzz_init");
    u64 rng = seed ? seed : 0xDBCA5E123456789AuLL;
    i32 widgets_hit = 0;

    for (i32 st = 0; st < steps; ++st) {
        rng ^= rng << 13;
        rng ^= rng >> 7;
        rng ^= rng << 17;
        i32 pick = (i32)(rng % 10u);

        if (pick < 6 && s->verify->node_count > 0) {
            i32 inter_slots[512];
            i32 n_inter = 0;
            for (i32 i = 1; i <= s->verify->node_count && n_inter < 512; ++i) {
                const UiWidgetNode *nd = &s->verify->nodes[i];
                if (nd->kind != UI_WK_INTERACTIVE) continue;
                if (nd->clipped_rect.w <= 2 || nd->clipped_rect.h <= 2) continue;
                if (str_contains_nocase(str_from_cstr(nd->id), STR("win_btn:close"))) continue;
                inter_slots[n_inter++] = i;
            }
            if (n_inter > 0) {
                const UiWidgetNode *nd = &s->verify->nodes[inter_slots[(rng >> 8) % (u64)n_inter]];
                s->inp.mouse_x = nd->clipped_rect.x + nd->clipped_rect.w / 2;
                s->inp.mouse_y = nd->clipped_rect.y + nd->clipped_rect.h / 2;
                if (pick < 4) {
                    s->inp.btn_down[OS_MBTN_LEFT] = 1;
                    s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
                    widgets_hit++;
                    i32 v1 = vui_step_frame(s, "fuzz");
                    s->inp.btn_down[OS_MBTN_LEFT] = 0;
                    s->inp.btn_released[OS_MBTN_LEFT] = 1;
                    if (v1 > 0) {
                        vui_printf(1, "FUZZ_FAIL seed=%llu step=%d widget=%s violations=%d\n",
                                   (u64)seed, st, nd->id, v1);
                        return total_viols + v1;
                    }
                }
            }
        } else if (pick < 8) {
            s->inp.scroll_y = (f32)((i32)((rng >> 12) % 5u) - 2);
        } else if (pick == 8) {
            static const OS_Key kKeys[] = { OS_KEY_ESCAPE, OS_KEY_F, OS_KEY_G, OS_KEY_L, OS_KEY_PAGE_DOWN };
            static const u32    kMods[] = { 0, OS_MOD_CTRL, OS_MOD_CTRL, OS_MOD_CTRL, 0 };
            i32 ki = (i32)((rng >> 16) % (u64)countof(kKeys));
            s->inp.keys[0].key = kKeys[ki];
            s->inp.keys[0].mods = kMods[ki];
            s->inp.key_count = 1;
        } else {
            static const i32 kW[] = { 800, 1280, 1920 };
            static const i32 kH[] = { 600, 720, 1080 };
            i32 ri = (i32)((rng >> 16) % (u64)countof(kW));
            vui_ensure_fb(s, kW[ri], kH[ri]);
        }

        i32 fv = vui_step_frame(s, "fuzz");
        if (fv > 0) {
            vui_printf(1, "FUZZ_FAIL seed=%llu step=%d violations=%d\n", (u64)seed, st, fv);
            return total_viols + fv;
        }
    }

    vui_printf(0, "FUZZ_PASS seed=%llu steps=%d widgets_hit=%d max_overdraw=%d\n",
               (u64)seed, steps, widgets_hit, s->verify->max_overdraw_seen);
    return total_viols;
}

static i32 vui_exec_cmds(VuiSession *s, Str cmds_str) {
    i32 total_viols = 0;
    isize pos = 0;
    while (pos < cmds_str.len) {
        isize sep = pos;
        while (sep < cmds_str.len && cmds_str.data[sep] != ';' && cmds_str.data[sep] != '\n') sep++;
        Str line = str_trim(str_slice(cmds_str, pos, sep));
        pos = sep + 1;
        if (line.len <= 0 || line.data[0] == '#') continue;

        /* Split into up to 4 whitespace tokens */
        Str tok[4] = {0};
        i32 nt = 0;
        isize p = 0;
        while (p < line.len && nt < 4) {
            while (p < line.len && (line.data[p] == ' ' || line.data[p] == '\t')) p++;
            if (p >= line.len) break;
            isize st = p;
            if (line.data[p] == '"') {
                st = ++p;
                while (p < line.len && line.data[p] != '"') p++;
                tok[nt++] = str_slice(line, st, p);
                if (p < line.len) p++;
            } else {
                while (p < line.len && line.data[p] != ' ' && line.data[p] != '\t') p++;
                tok[nt++] = str_slice(line, st, p);
            }
        }
        if (nt <= 0) continue;

        if (str_eq(tok[0], STR("step"))) {
            i64 n = 1;
            if (nt >= 2) (void)str_parse_i64(tok[1], &n);
            n = i64_clamp(1, n, 200);
            for (i64 i = 0; i < n; ++i) total_viols += vui_step_frame(s, "cmd");
        } else if (str_eq(tok[0], STR("resize")) && nt >= 3) {
            i64 nw = 1280, nh = 720;
            if (str_parse_i64(tok[1], &nw) && str_parse_i64(tok[2], &nh)) vui_ensure_fb(s, (i32)nw, (i32)nh);
        } else if (str_eq(tok[0], STR("zoom")) && nt >= 2) {
            f64 zv = 1.0;
            if (str_parse_f64(tok[1], &zv)) s->app->zoom = f32_clamp(0.5f, (f32)zv, 3.0f);
        } else if (str_eq(tok[0], STR("view")) && nt >= 2) {
            if (str_eq(tok[1], STR("catalog"))) {
                app_switch_tab(s->app, 0);
                s->app->board_view_mode = BOARD_DISP_CATALOG;
            } else if (str_eq(tok[1], STR("classic"))) {
                app_switch_tab(s->app, 0);
                s->app->board_view_mode = BOARD_DISP_CLASSIC;
            } else if (str_eq(tok[1], STR("thread"))) {
                app_switch_tab(s->app, 1);
            }
        } else if (str_eq(tok[0], STR("popover")) && nt >= 2) {
            ActivePopover pkind = POP_NONE;
            if (str_eq(tok[1], STR("boards"))) pkind = POP_BOARDS;
            else if (str_eq(tok[1], STR("settings"))) pkind = POP_SETTINGS;
            else if (str_eq(tok[1], STR("theme"))) pkind = POP_THEME;
            else if (str_eq(tok[1], STR("sort"))) pkind = POP_SORT;
            else if (str_eq(tok[1], STR("updater"))) pkind = POP_UPDATER;
            if (pkind == POP_NONE) app_close_popover(s->app, app_cur_tab(s->app), 0);
            else app_toggle_popover(s->app, app_cur_tab(s->app), pkind);
        } else if (str_eq(tok[0], STR("move")) && nt >= 3) {
            i64 mx = 0, my = 0;
            if (str_parse_i64(tok[1], &mx) && str_parse_i64(tok[2], &my)) {
                s->inp.mouse_x = (i32)mx;
                s->inp.mouse_y = (i32)my;
            }
        } else if ((str_eq(tok[0], STR("click")) || str_eq(tok[0], STR("rclick")) || str_eq(tok[0], STR("mclick"))) && nt >= 3) {
            i64 mx = 0, my = 0;
            if (str_parse_i64(tok[1], &mx) && str_parse_i64(tok[2], &my)) {
                OS_MouseBtn mb = str_eq(tok[0], STR("rclick")) ? OS_MBTN_RIGHT : (str_eq(tok[0], STR("mclick")) ? OS_MBTN_MIDDLE : OS_MBTN_LEFT);
                s->inp.mouse_x = (i32)mx;
                s->inp.mouse_y = (i32)my;
                s->inp.btn_down[mb] = 1;
                s->inp.btn_pressed[mb] = 1;
                total_viols += vui_step_frame(s, "click");
                s->inp.btn_down[mb] = 0;
                s->inp.btn_released[mb] = 1;
                total_viols += vui_step_frame(s, "click");
            }
        } else if ((str_eq(tok[0], STR("click-widget")) || str_eq(tok[0], STR("hover-widget"))) && nt >= 2) {
            i32 cx = 0, cy = 0;
            if (!ui_verify_find_widget(s->verify, tok[1], &cx, &cy, 0)) {
                vui_printf(1, "ERR widget not found: '%.*s'\n", (i32)tok[1].len, tok[1].cdata);
                return total_viols + 1;
            }
            s->inp.mouse_x = cx;
            s->inp.mouse_y = cy;
            if (str_eq(tok[0], STR("click-widget"))) {
                s->inp.btn_down[OS_MBTN_LEFT] = 1;
                s->inp.btn_pressed[OS_MBTN_LEFT] = 1;
                total_viols += vui_step_frame(s, "click_widget");
                s->inp.btn_down[OS_MBTN_LEFT] = 0;
                s->inp.btn_released[OS_MBTN_LEFT] = 1;
            }
            total_viols += vui_step_frame(s, "widget_act");
        } else if (str_eq(tok[0], STR("wheel")) && nt >= 2) {
            f64 dy = 0.0;
            if (str_parse_f64(tok[1], &dy)) s->inp.scroll_y = (f32)dy;
        } else if (str_eq(tok[0], STR("key")) && nt >= 2) {
            OS_Key k = OS_KEY_NONE;
            u32 mods = 0;
            if (str_eq(tok[1], STR("esc"))) k = OS_KEY_ESCAPE;
            else if (str_eq(tok[1], STR("enter"))) k = OS_KEY_RETURN;
            else if (str_eq(tok[1], STR("tab"))) k = OS_KEY_TAB;
            else if (str_eq(tok[1], STR("g"))) k = OS_KEY_G;
            else if (str_eq(tok[1], STR("q"))) k = OS_KEY_Q;
            else if (str_eq(tok[1], STR("left"))) k = OS_KEY_LEFT;
            else if (str_eq(tok[1], STR("right"))) k = OS_KEY_RIGHT;
            else if (str_eq(tok[1], STR("s"))) k = OS_KEY_S;
            else if (str_eq(tok[1], STR("h"))) k = OS_KEY_H;
            else if (str_eq(tok[1], STR("f"))) k = OS_KEY_F;
            else if (str_eq(tok[1], STR("space"))) k = OS_KEY_SPACE;
            else if (str_eq(tok[1], STR("ctrl+f"))) {
                k = OS_KEY_F;
                mods = OS_MOD_CTRL;
            } else if (str_eq(tok[1], STR("ctrl+g"))) {
                k = OS_KEY_G;
                mods = OS_MOD_CTRL;
            } else if (str_eq(tok[1], STR("ctrl+l"))) {
                k = OS_KEY_L;
                mods = OS_MOD_CTRL;
            } else if (str_eq(tok[1], STR("ctrl+t"))) {
                k = OS_KEY_T;
                mods = OS_MOD_CTRL;
            } else if (str_eq(tok[1], STR("ctrl+w"))) {
                k = OS_KEY_W;
                mods = OS_MOD_CTRL;
            }
            if (k != OS_KEY_NONE) {
                s->inp.keys[0].key = k;
                s->inp.keys[0].mods = mods;
                s->inp.key_count = 1;
            }
        } else if (str_eq(tok[0], STR("type")) && nt >= 2) {
            isize n = isize_min(tok[1].len, (isize)sizeof(s->inp.text_utf8));
            mem_copy(s->inp.text_utf8, tok[1].data, (usize)n);
            s->inp.text_len = n;
        } else if (str_eq(tok[0], STR("dump-tree"))) {
            vui_dump_tree_stdout(s);
        } else if (str_eq(tok[0], STR("dump-png")) && nt >= 2) {
            char dir[256], pfx[64];
            cstr_copy(dir, (isize)sizeof(dir), tok[1]);
            if (nt >= 3) cstr_copy(pfx, (isize)sizeof(pfx), tok[2]);
            else cstr_fmt(pfx, (isize)sizeof(pfx), "snap_f%d", s->verify->frames_checked);
            if (ui_verify_dump_debug_bundle(s->verify, s->fb, dir, pfx)) {
                vui_printf(0, "DUMPED dir=%s prefix=%s\n", dir, pfx);
            } else {
                vui_printf(1, "ERR failed to dump PNG bundle to %s\n", dir);
            }
        } else {
            vui_printf(1, "ERR unknown QA command: '%.*s'\n", (i32)tok[0].len, tok[0].cdata);
            return total_viols + 1;
        }
    }
    return total_viols;
}

static void vui_print_help(const char *argv0) {
    vui_printf(0,
        "Usage: %s [options]\n"
        "Headless Widget-Tree & G-Buffer UI Verifier for ChanDesk.\n\n"
        "Options:\n"
        "  --scenario <name|all>    Run named scenario or full validation suite (default: all + fuzz)\n"
        "  --list-scenarios         Print available built-in scenarios\n"
        "  --width <W> --height <H> Viewport size for single scenario / --cmds (default: 1280x720)\n"
        "  --zoom <Z>               UI scale factor (default: 1.0)\n"
        "  --fuzz <steps>           Run deterministic widget-tree fuzzer (default: 60 in full suite)\n"
        "  --seed <N>               Fuzzer RNG seed (default: 1)\n"
        "  --cmds '<script>'        Run interactive QA verbs (step, view, popover, click-widget, dump-tree, dump-png)\n"
        "  --script <file>          Load QA verbs from a file\n"
        "  --dump-tree              Print widget tree after running\n"
        "  --dump-on-fail <dir>     Write frame/widgets/overdraw PNGs + tree.txt on first violation\n"
        "  --allow-overdraw <N>     Set max pixel overdraw limit (default: 20)\n"
        "  --self-test              Run verifier self-tests only\n"
        "  -h, --help               Show this help\n",
        argv0);
}

#if defined(__SANITIZE_ADDRESS__)
const char *__lsan_default_suppressions(void) {
    /* System libfontconfig retains global caches until process exit (FcFini is unsafe in dlopen). */
    return "leak:libfontconfig\n";
}
#endif

int main(int argc, char **argv) {
    static const char *const kAllScenarios[] = {
        "catalog", "classic", "thread", "gallery", "quick-reply", "quick-reply-new", "find",
        "settings", "settings-font", "boards", "sort",
        "context", "updater", "treemap", "hovercard", "hover-yt", "many-tabs",
    };

    /* Isolate config/cache paths so headless verification never touches user config/session */
    char vui_cfg[128];
    char vui_cache[128];
    cstr_fmt(vui_cfg, (isize)sizeof(vui_cfg), "/tmp/chandesk_vui_cfg_%d", (i32)getpid());
    cstr_fmt(vui_cache, (isize)sizeof(vui_cache), "/tmp/chandesk_vui_cache_%d", (i32)getpid());
    setenv("XDG_CONFIG_HOME", vui_cfg, 1);
    setenv("XDG_CACHE_HOME", vui_cache, 1);

    const char *scenario = 0;
    const char *cmds_arg = 0;
    const char *script_path = 0;
    const char *dump_fail_dir = 0;
    i32 width = 1280;
    i32 height = 720;
    f32 zoom = 1.0f;
    i32 fuzz_steps = -1;
    u64 fuzz_seed = 1;
    i32 max_overdraw = UIV_DEF_MAX_OVERDRAW;
    b32 dump_tree = 0;
    b32 self_test_only = 0;

    for (i32 i = 1; i < argc; ++i) {
        const char *a = argv[i];
        if (cstr_eq(a, "-h") || cstr_eq(a, "--help")) {
            vui_print_help(argv[0]);
            return 0;
        } else if (cstr_eq(a, "--list-scenarios")) {
            for (isize k = 0; k < countof(kAllScenarios); ++k) vui_printf(0, "%s\n", kAllScenarios[k]);
            return 0;
        } else if (cstr_eq(a, "--scenario") && i + 1 < argc) {
            scenario = argv[++i];
        } else if (cstr_eq(a, "--width") && i + 1 < argc) {
            i64 v = 0;
            if (str_parse_i64(str_from_cstr(argv[++i]), &v)) width = (i32)v;
        } else if (cstr_eq(a, "--height") && i + 1 < argc) {
            i64 v = 0;
            if (str_parse_i64(str_from_cstr(argv[++i]), &v)) height = (i32)v;
        } else if (cstr_eq(a, "--zoom") && i + 1 < argc) {
            f64 v = 1.0;
            if (str_parse_f64(str_from_cstr(argv[++i]), &v)) zoom = (f32)v;
        } else if (cstr_eq(a, "--fuzz") && i + 1 < argc) {
            i64 v = 0;
            if (str_parse_i64(str_from_cstr(argv[++i]), &v)) fuzz_steps = (i32)v;
        } else if (cstr_eq(a, "--seed") && i + 1 < argc) {
            i64 v = 1;
            if (str_parse_i64(str_from_cstr(argv[++i]), &v)) fuzz_seed = (u64)v;
        } else if (cstr_eq(a, "--cmds") && i + 1 < argc) {
            cmds_arg = argv[++i];
        } else if (cstr_eq(a, "--script") && i + 1 < argc) {
            script_path = argv[++i];
        } else if (cstr_eq(a, "--dump-tree")) {
            dump_tree = 1;
        } else if (cstr_eq(a, "--self-test")) {
            self_test_only = 1;
        } else if (cstr_eq(a, "--dump-on-fail") && i + 1 < argc) {
            dump_fail_dir = argv[++i];
        } else if (cstr_eq(a, "--allow-overdraw") && i + 1 < argc) {
            i64 v = UIV_DEF_MAX_OVERDRAW;
            if (str_parse_i64(str_from_cstr(argv[++i]), &v)) max_overdraw = (i32)v;
        } else {
            vui_printf(1, "ERR unknown option '%s' (try --help)\n", a);
            return 2;
        }
    }

    char exe_dir[PATH_CAP];
    exe_dir[0] = 0;
    os_get_app_dir(OS_DIR_EXE, "chandesk", exe_dir, (isize)sizeof(exe_dir));
    os_font_init(exe_dir);

    if (self_test_only) {
        i32 sf = vui_run_self_tests();
        os_font_shutdown();
        os_scratch_release();
        return sf == 0 ? 0 : 1;
    }

    VuiSession sess = {0};
    sess.verify = ui_verify_create();
    if (!sess.verify) {
        vui_printf(1, "ERR failed to allocate UiVerify\n");
        return 1;
    }
    sess.verify->max_overdraw = max_overdraw;
    chan_ui_verify_register_app(sess.verify);
    sess.dump_tree = dump_tree;
    sess.dump_on_fail_dir = dump_fail_dir;

    i32 rc_viols = 0;
    if (cmds_arg || script_path) {
        vui_reset_app(&sess, width, height, zoom);
        if (scenario && !cstr_eq(scenario, "all")) {
            rc_viols += vui_run_scenario(&sess, scenario, width, height, zoom);
        } else {
            rc_viols += vui_step_frame(&sess, "init");
        }
        if (cmds_arg) rc_viols += vui_exec_cmds(&sess, str_from_cstr(cmds_arg));
        if (script_path) {
            u8 *sdata = 0;
            isize slen = 0;
            if (!os_fs_read_file(script_path, KB(256), &sdata, &slen) || !sdata) {
                vui_printf(1, "ERR failed to read script '%s'\n", script_path);
                rc_viols++;
            } else {
                rc_viols += vui_exec_cmds(&sess, str_make((const char *)sdata, slen));
                os_mem_free(sdata);
            }
        }
        if (dump_tree && !scenario) vui_dump_tree_stdout(&sess);
    } else if (scenario && !cstr_eq(scenario, "all")) {
        rc_viols += vui_run_scenario(&sess, scenario, width, height, zoom);
        if (fuzz_steps > 0) rc_viols += vui_run_fuzz(&sess, fuzz_steps, fuzz_seed);
    } else {
        /* Full default validation suite: self-tests + all scenarios + narrow + HiDPI + deterministic fuzzer */
        rc_viols += vui_run_self_tests();
        for (isize k = 0; k < countof(kAllScenarios); ++k) {
            rc_viols += vui_run_scenario(&sess, kAllScenarios[k], 1280, 720, 1.0f);
        }
        rc_viols += vui_run_scenario(&sess, "catalog",   800,  600,  1.0f);
        rc_viols += vui_run_scenario(&sess, "thread",    800,  600,  1.0f);
        rc_viols += vui_run_scenario(&sess, "gallery",     800,  600,  1.0f);
        rc_viols += vui_run_scenario(&sess, "quick-reply", 800,  600,  1.0f);
        rc_viols += vui_run_scenario(&sess, "settings",    800,  600,  1.0f);
        rc_viols += vui_run_scenario(&sess, "many-tabs",   800,  600,  1.0f);
        rc_viols += vui_run_scenario(&sess, "catalog",     1920, 1080, 1.5f);
        rc_viols += vui_run_scenario(&sess, "thread",      1920, 1080, 1.5f);
        rc_viols += vui_run_scenario(&sess, "gallery",     1920, 1080, 1.5f);
        rc_viols += vui_run_scenario(&sess, "quick-reply", 1920, 1080, 1.5f);
        rc_viols += vui_run_scenario(&sess, "settings", 1920, 1080, 1.5f);

        i32 fsteps = (fuzz_steps >= 0) ? fuzz_steps : 60;
        if (fsteps > 0) rc_viols += vui_run_fuzz(&sess, fsteps, fuzz_seed);
    }

    b32 pass = (rc_viols == 0 && sess.verify->total_violations == 0 && sess.verify->frames_checked > 0);
    vui_printf(0, "UI_VERIFY_SUMMARY scenarios=%d frames=%d widgets=%d max_overdraw=%d violations=%d status=%s\n",
               sess.scenarios_run, sess.verify->frames_checked, sess.verify->total_widgets_seen,
               sess.verify->max_overdraw_seen, sess.verify->total_violations, pass ? "PASS" : "FAIL");

    if (sess.app) {
        app_shutdown(sess.app);
        os_mem_free(sess.app);
    }
    os_mem_free(sess.fb);
    ui_verify_destroy(sess.verify);
    os_font_shutdown();
    os_scratch_release();
    return pass ? 0 : 1;
}
