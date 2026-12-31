/*
 * Chrome Bars (Top, Tab, Status), Catalog Grid, and Virtualized Thread Stream (Pure C11).
 * Zero OS headers, zero JSON, zero libc.
 */

#include "base/base_prof.h"
#include "app/chan_find.h"
#include "app/chan_cat_cache.h"
#include "app/chan_ram_treemap.h"
#include "app/chan_gallery.h"
#include "app/chan_qr.h"

enum {
    VW_MIN_BTN_H = 12, VW_MIN_NAV_W = 18, VW_MIN_GAP_S = 2, VW_MIN_GAP_M = 2, VW_MIN_GAP_L = 3,
    VW_MIN_BAR_PAD_Y = 2,
    VW_MIN_SET_W = 52, VW_MIN_ZPM_W = 16,
    VW_MIN_JUMP_W = 96, VW_MIN_JUMP_DEF = 180, VW_MIN_QB_PAD = 8, VW_MIN_QB_ROOM = 24, VW_MIN_QB_CW = 4,
    VW_MIN_QB_END = 4, VW_MIN_TAB_RES = 10, VW_MIN_TAB_CAP = 110,
    VW_MIN_TAB_XW = 12, VW_MIN_TAB_XOFF = 14, VW_MIN_TAB_TPAD = 4, VW_MIN_TAB_W = 52,
    VW_MIN_CAT_TAB_W = 72, VW_MIN_TAB_TW_PAD = 20, VW_MIN_TAB_X_H = 10, VW_MIN_TAB_CLIP = 18,
    VW_MIN_NEW_TAB_H = 12, VW_MIN_TITLE_X = 5,
    VW_TOP_NAV_COUNT = 4, VW_MIN_EMPTY_PAD = 12,
    VW_FIND_MIN_W = 160, VW_FIND_MIN_H = 22, VW_FIND_BTN_MIN_W = 18,
    VW_FIND_SCROLL_TOP_PAD = 12, VW_FIND_SCROLL_BOT_PAD = 24,
    VW_CAT_MARGIN_MIN = 8, VW_CAT_ROW_GAP_MIN = 10, VW_CAT_CARD_W_MIN = 105, VW_CAT_THUMB_MIN = 72,
    VW_CAT_CARD_H_MIN = 170, VW_CAT_STATS_PX_MIN = 9, VW_CAT_STATS_PX_MAX = 36,
    VW_CAT_TEASER_PX_MAX = 40, VW_CAT_IMG_MIN = 36, VW_CAT_SHADOW_A = 45, VW_CAT_BADGE_A = 195,
    VW_CAT_FLAG_A = 180, VW_CAT_FLAG_COLOR = 0x8FD3FF, VW_CAT_THUMB_GAP = 5, VW_CAT_STATS_GAP = 3,
    VW_CAT_LINE_MIN_H = 10, VW_CAT_WRAP_PAD = 6, VW_CAT_TITLE_SLICE = 36, VW_CAT_TURL_CAP = 384,
    VW_TH_REPLY_IND_MIN = 12, VW_TH_REPLY_GAP_MIN = 3, VW_TH_POST_MAX_MIN = 260,
    VW_TH_OP_EDGE = 16, VW_TH_REPLY_EDGE = 18, VW_TH_UNREAD_MIN = 18, VW_TH_START_Y = 6,
    VW_TH_BOT_PAD = 32, VW_TH_JUMP_PAD = 20, VW_TH_CULL_PAD = 40, VW_TH_OP_X = 8,
    VW_ST_TRIM_MIN_W = 46, VW_ST_TRIM_MIN_H = 12, VW_CAT_THUMB_ASPECT_N = 3, VW_CAT_THUMB_ASPECT_D = 4,
    VW_DRAG_TAB_THRESH = 6, VW_TAB_DEAD_R = 220, VW_TAB_DEAD_G = 75, VW_TAB_DEAD_B = 75,
    VW_ST_VER_MIN_W = 48, VW_TAB_IND_W = 3, VW_TAB_IND_CAP_W = 7, VW_TAB_IND_CAP_H = 3,
    VW_TAB_DRAG_SHADOW_A = 55, VW_TAB_DRAG_GHOST_A = 235, VW_TAB_DRAG_DIM_A = 110, VW_TAB_STRIPE_H = 2,
    VW_MIN_WIN_DRAG_W = 24, VW_MIN_WIN_ICON = 7, VW_MIN_TAB_TOP_PAD = 2,
    VW_WIN_BTN_COUNT = 3, VW_WIN_RESTORE_OFF = 2, VW_WIN_UNFOCUSED_A = 155,
    VW_WIN_CLOSE_HEX = 0xE81123, VW_WIN_CLOSE_FG_HEX = 0xFFFFFF,
    VW_PREF_IMG_W = 1920, VW_PREF_IMG_H = 1080, VW_PREF_IMG_MAX = 64,
};

static const f32 VW_PCT_SCALE = 100.0f;
static const f64 VW_SESSION_DIRTY_SEC = 1.5;
static const f32 VW_GAP_S_DP = 3.0f, VW_GAP_M_DP = 4.0f, VW_GAP_L_DP = 6.0f, VW_NAV_W_DP = 26.0f;
static const f32 VW_SET_W_DP = 78.0f, VW_ZPM_W_DP = 24.0f;
static const f32 VW_JUMP_DEF_DP = 320.0f, VW_QB_PAD_DP = 14.0f;
static const f32 VW_QB_ROOM_DP = 40.0f, VW_QB_END_DP = 8.0f, VW_TAB_RES_DP = 16.0f;
static const f32 VW_TAB_CAP_DP = 200.0f, VW_TAB_XW_DP = 16.0f, VW_TAB_XOFF_DP = 20.0f, VW_TAB_TPAD_DP = 7.0f;
static const f32 VW_TAB_MIN_W_DP = 86.0f, VW_CAT_TAB_W_DP = 118.0f, VW_TAB_TW_PAD_DP = 32.0f, VW_TAB_CLIP_DP = 26.0f;
static const f32 VW_TITLE_X_DP = 10.0f, VW_REF_W_DP = 68.0f;
static const f32 VW_EMPTY_PAD_DP = 24.0f, VW_CNT_PAD_DP = 12.0f;
static const f32 VW_FIND_W_DP = 320.0f, VW_FIND_H_DP = 28.0f, VW_FIND_BTN_W_DP = 22.0f, VW_FIND_ANIM_EPS = 0.005f;
static const f32 VW_FIND_SCROLL_FRAC = 0.35f;
static const f32 VW_TH_UNREAD_DP = 28.0f, VW_GAP_XS_DP = 2.0f;
static const f32 VW_WIN_DRAG_MIN_DP = 40.0f, VW_WIN_ICON_DP = 9.0f;
static const f32 VW_TAB_TOP_PAD_DP = 3.0f, VW_BAR_PAD_Y_DP = 3.0f, VW_WIN_STROKE_BIAS = 0.25f, VW_WIN_CLOSE_THICK = 1.1f;

#include "app/chan_chrome.h"
#include "app/chan_scroll_blit.h"
#include "app/chan_thumb_prefetch.h"
#include "app/chan_classic_view.h"

static inline f64 catalog_thread_ppm(const Post *p, i64 now_unix) {
    static const f64 VW_PPM_SEC_PER_MIN = 60.0;
    if (!p || p->time <= 0) return 0.0;
    f64 age_min = f64_max(1.0, (f64)(now_unix - p->time) / VW_PPM_SEC_PER_MIN);
    return (f64)(p->replies + 1) / age_min;
}

void draw_catalog_view(ChanUi *ui, BrowserTab *tab, const HistoryEntry *cur_entry, ChromeAnchors *ca,
                       Rect viewport, Rect sbar_rect) {
    AppState *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f10 = ui_font_px(z, app->tw.font_badge);
    i32 f14 = ui_font_px(z, app->tw.font_ui_lg);
    OS_FontMetrics fm10 = os_font_metrics(OS_FONT_BOLD, f10);

    CatalogData *cat = app_find_catalog(app, cur_entry->board);
    if (!cat || cat->thread_count == 0) {
        chan_surface_begin(c, CHAN_WT_VIEWPORT, STR("catalog_empty"), viewport, UI_WF_NONE);
        draw_rect_fill(c, viewport, th->page_bg);
        Str msg = tab->error_msg[0] ? str_from_cstr(tab->error_msg)
                                    : ((tab->fetch_state == TAB_FETCH_LOADING) ? STR("Loading catalog…") : STR("No threads loaded"));
        draw_text(c, OS_FONT_REGULAR, f14, ui_sc(z, VW_EMPTY_PAD_DP, VW_MIN_EMPTY_PAD), ca->content_y + ui_sc(z, VW_EMPTY_PAD_DP, VW_MIN_EMPTY_PAD), msg, th->muted_text);
        chan_surface_end(c);
        ui_scrollbar(&ui->f, sbar_rect, (f32)viewport.h, (f32)viewport.h, &tab->scroll);
        scroll_blit_record(app, c, tab, cur_entry, viewport, 0, 0, *ui->f.cursor);
        return;
    }

    Str q = str_trim(textbox_str(&tab->filter_box));
    PROF_BEGIN("catalog_sort_filter");
    i32 *idxs = arena_push_raw(&app->frame, i32, cat->thread_count);
    isize shown = 0;
    for (isize i = 0; i < cat->thread_count; ++i) {
        if (app_is_thread_hidden(app, cat->board, cat->threads[i].no)) continue;
        if (q.len == 0 || str_contains_nocase(cat->threads[i].search_blob, q)) {
            idxs[shown++] = (i32)i;
        }
    }

    if (tab->sort_mode != SORT_BUMP) {
        i64 now_unix = (tab->sort_mode == SORT_PPM) ? os_unix_time_sec() : 0;
        for (isize i = 1; i < shown; ++i) {
            i32 key = idxs[i];
            const Post *kp = &cat->threads[key];
            isize j = i - 1;
            while (j >= 0) {
                const Post *jp = &cat->threads[idxs[j]];
                b32 swap = 0;
                switch (tab->sort_mode) {
                    case SORT_LAST_REPLY: swap = jp->last_modified < kp->last_modified; break;
                    case SORT_REPLIES:    swap = jp->replies < kp->replies; break;
                    case SORT_IMAGES:     swap = jp->images < kp->images; break;
                    case SORT_CREATION:   swap = jp->time < kp->time; break;
                    case SORT_PPM:        swap = catalog_thread_ppm(jp, now_unix) < catalog_thread_ppm(kp, now_unix); break;
                    default: break;
                }
                if (!swap) break;
                idxs[j + 1] = idxs[j];
                j--;
            }
            idxs[j + 1] = key;
        }
    }
    PROF_END();

    if (app->board_view_mode == BOARD_DISP_CLASSIC) {
        draw_classic_board_view(ui, tab, cur_entry, ca, viewport, sbar_rect, cat, idxs, shown);
        return;
    }

    i32 margin_x  = i32_max(VW_CAT_MARGIN_MIN,  (i32)(app->tw.catalog_margin_x * z));
    i32 col_gap   = i32_max(VW_CAT_MARGIN_MIN,  (i32)(app->tw.catalog_col_gap * z));
    i32 row_gap   = i32_max(VW_CAT_ROW_GAP_MIN, (i32)(app->tw.catalog_row_gap * z));
    i32 card_w    = i32_max(VW_CAT_CARD_W_MIN,  (i32)(app->tw.catalog_card_w * z));
    i32 thumb_max = i32_max(VW_CAT_THUMB_MIN,   (i32)(app->tw.catalog_thumb_max * z));
    i32 card_h    = i32_max(VW_CAT_CARD_H_MIN,  (i32)(app->tw.catalog_card_h * z));

    i32 avail_w = i32_max(card_w, viewport.w - margin_x * 2);
    i32 cols = i32_max(1, (avail_w + col_gap) / (card_w + col_gap));
    i32 grid_w = cols * card_w + (cols - 1) * col_gap;
    i32 grid_x0 = margin_x + i32_max(0, (avail_w - grid_w) / 2);

    i32 rows = (i32)((shown + cols - 1) / cols);
    f32 total_h = (f32)(margin_x * 2 + rows * card_h + i32_max(0, rows - 1) * row_gap);
    f32 max_scroll = f32_max(0.0f, total_h - (f32)viewport.h);

    f32 prev_scroll_target = tab->scroll.target_y;
    chan_handle_scroll(ui, &tab->scroll, viewport, max_scroll, ca->key_scroll_dir, ca->scroll_consumed, 1);
    (void)ui_scrollbar_update(&ui->f, sbar_rect, total_h, (f32)viewport.h, &tab->scroll);

    b32 cat_any_btn = inp->btn_down[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_LEFT] ||
                      inp->btn_pressed[OS_MBTN_MIDDLE] || inp->btn_pressed[OS_MBTN_RIGHT];
    b32 cat_gliding = (!cat_any_btn && smooth_scroll_is_gliding(&tab->scroll));
    if (cat_gliding || tab->scroll.dragging_bar) {
        hover_media_stop(app);
        app->hover_quote.active = 0;
        app->hover_yt.active = 0;
        app->hover_tooltip.active = 0;
    }
    i32 cur_scroll_px = (i32)(tab->scroll.cur_y + 0.5f);
    Rect dirty_strip = {0};
    b32 blit_ok = scroll_blit_try_shift(app, c, tab, cur_entry, inp, viewport, cur_scroll_px,
                                        th->page_bg, &dirty_strip);
    if (!blit_ok) app->scroll_blit.had_pending_media = 0;
    chan_surface_begin(c, CHAN_WT_VIEWPORT, STR("catalog"), viewport, UI_WF_NONE);
    if (!blit_ok) {
        draw_rect_fill(c, viewport, th->page_bg);
    }
    ui->has_dirty_strip = blit_ok;
    ui->dirty_strip = dirty_strip;

    i32 row_stride = card_h + row_gap;
    i32 first_row = i32_max(0, (i32)((tab->scroll.cur_y - margin_x) / (f32)row_stride));
    i32 last_row  = i32_min(rows - 1, (i32)((tab->scroll.cur_y + viewport.h) / (f32)row_stride) + 1);

    f32 fs = app_font_scale(app);
    i32 stats_px  = i32_clamp(VW_CAT_STATS_PX_MIN, (i32)(app->tw.font_cat_stats * z * fs + 0.5f), VW_CAT_STATS_PX_MAX);
    i32 teaser_px = i32_clamp(VW_CAT_STATS_PX_MIN, (i32)(app->tw.font_cat_teaser * z * fs + 0.5f), VW_CAT_TEASER_PX_MAX);
    OS_FontMetrics fm_st = os_font_metrics(OS_FONT_BOLD, stats_px);
    OS_FontMetrics fm_ts = os_font_metrics(OS_FONT_REGULAR, teaser_px);

    canvas_push_clip(c, blit_ok ? dirty_strip : viewport);
    i64 open_th_no = 0;
    Str open_th_title = STR_EMPTY;
    b32 open_th_new_tab = 0;

    for (i32 r = first_row; r <= last_row; ++r) {
        if (blit_ok) {
            i32 row_top = viewport.y + margin_x + r * row_stride - cur_scroll_px;
            i32 row_bot = row_top + card_h;
            if (row_bot <= dirty_strip.y || row_top >= dirty_strip.y + dirty_strip.h) {
                b32 under_find = (ca->find_rect.w > 0 && ui_region_contains(ca->find_rect, inp->mouse_x, inp->mouse_y));
                if (ui->f.allow_input && !under_find && ui_region_contains(viewport, inp->mouse_x, inp->mouse_y) &&
                    inp->mouse_y >= row_top && inp->mouse_y < row_bot) {
                    for (i32 col = 0; col < cols; ++col) {
                        isize item_i = (isize)r * cols + col;
                        if (item_i >= shown) break;
                        i32 cx = grid_x0 + col * (card_w + col_gap);
                        if (inp->mouse_x >= cx && inp->mouse_x < cx + card_w) {
                            *ui->f.cursor = OS_CURSOR_HAND;
                            break;
                        }
                    }
                }
                continue;
            }
        }
        for (i32 col = 0; col < cols; ++col) {
            isize item_i = (isize)r * cols + col;
            if (item_i >= shown) break;
            const Post *p = &cat->threads[idxs[item_i]];

            i32 x = grid_x0 + col * (card_w + col_gap);
            i32 y = viewport.y + margin_x + r * row_stride - (i32)(tab->scroll.cur_y + 0.5f);
            Rect cr = rect_make(x, y, card_w, card_h);
            b32 under_find = (ca->find_rect.w > 0 && ui_region_contains(ca->find_rect, inp->mouse_x, inp->mouse_y));
            b32 card_in = !cat_gliding && !tab->scroll.dragging_bar && ui->f.allow_input && !under_find && ui_region_contains(viewport, inp->mouse_x, inp->mouse_y);
            Str card_lbl = str_fmt(&app->frame, "%lld", (i64)p->no);
            b32 card_hot = chan_catalog_card_begin(c, inp, card_in, card_lbl, cr);
            if (card_hot) {
                *ui->f.cursor = OS_CURSOR_HAND;
                app_note_hover_prefetch(app, cur_entry->board, p->no, ui->now_sec);
            }

            i32 cy_card = y + 2;
            if (post_has_media(p)) {
                i32 nw = p->tn_w > 0 ? p->tn_w : (p->w > 0 ? p->w : thumb_max);
                i32 nh = p->tn_h > 0 ? p->tn_h : (p->h > 0 ? p->h : (thumb_max * VW_CAT_THUMB_ASPECT_N) / VW_CAT_THUMB_ASPECT_D);
                f32 sc = f32_min(1.0f, f32_min((f32)thumb_max / (f32)i32_max(1, nw),
                                               (f32)thumb_max / (f32)i32_max(1, nh)));
                i32 tw = i32_max(VW_CAT_IMG_MIN, (i32)((f32)nw * sc + 0.5f));
                i32 th_img = i32_max(VW_CAT_IMG_MIN, (i32)((f32)nh * sc + 0.5f));
                Rect tr = rect_make(x + (card_w - tw) / 2, cy_card, tw, th_img);

                char turl[VW_CAT_TURL_CAP];
                cstr_copy(turl, (isize)sizeof(turl), p->thumb_url);
                ChanImageView iv = chan_image_request(p->thumb_hash, turl, thumb_max, thumb_max, 1,
                                                      ui->now_sec, ui->f.needs_redraw);
                if (iv.ready && iv.pixels) {
                    PROF_BEGIN("catalog_thumb_blit");
                    /* Only draw the 2px visible right & bottom shadow strips (avoids 97% wasted overdraw!) */
                    draw_rect_fill(c, rect_make(tr.x + tr.w, tr.y + 2, 2, tr.h), rgba(0, 0, 0, VW_CAT_SHADOW_A));
                    draw_rect_fill(c, rect_make(tr.x + 2, tr.y + tr.h, i32_max(0, tr.w - 2), 2), rgba(0, 0, 0, VW_CAT_SHADOW_A));
                    draw_image_scaled(c, iv.pixels, iv.w, iv.h, tr);
                    PROF_END();
                } else {
                    app->scroll_blit.had_pending_media = 1;
                    draw_rect_fill(c, tr, th->reply_bg);
                }

                i32 bpad_x = ui_sc(z, VW_GAP_M_DP, VW_MIN_GAP_M);
                i32 boff = ui_sc(z, VW_GAP_S_DP, VW_MIN_GAP_S);
                i32 bh_b = fm10.line_height + ui_sc(z, VW_GAP_S_DP, VW_MIN_GAP_S);
                if (app->show_video_type && (post_is_video(p) || post_is_gif(p))) {
                    const char *bg = post_is_gif(p) ? "GIF" : (str_eq_nocase(p->ext, STR(".mp4")) ? "MP4" : "WEBM");
                    i32 bw = os_text_width(OS_FONT_BOLD, f10, str_from_cstr(bg)) + bpad_x * 2;
                    draw_rect_fill(c, rect_make(tr.x + boff, tr.y + boff, bw, bh_b), rgba(0, 0, 0, VW_CAT_BADGE_A));
                    draw_text(c, OS_FONT_BOLD, f10, tr.x + boff + bpad_x,
                              tr.y + boff + (bh_b - fm10.line_height) / 2,
                              str_from_cstr(bg), rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, RGBA_MAX));
                }
                if (p->sticky || p->closed) {
                    const char *fl = (p->sticky && p->closed) ? "PIN/LCK" : (p->sticky ? "PIN" : "LCK");
                    i32 fw = os_text_width(OS_FONT_BOLD, f10, str_from_cstr(fl)) + bpad_x * 2;
                    draw_rect_fill(c, rect_make(tr.x + tr.w - fw - boff, tr.y + boff, fw, bh_b), rgba(0, 0, 0, VW_CAT_FLAG_A));
                    draw_text(c, OS_FONT_BOLD, f10, tr.x + tr.w - fw - boff + bpad_x,
                              tr.y + boff + (bh_b - fm10.line_height) / 2,
                              str_from_cstr(fl), rgb_hex(VW_CAT_FLAG_COLOR));
                }

                if (chan_media_slot_begin(c, inp, card_hot, STR("thumb"), tr)) {
                    ca->hit_media = 1;
                    if (!chan_ctx_menu_if_rclick(app, inp, p->media_url, p->media_url, p->media_url,
                                                 p->display_fname, !post_is_video(p), post_is_gif(p),
                                                 &ca->opened_ctx, ui->f.needs_redraw)) {
                        hover_media_trigger(app, p, inp);
                    }
                }
                chan_media_slot_end(c);
                cy_card += th_img + VW_CAT_THUMB_GAP;
            }

            PROF_BEGIN("catalog_card_text");
            i32 max_lines = i32_max(1, (y + card_h - cy_card - fm_st.line_height - VW_CAT_STATS_GAP - 2) /
                                           i32_max(VW_CAT_LINE_MIN_H, fm_ts.line_height + 1));
            const CatCardLayout *cl = cat_card_layout_get(app, p, card_w, stats_px, teaser_px, max_lines);
            Str st_s = str_make(cl->stats_buf, (isize)cl->stats_len);
            draw_text(c, OS_FONT_BOLD, stats_px, x + (card_w - cl->stats_w) / 2, cy_card, st_s, th->text);
            cy_card += fm_st.line_height + VW_CAT_STATS_GAP;

            Str full_t = str_make(cl->text_buf, (isize)cl->text_len);
            for (i32 ln = 0; ln < cl->line_count; ++ln) {
                const CatCardLine *ln_e = &cl->lines[ln];
                Str line_s = str_slice(full_t, (isize)ln_e->off, (isize)ln_e->off + (isize)ln_e->len);
                isize b_split = (isize)ln_e->bold_split;
                i32 lx_t = x + i32_max(2, (card_w - (i32)ln_e->exact_w) / 2);
                if (b_split > 0) {
                    lx_t += draw_text(c, OS_FONT_BOLD, teaser_px, lx_t, cy_card, str_slice(line_s, 0, b_split), th->text);
                }
                if (b_split < line_s.len) {
                    draw_text(c, OS_FONT_REGULAR, teaser_px, lx_t, cy_card,
                              str_slice(line_s, b_split, line_s.len), th->text);
                }
                cy_card += fm_ts.line_height + 1;
            }
            PROF_END();

            if (card_hot) {
                if (inp->btn_pressed[OS_MBTN_RIGHT]) {
                    app_open_thread_context_menu(app, inp->mouse_x, inp->mouse_y, cat->board, p->no,
                                                 p->media_url, p->media_url, p->display_fname,
                                                 post_has_media(p) && !post_is_video(p), post_is_gif(p));
                    ca->opened_ctx = 1;
                    *ui->f.needs_redraw = 1;
                } else if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_MIDDLE]) {
                    open_th_no = p->no;
                    open_th_title = p->sub.len > 0 ? p->sub : str_slice(p->teaser, 0, isize_min(VW_CAT_TITLE_SLICE, p->teaser.len));
                    open_th_new_tab = inp->btn_pressed[OS_MBTN_MIDDLE];
                }
            }
            chan_catalog_card_end(c);
        }
    }
    canvas_pop_clip(c);
    chan_surface_end(c);

    /* Bidirectional velocity-aware lookahead prefetch (single batched mutex acquisition) */
    i32 cat_sdir = (tab->scroll.target_y < tab->scroll.cur_y - 0.5f) ? -1 : 1;
    chan_prefetch_catalog_lookahead(app, cat, idxs, shown, cols, rows, first_row, last_row,
                                    thumb_max, cat_sdir, tab->sort_mode != SORT_BUMP || q.len > 0);

    ui_scrollbar_draw(&ui->f, sbar_rect, total_h, (f32)viewport.h, &tab->scroll);
    scroll_blit_record_span(app, c, tab, cur_entry, viewport, cur_scroll_px,
                            scroll_blit_can_use(app, tab, cur_entry, inp, viewport), *ui->f.cursor,
                            grid_x0, grid_x0 + grid_w + 2);
    if (open_th_no == 0) chan_maybe_start_autoscroll(ui, tab, viewport, max_scroll);
    if (f32_abs(tab->scroll.target_y - prev_scroll_target) > 0.5f) {
        app_mark_session_dirty(app, VW_SESSION_DIRTY_SEC);
    }

    if (open_th_no > 0) {
        hover_media_stop(app);
        if (open_th_new_tab) {
            app_create_tab(app, VIEW_THREAD, cur_entry->board, open_th_no, open_th_title, 0, 0, 1);
        } else {
            tab_navigate_thread(app, app->active_tab, cur_entry->board, open_th_no, open_th_title, 0);
        }
        *ui->f.needs_redraw = 1;
    }
}

void draw_thread_view(ChanUi *ui, BrowserTab *tab, const HistoryEntry *cur_entry, ChromeAnchors *ca,
                      Rect viewport, Rect sbar_rect) {
    AppState *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 f14 = ui_font_px(z, app->tw.font_ui_lg);

    if (app->popover == POP_SORT) app->popover = POP_NONE;

    if (!tab->has_thread || tab->thread.post_count == 0) {
        chan_surface_begin(c, CHAN_WT_VIEWPORT, STR("thread_empty"), viewport, UI_WF_NONE);
        draw_rect_fill(c, viewport, th->page_bg);
        Str msg = tab->error_msg[0] ? str_from_cstr(tab->error_msg) : STR("Loading thread…");
        draw_text(c, OS_FONT_REGULAR, f14, ui_sc(z, VW_EMPTY_PAD_DP, VW_MIN_EMPTY_PAD), ca->content_y + ui_sc(z, VW_EMPTY_PAD_DP, VW_MIN_EMPTY_PAD), msg, th->muted_text);
        chan_surface_end(c);
        scroll_blit_record(app, c, tab, cur_entry, viewport, 0, 0, *ui->f.cursor);
        return;
    }

    i32 reply_indent = i32_max(VW_TH_REPLY_IND_MIN, (i32)(app->tw.post_reply_indent * z));
    i32 reply_gap_v  = i32_max(VW_TH_REPLY_GAP_MIN, (i32)(app->tw.post_reply_gap * z));
    i32 reply_max_w  = i32_max(VW_TH_POST_MAX_MIN, viewport.w - reply_indent - i32_max(VW_TH_REPLY_IND_MIN, (i32)((f32)VW_TH_REPLY_EDGE * z)));
    i32 op_max_w     = i32_max(VW_TH_POST_MAX_MIN, viewport.w - VW_TH_OP_EDGE);

    Str q = textbox_str(&tab->filter_box);
    isize n = tab->thread.post_count;

    if (tab->post_heights_cap < n || !tab->post_widths) {
        os_mem_free(tab->post_heights);
        os_mem_free(tab->post_widths);
        tab->post_heights = (i32 *)os_mem_calloc((usize)n, sizeof(i32));
        tab->post_widths = (i32 *)os_mem_calloc((usize)n, sizeof(i32));
        tab->post_heights_cap = n;
        tab->cached_layout_w = -1;
    }
    i32 zoom_pct = (i32)(z * VW_PCT_SCALE + 0.5f);
    b32 media_found = 0;
    i32 media_rel_y = 0;
    i32 media_h = 0;
    isize media_post_idx = IDX_NONE;
    if (tab->cached_layout_w != viewport.w || tab->cached_zoom_pct != zoom_pct ||
        tab->layout_gen > 0 || tab->pending_scroll_media_inst != 0) {
        PROF_BEGIN("thread_measure_heights");
        PostRenderCtx mctx = {
            .app = app, .tab = tab, .tab_idx = app->active_tab, .canvas = c, .inp = inp, .now_sec = ui->now_sec,
            .find_media_inst = tab->pending_scroll_media_inst, .find_embed_tok = tab->pending_scroll_embed_tok,
            .out_media_found = &media_found, .out_media_rel_y = &media_rel_y, .out_media_h = &media_h,
            .find_local_active = IDX_NONE, .find_local_target = IDX_NONE,
        };
        for (isize i = 0; i < n; ++i) {
            const Post *p = &tab->thread.posts[i];
            ArenaTemp mt = arena_temp_begin(&app->frame);
            b32 was_found = media_found;
            mctx.instance_id = (u64)(i + 1);
            i32 mw = (i == 0 && post_is_op(p)) ? op_max_w : reply_max_w;
            PostGeom pg = render_or_measure_post(&mctx, p, 0, 0, mw, 0);
            tab->post_heights[i] = pg.h;
            tab->post_widths[i] = (i == 0 && post_is_op(p)) ? viewport.w : (reply_indent + pg.w + 2);
            if (!was_found && media_found) media_post_idx = i;
            arena_temp_end(mt);
        }
        tab->cached_layout_w = viewport.w;
        tab->cached_zoom_pct = zoom_pct;
        tab->layout_gen = 0;
        PROF_END();
    }

    i32 unread_gap = ui_sc(z, VW_TH_UNREAD_DP, VW_TH_UNREAD_MIN);
    i32 *post_y = arena_push_raw(&app->frame, i32, n);
    i32 y_acc = VW_TH_START_Y;
    for (isize i = 0; i < n; ++i) {
        if (tab->thread.unread_from_idx > 0 && i == tab->thread.unread_from_idx) {
            y_acc += unread_gap;
        }
        post_y[i] = y_acc;
        if (tab->post_heights[i] > 0) {
            y_acc += tab->post_heights[i] + reply_gap_v;
        }
    }
    f32 total_h = (f32)(y_acc + VW_TH_BOT_PAD);
    f32 max_scroll = f32_max(0.0f, total_h - (f32)viewport.h);
    tab->scroll.cur_y = f32_clamp(0.0f, tab->scroll.cur_y, max_scroll);
    tab->scroll.target_y = f32_clamp(0.0f, tab->scroll.target_y, max_scroll);
    f32 prev_scroll_target = tab->scroll.target_y;

    if (tab->pending_scroll_post > 0) {
        i32 pidx = thread_find_post_idx(&tab->thread, tab->pending_scroll_post);
        if (pidx >= 0) {
            tab->highlighted_post_no = tab->pending_scroll_post;
            smooth_scroll_jump(&tab->scroll, (f32)i32_max(0, post_y[pidx] - VW_TH_JUMP_PAD), max_scroll, app->scroll_smooth);
            *ui->f.needs_redraw = 1;
        } else {
            app_set_status(app, "Post >>%lld not found in this thread", tab->pending_scroll_post);
        }
        tab->pending_scroll_post = 0;
    }

    if (tab->pending_scroll_media_inst != 0) {
        if (media_found && media_post_idx >= 0 && media_post_idx < n) {
            f32 m_top = (f32)(post_y[media_post_idx] + media_rel_y);
            f32 m_bot = m_top + (f32)media_h;
            f32 vp_h  = (f32)viewport.h;
            f32 cur_y = tab->scroll.cur_y;
            f32 dest_y = cur_y;
            if ((f32)media_h >= vp_h || m_top < cur_y) {
                dest_y = m_top;
            } else if (m_bot > cur_y + vp_h) {
                dest_y = m_bot - vp_h;
            }
            if (f32_abs(dest_y - cur_y) > 0.5f) {
                smooth_scroll_jump(&tab->scroll, dest_y, max_scroll, 0);
            }
        }
        tab->pending_scroll_media_inst = 0;
        tab->pending_scroll_embed_tok = IDX_NONE;
    }

    i32 *post_match_base = 0;
    i32 *post_match_cnt  = 0;
    i32 total_matches = 0;
    if (q.len > 0) {
        post_match_base = arena_push_raw(&app->frame, i32, n);
        post_match_cnt  = arena_push_raw(&app->frame, i32, n);
        for (isize i = 0; i < n; ++i) {
            post_match_base[i] = total_matches;
            i32 mc = chan_post_count_find_matches(&tab->thread.posts[i], q);
            post_match_cnt[i] = mc;
            total_matches += mc;
        }
        tab->find_match_count = total_matches;
        if (total_matches > 0) {
            b32 want_scroll = 0;
            if (tab->pending_find_action == FIND_ACT_QUERY) {
                i32 top_pad_q = (ca->find_rect.h > 0 ? ca->find_rect.h : 0) + VW_FIND_SCROLL_TOP_PAD;
                i32 chosen = 0;
                for (isize i = 0; i < n; ++i) {
                    if (post_match_cnt[i] > 0 &&
                        post_y[i] + tab->post_heights[i] > (i32)tab->scroll.target_y + top_pad_q) {
                        chosen = post_match_base[i];
                        break;
                    }
                }
                tab->find_match_idx = chosen;
                want_scroll = 1;
            } else if (tab->pending_find_action == FIND_ACT_NEXT) {
                tab->find_match_idx = (tab->find_match_idx + 1) % total_matches;
                want_scroll = 1;
            } else if (tab->pending_find_action == FIND_ACT_PREV) {
                tab->find_match_idx = (tab->find_match_idx - 1 + total_matches) % total_matches;
                want_scroll = 1;
            } else if (tab->pending_find_action == FIND_ACT_REVEAL) {
                tab->find_match_idx = i32_clamp(0, tab->find_match_idx, total_matches - 1);
                want_scroll = 1;
            } else {
                tab->find_match_idx = i32_clamp(0, tab->find_match_idx, total_matches - 1);
            }
            if (want_scroll) {
                isize mpi = 0;
                for (isize i = 0; i < n; ++i) {
                    if (post_match_cnt[i] > 0 && tab->find_match_idx < post_match_base[i] + post_match_cnt[i]) {
                        mpi = i;
                        break;
                    }
                }
                b32 mf = 0;
                i32 mry = 0;
                i32 mh = 0;
                const Post *mp = &tab->thread.posts[mpi];
                ArenaTemp mt = arena_temp_begin(&app->frame);
                PostRenderCtx fctx = {
                    .app = app, .tab = tab, .tab_idx = app->active_tab, .canvas = c, .inp = inp,
                    .now_sec = ui->now_sec, .instance_id = (u64)(mpi + 1),
                    .find_query = q, .find_local_active = IDX_NONE,
                    .find_local_target = tab->find_match_idx - post_match_base[mpi],
                    .out_find_found = &mf, .out_find_rel_y = &mry, .out_find_h = &mh,
                };
                i32 mw = (mpi == 0 && post_is_op(mp)) ? op_max_w : reply_max_w;
                (void)render_or_measure_post(&fctx, mp, 0, 0, mw, 0);
                arena_temp_end(mt);

                i32 my = post_y[mpi] + (mf ? mry : 0);
                i32 mhh = mf ? mh : tab->post_heights[mpi];
                i32 top_pad = (ca->find_rect.h > 0 ? ca->find_rect.h : 0) + VW_FIND_SCROLL_TOP_PAD;
                f32 ref_y = tab->scroll.target_y;
                if ((f32)my < ref_y + (f32)top_pad ||
                    (f32)(my + mhh) > ref_y + (f32)viewport.h - (f32)VW_FIND_SCROLL_BOT_PAD) {
                    f32 dest = f32_max(0.0f, (f32)my - (f32)viewport.h * VW_FIND_SCROLL_FRAC);
                    smooth_scroll_jump(&tab->scroll, dest, max_scroll, app->scroll_smooth);
                    *ui->f.needs_redraw = 1;
                }
            }
        } else {
            tab->find_match_idx = 0;
        }
    } else {
        tab->find_match_idx = 0;
        tab->find_match_count = 0;
    }
    tab->pending_find_action = FIND_ACT_NONE;

    b32 under_find = (ca->find_rect.w > 0 && ui_region_contains(ca->find_rect, inp->mouse_x, inp->mouse_y));
    PostRenderCtx dctx = {
        .app = app, .tab = tab, .tab_idx = app->active_tab, .canvas = c, .inp = inp, .now_sec = ui->now_sec,
        .allow_input = ui->f.allow_input && !under_find && ui_region_contains(viewport, inp->mouse_x, inp->mouse_y),
        .out_cursor = ui->f.cursor, .out_needs_redraw = ui->f.needs_redraw,
        .out_hit_quote = &ca->hit_quote, .out_hit_media = &ca->hit_media, .out_hit_yt = &ca->hit_yt,
        .out_hit_tooltip = &ca->hit_tooltip, .out_scroll_consumed = &ca->scroll_consumed,
        .out_opened_ctx = &ca->opened_ctx, .out_selection_touched = &ca->selection_touched,
        .find_query = q, .find_local_active = IDX_NONE, .find_local_target = IDX_NONE,
    };

    b32 defer_scroll = scroll_blit_has_expanded_video(tab);
    if (!defer_scroll) {
        chan_handle_scroll(ui, &tab->scroll, viewport, max_scroll, ca->key_scroll_dir, ca->scroll_consumed, 1);
    }
    (void)ui_scrollbar_update(&ui->f, sbar_rect, total_h, (f32)viewport.h, &tab->scroll);

    b32 th_any_btn = inp->btn_down[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_LEFT] ||
                     inp->btn_pressed[OS_MBTN_MIDDLE] || inp->btn_pressed[OS_MBTN_RIGHT];
    b32 th_gliding = (!th_any_btn && smooth_scroll_is_gliding(&tab->scroll));
    if (th_gliding || tab->scroll.dragging_bar) {
        dctx.allow_input = 0;
        app->hover_quote.active = 0;
        app->hover_yt.active = 0;
        app->hover_tooltip.active = 0;
        hover_media_stop(app);
    }
    i32 view_top = (i32)(tab->scroll.cur_y + 0.5f);
    i32 view_bot = view_top + viewport.h;
    Rect dirty_strip = {0};
    b32 blit_ok = scroll_blit_try_shift(app, c, tab, cur_entry, inp, viewport, view_top,
                                        th->page_bg, &dirty_strip);
    if (!blit_ok) app->scroll_blit.had_pending_media = 0;
    ui->has_dirty_strip = blit_ok;
    ui->dirty_strip = dirty_strip;
    chan_surface_begin(c, CHAN_WT_VIEWPORT, STR("thread"), viewport, UI_WF_NONE);
    canvas_push_clip(c, blit_ok ? dirty_strip : viewport);
    i32 last_cleared_y = viewport.y;
    i32 vp_bot_y = viewport.y + viewport.h;
    i32 max_paint_x1 = viewport.x;
    isize first_vis_post = IDX_NONE;
    isize last_vis_post = IDX_NONE;

    for (isize i = 0; i < n; ++i) {
        i32 ph = tab->post_heights[i];
        if (ph <= 0) continue;
        i32 py = post_y[i];
        if (py + ph < view_top - VW_TH_CULL_PAD) continue;
        if (py > view_bot + VW_TH_CULL_PAD) break;
        if (first_vis_post < 0) first_vis_post = i;
        last_vis_post = i;

        if (py < view_bot && py + ph > view_top) {
            if ((i32)(i + 1) > tab->read_post_count) {
                tab->read_post_count = (i32)(i + 1);
                *ui->f.needs_redraw = 1;
            }
            app_note_thread_read_post(app, cur_entry->board, cur_entry->thread_no, tab->thread.posts[i].no);
        }

        i32 scr_y = viewport.y + py - view_top;
        if (tab->post_widths && tab->post_widths[i] > max_paint_x1) max_paint_x1 = tab->post_widths[i];
        if (tab->thread.unread_from_idx > 0 && i == tab->thread.unread_from_idx) {
            i32 u_rx = viewport.x + viewport.w;
            if (u_rx > max_paint_x1) max_paint_x1 = u_rx;
        }
        if (blit_ok) {
            i32 py_top = scr_y - ((tab->thread.unread_from_idx > 0 && i == tab->thread.unread_from_idx) ? unread_gap : 0);
            i32 py_bot = scr_y + ph;
            if (py_bot <= dirty_strip.y || py_top >= dirty_strip.y + dirty_strip.h) continue;
        }
        if (!blit_ok) {
            i32 top_vis = i32_max(viewport.y, scr_y);
            if (top_vis > last_cleared_y) {
                draw_rect_fill(c, rect_make(viewport.x, last_cleared_y, viewport.w, top_vis - last_cleared_y), th->page_bg);
                last_cleared_y = top_vis;
            }
        }

        if (tab->thread.unread_from_idx > 0 && i == tab->thread.unread_from_idx) {
            i32 sy = viewport.y + py - unread_gap + ui_sc(z, VW_GAP_M_DP, VW_MIN_GAP_M) - view_top;
            Str ulbl = str_fmt(&app->frame, "-- %lld new replies --", (i64)(n - i));
            draw_text(c, OS_FONT_BOLD, f12, reply_indent, sy, ulbl, th->quotelink);
        }

        const Post *p = &tab->thread.posts[i];
        dctx.instance_id = (u64)(i + 1);
        dctx.is_inline = 0;
        dctx.inline_depth = 0;
        dctx.ancestor_count = 0;
        dctx.origin_no = 0;
        dctx.find_post_match_cnt = post_match_cnt ? post_match_cnt[i] : 0;
        dctx.find_local_active = (total_matches > 0 && post_match_cnt && post_match_cnt[i] > 0 &&
                                  tab->find_match_idx >= post_match_base[i] &&
                                  tab->find_match_idx < post_match_base[i] + post_match_cnt[i])
                                     ? (tab->find_match_idx - post_match_base[i]) : IDX_NONE;

        b32 is_op_card = (i == 0 && post_is_op(p));
        i32 px = is_op_card ? VW_TH_OP_X : reply_indent;
        i32 mw = is_op_card ? op_max_w : reply_max_w;
        if (!blit_ok && is_op_card) {
            i32 op_bot = i32_min(vp_bot_y, scr_y + ph);
            if (op_bot > last_cleared_y) {
                draw_rect_fill(c, rect_make(viewport.x, last_cleared_y, viewport.w, op_bot - last_cleared_y), th->page_bg);
                last_cleared_y = op_bot;
            }
        }
        PROF_BEGIN("thread_render_post");
        PostGeom pg = render_or_measure_post(&dctx, p, px, scr_y, mw, 1);
        PROF_END();
        i32 p_rx = is_op_card ? (viewport.x + viewport.w) : (px + pg.w + 2);
        if (p_rx > max_paint_x1) max_paint_x1 = p_rx;
        if (!blit_ok && !is_op_card) {
            i32 card_bot = i32_min(vp_bot_y, scr_y + pg.h);
            i32 band_y = i32_max(viewport.y, scr_y);
            i32 band_h = card_bot - band_y;
            if (band_h > 0) {
                if (px > viewport.x) {
                    draw_rect_fill(c, rect_make(viewport.x, band_y, px - viewport.x, band_h), th->page_bg);
                }
                i32 rx0 = px + pg.w;
                if (rx0 < viewport.x + viewport.w) {
                    draw_rect_fill(c, rect_make(rx0, band_y, viewport.x + viewport.w - rx0, band_h), th->page_bg);
                }
            }
            if (card_bot > last_cleared_y) last_cleared_y = card_bot;
        }
    }
    if (!blit_ok && last_cleared_y < vp_bot_y) {
        draw_rect_fill(c, rect_make(viewport.x, last_cleared_y, viewport.w, vp_bot_y - last_cleared_y), th->page_bg);
    }
    canvas_pop_clip(c);
    chan_surface_end(c);

    i32 th_sdir = (tab->scroll.target_y < tab->scroll.cur_y - 0.5f) ? -1 : 1;
    i32 th_op_tm = i32_max(VW_CAT_THUMB_MIN, (i32)(app->tw.post_op_thumb_max * z));
    i32 th_rp_tm = i32_max(VW_CAT_THUMB_MIN, (i32)(app->tw.post_thumb_max * z));
    chan_prefetch_thread_lookahead(app, &tab->thread, post_y, tab->post_heights, n,
                                   first_vis_post, last_vis_post, view_top, view_bot, viewport.h,
                                   th_op_tm, th_rp_tm, th_sdir);

    /* Deferred scroll only when expanded media/videos may intercept wheel for audio volume */
    if (defer_scroll) {
        chan_handle_scroll(ui, &tab->scroll, viewport, max_scroll, ca->key_scroll_dir, ca->scroll_consumed, 1);
        if ((i32)(tab->scroll.cur_y + 0.5f) != view_top) *ui->f.needs_redraw = 1;
    }
    chan_maybe_start_autoscroll(ui, tab, viewport, max_scroll);
    ui_scrollbar_draw(&ui->f, sbar_rect, total_h, (f32)viewport.h, &tab->scroll);
    if (defer_scroll && (i32)(tab->scroll.cur_y + 0.5f) != view_top) *ui->f.needs_redraw = 1;
    scroll_blit_record_span(app, c, tab, cur_entry, viewport, view_top,
                            scroll_blit_can_use(app, tab, cur_entry, inp, viewport), *ui->f.cursor,
                            viewport.x, max_paint_x1);
    if (f32_abs(tab->scroll.target_y - prev_scroll_target) > 0.5f) {
        app_mark_session_dirty(app, VW_SESSION_DIRTY_SEC);
    }

    if (dctx.jump_to_post > 0) {
        tab->pending_scroll_post = dctx.jump_to_post;
        *ui->f.needs_redraw = 1;
    }
    if (dctx.open_new_tab_post > 0) {
        app_create_tab(app, VIEW_THREAD, cur_entry->board, cur_entry->thread_no, STR_EMPTY,
                       dctx.open_new_tab_post, 0, 1);
        *ui->f.needs_redraw = 1;
    }
    if (dctx.has_crosslink) {
        if (dctx.cross_new_tab) {
            app_create_tab(app, dctx.cross_thread > 0 ? VIEW_THREAD : VIEW_CATALOG,
                           dctx.cross_board, dctx.cross_thread, STR_EMPTY, dctx.cross_post, 0, 1);
        } else if (dctx.cross_thread > 0) {
            tab_navigate_thread(app, app->active_tab, dctx.cross_board, dctx.cross_thread, STR_EMPTY, dctx.cross_post);
        } else {
            tab_navigate_catalog(app, app->active_tab, dctx.cross_board, 0);
        }
        *ui->f.needs_redraw = 1;
    }
    if (tab->layout_gen > 0) *ui->f.needs_redraw = 1;
}

void draw_find_overlay(ChanUi *ui, BrowserTab *tab, const HistoryEntry *cur_entry, ChromeAnchors *ca,
                       Rect viewport) {
    AppState *app = ui->app;
    if (!tab || (app->find_anim <= VW_FIND_ANIM_EPS && !app->find_open)) {
        ca->find_rect = rect_make(0, 0, 0, 0);
        return;
    }
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 gap_s = ui_sc(z, VW_GAP_S_DP, VW_MIN_GAP_S);
    i32 gap_m = ui_sc(z, VW_GAP_M_DP, VW_MIN_GAP_M);
    i32 gap_l = ui_sc(z, VW_GAP_L_DP, VW_MIN_GAP_L);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);

    i32 bar_x = ca->find_rect.x;
    i32 bar_y = ca->find_rect.y;
    i32 bar_w = ca->find_rect.w;
    i32 bar_h = ca->find_rect.h;
    if (bar_w <= 0 || bar_h <= 0) {
        bar_w = i32_min(ui_sc(z, VW_FIND_W_DP, VW_FIND_MIN_W), i32_max(VW_FIND_MIN_W, viewport.w - gap_l * 2));
        bar_h = ui_sc(z, VW_FIND_H_DP, VW_FIND_MIN_H);
        bar_x = viewport.x + viewport.w - bar_w - gap_l;
        bar_y = viewport.y - bar_h + (i32)((f32)bar_h * app->find_anim + 0.5f);
        ca->find_rect = rect_make(bar_x, bar_y, bar_w, bar_h);
    }

    b32 in_bar = ui_region_contains(ca->find_rect, inp->mouse_x, inp->mouse_y);
    if (in_bar) ca->hit_find_overlay = 1;

    chan_surface_begin(c, CHAN_WT_POPOVER, STR("find_bar"), ca->find_rect, UI_WF_ALLOW_OVERFLOW);
    canvas_push_clip(c, viewport);
    i32 sh_top = i32_max(viewport.y, bar_y);
    i32 sh_h = i32_max(0, bar_y + bar_h - sh_top);
    if (sh_h > 0) {
        draw_rect_fill(c, rect_make(bar_x + bar_w, sh_top, 2, sh_h), rgba(0, 0, 0, VW_CAT_SHADOW_A));
    }
    draw_rect_fill(c, rect_make(bar_x + 2, bar_y + bar_h, bar_w, 2), rgba(0, 0, 0, VW_CAT_SHADOW_A));
    Rect fbar = ca->find_rect;
    draw_rect_fill(c, fbar, th->bar_bg);
    draw_rect_fill(c, rect_get_left(fbar, 1), th->bar_border);
    draw_rect_fill(c, rect_get_right(fbar, 1), th->bar_border);
    draw_rect_fill(c, rect_get_bottom(fbar, 1), th->bar_border);

    UiFrame ff = ui->f;
    ff.allow_input = ui->f.allow_input;

    b32 is_thread = (cur_entry && cur_entry->kind == VIEW_THREAD);
    Str q = is_thread ? textbox_str(&tab->filter_box) : str_trim(textbox_str(&tab->filter_box));
    i32 match_cnt = 0;
    if (q.len > 0 && cur_entry) {
        if (is_thread && tab->has_thread) {
            match_cnt = tab->find_match_count;
        } else if (cur_entry->kind == VIEW_CATALOG) {
            CatalogData *cat = app_find_catalog(app, cur_entry->board);
            if (cat) {
                for (isize i = 0; i < cat->thread_count; ++i) {
                    if (app_is_thread_hidden(app, cat->board, cat->threads[i].no)) continue;
                    if (str_contains_nocase(cat->threads[i].search_blob, q)) match_cnt++;
                }
            }
        }
    }

    i32 btn_w = ui_sc(z, VW_FIND_BTN_W_DP, VW_FIND_BTN_MIN_W);
    i32 pad_y = ui_sc(z, VW_BAR_PAD_Y_DP, VW_MIN_BAR_PAD_Y);
    i32 ih = i32_max(VW_MIN_BTN_H, fbar.h - pad_y * 2);
    Rect row = rect_center_y(rect_pad_xy(rect_make(fbar.x, fbar.y, fbar.w, fbar.h - 1), gap_m, 0), ih);

    if (ui_icon_button(&ff, rect_cut_right(&row, btn_w), DRAW_ICON_CLOSE, 1, 0, 0, 0).clicked) {
        textbox_clear(&tab->filter_box);
        if (!is_thread && tab->has_filter_saved_scroll) {
            tab->scroll.target_y = tab->filter_saved_scroll_y;
            tab->scroll.cur_y = tab->filter_saved_scroll_y;
            tab->has_filter_saved_scroll = 0;
        }
        tab->find_match_idx = 0;
        tab->find_match_count = 0;
        tab->pending_find_action = FIND_ACT_NONE;
        app->find_open = 0;
        app->focus = FOCUS_NONE;
        if (!is_thread) {
            tab->layout_gen++;
            app_sync_address_bar(app);
        }
        *ui->f.needs_redraw = 1;
    }

    b32 nav_en = is_thread ? (match_cnt > 0) : 1;
    (void)rect_cut_right(&row, gap_s);
    b32 click_down = ui_icon_button(&ff, rect_cut_right(&row, btn_w), DRAW_ICON_ARROW_DOWN, nav_en, 0, 0, 0).clicked;

    (void)rect_cut_right(&row, gap_s);
    b32 click_up = ui_icon_button(&ff, rect_cut_right(&row, btn_w), DRAW_ICON_ARROW_UP, nav_en, 0, 0, 0).clicked;

    if (q.len > 0 && cur_entry) {
        if (match_cnt > 0 && (tab->find_match_idx < 0 || tab->find_match_idx >= match_cnt)) {
            tab->find_match_idx = 0;
        }
        Str cnt_lbl = is_thread
                          ? (match_cnt > 0 ? str_fmt(&app->frame, "%d/%d", tab->find_match_idx + 1, match_cnt)
                                           : STR("0/0"))
                          : str_fmt(&app->frame, "%d", match_cnt);
        Color cnt_col = (is_thread && match_cnt == 0) ? th->capcode : th->muted_text;
        i32 cw = os_text_width(OS_FONT_REGULAR, f12, cnt_lbl);
        (void)rect_cut_right(&row, gap_m);
        Rect cnt_r = rect_cut_right(&row, cw);
        draw_text(c, OS_FONT_REGULAR, f12, cnt_r.x, cnt_r.y + (cnt_r.h - fm12.line_height) / 2, cnt_lbl, cnt_col);
    }

    (void)rect_cut_right(&row, gap_m);
    row.w = i32_max(VW_MIN_BTN_H, row.w);
    Str ph = is_thread ? STR("Find in thread…") : STR("Filter catalog…");
    if (ui_textbox(&ff, row, &tab->filter_box, ph, app->focus == FOCUS_FILTER)) {
        ca->textbox_clicked = 1;
        app->focus = FOCUS_FILTER;
        *ui->f.needs_redraw = 1;
    }

    canvas_pop_clip(c);
    if (bar_y + bar_h > viewport.y && bar_w > 2) {
        draw_rect_fill(c, rect_make(bar_x + 1, viewport.y - 1, bar_w - 2, 1), th->bar_bg);
    }
    chan_surface_end(c);

    if ((click_up || click_down) && cur_entry) {
        if (is_thread && tab->has_thread && match_cnt > 0) {
            if (click_down) tab->find_match_idx = (tab->find_match_idx + 1) % match_cnt;
            else tab->find_match_idx = (tab->find_match_idx - 1 + match_cnt) % match_cnt;
            tab->pending_find_action = FIND_ACT_REVEAL;
            *ui->f.needs_redraw = 1;
        } else if (cur_entry->kind == VIEW_CATALOG) {
            if (click_up) smooth_scroll_jump(&tab->scroll, 0.0f, 0.0f, app->scroll_smooth);
            else tab->scroll.target_y += (f32)viewport.h;
            *ui->f.needs_redraw = 1;
        }
    }
}

void draw_status_bar(ChanUi *ui, ChromeAnchors *ca) {
    AppState *app = ui->app;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 status_h = ca->status_h;

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);

    Rect bar = rect_make(0, c->h - status_h, c->w, status_h);
    chan_surface_begin(c, CHAN_WT_CHROME_BAR, STR("status_bar"), bar, UI_WF_NONE);
    i32 st_ty = bar.y + (bar.h - fm12.line_height) / 2;
    draw_rect_fill(c, bar, th->bar_bg);
    draw_rect_fill(c, rect_get_top(bar, 1), th->bar_border);

    UiFrame st_f = ui->f;
    st_f.allow_input = 1;
    i32 st_pad = ui_sc(z, VW_TITLE_X_DP, VW_MIN_TITLE_X);
    i32 btn_pad_y = ui_sc(z, VW_GAP_XS_DP, 1);
    i32 btn_gap = ui_sc(z, VW_QB_END_DP, VW_MIN_QB_END / 2);
    Rect row = rect_pad_xy(bar, st_pad, btn_pad_y);
    row.h = i32_max(VW_ST_TRIM_MIN_H, row.h);

    Str mem_s = str_fmt(&app->frame, "RAM: %.1f MB", app->rss_mb);
    i32 mw = os_text_width(OS_FONT_REGULAR, f11, mem_s) + ui_sc(z, VW_CNT_PAD_DP, VW_MIN_GAP_L * 2);
    Rect mem_r = rect_cut_right(&row, mw);
    if (ui_button(&st_f, mem_r, mem_s, f11, 1, app->ram_treemap_open, 0, 0).clicked) {
        ram_treemap_toggle(app, ui->now_sec);
        ca->clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
    }

    (void)rect_cut_right(&row, btn_gap);
    i32 trim_w = i32_max(ui_sc(z, VW_REF_W_DP, VW_ST_TRIM_MIN_W),
                         os_text_width(OS_FONT_REGULAR, f11, STR("Trim RAM")) + ui_sc(z, VW_CNT_PAD_DP, VW_MIN_GAP_L * 2));
    Rect trim_r = rect_cut_right(&row, trim_w);
    if (ui_button(&st_f, trim_r, STR("Trim RAM"), f11, 1, 0, 0, 1).clicked) {
        hover_media_stop(app);
        for (i32 i = 0; i < app->tab_count; ++i) tab_collapse_all_media(app, &app->tabs[i]);
        chan_image_clear_ram_cache();
        app_evict_unused_catalogs(app, ui->now_sec, 0.0);
        os_mem_trim();
        app->mem_trim_at_sec = 0.0;
        app->rss_mb = os_rss_mb();
        ram_treemap_mark_dirty(app);
        app_set_status(app, "Trimmed RAM (%.1f MB)", app->rss_mb);
        *ui->f.needs_redraw = 1;
    }

    (void)rect_cut_right(&row, btn_gap);
    Str ver_lbl = str_fmt(&app->frame, "v%s", CHAN_VERSION_STR);
    b32 ver_hl = 0;
    if (app->updater.stage == UPD_STAGE_AVAILABLE && app->updater.available_version[0]) {
        ver_lbl = str_fmt(&app->frame, "Update v%s", app->updater.available_version);
        ver_hl = 1;
    } else if (app->updater.stage == UPD_STAGE_READY_RESTART && app->updater.available_version[0]) {
        ver_lbl = str_fmt(&app->frame, "Restart v%s", app->updater.available_version);
        ver_hl = 1;
    }
    i32 ver_w = i32_max(ui_sc(z, VW_ST_TRIM_MIN_W, VW_ST_VER_MIN_W),
                        os_text_width(ver_hl ? OS_FONT_BOLD : OS_FONT_REGULAR, f11, ver_lbl) + ui_sc(z, VW_CNT_PAD_DP, VW_MIN_GAP_L * 2));
    Rect ver_r = rect_cut_right(&row, ver_w);
    if (ui_button(&st_f, ver_r, ver_lbl, f11, 1, app->popover == POP_UPDATER, ver_hl, 0).clicked) {
        if (app->updater_url_box.len == 0 && app->update_url[0]) {
            textbox_set(&app->updater_url_box, str_from_cstr(app->update_url));
        }
        app_toggle_popover(app, app_cur_tab(app), POP_UPDATER);
        if (app->popover == POP_UPDATER &&
            app->updater.stage != UPD_STAGE_CHECKING &&
            app->updater.stage != UPD_STAGE_DOWNLOADING &&
            app->updater.stage != UPD_STAGE_READY_RESTART) {
            const char *ref = app->update_url[0] ? app->update_url : CHAN_DEFAULT_UPDATE_URL;
            chan_updater_check_async(ref, CHAN_VERSION_STR);
        }
        ca->clicked_chrome_toggle = 1;
        *ui->f.needs_redraw = 1;
    }

    (void)rect_cut_right(&row, btn_gap);
    ChanNetStats net = chan_net_stats();
    f64 now = ui->now_sec;
    Str label = str_fmt(&app->frame, "Net: %d active · %llu starts · %llu throttled", net.active, net.starts, net.throttles);
    if (net.api_until > now || net.cdn_until > now || net.other_until > now) {
        label = str_fmt(&app->frame, "Wait:%s%s%s",
                        net.api_until > now ? str_fmt(&app->frame, " API %.0fs", net.api_until - now + 0.5).data : (const u8 *)"",
                        net.cdn_until > now ? str_fmt(&app->frame, " CDN %.0fs", net.cdn_until - now + 0.5).data : (const u8 *)"",
                        net.other_until > now ? str_fmt(&app->frame, " other %.0fs", net.other_until - now + 0.5).data : (const u8 *)"");
    }
    i32 net_w = os_text_width(OS_FONT_REGULAR, f11, label);
    if (row.w > net_w + ui_sc(z, VW_ST_VER_MIN_W, VW_ST_VER_MIN_W) + btn_gap) {
        OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
        i32 st_ty11 = bar.y + (bar.h - fm11.line_height) / 2;
        Rect nr = rect_cut_right(&row, net_w);
        draw_text(c, OS_FONT_REGULAR, f11, nr.x, st_ty11, label, th->muted_text);
        (void)rect_cut_right(&row, btn_gap);
    }
    if (row.w > 0) {
        canvas_push_clip(c, row);
        Str st_left = str_from_cstr(app->status_msg[0] ? app->status_msg : "Ready");
        draw_text(c, OS_FONT_REGULAR, f12, row.x, st_ty, st_left, th->muted_text);
        canvas_pop_clip(c);
    }
    chan_surface_end(c);
}
