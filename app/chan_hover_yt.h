#pragma once

/*
 * YouTube Link Hovercard & oEmbed Metadata Cache (included by app/chan_popovers.c).
 * Pure C11, zero JSON, zero libc, zero OS headers.
 */

enum {
    HYT_CARD_MIN_W      = 200,
    HYT_THUMB_RATIO_NUM = 9,
    HYT_THUMB_RATIO_DEN = 16,
    HYT_PAD_X_MIN       = 6,
    HYT_PAD_Y_MIN       = 5,
    HYT_TITLE_GAP_MIN   = 2,
    HYT_TITLE_MAX_LINES = 2,
    HYT_OFF_X_MIN       = 10,
    HYT_OFF_Y_MIN       = 8,
    HYT_FLIP_MIN        = 120,
    HYT_BG_HEX          = 0x111111,
};

static const f32 HYT_CARD_W_DP    = 320.0f;
static const f32 HYT_PAD_X_DP     = 10.0f;
static const f32 HYT_PAD_Y_DP     = 8.0f;
static const f32 HYT_TITLE_GAP_DP = 4.0f;
static const f32 HYT_OFF_X_DP     = 14.0f;
static const f32 HYT_OFF_Y_DP     = 12.0f;
static const f32 HYT_FLIP_DP      = 350.0f;

static YtMetaCacheSlot *chan_yt_meta_find(AppState *app, const char *video_id) {
    if (!app || !video_id || !video_id[0]) return 0;
    for (i32 i = 0; i < MAX_YT_META_CACHE; ++i) {
        if (app->yt_meta_cache[i].used && cstr_eq(app->yt_meta_cache[i].video_id, video_id)) {
            return &app->yt_meta_cache[i];
        }
    }
    return 0;
}

static YtMetaCacheSlot *chan_yt_meta_alloc(AppState *app, const char *video_id) {
    YtMetaCacheSlot *existing = chan_yt_meta_find(app, video_id);
    if (existing) return existing;
    i32 idx = -1;
    for (i32 i = 0; i < MAX_YT_META_CACHE; ++i) {
        if (!app->yt_meta_cache[i].used) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        idx = app->yt_meta_next % MAX_YT_META_CACHE;
        app->yt_meta_next = (idx + 1) % MAX_YT_META_CACHE;
    }
    YtMetaCacheSlot *slot = &app->yt_meta_cache[idx];
    mem_zero(slot, sizeof(*slot));
    slot->used = 1;
    cstr_copy_cstr(slot->video_id, (isize)sizeof(slot->video_id), video_id);
    return slot;
}

void chan_yt_meta_cache_store(AppState *app, const char *video_id, const char *title, const char *author) {
    if (!app || !video_id || !video_id[0]) return;
    YtMetaCacheSlot *slot = chan_yt_meta_alloc(app, video_id);
    slot->state = EMBED_META_READY;
    slot->req_id = 0;
    if (title) cstr_copy_cstr(slot->title, (isize)sizeof(slot->title), title);
    if (author) cstr_copy_cstr(slot->author, (isize)sizeof(slot->author), author);
}

YtMetaCacheSlot *chan_yt_meta_ensure(AppState *app, const char *video_id) {
    YtMetaCacheSlot *slot = chan_yt_meta_find(app, video_id);
    if (slot && slot->state != EMBED_META_FAILED) return slot;

    for (i32 ei = 0; ei < MAX_EMBEDDED_LINKS; ++ei) {
        const EmbeddedLink *el = &app->embeds[ei];
        if (el->used && el->kind == EMBED_YOUTUBE && el->meta_state == EMBED_META_READY &&
            cstr_eq(el->item_id, video_id)) {
            chan_yt_meta_cache_store(app, video_id, el->meta.title, el->meta.author);
            return chan_yt_meta_find(app, video_id);
        }
    }

    char api_url[EMBED_YT_API_URL_CAP];
    cstr_fmt(api_url, (isize)sizeof(api_url),
             "https://www.youtube.com/oembed?url=https://www.youtube.com/watch?v=%s&format=json",
             video_id);
    u64 req_id = chan_http_fetch_async(CHAN_HTTP_EMBED_YOUTUBE, api_url, 0, "", 0, IDX_NONE);
    if (!req_id) return 0;
    slot = chan_yt_meta_alloc(app, video_id);
    slot->state = EMBED_META_LOADING;
    slot->req_id = req_id;
    return slot;
}

b32 chan_yt_meta_on_http_result(AppState *app, const ChanHttpResult *res) {
    if (!app || !res || res->kind != CHAN_HTTP_EMBED_YOUTUBE || res->req_id == 0) return 0;
    for (i32 i = 0; i < MAX_YT_META_CACHE; ++i) {
        YtMetaCacheSlot *slot = &app->yt_meta_cache[i];
        if (!slot->used || slot->req_id != res->req_id) continue;
        slot->req_id = 0;
        if (res->status_code == HTTP_OK && res->parsed_ok) {
            cstr_copy_cstr(slot->title, (isize)sizeof(slot->title), res->embed_meta.title);
            cstr_copy_cstr(slot->author, (isize)sizeof(slot->author), res->embed_meta.author);
            slot->state = EMBED_META_READY;
        } else {
            slot->state = EMBED_META_FAILED;
        }
        return 1;
    }
    return 0;
}

void chan_hover_yt_maybe_set(AppState *app, Str url, const OS_Input *inp, b32 *out_hit_yt) {
    if (!app || !inp || url.len <= 0) return;
    char vid[CHAN_EMBED_HANDLE_CAP] = {0};
    if (classify_embed_url(url, vid, 0) != EMBED_YOUTUBE || !vid[0]) return;
    if (out_hit_yt) *out_hit_yt = 1;
    app->hover_quote.active = 0;
    HoverYtState *hy = &app->hover_yt;
    if (!hy->active || !cstr_eq(hy->video_id, vid)) {
        hy->active = 1;
        cstr_copy_cstr(hy->video_id, (isize)sizeof(hy->video_id), vid);
        cstr_fmt(hy->thumb_url, (isize)sizeof(hy->thumb_url),
                 "https://i.ytimg.com/vi/%s/mqdefault.jpg", vid);
        hy->thumb_hash = hash64_str(str_from_cstr(hy->thumb_url));
        hy->started_at = app->last_time_sec;
        hy->meta_rejected = 0;
    }
    hy->anchor_x = inp->mouse_x;
    hy->anchor_y = inp->mouse_y;
}

void draw_hover_yt_overlay(AppState *app, SwCanvas *c, Rect viewport, f64 now_sec, b32 *out_needs_redraw) {
    if (!app || !c || !app->hover_yt.active || !app->hover_yt.video_id[0]) return;
    HoverYtState *hy = &app->hover_yt;
    const ThemePalette *th = app_theme(app);
    f32 z = app->zoom;

    Rect vp = (viewport.w > 0 && viewport.h > 0) ? viewport : rect_make(0, 0, c->w, c->h);
    i32 pad_x = ui_sc(z, HYT_PAD_X_DP, HYT_PAD_X_MIN);
    i32 pad_y = ui_sc(z, HYT_PAD_Y_DP, HYT_PAD_Y_MIN);
    i32 title_gap = ui_sc(z, HYT_TITLE_GAP_DP, HYT_TITLE_GAP_MIN);
    i32 f13 = ui_font_px(z, app->tw.font_ui_md);
    i32 f11 = ui_font_px(z, app->tw.font_badge);
    OS_FontMetrics fm13 = os_font_metrics(OS_FONT_BOLD, f13);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);

    i32 inner_w = i32_min(ui_sc(z, HYT_CARD_W_DP, HYT_CARD_MIN_W),
                          i32_max(HYT_CARD_MIN_W, vp.w - pad_x * 2));
    i32 thumb_h = (inner_w * HYT_THUMB_RATIO_NUM) / HYT_THUMB_RATIO_DEN;

    const YtMetaCacheSlot *slot = chan_yt_meta_find(app, hy->video_id);
    b32 probing = now_sec - hy->started_at < HOVER_COLD_DEBOUNCE_SEC;
    ChanImageView iv = chan_image_request(hy->thumb_hash, probing ? 0 : hy->thumb_url,
                                          inner_w, thumb_h, 0, now_sec, out_needs_redraw);
    if (probing) {
        if ((!slot || !iv.ready) && out_needs_redraw) *out_needs_redraw = 1;
        if (!iv.ready && (!slot || slot->state != EMBED_META_READY)) return;
    } else if (!slot && !hy->meta_rejected) {
        slot = chan_yt_meta_ensure(app, hy->video_id);
        hy->meta_rejected = !slot;
    }
    b32 has_title = (slot && slot->title[0] != 0);
    Str ttl = has_title ? str_from_cstr(slot->title)
            : ((hy->meta_rejected || (slot && slot->state == EMBED_META_FAILED)) ? STR("YouTube video") : STR("Loading title…"));
    Str auth = (slot && slot->author[0])
            ? str_fmt(&app->frame, "YouTube · %s", slot->author)
            : STR("YouTube");

    WrappedTextLines tlines = wrap_plain_text_lines(&app->frame, ttl, OS_FONT_BOLD, f13,
                                                    i32_max(HYT_CARD_MIN_W / 2, inner_w - pad_x * 2),
                                                    HYT_TITLE_MAX_LINES);
    i32 line_step = fm13.line_height + 2;
    i32 title_h = (i32)isize_max(1, tlines.count) * line_step;
    i32 info_h = pad_y + title_h + title_gap + fm11.line_height + pad_y;
    i32 box_w = inner_w + 2;
    i32 box_h = 1 + thumb_h + 1 + info_h + 1;

    i32 off_x = ui_sc(z, HYT_OFF_X_DP, HYT_OFF_X_MIN);
    i32 off_y = ui_sc(z, HYT_OFF_Y_DP, HYT_OFF_Y_MIN);
    i32 flip_margin = ui_sc(z, HYT_FLIP_DP, HYT_FLIP_MIN);
    i32 threshold = i32_max(vp.w / 2, vp.w - flip_margin);
    b32 place_right = ((hy->anchor_x - vp.x) <= threshold);
    i32 px = i32_clamp(vp.x, place_right ? (hy->anchor_x + off_x) : (hy->anchor_x - off_x - box_w),
                       i32_max(vp.x, vp.x + vp.w - box_w));
    i32 py_below = hy->anchor_y + off_y;
    i32 py_above = hy->anchor_y - off_y - box_h;
    i32 py = (py_below + box_h <= vp.y + vp.h) ? py_below : py_above;
    py = i32_clamp(vp.y, py, i32_max(vp.y, vp.y + vp.h - box_h));
    Rect box = rect_make(px, py, box_w, box_h);

    canvas_push_clip(c, vp);
    chan_surface_begin(c, CHAN_WT_HOVERCARD, STR("hover_yt"), box, UI_WF_NONE);
    draw_rect_fill(c, box, th->reply_bg);

    Rect inner = rect_pad(box, 1);
    Rect thumb_r = rect_cut_top(&inner, thumb_h);
    if (iv.ready && iv.pixels) {
        draw_image_scaled(c, iv.pixels, iv.w, iv.h, thumb_r);
    } else {
        draw_rect_fill(c, thumb_r, rgb_hex(HYT_BG_HEX));
        Str msg = iv.failed ? STR("Thumbnail unavailable") : STR("Loading thumbnail…");
        i32 mw = os_text_width(OS_FONT_REGULAR, f11, msg);
        draw_text(c, OS_FONT_REGULAR, f11, thumb_r.x + (thumb_r.w - mw) / 2,
                  thumb_r.y + (thumb_r.h - fm11.line_height) / 2, msg, th->muted_text);
    }

    draw_rect_fill(c, rect_cut_top(&inner, 1), th->bar_border);

    Rect info = rect_pad_xy(inner, pad_x, pad_y);
    canvas_push_clip(c, info);
    Color title_col = has_title ? th->text : th->muted_text;
    for (isize li = 0; li < tlines.count; ++li) {
        Rect lr = rect_cut_top(&info, line_step);
        draw_text(c, OS_FONT_BOLD, f13, lr.x, lr.y, tlines.lines[li], title_col);
    }
    (void)rect_cut_top(&info, title_gap);
    Rect ar = rect_cut_top(&info, fm11.line_height);
    draw_text(c, OS_FONT_REGULAR, f11, ar.x, ar.y, auth, th->muted_text);
    canvas_pop_clip(c);

    draw_rect_outline(c, box, rgba(0, 0, 0, RGBA_MAX), 1);
    chan_surface_end(c);
    canvas_pop_clip(c);
}
