#pragma once

/*
 * Classic 4chan Board Index View (Pure C11).
 * Included by app/chan_views.c. Zero OS headers, zero JSON, zero libc.
 */

enum {
    CL_INST_STRIDE      = 16,
    CL_INST_OP_TAG      = 1,
    CL_INST_REPLY_TAG   = 2,
    CL_OMIT_ROW_MIN_H   = 18,
    CL_OMIT_GAP_MIN     = 4,
    CL_THREAD_PAD_MIN   = 8,
    CL_DIVIDER_H        = 1,
    CL_DIVIDER_MARGIN_X = 8,
    CL_LINK_GAP_X       = 8,
    CL_CULL_PAD         = 48,
};

static const u64 CL_FNV_OFFSET = 14695981039346656037ULL;
static const u64 CL_FNV_PRIME  = 1099511628211ULL;
static const f64 CL_TIME_MS    = 1000.0;
static const f32 CL_OMIT_DP    = 22.0f;
static const f32 CL_TH_PAD_DP  = 12.0f;

static inline u64 classic_fnv_u64(u64 h, u64 v) {
    h ^= v;
    h *= CL_FNV_PRIME;
    return h;
}

static inline u64 classic_fnv_cstr(u64 h, const char *s) {
    if (!s) return h;
    for (const u8 *p = (const u8 *)s; *p; ++p) {
        h ^= (u64)(*p);
        h *= CL_FNV_PRIME;
    }
    return h;
}

static inline void classic_ensure_post_tokens(Arena *a, Post *p, i64 op_no) {
    if (!p || p->com_raw.len <= 0 || p->token_count > 0) return;
    parse_comment_tokens_ex(a, p->com_raw, p->board, op_no,
                            &p->tokens, &p->token_count,
                            &p->code_blocks, &p->code_block_count);
    isize total_len = 0;
    for (isize i = 0; i < p->token_count; ++i) total_len += p->tokens[i].text.len;
    if (total_len <= 0) return;
    u8 *plain = arena_push_raw(a, u8, total_len + 1);
    isize plen = 0;
    for (isize i = 0; i < p->token_count; ++i) {
        Str tt = p->tokens[i].text;
        if (tt.len > 0) {
            mem_copy(plain + plen, tt.data, (usize)tt.len);
            plen += tt.len;
        }
    }
    plain[plen] = 0;
    p->com_plain = str_make(plain, plen);
}

static inline void draw_classic_board_view(ChanUi *ui, BrowserTab *tab, const HistoryEntry *cur_entry,
                                           ChromeAnchors *ca, Rect viewport, Rect sbar_rect,
                                           CatalogData *cat, const i32 *idxs, isize shown) {
    AppState *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);

    i32 reply_indent = i32_max(VW_TH_REPLY_IND_MIN, (i32)(app->tw.post_reply_indent * z));
    i32 reply_gap_v  = i32_max(VW_TH_REPLY_GAP_MIN, (i32)(app->tw.post_reply_gap * z));
    i32 reply_max_w  = i32_max(VW_TH_POST_MAX_MIN, viewport.w - reply_indent - i32_max(VW_TH_REPLY_IND_MIN, (i32)((f32)VW_TH_REPLY_EDGE * z)));
    i32 op_max_w     = i32_max(VW_TH_POST_MAX_MIN, viewport.w - VW_TH_OP_EDGE);
    i32 omit_row_h   = ui_sc(z, CL_OMIT_DP, CL_OMIT_ROW_MIN_H);
    i32 th_pad_bot   = ui_sc(z, CL_TH_PAD_DP, CL_THREAD_PAD_MIN);

    if (shown <= 0) {
        draw_rect_fill(c, viewport, th->page_bg);
        ui_scrollbar(&ui->f, sbar_rect, (f32)viewport.h, (f32)viewport.h, &tab->scroll);
        scroll_blit_record(app, c, tab, cur_entry, viewport, 0, 0, *ui->f.cursor);
        return;
    }

    if (tab->post_heights_cap < shown) {
        os_mem_free(tab->post_heights);
        os_mem_free(tab->post_widths);
        tab->post_heights = (i32 *)os_mem_calloc((usize)shown, sizeof(i32));
        tab->post_widths = 0;
        tab->post_heights_cap = shown;
        tab->cached_layout_w = -1;
    }

    u64 csig = CL_FNV_OFFSET;
    csig = classic_fnv_cstr(csig, cat->board);
    csig = classic_fnv_u64(csig, (u64)shown);
    csig = classic_fnv_u64(csig, (u64)tab->sort_mode);
    csig = classic_fnv_u64(csig, (u64)tab->filter_box.len);
    csig = classic_fnv_u64(csig, (u64)app->hidden_thread_count);
    csig = classic_fnv_u64(csig, (u64)(cat->fetched_at * CL_TIME_MS));
    csig = classic_fnv_cstr(csig, app->font_family);
    csig = classic_fnv_u64(csig, (u64)app->font_size);
    csig = classic_fnv_u64(csig, (u64)tab->expanded_count);
    csig = classic_fnv_u64(csig, (u64)app->show_video_type);

    i32 zoom_pct = (i32)(z * VW_PCT_SCALE + 0.5f);
    if (tab->cached_layout_w != viewport.w || tab->cached_zoom_pct != zoom_pct ||
        tab->layout_gen > 0 || tab->classic_cache_sig != csig) {
        PROF_BEGIN("classic_measure_heights");
        PostRenderCtx mctx = {
            .app = app, .tab = tab, .tab_idx = app->active_tab, .canvas = c, .inp = inp,
            .now_sec = ui->now_sec, .find_local_active = IDX_NONE, .find_local_target = IDX_NONE,
        };
        for (isize ti = 0; ti < shown; ++ti) {
            Post *op = &cat->threads[idxs[ti]];
            classic_ensure_post_tokens(&cat->arena, op, op->no);
            ArenaTemp mt = arena_temp_begin(&app->frame);
            mctx.instance_id = (u64)op->no * (u64)CL_INST_STRIDE + (u64)CL_INST_OP_TAG;
            PostGeom opg = render_or_measure_post(&mctx, op, 0, 0, op_max_w, 0);
            i32 h_acc = opg.h + omit_row_h + CL_OMIT_GAP_MIN;
            for (i32 ri = 0; ri < op->last_reply_count; ++ri) {
                Post *rp = &op->last_replies[ri];
                classic_ensure_post_tokens(&cat->arena, rp, op->no);
                mctx.instance_id = (u64)rp->no * (u64)CL_INST_STRIDE + (u64)CL_INST_REPLY_TAG;
                PostGeom rpg = render_or_measure_post(&mctx, rp, 0, 0, reply_max_w, 0);
                h_acc += rpg.h + reply_gap_v;
            }
            h_acc += th_pad_bot + CL_DIVIDER_H;
            tab->post_heights[ti] = h_acc;
            arena_temp_end(mt);
        }
        tab->cached_layout_w = viewport.w;
        tab->cached_zoom_pct = zoom_pct;
        tab->layout_gen = 0;
        tab->classic_cache_sig = csig;
        PROF_END();
    }

    i32 *thread_y = arena_push_raw(&app->frame, i32, shown);
    i32 y_acc = VW_TH_START_Y;
    for (isize ti = 0; ti < shown; ++ti) {
        thread_y[ti] = y_acc;
        y_acc += tab->post_heights[ti];
    }
    f32 total_h = (f32)(y_acc + VW_TH_BOT_PAD);
    f32 max_scroll = f32_max(0.0f, total_h - (f32)viewport.h);
    f32 prev_scroll_target = tab->scroll.target_y;
    chan_handle_scroll(ui, &tab->scroll, viewport, max_scroll, ca->key_scroll_dir, ca->scroll_consumed, 1);
    (void)ui_scrollbar_update(&ui->f, sbar_rect, total_h, (f32)viewport.h, &tab->scroll);

    b32 cl_any_btn = inp->btn_down[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_LEFT] ||
                     inp->btn_pressed[OS_MBTN_MIDDLE] || inp->btn_pressed[OS_MBTN_RIGHT];
    b32 cl_gliding = (!cl_any_btn && smooth_scroll_is_gliding(&tab->scroll));
    if (cl_gliding || tab->scroll.dragging_bar) {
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
    chan_surface_begin(c, CHAN_WT_VIEWPORT, STR("classic"), viewport, UI_WF_NONE);
    if (!blit_ok) {
        draw_rect_fill(c, viewport, th->page_bg);
    }
    canvas_push_clip(c, blit_ok ? dirty_strip : viewport);

    b32 under_find = (ca->find_rect.w > 0 && ui_region_contains(ca->find_rect, inp->mouse_x, inp->mouse_y));
    b32 allow_in = !cl_gliding && !tab->scroll.dragging_bar && ui->f.allow_input && !under_find &&
                   ui_region_contains(viewport, inp->mouse_x, inp->mouse_y);
    PostRenderCtx dctx = {
        .app = app, .tab = tab, .tab_idx = app->active_tab, .canvas = c, .inp = inp, .now_sec = ui->now_sec,
        .allow_input = allow_in,
        .out_cursor = ui->f.cursor, .out_needs_redraw = ui->f.needs_redraw,
        .out_hit_quote = &ca->hit_quote, .out_hit_media = &ca->hit_media, .out_hit_yt = &ca->hit_yt,
        .out_hit_tooltip = &ca->hit_tooltip, .out_scroll_consumed = &ca->scroll_consumed,
        .out_opened_ctx = &ca->opened_ctx, .out_selection_touched = &ca->selection_touched,
        .find_local_active = IDX_NONE, .find_local_target = IDX_NONE,
    };

    i64 open_th_no = 0;
    Str open_th_title = STR_EMPTY;
    b32 open_th_new_tab = 0;
    isize first_vis_ti = IDX_NONE;
    isize last_vis_ti = IDX_NONE;

    for (isize ti = 0; ti < shown; ++ti) {
        i32 ty = thread_y[ti];
        i32 th_h = tab->post_heights[ti];
        if (ty + th_h < view_top - CL_CULL_PAD) continue;
        if (ty > view_bot + CL_CULL_PAD) break;
        if (first_vis_ti < 0) first_vis_ti = ti;
        last_vis_ti = ti;

        Post *op = &cat->threads[idxs[ti]];
        i32 cy = viewport.y + ty - view_top;
        if (blit_ok && (cy + th_h <= dirty_strip.y || cy >= dirty_strip.y + dirty_strip.h)) continue;
        dctx.instance_id = (u64)op->no * (u64)CL_INST_STRIDE + (u64)CL_INST_OP_TAG;
        dctx.is_inline = 0;
        dctx.inline_depth = 0;
        dctx.ancestor_count = 0;
        dctx.origin_no = 0;
        PostGeom opg = render_or_measure_post(&dctx, op, VW_TH_OP_X, cy, op_max_w, 1);

        Rect op_area = rect_make(viewport.x, cy, viewport.w, opg.h);
        if (allow_in && ui_region_contains(op_area, inp->mouse_x, inp->mouse_y)) {
            app_note_hover_prefetch(app, cur_entry->board, op->no, ui->now_sec);
            if (!ca->opened_ctx && inp->btn_pressed[OS_MBTN_RIGHT]) {
                app_open_thread_context_menu(app, inp->mouse_x, inp->mouse_y, cat->board, op->no,
                                             op->media_url, op->media_url, op->display_fname,
                                             post_has_media(op) && !post_is_video(op), post_is_gif(op));
                ca->opened_ctx = 1;
                *ui->f.needs_redraw = 1;
            }
        }
        cy += opg.h + CL_OMIT_GAP_MIN;

        /* Classic omitted / open-thread action row */
        i32 om_r = op->omitted_posts > 0 ? op->omitted_posts : i32_max(0, op->replies - op->last_reply_count);
        i32 om_i = op->omitted_images;
        Str summary = (om_r > 0 && om_i > 0)
                          ? str_fmt(&app->frame, "%d replies and %d images omitted.", om_r, om_i)
                          : (om_r > 0 ? str_fmt(&app->frame, "%d replies omitted.", om_r)
                                      : str_fmt(&app->frame, "R: %d / I: %d", op->replies, op->images));
        i32 row_y = cy + (omit_row_h - fm12.line_height) / 2;
        i32 sw = draw_text(c, OS_FONT_REGULAR, f12, reply_indent, row_y, summary, th->muted_text);

        Str open_lbl = STR("Open Thread");
        i32 lw = os_text_width(OS_FONT_BOLD, f12, open_lbl);
        i32 lx = reply_indent + sw + CL_LINK_GAP_X;
        Rect lrect = rect_make(lx, cy, lw, omit_row_h);
        b32 lhot = chan_span_begin(c, inp, allow_in, open_lbl, lrect);
        if (lhot) {
            *ui->f.cursor = OS_CURSOR_HAND;
            if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_MIDDLE]) {
                open_th_no = op->no;
                open_th_title = op->sub.len > 0 ? op->sub : str_slice(op->teaser, 0, isize_min(VW_CAT_TITLE_SLICE, op->teaser.len));
                open_th_new_tab = inp->btn_pressed[OS_MBTN_MIDDLE];
            }
        }
        draw_text(c, OS_FONT_BOLD, f12, lx, row_y, open_lbl, lhot ? th->quotelink : th->link);
        chan_span_end(c);
        cy += omit_row_h;

        for (i32 ri = 0; ri < op->last_reply_count; ++ri) {
            Post *rp = &op->last_replies[ri];
            dctx.instance_id = (u64)rp->no * (u64)CL_INST_STRIDE + (u64)CL_INST_REPLY_TAG;
            PostGeom rpg = render_or_measure_post(&dctx, rp, reply_indent, cy, reply_max_w, 1);
            cy += rpg.h + reply_gap_v;
        }

        i32 div_y = viewport.y + ty - view_top + th_h - CL_DIVIDER_H;
        i32 div_w = i32_max(0, viewport.w - CL_DIVIDER_MARGIN_X * 2);
        draw_rect_fill(c, rect_make(viewport.x + CL_DIVIDER_MARGIN_X, div_y, div_w, CL_DIVIDER_H), th->bar_border);
    }

    canvas_pop_clip(c);
    chan_surface_end(c);
    i32 cl_sdir = (tab->scroll.target_y < tab->scroll.cur_y - 0.5f) ? -1 : 1;
    i32 cl_op_tm = i32_max(VW_CAT_THUMB_MIN, (i32)(app->tw.post_op_thumb_max * z));
    i32 cl_rp_tm = i32_max(VW_CAT_THUMB_MIN, (i32)(app->tw.post_thumb_max * z));
    chan_prefetch_classic_lookahead(app, cat, idxs, thread_y, tab->post_heights, shown,
                                    first_vis_ti, last_vis_ti, view_top, view_bot, viewport.h,
                                    cl_op_tm, cl_rp_tm, cl_sdir);
    ui_scrollbar_draw(&ui->f, sbar_rect, total_h, (f32)viewport.h, &tab->scroll);
    scroll_blit_record(app, c, tab, cur_entry, viewport, view_top,
                       scroll_blit_can_use(app, tab, cur_entry, inp, viewport), *ui->f.cursor);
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
    } else if (dctx.has_crosslink) {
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
