/*
 * Core Module: Popovers, Hover Tooltip, and Top-Level Frame Orchestrator (app_update_and_render).
 * Pure C11, zero JSON, zero libc, zero OS headers.
 */

#include "base/base_prof.h"
#include "app/chan_find.h"
#include "app/chan_ram_treemap.h"
#include "app/chan_gallery.h"
#include "app/chan_qr.h"
#include "app/chan_scroll_blit.h"

enum {
    POP_PAD_MIN         = 2,
    POP_ROW_MIN_H       = 15,
    POP_SET_PAD_X_MIN   = 6,
    POP_SET_PAD_Y_MIN   = 5,
    POP_SET_HDR_MIN     = 14,
    POP_SET_CHK_MIN_H   = 14,
    POP_SET_CHK1_MIN    = 15,
    POP_SET_CHK2_MIN    = 17,
    POP_SET_SPD_MIN     = 13,
    POP_SET_SLD_MIN     = 15,
    POP_SET_BTN_MIN_H   = 15,
    POP_SET_BTN_MIN_S   = 18,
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
    POP_UPD_BTN_MIN_W   = 76,
    POP_UPD_BOT_GAP     = 4,
    POP_BYTES_PER_KB    = 1024,
    POP_CLAMP_MARGIN    = 6,
    POP_EDGE_PAD        = 12,
    POP_SHADOW_ALPHA    = 55,
    POP_TIP_ALPHA       = 100,
    POP_SEARCH_MIN_H    = 15,
    POP_SEARCH_GAP_MIN  = 4,
    POP_SB_MIN_W        = 5,
    POP_LIST_MIN_SZ     = 40,
    POP_ROW_MIN_SZ      = 15,
    POP_ROW_PAD_MIN     = 3,
    POP_BOARD_CAP       = 16,
    POP_TIP_MIN_Y_OFF   = 3,
    POP_TIP_BELOW_MIN   = 14,
    POP_CLIP_MSG_CAP    = 128,
    POP_CONTENT_MIN_H   = 60,
    POP_VIEWPORT_MIN_W  = 100,
    POP_SBAR_MIN_W      = 8,
    POP_TOP_MIN_H       = 18,
    POP_TAB_MIN_H       = 17,
    POP_TOOL_MIN_H      = 18,
    POP_STATUS_MIN_H    = 15,
};

static const f32 POP_PAD_DP         = 4.0f;
static const f32 POP_TH_ROW_DP      = 23.0f;
static const f32 POP_SORT_ROW_DP    = 21.0f;
static const f32 POP_SET_PAD_X_DP   = 12.0f;
static const f32 POP_SET_PAD_Y_DP   = 8.0f;
static const f32 POP_SET_HDR_DP     = 20.0f;
static const f32 POP_SET_CHK_H_DP   = 18.0f;
static const f32 POP_SET_CHK1_DP    = 21.0f;
static const f32 POP_SET_CHK2_DP    = 23.0f;
static const f32 POP_SET_SPD_DP     = 17.0f;
static const f32 POP_SET_SLD_DP     = 21.0f;
static const f32 POP_SET_BTN_H_DP   = 20.0f;
static const f32 POP_SET_BTN_S_DP   = 26.0f;
static const f32 POP_SET_DIV_DP     = 7.0f;
static const f32 POP_BOARDS_W_DP    = 290.0f;
static const f32 POP_BOARDS_H_DP    = 420.0f;
static const f32 POP_BOARDS_GAP_DP  = 32.0f;
static const f32 POP_SET_W_DP       = 270.0f;
static const f32 POP_THEME_W_DP     = 126.0f;
static const f32 POP_SORT_W_DP      = 150.0f;
static const f32 POP_CTX_W_DP       = 168.0f;
static const f32 POP_UPD_BTN_W_DP   = 112.0f;
static const f32 POP_SHADOW_DP      = 2.0f;
static const f32 POP_SPD_SNAP       = 20.0f;
static const f32 POP_EPS_TINY       = 0.001f;
static const f32 POP_BOARD_PAD_DP   = 8.0f;
static const f32 POP_SEARCH_H_DP    = 20.0f;
static const f32 POP_LIST_GAP_DP    = 5.0f;
static const f32 POP_SB_W_DP        = 8.0f;
static const f32 POP_ROW_H_DP       = 20.0f;
static const f32 POP_WHEEL_STEP_DP  = 64.0f;
static const f32 POP_ROW_PAD_DP     = 6.0f;
static const f32 POP_TIP_PAD_X_DP   = 8.0f;
static const f32 POP_TIP_PAD_Y_DP   = 4.0f;
static const f32 POP_TIP_Y_OFF_DP   = 6.0f;
static const f32 POP_TIP_BELOW_DP   = 22.0f;
static const f32 POP_DT_MIN         = 0.001f;
static const f32 POP_DT_MAX         = 0.034f;
static const f32 POP_DT_MAX_MULT    = 2.0f;
static const f32 POP_DT_SNAP_LO     = 0.5f;
static const f32 POP_DT_SNAP_HI     = 1.5f;
static const f32 POP_DEFAULT_HZ     = 60.0f;
static const f32 POP_HZ_MIN         = 24.0f;
static const f32 POP_HZ_MAX         = 480.0f;
static const f64 POP_MS_PER_SEC     = 1000.0;
static const f32 POP_FIND_ANIM_RATE = 18.0f;
static const f32 POP_FIND_EPS       = 0.005f;
static const f32 POP_FIND_W_DP      = 320.0f;
static const f32 POP_FIND_H_DP      = 28.0f;
static const f32 POP_FIND_PAD_DP    = 8.0f;
enum { POP_FIND_MIN_W = 200, POP_FIND_MIN_H = 22, POP_FIND_MIN_PAD = 4 };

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
    CTX_OPEN_GALLERY,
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

#include "app/chan_settings_pop.h"
#include "app/chan_updater_pop.h"
#include "app/chan_hover_yt.h"

void draw_popovers(ChanUi *ui, BrowserTab *tab, ChromeAnchors *ca) {
    AppState *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 top_h = ca->top_h;
    i32 tabs_h = ca->tabs_h;
    const HistoryEntry *cur_entry = tab_cur_entry_c(tab);

    if (app->popover == POP_SORT && ca->sort_btn.w <= 0) app->popover = POP_NONE;
    if (app->popover == POP_NONE) return;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f13 = ui_font_px(z, app->tw.font_ui_md);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);

    i32 pop_pad_s  = ui_sc(z, POP_PAD_DP, POP_PAD_MIN);
    i32 th_row_h   = ui_sc(z, POP_TH_ROW_DP, POP_ROW_MIN_H);
    i32 sort_row_h = ui_sc(z, POP_SORT_ROW_DP, POP_ROW_MIN_H);
    i32 set_total_h = settings_popover_calc_h(app, tab, cur_entry, z);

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
        pop_rect = rect_clamp_in(rect_make(ca->sort_btn.x, nav_bot + 2, pw, ph), bounds, POP_CLAMP_MARGIN);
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
            if (!app->gallery.open && app->ctx_menu.post_no > 0 && tab && tab->has_thread) ctx_items++;
        }
        i32 pw = i32_min(ui_sc(z, POP_CTX_W_DP, POP_CTX_MIN_W), i32_max(POP_CTX_MIN_W, c->w - POP_EDGE_PAD));
        i32 ph = ctx_items * sort_row_h + pop_pad_s * 2;
        pop_rect = rect_clamp_in(rect_make(app->ctx_menu.x, app->ctx_menu.y, pw, ph), bounds, POP_CLAMP_MARGIN);
    } else if (app->popover == POP_UPDATER) {
        pop_rect = updater_popover_calc_rect(app, c->w, c->h, ca->status_h, z);
    }

    b32 click_in_popover = ui_region_contains(pop_rect, inp->mouse_x, inp->mouse_y);
    if (app->popover == POP_SETTINGS && app->settings_sub_open != SETTINGS_SUB_NONE) {
        Rect sub_rect = settings_popover_sub_rect(app, tab, pop_rect, bounds, z, c->w);
        if (sub_rect.w > 0 && ui_region_contains(sub_rect, inp->mouse_x, inp->mouse_y)) {
            click_in_popover = 1;
        }
    }
    b32 pop_allow_click = !ca->clicked_chrome_toggle && !ca->opened_ctx;
    if (pop_allow_click && !click_in_popover &&
        (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        app_close_popover(app, tab, 0);
        *ui->f.needs_redraw = 1;
        return;
    }

    UiFrame puf = ui->f;
    puf.allow_input = pop_allow_click;

    chan_surface_begin(c, CHAN_WT_POPOVER, STR("popover"), pop_rect, UI_WF_NONE);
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
        b32 sub_handled = 0;
        draw_settings_popover(ui, tab, cur_entry, ca, pop_rect, &puf, pop_allow_click, &sub_handled);
        (void)sub_handled;
    } else if (app->popover == POP_BOARDS) {
        i32 bpad = ui_sc(z, POP_BOARD_PAD_DP, POP_SEARCH_GAP_MIN);
        i32 sbox_h = ui_sc(z, POP_SEARCH_H_DP, POP_SEARCH_MIN_H);
        i32 list_gap = ui_sc(z, POP_LIST_GAP_DP, POP_SEARCH_GAP_MIN);
        i32 sb_w = ui_sc(z, POP_SB_W_DP, POP_SB_MIN_W);
        Rect inner = rect_pad(pop_rect, bpad);
        Rect sbox_r = rect_cut_top(&inner, sbox_h);
        if (ui_textbox(&puf, sbox_r, &app->board_search_box, STR("Search boards…"),
                       app->focus == FOCUS_BOARD_SEARCH)) {
            ca->textbox_clicked = 1;
            app->focus = FOCUS_BOARD_SEARCH;
            *ui->f.needs_redraw = 1;
        }

        (void)rect_cut_top(&inner, list_gap);
        Rect list_sb = rect_cut_right(&inner, sb_w);
        (void)rect_cut_right(&inner, 2);
        Rect list_r = rect_make(inner.x, inner.y, i32_max(POP_LIST_MIN_SZ, inner.w),
                                i32_max(POP_LIST_MIN_SZ, inner.h));
        list_sb = rect_make(list_r.x + list_r.w + 2, list_r.y, sb_w, list_r.h);

        Str q = str_trim(textbox_str(&app->board_search_box));
        i32 max_tier = q.len > 0 ? 2 : 0;
        i32 row_h = ui_sc(z, POP_ROW_H_DP, POP_ROW_MIN_SZ);
        isize match_cnt = 0;
        for (isize i = 0; i < app->board_count; ++i) {
            if (board_filter_tier(app, &app->boards[i], q) >= 0) match_cnt++;
        }
        f32 tot_h = (f32)(match_cnt * row_h);
        f32 max_s = f32_max(0.0f, tot_h - (f32)list_r.h);
        if (ui_region_contains(list_r, inp->mouse_x, inp->mouse_y) && f32_abs(inp->scroll_y) > POP_EPS_TINY) {
            app->board_pop_scroll.target_y = f32_clamp(0.0f, app->board_pop_scroll.target_y + inp->scroll_y * POP_WHEEL_STEP_DP * z, max_s);
            *ui->f.needs_redraw = 1;
        }
        if (smooth_scroll_step(&app->board_pop_scroll, max_s, ui->f.dt, app->scroll_smooth)) *ui->f.needs_redraw = 1;

        b32 any_row_hot = ui_region_contains(list_r, inp->mouse_x, inp->mouse_y);
        UiFrame list_f = puf;
        list_f.allow_input = any_row_hot;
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
                if (is_top && !any_row_hot) draw_rect_fill(c, rr, th->reply_hl_bg);
                Str lbl = b->ws_board ? str_fmt(&app->frame, "/%.*s/ - %.*s", (i32)b->code.len, b->code.cdata, (i32)b->title.len, b->title.cdata)
                                      : str_fmt(&app->frame, "/%.*s/ - %.*s [NSFW]", (i32)b->code.len, b->code.cdata, (i32)b->title.len, b->title.cdata);
                UiBtnResult rres = ui_list_row(&list_f, rr, lbl, STR_EMPTY, f12, 0, pop_allow_click);
                if (rres.clicked || rres.middle_clicked) {
                    char bc[POP_BOARD_CAP];
                    cstr_copy(bc, (isize)sizeof(bc), b->code);
                    if (rres.middle_clicked) app_create_tab(app, VIEW_CATALOG, bc, 0, STR_EMPTY, 0, 0, 1);
                    else tab_navigate_catalog(app, app->active_tab, bc, 0);
                    app->popover = POP_NONE;
                    app->focus = FOCUS_NONE;
                    pop_allow_click = 0;
                    *ui->f.needs_redraw = 1;
                }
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
            if (!app->gallery.open && app->ctx_menu.post_no > 0 && tab && tab->has_thread) {
                acts[ni] = CTX_OPEN_GALLERY;
                labels[ni++] = "Open in gallery";
            }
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
            } else if (act == CTX_OPEN_GALLERY && tab) {
                gallery_open(app, tab, app->ctx_menu.post_no, ui->now_sec);
            }
            app->popover = POP_NONE;
            *ui->f.needs_redraw = 1;
        }
    } else if (app->popover == POP_UPDATER) {
        draw_updater_popover(ui, &puf, ca, pop_rect);
    }
    chan_surface_end(c);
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
    i32 ty = 0;
    if (app->hover_tooltip.place_below) {
        ty = app->hover_tooltip.anchor_y + ui_sc(z, POP_TIP_Y_OFF_DP, POP_TIP_MIN_Y_OFF);
        if (ty + th_box > c->h - POP_CLAMP_MARGIN) {
            ty = app->hover_tooltip.anchor_y - th_box - ui_sc(z, POP_TIP_Y_OFF_DP, POP_TIP_MIN_Y_OFF);
        }
    } else {
        ty = app->hover_tooltip.anchor_y - th_box - ui_sc(z, POP_TIP_Y_OFF_DP, POP_TIP_MIN_Y_OFF);
        if (ty < POP_CLAMP_MARGIN) ty = app->hover_tooltip.anchor_y + ui_sc(z, POP_TIP_BELOW_DP, POP_TIP_BELOW_MIN);
    }
    Rect box = rect_clamp_in(rect_make(tx, ty, tw, th_box), rect_make(0, 0, c->w, c->h), POP_CLAMP_MARGIN);
    chan_surface_begin(c, CHAN_WT_HOVERCARD, STR("tooltip"), box, UI_WF_NONE);
    draw_rect_fill(c, rect_make(box.x + 2, box.y + 2, box.w, box.h), rgba(0, 0, 0, POP_TIP_ALPHA));
    draw_rect_fill(c, box, th->bar_bg);
    draw_rect_outline(c, box, th->preview_border, 1);
    draw_text(c, OS_FONT_REGULAR, f12, box.x + tpad_x, box.y + tpad_y, tip, th->text);
    chan_surface_end(c);
}

b32 app_update_and_render(AppState *app, const OS_Input *inp, SwCanvas *c, f64 now_sec) {
    f64 t_start = os_now_sec();
    f32 hz = (inp && inp->refresh_hz > 1.0f) ? inp->refresh_hz : POP_DEFAULT_HZ;
    f32 nom_dt = 1.0f / f32_clamp(POP_HZ_MIN, hz, POP_HZ_MAX);
    f32 dt = nom_dt;
    if (app->last_time_sec > 0.0 && app->prev_frame_animating) {
        f32 raw_dt = (f32)(now_sec - app->last_time_sec);
        if (raw_dt >= nom_dt * POP_DT_SNAP_LO && raw_dt <= nom_dt * POP_DT_SNAP_HI) {
            dt = nom_dt;
        } else {
            f32 max_dt = f32_min(POP_DT_MAX, nom_dt * POP_DT_MAX_MULT);
            dt = f32_clamp(POP_DT_MIN, raw_dt, max_dt);
        }
    }
    app->last_time_sec = now_sec;
    arena_reset(&app->frame);
    if (c) c->img_cache = &app->img_scale_cache;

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
    if (chan_updater_poll(&app->updater)) needs_redraw = 1;
    if (now_sec - app->last_rss_check_t >= app->tw.rss_poll_sec) {
        app->last_rss_check_t = now_sec;
        app->rss_mb = os_rss_mb();
    }
    app_tick_auto_refresh(app, now_sec);
    if (!inp->focused || !inp->mouse_in_window) {
        hover_media_stop(app);
        app_clear_hover_prefetch(app);
        app->hover_quote.active = 0;
        app->hover_yt.active = 0;
        app->hover_tooltip.active = 0;
    }
    BrowserTab *tab = app_cur_tab(app);
    const HistoryEntry *cur_entry = tab_cur_entry_c(tab);
    if (qr_poll_events(app, tab, cur_entry, now_sec)) needs_redraw = 1;
    b32 autoscroll_swallow = chan_tick_autoscroll(app, tab, inp, &needs_redraw);
    b32 over_float = 0;
    if (app->popover == POP_NONE && c) {
        i32 st_h = ui_sc(app->zoom, app->tw.status_bar_h, POP_STATUS_MIN_H);
        if (app->ram_treemap_open) {
            over_float |= ui_region_contains(ram_treemap_panel_rect(app, c->w, c->h, st_h), inp->mouse_x, inp->mouse_y);
        }
        if (app->qr_open) {
            i32 top_y = ui_sc(app->zoom, app->tw.tab_bar_h, POP_TAB_MIN_H) + ui_sc(app->zoom, app->tw.top_bar_h, POP_TOP_MIN_H);
            over_float |= ui_region_contains(qr_panel_rect(app, c->w, c->h, top_y, st_h), inp->mouse_x, inp->mouse_y);
        }
    }
    if (!autoscroll_swallow && !over_float && inp->btn_pressed[OS_MBTN_BACK]) app_go_back(app);
    if (!autoscroll_swallow && !over_float && inp->btn_pressed[OS_MBTN_FWD])  app_go_forward(app);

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
        (app->focus == FOCUS_QUICK_BOARDS && app->popover != POP_SETTINGS) ||
        (app->focus == FOCUS_FONT_SEARCH && (app->popover != POP_SETTINGS || app->settings_sub_open != SETTINGS_SUB_FONT)) ||
        (focus_is_qr(app->focus) && (!app->qr_open || app->popover != POP_NONE)) ||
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
            chan_handle_filter_box_input(app, tab, cur_entry, inp, &needs_redraw);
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
        } else if (app->focus == FOCUS_QUICK_BOARDS) {
            if (textbox_handle_input(&app->quick_boards_box, inp, &app->frame, &submit)) {
                cstr_copy(app->quick_boards, (isize)sizeof(app->quick_boards), textbox_str(&app->quick_boards_box));
                app->config_save_state = CFG_SAVE_IMMEDIATE;
                needs_redraw = 1;
            }
            if (submit) {
                app->focus = FOCUS_NONE;
                needs_redraw = 1;
            }
        } else if (app->focus == FOCUS_FONT_SEARCH) {
            settings_handle_font_search_input(app, inp, &needs_redraw);
        } else if (focus_is_qr(app->focus)) {
            qr_handle_input(app, tab, inp, now_sec, &needs_redraw);
        }
    }

    i32 key_scroll_dir = 0;
    b32 gal_keys_used = (app->gallery.open && !in_text_box && app->popover == POP_NONE)
                            ? gallery_handle_keys(app, tab, inp, now_sec, &needs_redraw)
                            : 0;
    for (isize i = 0; !gal_keys_used && i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl = (m & OS_MOD_CTRL) != 0;
        b32 alt  = (m & OS_MOD_ALT) != 0;
        b32 shift = (m & OS_MOD_SHIFT) != 0;

        if (k == OS_KEY_ESCAPE) {
            if (app->settings_sub_open != SETTINGS_SUB_NONE) {
                settings_revert_preview(app, tab, 0);
                app->settings_sub_open = SETTINGS_SUB_NONE;
                if (app->focus == FOCUS_FONT_SEARCH) app->focus = FOCUS_NONE;
                needs_redraw = 1;
                continue;
            }
            if (app->popover == POP_NONE && !app->find_open && app->qr_open &&
                (app->focus == FOCUS_NONE || focus_is_qr(app->focus))) {
                qr_close(app);
                needs_redraw = 1;
                continue;
            }
            b32 was_jump = (app->focus == FOCUS_JUMP);
            b32 was_filter = (app->find_open || app->focus == FOCUS_FILTER);
            app_close_popover(app, tab, 0);
            app->focus = FOCUS_NONE;
            if (was_jump) app_sync_address_bar(app);
            if (was_filter) {
                if (tab) {
                    b32 in_th = (cur_entry && cur_entry->kind == VIEW_THREAD);
                    textbox_clear(&tab->filter_box);
                    tab->find_match_idx = 0;
                    tab->find_match_count = 0;
                    tab->pending_find_action = FIND_ACT_NONE;
                    if (!in_th) {
                        if (tab->has_filter_saved_scroll) {
                            tab->scroll.cur_y = tab->filter_saved_scroll_y;
                            tab->scroll.target_y = tab->filter_saved_scroll_y;
                            tab->has_filter_saved_scroll = 0;
                        }
                        tab->layout_gen++;
                        app_sync_address_bar(app);
                    }
                }
                app->find_open = 0;
            }
            hover_media_stop(app);
            app->hover_quote.active = 0;
            app->hover_yt.active = 0;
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
            tab_fetch_current(app, app->active_tab, 1);
        } else if (k == OS_KEY_F11 && !ctrl && !alt && !shift) {
            os_window_toggle_fullscreen();
            needs_redraw = 1;
        } else if (ctrl && k == OS_KEY_F) {
            app_close_popover(app, tab, 0);
            app->find_open = 1;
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
            if (!shift && !in_text_box && app->popover == POP_NONE && k == OS_KEY_G &&
                tab && cur_entry && cur_entry->kind == VIEW_THREAD && tab->has_thread) {
                gallery_toggle(app, tab, now_sec);
                needs_redraw = 1;
            } else if (!shift && !in_text_box && app->popover == POP_NONE && k == OS_KEY_Q &&
                       cur_entry && cur_entry->board[0]) {
                qr_toggle(app, tab, cur_entry);
                needs_redraw = 1;
            } else if (k == OS_KEY_PAGE_DOWN) key_scroll_dir = 1;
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
    ca.tool_h   = 0;
    ca.status_h = ui_sc(ui.f.scale, app->tw.status_bar_h, POP_STATUS_MIN_H);
    Rect screen = rect_make(0, 0, c->w, c->h);
    (void)rect_cut_top(&screen, ca.tabs_h);
    (void)rect_cut_top(&screen, ca.top_h);
    (void)rect_cut_bottom(&screen, ca.status_h);
    ca.content_y = screen.y;
    ca.content_h = i32_max(POP_CONTENT_MIN_H, screen.h);

    /* Animate floating find bar */
    f32 find_target = app->find_open ? 1.0f : 0.0f;
    f32 find_diff = find_target - app->find_anim;
    if (f32_abs(find_diff) > POP_FIND_EPS) {
        f32 k = f32_min(1.0f, dt * POP_FIND_ANIM_RATE);
        app->find_anim += find_diff * k;
        if (f32_abs(find_target - app->find_anim) <= POP_FIND_EPS) app->find_anim = find_target;
        needs_redraw = 1;
    } else {
        app->find_anim = find_target;
    }

    /* 5. Chrome bars (tabs on top + navigation bar below) & active view */
    u64 chrome_sig = 0;
    if (scroll_blit_can_skip_chrome(app, c, tab, cur_entry, inp, ca.content_y, &chrome_sig)) {
        app_tick_background_tasks(app, ui.now_sec);
    } else {
        PROF_BEGIN("draw_chrome");
        UI_VERIFY_LAYER(c, UI_LAYER_CHROME);
        draw_tab_bar(&ui, cur_entry, &ca);
        tab = app_cur_tab(app);
        cur_entry = tab_cur_entry_c(tab);
        draw_top_bar(&ui, tab, cur_entry, &ca);
        scroll_blit_record_chrome(app, c, inp, ca.content_y, chrome_sig);
        PROF_END();
    }
    canvas_reset_dirty_y(c);

    i32 scroll_bar_w = ui_sc(ui.f.scale, app->tw.sbar_w, POP_SBAR_MIN_W);
    Rect content_area = rect_make(0, ca.content_y, c->w, ca.content_h);
    Rect sbar_rect = rect_cut_right(&content_area, scroll_bar_w);
    Rect viewport = content_area;
    if (viewport.w < POP_VIEWPORT_MIN_W) {
        viewport.w = POP_VIEWPORT_MIN_W;
        sbar_rect.x = viewport.w;
    }

    if (!app->gallery.open && (app->find_anim > POP_FIND_EPS || app->find_open)) {
        i32 fw = i32_min(ui_sc(ui.f.scale, POP_FIND_W_DP, POP_FIND_MIN_W),
                         i32_max(POP_FIND_MIN_W, viewport.w - POP_EDGE_PAD));
        i32 fh = ui_sc(ui.f.scale, POP_FIND_H_DP, POP_FIND_MIN_H);
        i32 fpad = ui_sc(ui.f.scale, POP_FIND_PAD_DP, POP_FIND_MIN_PAD);
        i32 fx = viewport.x + viewport.w - fw - fpad;
        i32 fy = viewport.y - fh + (i32)((f32)fh * app->find_anim + 0.5f);
        ca.find_rect = rect_make(fx, fy, fw, fh);
        ca.hit_find_overlay = ui_region_contains(ca.find_rect, inp->mouse_x, inp->mouse_y);
    }

    if (app->ram_treemap_open) {
        ca.ram_tm_rect = ram_treemap_panel_rect(app, c->w, c->h, ca.status_h);
        ca.hit_ram_treemap = ui_region_contains(ca.ram_tm_rect, inp->mouse_x, inp->mouse_y);
        if (ca.hit_ram_treemap) ca.scroll_consumed = 1;
    }
    if (app->qr_open) {
        ca.qr_rect = qr_panel_rect(app, c->w, c->h, ca.content_y, ca.status_h);
        ca.hit_qr = ui_region_contains(ca.qr_rect, inp->mouse_x, inp->mouse_y);
        if (ca.hit_qr) ca.scroll_consumed = 1;
    }
    if (app->gallery.open && (!tab || !cur_entry || cur_entry->kind != VIEW_THREAD ||
                              !tab->has_thread || app->gallery.owner_tab_id != tab->tab_id)) {
        gallery_close(app);
    }
    UI_VERIFY_LAYER(c, UI_LAYER_BG);
    b32 view_self_clears = app->gallery.open || (tab && cur_entry &&
                            ((cur_entry->kind == VIEW_THREAD && tab->has_thread && tab->thread.post_count > 0) ||
                             (cur_entry->kind == VIEW_CATALOG && app_find_catalog(app, cur_entry->board) != 0)));
    if (!view_self_clears) {
        PROF_BEGIN("canvas_clear");
        draw_rect_fill(c, rect_make(0, ca.content_y, c->w, ca.content_h), ui.th->page_bg);
        PROF_END();
    } else if (!app->gallery.open && sbar_rect.w > 0 && sbar_rect.h > 0) {
        draw_rect_fill(c, sbar_rect, ui.th->page_bg);
    }
    UI_VERIFY_LAYER(c, UI_LAYER_CONTENT);
    ChanUi view_ui = ui;
    if (ca.hit_find_overlay || ca.hit_ram_treemap || ca.hit_qr) view_ui.f.allow_input = 0;

    if (app->gallery.open && tab && cur_entry && cur_entry->kind == VIEW_THREAD) {
        PROF_BEGIN("draw_gallery_view");
        draw_gallery_view(&view_ui, tab, cur_entry, &ca, rect_make(0, ca.content_y, c->w, ca.content_h));
        PROF_END();
    } else if (tab && cur_entry && cur_entry->kind == VIEW_CATALOG) {
        PROF_BEGIN("draw_catalog_view");
        draw_catalog_view(&view_ui, tab, cur_entry, &ca, viewport, sbar_rect);
        PROF_END();
    } else if (tab && cur_entry && cur_entry->kind == VIEW_THREAD) {
        PROF_BEGIN("draw_thread_view");
        draw_thread_view(&view_ui, tab, cur_entry, &ca, viewport, sbar_rect);
        PROF_END();
    }
    UI_VERIFY_LAYER(c, UI_LAYER_OVERLAY);
    if (!app->gallery.open) {
        draw_autoscroll_anchor(&ui, viewport);
        draw_find_overlay(&ui, tab, cur_entry, &ca, viewport);
    }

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
    if (!ca.hit_yt) app->hover_yt.active = 0;
    if (!ca.hit_tooltip) {
        app->hover_tooltip.active = 0;
        app->hover_tooltip.place_below = 0;
    }

    PROF_BEGIN("draw_status_and_popovers");
    UI_VERIFY_LAYER(c, UI_LAYER_CHROME);
    draw_status_bar(&ui, &ca);
    UI_VERIFY_LAYER(c, UI_LAYER_OVERLAY);
    draw_ram_treemap_panel(&ui, &ca);
    draw_qr_panel(&ui, tab, cur_entry, &ca);
    UI_VERIFY_LAYER(c, UI_LAYER_POPOVER);
    draw_popovers(&ui, tab, &ca);
    PROF_END();

    if ((inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_RIGHT])) {
        if (!ca.selection_touched && !(ca.opened_ctx && app->ctx_menu.kind == CTX_KIND_SELECTION) &&
            app->selection.state != SEL_IDLE) {
            app->selection.state = SEL_IDLE;
            app->selection.click_count = 0;
            needs_redraw = 1;
        }
        if (!ca.textbox_clicked && !ca.clicked_chrome_toggle &&
            !(ca.hit_find_overlay && app->focus == FOCUS_FILTER && app->find_open) &&
            app->focus != FOCUS_NONE) {
            b32 was_jump = (app->focus == FOCUS_JUMP);
            app->focus = FOCUS_NONE;
            if (was_jump && !ca.opened_ctx) app_sync_address_bar(app);
            needs_redraw = 1;
        }
        if (!ca.hit_find_overlay && app->find_open && tab &&
            str_trim(textbox_str(&tab->filter_box)).len == 0) {
            app->find_open = 0;
            needs_redraw = 1;
        }
    }

    /* 6. Floating hover overlays */
    if (app->popover == POP_NONE && !ca.hit_ram_treemap && !ca.hit_qr) {
        UI_VERIFY_LAYER(c, UI_LAYER_TOOLTIP);
        if (app->hover_quote.active) draw_quote_hovercard(app, tab, c, viewport, inp, now_sec, &needs_redraw);
        if (app->hover_media.active) draw_hover_media_overlay(app, c, now_sec, &needs_redraw);
        if (app->hover_yt.active) draw_hover_yt_overlay(app, c, viewport, now_sec, &needs_redraw);
        draw_hover_tooltip(&ui);
    }
    if (!view_ui.has_dirty_strip) chan_image_end_frame();
    if (c->dirty_min_y < ca.content_y) scroll_blit_invalidate_chrome_buf(app, c);
    app_sync_frame_theme(app, app_theme(app));
    os_set_cursor(cursor);
    if (app->config_save_state == CFG_SAVE_IMMEDIATE ||
        (app->config_save_state == CFG_SAVE_DEBOUNCED && app->config_save_at > 0.0 && now_sec >= app->config_save_at)) {
        app_save_config(app);
        app->config_save_state = CFG_SAVE_CLEAN;
        app->config_save_at = 0.0;
    }
    app->prev_frame_animating = needs_redraw ? 1 : 0;
    app->last_frame_ms = (os_now_sec() - t_start) * POP_MS_PER_SEC;
    return needs_redraw;
}
