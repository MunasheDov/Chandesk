/* Headless core tests: Linux sanitizers and CRT-free Windows. */
#include "base/base.h"
#include "app/chan_types.h"
#include "app/chan_parse.h"
#include "app/chan_ui.h"
#include "app/chan_internal.h"
#include "app/chan_api.h"

#ifdef _WIN32
#include <windows.h>

__attribute__((used, optimize("no-tree-loop-distribute-patterns")))
void *memcpy(void *dst, const void *src, usize n) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    for (usize i = 0; i < n; ++i) d[i] = s[i];
    return dst;
}

__attribute__((used, optimize("no-tree-loop-distribute-patterns")))
void *memset(void *dst, i32 v, usize n) {
    u8 *d = (u8 *)dst;
    for (usize i = 0; i < n; ++i) d[i] = (u8)v;
    return dst;
}

__attribute__((used, optimize("no-tree-loop-distribute-patterns")))
void *memmove(void *dst, const void *src, usize n) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    if (d < s) {
        for (usize i = 0; i < n; ++i) d[i] = s[i];
    } else if (d > s) {
        for (usize i = n; i > 0; --i) d[i - 1] = s[i - 1];
    }
    return dst;
}

__attribute__((used, optimize("no-tree-loop-distribute-patterns")))
i32 memcmp(const void *a, const void *b, usize n) {
    const u8 *x = (const u8 *)a;
    const u8 *y = (const u8 *)b;
    for (usize i = 0; i < n; ++i) {
        if (x[i] != y[i]) return (i32)x[i] - (i32)y[i];
    }
    return 0;
}

__attribute__((naked, used))
void ___chkstk_ms(void) {
    __asm__ volatile(
        "pushq %%rcx\n\t"
        "pushq %%rax\n\t"
        "cmpq  $0x1000, %%rax\n\t"
        "lea   24(%%rsp), %%rcx\n\t"
        "jb    2f\n\t"
        "1:\n\t"
        "subq  $0x1000, %%rcx\n\t"
        "orq   $0, (%%rcx)\n\t"
        "subq  $0x1000, %%rax\n\t"
        "cmpq  $0x1000, %%rax\n\t"
        "ja    1b\n\t"
        "2:\n\t"
        "subq  %%rax, %%rcx\n\t"
        "orq   $0, (%%rcx)\n\t"
        "popq  %%rax\n\t"
        "popq  %%rcx\n\t"
        "ret\n\t"
        :::
    );
}

void *os_mem_alloc(usize size) { return HeapAlloc(GetProcessHeap(), 0, size ? size : 1); }

void *os_mem_calloc(usize count, usize elem_size) {
    usize total = count * elem_size;
    return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, total ? total : 1);
}

void *os_mem_realloc(void *ptr, usize size) {
    if (!ptr) return os_mem_alloc(size);
    return HeapReAlloc(GetProcessHeap(), 0, ptr, size ? size : 1);
}

void os_mem_free(void *ptr) {
    if (ptr) HeapFree(GetProcessHeap(), 0, ptr);
}

static void test_write_stream(b32 is_err, const char *s, isize n) {
    HANDLE h = GetStdHandle(is_err ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    DWORD w = 0;
    if (h && h != INVALID_HANDLE_VALUE && n > 0) WriteFile(h, s, (DWORD)n, &w, 0);
}
#else
#include <stdlib.h>
#include <unistd.h>

void *os_mem_alloc(usize size) { return malloc(size ? size : 1); }
void *os_mem_calloc(usize count, usize elem_size) { return calloc(count ? count : 1, elem_size ? elem_size : 1); }
void *os_mem_realloc(void *ptr, usize size) { return realloc(ptr, size ? size : 1); }
void  os_mem_free(void *ptr) { free(ptr); }

static void test_write_stream(b32 is_err, const char *s, isize n) {
    if (n > 0) {
        isize r = write(is_err ? 2 : 1, s, (usize)n);
        (void)r;
    }
}
#endif

static void test_log(b32 is_err, const char *fmt, ...) BASE_PRINTF(2, 3);
static void test_log(b32 is_err, const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    isize n = cstr_vfmt(buf, (isize)sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) test_write_stream(is_err, buf, isize_min(n, (isize)sizeof(buf) - 1));
}

static i32 g_tests_run = 0;
static i32 g_tests_failed = 0;

#define CHECK(cond) do { \
    g_tests_run++; \
    if (!(cond)) { \
        test_log(1, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_tests_failed++; \
    } \
} while (0)

#include "app/test_mocks.h"
#include "app/test_base.h"
#include "app/test_state.h"
#include "app/test_extra.h"
#include "app/test_board_ui.h"
#include "app/test_http_retry.h"
#include "app/test_net.h"
#include "app/test_ram_treemap.h"
#include "app/test_updater.h"
#include "app/test_codeblock.h"
#include "app/test_gallery.h"
#include "app/test_qr.h"
static void test_comment_html_parser(void) {
    Arena a = arena_create(KB(128));
    Str html = STR(
        "<a href=\"#p100\" class=\"quotelink\">&gt;&gt;100</a><br>"
        "<span class=\"quote\">&gt;be me</span><br>"
        "Check https://example.com/foo<wbr>.bar, and <s>secret text</s><br>"
        "<span class=\"deadlink\">&gt;&gt;999</span> "
        "<a href=\"/v/thread/555#p556\" class=\"quotelink\">&gt;&gt;&gt;/v/556</a> "
        "<pre class=\"prettyprint\">int x = 1;</pre>");

    CommentToken *toks = 0;
    isize n = 0;
    parse_comment_tokens(&a, html, STR("g"), 100, &toks, &n);
    CHECK(n > 0);

    b32 saw_ql = 0, saw_quote = 0, saw_url = 0, saw_spoiler = 0, saw_dead = 0, saw_cross = 0, saw_code = 0;
    for (isize i = 0; i < n; ++i) {
        if (toks[i].kind == TOK_QUOTELINK) {
            saw_ql = 1;
            CHECK(toks[i].target_no == 100);
            CHECK(str_eq(toks[i].text, STR(">>100 (OP)")));
        }
        if (toks[i].kind == TOK_QUOTE) {
            saw_quote = 1;
            CHECK(str_eq(toks[i].text, STR(">be me")));
        }
        if (toks[i].kind == TOK_URL) {
            saw_url = 1;
            CHECK(str_eq(toks[i].url, STR("https://example.com/foo.bar")));
        }
        if (toks[i].kind == TOK_SPOILER) {
            saw_spoiler = 1;
            CHECK(toks[i].spoiler_id > 0);
            CHECK(str_eq(toks[i].text, STR("secret text")));
        }
        if (toks[i].kind == TOK_DEADLINK) {
            saw_dead = 1;
        }
        if (toks[i].kind == TOK_CROSSLINK) {
            saw_cross = 1;
            CHECK(str_eq(toks[i].target_board, STR("v")));
            CHECK(toks[i].target_thread == 555);
            CHECK(toks[i].target_no == 556);
            CHECK(str_eq(toks[i].text, STR(">>>/v/556  (Cross-thread)")));
        }
        if (toks[i].kind == TOK_CODE) {
            saw_code = 1;
            CHECK(str_eq(toks[i].text, STR("int x = 1;")));
        }
    }
    CHECK(saw_ql && saw_quote && saw_url && saw_spoiler && saw_dead && saw_cross && saw_code);
    arena_destroy(&a);
}

static void test_thread_json_and_backlinks(void) {
    Str json = STR(
        "{\"posts\":["
        "{\"no\":100,\"resto\":0,\"time\":1000,\"now\":\"12/27/26\",\"sub\":\"Test Sub\",\"com\":\"OP text\",\"tim\":999,\"filename\":\"pic\",\"ext\":\".jpg\",\"fsize\":20480,\"w\":800,\"h\":600,\"tn_w\":250,\"tn_h\":187},"
        "{\"no\":101,\"resto\":100,\"time\":1005,\"now\":\"12/27/26\",\"com\":\"<a href=\\\"#p100\\\" class=\\\"quotelink\\\">&gt;&gt;100</a> hello\"},"
        "{\"no\":102,\"resto\":100,\"time\":1010,\"now\":\"12/27/26\",\"com\":\"<a href=\\\"#p100\\\" class=\\\"quotelink\\\">&gt;&gt;100</a> <a href=\\\"#p101\\\" class=\\\"quotelink\\\">&gt;&gt;101</a> reply\"}"
        "]}");

    ThreadData td = {0};
    td.arena = arena_create(KB(256));
    CHECK(boundary_parse_thread_json(&td, STR("g"), 100, json));
    CHECK(td.post_count == 3);
    const Post *p100 = thread_find_post(&td, 100);
    const Post *p101 = thread_find_post(&td, 101);
    CHECK(p100 != 0 && p101 != 0);
    CHECK(post_is_op(p100) && post_has_media(p100));
    CHECK(str_eq(p100->sub, STR("Test Sub")));
    CHECK(p100->backlink_count == 2);
    CHECK(p100->backlinks[0] == 101 && p100->backlinks[1] == 102);
    CHECK(p101->backlink_count == 1 && p101->backlinks[0] == 102);
    arena_destroy(&td.arena);
}

static void test_catalog_and_boards_json(void) {
    Arena a = arena_create(KB(128));
    Str bjson = STR("{\"boards\":[{\"board\":\"g\",\"title\":\"Technology\",\"ws_board\":1},{\"board\":\"b\",\"title\":\"Random\",\"ws_board\":0}]}");
    Board *boards = 0;
    isize nb = boundary_parse_boards_json(&a, bjson, &boards);
    CHECK(nb == 2);
    CHECK(str_eq(boards[0].code, STR("g")) && boards[0].ws_board == 1);
    CHECK(str_eq(boards[1].code, STR("b")) && boards[1].ws_board == 0);
    arena_destroy(&a);

    CatalogData cat = {0};
    cat.arena = arena_create(KB(256));
    Str cjson = STR("[{\"page\":1,\"threads\":[{\"no\":500,\"resto\":0,\"time\":1,\"now\":\"01/01\",\"sub\":\"S1\",\"com\":\"Hello<br>world\",\"replies\":42,\"images\":10}]}]");
    CHECK(boundary_parse_catalog_json(&cat, STR("g"), cjson));
    CHECK(cat.thread_count == 1);
    CHECK(cat.threads[0].replies == 42 && cat.threads[0].images == 10);
    CHECK(str_eq(cat.threads[0].teaser, STR("Hello world")));
    arena_destroy(&cat.arena);
}

static void test_smooth_scroll_and_canvas(void) {
    ScrollState sc = {0};
    sc.target_y = 400.0f;
    i32 steps = 0;
    while (smooth_scroll_step(&sc, 1000.0f, 0.016f, 1) && steps < 200) steps++;
    CHECK(steps > 3 && steps < 100);
    CHECK(f32_abs(sc.cur_y - 400.0f) < 0.5f);

    /* Non-smooth snaps immediately */
    sc.target_y = 800.0f;
    CHECK(smooth_scroll_step(&sc, 1000.0f, 0.016f, 0) == 0);
    CHECK(f32_abs(sc.cur_y - 800.0f) < 0.01f);

    /* Wheel direction check: positive scroll_y (wheel down) scrolls DOWN (+target_y), negative scrolls UP */
    AppState *wapp = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(wapp);
    OS_Input winp = {0};
    winp.mouse_x = 100;
    winp.mouse_y = 100;
    winp.scroll_y = 1.0f;
    UiStyle wstyle = theme_to_ui_style(app_theme(wapp));
    ChanUi wui = {
        .app = wapp, .th = app_theme(wapp),
        .f = { .inp = &winp, .style = &wstyle, .scale = wapp->zoom, .dt = 0.016f, .allow_input = 1 },
    };
    ScrollState wsc = {0};
    wsc.cur_y = 200.0f;
    wsc.target_y = 200.0f;
    chan_handle_scroll(&wui, &wsc, rect_make(0, 0, 800, 600), 2000.0f, 0, 0, 0);
    CHECK(wsc.target_y > 250.0f);
    f32 after_down = wsc.target_y;
    winp.scroll_y = -1.0f;
    chan_handle_scroll(&wui, &wsc, rect_make(0, 0, 800, 600), 2000.0f, 0, 0, 0);
    CHECK(wsc.target_y < after_down - 50.0f);
    app_shutdown(wapp);
    os_mem_free(wapp);

    /* Software canvas clipping & rect fill sanity */
    u32 pixels[64 * 64];
    SwCanvas c = {0};
    canvas_init(&c, pixels, 64, 64);
    canvas_clear(&c, rgb_hex(0x1D1F21));
    CHECK(pixels[0] == 0xFF1D1F21u);
    draw_rect_fill(&c, rect_make(10, 10, 20, 20), rgb_hex(0x6F9EC4));
    CHECK(pixels[15 * 64 + 15] == 0xFF6F9EC4u);
    CHECK(pixels[5 * 64 + 5] == 0xFF1D1F21u);
}

static void test_session_persistence_and_settings(void) {
    g_mock_config_len = 0;
    g_mock_config[0] = 0;

    /* 1. Fresh init: show_video_type defaults to OFF (0) */
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    CHECK(app->show_video_type == 0);
    CHECK(app->tab_count == 1);
    CHECK(app->active_tab == 0);

    /* Populate tab 0 (/tv/ catalog) with scroll=640.5 and sort_mode=SORT_REPLIES */
    app->tabs[0].history_len = 1;
    app->tabs[0].history_idx = 0;
    mem_zero(&app->tabs[0].history[0], sizeof(app->tabs[0].history[0]));
    app->tabs[0].history[0].kind = VIEW_CATALOG;
    cstr_copy(app->tabs[0].history[0].board, (isize)sizeof(app->tabs[0].history[0].board), STR("tv"));
    app->tabs[0].sort_mode = SORT_REPLIES;
    app->tabs[0].scroll.cur_y = 640.5f;
    app->tabs[0].scroll.target_y = 640.5f;
    app->tabs[0].has_pending_restore_scroll = 0;
    app->tabs[0].fetch_state = TAB_FETCH_IDLE;

    /* Add tab 1 (/g/ thread with pipes, quotes & backslashes in title, scroll=1850.0, plus back history!) */
    app->tab_count = 2;
    mem_zero(&app->tabs[1], sizeof(app->tabs[1]));
    app->tabs[1].used = 1;
    app->tabs[1].tab_id = ++app->next_tab_id;
    app->tabs[1].history_len = 2;
    app->tabs[1].history_idx = 1;
    app->tabs[1].history[0].kind = VIEW_CATALOG;
    cstr_copy(app->tabs[1].history[0].board, (isize)sizeof(app->tabs[1].history[0].board), STR("g"));
    app->tabs[1].history[0].scroll_y = 320.0f;
    app->tabs[1].history[1].kind = VIEW_THREAD;
    cstr_copy(app->tabs[1].history[1].board, (isize)sizeof(app->tabs[1].history[1].board), STR("g"));
    app->tabs[1].history[1].thread_no = 110721640;
    cstr_copy(app->tabs[1].history[1].title, (isize)sizeof(app->tabs[1].history[1].title),
              STR("Test | \"Quoted\" \\ Thread"));
    app->tabs[1].scroll.cur_y = 1850.0f;
    app->tabs[1].scroll.target_y = 1850.0f;
    app->tabs[1].has_pending_restore_scroll = 0;
    app->tabs[1].fetch_state = TAB_FETCH_IDLE;
    app->active_tab = 1;
    app->show_video_type = 1;

    app_shutdown(app);
    os_mem_free(app);
    CHECK(g_mock_config_len > 50);
    /* Verify INI format (zero JSON in our config!) */
    Str cfg_str = str_make(g_mock_config, g_mock_config_len);
    CHECK(str_contains_nocase(cfg_str, STR("[settings]")));
    CHECK(str_contains_nocase(cfg_str, STR("[tab.0]")));
    CHECK(str_contains_nocase(cfg_str, STR("[tab.1]")));
    CHECK(g_mock_config[0] != '{');

    /* 2. Restart: verify tabs, active tab, history, title, sort_mode, scroll offsets, and show_video_type! */
    AppState *app2 = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app2);
    CHECK(app2->show_video_type == 1);
    CHECK(app2->tab_count == 2);
    CHECK(app2->active_tab == 1);
    CHECK(app2->tabs[0].sort_mode == SORT_REPLIES);
    CHECK(app2->tabs[0].history_len == 1);
    CHECK(str_eq(str_from_cstr(app2->tabs[0].history[0].board), STR("tv")));
    CHECK(f32_abs(app2->tabs[0].pending_restore_scroll - 640.5f) < 0.2f);
    CHECK(app2->tabs[0].has_pending_restore_scroll == 1);
    CHECK(app2->tabs[0].fetch_state == TAB_FETCH_DEFERRED); /* inactive tab lazy-fetched */

    CHECK(app2->tabs[1].history_len == 2);
    CHECK(app2->tabs[1].history_idx == 1);
    CHECK(app2->tabs[1].history[1].kind == VIEW_THREAD);
    CHECK(app2->tabs[1].history[1].thread_no == 110721640);
    CHECK(str_eq(str_from_cstr(app2->tabs[1].history[1].title), STR("Test | \"Quoted\" \\ Thread")));
    CHECK(f32_abs(app2->tabs[1].pending_restore_scroll - 1850.0f) < 0.2f);
    CHECK(f32_abs(app2->tabs[1].history[0].scroll_y - 320.0f) < 0.2f);
    CHECK(app2->tabs[1].fetch_state != TAB_FETCH_DEFERRED); /* active tab fetched immediately */

    /* 3. Shut down immediately WITHOUT ever visiting tab 0: verify tab 0's scroll_y=640.5 is NOT wiped! */
    app_shutdown(app2);
    os_mem_free(app2);

    AppState *app3 = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app3);
    CHECK(app3->tab_count == 2);
    CHECK(f32_abs(app3->tabs[0].pending_restore_scroll - 640.5f) < 0.2f);
    CHECK(f32_abs(app3->tabs[1].pending_restore_scroll - 1850.0f) < 0.2f);
    app_shutdown(app3);
    os_mem_free(app3);
}

static void test_sort_dropdown_and_hovercard(void) {
    g_mock_config_len = 0;
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);

    /* Give /tv/ a long board title so Sort: sits well past x=320! */
    app->boards_arena = arena_create(KB(4));
    app->boards = arena_push(&app->boards_arena, Board, 1);
    Board btv = { STR("tv"), STR("Television & Film"), 1 };
    app->boards[0] = btv;
    app->board_count = 1;
    cstr_copy(app->tabs[0].history[0].board, (isize)sizeof(app->tabs[0].history[0].board), STR("tv"));

    /* Seed a catalog for /tv/ */
    CatalogData *cat = app_alloc_catalog_slot(app, "tv");
    cat->arena = arena_create(KB(256));
    Str cjson = STR(
        "[{\"page\":1,\"threads\":["
        "{\"no\":10,\"resto\":0,\"time\":100,\"now\":\"01/01\",\"sub\":\"A\",\"com\":\"One\",\"replies\":5,\"images\":1,\"last_modified\":100},"
        "{\"no\":20,\"resto\":0,\"time\":200,\"now\":\"01/01\",\"sub\":\"B\",\"com\":\"Two\",\"replies\":99,\"images\":20,\"last_modified\":200}"
        "]}]");
    CHECK(boundary_parse_catalog_json(cat, STR("tv"), cjson));
    cat->fetched_at = 1.0;

    i32 W = 1280;
    i32 H = 720;
    u32 *fb = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    SwCanvas canvas = {0};
    OS_Input inp = {0};
    inp.win_w = W;
    inp.win_h = H;
    inp.focused = 1;
    inp.mouse_in_window = 1;

    /* Frame 1: ACTUALLY CLICK the far-right Settings gear button on a single ButtonPress frame */
    const ThemePalette *th = &kThemes[0];
    u32 border_px = 0xFF000000u | ((u32)th->bar_border.r << 16) | ((u32)th->bar_border.g << 8) | (u32)th->bar_border.b;
    i32 nav_w = 26;
    i32 settings_btn_x = W - 6 - nav_w;
    i32 top_h = (i32)app->tw.top_bar_h;
    i32 tabs_h = (i32)app->tw.tab_bar_h;
    i32 nav_bot = tabs_h + top_h;
    inp.mouse_x = settings_btn_x + 13;
    inp.mouse_y = tabs_h + 14;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&canvas, fb, W, H);
    b32 nr_settings = app_update_and_render(app, &inp, &canvas, 0.96);
    CHECK(app->popover == POP_SETTINGS);
    CHECK(nr_settings == 1);
    i32 sp_x = i32_clamp(6, settings_btn_x + nav_w - 270, i32_max(6, W - 270 - 6));
    CHECK(fb[(nav_bot + 2) * W + sp_x + 10] == border_px);            /* top border of Settings popover */
    CHECK(fb[(nav_bot + 2 + 436 - 1) * W + sp_x + 10] == border_px);  /* bottom border of Settings popover */

    /* Verify whole-UI scale at 150% zoom (chrome bars + Settings popover all scale proportionally!) */
    app->zoom = 1.5f;
    app->popover = POP_SETTINGS;
    app->popover = POP_NONE;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.btn_down[OS_MBTN_LEFT] = 0;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 0.97);
    i32 s_top = (i32)(app->tw.top_bar_h * 1.5f + 0.5f);
    i32 s_tabs = (i32)(app->tw.tab_bar_h * 1.5f + 0.5f);
    i32 s_stat = (i32)(app->tw.status_bar_h * 1.5f + 0.5f);
    CHECK(fb[(s_tabs - 1) * W + W - 8] == border_px);               /* tab bar bottom border */
    CHECK(fb[(s_tabs + s_top - 1) * W + 10] == border_px);          /* nav bar bottom border */
    CHECK(fb[(H - s_stat) * W + 10] == border_px);                  /* status bar top border */

    /* Click scaled Settings gear button at 1.5x and confirm scaled popover opens on frame 1! */
    i32 s_gap_l = (i32)(6.0f * 1.5f + 0.5f);
    i32 s_set_w = (i32)(26.0f * 1.5f + 0.5f);
    i32 s_set_x = W - s_gap_l - s_set_w;
    inp.mouse_x = s_set_x + 16;
    inp.mouse_y = s_tabs + 24;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 0.975);
    CHECK(app->popover == POP_SETTINGS);
    i32 s_pw = (i32)(270.0f * 1.5f + 0.5f);
    i32 s_px = i32_clamp(6, s_set_x + s_set_w - s_pw, i32_max(6, W - s_pw - 6));
    CHECK(fb[(s_tabs + s_top + 2) * W + s_px + 10] == border_px);

    /* Restore 1.0x for subsequent checks */
    app->zoom = 1.0f;
    app->popover = POP_NONE;
    app->settings_sub_open = SETTINGS_SUB_NONE;
    inp.btn_down[OS_MBTN_LEFT] = 0;

    /* Verify hovercard renders cleanly with border intact for 1-backlink post, long-subject OP, and image post! */
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    Str tjson = STR(
        "{\"posts\":["
        "{\"no\":100,\"resto\":0,\"time\":1000,\"now\":\"12/27/26(Sun)16:00:00\","
        "\"sub\":\"/tv/ - Very Long Television And Film Discussion General Thread Subject That Should Wrap Cleanly\","
        "\"com\":\"OP comment with a long paragraph to test wrapping and hovercard bounds cleanly.\","
        "\"tim\":999,\"filename\":\"very_long_filename_for_testing_truncation_in_hovercard\",\"ext\":\".jpg\",\"fsize\":20480,\"w\":800,\"h\":600,\"tn_w\":250,\"tn_h\":187},"
        "{\"no\":101,\"resto\":100,\"time\":1005,\"now\":\"12/27/26(Sun)16:01:00\","
        "\"com\":\"<a href=\\\"#p100\\\" class=\\\"quotelink\\\">&gt;&gt;100</a> Short reply with 1 backlink\"},"
        "{\"no\":102,\"resto\":100,\"time\":1010,\"now\":\"12/27/26(Sun)16:02:00\","
        "\"com\":\"<a href=\\\"#p101\\\" class=\\\"quotelink\\\">&gt;&gt;101</a> replying to 101\"}"
        "]}");
    app->tabs[0].thread.arena = arena_create(KB(256));
    CHECK(boundary_parse_thread_json(&app->tabs[0].thread, STR("tv"), 100, tjson));
    app->tabs[0].has_thread = 1;

    /* Render hovercard for 1-backlink post 101 and OP 100 at multiple anchors */
    i64 targets[2] = { 101, 100 };
    for (i32 ti = 0; ti < 2; ++ti) {
        canvas_init(&canvas, fb, W, H);
        canvas_clear(&canvas, rgb_hex(0x1D1F21));
        app->hover_quote.active = 1;
        app->hover_quote.target_no = targets[ti];
        app->hover_quote.origin_no = 102;
        app->hover_quote.anchor_x = W - 40;
        app->hover_quote.anchor_y = 350;
        b32 rd = 0;
        draw_quote_hovercard(app, &app->tabs[0], &canvas, rect_make(0, 0, W, H), &inp, 1.1, &rd);
        i32 bpx_cnt = 0;
        for (i32 i = 0; i < W * H; ++i) {
            if (fb[i] == 0xFF000000u) bpx_cnt++;
        }
        CHECK(bpx_cnt > 400);
    }

    os_mem_free(fb);
    app_shutdown(app);
    os_mem_free(app);
}

static void test_media_context_menu_and_embeds(void) {
    /* 1. URL embed classification (images, gifs, videos, YouTube, X.com, non-embeddables) */
    char id[64];
    b32 is_gif = 0;
    CHECK(classify_embed_url(STR("https://i.imgur.com/abc123.png"), id, &is_gif) == EMBED_IMAGE && !is_gif);
    CHECK(classify_embed_url(STR("https://files.catbox.moe/dance.GIF?v=2"), id, &is_gif) == EMBED_IMAGE && is_gif);
    CHECK(classify_embed_url(STR("https://pbs.twimg.com/media/FooBar?format=jpg&name=large"), id, &is_gif) == EMBED_IMAGE);
    CHECK(classify_embed_url(STR("https://files.catbox.moe/clip.mp4#t=2"), id, &is_gif) == EMBED_VIDEO);
    CHECK(classify_embed_url(STR("https://example.com/demo.webm"), id, &is_gif) == EMBED_VIDEO);
    CHECK(classify_embed_url(STR("https://www.youtube.com/watch?v=dQw4w9WgXcQ&t=42s"), id, &is_gif) == EMBED_YOUTUBE &&
          str_eq(str_from_cstr(id), STR("dQw4w9WgXcQ")));
    CHECK(classify_embed_url(STR("https://youtu.be/dQw4w9WgXcQ?si=xyz"), id, &is_gif) == EMBED_YOUTUBE &&
          str_eq(str_from_cstr(id), STR("dQw4w9WgXcQ")));
    CHECK(classify_embed_url(STR("https://youtube.com/shorts/abcdefghijk"), id, &is_gif) == EMBED_YOUTUBE &&
          str_eq(str_from_cstr(id), STR("abcdefghijk")));
    CHECK(classify_embed_url(STR("https://x.com/jack/status/20"), id, &is_gif) == EMBED_X &&
          str_eq(str_from_cstr(id), STR("20")));
    CHECK(classify_embed_url(STR("https://twitter.com/NASA/status/1546590290988740609?s=20"), id, &is_gif) == EMBED_X &&
          str_eq(str_from_cstr(id), STR("1546590290988740609")));
    CHECK(classify_embed_url(STR("https://boards.4chan.org/g/thread/12345"), id, &is_gif) == EMBED_NONE);
    CHECK(classify_embed_url(STR("https://example.com/article.html"), id, &is_gif) == EMBED_NONE);

    /* 1b. Unified 4chan URL / crosslink / shorthand reference parser */
    {
        Str rb = STR_EMPTY;
        i64 rt = 0;
        i64 rp = 0;
        CHECK(parse_4chan_ref(STR("https://boards.4chan.org/g/thread/12345#p67890"), 0, &rb, &rt, &rp) &&
              str_eq(rb, STR("g")) && rt == 12345 && rp == 67890);
        CHECK(parse_4chan_ref(STR("/v/thread/555#p556"), 0, &rb, &rt, &rp) &&
              str_eq(rb, STR("v")) && rt == 555 && rp == 556);
        CHECK(parse_4chan_ref(STR("g/99999"), 1, &rb, &rt, &rp) &&
              str_eq(rb, STR("g")) && rt == 99999 && rp == 99999);
        CHECK(parse_4chan_ref(STR("/tv/"), 1, &rb, &rt, &rp) &&
              str_eq(rb, STR("tv")) && rt == 0 && rp == 0);
        CHECK(!parse_4chan_ref(STR("https://example.com/g/thread/123"), 0, &rb, &rt, &rp));
    }

    /* 2. YouTube oEmbed & FxTwitter boundary JSON converters */
    Arena a = arena_create(KB(64));
    EmbedMeta ym = {0};
    Str yjson = STR(
        "{\"title\":\"Cool Video\",\"author_name\":\"Creator\","
        "\"thumbnail_url\":\"https://i.ytimg.com/vi/dQw4w9WgXcQ/hqdefault.jpg\","
        "\"thumbnail_width\":480,\"thumbnail_height\":360}");
    CHECK(boundary_parse_youtube_oembed_json(&a, yjson, &ym));
    CHECK(str_eq(str_from_cstr(ym.title), STR("Cool Video")));
    CHECK(str_eq(str_from_cstr(ym.author), STR("Creator")));
    CHECK(ym.media_w == 480 && ym.media_h == 360);

    EmbedMeta xm = {0};
    Str xjson = STR(
        "{\"code\":200,\"tweet\":{\"text\":\"Hello from X!\",\"created_at\":\"Tue Mar 21\","
        "\"replies\":10,\"retweets\":20,\"likes\":300,"
        "\"author\":{\"name\":\"Jack\",\"screen_name\":\"jack\"},"
        "\"media\":{\"photos\":[{\"url\":\"https://pbs.twimg.com/media/test.jpg\",\"width\":1200,\"height\":800}]}}}");
    CHECK(boundary_parse_fxtwitter_json(&a, xjson, &xm));
    CHECK(str_eq(str_from_cstr(xm.author), STR("Jack")));
    CHECK(str_eq(str_from_cstr(xm.handle), STR("jack")));
    CHECK(str_eq(str_from_cstr(xm.body_text), STR("Hello from X!")));
    CHECK(xm.replies == 10 && xm.retweets == 20 && xm.likes == 300);
    CHECK(!xm.media_is_video && str_eq(str_from_cstr(xm.media_url), STR("https://pbs.twimg.com/media/test.jpg")) &&
          xm.media_w == 1200);

    EmbedMeta xvm = {0};
    Str xvjson = STR(
        "{\"code\":200,\"tweet\":{\"text\":\"Vid post\",\"author\":{\"name\":\"A\",\"screen_name\":\"a\"},"
        "\"media\":{\"videos\":[{\"url\":\"https://video.twimg.com/v.mp4\","
        "\"thumbnail_url\":\"https://pbs.twimg.com/t.jpg\",\"width\":1280,\"height\":720}]}}}");
    CHECK(boundary_parse_fxtwitter_json(&a, xvjson, &xvm));
    CHECK(xvm.media_is_video && str_eq(str_from_cstr(xvm.media_url), STR("https://video.twimg.com/v.mp4")) &&
          xvm.media_w == 1280);

    /* 3. UTF-8 safe truncation in cstr_copy (never splits multibyte em-dash) */
    char tbuf[12];
    Str utf8_s = STR("ChanDesk \xE2\x80\x94 /g/");
    isize tn = cstr_copy(tbuf, (isize)sizeof(tbuf), utf8_s);
    CHECK(tn == 9 && str_eq(str_from_cstr(tbuf), STR("ChanDesk ")));
    arena_destroy(&a);

    /* 4. Right-click context menu on catalog media & Copy image / Copy link actions */
    g_mock_config_len = 0;
    g_last_clip_text[0] = 0;
    g_last_clip_media_url[0] = 0;
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    CatalogData *cat = app_alloc_catalog_slot(app, "g");
    cat->arena = arena_create(KB(256));
    Str cjson = STR(
        "[{\"page\":1,\"threads\":[{\"no\":500,\"resto\":0,\"time\":1,\"now\":\"01/01\",\"sub\":\"S1\","
        "\"com\":\"Hello\",\"tim\":123456,\"filename\":\"anim\",\"ext\":\".gif\",\"w\":400,\"h\":300,"
        "\"tn_w\":200,\"tn_h\":150,\"replies\":1,\"images\":1}]}]");
    CHECK(boundary_parse_catalog_json(cat, STR("g"), cjson));
    cat->fetched_at = 1.0;

    i32 W = 1280;
    i32 H = 720;
    u32 *fb = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    SwCanvas canvas = {0};
    OS_Input inp = {0};
    inp.win_w = W;
    inp.win_h = H;
    inp.focused = 1;
    inp.mouse_in_window = 1;

    /* Right-click on first catalog thumbnail (centered in card 0) */
    i32 content_y = (i32)app->tw.tab_bar_h + (i32)app->tw.top_bar_h;
    inp.mouse_x = 110;
    inp.mouse_y = content_y + 70;
    inp.btn_down[OS_MBTN_RIGHT] = 1;
    inp.btn_pressed[OS_MBTN_RIGHT] = 1;
    canvas_init(&canvas, fb, W, H);
    b32 nr = app_update_and_render(app, &inp, &canvas, 1.0);
    CHECK(app->popover == POP_CONTEXT);
    CHECK(nr == 1);
    CHECK(app->ctx_menu.can_copy_image == 1 && app->ctx_menu.is_gif == 1);

    /* Click item 3 ("Copy GIF") inside catalog thread+media context menu */
    inp.btn_down[OS_MBTN_RIGHT] = 0;
    inp.btn_pressed[OS_MBTN_RIGHT] = 0;
    inp.mouse_x = app->ctx_menu.x + 30;
    inp.mouse_y = app->ctx_menu.y + 4 + 3 * 21 + 10;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.05);
    CHECK(app->popover == POP_NONE);
    CHECK(str_eq(str_from_cstr(g_last_clip_media_url), STR("https://i.4cdn.org/g/123456.gif")));

    /* Right-click again and click item 2 ("Copy thread link") */
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.mouse_x = 110;
    inp.mouse_y = content_y + 70;
    inp.btn_down[OS_MBTN_RIGHT] = 1;
    inp.btn_pressed[OS_MBTN_RIGHT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.1);
    CHECK(app->popover == POP_CONTEXT);
    CHECK(app->ctx_menu.kind == CTX_KIND_THREAD);

    inp.btn_down[OS_MBTN_RIGHT] = 0;
    inp.btn_pressed[OS_MBTN_RIGHT] = 0;
    inp.mouse_x = app->ctx_menu.x + 30;
    inp.mouse_y = app->ctx_menu.y + 4 + 2 * 21 + 10;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.15);
    CHECK(app->popover == POP_NONE);
    CHECK(str_eq(str_from_cstr(g_last_clip_text), STR("https://boards.4chan.org/g/thread/500")));

    /* 5. External link [Embed] / [Unembed] flow in a thread post */
    Str tjson = STR(
        "{\"posts\":[{\"no\":700,\"resto\":0,\"time\":1000,\"now\":\"12/28/26\","
        "\"com\":\"Watch https://youtu.be/dQw4w9WgXcQ and https://x.com/jack/status/20\"}]}");
    app->tabs[0].history[0].kind = VIEW_THREAD;
    app->tabs[0].history[0].thread_no = 700;
    app->tabs[0].thread.arena = arena_create(KB(256));
    CHECK(boundary_parse_thread_json(&app->tabs[0].thread, STR("g"), 700, tjson));
    app->tabs[0].has_thread = 1;
    app->tabs[0].layout_gen++;

    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.2);
    i32 h_before = app->tabs[0].post_heights[0];
    CHECK(h_before > 30);

    /* Find the YouTube token and verify toggling embed increases post height, then unembedding restores it! */
    isize yt_tok = -1;
    for (isize ti = 0; ti < app->tabs[0].thread.posts[0].token_count; ++ti) {
        if (app->tabs[0].thread.posts[0].tokens[ti].kind == TOK_URL &&
            classify_embed_url(app->tabs[0].thread.posts[0].tokens[ti].url, 0, 0) == EMBED_YOUTUBE) {
            yt_tok = ti;
            break;
        }
    }
    CHECK(yt_tok >= 0);

    i32 op_com_x0 = 8 + 10 + 32;
    i32 url_w = os_text_width(OS_FONT_REGULAR, 13, STR("Watch https://youtu.be/dQw4w9WgXcQ"));
    inp.mouse_x = op_com_x0 + url_w + 14;
    inp.mouse_y = content_y + 6 + 6 + 20 + 8 + 8;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.25);

    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.3);
    CHECK(app->embeds[0].used == 1 && app->embeds[0].kind == EMBED_YOUTUBE);
    CHECK(app->tabs[0].post_heights[0] > h_before + 200);

    /* Click [Unembed] at the same coordinates to collapse cleanly */
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.35);
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.4);
    CHECK(app->embeds[0].used == 0);
    CHECK(app->tabs[0].post_heights[0] == h_before);

    /* 6. Hovering a YouTube link shows hovercard with cached oEmbed title/author; clicking opens browser */
    g_last_opened_url[0] = 0;
    inp.mouse_x = op_com_x0 + os_text_width(OS_FONT_REGULAR, 13, STR("Watch ")) + 20;
    inp.mouse_y = content_y + 6 + 6 + 20 + 8 + 8;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.42);
    CHECK(app->hover_yt.active == 1 && cstr_eq(app->hover_yt.video_id, "dQw4w9WgXcQ"));
    CHECK(cstr_eq(app->hover_yt.thumb_url, "https://i.ytimg.com/vi/dQw4w9WgXcQ/mqdefault.jpg"));
    CHECK(app->yt_meta_cache[0].used && app->yt_meta_cache[0].state == EMBED_META_LOADING && app->yt_meta_cache[0].req_id != 0);
    ChanHttpResult yt_res = {0};
    yt_res.kind = CHAN_HTTP_EMBED_YOUTUBE;
    yt_res.req_id = app->yt_meta_cache[0].req_id;
    yt_res.status_code = HTTP_OK;
    yt_res.parsed_ok = 1;
    cstr_copy_cstr(yt_res.embed_meta.title, (isize)sizeof(yt_res.embed_meta.title), "Never Gonna Give You Up");
    cstr_copy_cstr(yt_res.embed_meta.author, (isize)sizeof(yt_res.embed_meta.author), "Rick Astley");
    CHECK(chan_yt_meta_on_http_result(app, &yt_res) == 1);
    CHECK(app->yt_meta_cache[0].state == EMBED_META_READY && cstr_eq(app->yt_meta_cache[0].author, "Rick Astley"));
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.45);
    CHECK(str_eq(str_from_cstr(g_last_opened_url), STR("https://youtu.be/dQw4w9WgXcQ")));
    inp.mouse_x = 1;
    inp.mouse_y = 1;
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.46);
    CHECK(app->hover_yt.active == 0 && app->yt_meta_cache[0].state == EMBED_META_READY);

    /* 7. Time delta formatting & post datetime hover tooltip */
    Arena ta = arena_create(KB(16));
    CHECK(str_eq(format_time_delta(&ta, 1000, 1000), STR("just now")));
    CHECK(str_eq(format_time_delta(&ta, 1001, 1000), STR("1 second ago")));
    CHECK(str_eq(format_time_delta(&ta, 1042, 1000), STR("42 seconds ago")));
    CHECK(str_eq(format_time_delta(&ta, 1060, 1000), STR("1 minute ago")));
    CHECK(str_eq(format_time_delta(&ta, 1900, 1000), STR("15 minutes ago")));
    CHECK(str_eq(format_time_delta(&ta, 4600, 1000), STR("1 hour ago")));
    CHECK(str_eq(format_time_delta(&ta, 19000, 1000), STR("5 hours ago")));
    CHECK(str_eq(format_time_delta(&ta, 1000 + 86400 + 10, 1000), STR("yesterday")));
    CHECK(str_eq(format_time_delta(&ta, 1000 + 3 * 86400 + 10, 1000), STR("3 days ago")));
    CHECK(str_eq(format_time_delta(&ta, 1000 + 35 * 86400, 1000), STR("1 month ago")));
    CHECK(str_eq(format_time_delta(&ta, 1000 + 400 * 86400, 1000), STR("1 year ago")));
    arena_destroy(&ta);

    /* Hover post 700's datetime ("12/28/26", time=1000) with mock unix time = 1000 + 900 -> "15 minutes ago" */
    g_mock_unix_time = 1000 + 900;
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    i32 now_x = 8 + 10 + os_text_width(OS_FONT_BOLD, 13, STR("Anonymous")) + 6 + 10;
    inp.mouse_x = now_x;
    inp.mouse_y = content_y + 6 + 6 + 8;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.5);
    CHECK(app->hover_tooltip.active == 1);
    CHECK(str_eq(str_from_cstr(app->hover_tooltip.text), STR("15 minutes ago")));

    /* 8. Live preview on Theme sub-menu inside Settings (hover previews live, Escape reverts!) */
    i32 gear_x = W - 6 - 26;
    i32 nav_bot = (i32)app->tw.tab_bar_h + (i32)app->tw.top_bar_h;
    inp.mouse_x = gear_x + 13;
    inp.mouse_y = (i32)app->tw.tab_bar_h + 14;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.55);
    CHECK(app->popover == POP_SETTINGS && app->theme_id == THEME_TOMORROW);
    CHECK(g_mock_frame_is_dark == 1 && g_mock_bg_rgb == 0x1D1F21u && g_mock_frame_border_rgb == 0x373B41u);

    i32 sp_x = i32_clamp(6, gear_x + 26 - 270, i32_max(6, W - 270 - 6));
    i32 pop_y = nav_bot + 2;
    i32 dd_x = sp_x + 270 - 12 - 136;
    inp.mouse_x = dd_x + 20;
    inp.mouse_y = pop_y + 8 + 20 + 10;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.58);
    CHECK(app->settings_sub_open == SETTINGS_SUB_THEME);

    i32 th_sub_x = dd_x;
    i32 th_sub_y = pop_y + 8 + 20 + 22 + 2;
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.mouse_x = th_sub_x + 20;
    inp.mouse_y = th_sub_y + 4 + 23 + 5;
    canvas_init(&canvas, fb, W, H);
    b32 nr_prev = app_update_and_render(app, &inp, &canvas, 1.6);
    CHECK(app->theme_id == THEME_YOTSUBA_B && nr_prev == 1);
    CHECK(g_mock_frame_is_dark == 0 && g_mock_bg_rgb == 0xEEF2FFu && g_mock_frame_border_rgb == 0xB7C5D9u);

    /* Press Escape -> reverts live preview back to THEME_TOMORROW! */
    OS_KeyEvent esc_ev = { OS_KEY_ESCAPE, 0 };
    inp.keys[0] = esc_ev;
    inp.key_count = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.65);
    inp.key_count = 0;
    CHECK(app->settings_sub_open == SETTINGS_SUB_NONE && app->theme_id == THEME_TOMORROW);
    CHECK(g_mock_frame_is_dark == 1 && g_mock_bg_rgb == 0x1D1F21u);
    app->popover = POP_NONE;

    /* 9. Ctrl+G opens Boards dropdown & Enter picks topmost matching board */
    app->boards_arena = arena_create(KB(4));
    app->boards = arena_push(&app->boards_arena, Board, 3);
    app->boards[0] = (Board){ STR("a"), STR("Anime & Manga"), 1 };
    app->boards[1] = (Board){ STR("g"), STR("Technology"), 1 };
    app->boards[2] = (Board){ STR("tv"), STR("Television & Film"), 1 };
    app->board_count = 3;

    inp.keys[0] = (OS_KeyEvent){ OS_KEY_G, OS_MOD_CTRL };
    inp.key_count = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.70);
    inp.key_count = 0;
    CHECK(app->popover == POP_BOARDS && app->focus == FOCUS_BOARD_SEARCH);

    /* Immediate Enter picks topmost board ("a") */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_RETURN, 0 };
    inp.key_count = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.75);
    inp.key_count = 0;
    CHECK(app->popover == POP_NONE && app->focus == FOCUS_NONE);
    CHECK(cstr_eq(tab_cur_entry_c(app_cur_tab(app))->board, "a"));

    /* Ctrl+G, type "g", Enter -> exact code match /g/ ranks above /a/ ("Manga") */
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_G, OS_MOD_CTRL };
    inp.key_count = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.80);
    inp.key_count = 0;
    inp.text_utf8[0] = 'g';
    inp.text_len = 1;
    inp.keys[0] = (OS_KeyEvent){ OS_KEY_RETURN, 0 };
    inp.key_count = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.85);
    inp.text_len = 0;
    inp.key_count = 0;
    CHECK(app->popover == POP_NONE && cstr_eq(tab_cur_entry_c(app_cur_tab(app))->board, "g"));

    os_mem_free(fb);
    app_shutdown(app);
    os_mem_free(app);
}

static void test_multiclick_selection(void) {
    /* 1. Word & line expansion helpers */
    Str sample = STR("fast vector engine\nsecond line here");
    isize lo = 0, hi = 0;
    str_expand_word_at(sample, 7, &lo, &hi); /* inside "vector" */
    CHECK(str_eq(str_slice(sample, lo, hi), STR("vector")));
    str_expand_line_at(sample, 7, &lo, &hi);
    CHECK(str_eq(str_slice(sample, lo, hi), STR("fast vector engine")));
    str_expand_line_at(sample, 22, &lo, &hi);
    CHECK(str_eq(str_slice(sample, lo, hi), STR("second line here")));

    /* 2. Comment 1x char -> 2x word + word-drag -> 3x line + line-drag -> 4x char */
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);
    Str tjson = STR("{\"posts\":[{\"no\":900,\"resto\":0,\"time\":1,\"now\":\"01/01\",\"com\":\"fast vector engine<br>second line here\"}]}");
    app->tabs[0].thread.arena = arena_create(KB(64));
    CHECK(boundary_parse_thread_json(&app->tabs[0].thread, STR("g"), 900, tjson));
    app->tabs[0].has_thread = 1;
    const Post *p = &app->tabs[0].thread.posts[0];

    /* Click 1: char at idx 7 */
    chan_selection_press(app, p, 1, 7, 100, 100, 0, 1.00);
    chan_selection_drag(app, p, 7, 0);
    CHECK(app->selection.click_count == 1 && app->selection.state == SEL_IDLE);

    /* Click 2 within 450ms: word "vector" [5..11], then drag forward onto "engine" -> "vector engine" */
    chan_selection_press(app, p, 1, 7, 101, 100, 0, 1.20);
    CHECK(app->selection.click_count == 2 && app->selection.granularity == SEL_GRAN_WORD);
    CHECK(str_eq(extract_selected_comment_text(&app->frame, p, app->selection.start_idx, app->selection.end_idx), STR("vector")));
    chan_selection_drag(app, p, 14, 1);
    CHECK(str_eq(extract_selected_comment_text(&app->frame, p, app->selection.start_idx, app->selection.end_idx), STR("vector engine")));
    /* Drag backward onto "fast" -> "fast vector" */
    chan_selection_drag(app, p, 2, 1);
    CHECK(str_eq(extract_selected_comment_text(&app->frame, p, app->selection.start_idx, app->selection.end_idx), STR("fast vector")));
    chan_selection_drag(app, p, 2, 0);
    CHECK(app->selection.state == SEL_ACTIVE);

    /* Click 3 within 450ms: entire line 1 "fast vector engine", drag down to line 2 -> both lines */
    chan_selection_press(app, p, 1, 7, 101, 101, 0, 1.40);
    CHECK(app->selection.click_count == 3 && app->selection.granularity == SEL_GRAN_LINE);
    CHECK(str_eq(extract_selected_comment_text(&app->frame, p, app->selection.start_idx, app->selection.end_idx), STR("fast vector engine")));
    chan_selection_drag(app, p, 24, 1);
    CHECK(str_eq(extract_selected_comment_text(&app->frame, p, app->selection.start_idx, app->selection.end_idx), STR("fast vector engine\nsecond line here")));
    chan_selection_drag(app, p, 24, 0);

    /* Click 4 wraps back to 1 (char) */
    chan_selection_press(app, p, 1, 7, 101, 101, 0, 1.60);
    CHECK(app->selection.click_count == 1 && app->selection.granularity == SEL_GRAN_CHAR);

    /* 3. TextBox double-click word + triple-click select all */
    TextBox tb = {0};
    textbox_set(&tb, STR("alpha beta gamma"));
    u32 *px_buf = (u32 *)os_mem_calloc(400u * 40u, sizeof(u32));
    SwCanvas cv = {0};
    canvas_init(&cv, px_buf, 400, 40);
    UiStyle st = theme_to_ui_style(&kThemes[0]);
    OS_Input inp = {0};
    inp.focused = 1;
    inp.mouse_in_window = 1;
    inp.mouse_x = 6 + os_text_width(OS_FONT_REGULAR, 13, STR("alpha be"));
    inp.mouse_y = 15;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    UiFrame uf = { &cv, &inp, &st, 1.0f, 0.016f, 1, 0, 0 };
    g_mock_now_sec = 2.00;
    ui_textbox(&uf, rect_make(0, 0, 380, 30), &tb, STR_EMPTY, 1);
    CHECK(tb.click_count == 1 && !tb.has_sel);
    g_mock_now_sec = 2.20;
    ui_textbox(&uf, rect_make(0, 0, 380, 30), &tb, STR_EMPTY, 1);
    CHECK(tb.click_count == 2 && textbox_sel_range(&tb, &lo, &hi) && str_eq(str_slice(textbox_str(&tb), lo, hi), STR("beta")));
    g_mock_now_sec = 2.40;
    ui_textbox(&uf, rect_make(0, 0, 380, 30), &tb, STR_EMPTY, 1);
    CHECK(tb.click_count == 3 && textbox_sel_range(&tb, &lo, &hi) && lo == 0 && hi == tb.len);

    os_mem_free(px_buf);
    app_shutdown(app);
    os_mem_free(app);
}
static i32 run_all_tests(void) {
    test_arena_and_str();
    test_scratch_arena_pair();
    test_chunked_arena_lifecycle();
    test_generated_containers();
    test_os_loop_pacing();
    test_draw_simd_accuracy();
    test_gif_and_bmp_codecs();
    test_json_boundary_all_fields_and_fuzz();
    test_comment_html_parser();
    test_thread_json_and_backlinks();
    test_catalog_and_boards_json();
    test_smooth_scroll_and_canvas();
    test_session_persistence_and_settings();
    test_sort_dropdown_and_hovercard();
    test_media_context_menu_and_embeds();
    test_address_bar_and_link_copying();
    test_app_state_space_navigation_and_interactions();
    test_startup_scheduling_and_prefetch();
    test_explicit_state_machines();
    test_tab_drag_placement_regions();
    test_window_placement_and_fullscreen();
    test_custom_chrome_fitts_law();
    test_middle_click_autoscroll();
    test_selection_context_menu();
    test_multiclick_selection();
    test_cross_thread_links_and_hovercard();
    test_selection_clear_on_outside_click();
    test_large_image_bounds_and_fit();
    test_embed_evict_owner_layout_gen();
    test_settings_quick_boards_and_find_overlay();
    test_font_rendering_and_screen_detection();
    test_ram_treemap();
    test_updater_changelog();
    test_hovercard_mouse_tracking_and_offsets();
    test_rect_cut_primitives();
    test_main_bar_home_sort_and_classic_view();
    test_http_retry();
    test_net_policy();
    test_aggressive_thumb_prefetch();
    test_chrome_dirty_overlap_cleanup();
    test_url_cache_path();
    test_syntax_lang_detection_and_tokens();
    test_syntax_power_of_ten_adversarial();
    test_codeblock_parse_render_select_copy();
    test_gallery_mode();
    test_quick_reply();
    os_scratch_release();
    test_log(0, "Core tests: %d assertions, %d failed\n", g_tests_run, g_tests_failed);
    return g_tests_failed == 0 ? 0 : 1;
}
#ifdef _WIN32
void mainCRTStartup(void) { ExitProcess((UINT)run_all_tests()); }
#else
int main(void) { return run_all_tests(); }
#endif
