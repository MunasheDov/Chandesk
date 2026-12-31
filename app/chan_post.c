/*
 * Core Module: Post Measurement/Rendering (OP, Reply, Inline, Hovercard),
 * Quote Hovercards & 4chanX Hover Media Overlays (Pure C11).
 * Zero OS headers, zero JSON, zero libc.
 */

#include "app/chan_codeblock.h"
#include "app/chan_post_cache.h"

/* ---- Header & Media Box Helpers ---- */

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
        if (r->is_embed_btn) continue;
        i32 ry0 = com_y0 + r->y;
        i32 ry1 = ry0 + i32_max(1, r->h);
        i32 dy = (inp->mouse_y < ry0) ? (ry0 - inp->mouse_y)
               : (inp->mouse_y >= ry1) ? (inp->mouse_y - (ry1 - 1)) : 0;
        i32 rx = com_x0 + r->x;
        i32 dx = (inp->mouse_x < rx) ? (rx - inp->mouse_x)
               : (inp->mouse_x > rx + r->w) ? (inp->mouse_x - (rx + r->w)) : 0;
        i32 d = dy * POST_HIT_DY_WEIGHT + dx;
        if (d < best_dist) {
            best_dist = d;
            OS_FontStyle st;
            i32 px = comment_token_font(r->kind, text_px, &st);
            const OS_FontPage *pg = os_font_page(st, px);
            i32 sp_adv_26_6 = (pg && pg->ascii_adv_26_6[0] > 0)
                ? (i32)pg->ascii_adv_26_6[0]
                : (i32_max(COMMENT_TAB_SPACES, os_font_glyph(st, px, ' ').advance) << OS_FONT_ADV_SHIFT);
            i32 tab_w_26_6 = i32_max(COMMENT_TAB_SPACES << OS_FONT_ADV_SHIFT, sp_adv_26_6) * COMMENT_TAB_SPACES;
            i32 pen_26_6 = rx << OS_FONT_ADV_SHIFT;
            u32 prev_cp = 0;
            best_idx = r->char_start;
            const u8 *cp_p = r->text.data;
            const u8 *cp_e = r->text.data + r->text.len;
            while (cp_p < cp_e) {
                const u8 *prev = cp_p;
                u8 b0 = *cp_p;
                u32 cp = 0;
                i32 adv_26_6 = 0;
                i32 kern_26_6 = 0;
                if (pg && b0 >= ASCII_SPACE && b0 < (u8)ASCII_END) {
                    cp = b0;
                    i32 idx = (i32)b0 - (i32)ASCII_SPACE;
                    adv_26_6 = (i32)pg->ascii_adv_26_6[idx];
                    if (prev_cp >= ASCII_SPACE && prev_cp < ASCII_END) {
                        kern_26_6 = (i32)pg->ascii_kern_26_6[(i32)prev_cp - (i32)ASCII_SPACE][idx];
                    }
                    cp_p++;
                } else {
                    cp = utf8_next(&cp_p, cp_e);
                    if (cp == '\t') {
                        adv_26_6 = tab_w_26_6;
                    } else if (cp == '\n' || cp == '\r') {
                        adv_26_6 = 0;
                    } else {
                        adv_26_6 = os_font_glyph(st, px, cp).adv_26_6;
                        if (prev_cp) kern_26_6 = os_font_kerning_26_6(st, px, prev_cp, cp);
                    }
                }
                i32 next_26_6 = pen_26_6 + kern_26_6 + adv_26_6;
                i32 mid_x = (pen_26_6 + kern_26_6 + adv_26_6 / 2 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
                if (inp->mouse_x < mid_x) {
                    best_idx = r->char_start + (i32)(prev - r->text.data);
                    break;
                }
                pen_26_6 = next_26_6;
                prev_cp = (cp == '\t') ? 0 : cp;
                best_idx = r->char_start + (i32)(cp_p - r->text.data);
            }
        }
    }
    return best_idx;
}

static void draw_post_file_row(PostRenderCtx *ctx, const ChanUi *ui, const Post *p,
                               b32 has_file, i32 lx, i32 *cur_y, i32 file_h, i32 file_px,
                               OS_FontMetrics fm_file, Str short_fname,
                               Str find_q, i32 *find_cursor, i32 active_local) {
    if (!has_file) return;
    SwCanvas *c = ctx->canvas;
    if (find_q.len == 0 && !ctx->allow_input && (*cur_y + file_h <= c->clip.y || *cur_y >= c->clip.y + c->clip.h)) {
        *cur_y += file_h;
        return;
    }
    AppState *app = ctx->app;
    const OS_Input *inp = ctx->inp;
    const ThemePalette *th = ui->th;

    i32 fx = lx;
    fx += draw_text(c, OS_FONT_REGULAR, file_px, fx, *cur_y, STR("File: "), th->muted_text);
    i32 fnw = os_text_width(OS_FONT_REGULAR, file_px, short_fname);
    Rect fnr = rect_make(fx, *cur_y, fnw, fm_file.line_height);
    b32 fn_hot = chan_span_begin(c, inp, !ctx->is_preview && ctx->allow_input, short_fname, fnr);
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
    fx += draw_fname_find_hl(c, th, OS_FONT_REGULAR, file_px, fx, *cur_y, fm_file.line_height,
                             short_fname, p->display_fname, p->ext.len,
                             fn_hot ? th->quotelink : th->link,
                             fn_hot ? DECO_UNDERLINE : DECO_NONE,
                             find_q, find_cursor, active_local);
    chan_span_end(c);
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
                                 i32 close_pad_w, Str find_q, i32 *find_cursor, i32 active_local) {
    SwCanvas *c = ctx->canvas;
    if (find_q.len == 0 && !ctx->allow_input && (*cur_y + hdr_h <= c->clip.y || *cur_y >= c->clip.y + c->clip.h)) {
        *cur_y += hdr_h;
        return;
    }
    AppState *app = ctx->app;
    BrowserTab *tab = ctx->tab;
    const OS_Input *inp = ctx->inp;
    f32 z = app->zoom;

    i32 hy = *cur_y;
    for (i32 i = 0; i < hseg_n; ++i) {
        const HdrSeg *hs = &hsegs[i];
        i32 sx = lx + hs->x;
        i32 sy = hy + hs->y;
        isize pfx = 0;
        Str sq = (find_q.len > 0 && chan_hdr_seg_searchable(hs, p, &pfx).len > 0) ? find_q : STR_EMPTY;
        switch (hs->kind) {
            case HDR_SUB:
                draw_text_find_hl(c, th, hs->style, hs->px, sx, sy, sy, fm_txt.line_height, hs->text,
                                  th->subject, DECO_NONE, sq, pfx, find_cursor, active_local);
                break;
            case HDR_NAME:
                draw_text_find_hl(c, th, hs->style, hs->px, sx, sy, sy, fm_txt.line_height, hs->text,
                                  th->name, DECO_NONE, sq, pfx, find_cursor, active_local);
                break;
            case HDR_TRIP:
                draw_text_find_hl(c, th, hs->style, hs->px, sx, sy, sy, fm_txt.line_height, hs->text,
                                  th->trip, DECO_NONE, sq, pfx, find_cursor, active_local);
                break;
            case HDR_CAP:
                draw_text_find_hl(c, th, hs->style, hs->px, sx, sy, sy, fm_txt.line_height, hs->text,
                                  th->capcode, DECO_NONE, sq, pfx, find_cursor, active_local);
                break;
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
                draw_text_find_hl(c, th, hs->style, hs->px, sx + POST_ID_PAD_X, sy + 1, sy + 1,
                                  fm_txt.line_height - 2, hs->text, pfg, DECO_NONE, sq, pfx,
                                  find_cursor, active_local);
                break;
            }
            case HDR_NOW: {
                draw_text(c, hs->style, hs->px, sx, sy, hs->text, th->muted_text);
                Rect now_r = rect_make(sx, sy, hs->w, fm_txt.line_height);
                if (!ctx->is_preview && ctx->allow_input && p->time > 0 &&
                    ui_region_contains(now_r, inp->mouse_x, inp->mouse_y)) {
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
                b32 no_hot = chan_span_begin(c, inp, !ctx->is_preview && ctx->allow_input, hs->text, nor);
                if (no_hot) {
                    if (ctx->out_cursor) *ctx->out_cursor = OS_CURSOR_HAND;
                    if (!chan_post_link_ctx_if_rclick(app, tab, inp, p->no, 0, ctx->out_opened_ctx, ctx->out_needs_redraw) &&
                        inp->btn_pressed[OS_MBTN_LEFT]) {
                        if (ctx->is_inline && (inp->mods & OS_MOD_SHIFT)) ctx->jump_to_post = p->no;
                        else qr_quote_post(app, tab, p->no, ctx->now_sec);
                        if (ctx->out_needs_redraw) *ctx->out_needs_redraw = 1;
                    }
                }
                draw_text_find_hl(c, th, hs->style, hs->px, sx, sy, sy, fm_txt.line_height, hs->text,
                                  no_hot ? th->quotelink : th->text, no_hot ? DECO_UNDERLINE : DECO_NONE, sq, pfx, find_cursor, active_local);
                chan_span_end(c);
                break;
            }
        }
    }

    for (isize i = 0; i < p->backlink_count; ++i) {
        Rect br = rect_make(lx + bl_pos[i].x, hy + bl_pos[i].y, bl_pos[i].w, fm_bl.line_height + 2);
        b32 hot = chan_span_begin(c, inp, !ctx->is_preview && ctx->allow_input, bl_pos[i].label, br);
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
        chan_span_end(c);
    }

    if (ctx->is_inline) {
        i32 xw = ui_sc(z, kPostCloseXw, POST_CLOSE_XW_MIN);
        Rect xr = rect_make(origin_x + card_w - close_pad_w, hy, xw, fm_txt.line_height);
        UiStyle uist = theme_to_ui_style(th);
        UiFrame xf = { c, inp, &uist, z, 0.0f, ctx->allow_input, ctx->out_cursor, ctx->out_needs_redraw };
        if (ui_button(&xf, xr, STR("x"), text_px, 1, 0, 0, 1).clicked) ctx->close_this_inline = 1;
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
        sub.find_local_active = IDX_NONE;
        sub.find_local_target = IDX_NONE;
        sub.out_find_found = 0;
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
    f32 fs = app_font_scale(app);
    i32 text_px = i32_clamp(POST_TEXT_PX_MIN, (i32)(kPostTextPx * z * fs + 0.5f), POST_TEXT_PX_MAX);
    i32 file_px = i32_clamp(POST_FILE_PX_MIN, (i32)(kPostFilePx * z * fs + 0.5f), POST_FILE_PX_MAX);
    i32 bl_px   = i32_clamp(POST_BL_PX_MIN, (i32)(kPostBlPx * z * fs + 0.5f), POST_BL_PX_MAX);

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

    Str no_str = draw ? str_fmt(&app->frame, "No.%lld", p->no) : (Str){0};
    if (p->sub.len > 0)       push_hseg(hsegs, &hseg_n, hcap, HDR_SUB, OS_FONT_BOLD, text_px, p->sub, 0);
    push_hseg(hsegs, &hseg_n, hcap, HDR_NAME, OS_FONT_BOLD, text_px, p->name, 0);
    if (p->trip.len > 0)      push_hseg(hsegs, &hseg_n, hcap, HDR_TRIP, OS_FONT_REGULAR, text_px, p->trip, 0);
    if (p->capcode.len > 0)   push_hseg(hsegs, &hseg_n, hcap, HDR_CAP, OS_FONT_BOLD, text_px,
                                        str_fmt(&app->frame, "## %.*s", (i32)p->capcode.len, p->capcode.cdata), 0);
    if (p->poster_id.len > 0) push_hseg(hsegs, &hseg_n, hcap, HDR_ID, OS_FONT_REGULAR, i32_max(POST_TEXT_PX_MIN, text_px - 2), p->poster_id, POST_HDR_ID_EXTRA_W);
    if (p->country.len > 0)   push_hseg(hsegs, &hseg_n, hcap, HDR_COUNTRY, OS_FONT_REGULAR, text_px,
                                        str_fmt(&app->frame, "[%.*s]", (i32)p->country.len, p->country.cdata), 0);
    if (p->now.len > 0)       push_hseg(hsegs, &hseg_n, hcap, HDR_NOW, OS_FONT_REGULAR, text_px, p->now, 0);
    if (draw) {
        push_hseg(hsegs, &hseg_n, hcap, HDR_NO, OS_FONT_REGULAR, text_px, no_str, 0);
    } else if (hseg_n < hcap) {
        i32 nw = os_text_width(OS_FONT_REGULAR, text_px, STR("No.")) + post_digits_width(OS_FONT_REGULAR, text_px, p->no);
        hsegs[hseg_n++] = (HdrSeg){ HDR_NO, OS_FONT_REGULAR, text_px, 0, 0, nw, STR_EMPTY };
    }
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

    BlPos *bl_pos = (draw && p->backlink_count > 0) ? arena_push(&app->frame, BlPos, p->backlink_count) : 0;
    i32 bx = hx_lay + ui_sc(z, kPostBlLeadGap, 2);
    i32 by = hy_lay;
    for (isize i = 0; i < p->backlink_count; ++i) {
        b32 bl_inl = (!ctx->is_preview && tab_is_inlined(tab, ctx->instance_id, p->backlinks[i]));
        OS_FontStyle bst = bl_inl ? OS_FONT_BOLD : OS_FONT_REGULAR;
        Str bls = draw ? str_fmt(&app->frame, ">>%lld", p->backlinks[i]) : (Str){0};
        i32 bw = draw ? os_text_width(bst, bl_px, bls) : post_backlink_width(bst, bl_px, p->backlinks[i]);
        i32 line_lim = (by == 0) ? hdr_line0_max : inner_max_w;
        if (bx > 0 && bx + bw > line_lim) {
            bx = 0;
            by += hdr_line_h;
        }
        if (bl_pos) {
            bl_pos[i] = (BlPos){ bx, by, bw, p->backlinks[i], bls };
        }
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
    if (has_file && (draw || ctx->is_preview || ctx->is_inline)) {
        if (short_fname.len > POST_FNAME_MAX_LEN) {
            short_fname = str_fmt(&app->frame, "%.*s...%.*s", POST_FNAME_KEEP_DEF, short_fname.cdata, (i32)p->ext.len, p->ext.cdata);
        }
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
    CommentLayout cl = post_layout_comment_cached(&app->frame, app, p, com_max_w, text_px,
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

    i32 body_y0_rel = origin_y + pad_top + hdr_h + file_h;
    i32 com_y0 = (has_file && (expanded || stacked_thumb_com))
                     ? (body_y0_rel + POST_BODY_STACK_PAD + media_h + ctrl_h + POST_BODY_STACK_PAD + bq_top)
                     : (body_y0_rel + bq_top);

    if (!draw && has_file && expanded && ctx->out_media_found &&
        ctx->find_media_inst != 0 && ctx->find_media_inst == ctx->instance_id && ctx->find_embed_tok < 0) {
        *ctx->out_media_found = 1;
        *ctx->out_media_rel_y = body_y0_rel + POST_THUMB_PAD_Y;
        *ctx->out_media_h = media_h + ctrl_h;
    }
    if (!draw && ctx->find_query.len > 0 && ctx->find_local_target >= 0 && ctx->out_find_found) {
        b32 file_first = (post_is_op(p) && !ctx->is_inline);
        i32 file_y_rel = origin_y + pad_top + (file_first ? 0 : hdr_h);
        i32 hdr_y_rel  = origin_y + pad_top + (file_first ? file_h : 0);
        chan_measure_post_find_match(p, ctx->find_query, ctx->find_local_target,
                                     file_first, has_file, file_y_rel, file_h,
                                     hsegs, hseg_n, hdr_y_rel, hdr_line_h,
                                     &cl, com_y0, ctx->out_find_found,
                                     ctx->out_find_rel_y, ctx->out_find_h);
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
    chan_surface_begin(c, ctx->is_preview ? CHAN_WT_HOVERCARD : CHAN_WT_POST_CARD,
                       str_fmt(&app->frame, "#%lld", (i64)p->no), card_rect,
                       ctx->is_preview ? UI_WF_NONE : UI_WF_ALLOW_OVERFLOW);

    if (ctx->is_preview) {
        draw_rect_fill(c, card_rect, th->reply_bg);
        draw_rect_outline(c, card_rect, rgba(0, 0, 0, RGBA_MAX), 1);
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

    b32 do_find = (!ctx->is_preview && ctx->find_query.len > 0 && (ctx->find_post_match_cnt > 0 || ctx->is_inline));
    Str find_q = do_find ? ctx->find_query : STR_EMPTY;
    i32 find_cursor = 0;
    i32 active_local = (do_find && !ctx->is_inline) ? ctx->find_local_active : IDX_NONE;

    if (post_is_op(p) && !ctx->is_inline) {
        draw_post_file_row(ctx, &ui, p, has_file, lx, &cur_y, file_h, file_px, fm_file, short_fname,
                           find_q, &find_cursor, active_local);
        draw_post_header_row(ctx, th, p, hsegs, hseg_n, bl_pos, origin_x, card_w, lx, &cur_y, hdr_h,
                             text_px, bl_px, fm_txt, fm_bl, close_pad_w, find_q, &find_cursor, active_local);
    } else {
        draw_post_header_row(ctx, th, p, hsegs, hseg_n, bl_pos, origin_x, card_w, lx, &cur_y, hdr_h,
                             text_px, bl_px, fm_txt, fm_bl, close_pad_w, find_q, &find_cursor, active_local);
        draw_post_file_row(ctx, &ui, p, has_file, lx, &cur_y, file_h, file_px, fm_file, short_fname,
                           find_q, &find_cursor, active_local);
    }

    /* ---- Media Slot ---- */
    i32 body_y0 = cur_y;
    if (has_file) {
        i32 mx = lx + media_l;
        i32 my = body_y0 + POST_THUMB_PAD_Y;

        if (!expanded) {
            Rect tr = rect_make(mx, my, media_w, media_h);
            b32 tr_vis = (tr.y + tr.h > c->clip.y && tr.y < c->clip.y + c->clip.h);
            b32 thumb_hot = chan_media_slot_begin(c, inp, !ctx->is_preview && ctx->allow_input, STR("thumb"), tr);
            if (tr_vis) {
                char turl[POST_URL_SHORT_CAP];
                cstr_copy(turl, (isize)sizeof(turl), p->thumb_url);
                ChanImageView iv = chan_image_request(p->thumb_hash, turl, thumb_max, thumb_max, 1,
                                                      ctx->now_sec, ctx->out_needs_redraw);
                if (iv.ready && iv.pixels) {
                    draw_image_scaled(c, iv.pixels, iv.w, iv.h, tr);
                } else {
                    app->scroll_blit.had_pending_media = 1;
                    draw_rect_fill(c, tr, th->input_bg);
                }
                draw_rect_outline(c, tr, rgba(0, 0, 0, POST_THUMB_OUTLINE_A), 1);
            }

            const char *badge = 0;
            if (tr_vis) {
                if (app->show_video_type && post_is_video(p)) badge = str_eq_nocase(p->ext, STR(".mp4")) ? "MP4" : "WEBM";
                else if (app->show_video_type && post_is_gif(p)) badge = "GIF";
                else if (p->spoiler) badge = "SPOILER";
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

            if (thumb_hot) {
                if (ctx->out_cursor) *ctx->out_cursor = OS_CURSOR_HAND;
                if (ctx->out_hit_media) *ctx->out_hit_media = 1;
                hover_media_trigger(app, p, inp);

                if (chan_ctx_menu_if_rclick(app, inp, p->media_url, p->media_url, p->media_url, p->display_fname,
                                            !post_is_video(p), post_is_gif(p), ctx->out_opened_ctx, ctx->out_needs_redraw)) {
                    app->ctx_menu.post_no = p->no;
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
            chan_media_slot_end(c);
        } else {
            Rect mr = rect_make(mx, my, media_w, media_h);
            if (em->is_video) {
                if (chan_inline_video(&ui, mr, ctrl_h, &em->vp, p->media_url, p->display_fname,
                                      "Loading video…", "Failed to load video",
                                      ctx->out_scroll_consumed, ctx->out_opened_ctx, 0, 0)) {
                    tab_collapse_instance_media(tab, ctx->instance_id);
                }
            } else {
                b32 exp_hot = chan_media_slot_begin(c, inp, ctx->allow_input, STR("expanded"), mr);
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
                if (exp_hot) {
                    if (ctx->out_cursor) *ctx->out_cursor = OS_CURSOR_HAND;
                    if (chan_ctx_menu_if_rclick(app, inp, p->media_url, p->media_url, p->media_url, p->display_fname,
                                                1, post_is_gif(p), ctx->out_opened_ctx, ctx->out_needs_redraw)) {
                        app->ctx_menu.post_no = p->no;
                    } else if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_MIDDLE]) {
                        tab_collapse_instance_media(tab, ctx->instance_id);
                    }
                }
                chan_media_slot_end(c);
            }
        }
    }

    /* ---- Wrapped Comment Runs ---- */
    i32 com_x0 = lx + com_rel_x;

    if (cl.run_count > 0) {
        ChanFindSpan *com_spans = 0;
        i32 com_span_n = (do_find && p->com_plain.len > 0)
                             ? chan_collect_str_matches(&app->frame, p->com_plain, find_q, find_cursor, &com_spans)
                             : 0;
        Rect com_bounds = rect_make(com_x0 - POST_COM_BOUNDS_PAD_X, com_y0 - 2,
                                    i32_max(POST_COM_BOUNDS_MIN_W, card_w - com_rel_x - pad_h), cl.total_h + POST_COM_BOUNDS_PAD_H);
        b32 over_com = !ctx->is_preview && ctx->allow_input && ui_region_contains(com_bounds, inp->mouse_x, inp->mouse_y);
        i32 hovered_spoiler = 0;
        if (over_com) {
            for (isize ri = 0; ri < cl.run_count; ++ri) {
                const CommentRun *r = &cl.runs[ri];
                if (r->spoiler_id > 0 &&
                    ui_region_contains(rect_make(com_x0 + r->x, com_y0 + r->y, r->w, r->h), inp->mouse_x, inp->mouse_y)) {
                    hovered_spoiler = r->spoiler_id;
                    break;
                }
            }
        }
        b32 link_clicked_this_frame = 0;

        draw_code_block_boxes(ctx, p, &cl, com_x0, com_y0, text_px, &link_clicked_this_frame);

        for (isize ri = 0; ri < cl.run_count; ++ri) {
            const CommentRun *r = &cl.runs[ri];
            const CommentToken *tok = &p->tokens[r->tok_idx];
            Rect rr = rect_make(com_x0 + r->x, com_y0 + r->y, r->w, r->h);

            b32 is_link = (r->kind == TOK_QUOTELINK || r->kind == TOK_CROSSLINK || r->kind == TOK_URL || r->is_embed_btn);
            b32 is_inter_span = is_link || (r->spoiler_id > 0);
            b32 vis_y = (rr.y + rr.h > c->clip.y && rr.y < c->clip.y + c->clip.h);
            b32 span_open = (is_inter_span && vis_y);
            b32 hot = span_open
                ? chan_span_begin(c, inp, !ctx->is_preview && ctx->allow_input, r->text, rr)
                : (is_inter_span && !ctx->is_preview && ctx->allow_input && ui_region_contains(rr, inp->mouse_x, inp->mouse_y));
            if (!vis_y && !hot) continue;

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
                if (span_open) chan_span_end(c);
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
                    chan_hover_yt_maybe_set(app, tok->url, inp, ctx->out_hit_yt);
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

            if (!vis_y) continue;
            const CodeBlock *cb = post_get_code_block(p, r->code_block_id);
            b32 is_box_code = (cb != 0 && !cb->is_inline);
            if (is_box_code && r->code_line_no > 0) {
                draw_code_gutter_line_no(c, th, comment_find_code_box(&cl, r->code_block_id),
                                         com_x0, rr.y, i32_max(POST_TEXT_PX_MIN, text_px - 1), r->code_line_no);
            }
            if (r->kind == TOK_CODE && !is_box_code && r->text.len > 0) {
                draw_rect_fill(c, rect_make(rr.x - 2, rr.y, rr.w + POST_COM_BOUNDS_PAD_X, rr.h), th->code_bg);
            }
            i32 sel_o0 = 0, sel_o1 = 0;
            if (!ctx->is_preview && app->selection.state != SEL_IDLE && app->selection.instance_id == ctx->instance_id) {
                i32 s0 = i32_min(app->selection.start_idx, app->selection.end_idx);
                i32 s1 = i32_max(app->selection.start_idx, app->selection.end_idx);
                if (s1 > s0 && r->char_end > s0 && r->char_start < s1) {
                    sel_o0 = i32_max(s0, r->char_start) - r->char_start;
                    sel_o1 = i32_min(s1, r->char_end) - r->char_start;
                    OS_FontStyle st;
                    i32 px = comment_token_font(r->kind, text_px, &st);
                    i32 sx0 = rr.x + os_text_width(st, px, str_slice(r->text, 0, sel_o0));
                    i32 sx1 = rr.x + os_text_width(st, px, str_slice(r->text, 0, sel_o1));
                    draw_rect_fill(c, rect_make(sx0, rr.y, i32_max(2, sx1 - sx0), rr.h), th->selection_bg);
                }
            }
            if (r->text.len <= 0) {
                if (span_open) chan_span_end(c);
                continue;
            }
            b32 spoiler_revealed = 1;
            if (r->spoiler_id > 0) {
                spoiler_revealed = (!ctx->is_preview) &&
                                   (hovered_spoiler == r->spoiler_id || tab_is_spoiler_pinned(tab, p->no, r->spoiler_id));
                draw_rect_fill(c, rr, th->spoiler_bg);
            }
            OS_FontStyle st = comment_token_font_style(tok, tab, ctx->instance_id, ctx->is_preview);
            i32 px = (r->kind == TOK_CODE) ? i32_max(POST_TEXT_PX_MIN, text_px - 1) : text_px;
            if (is_box_code && (r->spoiler_id == 0 || spoiler_revealed)) {
                u32 bg_hint = (r->spoiler_id > 0) ? color_pack_xrgb(th->spoiler_bg) : color_pack_xrgb(th->code_bg);
                u32 sel_bg_hint = blend_xrgb(bg_hint, th->selection_bg.r, th->selection_bg.g, th->selection_bg.b, th->selection_bg.a);
                draw_code_run_highlighted(c, th, px, rr, cb, r, com_spans, com_span_n,
                                          active_local, sel_o0, sel_o1, bg_hint, sel_bg_hint);
                if (span_open) chan_span_end(c);
                continue;
            }
            Color col = th->text;
            TextDeco deco = DECO_NONE;
            if (r->kind == TOK_QUOTE) {
                col = th->greentext;
            } else if (r->kind == TOK_QUOTELINK) {
                col = th->quotelink;
                deco = (ctx->origin_no > 0 && tok->target_no == ctx->origin_no) ? DECO_DOUBLE_UNDERLINE : DECO_UNDERLINE;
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
            if (r->spoiler_id > 0) col = spoiler_revealed ? th->spoiler_fg : th->spoiler_bg;
            draw_comment_run_find_hl(c, th, st, px, rr, r->text, r->char_start, r->char_end,
                                     col, deco, com_spans, com_span_n, active_local);
            if (span_open) chan_span_end(c);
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
    chan_surface_end(c);
    return geom;
}

/* ---- Quote Hovercard & 4chanX Hover Media Overlays ---- */

void draw_quote_hovercard(AppState *app, BrowserTab *tab, SwCanvas *c, Rect viewport,
                          const OS_Input *inp, f64 now_sec, b32 *out_needs_redraw) {
    if (!app->hover_quote.active || !tab || !tab->has_thread) return;
    b32 is_cross = (app->hover_quote.target_thread > 0 && app->hover_quote.target_board[0] != 0);
    Str fallback_msg = STR_EMPTY;
    const Post *target = chan_resolve_hover_quote(app, tab, now_sec, &fallback_msg);
    const ThemePalette *th = app_theme(app);

    Rect vp = (viewport.w > 0 && viewport.h > 0) ? viewport : rect_make(0, 0, c->w, c->h);
    i32 vx = vp.x, vy = vp.y, vw = vp.w, vh = vp.h;
    i32 vright = vx + vw, vbot = vy + vh;
    f32 z = app->zoom;
    i32 off_x = ui_sc(z, kHoverOffsetX, HOVER_OFFSET_X_MIN);
    i32 off_y = ui_sc(z, kHoverOffsetY, HOVER_OFFSET_Y_MIN);
    i32 flip_margin = ui_sc(z, kHoverFlipMargin, HOVER_FLIP_MARGIN_MIN);
    i32 ax = app->hover_quote.anchor_x, ay = app->hover_quote.anchor_y;
    i32 threshold = i32_max(vw / 2, vw - flip_margin);
    b32 place_right = ((ax - vx) <= threshold);
    i32 avail_w = place_right ? (vright - (ax + off_x)) : ((ax - off_x) - vx);
    i32 min_w = i32_min(HOVER_MIN_W, vw);
    i32 max_full_w = i32_clamp(min_w, (i32)(kHoverQuoteMaxW * f32_min(z, kHoverQuoteZoomCap)), i32_max(min_w, vw));
    i32 measure_max_w = i32_clamp(min_w, avail_w, max_full_w);
    PostRenderCtx pctx = {
        .app = app, .tab = tab, .canvas = c, .inp = inp, .now_sec = now_sec,
        .is_preview = 1, .origin_no = is_cross ? 0 : app->hover_quote.origin_no,
        .out_needs_redraw = out_needs_redraw,
    };
    i32 nf_px = ui_font_px(z, app->tw.font_ui_lg);
    PostGeom g = {0};
    if (target) {
        g = render_or_measure_post(&pctx, target, 0, 0, measure_max_w, 0);
    } else {
        OS_FontMetrics fm_nf = os_font_metrics(OS_FONT_REGULAR, nf_px);
        g.w = i32_min(measure_max_w, os_text_width(OS_FONT_REGULAR, nf_px, fallback_msg) + ui_sc(z, kHoverNfPadW, HOVER_NF_PAD_W_MIN));
        g.h = fm_nf.line_height + ui_sc(z, kHoverNfPadH, HOVER_NF_PAD_H_MIN);
    }
    i32 px = i32_clamp(vx, place_right ? (ax + off_x) : (ax - off_x - g.w), i32_max(vx, vright - g.w));
    i32 draw_h = i32_min(g.h, i32_max(HOVER_MIN_H, vh));
    i32 py = ay - off_y;
    if (vh <= draw_h || py <= vy) py = vy;
    else if (py + draw_h >= vbot) py = vbot - draw_h;

    canvas_push_clip(c, vp);
    if (target) {
        canvas_push_clip(c, rect_make(px, py, g.w, draw_h));
        render_or_measure_post(&pctx, target, px, py, measure_max_w, 1);
        canvas_pop_clip(c);
        if (draw_h < g.h) draw_rect_outline(c, rect_make(px, py, g.w, draw_h), rgba(0, 0, 0, RGBA_MAX), 1);
    } else {
        OS_FontMetrics fm_nf = os_font_metrics(OS_FONT_REGULAR, nf_px);
        chan_surface_begin(c, CHAN_WT_HOVERCARD, STR("hover_fallback"), rect_make(px, py, g.w, draw_h), UI_WF_NONE);
        draw_rect_fill(c, rect_make(px, py, g.w, draw_h), th->reply_bg);
        draw_rect_outline(c, rect_make(px, py, g.w, draw_h), rgba(0, 0, 0, RGBA_MAX), 1);
        draw_text(c, OS_FONT_REGULAR, nf_px, px + ui_sc(z, kHoverNfTextX, HOVER_NF_TEXT_X_MIN),
                  py + (draw_h - fm_nf.line_height) / 2, fallback_msg, th->muted_text);
        chan_surface_end(c);
    }
    canvas_pop_clip(c);
}
