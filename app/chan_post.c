/*
 * Core Module: Post Measurement/Rendering (OP, Reply, Inline, Hovercard),
 * Quote Hovercards & 4chanX Hover Media Overlays (Pure C11).
 * Zero OS headers, zero JSON, zero libc.
 */

#include "app/chan_internal.h"

/* ---- Header & Media Box Helpers ---- */

typedef u8 HdrKind;
enum {
    HDR_SUB = 0, HDR_NAME, HDR_TRIP, HDR_CAP, HDR_ID, HDR_COUNTRY,
    HDR_NOW, HDR_NO, HDR_OP, HDR_STICKY, HDR_CLOSED, HDR_ARCHIVED,
};

typedef struct {
    HdrKind      kind;
    OS_FontStyle style;
    i32          px;
    i32          x, y, w;
    Str          text;
} HdrSeg;

typedef struct {
    i32 x, y, w;
    i64 no;
    Str label;
} BlPos;

static void push_hseg(HdrSeg *hsegs, i32 *hseg_n, i32 cap, HdrKind k, OS_FontStyle st,
                      i32 px, Str s, i32 extra_w) {
    if (*hseg_n >= cap || s.len <= 0) return;
    HdrSeg seg = { k, st, px, 0, 0, os_text_width(st, px, s) + extra_w, s };
    hsegs[(*hseg_n)++] = seg;
}

static i32 compute_thumb_box(const Post *p, f32 zoom, b32 is_preview, b32 is_inline, i32 *out_w, i32 *out_h) {
    f32 z = is_preview ? f32_min(zoom, kPostPrevZoomCap) : zoom;
    i32 base = (post_is_op(p) && !is_preview && !is_inline) ? POST_OP_THUMB_DEF : POST_THUMB_DEF;
    i32 max_d = i32_max(POST_THUMB_MIN_MAX, (i32)((f32)base * z + 0.5f));
    if (is_preview) max_d = i32_min(max_d, POST_THUMB_PREVIEW_CAP);
    i32 nw = p->tn_w > 0 ? p->tn_w : (p->w > 0 ? p->w : max_d);
    i32 nh = p->tn_h > 0 ? p->tn_h : (p->h > 0 ? p->h : (max_d * POST_THUMB_ASPECT_NUM) / POST_THUMB_ASPECT_DEN);
    f32 sc = f32_min(1.0f, f32_min((f32)max_d / (f32)i32_max(1, nw), (f32)max_d / (f32)i32_max(1, nh)));
    *out_w = i32_max(POST_THUMB_MIN_DIM, (i32)((f32)nw * sc + 0.5f));
    *out_h = i32_max(POST_THUMB_MIN_DIM, (i32)((f32)nh * sc + 0.5f));
    return max_d;
}

static i32 compute_expanded_media_box(const Post *p, i32 max_w, i32 max_h, i32 *out_w, i32 *out_h) {
    i32 nw = p->w > 0 ? p->w : POST_VID_DEF_W;
    i32 nh = p->h > 0 ? p->h : POST_VID_DEF_H;
    f32 sc = f32_min(1.0f, f32_min((f32)max_w / (f32)nw, (f32)max_h / (f32)nh));
    *out_w = i32_max(post_is_video(p) ? POST_VID_MIN_W : POST_IMG_MIN_DIM, (i32)((f32)nw * sc + 0.5f));
    *out_h = i32_max(post_is_video(p) ? POST_VID_MIN_H : POST_IMG_MIN_DIM, (i32)((f32)nh * sc + 0.5f));
    return 1;
}

static i32 comment_char_index_at_mouse(const CommentLayout *cl, i32 com_x0, i32 com_y0, i32 text_px,
                                       const OS_Input *inp) {
    i32 best_idx = 0;
    i32 best_dist = POST_HIT_INF_DIST;
    for (isize ri = 0; ri < cl->run_count; ++ri) {
        const CommentRun *r = &cl->runs[ri];
        i32 ry = com_y0 + r->y + r->h / 2;
        i32 dy = i32_abs(inp->mouse_y - ry);
        i32 rx = com_x0 + r->x;
        i32 dx = (inp->mouse_x < rx) ? (rx - inp->mouse_x)
               : (inp->mouse_x > rx + r->w) ? (inp->mouse_x - (rx + r->w)) : 0;
        i32 d = dy * POST_HIT_DY_WEIGHT + dx;
        if (d < best_dist) {
            best_dist = d;
            OS_FontStyle st;
            i32 px = comment_token_font(r->kind, text_px, &st);
            i32 acc = rx;
            best_idx = r->char_start;
            const u8 *cp_p = r->text.data;
            const u8 *cp_e = r->text.data + r->text.len;
            while (cp_p < cp_e) {
                const u8 *prev = cp_p;
                u32 cp = utf8_next(&cp_p, cp_e);
                i32 adv = os_font_glyph(st, px, cp).advance;
                if (inp->mouse_x < acc + adv / 2) {
                    best_idx = r->char_start + (i32)(prev - r->text.data);
                    break;
                }
                acc += adv;
                best_idx = r->char_start + (i32)(cp_p - r->text.data);
            }
        }
    }
    return best_idx;
}

static void draw_post_file_row(PostRenderCtx *ctx, const ChanUi *ui, const Post *p,
                               b32 has_file, i32 lx, i32 *cur_y, i32 file_h, i32 file_px,
                               OS_FontMetrics fm_file, Str short_fname) {
    if (!has_file) return;
    AppState *app = ctx->app;
    SwCanvas *c = ctx->canvas;
    const OS_Input *inp = ctx->inp;
    const ThemePalette *th = ui->th;

    i32 fx = lx;
    fx += draw_text(c, OS_FONT_REGULAR, file_px, fx, *cur_y, STR("File: "), th->muted_text);
    i32 fnw = os_text_width(OS_FONT_REGULAR, file_px, short_fname);
    Rect fnr = rect_make(fx, *cur_y, fnw, fm_file.line_height);
    b32 fn_hot = !ctx->is_preview && ctx->allow_input && rect_contains(fnr, inp->mouse_x, inp->mouse_y);
    if (fn_hot) {
        if (ctx->out_cursor) *ctx->out_cursor = OS_CURSOR_HAND;
        if (chan_ctx_menu_if_rclick(app, inp, p->media_url, p->media_url, p->media_url,
                                    p->display_fname, !post_is_video(p), post_is_gif(p),
                                    ctx->out_opened_ctx, ctx->out_needs_redraw)) {
        } else if (inp->btn_pressed[OS_MBTN_LEFT] && p->media_url.len > 0) {
            char u[POST_URL_SHORT_CAP];
            cstr_copy(u, (isize)sizeof(u), p->media_url);
            os_open_url(u);
        }
    }
    fx += draw_text_deco(c, OS_FONT_REGULAR, file_px, fx, *cur_y, short_fname,
                         fn_hot ? th->quotelink : th->link, fn_hot ? DECO_UNDERLINE : DECO_NONE);
    fx += POST_FILE_GAP;
    fx += draw_text(c, OS_FONT_REGULAR, file_px, fx, *cur_y, p->file_meta_str, th->muted_text);
    if (!ctx->is_preview) {
        fx += POST_FILE_GAP;
        if (ui_link_text(&ui->f, fx, *cur_y, file_px, STR("[Save]"), th->link, th->quotelink, 0, 0) &&
            p->media_url.len > 0) {
            char u[POST_URL_SHORT_CAP], fn[POST_FNAME_CAP];
            cstr_copy(u, (isize)sizeof(u), p->media_url);
            cstr_copy(fn, (isize)sizeof(fn), p->display_fname);
            chan_save_media_async(u, fn);
            app_set_status(app, "Choosing save location for %s…", fn);
        }
    }
    *cur_y += file_h;
}

static void draw_post_header_row(PostRenderCtx *ctx, const ThemePalette *th, const Post *p,
                                 const HdrSeg *hsegs, i32 hseg_n, const BlPos *bl_pos,
                                 i32 origin_x, i32 card_w, i32 lx, i32 *cur_y, i32 hdr_h,
                                 i32 text_px, i32 bl_px, OS_FontMetrics fm_txt, OS_FontMetrics fm_bl,
                                 i32 close_pad_w) {
    AppState *app = ctx->app;
    BrowserTab *tab = ctx->tab;
    SwCanvas *c = ctx->canvas;
    const OS_Input *inp = ctx->inp;
    f32 z = app->zoom;

    i32 hy = *cur_y;
    for (i32 i = 0; i < hseg_n; ++i) {
        const HdrSeg *hs = &hsegs[i];
        i32 sx = lx + hs->x;
        i32 sy = hy + hs->y;
        switch (hs->kind) {
            case HDR_SUB:     draw_text(c, hs->style, hs->px, sx, sy, hs->text, th->subject); break;
            case HDR_NAME:    draw_text(c, hs->style, hs->px, sx, sy, hs->text, th->name); break;
            case HDR_TRIP:    draw_text(c, hs->style, hs->px, sx, sy, hs->text, th->trip); break;
            case HDR_CAP:     draw_text(c, hs->style, hs->px, sx, sy, hs->text, th->capcode); break;
            case HDR_OP:      draw_text(c, hs->style, hs->px, sx, sy, hs->text, th->subject); break;
            case HDR_CLOSED:  draw_text(c, hs->style, hs->px, sx, sy, hs->text, th->capcode); break;
            case HDR_COUNTRY:
            case HDR_STICKY:
            case HDR_ARCHIVED:
                draw_text(c, hs->style, hs->px, sx, sy, hs->text, th->muted_text);
                break;
            case HDR_ID: {
                Color pbg, pfg;
                poster_id_colors(hs->text, &pbg, &pfg);
                draw_rect_fill(c, rect_make(sx, sy + 1, hs->w, fm_txt.line_height - 2), pbg);
                draw_text(c, hs->style, hs->px, sx + POST_ID_PAD_X, sy + 1, hs->text, pfg);
                break;
            }
            case HDR_NOW: {
                draw_text(c, hs->style, hs->px, sx, sy, hs->text, th->muted_text);
                Rect now_r = rect_make(sx, sy, hs->w, fm_txt.line_height);
                if (!ctx->is_preview && ctx->allow_input && p->time > 0 &&
                    rect_contains(now_r, inp->mouse_x, inp->mouse_y)) {
                    if (ctx->out_hit_tooltip) *ctx->out_hit_tooltip = 1;
                    app->hover_tooltip.active = 1;
                    app->hover_tooltip.anchor_x = inp->mouse_x;
                    app->hover_tooltip.anchor_y = sy;
                    app->hover_tooltip.place_below = 0;
                    Str delta = format_time_delta(&app->frame, os_unix_time_sec(), p->time);
                    cstr_copy(app->hover_tooltip.text, (isize)sizeof(app->hover_tooltip.text), delta);
                }
                break;
            }
            case HDR_NO: {
                Rect nor = rect_make(sx, sy, hs->w, fm_txt.line_height);
                b32 no_hot = !ctx->is_preview && ctx->allow_input && rect_contains(nor, inp->mouse_x, inp->mouse_y);
                if (no_hot) {
                    if (ctx->out_cursor) *ctx->out_cursor = OS_CURSOR_HAND;
                    if (!chan_post_link_ctx_if_rclick(app, tab, inp, p->no, 0, ctx->out_opened_ctx, ctx->out_needs_redraw) &&
                        ctx->is_inline && inp->btn_pressed[OS_MBTN_LEFT]) {
                        ctx->jump_to_post = p->no;
                    }
                }
                draw_text_deco(c, hs->style, hs->px, sx, sy, hs->text,
                               (no_hot && ctx->is_inline) ? th->quotelink : th->text,
                               no_hot ? DECO_UNDERLINE : DECO_NONE);
                break;
            }
        }
    }

    for (isize i = 0; i < p->backlink_count; ++i) {
        Rect br = rect_make(lx + bl_pos[i].x, hy + bl_pos[i].y, bl_pos[i].w, fm_bl.line_height + 2);
        b32 hot = !ctx->is_preview && ctx->allow_input && rect_contains(br, inp->mouse_x, inp->mouse_y);
        b32 inl = !ctx->is_preview && tab_is_inlined(tab, ctx->instance_id, bl_pos[i].no);
        b32 is_origin = ctx->is_preview && (ctx->origin_no > 0) && (bl_pos[i].no == ctx->origin_no);

        if (hot) {
            if (ctx->out_cursor) *ctx->out_cursor = OS_CURSOR_HAND;
            chan_hover_quote_set(app, STR_EMPTY, 0, bl_pos[i].no, p->no, inp, ctx->now_sec, ctx->out_hit_quote);
            if (chan_post_link_ctx_if_rclick(app, tab, inp, bl_pos[i].no, 1, ctx->out_opened_ctx, ctx->out_needs_redraw)) {
            } else if (inp->btn_pressed[OS_MBTN_MIDDLE]) {
                ctx->open_new_tab_post = bl_pos[i].no;
            } else if (inp->btn_pressed[OS_MBTN_LEFT]) {
                if (inp->mods & (OS_MOD_SHIFT | OS_MOD_CTRL)) {
                    ctx->jump_to_post = bl_pos[i].no;
                } else {
                    b32 is_anc = (bl_pos[i].no == p->no);
                    for (i32 ai = 0; ai < ctx->ancestor_count; ++ai) {
                        if (ctx->ancestors[ai] == bl_pos[i].no) is_anc = 1;
                    }
                    if (is_anc) ctx->jump_to_post = bl_pos[i].no;
                    else tab_toggle_inline(app, tab, ctx->instance_id, bl_pos[i].no, ctx->inline_depth);
                }
                app->hover_quote.active = 0;
            }
        }

        TextDeco deco = (hot || inl || is_origin) ? DECO_UNDERLINE : DECO_NONE;
        OS_FontStyle bst = inl ? OS_FONT_BOLD : OS_FONT_REGULAR;
        draw_text_deco(c, bst, bl_px, br.x, br.y + 1, bl_pos[i].label, th->quotelink, deco);
    }

    if (ctx->is_inline) {
        i32 xw = ui_sc(z, kPostCloseXw, POST_CLOSE_XW_MIN);
        Rect xr = rect_make(origin_x + card_w - close_pad_w, hy, xw, fm_txt.line_height);
        b32 xhot = ctx->allow_input && rect_contains(xr, inp->mouse_x, inp->mouse_y);
        if (xhot) {
            if (ctx->out_cursor) *ctx->out_cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_LEFT]) ctx->close_this_inline = 1;
        }
        draw_text(c, OS_FONT_BOLD, text_px, xr.x + ui_sc(z, kPostCloseXOff, 2), xr.y,
                  STR("x"), xhot ? th->quotelink : th->muted_text);
    }

    *cur_y += hdr_h;
}

/* ---- Recursively Inlined Replies (shared measure & draw pass) ---- */

static i32 process_inlined_replies(PostRenderCtx *ctx, const Post *p, i32 x0, i32 y0,
                                   i32 max_w, i32 indent, b32 do_draw, i32 *out_max_w) {
    BrowserTab *tab = ctx->tab;
    if (ctx->is_preview || !tab || !tab->has_thread || tab->inline_count <= 0) return 0;
    i32 total_h = 0;
    i32 max_line_w = 0;
    for (i32 ii = 0; ii < MAX_INLINED_REPLIES; ++ii) {
        if (!tab->inlines[ii].used || tab->inlines[ii].parent_id != ctx->instance_id) continue;
        const Post *cp = thread_find_post(&tab->thread, tab->inlines[ii].target_no);
        if (!cp) continue;
        PostRenderCtx sub = *ctx;
        sub.is_inline = 1;
        sub.origin_no = p->no;
        sub.instance_id = tab->inlines[ii].child_id;
        sub.inline_depth = tab->inlines[ii].depth;
        sub.close_this_inline = 0;
        if (sub.ancestor_count < MAX_INLINE_ANCESTORS) sub.ancestors[sub.ancestor_count++] = p->no;
        PostGeom cg = render_or_measure_post(&sub, cp, x0, y0 + total_h, max_w, do_draw);
        total_h += cg.h + POST_INLINE_GAP;
        if (indent + cg.w > max_line_w) max_line_w = indent + cg.w;
        if (do_draw) {
            if (sub.jump_to_post)      ctx->jump_to_post = sub.jump_to_post;
            if (sub.open_new_tab_post) ctx->open_new_tab_post = sub.open_new_tab_post;
            if (sub.has_crosslink) {
                ctx->has_crosslink = 1;
                cstr_fmt(ctx->cross_board, (isize)sizeof(ctx->cross_board), "%s", sub.cross_board);
                ctx->cross_thread = sub.cross_thread;
                ctx->cross_post = sub.cross_post;
                ctx->cross_new_tab = sub.cross_new_tab;
            }
            if (sub.close_this_inline) {
                tab_toggle_inline(ctx->app, tab, ctx->instance_id, tab->inlines[ii].target_no, ctx->inline_depth);
                break;
            }
        }
    }
    if (out_max_w) *out_max_w = max_line_w;
    return total_h;
}

/* ---- Measure or Draw Single Post (OP, Reply, Inline Reply, Hovercard) ---- */

PostGeom render_or_measure_post(PostRenderCtx *ctx, const Post *p, i32 origin_x, i32 origin_y,
                                i32 max_card_w, b32 draw) {
    if (ctx->inline_depth > COMMENT_INLINE_MAX_DEPTH) return (PostGeom){0};
    AppState *app = ctx->app;
    BrowserTab *tab = ctx->tab;
    const ThemePalette *th = app_theme(app);
    f32 z = app->zoom;

    i32 text_px = i32_clamp(POST_TEXT_PX_MIN, (i32)(kPostTextPx * z + 0.5f), POST_TEXT_PX_MAX);
    i32 file_px = i32_clamp(POST_FILE_PX_MIN, (i32)(kPostFilePx * z + 0.5f), POST_FILE_PX_MAX);
    i32 bl_px   = i32_clamp(POST_BL_PX_MIN, (i32)(kPostBlPx * z + 0.5f), POST_BL_PX_MAX);

    i32 pad_top   = i32_max(POST_PAD_V_MIN, (i32)(kPostPadV * z + 0.5f));
    i32 pad_bot   = i32_max(POST_PAD_V_MIN, (i32)(kPostPadV * z + 0.5f));
    i32 pad_h     = i32_max(POST_PAD_H_MIN, (i32)(kPostPadH * z + 0.5f));
    i32 bq_l      = ctx->is_preview ? i32_max(POST_BQ_L_PREV_MIN, (i32)(kPostBqLPrev * z)) : i32_max(POST_BQ_L_MIN, (i32)(kPostBqL * z));
    i32 bq_r      = ctx->is_preview ? i32_max(POST_BQ_R_PREV_MIN, (i32)(kPostBqRPrev * z)) : i32_max(POST_BQ_R_MIN, (i32)(kPostBqR * z));
    i32 bq_top    = i32_max(POST_BQ_TOP_MIN, (i32)(kPostBqTop * z));
    i32 bq_bot    = i32_max(POST_BQ_BOT_MIN, (i32)(kPostBqBot * z));
    i32 media_l   = i32_max(POST_MEDIA_L_MIN, (i32)(kPostMediaL * z));
    i32 media_gap = i32_max(POST_MEDIA_GAP_MIN, (i32)(kPostMediaGap * z));

    OS_FontMetrics fm_txt  = os_font_metrics(OS_FONT_REGULAR, text_px);
    OS_FontMetrics fm_file = os_font_metrics(OS_FONT_REGULAR, file_px);
    OS_FontMetrics fm_bl   = os_font_metrics(OS_FONT_REGULAR, bl_px);
    i32 hdr_line_h = i32_max(fm_txt.line_height, fm_bl.line_height) + 2;

    i32 inner_max_w = i32_max(POST_INNER_MIN_W, max_card_w - pad_h * 2);
    i32 close_pad_w = ui_sc(z, kPostClosePadW, POST_CLOSE_PAD_MIN);
    i32 hdr_line0_max = i32_max(POST_HDR_LINE0_MIN, inner_max_w - (ctx->is_inline ? close_pad_w : 0));

    /* 1. Measure & wrap Header items */
    HdrSeg hsegs[POST_HDR_MAX_SEGS];
    i32 hseg_n = 0;
    i32 hcap = (i32)countof(hsegs);

    Str no_str = str_fmt(&app->frame, "No.%lld", p->no);
    if (p->sub.len > 0)       push_hseg(hsegs, &hseg_n, hcap, HDR_SUB, OS_FONT_BOLD, text_px, p->sub, 0);
    push_hseg(hsegs, &hseg_n, hcap, HDR_NAME, OS_FONT_BOLD, text_px, p->name, 0);
    if (p->trip.len > 0)      push_hseg(hsegs, &hseg_n, hcap, HDR_TRIP, OS_FONT_REGULAR, text_px, p->trip, 0);
    if (p->capcode.len > 0)   push_hseg(hsegs, &hseg_n, hcap, HDR_CAP, OS_FONT_BOLD, text_px,
                                        str_fmt(&app->frame, "## %.*s", (i32)p->capcode.len, p->capcode.cdata), 0);
    if (p->poster_id.len > 0) push_hseg(hsegs, &hseg_n, hcap, HDR_ID, OS_FONT_REGULAR, i32_max(POST_TEXT_PX_MIN, text_px - 2), p->poster_id, POST_HDR_ID_EXTRA_W);
    if (p->country.len > 0)   push_hseg(hsegs, &hseg_n, hcap, HDR_COUNTRY, OS_FONT_REGULAR, text_px,
                                        str_fmt(&app->frame, "[%.*s]", (i32)p->country.len, p->country.cdata), 0);
    if (p->now.len > 0)       push_hseg(hsegs, &hseg_n, hcap, HDR_NOW, OS_FONT_REGULAR, text_px, p->now, 0);
    push_hseg(hsegs, &hseg_n, hcap, HDR_NO, OS_FONT_REGULAR, text_px, no_str, 0);
    if (post_is_op(p)) {
        push_hseg(hsegs, &hseg_n, hcap, HDR_OP, OS_FONT_BOLD, i32_max(POST_TEXT_PX_MIN, text_px - 1), STR("(OP)"), 0);
        if (p->sticky)   push_hseg(hsegs, &hseg_n, hcap, HDR_STICKY, OS_FONT_REGULAR, text_px, STR("[Sticky]"), 0);
        if (p->closed)   push_hseg(hsegs, &hseg_n, hcap, HDR_CLOSED, OS_FONT_BOLD, text_px, STR("[Closed]"), 0);
        if (p->archived) push_hseg(hsegs, &hseg_n, hcap, HDR_ARCHIVED, OS_FONT_REGULAR, text_px, STR("[Archived]"), 0);
    }

    i32 hx_lay = 0, hy_lay = 0, hdr_w = 0;
    i32 hdr_h = hdr_line_h;
    for (i32 i = 0; i < hseg_n; ++i) {
        i32 line_lim = (hy_lay == 0) ? hdr_line0_max : inner_max_w;
        if (hx_lay > 0 && hx_lay + hsegs[i].w > line_lim) {
            hx_lay = 0;
            hy_lay += hdr_line_h;
        }
        hsegs[i].x = hx_lay;
        hsegs[i].y = hy_lay;
        hx_lay += hsegs[i].w + ui_sc(z, kPostHdrSegGap, POST_HDR_SEG_GAP_MIN);
        i32 eff_w = hx_lay + ((hy_lay == 0 && ctx->is_inline) ? close_pad_w : 0);
        if (eff_w > hdr_w) hdr_w = eff_w;
        if (hy_lay + hdr_line_h > hdr_h) hdr_h = hy_lay + hdr_line_h;
    }

    BlPos *bl_pos = (p->backlink_count > 0) ? arena_push(&app->frame, BlPos, p->backlink_count) : 0;
    i32 bx = hx_lay + ui_sc(z, kPostBlLeadGap, 2);
    i32 by = hy_lay;
    for (isize i = 0; i < p->backlink_count; ++i) {
        Str bls = str_fmt(&app->frame, ">>%lld", p->backlinks[i]);
        b32 bl_inl = (!ctx->is_preview && tab_is_inlined(tab, ctx->instance_id, p->backlinks[i]));
        i32 bw = os_text_width(bl_inl ? OS_FONT_BOLD : OS_FONT_REGULAR, bl_px, bls);
        i32 line_lim = (by == 0) ? hdr_line0_max : inner_max_w;
        if (bx > 0 && bx + bw > line_lim) {
            bx = 0;
            by += hdr_line_h;
        }
        BlPos bp = { bx, by, bw, p->backlinks[i], bls };
        bl_pos[i] = bp;
        bx += bw + ui_sc(z, kPostHdrSegGap, POST_HDR_SEG_GAP_MIN);
        i32 eff_w = bx + ((by == 0 && ctx->is_inline) ? close_pad_w : 0);
        if (eff_w > hdr_w) hdr_w = eff_w;
        if (by + hdr_line_h > hdr_h) hdr_h = by + hdr_line_h;
    }

    /* 2. File info row */
    b32 has_file = post_has_media(p);
    i32 file_h = has_file ? (fm_file.line_height + POST_FILE_SAVE_GAP) : 0;
    i32 file_w = 0;
    Str short_fname = p->display_fname;
    if (short_fname.len > POST_FNAME_MAX_LEN) {
        short_fname = str_fmt(&app->frame, "%.*s...%.*s", POST_FNAME_KEEP_DEF, short_fname.cdata, (i32)p->ext.len, p->ext.cdata);
    }
    if (has_file) {
        i32 meta_fixed_w = os_text_width(OS_FONT_REGULAR, file_px, STR("File: ")) + POST_FILE_GAP +
                           os_text_width(OS_FONT_REGULAR, file_px, p->file_meta_str) +
                           (ctx->is_preview ? 0 : os_text_width(OS_FONT_REGULAR, file_px, STR(" [Save]")) + POST_FILE_SAVE_GAP);
        i32 fn_w = os_text_width(OS_FONT_REGULAR, file_px, short_fname);
        if (meta_fixed_w + fn_w > inner_max_w && p->display_fname.len > POST_FNAME_WRAP_MIN) {
            i32 max_fn_w = i32_max(POST_FNAME_MIN_W, inner_max_w - meta_fixed_w);
            for (isize keep = isize_min(POST_FNAME_KEEP_START, p->display_fname.len - 1); keep >= POST_FNAME_KEEP_END; keep -= 2) {
                Str cand = str_fmt(&app->frame, "%.*s...%.*s", (i32)keep, p->display_fname.cdata,
                                   (i32)p->ext.len, p->ext.cdata);
                i32 cw = os_text_width(OS_FONT_REGULAR, file_px, cand);
                short_fname = cand;
                fn_w = cw;
                if (cw <= max_fn_w) break;
            }
        }
        file_w = meta_fixed_w + fn_w;
    }

    /* 3. Media box */
    ExpandedMedia *em = (!ctx->is_preview && tab) ? tab_find_expanded(tab, ctx->instance_id) : 0;
    b32 expanded = (em != 0);
    i32 media_w = 0, media_h = 0, thumb_max = POST_THUMB_DEF, ctrl_h = 0;
    if (has_file) {
        if (expanded) {
            i32 max_mw = i32_max(POST_EXP_MIN_W, i32_min(inner_max_w - media_l - POST_BODY_MEDIA_PAD_R, ui_sc(z, kPostExpMaxW, POST_EXP_MAX_W_MIN)));
            i32 max_mh = em->is_video ? ui_sc(z, kPostExpVidH, POST_EXP_VID_H_MIN) : ui_sc(z, kPostExpImgH, POST_EXP_IMG_H_MIN);
            compute_expanded_media_box(p, max_mw, max_mh, &media_w, &media_h);
            ctrl_h = em->is_video ? ui_sc(z, kPostCtrlH, POST_CTRL_H_MIN) : 0;
        } else {
            thumb_max = compute_thumb_box(p, z, ctx->is_preview, ctx->is_inline, &media_w, &media_h);
        }
    }

    /* 4. Comment layout */
    i32 side_com_w = inner_max_w - (media_l + media_w + media_gap) - bq_r;
    b32 stacked_thumb_com = (has_file && !expanded && side_com_w < POST_SIDE_COM_MIN_W);
    i32 com_rel_x = (has_file && !expanded && !stacked_thumb_com) ? (media_l + media_w + media_gap) : bq_l;
    i32 com_max_w = (has_file && !expanded && !stacked_thumb_com)
                        ? side_com_w
                        : i32_max(COMMENT_MIN_WRAP_W, inner_max_w - bq_l - bq_r);
    CommentLayout cl = layout_comment_tokens(&app->frame, app, p, com_max_w, text_px,
                                             tab, ctx->instance_id, ctx->is_preview);

    i32 body_w = 0, body_h = 0;
    if (has_file && !expanded && !stacked_thumb_com) {
        body_w = i32_max(media_l + media_w + POST_BODY_MEDIA_PAD_R,
                         (cl.run_count > 0 ? com_rel_x + cl.natural_w + bq_r : media_l + media_w + POST_BODY_MEDIA_PAD_R));
        body_h = i32_max(media_h + POST_BODY_MEDIA_PAD_V, (cl.run_count > 0 ? bq_top + cl.total_h + bq_bot : 0));
    } else if (has_file && (expanded || stacked_thumb_com)) {
        i32 com_w = cl.run_count > 0 ? (bq_l + cl.natural_w + bq_r) : 0;
        body_w = i32_max(media_l + media_w + POST_BODY_MEDIA_PAD_R, com_w);
        body_h = POST_BODY_STACK_PAD + media_h + ctrl_h + POST_BODY_STACK_PAD + (cl.run_count > 0 ? bq_top + cl.total_h + bq_bot : 0);
    } else if (cl.run_count > 0) {
        body_w = bq_l + cl.natural_w + bq_r;
        body_h = bq_top + cl.total_h + bq_bot;
    } else if (p->filedeleted) {
        body_w = bq_l + POST_DELETED_COM_W;
        body_h = bq_top + fm_txt.line_height + bq_bot;
    }

    /* 4b. Embedded external links */
    i32 embed_max_w = 0;
    i32 embed_indent = bq_l;
    i32 embed_avail_w = i32_max(POST_EMBED_AVAIL_MIN_W, inner_max_w - embed_indent - POST_EMBED_PAD_R);
    i32 embed_y0 = origin_y + pad_top + hdr_h + file_h + body_h;
    i32 embed_total_h = render_or_measure_embeds(ctx, 0, embed_y0, embed_avail_w, 0, &embed_max_w);
    if (embed_max_w > 0) embed_max_w += embed_indent;

    /* 5. Recursively inlined replies */
    i32 inline_max_w = 0;
    i32 inline_indent = i32_max(POST_INLINE_INDENT_MIN, (i32)(kPostInlineIndent * z));
    i32 child_max_w = i32_max(POST_INLINE_CHILD_MIN_W, max_card_w - pad_h * 2 - inline_indent - POST_INLINE_GAP);
    i32 inline_y0 = embed_y0 + embed_total_h;
    i32 inline_total_h = process_inlined_replies(ctx, p, 0, inline_y0, child_max_w, inline_indent, 0, &inline_max_w);

    if (!draw && has_file && expanded && ctx->out_media_found &&
        ctx->find_media_inst != 0 && ctx->find_media_inst == ctx->instance_id && ctx->find_embed_tok < 0) {
        *ctx->out_media_found = 1;
        *ctx->out_media_rel_y = origin_y + pad_top + hdr_h + file_h + POST_THUMB_PAD_Y;
        *ctx->out_media_h = media_h + ctrl_h;
    }

    i32 content_w = i32_max(i32_max(hdr_w, file_w), i32_max(i32_max(body_w, embed_max_w), inline_max_w));
    i32 card_w = (post_is_op(p) && !ctx->is_preview && !ctx->is_inline)
                     ? max_card_w
                     : i32_clamp(i32_min(POST_CARD_MIN_W, max_card_w), content_w + pad_h * 2, max_card_w);
    i32 card_h = pad_top + hdr_h + file_h + body_h + embed_total_h + inline_total_h + pad_bot;

    PostGeom geom = { card_w, card_h };
    if (!draw) return geom;

    /* ---- DRAW PHASE ---- */
    SwCanvas *c = ctx->canvas;
    const OS_Input *inp = ctx->inp;
    UiStyle uist = theme_to_ui_style(th);
    ChanUi ui = {
        .app = app, .th = th, .now_sec = ctx->now_sec,
        .f = { .c = c, .inp = inp, .style = &uist, .scale = z,
               .allow_input = ctx->allow_input, .cursor = ctx->out_cursor,
               .needs_redraw = ctx->out_needs_redraw },
    };

    Rect card_rect = rect_make(origin_x, origin_y, card_w, card_h);
    b32 is_hl = (!ctx->is_preview && !ctx->is_inline && tab && tab->highlighted_post_no == p->no);

    if (ctx->is_preview) {
        draw_rect_fill(c, card_rect, th->reply_bg);
        draw_rect_outline(c, card_rect, th->preview_border, 1);
    } else if (ctx->is_inline) {
        draw_rect_fill(c, card_rect, th->inline_bg);
        draw_rect_outline(c, card_rect, th->inline_border, 1);
    } else if (post_is_op(p)) {
        if (is_hl) draw_rect_fill(c, card_rect, th->reply_hl_bg);
        draw_rect_fill(c, rect_make(origin_x, origin_y + card_h - 1, card_w, 1), th->bar_border);
    } else {
        draw_rect_fill(c, card_rect, is_hl ? th->reply_hl_bg : th->reply_bg);
        draw_rect_outline(c, card_rect, is_hl ? th->reply_hl_border : th->reply_border, 1);
    }

    i32 cur_y = origin_y + pad_top;
    i32 lx = origin_x + pad_h;
    canvas_push_clip(c, rect_make(origin_x + 1, origin_y + 1, i32_max(0, card_w - 2), i32_max(0, card_h - 2)));

    if (post_is_op(p) && !ctx->is_inline) {
        draw_post_file_row(ctx, &ui, p, has_file, lx, &cur_y, file_h, file_px, fm_file, short_fname);
        draw_post_header_row(ctx, th, p, hsegs, hseg_n, bl_pos, origin_x, card_w, lx, &cur_y, hdr_h,
                             text_px, bl_px, fm_txt, fm_bl, close_pad_w);
    } else {
        draw_post_header_row(ctx, th, p, hsegs, hseg_n, bl_pos, origin_x, card_w, lx, &cur_y, hdr_h,
                             text_px, bl_px, fm_txt, fm_bl, close_pad_w);
        draw_post_file_row(ctx, &ui, p, has_file, lx, &cur_y, file_h, file_px, fm_file, short_fname);
    }

    /* ---- Media Slot ---- */
    i32 body_y0 = cur_y;
    if (has_file) {
        i32 mx = lx + media_l;
        i32 my = body_y0 + POST_THUMB_PAD_Y;

        if (!expanded) {
            Rect tr = rect_make(mx, my, media_w, media_h);
            char turl[POST_URL_SHORT_CAP];
            cstr_copy(turl, (isize)sizeof(turl), p->thumb_url);
            ChanImageView iv = chan_image_request(p->thumb_hash, turl, thumb_max, thumb_max, 1,
                                                  ctx->now_sec, ctx->out_needs_redraw);
            if (iv.ready && iv.pixels) {
                draw_image_scaled(c, iv.pixels, iv.w, iv.h, tr);
            } else {
                draw_rect_fill(c, tr, th->input_bg);
            }
            draw_rect_outline(c, tr, rgba(0, 0, 0, POST_THUMB_OUTLINE_A), 1);

            const char *badge = 0;
            if (app->show_video_type && post_is_video(p)) {
                badge = str_eq_nocase(p->ext, STR(".mp4")) ? "MP4" : "WEBM";
            } else if (app->show_video_type && post_is_gif(p)) {
                badge = "GIF";
            } else if (p->spoiler) {
                badge = "SPOILER";
            }
            if (badge) {
                i32 bpx = ui_font_px(z, app->tw.font_badge);
                OS_FontMetrics fm_b = os_font_metrics(OS_FONT_BOLD, bpx);
                i32 bpad_x = ui_sc(z, kPostBadgePadX, 2);
                i32 boff = ui_sc(z, kPostBadgeOff, 2);
                i32 bw = os_text_width(OS_FONT_BOLD, bpx, str_from_cstr(badge)) + bpad_x * 2;
                i32 bh_b = fm_b.line_height + ui_sc(z, kPostBadgePadH, 2);
                Rect br = rect_make(mx + boff, my + boff, bw, bh_b);
                draw_rect_fill(c, br, rgba(0, 0, 0, POST_BADGE_BG_A));
                draw_text(c, OS_FONT_BOLD, bpx, br.x + bpad_x, br.y + (bh_b - fm_b.line_height) / 2,
                          str_from_cstr(badge), rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, RGBA_MAX));
            }

            if (!ctx->is_preview && ctx->allow_input && rect_contains(tr, inp->mouse_x, inp->mouse_y)) {
                if (ctx->out_cursor) *ctx->out_cursor = OS_CURSOR_HAND;
                if (ctx->out_hit_media) *ctx->out_hit_media = 1;
                hover_media_trigger(app, p, inp);

                if (chan_ctx_menu_if_rclick(app, inp, p->media_url, p->media_url, p->media_url,
                                            p->display_fname, !post_is_video(p), post_is_gif(p),
                                            ctx->out_opened_ctx, ctx->out_needs_redraw)) {
                } else if (inp->btn_pressed[OS_MBTN_LEFT]) {
                    tab_expand_instance_media(app, tab, ctx->instance_id, p);
                    tab->pending_scroll_media_inst = ctx->instance_id;
                    tab->pending_scroll_embed_tok = IDX_NONE;
                    hover_media_stop(app);
                } else if (inp->btn_pressed[OS_MBTN_MIDDLE] && p->media_url.len > 0) {
                    hover_media_stop(app);
                    char u[EMBED_URL_CAP];
                    cstr_copy(u, (isize)sizeof(u), p->media_url);
                    os_open_url(u);
                }
            }
        } else {
            Rect mr = rect_make(mx, my, media_w, media_h);
            if (em->is_video) {
                if (chan_inline_video(&ui, mr, ctrl_h, &em->vp, p->media_url, p->display_fname,
                                      "Loading video…", "Failed to load video",
                                      ctx->out_scroll_consumed, ctx->out_opened_ctx, 0, 0)) {
                    tab_collapse_instance_media(tab, ctx->instance_id);
                }
            } else {
                char murl[EMBED_URL_CAP];
                cstr_copy(murl, (isize)sizeof(murl), p->media_url);
                ChanImageView iv = chan_image_request(p->media_hash, murl, media_w, media_h, 0,
                                                      ctx->now_sec, ctx->out_needs_redraw);
                if (iv.ready && iv.pixels) {
                    draw_image_scaled(c, iv.pixels, iv.w, iv.h, mr);
                } else {
                    draw_rect_fill(c, mr, th->input_bg);
                    draw_text(c, OS_FONT_REGULAR, ui_font_px(z, app->tw.font_ui_md),
                              mr.x + ui_sc(z, kPostExpMsgPad, POST_EXP_MSG_PAD_MIN), mr.y + ui_sc(z, kPostExpMsgPad, POST_EXP_MSG_PAD_MIN),
                              iv.failed ? STR("Failed to decode image") : STR("Loading image…"), th->muted_text);
                }
                if (ctx->allow_input && rect_contains(mr, inp->mouse_x, inp->mouse_y)) {
                    if (ctx->out_cursor) *ctx->out_cursor = OS_CURSOR_HAND;
                    if (chan_ctx_menu_if_rclick(app, inp, p->media_url, p->media_url, p->media_url,
                                                p->display_fname, 1, post_is_gif(p),
                                                ctx->out_opened_ctx, ctx->out_needs_redraw)) {
                    } else if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_MIDDLE]) {
                        tab_collapse_instance_media(tab, ctx->instance_id);
                    }
                }
            }
        }
    }

    /* ---- Wrapped Comment Runs ---- */
    i32 com_x0 = lx + com_rel_x;
    i32 com_y0 = (has_file && (expanded || stacked_thumb_com))
                     ? (body_y0 + POST_BODY_STACK_PAD + media_h + ctrl_h + POST_BODY_STACK_PAD + bq_top)
                     : (body_y0 + bq_top);

    if (cl.run_count > 0) {
        i32 hovered_spoiler = 0;
        if (!ctx->is_preview && ctx->allow_input) {
            for (isize ri = 0; ri < cl.run_count; ++ri) {
                const CommentRun *r = &cl.runs[ri];
                if (r->spoiler_id > 0 &&
                    rect_contains(rect_make(com_x0 + r->x, com_y0 + r->y, r->w, r->h), inp->mouse_x, inp->mouse_y)) {
                    hovered_spoiler = r->spoiler_id;
                    break;
                }
            }
        }

        Rect com_bounds = rect_make(com_x0 - POST_COM_BOUNDS_PAD_X, com_y0 - 2,
                                    i32_max(POST_COM_BOUNDS_MIN_W, card_w - com_rel_x - pad_h), cl.total_h + POST_COM_BOUNDS_PAD_H);
        b32 over_com = !ctx->is_preview && ctx->allow_input && rect_contains(com_bounds, inp->mouse_x, inp->mouse_y);
        b32 link_clicked_this_frame = 0;

        for (isize ri = 0; ri < cl.run_count; ++ri) {
            const CommentRun *r = &cl.runs[ri];
            const CommentToken *tok = &p->tokens[r->tok_idx];
            Rect rr = rect_make(com_x0 + r->x, com_y0 + r->y, r->w, r->h);

            b32 is_link = (r->kind == TOK_QUOTELINK || r->kind == TOK_CROSSLINK || r->kind == TOK_URL || r->is_embed_btn);
            b32 hot = !ctx->is_preview && ctx->allow_input && rect_contains(rr, inp->mouse_x, inp->mouse_y);

            if (r->is_embed_btn) {
                i32 epx = i32_max(POST_TEXT_PX_MIN, text_px - 1);
                if (hot) {
                    if (ctx->out_cursor) *ctx->out_cursor = OS_CURSOR_HAND;
                    if (inp->btn_pressed[OS_MBTN_LEFT] && tok->url.len > 0) {
                        tab_toggle_embed(app, tab, ctx->tab_idx, ctx->instance_id, (i32)r->tok_idx, tok->url);
                        if (ctx->out_needs_redraw) *ctx->out_needs_redraw = 1;
                        link_clicked_this_frame = 1;
                    }
                }
                Color ecol = hot ? th->quotelink : th->link;
                draw_text_deco(c, OS_FONT_REGULAR, epx, rr.x, rr.y + 1, r->text, ecol,
                               hot ? DECO_UNDERLINE : DECO_NONE);
                continue;
            }

            if (hot && is_link) {
                if (ctx->out_cursor) *ctx->out_cursor = OS_CURSOR_HAND;
                if (r->kind == TOK_QUOTELINK && tok->target_no > 0) {
                    chan_hover_quote_set(app, STR_EMPTY, 0, tok->target_no, p->no, inp, ctx->now_sec, ctx->out_hit_quote);
                    if (chan_post_link_ctx_if_rclick(app, tab, inp, tok->target_no, 1, ctx->out_opened_ctx, ctx->out_needs_redraw)) {
                        link_clicked_this_frame = 1;
                    } else if (inp->btn_pressed[OS_MBTN_MIDDLE]) {
                        ctx->open_new_tab_post = tok->target_no;
                        link_clicked_this_frame = 1;
                    } else if (inp->btn_pressed[OS_MBTN_LEFT]) {
                        if (inp->mods & (OS_MOD_SHIFT | OS_MOD_CTRL)) {
                            ctx->jump_to_post = tok->target_no;
                        } else {
                            b32 is_anc = (tok->target_no == p->no);
                            for (i32 ai = 0; ai < ctx->ancestor_count; ++ai) {
                                if (ctx->ancestors[ai] == tok->target_no) is_anc = 1;
                            }
                            if (is_anc) ctx->jump_to_post = tok->target_no;
                            else tab_toggle_inline(app, tab, ctx->instance_id, tok->target_no, ctx->inline_depth);
                        }
                        app->hover_quote.active = 0;
                        link_clicked_this_frame = 1;
                    }
                } else if (r->kind == TOK_CROSSLINK && tok->target_board.len > 0) {
                    if (tok->target_thread > 0) {
                        chan_hover_quote_set(app, tok->target_board, tok->target_thread, tok->target_no,
                                             p->no, inp, ctx->now_sec, ctx->out_hit_quote);
                    }
                    if (chan_tok_link_ctx_if_rclick(app, inp, tok, ctx->out_opened_ctx, ctx->out_needs_redraw)) {
                        link_clicked_this_frame = 1;
                    } else if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_MIDDLE]) {
                        ctx->has_crosslink = 1;
                        cstr_copy(ctx->cross_board, (isize)sizeof(ctx->cross_board), tok->target_board);
                        ctx->cross_thread = tok->target_thread;
                        ctx->cross_post = tok->target_no;
                        ctx->cross_new_tab = inp->btn_pressed[OS_MBTN_MIDDLE];
                        app->hover_quote.active = 0;
                        link_clicked_this_frame = 1;
                    }
                } else if (r->kind == TOK_URL && tok->url.len > 0) {
                    if (chan_tok_link_ctx_if_rclick(app, inp, tok, ctx->out_opened_ctx, ctx->out_needs_redraw)) {
                        link_clicked_this_frame = 1;
                    } else if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_MIDDLE]) {
                        Str cb = STR_EMPTY;
                        i64 cth = 0, cpo = 0;
                        if (parse_4chan_ref(tok->url, 0, &cb, &cth, &cpo) && cb.len > 0) {
                            ctx->has_crosslink = 1;
                            cstr_copy(ctx->cross_board, (isize)sizeof(ctx->cross_board), cb);
                            ctx->cross_thread = cth;
                            ctx->cross_post = cpo;
                            ctx->cross_new_tab = inp->btn_pressed[OS_MBTN_MIDDLE];
                        } else {
                            char u[EMBED_URL_CAP];
                            cstr_copy(u, (isize)sizeof(u), tok->url);
                            os_open_url(u);
                        }
                        link_clicked_this_frame = 1;
                    }
                }
            } else if (hot && r->spoiler_id > 0 && inp->btn_pressed[OS_MBTN_LEFT]) {
                tab_toggle_spoiler(tab, p->no, r->spoiler_id);
                link_clicked_this_frame = 1;
            }

            if (!ctx->is_preview && app->selection.state != SEL_IDLE && app->selection.instance_id == ctx->instance_id) {
                i32 s0 = i32_min(app->selection.start_idx, app->selection.end_idx);
                i32 s1 = i32_max(app->selection.start_idx, app->selection.end_idx);
                if (s1 > s0 && r->char_end > s0 && r->char_start < s1) {
                    i32 o0 = i32_max(s0, r->char_start) - r->char_start;
                    i32 o1 = i32_min(s1, r->char_end) - r->char_start;
                    OS_FontStyle st;
                    i32 px = comment_token_font(r->kind, text_px, &st);
                    i32 sx0 = rr.x + os_text_width(st, px, str_slice(r->text, 0, o0));
                    i32 sx1 = rr.x + os_text_width(st, px, str_slice(r->text, 0, o1));
                    draw_rect_fill(c, rect_make(sx0, rr.y, i32_max(2, sx1 - sx0), rr.h), th->selection_bg);
                }
            }

            if (r->kind == TOK_CODE) {
                draw_rect_fill(c, rect_make(rr.x - 2, rr.y, rr.w + POST_COM_BOUNDS_PAD_X, rr.h), th->code_bg);
            }
            b32 spoiler_revealed = 1;
            if (r->spoiler_id > 0) {
                spoiler_revealed = (!ctx->is_preview) &&
                                   (hovered_spoiler == r->spoiler_id || tab_is_spoiler_pinned(tab, p->no, r->spoiler_id));
                draw_rect_fill(c, rr, th->spoiler_bg);
            }

            OS_FontStyle st = comment_token_font_style(tok, tab, ctx->instance_id, ctx->is_preview);
            i32 px = (r->kind == TOK_CODE) ? i32_max(POST_TEXT_PX_MIN, text_px - 1) : text_px;
            Color col = th->text;
            TextDeco deco = DECO_NONE;

            if (r->kind == TOK_QUOTE) {
                col = th->greentext;
            } else if (r->kind == TOK_QUOTELINK) {
                col = th->quotelink;
                b32 is_orig = (ctx->origin_no > 0 && tok->target_no == ctx->origin_no);
                deco = is_orig ? DECO_DOUBLE_UNDERLINE : DECO_UNDERLINE;
            } else if (r->kind == TOK_CROSSLINK) {
                col = th->quotelink;
                deco = DECO_UNDERLINE;
            } else if (r->kind == TOK_DEADLINK) {
                col = th->deadlink;
                deco = DECO_STRIKETHROUGH;
            } else if (r->kind == TOK_URL) {
                col = th->link;
                deco = DECO_UNDERLINE;
            } else if (r->kind == TOK_CODE) {
                col = th->code_fg;
            }

            if (r->spoiler_id > 0) {
                col = spoiler_revealed ? th->spoiler_fg : th->spoiler_bg;
            }

            draw_text_deco(c, st, px, rr.x, rr.y, r->text, col, deco);
        }

        if (over_com && !link_clicked_this_frame && inp->btn_pressed[OS_MBTN_LEFT]) {
            i32 hit = comment_char_index_at_mouse(&cl, com_x0, com_y0, text_px, inp);
            chan_selection_press(app, p, ctx->instance_id, hit, inp->mouse_x, inp->mouse_y, inp->mods, ctx->now_sec);
            if (ctx->out_selection_touched) *ctx->out_selection_touched = 1;
            if (ctx->out_needs_redraw) *ctx->out_needs_redraw = 1;
        } else if (over_com && !link_clicked_this_frame && inp->btn_pressed[OS_MBTN_RIGHT] &&
                   app->selection.state == SEL_ACTIVE && app->selection.instance_id == ctx->instance_id &&
                   app->selection.start_idx != app->selection.end_idx) {
            app_open_selection_context_menu(app, inp->mouse_x, inp->mouse_y);
            if (ctx->out_opened_ctx) *ctx->out_opened_ctx = 1;
            if (ctx->out_needs_redraw) *ctx->out_needs_redraw = 1;
        }
        if (app->selection.state == SEL_DRAGGING && app->selection.instance_id == ctx->instance_id) {
            i32 hit = inp->btn_down[OS_MBTN_LEFT] ? comment_char_index_at_mouse(&cl, com_x0, com_y0, text_px, inp) : 0;
            chan_selection_drag(app, p, hit, inp->btn_down[OS_MBTN_LEFT]);
        }
    } else if (p->filedeleted) {
        draw_text(c, OS_FONT_REGULAR, text_px, com_x0, com_y0, STR("[File deleted]"), th->muted_text);
    }

    /* ---- Draw Embedded External Links ---- */
    i32 emb_y = body_y0 + body_h + 2;
    i32 drawn_emb_h = render_or_measure_embeds(ctx, lx + embed_indent, emb_y, embed_avail_w, 1, 0);

    /* ---- Draw Recursively Inlined Replies ---- */
    i32 inl_y = emb_y + drawn_emb_h;
    (void)process_inlined_replies(ctx, p, lx + inline_indent, inl_y, child_max_w, inline_indent, 1, 0);

    canvas_pop_clip(c);
    return geom;
}

/* ---- Quote Hovercard & 4chanX Hover Media Overlays ---- */

void draw_quote_hovercard(AppState *app, BrowserTab *tab, SwCanvas *c, const OS_Input *inp,
                          f64 now_sec, b32 *out_needs_redraw) {
    if (!app->hover_quote.active || !tab || !tab->has_thread) return;
    b32 is_cross = (app->hover_quote.target_thread > 0 && app->hover_quote.target_board[0] != 0);
    Str fallback_msg = STR_EMPTY;
    const Post *target = chan_resolve_hover_quote(app, tab, now_sec, &fallback_msg);
    const ThemePalette *th = app_theme(app);

    i32 margin = HOVER_MARGIN;
    i32 max_full_w = i32_clamp(HOVER_MIN_W, (i32)(kHoverQuoteMaxW * f32_min(app->zoom, kHoverQuoteZoomCap)),
                               i32_max(HOVER_MIN_W, c->w - margin * 2));

    PostRenderCtx pctx = {
        .app = app, .tab = tab, .canvas = c, .inp = inp, .now_sec = now_sec,
        .is_preview = 1, .origin_no = is_cross ? 0 : app->hover_quote.origin_no,
        .out_needs_redraw = out_needs_redraw,
    };

    i32 measure_max_w = max_full_w;
    i32 nf_px = ui_font_px(app->zoom, app->tw.font_ui_lg);
    PostGeom g = {0};
    if (target) {
        g = render_or_measure_post(&pctx, target, 0, 0, measure_max_w, 0);
    } else {
        OS_FontMetrics fm_nf = os_font_metrics(OS_FONT_REGULAR, nf_px);
        g.w = i32_min(max_full_w, os_text_width(OS_FONT_REGULAR, nf_px, fallback_msg) + ui_sc(app->zoom, kHoverNfPadW, HOVER_NF_PAD_W_MIN));
        g.h = fm_nf.line_height + ui_sc(app->zoom, kHoverNfPadH, HOVER_NF_PAD_H_MIN);
    }

    i32 ax = app->hover_quote.anchor_x;
    i32 ay = app->hover_quote.anchor_y;
    i32 space_above = ay - margin - HOVER_SPACE_ABOVE_OFF;
    i32 space_below = c->h - ay - margin - HOVER_SPACE_BELOW_OFF;

    i32 px = 0, py = 0;
    if (g.h <= space_above || g.h <= space_below) {
        if (g.h <= space_above && (space_above >= space_below || g.h > space_below)) {
            py = ay - g.h - HOVER_SPACE_ABOVE_OFF;
        } else {
            py = ay + HOVER_SPACE_BELOW_OFF;
        }
        px = i32_clamp(margin, ax - HOVER_AX_OFF, i32_max(margin, c->w - g.w - margin));
        py = i32_clamp(margin, py, i32_max(margin, c->h - g.h - margin));
    } else {
        i32 right_avail = c->w - ax - margin - HOVER_SPACE_BELOW_OFF;
        i32 left_avail  = ax - margin - HOVER_SPACE_BELOW_OFF;
        i32 min_side = i32_min(HOVER_SIDE_MAX_MIN, (c->w * HOVER_SIDE_PCT) / HOVER_PCT_DEN);
        if (i32_max(right_avail, left_avail) >= min_side && target) {
            i32 side_cap = i32_min(max_full_w, i32_max(right_avail, left_avail));
            measure_max_w = side_cap;
            g = render_or_measure_post(&pctx, target, 0, 0, measure_max_w, 0);
            px = (right_avail >= left_avail) ? i32_min(ax + HOVER_SPACE_BELOW_OFF, c->w - g.w - margin)
                                             : i32_max(margin, ax - g.w - HOVER_SPACE_BELOW_OFF);
        } else {
            px = i32_clamp(margin, ax - g.w / 2, i32_max(margin, c->w - g.w - margin));
        }
        px = i32_clamp(margin, px, i32_max(margin, c->w - g.w - margin));
        py = i32_clamp(margin, ay - g.h / 2, i32_max(margin, c->h - g.h - margin));
    }

    i32 draw_h = i32_min(g.h, i32_max(HOVER_MIN_H, c->h - margin * 2));
    py = i32_clamp(margin, py, i32_max(margin, c->h - draw_h - margin));

    draw_rect_fill(c, rect_make(px + HOVER_SHADOW_OFF, py + HOVER_SHADOW_OFF, g.w, draw_h), rgba(0, 0, 0, HOVER_SHADOW_A));

    if (target) {
        canvas_push_clip(c, rect_make(px, py, g.w, draw_h));
        render_or_measure_post(&pctx, target, px, py, measure_max_w, 1);
        canvas_pop_clip(c);
        if (draw_h < g.h) {
            draw_rect_outline(c, rect_make(px, py, g.w, draw_h), th->preview_border, 1);
        }
    } else {
        OS_FontMetrics fm_nf = os_font_metrics(OS_FONT_REGULAR, nf_px);
        draw_rect_fill(c, rect_make(px, py, g.w, draw_h), th->reply_bg);
        draw_rect_outline(c, rect_make(px, py, g.w, draw_h), th->preview_border, 1);
        draw_text(c, OS_FONT_REGULAR, nf_px, px + ui_sc(app->zoom, kHoverNfTextX, HOVER_NF_TEXT_X_MIN),
                  py + (draw_h - fm_nf.line_height) / 2, fallback_msg, th->muted_text);
    }
}

void draw_hover_media_overlay(AppState *app, SwCanvas *c, f64 now_sec, b32 *out_needs_redraw) {
    HoverMediaState *hm = &app->hover_media;
    if (!hm->active) return;

    i32 gap = HOVER_MEDIA_GAP;
    i32 right_avail = c->w - hm->anchor_x - gap - HOVER_MEDIA_PAD_X;
    i32 left_avail  = hm->anchor_x - gap - HOVER_MEDIA_PAD_X;
    i32 max_w = i32_max(HOVER_MEDIA_MIN_W, hm->place_right ? right_avail : left_avail);
    i32 max_h = i32_max(HOVER_MEDIA_MIN_H, c->h - HOVER_MEDIA_PAD_V);

    const u32 *pixels = 0;
    i32 src_w = 0, src_h = 0;
    b32 ready = 0, failed = 0;

    if (hm->is_video) {
        b32 new_vf = 0;
        OS_VideoFrame vf = os_video_poll(hm->video, &new_vf);
        if (vf.has_audio && !hm->has_audio) {
            hm->has_audio = 1;
            hm->hud_until = now_sec + kHoverMediaHudSec;
        }
        ready = vf.ready;
        failed = vf.failed;
        pixels = vf.pixels;
        src_w = vf.w;
        src_h = vf.h;
        if (!failed) *out_needs_redraw = 1;
    } else {
        ChanImageView iv = chan_image_request(hm->media_hash, hm->url, max_w, max_h, 0, now_sec, out_needs_redraw);
        ready = iv.ready;
        failed = iv.failed;
        pixels = iv.pixels;
        src_w = iv.w;
        src_h = iv.h;
    }

    if (failed) {
        hover_media_stop(app);
        return;
    }

    f32 z = app->zoom;
    i32 ov_px = ui_font_px(z, app->tw.font_ui_md);
    OS_FontMetrics fm_ov = os_font_metrics(OS_FONT_REGULAR, ov_px);
    i32 disp_w = 0, disp_h = 0;
    if (ready && src_w > 0 && src_h > 0) {
        f32 sc = f32_min(1.0f, f32_min((f32)max_w / (f32)src_w, (f32)max_h / (f32)src_h));
        disp_w = i32_max(HOVER_MEDIA_DISP_MIN, (i32)((f32)src_w * sc + 0.5f));
        disp_h = i32_max(HOVER_MEDIA_DISP_MIN, (i32)((f32)src_h * sc + 0.5f));
    } else {
        Str badge = str_fmt(&app->frame, "Loading %s (%dx%d)…",
                            hm->is_video ? "video" : "image", hm->nat_w, hm->nat_h);
        disp_w = os_text_width(OS_FONT_REGULAR, ov_px, badge) + ui_sc(z, kHoverMediaLoadPadW, HOVER_MEDIA_LOAD_PAD_W);
        disp_h = fm_ov.line_height + ui_sc(z, kHoverMediaLoadPadH, HOVER_MEDIA_LOAD_PAD_H);
    }

    i32 px = hm->place_right ? (hm->anchor_x + gap) : (hm->anchor_x - gap - disp_w);
    px = i32_clamp(HOVER_MEDIA_CLAMP_X, px, i32_max(HOVER_MEDIA_CLAMP_X, c->w - disp_w - HOVER_MEDIA_CLAMP_X));
    i32 py = i32_clamp(HOVER_MEDIA_CLAMP_Y, hm->anchor_y - disp_h / 2, i32_max(HOVER_MEDIA_CLAMP_Y, c->h - disp_h - HOVER_MEDIA_CLAMP_Y));

    Rect box = rect_make(px, py, disp_w + 2, disp_h + 2);
    draw_rect_fill(c, rect_make(box.x + HOVER_MEDIA_SHADOW_OFF, box.y + HOVER_MEDIA_SHADOW_OFF, box.w, box.h), rgba(0, 0, 0, HOVER_MEDIA_SHADOW_A));
    draw_rect_fill(c, box, rgb_hex(HOVER_MEDIA_BG_HEX));

    if (ready && pixels) {
        draw_image_scaled(c, pixels, src_w, src_h, rect_make(px + 1, py + 1, disp_w, disp_h));
    } else {
        Str badge = str_fmt(&app->frame, "Loading %s (%dx%d)…",
                            hm->is_video ? "video" : "image", hm->nat_w, hm->nat_h);
        draw_text(c, OS_FONT_REGULAR, ov_px, px + ui_sc(z, kHoverMediaTextX, HOVER_MEDIA_TEXT_X_MIN),
                  py + 1 + (disp_h - fm_ov.line_height) / 2, badge, rgb_hex(HOVER_MEDIA_FG_HEX));
    }
    draw_rect_outline(c, box, app_theme(app)->bar_border, 1);

    if (hm->is_video && hm->has_audio && now_sec < hm->hud_until) {
        i32 pct = (i32)(app->volume * kHoverMediaVolPct + 0.5f);
        Str hud = str_fmt(&app->frame, "Vol: %d%%", pct);
        OS_FontMetrics fm_hb = os_font_metrics(OS_FONT_BOLD, ov_px);
        i32 hpad = ui_sc(z, kHoverMediaHudPad, HOVER_MEDIA_HUD_PAD_MIN);
        i32 hw = os_text_width(OS_FONT_BOLD, ov_px, hud) + hpad * 2;
        i32 hh = fm_hb.line_height + ui_sc(z, kHoverMediaHudPad, HOVER_MEDIA_HUD_PAD_MIN);
        Rect hr = rect_make(box.x + box.w - hw - hpad, box.y + hpad, hw, hh);
        draw_rect_fill(c, hr, rgba(0, 0, 0, HOVER_MEDIA_HUD_BG_A));
        draw_text(c, OS_FONT_BOLD, ov_px, hr.x + hpad, hr.y + (hh - fm_hb.line_height) / 2,
                  hud, rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, RGBA_MAX));
        *out_needs_redraw = 1;
    }
}
