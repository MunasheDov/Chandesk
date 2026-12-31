/*
 * Core Module: 4chan X-Style Thread Media Gallery Mode (Pure C11, Zero OS/libc).
 *
 * Features modeled on 4chan X Gallery:
 *   - Full-viewport dark media stage + toggleable right-hand thumbnail sidebar
 *   - Live sync with thread auto-refresh (tracks post_no across thread updates)
 *   - Fit / Fit Width / 1:1 zoom modes with click-drag panning & scroll
 *   - Instant progressive video streaming via chan_inline_video (shared 429 gate)
 *   - Slideshow mode with progress bar (advances images on timer, videos at EOS)
 *   - Safe +1 adjacent static-image preload (never preloads videos or during 429)
 *   - Full 4chan X keyboard navigation (G, Esc, Arrows/J/K/Enter, Home/End, Space/P, S, F, H, M, R)
 */

#include "app/chan_gallery.h"

enum {
    GAL_HDR_MIN_H         = 24,
    GAL_BTN_MIN_H         = 18,
    GAL_ICON_MIN_W        = 22,
    GAL_GAP_S_MIN         = 3,
    GAL_GAP_M_MIN         = 6,
    GAL_PAD_X_MIN         = 6,
    GAL_PAD_Y_MIN         = 3,
    GAL_BTN_PAD_MIN       = 10,
    GAL_SIDEBAR_MIN_W     = 96,
    GAL_THUMBS_MIN_AREA_W = 460,
    GAL_SBAR_MIN_W        = 8,
    GAL_TILE_MIN_H        = 72,
    GAL_TILE_GAP_MIN      = 4,
    GAL_TILE_PAD_MIN      = 4,
    GAL_TILE_THUMB_MIN    = 48,
    GAL_STAGE_PAD_MIN     = 8,
    GAL_STAGE_MIN_DIM     = 32,
    GAL_CTRL_MIN_H        = 22,
    GAL_IMG_REQ_MIN_W     = 1280,
    GAL_IMG_REQ_MIN_H     = 960,
    GAL_IMG_REQ_MAX_W     = 2048,
    GAL_IMG_REQ_MAX_H     = 1536,
    GAL_MSG_PAD_W_MIN     = 14,
    GAL_MSG_PAD_H_MIN     = 8,
    GAL_SLIDE_BAR_H       = 3,
    GAL_BADGE_PAD_X_MIN   = 3,
    GAL_BADGE_PAD_H_MIN   = 2,
    GAL_BADGE_BG_A        = 195,
    GAL_PILL_BG_A         = 205,
    GAL_PAN_DRAG_THRESH   = 5,
    GAL_SEC_PER_MIN       = 60,
    GAL_STAGE_BG_HEX      = 0x0D0E10,
    GAL_STAGE_FG_HEX      = 0xE2E5E3,
    GAL_META_MIN_W        = 48,
    GAL_COPY_MIN_W        = 620,
    GAL_SAVE_MIN_W        = 520,
    GAL_LEFT_CLICK_DIV    = 3,
};

static const f32 GAL_HDR_H_DP        = 32.0f;
static const f32 GAL_ICON_W_DP       = 26.0f;
static const f32 GAL_GAP_S_DP        = 4.0f;
static const f32 GAL_GAP_M_DP        = 8.0f;
static const f32 GAL_PAD_X_DP        = 8.0f;
static const f32 GAL_PAD_Y_DP        = 4.0f;
static const f32 GAL_BTN_PAD_DP      = 14.0f;
static const f32 GAL_SIDEBAR_W_DP    = 146.0f;
static const f32 GAL_TILE_H_DP       = 104.0f;
static const f32 GAL_TILE_GAP_DP     = 6.0f;
static const f32 GAL_TILE_PAD_DP     = 5.0f;
static const f32 GAL_STAGE_PAD_DP    = 12.0f;
static const f32 GAL_CTRL_H_DP       = 28.0f;
static const f32 GAL_MSG_PAD_W_DP    = 20.0f;
static const f32 GAL_MSG_PAD_H_DP    = 12.0f;
static const f32 GAL_BADGE_PAD_X_DP  = 4.0f;
static const f32 GAL_BADGE_PAD_H_DP  = 3.0f;
static const f32 GAL_WHEEL_PAN_DP    = 72.0f;
static const f32 GAL_WHEEL_THUMB_DP  = 84.0f;
static const f32 GAL_HALF_BIAS       = 0.5f;
static const f32 GAL_EPS_TINY        = 0.001f;
static const f64 GAL_MIN_SLIDE_SEC   = 0.5;

static void gallery_stop_video(GalleryState *g) {
    if (!g) return;
    if (g->vp.video.id != 0) {
        os_video_close(g->vp.video);
        g->vp.video.id = 0;
    }
    mem_zero(&g->vp, sizeof(g->vp));
    g->vid_opened = 0;
    g->vid_blocked_429 = 0;
    g->vid_post_no = 0;
}

static void gallery_reset_view_state(GalleryState *g, f64 now_sec) {
    g->pan_x = 0.0f;
    g->pan_y = 0.0f;
    g->panning = 0;
    g->pan_dragged = 0;
    g->slide_started_t = now_sec;
    g->need_center_thumb = 1;
}

i32 gallery_count_media(const BrowserTab *tab) {
    if (!tab || !tab->has_thread || !tab->thread.posts || tab->thread.post_count <= 0) return 0;
    i32 n = 0;
    for (isize i = 0; i < tab->thread.post_count; ++i) {
        if (post_has_media(&tab->thread.posts[i])) n++;
    }
    return n;
}

static isize gallery_collect_media(Arena *a, const BrowserTab *tab, const Post ***out_posts) {
    *out_posts = 0;
    if (!tab || !tab->has_thread || !tab->thread.posts || tab->thread.post_count <= 0) return 0;
    isize cnt = 0;
    for (isize i = 0; i < tab->thread.post_count; ++i) {
        if (post_has_media(&tab->thread.posts[i])) cnt++;
    }
    if (cnt <= 0) return 0;
    const Post **list = arena_push_raw(a, const Post *, cnt);
    isize k = 0;
    for (isize i = 0; i < tab->thread.post_count; ++i) {
        if (post_has_media(&tab->thread.posts[i])) list[k++] = &tab->thread.posts[i];
    }
    *out_posts = list;
    return cnt;
}

static i32 gallery_resolve_idx(const Post *const *posts, isize count, i64 cur_post_no) {
    if (count <= 0) return IDX_NONE;
    if (cur_post_no > 0) {
        for (isize i = 0; i < count; ++i) {
            if (posts[i]->no == cur_post_no) return (i32)i;
        }
    }
    return 0;
}

static void gallery_select_idx(AppState *app, const Post *const *posts, isize count,
                               i32 next_idx, i32 dir, f64 now_sec) {
    if (!app || !posts || count <= 0) return;
    i32 wrapped = next_idx % (i32)count;
    if (wrapped < 0) wrapped += (i32)count;
    GalleryState *g = &app->gallery;
    i64 target_no = posts[wrapped]->no;
    if (target_no != g->cur_post_no) {
        gallery_stop_video(g);
        g->cur_post_no = target_no;
        g->preloaded_hash = 0;
    }
    g->last_dir = (dir < 0) ? -1 : 1;
    gallery_reset_view_state(g, now_sec);
}

static void gallery_nav_to(AppState *app, BrowserTab *tab, b32 is_edge, i32 val, f64 now_sec) {
    if (!app || !tab || !app->gallery.open) return;
    ArenaTemp tmp = arena_temp_begin(&app->frame);
    const Post **posts = 0;
    isize count = gallery_collect_media(&app->frame, tab, &posts);
    if (count > 0) {
        i32 idx = is_edge ? (val ? (i32)(count - 1) : 0)
                          : (gallery_resolve_idx(posts, count, app->gallery.cur_post_no) + val);
        i32 dir = is_edge ? (val ? -1 : 1) : (val < 0 ? -1 : 1);
        gallery_select_idx(app, posts, count, idx, dir, now_sec);
    }
    arena_temp_end(tmp);
}

static void gallery_cycle_fit(AppState *app) {
    if (!app) return;
    app->gallery_fit_mode = (GalleryFitMode)((app->gallery_fit_mode + 1) % GAL_FIT_COUNT);
    app->gallery.pan_x = 0.0f;
    app->gallery.pan_y = 0.0f;
    app_mark_session_dirty(app, 0.5);
    app_set_status(app, "Gallery view: %s", kGalleryFitLabels[app->gallery_fit_mode]);
}

static void gallery_toggle_thumbs(AppState *app) {
    if (!app) return;
    app->gallery_hide_thumbs = !app->gallery_hide_thumbs;
    app->gallery.need_center_thumb = 1;
    app_mark_session_dirty(app, 0.5);
}

static void gallery_toggle_slideshow(AppState *app, f64 now_sec) {
    if (!app) return;
    GalleryState *g = &app->gallery;
    g->slideshow = !g->slideshow;
    g->slide_started_t = now_sec;
    if (g->vp.video.id != 0) {
        g->vp.loop = !g->slideshow;
        g->vp.gallery_eos = 0;
        os_video_set_loop(g->vp.video, g->vp.loop);
        if (g->slideshow && !g->vp.playing) {
            g->vp.playing = 1;
            os_video_set_playing(g->vp.video, 1);
        }
    }
    app_set_status(app, "%s", g->slideshow ? "Gallery slideshow: On" : "Gallery slideshow: Off");
}

void gallery_close(AppState *app) {
    if (!app) return;
    GalleryState *g = &app->gallery;
    b32 was_open = g->open || g->vp.video.id != 0;
    gallery_stop_video(g);
    g->open = 0;
    g->owner_tab_id = 0;
    g->slideshow = 0;
    g->panning = 0;
    g->pan_dragged = 0;
    g->preloaded_hash = 0;
    if (was_open) {
        app_schedule_mem_trim(app, app->tw.mem_trim_delay_sec);
    }
}

static void gallery_attach_video(AppState *app, GalleryState *g, OS_VideoHandle h, i64 post_no, b32 loop) {
    g->vp.video = h;
    g->vp.playing = 1;
    g->vp.loop = loop;
    g->vp.muted = (app->volume <= kMuteEps);
    g->vp.gallery_mode = 1;
    g->vp.gallery_eos = 0;
    g->vid_opened = 1;
    g->vid_post_no = post_no;
    os_video_set_volume(g->vp.video, app->volume, g->vp.muted);
    os_video_set_loop(g->vp.video, loop);
}

void gallery_open(AppState *app, BrowserTab *tab, i64 start_post_no, f64 now_sec) {
    if (!app || !tab || !tab->has_thread) return;
    const HistoryEntry *ce = tab_cur_entry_c(tab);
    if (!ce || ce->kind != VIEW_THREAD) return;
    i32 n = gallery_count_media(tab);
    if (n <= 0) {
        app_set_status(app, "No media in this thread");
        return;
    }

    GalleryState *g = &app->gallery;
    app_close_popover(app, tab, 0);
    app->hover_quote.active = 0;
    app->hover_yt.active = 0;
    app->hover_tooltip.active = 0;
    app->autoscroll.mode = AUTOSCROLL_IDLE;
    app->focus = FOCUS_NONE;

    OS_VideoHandle taken = {0};
    if (start_post_no > 0) {
        const Post *sp = thread_find_post(&tab->thread, start_post_no);
        if (sp && post_has_media(sp) && post_is_video(sp)) {
            taken = hover_media_take_video(app, sp->media_hash);
        }
    }
    hover_media_stop(app);
    gallery_stop_video(g);

    g->open = 1;
    g->owner_tab_id = tab->tab_id;
    g->cur_post_no = start_post_no;
    g->last_dir = 1;
    g->slideshow = 0;
    g->preloaded_hash = 0;
    mem_zero(&g->thumb_scroll, sizeof(g->thumb_scroll));
    gallery_reset_view_state(g, now_sec);

    if (taken.id != 0 && start_post_no > 0) {
        gallery_attach_video(app, g, taken, start_post_no, 1);
    }
}

void gallery_toggle(AppState *app, BrowserTab *tab, f64 now_sec) {
    if (!app) return;
    if (app->gallery.open) {
        gallery_close(app);
        return;
    }
    gallery_open(app, tab, 0, now_sec);
}

void gallery_sync_volume(AppState *app, b32 is_muted) {
    if (!app || !app->gallery.open || app->gallery.vp.video.id == 0) return;
    app->gallery.vp.muted = is_muted;
    os_video_set_volume(app->gallery.vp.video, app->volume,
                        app->gallery.vp.muted || app->gallery.vp.scrub_state == VSCRUB_DRAGGING);
}

f64 gallery_next_timer_sec(const AppState *app) {
    if (!app || !app->gallery.open || !app->gallery.slideshow) return 0.0;
    if (app->gallery.vp.video.id != 0) return 0.0;
    f64 dur = f64_max(GAL_MIN_SLIDE_SEC, app->tw.gallery_slide_sec);
    return app->gallery.slide_started_t + dur;
}

f64 app_gallery_next_timer_sec(const AppState *app) {
    return gallery_next_timer_sec(app);
}

b32 gallery_handle_keys(AppState *app, BrowserTab *tab, const OS_Input *inp, f64 now_sec, b32 *out_needs_redraw) {
    if (!app || !app->gallery.open || !inp) return 0;
    if (app->focus != FOCUS_NONE || app->popover != POP_NONE) return 0;
    GalleryState *g = &app->gallery;
    b32 handled = 0;

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl = (m & OS_MOD_CTRL) != 0;
        b32 alt  = (m & OS_MOD_ALT) != 0;

        if (alt) continue;
        if (ctrl) {
            if (k == OS_KEY_RIGHT) {
                gallery_toggle_slideshow(app, now_sec);
                handled = 1;
            }
            continue;
        }

        if (k == OS_KEY_ESCAPE || k == OS_KEY_G) {
            gallery_close(app);
            handled = 1;
        } else if (k == OS_KEY_RIGHT || k == OS_KEY_J || k == OS_KEY_RETURN) {
            gallery_nav_to(app, tab, 0, 1, now_sec);
            handled = 1;
        } else if (k == OS_KEY_LEFT || k == OS_KEY_K) {
            gallery_nav_to(app, tab, 0, -1, now_sec);
            handled = 1;
        } else if (k == OS_KEY_HOME || k == OS_KEY_END) {
            gallery_nav_to(app, tab, 1, k == OS_KEY_END ? 1 : 0, now_sec);
            handled = 1;
        } else if (k == OS_KEY_F) {
            gallery_cycle_fit(app);
            handled = 1;
        } else if (k == OS_KEY_H) {
            gallery_toggle_thumbs(app);
            handled = 1;
        } else if (k == OS_KEY_S) {
            gallery_toggle_slideshow(app, now_sec);
            handled = 1;
        } else if (k == OS_KEY_SPACE || k == OS_KEY_P) {
            if (g->vp.video.id != 0) {
                g->vp.playing = !g->vp.playing;
                os_video_set_playing(g->vp.video, g->vp.playing);
            } else {
                gallery_toggle_slideshow(app, now_sec);
            }
            handled = 1;
        } else if (k == OS_KEY_M && g->vp.video.id != 0) {
            g->vp.muted = !g->vp.muted;
            os_video_set_volume(g->vp.video, app->volume, g->vp.muted);
            handled = 1;
        } else if (k == OS_KEY_R && g->vp.video.id != 0) {
            g->vp.loop = !g->vp.loop;
            os_video_set_loop(g->vp.video, g->vp.loop);
            handled = 1;
        } else if (k == OS_KEY_UP || k == OS_KEY_DOWN) {
            i32 dir = (k == OS_KEY_DOWN) ? 1 : -1;
            if (g->vp.video.id != 0) {
                app_set_volume(app, app->volume - (f32)dir * app->tw.vol_step);
                g->vol_hud_until = now_sec + app->tw.vol_hud_sec;
            } else if (app->gallery_fit_mode == GAL_FIT_BOTH) {
                gallery_nav_to(app, tab, 0, dir, now_sec);
            } else {
                g->pan_y += (f32)dir * GAL_WHEEL_PAN_DP * app->zoom;
            }
            handled = 1;
        }
    }
    if (handled && out_needs_redraw) *out_needs_redraw = 1;
    return handled;
}

static b32 gallery_hdr_btn(ChanUi *ui, ChromeAnchors *ca, Rect *row, i32 btn_pad, i32 f12,
                           Str lbl, b32 enabled, b32 active, Str tip) {
    i32 bw = os_text_width(OS_FONT_REGULAR, f12, lbl) + btn_pad;
    Rect r = rect_cut_right(row, bw);
    UiBtnResult res = ui_button(&ui->f, r, lbl, f12, enabled, active, 0, 0);
    if (res.hovered) chan_set_tooltip_below(ui, ca, r, tip);
    return res.clicked;
}

static b32 gallery_hdr_icon(ChanUi *ui, ChromeAnchors *ca, Rect r, DrawIconId icon, b32 enabled, Str tip) {
    UiBtnResult res = ui_icon_button(&ui->f, r, icon, enabled, 0, 0, 0);
    if (res.hovered) chan_set_tooltip_below(ui, ca, r, tip);
    return res.clicked;
}

static void gallery_draw_centered_pill(SwCanvas *c, const AppState *app, f32 z, Rect stage, Str msg) {
    i32 px = ui_font_px(z, app->tw.font_ui_md);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, px);
    i32 pad_w = ui_sc(z, GAL_MSG_PAD_W_DP, GAL_MSG_PAD_W_MIN);
    i32 pad_h = ui_sc(z, GAL_MSG_PAD_H_DP, GAL_MSG_PAD_H_MIN);
    i32 bw = i32_min(stage.w - GAL_STAGE_PAD_MIN * 2, os_text_width(OS_FONT_REGULAR, px, msg) + pad_w);
    bw = i32_max(GAL_STAGE_MIN_DIM, bw);
    i32 bh = fm.line_height + pad_h;
    Rect box = rect_make(stage.x + (stage.w - bw) / 2, stage.y + (stage.h - bh) / 2, bw, bh);
    draw_rect_fill(c, box, rgba(0, 0, 0, GAL_PILL_BG_A));
    draw_rect_outline(c, box, app_theme(app)->bar_border, 1);
    canvas_push_clip(c, rect_pad(box, 2));
    i32 tw = os_text_width(OS_FONT_REGULAR, px, msg);
    i32 tx = (tw <= box.w - pad_w / 2) ? (box.x + (box.w - tw) / 2) : (box.x + pad_w / 2);
    draw_text(c, OS_FONT_REGULAR, px, tx, box.y + (bh - fm.line_height) / 2, msg, rgb_hex(GAL_STAGE_FG_HEX));
    canvas_pop_clip(c);
}

static b32 gallery_draw_header(ChanUi *ui, BrowserTab *tab, ChromeAnchors *ca, Rect hdr,
                               const Post *const *posts, isize count, i32 cur_idx,
                               i32 *out_nav_delta, b32 *out_close) {
    AppState *app = ui->app;
    GalleryState *g = &app->gallery;
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    const Post *cur_p = (posts && cur_idx >= 0 && cur_idx < count) ? posts[cur_idx] : 0;

    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 pad_x = ui_sc(z, GAL_PAD_X_DP, GAL_PAD_X_MIN);
    i32 pad_y = ui_sc(z, GAL_PAD_Y_DP, GAL_PAD_Y_MIN);
    i32 gap_s = ui_sc(z, GAL_GAP_S_DP, GAL_GAP_S_MIN);
    i32 gap_m = ui_sc(z, GAL_GAP_M_DP, GAL_GAP_M_MIN);
    i32 btn_pad = ui_sc(z, GAL_BTN_PAD_DP, GAL_BTN_PAD_MIN);
    i32 icon_w = ui_sc(z, GAL_ICON_W_DP, GAL_ICON_MIN_W);

    chan_surface_begin(c, CHAN_WT_CHROME_BAR, STR("gallery_bar"), hdr, UI_WF_NONE);
    draw_rect_fill(c, hdr, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(hdr, 1), th->bar_border);

    Rect row = rect_pad_xy(rect_make(hdr.x, hdr.y, hdr.w, hdr.h - 1), pad_x, pad_y);
    row.h = i32_max(GAL_BTN_MIN_H, row.h);
    i32 ty = row.y + (row.h - fm12.line_height) / 2;

    /* Left: [<] [>]  idx/count  >>post_no */
    if (gallery_hdr_icon(ui, ca, rect_cut_left(&row, icon_w), DRAW_ICON_ARROW_LEFT, count > 1, STR("Previous (Left / K)"))) {
        *out_nav_delta = -1;
    }
    (void)rect_cut_left(&row, gap_s);

    if (gallery_hdr_icon(ui, ca, rect_cut_left(&row, icon_w), DRAW_ICON_ARROW_RIGHT, count > 1, STR("Next (Right / J)"))) {
        *out_nav_delta = 1;
    }
    (void)rect_cut_left(&row, gap_m);

    Str cnt_s = (count > 0) ? str_fmt(&app->frame, "%d / %lld", cur_idx + 1, (i64)count) : STR("0 / 0");
    i32 cnt_w = os_text_width(OS_FONT_BOLD, f12, cnt_s);
    Rect cnt_r = rect_cut_left(&row, cnt_w);
    draw_text(c, OS_FONT_BOLD, f12, cnt_r.x, ty, cnt_s, th->text);
    (void)rect_cut_left(&row, gap_m);

    b32 jumped = 0;
    if (cur_p) {
        Str post_lbl = str_fmt(&app->frame, ">>%lld", cur_p->no);
        i32 pl_w = os_text_width(OS_FONT_REGULAR, f12, post_lbl);
        Rect pl_r = rect_cut_left(&row, pl_w);
        if (ui_link_text(&ui->f, pl_r.x, ty, f12, post_lbl, th->quotelink, th->link, 0, 0)) {
            tab->pending_scroll_post = cur_p->no;
            tab->highlighted_post_no = cur_p->no;
            *out_close = 1;
            jumped = 1;
        }
        if (ui->f.allow_input && ui_region_contains(pl_r, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
            chan_hover_quote_set(app, STR_EMPTY, 0, cur_p->no, 0, ui->f.inp, ui->now_sec, &ca->hit_quote);
        }
        (void)rect_cut_left(&row, gap_m);
    }

    /* Right: [Copy] [Save] [Fit] [Slide] [Thumbs] [X] */
    if (gallery_hdr_icon(ui, ca, rect_cut_right(&row, icon_w), DRAW_ICON_CLOSE, 1, STR("Close gallery (Esc / G)"))) {
        *out_close = 1;
    }
    (void)rect_cut_right(&row, gap_s);

    if (gallery_hdr_btn(ui, ca, &row, btn_pad, f12, STR("Thumbs"), 1, !app->gallery_hide_thumbs, STR("Toggle thumbnail strip (H)"))) {
        gallery_toggle_thumbs(app);
        *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_right(&row, gap_s);

    if (gallery_hdr_btn(ui, ca, &row, btn_pad, f12, STR("Slide"), count > 1, g->slideshow, STR("Toggle slideshow (S)"))) {
        gallery_toggle_slideshow(app, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    (void)rect_cut_right(&row, gap_s);

    Str fit_lbl = str_from_cstr(kGalleryFitLabels[app->gallery_fit_mode % GAL_FIT_COUNT]);
    if (gallery_hdr_btn(ui, ca, &row, btn_pad, f12, fit_lbl, 1, app->gallery_fit_mode != GAL_FIT_BOTH, STR("Cycle fit mode: Fit / Fit W / 1:1 (F)"))) {
        gallery_cycle_fit(app);
        *ui->f.needs_redraw = 1;
    }

    if (cur_p && hdr.w >= GAL_SAVE_MIN_W) {
        (void)rect_cut_right(&row, gap_s);
        if (gallery_hdr_btn(ui, ca, &row, btn_pad, f12, STR("Save"), cur_p->media_url.len > 0, 0, STR("Save file")) &&
            cur_p->media_url.len > 0) {
            char u[EMBED_URL_CAP];
            char fn[CTX_FILENAME_CAP];
            cstr_copy(u, (isize)sizeof(u), cur_p->media_url);
            cstr_copy(fn, (isize)sizeof(fn), cur_p->display_fname);
            chan_save_media_async(u, fn);
            app_set_status(app, "Choosing save location for %s…", fn);
            *ui->f.needs_redraw = 1;
        }
    }

    if (cur_p && !post_is_video(cur_p) && hdr.w >= GAL_COPY_MIN_W) {
        (void)rect_cut_right(&row, gap_s);
        if (gallery_hdr_btn(ui, ca, &row, btn_pad, f12, STR("Copy"), cur_p->media_url.len > 0, 0, STR("Copy image to clipboard")) &&
            cur_p->media_url.len > 0) {
            char u[EMBED_URL_CAP];
            cstr_copy(u, (isize)sizeof(u), cur_p->media_url);
            chan_clipboard_copy_media_async(u);
            app_set_status(app, "%s", post_is_gif(cur_p) ? "Copying GIF to clipboard…" : "Copying image to clipboard…");
            *ui->f.needs_redraw = 1;
        }
    }

    /* Middle: clipped filename + metadata */
    (void)rect_cut_right(&row, gap_m);
    if (cur_p && row.w >= GAL_META_MIN_W) {
        Str meta = (cur_p->file_meta_str.len > 0)
                       ? str_fmt(&app->frame, "%.*s  %.*s",
                                 (i32)cur_p->display_fname.len, cur_p->display_fname.cdata,
                                 (i32)cur_p->file_meta_str.len, cur_p->file_meta_str.cdata)
                       : cur_p->display_fname;
        canvas_push_clip(c, row);
        draw_text(c, OS_FONT_REGULAR, f12, row.x, ty, meta, th->muted_text);
        canvas_pop_clip(c);
    }
    chan_surface_end(c);
    return jumped;
}

static void gallery_draw_sidebar(ChanUi *ui, ChromeAnchors *ca, Rect sidebar,
                                 const Post *const *posts, isize count, i32 cur_idx,
                                 i32 *out_pick_idx) {
    AppState *app = ui->app;
    GalleryState *g = &app->gallery;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    chan_surface_begin(c, CHAN_WT_VIEWPORT, STR("gallery_thumbs"), sidebar, UI_WF_NONE);
    draw_rect_fill(c, sidebar, th->tab_bg);
    draw_rect_fill(c, rect_cut_left(&sidebar, 1), th->bar_border);

    i32 sb_w = ui_sc(z, app->tw.sbar_w, GAL_SBAR_MIN_W);
    Rect sbar_r = rect_cut_right(&sidebar, sb_w);
    Rect list_r = sidebar;

    i32 gap = ui_sc(z, GAL_TILE_GAP_DP, GAL_TILE_GAP_MIN);
    i32 pad = ui_sc(z, GAL_TILE_PAD_DP, GAL_TILE_PAD_MIN);
    i32 tile_h = ui_sc(z, GAL_TILE_H_DP, GAL_TILE_MIN_H);
    i32 tile_step = tile_h + gap;
    f32 total_h = (count > 0) ? (f32)(gap + (i32)count * tile_step) : 0.0f;
    f32 max_scroll = f32_max(0.0f, total_h - (f32)list_r.h);

    if (g->need_center_thumb && cur_idx >= 0 && list_r.h > 0) {
        f32 item_mid = (f32)(gap + cur_idx * tile_step + tile_h / 2);
        f32 dest = f32_clamp(0.0f, item_mid - (f32)list_r.h * GAL_HALF_BIAS, max_scroll);
        smooth_scroll_jump(&g->thumb_scroll, dest, max_scroll, app->scroll_smooth);
        g->need_center_thumb = 0;
        *ui->f.needs_redraw = 1;
    }

    if (ui->f.allow_input && !ca->scroll_consumed && ui_region_contains(list_r, inp->mouse_x, inp->mouse_y) &&
        f32_abs(inp->scroll_y) > GAL_EPS_TINY) {
        f32 mult = app_effective_scroll_mult(app);
        g->thumb_scroll.target_y = f32_clamp(0.0f, g->thumb_scroll.target_y + inp->scroll_y * GAL_WHEEL_THUMB_DP * z * mult, max_scroll);
        if (!app->scroll_smooth) g->thumb_scroll.cur_y = g->thumb_scroll.target_y;
        ca->scroll_consumed = 1;
        *ui->f.needs_redraw = 1;
    }
    if (smooth_scroll_step(&g->thumb_scroll, max_scroll, ui->f.dt, app->scroll_smooth)) {
        *ui->f.needs_redraw = 1;
    }
    (void)ui_scrollbar_update(&ui->f, sbar_r, total_h, (f32)list_r.h, &g->thumb_scroll);

    i32 scroll_px = (i32)(g->thumb_scroll.cur_y + GAL_HALF_BIAS);
    i32 f_badge = ui_font_px(z, app->tw.font_badge);
    OS_FontMetrics fm_b = os_font_metrics(OS_FONT_BOLD, f_badge);
    i32 bpad_x = ui_sc(z, GAL_BADGE_PAD_X_DP, GAL_BADGE_PAD_X_MIN);
    i32 bpad_h = ui_sc(z, GAL_BADGE_PAD_H_DP, GAL_BADGE_PAD_H_MIN);
    b32 list_allow = ui->f.allow_input && ui_region_contains(list_r, inp->mouse_x, inp->mouse_y);

    canvas_push_clip(c, list_r);
    i32 first_i = i32_max(0, (scroll_px - gap) / i32_max(1, tile_step));
    i32 last_i = i32_min((i32)count - 1, (scroll_px + list_r.h) / i32_max(1, tile_step) + 1);
    for (i32 i = first_i; i <= last_i; ++i) {
        const Post *tp = posts[i];
        i32 ty = list_r.y + gap + i * tile_step - scroll_px;
        if (ty + tile_h <= list_r.y || ty >= list_r.y + list_r.h) continue;
        Rect tile = rect_make(list_r.x + gap, ty, i32_max(GAL_TILE_THUMB_MIN, list_r.w - gap * 2), tile_h);
        b32 is_cur = (i == cur_idx);
        Str tlbl = str_fmt(&app->frame, "thumb_%d", i + 1);
        b32 hot = chan_gallery_thumb_begin(c, inp, list_allow, tlbl, tile);

        draw_rect_fill(c, tile, is_cur ? th->reply_hl_bg : th->reply_bg);
        if (hot && !is_cur) draw_rect_fill(c, tile, th->card_hover_bg);

        Rect inner = rect_pad(tile, pad);
        i32 tmax = i32_max(GAL_TILE_THUMB_MIN, i32_max(inner.w, inner.h));
        char turl[EMBED_URL_CAP];
        cstr_copy(turl, (isize)sizeof(turl), tp->thumb_url);
        ChanImageView iv = chan_image_request(tp->thumb_hash, turl, tmax, tmax, 1,
                                              ui->now_sec, ui->f.needs_redraw);
        i32 sw = (iv.ready && iv.w > 0) ? iv.w : i32_max(1, tp->tn_w > 0 ? tp->tn_w : tp->w);
        i32 sh = (iv.ready && iv.h > 0) ? iv.h : i32_max(1, tp->tn_h > 0 ? tp->tn_h : tp->h);
        f32 sc = f32_min((f32)inner.w / (f32)sw, (f32)inner.h / (f32)sh);
        if (sc > 1.0f) sc = 1.0f;
        i32 dw = i32_max(1, (i32)((f32)sw * sc + GAL_HALF_BIAS));
        i32 dh = i32_max(1, (i32)((f32)sh * sc + GAL_HALF_BIAS));
        Rect img_r = rect_make(inner.x + (inner.w - dw) / 2, inner.y + (inner.h - dh) / 2, dw, dh);
        if (iv.ready && iv.pixels) {
            draw_image_scaled(c, iv.pixels, iv.w, iv.h, img_r);
        } else {
            draw_rect_fill(c, img_r, th->input_bg);
        }

        Str idx_s = str_fmt(&app->frame, "%d", i + 1);
        i32 iw = os_text_width(OS_FONT_BOLD, f_badge, idx_s) + bpad_x * 2;
        i32 ih = fm_b.line_height + bpad_h;
        Rect ir = rect_make(tile.x + 2, tile.y + tile.h - ih - 2, iw, ih);
        draw_rect_fill(c, ir, rgba(0, 0, 0, GAL_BADGE_BG_A));
        draw_text(c, OS_FONT_BOLD, f_badge, ir.x + bpad_x, ir.y + (ih - fm_b.line_height) / 2,
                  idx_s, rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, RGBA_MAX));

        const char *tag = 0;
        if (post_is_video(tp)) tag = str_eq_nocase(tp->ext, STR(".mp4")) ? "MP4" : "WEBM";
        else if (post_is_gif(tp)) tag = "GIF";
        if (tag) {
            Str tag_s = str_from_cstr(tag);
            i32 tw = os_text_width(OS_FONT_BOLD, f_badge, tag_s) + bpad_x * 2;
            Rect tr = rect_make(tile.x + tile.w - tw - 2, tile.y + 2, tw, ih);
            draw_rect_fill(c, tr, rgba(0, 0, 0, GAL_BADGE_BG_A));
            draw_text(c, OS_FONT_BOLD, f_badge, tr.x + bpad_x, tr.y + (ih - fm_b.line_height) / 2,
                      tag_s, rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, RGBA_MAX));
        }

        draw_rect_outline(c, tile, is_cur ? th->quotelink : th->bar_border, is_cur ? 2 : 1);

        if (hot) {
            *ui->f.cursor = OS_CURSOR_HAND;
            if (chan_ctx_menu_if_rclick(app, inp, tp->media_url, tp->media_url, tp->media_url,
                                        tp->display_fname, !post_is_video(tp), post_is_gif(tp),
                                        &ca->opened_ctx, ui->f.needs_redraw)) {
            } else if (inp->btn_pressed[OS_MBTN_LEFT]) {
                *out_pick_idx = i;
            } else if (inp->btn_pressed[OS_MBTN_MIDDLE] && tp->media_url.len > 0) {
                char u[EMBED_URL_CAP];
                cstr_copy(u, (isize)sizeof(u), tp->media_url);
                os_open_url(u);
            }
        }
        chan_gallery_thumb_end(c);
    }
    canvas_pop_clip(c);
    ui_scrollbar_draw(&ui->f, sbar_r, total_h, (f32)list_r.h, &g->thumb_scroll);
    chan_surface_end(c);
}

static void gallery_ensure_video(AppState *app, const Post *p, f64 now_sec) {
    GalleryState *g = &app->gallery;
    if (g->vid_opened && g->vid_post_no == p->no) return;
    if (g->vid_blocked_429 && g->vid_post_no == p->no && app_cdn_rate_limit_until(app) > now_sec) return;
    gallery_stop_video(g);
    g->vid_post_no = p->no;
    char murl[EMBED_URL_CAP];
    cstr_copy(murl, (isize)sizeof(murl), p->media_url);
    if (app_cdn_video_blocked(app, murl)) {
        g->vid_blocked_429 = 1;
        return;
    }
    gallery_attach_video(app, g, os_video_open(murl, app->volume, !g->slideshow), p->no, !g->slideshow);
}

static void gallery_preload_adjacent(AppState *app, const Post *const *posts, isize count,
                                     i32 cur_idx, i32 req_w, i32 req_h, f64 now_sec) {
    if (count <= 1 || app_cdn_rate_limit_until(app) > now_sec) return;
    GalleryState *g = &app->gallery;
    i32 dir = (g->last_dir < 0) ? -1 : 1;
    i32 next_idx = (cur_idx + dir + (i32)count) % (i32)count;
    const Post *np = posts[next_idx];
    if (!np || post_is_video(np) || np->media_url.len <= 0 || np->media_hash == 0) return;
    if (np->media_hash == g->preloaded_hash) return;
    char nurl[EMBED_URL_CAP];
    cstr_copy(nurl, (isize)sizeof(nurl), np->media_url);
    chan_image_prefetch_media(np->media_hash, nurl, req_w, req_h);
    g->preloaded_hash = np->media_hash;
}

static void gallery_draw_stage(ChanUi *ui, ChromeAnchors *ca, Rect stage,
                               const Post *const *posts, isize count, i32 cur_idx,
                               i32 *out_nav_delta) {
    AppState *app = ui->app;
    GalleryState *g = &app->gallery;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    chan_surface_begin(c, CHAN_WT_VIEWPORT, STR("gallery_stage_bg"), stage, UI_WF_NONE);
    draw_rect_fill(c, stage, rgb_hex(GAL_STAGE_BG_HEX));

    if (!posts || count <= 0 || cur_idx < 0 || cur_idx >= count) {
        gallery_stop_video(g);
        gallery_draw_centered_pill(c, app, z, stage, STR("No images or videos in this thread"));
        chan_surface_end(c);
        return;
    }

    const Post *p = posts[cur_idx];
    i32 pad = ui_sc(z, GAL_STAGE_PAD_DP, GAL_STAGE_PAD_MIN);
    b32 stage_allow = ui->f.allow_input && ui_region_contains(stage, inp->mouse_x, inp->mouse_y);

    if (post_is_video(p)) {
        gallery_ensure_video(app, p, ui->now_sec);
        if (g->vid_blocked_429) {
            f64 cdn_until = app_cdn_rate_limit_until(app);
            i32 rem = (cdn_until > ui->now_sec) ? (i32)(cdn_until - ui->now_sec) : 0;
            Str msg = (rem > 0)
                          ? str_fmt(&app->frame, "CDN rate limited (HTTP 429, %dm %ds) — cached media still works",
                                    rem / GAL_SEC_PER_MIN, rem % GAL_SEC_PER_MIN)
                          : STR("CDN rate limited (HTTP 429)");
            gallery_draw_centered_pill(c, app, z, stage, msg);
        } else {
            i32 ctrl_h = ui_sc(z, GAL_CTRL_H_DP, GAL_CTRL_MIN_H);
            i32 max_w = i32_max(GAL_STAGE_MIN_DIM, stage.w - pad * 2);
            i32 max_h = i32_max(GAL_STAGE_MIN_DIM, stage.h - pad * 2 - ctrl_h);
            i32 nat_w = (p->w > 0) ? p->w : POST_VID_DEF_W;
            i32 nat_h = (p->h > 0) ? p->h : POST_VID_DEF_H;
            f32 sc = f32_min((f32)max_w / (f32)nat_w, (f32)max_h / (f32)nat_h);
            if (app->gallery_fit_mode == GAL_FIT_ORIGINAL && sc > 1.0f) sc = 1.0f;
            i32 vw = i32_clamp(GAL_STAGE_MIN_DIM, (i32)((f32)nat_w * sc + GAL_HALF_BIAS), max_w);
            i32 vh = i32_clamp(GAL_STAGE_MIN_DIM, (i32)((f32)nat_h * sc + GAL_HALF_BIAS), max_h);
            i32 vx = stage.x + (stage.w - vw) / 2;
            i32 vy = stage.y + (stage.h - (vh + ctrl_h)) / 2;
            Rect vid_r = rect_make(vx, vy, vw, vh);

            b32 vid_sc = 0;
            i32 dec_w = 0;
            i32 dec_h = 0;
            (void)chan_inline_video(ui, vid_r, ctrl_h, &g->vp, p->media_url, p->display_fname,
                                    "Loading video…", "Failed to load video",
                                    &vid_sc, &ca->opened_ctx, &dec_w, &dec_h);
            if (vid_sc) ca->scroll_consumed = 1;
            if (g->slideshow && g->vp.gallery_eos && count > 1) {
                g->vp.gallery_eos = 0;
                *out_nav_delta = 1;
            }
            if (stage_allow && !ca->scroll_consumed && count > 1 && f32_abs(inp->scroll_y) > GAL_EPS_TINY) {
                *out_nav_delta = (inp->scroll_y > 0.0f) ? 1 : -1;
                ca->scroll_consumed = 1;
            }
        }
        gallery_preload_adjacent(app, posts, count, cur_idx, GAL_IMG_REQ_MIN_W, GAL_IMG_REQ_MIN_H, ui->now_sec);
        chan_surface_end(c);
        return;
    }

    /* Static image / animated GIF */
    gallery_stop_video(g);
    i32 req_w = i32_clamp(GAL_IMG_REQ_MIN_W, stage.w, GAL_IMG_REQ_MAX_W);
    i32 req_h = i32_clamp(GAL_IMG_REQ_MIN_H, stage.h, GAL_IMG_REQ_MAX_H);
    char murl[EMBED_URL_CAP];
    cstr_copy(murl, (isize)sizeof(murl), p->media_url);
    ChanImageView iv = chan_image_request(p->media_hash, murl, req_w, req_h, 0,
                                          ui->now_sec, ui->f.needs_redraw);

    i32 src_w = (iv.ready && iv.w > 0) ? iv.w : i32_max(1, p->w);
    i32 src_h = (iv.ready && iv.h > 0) ? iv.h : i32_max(1, p->h);
    i32 avail_w = i32_max(GAL_STAGE_MIN_DIM, stage.w - pad * 2);
    i32 avail_h = i32_max(GAL_STAGE_MIN_DIM, stage.h - pad * 2);

    f32 sc = 1.0f;
    if (app->gallery_fit_mode == GAL_FIT_BOTH) {
        sc = f32_min(1.0f, f32_min((f32)avail_w / (f32)src_w, (f32)avail_h / (f32)src_h));
    } else if (app->gallery_fit_mode == GAL_FIT_WIDTH) {
        sc = f32_min(1.0f, (f32)avail_w / (f32)src_w);
    }
    i32 disp_w = (app->gallery_fit_mode == GAL_FIT_ORIGINAL) ? src_w : i32_max(GAL_STAGE_MIN_DIM, (i32)((f32)src_w * sc + GAL_HALF_BIAS));
    i32 disp_h = (app->gallery_fit_mode == GAL_FIT_ORIGINAL) ? src_h : i32_max(GAL_STAGE_MIN_DIM, (i32)((f32)src_h * sc + GAL_HALF_BIAS));

    f32 max_pan_x = f32_max(0.0f, (f32)(disp_w - avail_w));
    f32 max_pan_y = f32_max(0.0f, (f32)(disp_h - avail_h));
    b32 can_pan = (max_pan_x > GAL_EPS_TINY || max_pan_y > GAL_EPS_TINY);

    b32 st_hot = chan_gallery_stage_begin(c, inp, stage_allow, stage);
    if (g->panning) {
        if (inp->btn_down[OS_MBTN_LEFT] && can_pan) {
            i32 dx = inp->mouse_x - g->pan_start_x;
            i32 dy = inp->mouse_y - g->pan_start_y;
            if (i32_abs(dx) >= GAL_PAN_DRAG_THRESH || i32_abs(dy) >= GAL_PAN_DRAG_THRESH) {
                g->pan_dragged = 1;
            }
            g->pan_x = g->pan_origin_x - (f32)dx;
            g->pan_y = g->pan_origin_y - (f32)dy;
            *ui->f.needs_redraw = 1;
        } else {
            g->panning = 0;
        }
    }
    if (st_hot) {
        *ui->f.cursor = OS_CURSOR_HAND;
        if (chan_ctx_menu_if_rclick(app, inp, p->media_url, p->media_url, p->media_url,
                                    p->display_fname, 1, post_is_gif(p),
                                    &ca->opened_ctx, ui->f.needs_redraw)) {
        } else if (inp->btn_pressed[OS_MBTN_MIDDLE] && p->media_url.len > 0) {
            os_open_url(murl);
        } else if (inp->btn_pressed[OS_MBTN_LEFT]) {
            if (can_pan) {
                g->panning = 1;
                g->pan_dragged = 0;
                g->pan_start_x = inp->mouse_x;
                g->pan_start_y = inp->mouse_y;
                g->pan_origin_x = g->pan_x;
                g->pan_origin_y = g->pan_y;
            } else if (count > 1) {
                *out_nav_delta = (inp->mouse_x < stage.x + stage.w / GAL_LEFT_CLICK_DIV) ? -1 : 1;
            }
        } else if (inp->btn_released[OS_MBTN_LEFT] && can_pan && !g->pan_dragged && count > 1) {
            *out_nav_delta = (inp->mouse_x < stage.x + stage.w / GAL_LEFT_CLICK_DIV) ? -1 : 1;
        }
        if (!ca->scroll_consumed && f32_abs(inp->scroll_y) > GAL_EPS_TINY) {
            if (max_pan_y > GAL_EPS_TINY) {
                g->pan_y += inp->scroll_y * GAL_WHEEL_PAN_DP * z * app_effective_scroll_mult(app);
            } else if (count > 1) {
                *out_nav_delta = (inp->scroll_y > 0.0f) ? 1 : -1;
            }
            ca->scroll_consumed = 1;
            *ui->f.needs_redraw = 1;
        }
    }

    g->pan_x = f32_clamp(0.0f, g->pan_x, max_pan_x);
    g->pan_y = f32_clamp(0.0f, g->pan_y, max_pan_y);

    i32 ix = (max_pan_x > GAL_EPS_TINY) ? (stage.x + pad - (i32)(g->pan_x + GAL_HALF_BIAS))
                                        : (stage.x + (stage.w - disp_w) / 2);
    i32 iy = (max_pan_y > GAL_EPS_TINY) ? (stage.y + pad - (i32)(g->pan_y + GAL_HALF_BIAS))
                                        : (stage.y + (stage.h - disp_h) / 2);
    Rect img_r = rect_make(ix, iy, disp_w, disp_h);

    canvas_push_clip(c, stage);
    if (iv.ready && iv.pixels) {
        if (iv.is_animated) draw_image_scaled_uncached(c, iv.pixels, iv.w, iv.h, img_r);
        else draw_image_scaled(c, iv.pixels, iv.w, iv.h, img_r);
        gallery_preload_adjacent(app, posts, count, cur_idx, req_w, req_h, ui->now_sec);
    } else if (iv.failed) {
        f64 cdn_until = app_cdn_rate_limit_until(app);
        Str msg = STR("Failed to load image");
        if (cdn_until > ui->now_sec) {
            i32 rem = (i32)(cdn_until - ui->now_sec);
            msg = str_fmt(&app->frame, "CDN rate limited (HTTP 429, %dm %ds)",
                          rem / GAL_SEC_PER_MIN, rem % GAL_SEC_PER_MIN);
        }
        gallery_draw_centered_pill(c, app, z, stage, msg);
    } else {
        ChanImageView tv = chan_image_request(p->thumb_hash, 0, GAL_TILE_THUMB_MIN, GAL_TILE_THUMB_MIN,
                                              1, ui->now_sec, 0);
        if (tv.ready && tv.pixels) {
            draw_image_scaled(c, tv.pixels, tv.w, tv.h, img_r);
        }
        gallery_draw_centered_pill(c, app, z, stage, STR("Loading full image…"));
    }

    if (g->slideshow && count > 1 && (iv.ready || iv.failed)) {
        f64 dur = f64_max(GAL_MIN_SLIDE_SEC, app->tw.gallery_slide_sec);
        f64 elapsed = ui->now_sec - g->slide_started_t;
        f64 frac = f64_clamp(0.0, elapsed / dur, 1.0);
        i32 bar_w = (i32)((f64)stage.w * frac + GAL_HALF_BIAS);
        if (bar_w > 0) {
            draw_rect_fill(c, rect_make(stage.x, stage.y + stage.h - GAL_SLIDE_BAR_H, bar_w, GAL_SLIDE_BAR_H),
                           th->quotelink);
        }
        *ui->f.needs_redraw = 1;
        if (elapsed >= dur) {
            *out_nav_delta = 1;
        }
    }
    canvas_pop_clip(c);
    chan_gallery_stage_end(c);
    chan_surface_end(c);
}

void draw_gallery_view(ChanUi *ui, BrowserTab *tab, const HistoryEntry *cur_entry, ChromeAnchors *ca, Rect area) {
    AppState *app = ui->app;
    GalleryState *g = &app->gallery;
    if (!g->open) return;
    if (!tab || !cur_entry || cur_entry->kind != VIEW_THREAD || !tab->has_thread ||
        g->owner_tab_id != tab->tab_id) {
        gallery_close(app);
        *ui->f.needs_redraw = 1;
        return;
    }

    f32 z = ui->f.scale;
    const Post **posts = 0;
    isize count = gallery_collect_media(&app->frame, tab, &posts);
    i32 cur_idx = gallery_resolve_idx(posts, count, g->cur_post_no);
    if (cur_idx >= 0 && cur_idx < count) {
        g->cur_post_no = posts[cur_idx]->no;
    }

    i32 hdr_h = ui_sc(z, GAL_HDR_H_DP, GAL_HDR_MIN_H);
    Rect body = area;
    Rect hdr = rect_cut_top(&body, hdr_h);

    i32 nav_delta = 0;
    i32 pick_idx = IDX_NONE;
    b32 want_close = 0;
    (void)gallery_draw_header(ui, tab, ca, hdr, posts, count, cur_idx, &nav_delta, &want_close);

    b32 show_sidebar = (!app->gallery_hide_thumbs && body.w >= GAL_THUMBS_MIN_AREA_W && count > 0);
    Rect stage = body;
    if (show_sidebar) {
        i32 sb_tot = ui_sc(z, GAL_SIDEBAR_W_DP, GAL_SIDEBAR_MIN_W) + ui_sc(z, app->tw.sbar_w, GAL_SBAR_MIN_W) + 1;
        Rect sidebar = rect_cut_right(&stage, sb_tot);
        gallery_draw_sidebar(ui, ca, sidebar, posts, count, cur_idx, &pick_idx);
    }
    gallery_draw_stage(ui, ca, stage, posts, count, cur_idx, &nav_delta);

    if (want_close) {
        gallery_close(app);
        *ui->f.needs_redraw = 1;
    } else if (pick_idx >= 0 && pick_idx < count) {
        gallery_select_idx(app, posts, count, pick_idx, pick_idx < cur_idx ? -1 : 1, ui->now_sec);
        *ui->f.needs_redraw = 1;
    } else if (nav_delta != 0 && count > 0) {
        gallery_select_idx(app, posts, count, cur_idx + nav_delta, nav_delta < 0 ? -1 : 1, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
}
