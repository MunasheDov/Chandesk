/*
 * Core Module: ChanDesk-Specific Widgets (Scroll Handler, Inline Video Player,
 * Hover Media Trigger & UTF-8 Word Wrapper).
 * Generic immediate-mode primitives live in base/base_ui.h.
 * Pure C11, zero JSON, zero libc, zero OS headers.
 */

#include "app/chan_internal.h"

enum {
    WID_VOL_LBL_CAP     = 20,
    WID_TIME_LBL_CAP    = 32,
    WID_SEC_PER_MIN     = 60,
    WID_BAR_MIN_H       = 12,
    WID_BTN_PAD_MIN     = 2,
    WID_BTN_PLAY_MIN_W  = 18,
    WID_BTN_X_MIN_W     = 16,
    WID_BTN_VOL_MIN_W   = 30,
    WID_TIME_PAD_MIN    = 4,
    WID_SCR_MIN_W       = 24,
    WID_SCR_GAP_MIN     = 3,
    WID_TRK_H_HOT_MIN   = 4,
    WID_TRK_H_MIN       = 3,
    WID_SCR_CURSOR_PAD  = 4,
    WID_SCR_CURSOR_A    = 110,
    WID_KNOB_W_MIN      = 5,
    WID_KNOB_H_MIN      = 8,
    WID_WRAP_MIN_W      = 40,
    WID_ASCII_SPACE     = 32u,
    WID_ASCII_DEL       = 128u,
};

static const f32 WID_SCROLL_SMOOTH_STEP = 60.0f;
static const f32 WID_SCROLL_PAGE_MIN    = 120.0f;
static const f32 WID_SCROLL_PAGE_FRAC   = 0.85f;
static const f64 WID_SESSION_DIRTY_SEC  = 1.5;
static const f32 WID_VOL_MUTE_EPS       = 0.001f;
static const f32 WID_PCT_SCALE          = 100.0f;
static const f32 WID_BTN_PAD_DP         = 4.0f;
static const f32 WID_BTN_YPAD_DP        = 3.0f;
static const f32 WID_BTN_PLAY_W_DP      = 26.0f;
static const f32 WID_BTN_X_W_DP         = 24.0f;
static const f32 WID_BTN_VOL_W_DP       = 44.0f;
static const f32 WID_TIME_PAD_DP        = 8.0f;
static const f32 WID_SCR_MIN_W_DP       = 40.0f;
static const f32 WID_SCR_GAP_DP         = 6.0f;
static const f32 WID_TRK_H_HOT_DP       = 6.0f;
static const f32 WID_TRK_H_DP           = 4.0f;
static const f64 WID_DUR_MIN_EPS        = 0.01;
static const f32 WID_KNOB_W_DP          = 8.0f;
static const f32 WID_KNOB_H_DP          = 12.0f;
static const f32 WID_TIME_PAD_X_DP      = 2.0f;

void chan_handle_scroll(ChanUi *ui, ScrollState *sc, Rect viewport, f32 max_scroll,
                        i32 key_scroll_dir, b32 scroll_consumed, b32 on_wheel_clear_hovers) {
    AppState *app = ui->app;
    f32 prev_target = sc->target_y;

    if (ui->f.allow_input && !scroll_consumed && ui->f.inp->scroll_y != 0.0f &&
        rect_contains(viewport, ui->f.inp->mouse_x, ui->f.inp->mouse_y)) {
        f32 mult = app_effective_scroll_mult(app);
        f32 step = ui->f.inp->scroll_is_smooth ? WID_SCROLL_SMOOTH_STEP : app->tw.scroll_step_px;
        sc->target_y = f32_clamp(0.0f, sc->target_y + ui->f.inp->scroll_y * step * mult, max_scroll);
        if (on_wheel_clear_hovers) {
            app->hover_quote.active = 0;
            hover_media_stop(app);
        }
    }

    if (key_scroll_dir != 0) {
        f32 page = f32_max(WID_SCROLL_PAGE_MIN, (f32)viewport.h * WID_SCROLL_PAGE_FRAC);
        if (key_scroll_dir == -1) smooth_scroll_jump(sc, sc->target_y - page, max_scroll, app->scroll_smooth);
        else if (key_scroll_dir == 1) smooth_scroll_jump(sc, sc->target_y + page, max_scroll, app->scroll_smooth);
        else if (key_scroll_dir == -2) smooth_scroll_jump(sc, 0.0f, max_scroll, app->scroll_smooth);
        else if (key_scroll_dir == 2) smooth_scroll_jump(sc, max_scroll, max_scroll, app->scroll_smooth);
    }

    if (smooth_scroll_step(sc, max_scroll, ui->f.dt, app->scroll_smooth)) {
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }
    if (f32_abs(sc->target_y - prev_target) > 0.5f) {
        app_mark_session_dirty(app, WID_SESSION_DIRTY_SEC);
    }
}

b32 chan_inline_video(ChanUi *ui, Rect vid_r, i32 ctrl_h, VideoPlayerState *vp,
                      Str link_url, Str filename, const char *loading_lbl, const char *failed_lbl,
                      b32 *out_scroll_consumed, b32 *out_opened_ctx,
                      i32 *out_vid_w, i32 *out_vid_h) {
    AppState *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    b32 close_clicked = 0;

    b32 new_vf = 0;
    OS_VideoFrame vf = os_video_poll(vp->video, &new_vf);
    if (vf.ready && !vf.playing && !vp->loop) vp->playing = 0;
    if (vp->scrub_state == VSCRUB_GRACE && ui->now_sec >= vp->seek_grace_until) vp->scrub_state = VSCRUB_IDLE;
    if (new_vf && ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    if (vp->playing && !vf.failed && ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    if (out_vid_w) *out_vid_w = vf.w;
    if (out_vid_h) *out_vid_h = vf.h;

    if (vf.ready && vf.pixels && vf.w > 0 && vf.h > 0) {
        draw_image_scaled(c, vf.pixels, vf.w, vf.h, vid_r);
    } else {
        draw_rect_fill(c, vid_r, th->inline_bg);
        const char *lbl = vf.failed ? failed_lbl : loading_lbl;
        i32 px = ui_font_px(z, app->tw.font_ui_sm);
        OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, px);
        i32 tw = os_text_width(OS_FONT_REGULAR, px, str_from_cstr(lbl));
        draw_text(c, OS_FONT_REGULAR, px, vid_r.x + (vid_r.w - tw) / 2,
                  vid_r.y + (vid_r.h - fm.line_height) / 2, str_from_cstr(lbl), th->muted_text);
    }
    draw_rect_outline(c, vid_r, th->preview_border, 1);

    if (ui->f.allow_input && rect_contains(vid_r, inp->mouse_x, inp->mouse_y)) {
        if (ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
        if (inp->btn_pressed[OS_MBTN_RIGHT]) {
            app_open_media_context_menu(app, inp->mouse_x, inp->mouse_y, STR_EMPTY, link_url, link_url, filename, 0, 0);
            if (out_opened_ctx) *out_opened_ctx = 1;
        } else if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_MIDDLE]) {
            close_clicked = 1;
        } else if (inp->scroll_y != 0.0f && vf.has_audio) {
            app_set_volume(app, app->volume - inp->scroll_y * app->tw.vol_step);
            vp->muted = (app->volume <= WID_VOL_MUTE_EPS);
            os_video_set_volume(vp->video, app->volume, vp->muted);
            if (out_scroll_consumed) *out_scroll_consumed = 1;
        }
    }

    /* Classic video control bar + scrubber directly below */
    Rect cbar = rect_make(vid_r.x, vid_r.y + vid_r.h, vid_r.w, ctrl_h);
    draw_rect_fill(c, cbar, th->bar_bg);
    draw_rect_outline(c, cbar, th->bar_border, 1);

    i32 cpad = ui_sc(z, WID_BTN_PAD_DP, WID_BTN_PAD_MIN);
    i32 cgap = ui_sc(z, WID_BTN_PAD_DP, WID_BTN_PAD_MIN);
    i32 cy_pad = ui_sc(z, WID_BTN_YPAD_DP, WID_BTN_PAD_MIN);
    i32 cx = cbar.x + cpad;
    i32 cy = cbar.y + cy_pad;
    i32 bh = i32_max(WID_BAR_MIN_H, cbar.h - cy_pad * 2);
    i32 vf12 = ui_font_px(z, app->tw.font_ui_sm);
    i32 vf11 = ui_font_px(z, app->tw.font_ui_xs);

    i32 play_w = ui_sc(z, WID_BTN_PLAY_W_DP, WID_BTN_PLAY_MIN_W);
    if (ui_button(&ui->f, rect_make(cx, cy, play_w, bh), vp->playing ? STR("||") : STR(">"), vf12, 1, 0, 0, 0).clicked) {
        vp->playing = !vp->playing;
        os_video_set_playing(vp->video, vp->playing);
    }
    cx += play_w + cgap;

    i32 rx = cbar.x + cbar.w - cpad;
    i32 xbtn_w = ui_sc(z, WID_BTN_X_W_DP, WID_BTN_X_MIN_W);
    rx -= xbtn_w;
    if (ui_button(&ui->f, rect_make(rx, cy, xbtn_w, bh), STR("x"), vf12, 1, 0, 0, 0).clicked) {
        close_clicked = 1;
    }

    rx -= (xbtn_w + cgap);
    if (ui_button(&ui->f, rect_make(rx, cy, xbtn_w, bh), STR("R"), vf11, 1, vp->loop, 0, 0).clicked) {
        vp->loop = !vp->loop;
        os_video_set_loop(vp->video, vp->loop);
    }

    char vlbl[WID_VOL_LBL_CAP];
    i32 vpct = (i32)(app->volume * WID_PCT_SCALE + 0.5f);
    if (vp->muted || vpct == 0) {
        cstr_copy(vlbl, (isize)sizeof(vlbl), STR("Mute"));
    } else {
        cstr_fmt(vlbl, (isize)sizeof(vlbl), "%d%%", vpct);
    }
    i32 vol_w = ui_sc(z, WID_BTN_VOL_W_DP, WID_BTN_VOL_MIN_W);
    rx -= (vol_w + cgap);
    if (ui_button(&ui->f, rect_make(rx, cy, vol_w, bh), str_from_cstr(vlbl), vf11, 1, vp->muted, 0, 0).clicked) {
        vp->muted = !vp->muted;
        os_video_set_volume(vp->video, app->volume, vp->muted);
    }

    f64 disp_pos = (vp->scrub_state != VSCRUB_IDLE) ? vp->scrub_val_sec : vf.pos_sec;
    char tlbl[WID_TIME_LBL_CAP];
    i32 p_s = i32_max(0, (i32)disp_pos);
    i32 d_s = i32_max(0, (i32)vf.dur_sec);
    cstr_fmt(tlbl, (isize)sizeof(tlbl), "%d:%02d/%d:%02d",
             p_s / WID_SEC_PER_MIN, p_s % WID_SEC_PER_MIN,
             d_s / WID_SEC_PER_MIN, d_s % WID_SEC_PER_MIN);
    OS_FontMetrics fm_vt = os_font_metrics(OS_FONT_REGULAR, vf11);
    i32 tw = os_text_width(OS_FONT_REGULAR, vf11, str_from_cstr(tlbl)) + ui_sc(z, WID_TIME_PAD_DP, WID_TIME_PAD_MIN);
    rx -= tw;
    draw_text(c, OS_FONT_REGULAR, vf11, rx + ui_sc(z, WID_TIME_PAD_X_DP, 1), cy + (bh - fm_vt.line_height) / 2,
              str_from_cstr(tlbl), th->muted_text);

    Rect scr = rect_make(cx + 2, cy, i32_max(ui_sc(z, WID_SCR_MIN_W_DP, WID_SCR_MIN_W), rx - cx - ui_sc(z, WID_SCR_GAP_DP, WID_SCR_GAP_MIN)), bh);
    b32 scr_hot = ui->f.allow_input && rect_contains(scr, inp->mouse_x, inp->mouse_y);
    if (scr_hot && ui->f.cursor) *ui->f.cursor = OS_CURSOR_HAND;
    if (scr_hot && inp->btn_pressed[OS_MBTN_LEFT] && vf.dur_sec > 0.0) {
        vp->scrub_state = VSCRUB_DRAGGING;
        os_video_set_volume(vp->video, app->volume, 1);
        f64 frac = f64_clamp(0.0, (f64)(inp->mouse_x - scr.x) / (f64)i32_max(1, scr.w), 1.0);
        vp->scrub_val_sec = frac * vf.dur_sec;
        vp->last_seek_t = ui->now_sec;
        os_video_seek(vp->video, vp->scrub_val_sec, 0);
    }
    if (vp->scrub_state == VSCRUB_DRAGGING) {
        if (inp->btn_down[OS_MBTN_LEFT] && vf.dur_sec > 0.0) {
            f64 frac = f64_clamp(0.0, (f64)(inp->mouse_x - scr.x) / (f64)i32_max(1, scr.w), 1.0);
            vp->scrub_val_sec = frac * vf.dur_sec;
            if (ui->now_sec - vp->last_seek_t >= app->tw.seek_throttle_sec) {
                vp->last_seek_t = ui->now_sec;
                os_video_seek(vp->video, vp->scrub_val_sec, 0);
            }
        } else {
            vp->scrub_state = VSCRUB_GRACE;
            vp->seek_grace_until = ui->now_sec + app->tw.seek_grace_sec;
            os_video_seek(vp->video, vp->scrub_val_sec, 1);
            os_video_set_volume(vp->video, app->volume, vp->muted);
        }
        if (ui->f.needs_redraw) *ui->f.needs_redraw = 1;
    }

    i32 trk_h = (scr_hot || vp->scrub_state == VSCRUB_DRAGGING) ? ui_sc(z, WID_TRK_H_HOT_DP, WID_TRK_H_HOT_MIN) : ui_sc(z, WID_TRK_H_DP, WID_TRK_H_MIN);
    i32 trk_y = scr.y + (scr.h - trk_h) / 2;
    draw_rect_fill(c, rect_make(scr.x, trk_y, scr.w, trk_h), th->input_bg);
    f64 frac = (vf.dur_sec > WID_DUR_MIN_EPS) ? f64_clamp(0.0, disp_pos / vf.dur_sec, 1.0) : 0.0;
    i32 fill_w = (i32)(frac * (f64)scr.w + 0.5);
    if (fill_w > 0) draw_rect_fill(c, rect_make(scr.x, trk_y, fill_w, trk_h), th->quotelink);
    if (scr_hot && vp->scrub_state != VSCRUB_DRAGGING) {
        draw_rect_fill(c, rect_make(inp->mouse_x, scr.y + 2, 1, scr.h - WID_SCR_CURSOR_PAD), rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, WID_SCR_CURSOR_A));
    }
    i32 knob_w = ui_sc(z, WID_KNOB_W_DP, WID_KNOB_W_MIN);
    i32 knob_h = i32_min(scr.h, ui_sc(z, WID_KNOB_H_DP, WID_KNOB_H_MIN));
    i32 knob_x = i32_clamp(scr.x, scr.x + fill_w - knob_w / 2, scr.x + scr.w - knob_w);
    draw_rect_fill(c, rect_make(knob_x, scr.y + (scr.h - knob_h) / 2, knob_w, knob_h), th->text);
    return close_clicked;
}

void hover_media_trigger(AppState *app, const Post *p, const OS_Input *inp) {
    if (!app || !p || !post_has_media(p)) return;
    HoverMediaState *hm = &app->hover_media;
    if (!hm->active || hm->media_hash != p->media_hash) {
        hover_media_stop(app);
        hm->active = 1;
        hm->media_hash = p->media_hash;
        cstr_copy(hm->url, (isize)sizeof(hm->url), p->media_url);
        hm->nat_w = i32_max(1, p->w);
        hm->nat_h = i32_max(1, p->h);
        hm->is_video = post_is_video(p);
        hm->is_gif = post_is_gif(p);
        hm->place_right = (inp->mouse_x < inp->win_w / 2);
        if (hm->is_video && hm->url[0]) {
            hm->video = os_video_open(hm->url, app->volume, 1);
        }
    }
    hm->anchor_x = inp->mouse_x;
    hm->anchor_y = inp->mouse_y;
}

isize wrap_next_line(Str text, isize start, OS_FontStyle st, i32 px, i32 max_w,
                     isize bold_end, i32 *out_w) {
    if (out_w) *out_w = 0;
    if (start >= text.len) return text.len;
    max_w = i32_max(WID_WRAP_MIN_W, max_w);

    const OS_FontPage *pg_reg  = os_font_page(st, px);
    const OS_FontPage *pg_bold = (bold_end > start) ? os_font_page(OS_FONT_BOLD, px) : 0;

    isize end = start;
    isize last_sp = -1;
    i32 lw = 0;
    i32 last_sp_w = 0;
    const u8 *p = text.data + start;
    const u8 *pe = text.data + text.len;
    while (p < pe) {
        u8 b0 = *p;
        if (b0 == '\n' || b0 == '\r') break;
        isize byte_off = (isize)(p - text.data);
        b32 is_bold = (bold_end > 0 && byte_off < bold_end);
        const OS_FontPage *pg = is_bold ? pg_bold : pg_reg;
        u32 cp = 0;
        i32 adv = 0;
        if (pg && b0 >= WID_ASCII_SPACE && b0 < WID_ASCII_DEL) {
            cp = b0;
            adv = (i32)pg->ascii_adv[b0 - WID_ASCII_SPACE];
            p++;
        } else {
            cp = utf8_next(&p, pe);
            adv = os_font_glyph(is_bold ? OS_FONT_BOLD : st, px, cp).advance;
        }
        if (lw + adv > max_w && end > start) {
            if (last_sp > start) {
                end = last_sp;
                lw = last_sp_w;
            }
            break;
        }
        lw += adv;
        end = (isize)(p - text.data);
        if (cp == ' ' || cp == '/' || cp == '-') {
            last_sp = end;
            last_sp_w = lw;
        }
    }
    if (end == start) {
        const u8 *p2 = text.data + start;
        b32 is_bold = (bold_end > 0 && start < bold_end);
        u32 cp = utf8_next(&p2, pe);
        end = (isize)(p2 - text.data);
        lw = os_font_glyph(is_bold ? OS_FONT_BOLD : st, px, cp).advance;
    }
    if (out_w) *out_w = lw;
    return end;
}

WrappedTextLines wrap_plain_text_lines(Arena *a, Str text, OS_FontStyle st, i32 px, i32 max_w, isize max_lines) {
    WrappedTextLines out = {0};
    if (text.len <= 0 || max_lines <= 0) return out;
    StrSlice lines = {0};
    isize pos = 0;
    while (pos < text.len && lines.len < max_lines) {
        if (text.data[pos] == '\r') {
            pos++;
            continue;
        }
        if (text.data[pos] == '\n') {
            str_slice_arr_append(a, &lines, STR_EMPTY);
            pos++;
            continue;
        }
        i32 lw = 0;
        isize end = wrap_next_line(text, pos, st, px, max_w, 0, &lw);
        Str ln = str_trim(str_slice(text, pos, end));
        str_slice_arr_append(a, &lines, ln);
        if (lw > out.max_w) out.max_w = lw;
        pos = end;
        while (pos < text.len && text.data[pos] == ' ') pos++;
        if (pos < text.len && text.data[pos] == '\r') pos++;
        if (pos < text.len && text.data[pos] == '\n') pos++;
    }
    out.lines = lines.data;
    out.count = lines.len;
    return out;
}
