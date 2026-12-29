/*
 * Core Module: Popovers, Hover Tooltip, and Top-Level Frame Orchestrator (app_update_and_render).
 * Pure C11, zero JSON, zero libc, zero OS headers.
 */

#include "base/base_prof.h"
#include "app/chan_internal.h"

enum {
    POP_PAD_MIN         = 2,
    POP_ROW_MIN_H       = 18,
    POP_SET_PAD_X_MIN   = 6,
    POP_SET_PAD_Y_MIN   = 6,
    POP_SET_HDR_MIN     = 16,
    POP_SET_CHK_MIN_H   = 16,
    POP_SET_CHK1_MIN    = 18,
    POP_SET_CHK2_MIN    = 20,
    POP_SET_SPD_MIN     = 14,
    POP_SET_SLD_MIN     = 18,
    POP_SET_BTN_MIN_H   = 18,
    POP_SET_BTN_MIN_S   = 22,
    POP_SET_DIV_MIN     = 5,
    POP_BOARDS_MIN_W    = 180,
    POP_BOARDS_MIN_H    = 200,
    POP_BOARDS_MIN_CL   = 120,
    POP_BOARDS_GAP_MIN  = 16,
    POP_SET_MIN_W       = 180,
    POP_SET_BOT_PAD     = 10,
    POP_THEME_MIN_W     = 84,
    POP_SORT_MIN_W      = 96,
    POP_CTX_MIN_W       = 110,
    POP_CTX_ITEMS_FULL  = 4,
    POP_CTX_ITEMS_BASE  = 3,
    POP_CTX_ITEMS_MAX   = 6,
    POP_UPD_MIN_W       = 260,
    POP_UPD_MIN_H       = 140,
    POP_UPD_BTN_MIN_W   = 76,
    POP_UPD_BOT_GAP     = 4,
    POP_BYTES_PER_KB    = 1024,
    POP_CLAMP_MARGIN    = 6,
    POP_EDGE_PAD        = 12,
    POP_SHADOW_ALPHA    = 115,
    POP_TIP_ALPHA       = 100,
    POP_SEARCH_MIN_H    = 18,
    POP_SEARCH_GAP_MIN  = 4,
    POP_SB_MIN_W        = 5,
    POP_LIST_MIN_SZ     = 40,
    POP_ROW_MIN_SZ      = 16,
    POP_ROW_PAD_MIN     = 3,
    POP_BOARD_CAP       = 16,
    POP_TIP_MIN_Y_OFF   = 3,
    POP_TIP_BELOW_MIN   = 14,
    POP_CLIP_MSG_CAP    = 128,
    POP_CONTENT_MIN_H   = 60,
    POP_VIEWPORT_MIN_W  = 100,
    POP_SBAR_MIN_W      = 8,
    POP_TOP_MIN_H       = 22,
    POP_TAB_MIN_H       = 20,
    POP_TOOL_MIN_H      = 22,
    POP_STATUS_MIN_H    = 18,
};

static const f32 POP_PAD_DP         = 4.0f;
static const f32 POP_TH_ROW_DP      = 28.0f;
static const f32 POP_SORT_ROW_DP    = 26.0f;
static const f32 POP_SET_PAD_X_DP   = 12.0f;
static const f32 POP_SET_PAD_Y_DP   = 10.0f;
static const f32 POP_SET_HDR_DP     = 24.0f;
static const f32 POP_SET_CHK_H_DP   = 22.0f;
static const f32 POP_SET_CHK1_DP    = 26.0f;
static const f32 POP_SET_CHK2_DP    = 28.0f;
static const f32 POP_SET_SPD_DP     = 20.0f;
static const f32 POP_SET_SLD_DP     = 26.0f;
static const f32 POP_SET_BTN_H_DP   = 24.0f;
static const f32 POP_SET_BTN_S_DP   = 32.0f;
static const f32 POP_SET_DIV_DP     = 8.0f;
static const f32 POP_BOARDS_W_DP    = 290.0f;
static const f32 POP_BOARDS_H_DP    = 420.0f;
static const f32 POP_BOARDS_GAP_DP  = 32.0f;
static const f32 POP_SET_W_DP       = 270.0f;
static const f32 POP_THEME_W_DP     = 126.0f;
static const f32 POP_SORT_W_DP      = 150.0f;
static const f32 POP_CTX_W_DP       = 168.0f;
static const f32 POP_UPD_W_DP       = 360.0f;
static const f32 POP_UPD_H_DP       = 186.0f;
static const f32 POP_UPD_BTN_W_DP   = 112.0f;
static const f32 POP_SHADOW_DP      = 3.0f;
static const f32 POP_SPD_SNAP       = 20.0f;
static const f32 POP_EPS_TINY       = 0.001f;
static const f32 POP_BOARD_PAD_DP   = 8.0f;
static const f32 POP_SEARCH_H_DP    = 24.0f;
static const f32 POP_LIST_GAP_DP    = 6.0f;
static const f32 POP_SB_W_DP        = 8.0f;
static const f32 POP_ROW_H_DP       = 24.0f;
static const f32 POP_WHEEL_STEP_DP  = 64.0f;
static const f32 POP_ROW_PAD_DP     = 6.0f;
static const f32 POP_TIP_PAD_X_DP   = 8.0f;
static const f32 POP_TIP_PAD_Y_DP   = 4.0f;
static const f32 POP_TIP_Y_OFF_DP   = 6.0f;
static const f32 POP_TIP_BELOW_DP   = 22.0f;
static const f32 POP_DT_MIN         = 0.001f;
static const f32 POP_DT_MAX         = 0.05f;
static const f32 POP_DT_DEFAULT     = 0.016667f;
static const f64 POP_MS_PER_SEC     = 1000.0;

typedef i32 CtxAct;
enum {
    CTX_COPY_IMG = 1,
    CTX_COPY_LINK,
    CTX_OPEN,
    CTX_SAVE,
    CTX_OPEN_NEW_TAB,
    CTX_HIDE_THREAD,
    CTX_ADDR_COPY,
    CTX_ADDR_PASTE,
    CTX_ADDR_PASTE_GO,
    CTX_SEL_COPY,
    CTX_SEL_SEARCH,
};

static i32 board_filter_tier(const AppState *app, const Board *b, Str q) {
    if (app->sfw_only && !b->ws_board) return -1;
    if (q.len == 0) return 0;
    if (str_eq_nocase(b->code, q)) return 0;
    if (str_starts_with_nocase(b->code, q)) return 1;
    if (str_contains_nocase(b->code, q) || str_contains_nocase(b->title, q)) return 2;
    return -1;
}

static const Board *find_top_matching_board(const AppState *app) {
    Str q = str_trim(textbox_str(&app->board_search_box));
    i32 max_tier = q.len > 0 ? 2 : 0;
    for (i32 tier = 0; tier <= max_tier; ++tier) {
        for (isize i = 0; i < app->board_count; ++i) {
            if (board_filter_tier(app, &app->boards[i], q) == tier) {
                return &app->boards[i];
            }
        }
    }
    return 0;
}

void draw_popovers(ChanUi *ui, BrowserTab *tab, ChromeAnchors *ca) {
    AppState *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 top_h = ca->top_h;
    i32 tabs_h = ca->tabs_h;
    i32 tool_h = ca->tool_h;

    if (app->popover == POP_SORT && ca->sort_btn.w <= 0) app->popover = POP_NONE;
    if (app->popover == POP_NONE) return;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f13 = ui_font_px(z, app->tw.font_ui_md);
    i32 f14 = ui_font_px(z, app->tw.font_ui_lg);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);

    i32 pop_pad_s  = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 th_row_h   = ui_sc(z, POP_TH_ROW_DP, POP_ROW_MIN_H);
    i32 sort_row_h = ui_sc(z, POP_SORT_ROW_DP, POP_ROW_MIN_H);

    /* Exact scaled metrics for POP_SETTINGS */
    i32 set_pad_x   = ui_sc(z, POP_SET_PAD_X_DP, POP_SET_PAD_X_MIN);
    i32 set_pad_y   = ui_sc(z, POP_SET_PAD_Y_DP, POP_SET_PAD_Y_MIN);
    i32 set_hdr_s   = ui_sc(z, POP_SET_HDR_DP, POP_SET_HDR_MIN);
    i32 set_chk_h   = ui_sc(z, POP_SET_CHK_H_DP, POP_SET_CHK_MIN_H);
    i32 set_chk1_s  = ui_sc(z, POP_SET_CHK1_DP, POP_SET_CHK1_MIN);
    i32 set_chk2_s  = ui_sc(z, POP_SET_CHK2_DP, POP_SET_CHK2_MIN);
    i32 set_spd_s   = ui_sc(z, POP_SET_SPD_DP, POP_SET_SPD_MIN);
    i32 set_sld_h   = ui_sc(z, POP_SET_SPD_DP, POP_SET_SPD_MIN);
    i32 set_sld_s   = ui_sc(z, POP_SET_SLD_DP, POP_SET_SLD_MIN);
    i32 set_btn_h   = ui_sc(z, POP_SET_BTN_H_DP, POP_SET_BTN_MIN_H);
    i32 set_btn_s   = ui_sc(z, POP_SET_BTN_S_DP, POP_SET_BTN_MIN_S);
    i32 set_div_s   = ui_sc(z, POP_SET_DIV_DP, POP_SET_DIV_MIN);
    i32 set_total_h = set_pad_y + set_hdr_s + set_chk1_s + set_chk2_s + set_spd_s + set_sld_s +
                      set_btn_s + set_div_s + set_hdr_s + set_chk_h +
                      (app->hidden_thread_count > 0 ? set_btn_s + set_div_s : 0) + set_pad_y;

    Rect bounds = rect_make(0, 0, c->w, c->h);
    Rect pop_rect = {0};
    i32 nav_bot = tabs_h + top_h;
    if (app->popover == POP_BOARDS) {
        i32 pw = i32_min(ui_sc(z, POP_BOARDS_W_DP, POP_BOARDS_MIN_W), i32_max(POP_BOARDS_MIN_W, c->w - POP_EDGE_PAD));
        i32 ph = i32_min(ui_sc(z, POP_BOARDS_H_DP, POP_BOARDS_MIN_H), i32_max(POP_BOARDS_MIN_CL, c->h - nav_bot - ui_sc(z, POP_BOARDS_GAP_DP, POP_BOARDS_GAP_MIN)));
        pop_rect = rect_clamp_in(rect_make(ca->boards_btn.x, nav_bot + 2, pw, ph), bounds, POP_CLAMP_MARGIN);
    } else if (app->popover == POP_SETTINGS) {
        i32 pw = i32_min(ui_sc(z, POP_SET_W_DP, POP_SET_MIN_W), i32_max(POP_SET_MIN_W, c->w - POP_EDGE_PAD));
        i32 ph = i32_min(set_total_h, i32_max(POP_BOARDS_MIN_CL, c->h - nav_bot - POP_SET_BOT_PAD));
        pop_rect = rect_clamp_in(rect_make(ca->settings_btn.x + ca->settings_btn.w - pw, nav_bot + 2, pw, ph), bounds, POP_CLAMP_MARGIN);
    } else if (app->popover == POP_THEME) {
        i32 pw = i32_min(ui_sc(z, POP_THEME_W_DP, POP_THEME_MIN_W), i32_max(POP_THEME_MIN_W, c->w - POP_EDGE_PAD));
        i32 ph = THEME_COUNT * th_row_h + pop_pad_s * 2;
        pop_rect = rect_clamp_in(rect_make(ca->theme_btn.x + ca->theme_btn.w - pw, nav_bot + 2, pw, ph), bounds, POP_CLAMP_MARGIN);
    } else if (app->popover == POP_SORT) {
        i32 pw = i32_min(ui_sc(z, POP_SORT_W_DP, POP_SORT_MIN_W), i32_max(POP_SORT_MIN_W, c->w - POP_EDGE_PAD));
        i32 ph = SORT_COUNT * sort_row_h + pop_pad_s * 2;
        pop_rect = rect_clamp_in(rect_make(ca->sort_btn.x, nav_bot + tool_h + 2, pw, ph), bounds, POP_CLAMP_MARGIN);
    } else if (app->popover == POP_CONTEXT) {
        i32 ctx_items = 0;
        if (app->ctx_menu.kind == CTX_KIND_THREAD) {
            ctx_items = POP_CTX_ITEMS_BASE;
            if (app->ctx_menu.save_url[0]) ctx_items += app->ctx_menu.can_copy_image ? 2 : 1;
        } else if (app->ctx_menu.kind == CTX_KIND_LINK) {
            ctx_items = app->ctx_menu.can_open_new_tab ? POP_CTX_ITEMS_BASE : 2;
        } else if (app->ctx_menu.kind == CTX_KIND_ADDR) {
            ctx_items = POP_CTX_ITEMS_BASE;
        } else if (app->ctx_menu.kind == CTX_KIND_SELECTION) {
            ctx_items = 2;
        } else {
            ctx_items = app->ctx_menu.can_copy_image ? POP_CTX_ITEMS_FULL : POP_CTX_ITEMS_BASE;
        }
        i32 pw = i32_min(ui_sc(z, POP_CTX_W_DP, POP_CTX_MIN_W), i32_max(POP_CTX_MIN_W, c->w - POP_EDGE_PAD));
        i32 ph = ctx_items * sort_row_h + pop_pad_s * 2;
        pop_rect = rect_clamp_in(rect_make(app->ctx_menu.x, app->ctx_menu.y, pw, ph), bounds, POP_CLAMP_MARGIN);
    } else if (app->popover == POP_UPDATER) {
        i32 pw = i32_min(ui_sc(z, POP_UPD_W_DP, POP_UPD_MIN_W), i32_max(POP_UPD_MIN_W, c->w - POP_EDGE_PAD));
        i32 ph = i32_min(ui_sc(z, POP_UPD_H_DP, POP_UPD_MIN_H), i32_max(POP_UPD_MIN_H, c->h - ca->status_h - POP_EDGE_PAD));
        i32 px = c->w - pw - POP_CLAMP_MARGIN;
        i32 py = c->h - ca->status_h - ph - POP_UPD_BOT_GAP;
        pop_rect = rect_clamp_in(rect_make(px, py, pw, ph), bounds, POP_CLAMP_MARGIN);
    }

    b32 click_in_popover = rect_contains(pop_rect, inp->mouse_x, inp->mouse_y);
    b32 pop_allow_click = !ca->clicked_chrome_toggle && !ca->opened_ctx;
    if (pop_allow_click && !click_in_popover &&
        (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        app_close_popover(app, tab, 0);
        *ui->f.needs_redraw = 1;
        return;
    }

    UiFrame puf = ui->f;
    puf.allow_input = pop_allow_click;

    i32 sh_off = ui_sc(z, POP_SHADOW_DP, POP_PAD_MIN);
    draw_rect_fill(c, rect_make(pop_rect.x + sh_off, pop_rect.y + sh_off, pop_rect.w, pop_rect.h), rgba(0, 0, 0, POP_SHADOW_ALPHA));
    draw_rect_fill(c, pop_rect, th->bar_bg);
    draw_rect_outline(c, pop_rect, th->bar_border, 1);

    if (app->popover == POP_THEME) {
        const char *labels[THEME_COUNT];
        for (i32 i = 0; i < THEME_COUNT; ++i) labels[i] = kThemes[i].label;
        i32 orig_idx = (i32)(app->preview_kind == PREVIEW_THEME ? app->preview_orig_theme : app->theme_id);
        UiMenuResult mr = ui_menu_list(&puf, pop_rect, pop_pad_s, th_row_h, f13, labels, THEME_COUNT, orig_idx, pop_allow_click);
        if (app->preview_kind == PREVIEW_THEME) {
            ThemeId want = (mr.hovered_idx >= 0) ? kThemes[mr.hovered_idx].id
                                                 : (click_in_popover ? app->theme_id : app->preview_orig_theme);
            if (want != app->theme_id) {
                app->theme_id = want;
                ui->th = app_theme(app);
                *ui->f.needs_redraw = 1;
            }
        }
        if (mr.clicked_idx >= 0) {
            app->theme_id = kThemes[mr.clicked_idx].id;
            app->config_save_state = CFG_SAVE_IMMEDIATE;
            app_close_popover(app, tab, 1);
            *ui->f.needs_redraw = 1;
        }
    } else if (app->popover == POP_SORT && tab) {
        i32 orig_idx = (i32)(app->preview_kind == PREVIEW_SORT ? app->preview_orig_sort : tab->sort_mode);
        UiMenuResult mr = ui_menu_list(&puf, pop_rect, pop_pad_s, sort_row_h, f12, kSortLabels, SORT_COUNT, orig_idx, pop_allow_click);
        if (app->preview_kind == PREVIEW_SORT) {
            CatalogSort want = (mr.hovered_idx >= 0) ? (CatalogSort)mr.hovered_idx
                                                     : (click_in_popover ? tab->sort_mode : app->preview_orig_sort);
            if (want != tab->sort_mode) {
                tab->sort_mode = want;
                *ui->f.needs_redraw = 1;
            }
        }
        if (mr.clicked_idx >= 0) {
            tab->sort_mode = (CatalogSort)mr.clicked_idx;
            tab->scroll.cur_y = 0.0f;
            tab->scroll.target_y = 0.0f;
            app_close_popover(app, tab, 1);
            app_mark_session_dirty(app, 0.5);
            *ui->f.needs_redraw = 1;
        }
    } else if (app->popover == POP_SETTINGS) {
        canvas_push_clip(c, rect_make(pop_rect.x + 1, pop_rect.y + 1, i32_max(0, pop_rect.w - 2), i32_max(0, pop_rect.h - 2)));
        i32 px = pop_rect.x + set_pad_x;
        i32 py = pop_rect.y + set_pad_y;
        i32 pw = pop_rect.w - set_pad_x * 2;

        draw_text(c, OS_FONT_BOLD, f14, px, py, STR("Scrolling"), th->subject);
        py += set_hdr_s;

        if (ui_checkbox(&puf, rect_make(px, py, pw, set_chk_h), STR("Smooth scrolling"), f13, app->scroll_smooth)) {
            app->scroll_smooth = !app->scroll_smooth;
            app->config_save_state = CFG_SAVE_IMMEDIATE;
            *ui->f.needs_redraw = 1;
        }
        py += set_chk1_s;

        if (ui_checkbox(&puf, rect_make(px, py, pw, set_chk_h), STR("Override OS scroll speed"), f13, app->scroll_override)) {
            app->scroll_override = !app->scroll_override;
            app->config_save_state = CFG_SAVE_IMMEDIATE;
            *ui->f.needs_redraw = 1;
        }
        py += set_chk2_s;

        Str vstr = app->scroll_override
                       ? str_fmt(&app->frame, "%.2fx (Custom)", (f64)app->scroll_speed)
                       : str_fmt(&app->frame, "%.2fx (OS)", (f64)app->os_scroll_mult);
        draw_text(c, OS_FONT_REGULAR, f12, px, py, STR("Speed:"), th->muted_text);
        draw_text(c, OS_FONT_BOLD, f12, px + pw - os_text_width(OS_FONT_BOLD, f12, vstr), py, vstr, th->text);
        py += set_spd_s;

        f32 cur_spd = app->scroll_override ? app->scroll_speed : app->os_scroll_mult;
        f32 new_spd = cur_spd;
        if (ui_slider(&puf, rect_make(px, py, pw, set_sld_h), cur_spd, app->tw.scroll_speed_min, app->tw.scroll_speed_max, &app->dragging_scroll_slider, &new_spd)) {
            f32 snapped = f32_floor(new_spd * POP_SPD_SNAP + 0.5f) / POP_SPD_SNAP;
            if (f32_abs(snapped - app->scroll_speed) > POP_EPS_TINY || !app->scroll_override) {
                app->scroll_speed = snapped;
                app->scroll_override = 1;
                app->config_save_state = CFG_SAVE_IMMEDIATE;
                *ui->f.needs_redraw = 1;
            }
        }
        py += set_sld_s;

        if (ui_button(&puf, rect_make(px, py, pw, set_btn_h), STR("Use OS Default"), f12, 1, 0, 0, 0).clicked) {
            app->scroll_override = 0;
            app->scroll_speed = 1.0f;
            app->config_save_state = CFG_SAVE_IMMEDIATE;
            *ui->f.needs_redraw = 1;
        }
        py += set_btn_s;

        draw_rect_fill(c, rect_make(px, py, pw, 1), th->bar_border);
        py += set_div_s;
        draw_text(c, OS_FONT_BOLD, f14, px, py, STR("Display"), th->subject);
        py += set_hdr_s;

        if (ui_checkbox(&puf, rect_make(px, py, pw, set_chk_h), STR("Show video type"), f13, app->show_video_type)) {
            app->show_video_type = !app->show_video_type;
            app->config_save_state = CFG_SAVE_IMMEDIATE;
            *ui->f.needs_redraw = 1;
        }
        if (app->hidden_thread_count > 0) {
            py += set_chk_h + set_div_s;
            Str unhid_lbl = str_fmt(&app->frame, "Unhide all threads (%d)", app->hidden_thread_count);
            if (ui_button(&puf, rect_make(px, py, pw, set_btn_h), unhid_lbl, f12, 1, 0, 0, 0).clicked) {
                app_unhide_all_threads(app, 0);
                *ui->f.needs_redraw = 1;
            }
        }
        canvas_pop_clip(c);
    } else if (app->popover == POP_BOARDS) {
        i32 bpad = ui_sc(z, POP_BOARD_PAD_DP, POP_SEARCH_GAP_MIN);
        i32 sbox_h = ui_sc(z, POP_SEARCH_H_DP, POP_SEARCH_MIN_H);
        i32 list_gap = ui_sc(z, POP_LIST_GAP_DP, POP_SEARCH_GAP_MIN);
        i32 sb_w = ui_sc(z, POP_SB_W_DP, POP_SB_MIN_W);
        i32 px = pop_rect.x + bpad;
        i32 py = pop_rect.y + bpad;
        i32 pw = pop_rect.w - bpad * 2;
        if (ui_textbox(&puf, rect_make(px, py, pw, sbox_h), &app->board_search_box, STR("Search boards…"),
                       app->focus == FOCUS_BOARD_SEARCH)) {
            ca->textbox_clicked = 1;
            app->focus = FOCUS_BOARD_SEARCH;
            *ui->f.needs_redraw = 1;
        }

        i32 list_y = py + sbox_h + list_gap;
        Rect list_r = rect_make(px, list_y, i32_max(POP_LIST_MIN_SZ, pw - sb_w - 2), i32_max(POP_LIST_MIN_SZ, pop_rect.y + pop_rect.h - bpad - list_y));
        Rect list_sb = rect_make(list_r.x + list_r.w + 2, list_r.y, sb_w, list_r.h);

        Str q = str_trim(textbox_str(&app->board_search_box));
        i32 max_tier = q.len > 0 ? 2 : 0;
        i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
        isize match_cnt = 0;
        for (isize i = 0; i < app->board_count; ++i) {
            if (board_filter_tier(app, &app->boards[i], q) >= 0) match_cnt++;
        }
        f32 tot_h = (f32)(match_cnt * row_h);
        f32 max_s = f32_max(0.0f, tot_h - (f32)list_r.h);
        if (rect_contains(list_r, inp->mouse_x, inp->mouse_y) && f32_abs(inp->scroll_y) > POP_EPS_TINY) {
            app->board_pop_scroll.target_y = f32_clamp(0.0f, app->board_pop_scroll.target_y + inp->scroll_y * POP_WHEEL_STEP_DP * z, max_s);
            *ui->f.needs_redraw = 1;
        }
        if (smooth_scroll_step(&app->board_pop_scroll, max_s, ui->f.dt, app->scroll_smooth)) *ui->f.needs_redraw = 1;

        b32 any_row_hot = rect_contains(list_r, inp->mouse_x, inp->mouse_y);
        canvas_push_clip(c, list_r);
        if (app->board_count == 0) {
            Str empty_s = (app->boards_req_id != 0 || app->boards_refresh_pending)
                              ? STR("Loading boards…")
                              : STR("No boards loaded (reopen to retry)");
            draw_text(c, OS_FONT_REGULAR, f12, list_r.x + ui_sc(z, POP_ROW_PAD_DP, POP_ROW_PAD_MIN),
                      list_r.y + (row_h - fm12.line_height) / 2, empty_s, th->muted_text);
        }
        i32 draw_i = 0;
        for (i32 tier = 0; tier <= max_tier; ++tier) {
            for (isize i = 0; i < app->board_count; ++i) {
                const Board *b = &app->boards[i];
                if (board_filter_tier(app, b, q) != tier) continue;
                i32 ry = list_r.y + draw_i * row_h - (i32)app->board_pop_scroll.cur_y;
                b32 is_top = (draw_i == 0);
                draw_i++;
                if (ry + row_h < list_r.y || ry > list_r.y + list_r.h) continue;
                Rect rr = rect_make(list_r.x, ry, list_r.w, row_h);
                b32 hot = any_row_hot && rect_contains(rr, inp->mouse_x, inp->mouse_y);
                if (hot) {
                    *ui->f.cursor = OS_CURSOR_HAND;
                    draw_rect_fill(c, rr, th->reply_hl_bg);
                    if (pop_allow_click && (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_MIDDLE])) {
                        char bc[POP_BOARD_CAP];
                        cstr_copy(bc, (isize)sizeof(bc), b->code);
                        if (inp->btn_pressed[OS_MBTN_MIDDLE]) app_create_tab(app, VIEW_CATALOG, bc, 0, STR_EMPTY, 0, 0, 1);
                        else tab_navigate_catalog(app, app->active_tab, bc, 0);
                        app->popover = POP_NONE;
                        app->focus = FOCUS_NONE;
                        pop_allow_click = 0;
                        *ui->f.needs_redraw = 1;
                    }
                } else if (is_top && !any_row_hot) {
                    draw_rect_fill(c, rr, th->reply_hl_bg);
                }
                Str lbl = b->ws_board ? str_fmt(&app->frame, "/%.*s/ - %.*s", (i32)b->code.len, b->code.cdata, (i32)b->title.len, b->title.cdata)
                                      : str_fmt(&app->frame, "/%.*s/ - %.*s [NSFW]", (i32)b->code.len, b->code.cdata, (i32)b->title.len, b->title.cdata);
                draw_text(c, OS_FONT_REGULAR, f12, rr.x + ui_sc(z, POP_ROW_PAD_DP, POP_ROW_PAD_MIN), rr.y + (row_h - fm12.line_height) / 2, lbl, th->link);
            }
        }
        canvas_pop_clip(c);
        ui_scrollbar(&puf, list_sb, tot_h, (f32)list_r.h, &app->board_pop_scroll);
    } else if (app->popover == POP_CONTEXT) {
        CtxAct acts[POP_CTX_ITEMS_MAX];
        const char *labels[POP_CTX_ITEMS_MAX];
        i32 ni = 0;
        if (app->ctx_menu.kind == CTX_KIND_THREAD) {
            acts[ni] = CTX_OPEN_NEW_TAB;
            labels[ni++] = "Open in new tab";
            acts[ni] = CTX_HIDE_THREAD;
            labels[ni++] = "Hide thread";
            acts[ni] = CTX_COPY_LINK;
            labels[ni++] = "Copy thread link";
            if (app->ctx_menu.save_url[0]) {
                if (app->ctx_menu.can_copy_image) {
                    acts[ni] = CTX_COPY_IMG;
                    labels[ni++] = app->ctx_menu.is_gif ? "Copy GIF" : "Copy image";
                }
                acts[ni] = CTX_SAVE;
                labels[ni++] = "Save As…";
            }
        } else if (app->ctx_menu.kind == CTX_KIND_LINK) {
            acts[ni] = CTX_COPY_LINK;
            labels[ni++] = app->ctx_menu.is_post_link ? "Copy post link" : "Copy link";
            if (app->ctx_menu.can_open_new_tab) {
                acts[ni] = CTX_OPEN_NEW_TAB;
                labels[ni++] = "Open in new tab";
            }
            acts[ni] = CTX_OPEN;
            labels[ni++] = "Open in browser";
        } else if (app->ctx_menu.kind == CTX_KIND_ADDR) {
            acts[ni] = CTX_ADDR_COPY;
            labels[ni++] = "Copy";
            acts[ni] = CTX_ADDR_PASTE;
            labels[ni++] = "Paste";
            acts[ni] = CTX_ADDR_PASTE_GO;
            labels[ni++] = "Paste & Go";
        } else if (app->ctx_menu.kind == CTX_KIND_SELECTION) {
            acts[ni] = CTX_SEL_COPY;
            labels[ni++] = "Copy";
            acts[ni] = CTX_SEL_SEARCH;
            labels[ni++] = "Search in browser";
        } else {
            if (app->ctx_menu.can_copy_image) {
                acts[ni] = CTX_COPY_IMG;
                labels[ni++] = app->ctx_menu.is_gif ? "Copy GIF" : "Copy image";
            }
            acts[ni] = CTX_COPY_LINK;
            labels[ni++] = "Copy link";
            acts[ni] = CTX_OPEN;
            labels[ni++] = "Open in browser";
            acts[ni] = CTX_SAVE;
            labels[ni++] = "Save As…";
        }

        UiMenuResult mr = ui_menu_list(&puf, pop_rect, pop_pad_s, sort_row_h, f12, labels, ni, -1, pop_allow_click);
        if (mr.clicked_idx >= 0) {
            CtxAct act = acts[mr.clicked_idx];
            if (act == CTX_OPEN_NEW_TAB) {
                ViewKind vk = (app->ctx_menu.thread_no > 0) ? VIEW_THREAD : VIEW_CATALOG;
                app_create_tab(app, vk, app->ctx_menu.thread_board, app->ctx_menu.thread_no,
                               STR_EMPTY, app->ctx_menu.post_no, 0, 1);
            } else if (act == CTX_HIDE_THREAD) {
                app_hide_thread(app, app->ctx_menu.thread_board, app->ctx_menu.thread_no);
            } else if (act == CTX_COPY_IMG) {
                chan_clipboard_copy_media_async(app->ctx_menu.copy_img_url);
                app_set_status(app, "%s", app->ctx_menu.is_gif ? "Copying GIF to clipboard…" : "Copying image to clipboard…");
            } else if (act == CTX_COPY_LINK) {
                os_clipboard_set(str_from_cstr(app->ctx_menu.link_url));
                app_set_status(app, "Copied link to clipboard");
            } else if (act == CTX_OPEN) {
                os_open_url(app->ctx_menu.link_url);
            } else if (act == CTX_SAVE) {
                chan_save_media_async(app->ctx_menu.save_url, app->ctx_menu.filename);
                app_set_status(app, "Choosing save location for %s…", app->ctx_menu.filename);
            } else if (act == CTX_ADDR_COPY) {
                isize lo = 0;
                isize hi = 0;
                Str s = textbox_sel_range(&app->jump_box, &lo, &hi)
                    ? str_make(app->jump_box.buf + lo, hi - lo)
                    : textbox_str(&app->jump_box);
                if (s.len > 0) {
                    os_clipboard_set(s);
                    app_set_status(app, "Copied %.*s", (i32)s.len, s.cdata);
                }
            } else if (act == CTX_ADDR_PASTE || act == CTX_ADDR_PASTE_GO) {
                Str clip = os_clipboard_get(&app->frame);
                app->popover = POP_NONE;
                if (clip.len > 0) {
                    if (act == CTX_ADDR_PASTE_GO) {
                        textbox_clear(&app->jump_box);
                        textbox_insert(&app->jump_box, clip.data, clip.len);
                        app->focus = FOCUS_JUMP;
                        app_handle_jump_submit(app);
                    } else {
                        if (app->focus != FOCUS_JUMP) textbox_select_all(&app->jump_box);
                        textbox_insert(&app->jump_box, clip.data, clip.len);
                        app->focus = FOCUS_JUMP;
                        ca->textbox_clicked = 1;
                    }
                }
            } else if (act == CTX_SEL_COPY || act == CTX_SEL_SEARCH) {
                chan_exec_selection_ctx(app, tab, act == CTX_SEL_SEARCH);
                ca->selection_touched = 1;
            }
            app->popover = POP_NONE;
            *ui->f.needs_redraw = 1;
        }
    } else if (app->popover == POP_UPDATER) {
        canvas_push_clip(c, rect_make(pop_rect.x + 1, pop_rect.y + 1, i32_max(0, pop_rect.w - 2), i32_max(0, pop_rect.h - 2)));
        i32 px = pop_rect.x + set_pad_x;
        i32 py = pop_rect.y + set_pad_y;
        i32 pw = pop_rect.w - set_pad_x * 2;
        Str title = str_fmt(&app->frame, "ChanDesk v%s", CHAN_VERSION_STR);
        draw_text(c, OS_FONT_BOLD, f14, px, py, title, th->subject);
        py += set_hdr_s;

        Str st_txt = STR("Idle");
        Color st_col = th->muted_text;
        switch (app->updater.stage) {
            case UPD_STAGE_CHECKING:      st_txt = STR("Checking…"); break;
            case UPD_STAGE_UP_TO_DATE:    st_txt = STR("Up to date"); st_col = th->greentext; break;
            case UPD_STAGE_AVAILABLE:
                st_txt = str_fmt(&app->frame, "v%s available (%lld KB)", app->updater.available_version,
                                 (i64)(app->updater.expected_size / POP_BYTES_PER_KB));
                st_col = th->accent_bg;
                break;
            case UPD_STAGE_DOWNLOADING:   st_txt = STR("Downloading…"); break;
            case UPD_STAGE_READY_RESTART: st_txt = STR("Ready — Restart to apply"); st_col = th->greentext; break;
            case UPD_STAGE_ERROR:
                st_txt = app->updater.error[0] ? str_from_cstr(app->updater.error) : STR("Update error");
                st_col = th->quotelink;
                break;
            default: break;
        }
        draw_text(c, OS_FONT_REGULAR, f12, px, py, st_txt, st_col);
        py += set_spd_s;
        if (app->updater.notes[0]) {
            draw_text(c, OS_FONT_REGULAR, f12, px, py, str_from_cstr(app->updater.notes), th->muted_text);
            py += set_spd_s;
        }
        draw_text(c, OS_FONT_REGULAR, f12, px, py, STR("Update URL, manifest, or directory:"), th->muted_text);
        py += set_spd_s;
        if (ui_textbox(&puf, rect_make(px, py, pw, set_sld_h), &app->updater_url_box,
                       STR("https://…/manifest.ini or /path/to/dir"),
                       app->focus == FOCUS_UPDATER_URL)) {
            ca->textbox_clicked = 1;
            app->focus = FOCUS_UPDATER_URL;
            *ui->f.needs_redraw = 1;
        }
        py += set_sld_s + set_div_s;
        i32 btn_w = ui_sc(z, POP_UPD_BTN_W_DP, POP_UPD_BTN_MIN_W);
        b32 busy = (app->updater.stage == UPD_STAGE_CHECKING || app->updater.stage == UPD_STAGE_DOWNLOADING);
        if (ui_button(&puf, rect_make(px, py, btn_w, set_btn_h), STR("Check Now"), f12, !busy, 0, 0, 0).clicked) {
            const char *ref = app->update_url[0] ? app->update_url : CHAN_DEFAULT_UPDATE_URL;
            chan_updater_check_async(ref, CHAN_VERSION_STR);
            *ui->f.needs_redraw = 1;
        }
        i32 ax = px + btn_w + set_div_s;
        if (app->updater.stage == UPD_STAGE_AVAILABLE) {
            if (ui_button(&puf, rect_make(ax, py, pw - (ax - px), set_btn_h), STR("Download & Stage"), f12, 1, 0, 1, 0).clicked) {
                chan_updater_download_async(app->updater.download_url, app->updater.expected_sha256,
                                            app->updater.available_version, app->updater.expected_size);
                *ui->f.needs_redraw = 1;
            }
        } else if (app->updater.stage == UPD_STAGE_READY_RESTART) {
            if (ui_button(&puf, rect_make(ax, py, pw - (ax - px), set_btn_h), STR("Restart Now"), f12, 1, 0, 1, 0).clicked) {
                app_save_config(app);
                os_self_replace_and_restart(app->updater.staged_path);
            }
        }
        canvas_pop_clip(c);
    }
}

void draw_hover_tooltip(ChanUi *ui) {
    AppState *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    if (!app->hover_tooltip.active || !app->hover_tooltip.text[0]) return;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    Str tip = str_from_cstr(app->hover_tooltip.text);
    i32 tpad_x = ui_sc(z, POP_TIP_PAD_X_DP, POP_SEARCH_GAP_MIN);
    i32 tpad_y = ui_sc(z, POP_TIP_PAD_Y_DP, POP_PAD_MIN);
    i32 tw = os_text_width(OS_FONT_REGULAR, f12, tip) + tpad_x * 2;
    i32 th_box = fm12.line_height + tpad_y * 2;
    i32 tx = app->hover_tooltip.anchor_x - tw / 2;
    i32 ty = app->hover_tooltip.anchor_y - th_box - ui_sc(z, POP_TIP_Y_OFF_DP, POP_TIP_MIN_Y_OFF);
    if (ty < POP_CLAMP_MARGIN) ty = app->hover_tooltip.anchor_y + ui_sc(z, POP_TIP_BELOW_DP, POP_TIP_BELOW_MIN);
    Rect box = rect_clamp_in(rect_make(tx, ty, tw, th_box), rect_make(0, 0, c->w, c->h), POP_CLAMP_MARGIN);
    draw_rect_fill(c, rect_make(box.x + 2, box.y + 2, box.w, box.h), rgba(0, 0, 0, POP_TIP_ALPHA));
    draw_rect_fill(c, box, th->bar_bg);
    draw_rect_outline(c, box, th->preview_border, 1);
    draw_text(c, OS_FONT_REGULAR, f12, box.x + tpad_x, box.y + tpad_y, tip, th->text);
}

b32 app_update_and_render(AppState *app, const OS_Input *inp, SwCanvas *c, f64 now_sec) {
    f64 t_start = os_now_sec();
    f32 dt = (app->last_time_sec > 0.0) ? f32_clamp(POP_DT_MIN, (f32)(now_sec - app->last_time_sec), POP_DT_MAX) : POP_DT_DEFAULT;
    app->last_time_sec = now_sec;
    arena_reset(&app->frame);

    b32 needs_redraw = 0;
    OS_Cursor cursor = OS_CURSOR_ARROW;

    OS_WindowPlacement wp = {0};
    if (os_window_get_placement(&wp)) {
        if (wp.w != app->saved_win.w || wp.h != app->saved_win.h ||
            wp.x != app->saved_win.x || wp.y != app->saved_win.y ||
            wp.has_pos != app->saved_win.has_pos || wp.maximized != app->saved_win.maximized) {
            app->saved_win = wp;
            app_mark_session_dirty(app, 0.5);
        }
    } else if (inp->win_w > 0 && inp->win_h > 0 && !os_window_is_fullscreen()) {
        app->saved_win.w = inp->win_w;
        app->saved_win.h = inp->win_h;
    }

    /* 1. Poll async HTTP completions, clipboard status, RSS & auto-refresh */
    if (app_poll_http(app, now_sec)) needs_redraw = 1;
    char clip_msg[POP_CLIP_MSG_CAP];
    if (chan_clipboard_poll_status(clip_msg)) {
        app_set_status(app, "%s", clip_msg);
        needs_redraw = 1;
    }
    if (chan_updater_poll(&app->updater)) {
        needs_redraw = 1;
    }
    if (now_sec - app->last_rss_check_t >= app->tw.rss_poll_sec) {
        app->last_rss_check_t = now_sec;
        app->rss_mb = os_rss_mb();
    }
    if (app->last_api_req_t <= 0.0 || (now_sec - app->last_api_req_t) >= app->tw.api_min_interval_sec) {
        i32 due_idx = IDX_NONE;
        f64 best_due = 0.0;
        for (i32 i = 0; i < app->tab_count; ++i) {
            BrowserTab *t = &app->tabs[i];
            if (!tab_can_auto_refresh(t)) continue;
            if (t->next_auto_refresh_t <= 0.0) {
                t->next_auto_refresh_t = now_sec + tab_auto_refresh_interval(app, i);
                continue;
            }
            if (now_sec >= t->next_auto_refresh_t) {
                if (i == app->active_tab) {
                    due_idx = i;
                    break;
                }
                if (due_idx < 0 || t->next_auto_refresh_t < best_due) {
                    due_idx = i;
                    best_due = t->next_auto_refresh_t;
                }
            }
        }
        if (due_idx >= 0) {
            app->tabs[due_idx].next_auto_refresh_t = now_sec + tab_auto_refresh_interval(app, due_idx);
            tab_fetch_current(app, due_idx, 0);
            app->last_api_req_t = now_sec;
        }
    }

    if (!inp->focused || !inp->mouse_in_window) {
        hover_media_stop(app);
        app_clear_hover_prefetch(app);
        app->hover_quote.active = 0;
        app->hover_tooltip.active = 0;
    }

    BrowserTab *tab = app_cur_tab(app);
    const HistoryEntry *cur_entry = tab_cur_entry_c(tab);
    b32 autoscroll_swallow = chan_tick_autoscroll(app, tab, inp, &needs_redraw);

    /* 2. Global Back/Forward buttons, Ctrl+Wheel Zoom & Hover-Media Volume Scroll */
    if (!autoscroll_swallow && inp->btn_pressed[OS_MBTN_BACK]) app_go_back(app);
    if (!autoscroll_swallow && inp->btn_pressed[OS_MBTN_FWD])  app_go_forward(app);

    b32 scroll_consumed = 0;
    if (f32_abs(inp->scroll_y) > POP_EPS_TINY) {
        if (inp->mods & OS_MOD_CTRL) {
            app_set_zoom(app, app->zoom - inp->scroll_y * app->tw.zoom_step);
            scroll_consumed = 1;
            needs_redraw = 1;
        } else if (app->hover_media.active && app->hover_media.is_video && app->hover_media.has_audio) {
            app_set_volume(app, app->volume - inp->scroll_y * app->tw.vol_step);
            app->hover_media.hud_until = now_sec + app->tw.vol_hud_sec;
            scroll_consumed = 1;
            needs_redraw = 1;
        }
    }

    /* 3. Focused textbox input & global keyboard shortcuts (enforce visibility invariant) */
    if ((app->focus == FOCUS_BOARD_SEARCH && app->popover != POP_BOARDS) ||
        (app->focus == FOCUS_UPDATER_URL && app->popover != POP_UPDATER) ||
        ((app->focus == FOCUS_JUMP || app->focus == FOCUS_FILTER) && app->popover != POP_NONE)) {
        b32 was_jump = (app->focus == FOCUS_JUMP);
        app->focus = FOCUS_NONE;
        if (was_jump && app->popover != POP_CONTEXT) app_sync_address_bar(app);
    }
    b32 in_text_box = (app->focus != FOCUS_NONE);
    if (in_text_box) {
        b32 submit = 0;
        if (app->focus == FOCUS_JUMP) {
            textbox_handle_input(&app->jump_box, inp, &app->frame, &submit);
            if (submit) app_handle_jump_submit(app);
        } else if (app->focus == FOCUS_FILTER && tab) {
            if (textbox_handle_input(&tab->filter_box, inp, &app->frame, &submit)) {
                Str fq = str_trim(textbox_str(&tab->filter_box));
                if (fq.len > 0) {
                    if (!tab->has_filter_saved_scroll) {
                        tab->has_filter_saved_scroll = 1;
                        tab->filter_saved_scroll_y = tab->scroll.target_y;
                    }
                    tab->scroll.cur_y = 0.0f;
                    tab->scroll.target_y = 0.0f;
                } else if (tab->has_filter_saved_scroll) {
                    tab->scroll.cur_y = tab->filter_saved_scroll_y;
                    tab->scroll.target_y = tab->filter_saved_scroll_y;
                    tab->has_filter_saved_scroll = 0;
                } else {
                    tab->scroll.cur_y = 0.0f;
                    tab->scroll.target_y = 0.0f;
                }
                tab->layout_gen++;
            }
            if (submit) {
                tab->has_filter_saved_scroll = 0;
                app->focus = FOCUS_NONE;
                needs_redraw = 1;
            }
        } else if (app->focus == FOCUS_BOARD_SEARCH) {
            if (textbox_handle_input(&app->board_search_box, inp, &app->frame, &submit)) {
                mem_zero(&app->board_pop_scroll, sizeof(app->board_pop_scroll));
            }
            if (submit && app->popover == POP_BOARDS) {
                const Board *top = find_top_matching_board(app);
                if (top) {
                    char bc[POP_BOARD_CAP];
                    cstr_copy(bc, (isize)sizeof(bc), top->code);
                    tab_navigate_catalog(app, app->active_tab, bc, 0);
                    app->popover = POP_NONE;
                    app->focus = FOCUS_NONE;
                    needs_redraw = 1;
                }
            }
        } else if (app->focus == FOCUS_UPDATER_URL) {
            if (textbox_handle_input(&app->updater_url_box, inp, &app->frame, &submit)) {
                cstr_copy(app->update_url, (isize)sizeof(app->update_url), textbox_str(&app->updater_url_box));
                app->config_save_state = CFG_SAVE_IMMEDIATE;
            }
            if (submit) {
                const char *ref = app->update_url[0] ? app->update_url : CHAN_DEFAULT_UPDATE_URL;
                chan_updater_check_async(ref, CHAN_VERSION_STR);
                needs_redraw = 1;
            }
        }
    }

    i32 key_scroll_dir = 0;
    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl = (m & OS_MOD_CTRL) != 0;
        b32 alt  = (m & OS_MOD_ALT) != 0;
        b32 shift = (m & OS_MOD_SHIFT) != 0;

        if (k == OS_KEY_ESCAPE) {
            b32 was_jump = (app->focus == FOCUS_JUMP);
            b32 was_filter = (app->focus == FOCUS_FILTER);
            app_close_popover(app, tab, 0);
            app->focus = FOCUS_NONE;
            if (was_jump) app_sync_address_bar(app);
            if (was_filter && tab && tab->has_filter_saved_scroll) {
                textbox_clear(&tab->filter_box);
                tab->scroll.cur_y = tab->filter_saved_scroll_y;
                tab->scroll.target_y = tab->filter_saved_scroll_y;
                tab->has_filter_saved_scroll = 0;
                tab->layout_gen++;
            }
            hover_media_stop(app);
            app->hover_quote.active = 0;
            app->hover_tooltip.active = 0;
            app->selection.state = SEL_IDLE;
            app->autoscroll.mode = AUTOSCROLL_IDLE;
            needs_redraw = 1;
        } else if (k == OS_KEY_RETURN && !ctrl && !alt && app->popover == POP_BOARDS && !in_text_box) {
            const Board *top = find_top_matching_board(app);
            if (top) {
                char bc[POP_BOARD_CAP];
                cstr_copy(bc, (isize)sizeof(bc), top->code);
                tab_navigate_catalog(app, app->active_tab, bc, 0);
                app->popover = POP_NONE;
                app->focus = FOCUS_NONE;
                needs_redraw = 1;
            }
        } else if (k == OS_KEY_BACK_NAV || (alt && k == OS_KEY_LEFT)) {
            app_go_back(app);
        } else if (k == OS_KEY_FWD_NAV || (alt && k == OS_KEY_RIGHT)) {
            app_go_forward(app);
        } else if (k == OS_KEY_F5 || (ctrl && k == OS_KEY_R)) {
            tab_fetch_current(app, app->active_tab, cur_entry && cur_entry->kind == VIEW_CATALOG);
        } else if (k == OS_KEY_F11 && !ctrl && !alt && !shift) {
            os_window_toggle_fullscreen();
            needs_redraw = 1;
        } else if (ctrl && k == OS_KEY_F) {
            app_close_popover(app, tab, 0);
            app->focus = FOCUS_FILTER;
            if (tab) textbox_select_all(&tab->filter_box);
            needs_redraw = 1;
        } else if (ctrl && k == OS_KEY_G) {
            app_close_popover(app, tab, 0);
            app_toggle_popover(app, tab, POP_BOARDS);
            needs_redraw = 1;
        } else if (ctrl && k == OS_KEY_L) {
            app_close_popover(app, tab, 0);
            if (app->focus != FOCUS_JUMP) app_sync_address_bar(app);
            app->focus = FOCUS_JUMP;
            textbox_select_all(&app->jump_box);
            needs_redraw = 1;
        } else if (ctrl && shift && k == OS_KEY_T) {
            if (app_reopen_closed_tab(app)) needs_redraw = 1;
        } else if (ctrl && !shift && k == OS_KEY_T) {
            const char *b = (cur_entry && cur_entry->board[0]) ? cur_entry->board : "g";
            app_create_tab(app, VIEW_CATALOG, b, 0, STR_EMPTY, 0, 1, 0);
            needs_redraw = 1;
        } else if (ctrl && k == OS_KEY_W) {
            app_close_tab(app, app->active_tab);
        } else if (ctrl && k == OS_KEY_TAB && app->tab_count > 1) {
            i32 next_tab = (app->active_tab + (shift ? app->tab_count - 1 : 1)) % app->tab_count;
            app_switch_tab(app, next_tab);
        } else if (ctrl && k == OS_KEY_PLUS) {
            app_set_zoom(app, app->zoom + app->tw.zoom_step);
        } else if (ctrl && k == OS_KEY_MINUS) {
            app_set_zoom(app, app->zoom - app->tw.zoom_step);
        } else if (ctrl && k == OS_KEY_ZERO) {
            app_set_zoom(app, 1.0f);
        } else if (ctrl && k == OS_KEY_C && !in_text_box && app->selection.state != SEL_IDLE && tab && tab->has_thread) {
            const Post *sp = thread_find_post(&tab->thread, app->selection.post_no);
            if (sp) {
                Str sel = extract_selected_comment_text(&app->frame, sp, app->selection.start_idx, app->selection.end_idx);
                if (sel.len > 0) {
                    os_clipboard_set(sel);
                    app_set_status(app, "Copied %lld bytes to clipboard", (i64)sel.len);
                }
            }
        } else if (!ctrl && !alt) {
            if (k == OS_KEY_PAGE_DOWN) key_scroll_dir = 1;
            else if (k == OS_KEY_PAGE_UP) key_scroll_dir = -1;
            else if (!in_text_box && k == OS_KEY_HOME) key_scroll_dir = -2;
            else if (!in_text_box && k == OS_KEY_END)  key_scroll_dir = 2;
        }
    }

    tab = app_cur_tab(app);
    cur_entry = tab_cur_entry_c(tab);

    /* 4. Frame layout & UI context */
    const ThemePalette *th = app_theme(app);
    UiStyle ui_style = theme_to_ui_style(th);
    ChanUi ui = {0};
    ui.app = app;
    ui.th = th;
    ui.now_sec = now_sec;
    ui.f.c = c;
    ui.f.inp = inp;
    ui.f.style = &ui_style;
    ui.f.scale = app->zoom;
    ui.f.dt = dt;
    ui.f.allow_input = (app->popover == POP_NONE && app->autoscroll.mode == AUTOSCROLL_IDLE && !autoscroll_swallow);
    ui.f.cursor = &cursor;
    ui.f.needs_redraw = &needs_redraw;

    ChromeAnchors ca = {0};
    ca.scroll_consumed = scroll_consumed;
    ca.autoscroll_swallow = autoscroll_swallow || (app->autoscroll.mode != AUTOSCROLL_IDLE);
    ca.key_scroll_dir = key_scroll_dir;
    ca.top_h    = ui_sc(ui.f.scale, app->tw.top_bar_h, POP_TOP_MIN_H);
    ca.tabs_h   = ui_sc(ui.f.scale, app->tw.tab_bar_h, POP_TAB_MIN_H);
    ca.tool_h   = ui_sc(ui.f.scale, app->tw.tool_bar_h, POP_TOOL_MIN_H);
    ca.status_h = ui_sc(ui.f.scale, app->tw.status_bar_h, POP_STATUS_MIN_H);
    ca.content_y = ca.top_h + ca.tabs_h + ca.tool_h;
    ca.content_h = i32_max(POP_CONTENT_MIN_H, c->h - ca.content_y - ca.status_h);

    /* 5. Chrome bars (tabs on top + navigation bar below) & active view */
    PROF_BEGIN("draw_chrome");
    draw_tab_bar(&ui, cur_entry, &ca);
    tab = app_cur_tab(app);
    cur_entry = tab_cur_entry_c(tab);
    draw_top_bar(&ui, tab, cur_entry, &ca);
    PROF_END();

    i32 tool_y = ca.top_h + ca.tabs_h;
    draw_rect_fill(c, rect_make(0, tool_y, c->w, ca.tool_h), ui.th->bar_bg);
    draw_rect_fill(c, rect_make(0, tool_y + ca.tool_h - 1, c->w, 1), ui.th->bar_border);

    i32 scroll_bar_w = ui_sc(ui.f.scale, app->tw.sbar_w, POP_SBAR_MIN_W);
    Rect viewport = rect_make(0, ca.content_y, i32_max(POP_VIEWPORT_MIN_W, c->w - scroll_bar_w), ca.content_h);
    Rect sbar_rect = rect_make(viewport.w, ca.content_y, scroll_bar_w, ca.content_h);

    b32 thread_self_clears = (tab && cur_entry && cur_entry->kind == VIEW_THREAD &&
                              tab->has_thread && tab->thread.post_count > 0);
    if (!thread_self_clears) {
        PROF_BEGIN("canvas_clear");
        b32 has_sbar = (tab && cur_entry && cur_entry->kind == VIEW_CATALOG);
        draw_rect_fill(c, rect_make(0, ca.content_y, has_sbar ? viewport.w : c->w, ca.content_h), ui.th->page_bg);
        PROF_END();
    }

    if (tab && cur_entry && cur_entry->kind == VIEW_CATALOG) {
        PROF_BEGIN("draw_catalog_view");
        draw_catalog_view(&ui, tab, cur_entry, &ca, viewport, sbar_rect);
        PROF_END();
    } else if (tab && cur_entry && cur_entry->kind == VIEW_THREAD) {
        PROF_BEGIN("draw_thread_view");
        draw_thread_view(&ui, tab, cur_entry, &ca, viewport, sbar_rect);
        PROF_END();
    }
    draw_autoscroll_anchor(&ui, viewport);

    if (app->selection.state == SEL_DRAGGING && !inp->btn_down[OS_MBTN_LEFT]) {
        app->selection.state = (app->selection.start_idx != app->selection.end_idx) ? SEL_ACTIVE : SEL_IDLE;
    }
    if (!ca.hit_quote) {
        if (app->hover_quote.active && app->hover_quote.target_thread > 0 &&
            app->hover_pref_state == HOVER_PREF_ARMED) {
            app_clear_hover_prefetch(app);
        }
        app->hover_quote.active = 0;
    }
    if (!ca.hit_media && app->hover_media.active) hover_media_stop(app);
    if (!ca.hit_tooltip) app->hover_tooltip.active = 0;

    PROF_BEGIN("draw_status_and_popovers");
    draw_status_bar(&ui, &ca);
    draw_popovers(&ui, tab, &ca);
    PROF_END();

    if ((inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        if (!ca.selection_touched && !(ca.opened_ctx && app->ctx_menu.kind == CTX_KIND_SELECTION) &&
            app->selection.state != SEL_IDLE) {
            app->selection.state = SEL_IDLE;
            app->selection.click_count = 0;
            needs_redraw = 1;
        }
        if (!ca.textbox_clicked && !ca.clicked_chrome_toggle && app->focus != FOCUS_NONE) {
            b32 was_jump = (app->focus == FOCUS_JUMP);
            app->focus = FOCUS_NONE;
            if (was_jump && !ca.opened_ctx) app_sync_address_bar(app);
            needs_redraw = 1;
        }
    }

    /* 6. Floating hover overlays */
    if (app->popover == POP_NONE) {
        if (app->hover_quote.active) draw_quote_hovercard(app, tab, c, inp, now_sec, &needs_redraw);
        if (app->hover_media.active) draw_hover_media_overlay(app, c, now_sec, &needs_redraw);
        draw_hover_tooltip(&ui);
    }

    os_set_cursor(cursor);
    if (app->config_save_state == CFG_SAVE_IMMEDIATE ||
        (app->config_save_state == CFG_SAVE_DEBOUNCED && app->config_save_at > 0.0 && now_sec >= app->config_save_at)) {
        app_save_config(app);
        app->config_save_state = CFG_SAVE_CLEAN;
        app->config_save_at = 0.0;
    }

    app->last_frame_ms = (os_now_sec() - t_start) * POP_MS_PER_SEC;
    return needs_redraw;
}
