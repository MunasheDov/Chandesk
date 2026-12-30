/*
 * app/chan_ram_treemap.c — Persistent FastC-Style RAM Treemap Renderer & Animator.
 *
 * Pure C11, zero OS headers, zero libc.
 */

#include "app/chan_ram_snap.h"

/* ============================================================================
 * Arena Inner Fill, Zoom Helpers & FastC Layout / Animations
 * ============================================================================ */

static void ram_tm_draw_arena_fill(SwCanvas *c, Rect r, Color base_fill, b32 is_light,
                                   u64 used_bytes, u64 cap_bytes, u8 alpha) {
    static const f32 kSlackLightDL =  0.050f;
    static const f32 kSlackDarkDL  = -0.075f;
    static const f32 kSlackChroma  =  0.55f;
    static const f32 kEdgeLightDL  = -0.14f;
    static const f32 kEdgeDarkDL   =  0.16f;
    static const f32 kEdgeChroma   =  1.10f;

    Color slack = oklab_adjust(base_fill, is_light ? kSlackLightDL : kSlackDarkDL, kSlackChroma);
    slack.a = alpha;
    if (cap_bytes == 0 || used_bytes == 0 || r.w <= 0 || r.h <= 0) {
        draw_rect_fill(c, r, slack);
        return;
    }
    f32 frac = f32_clamp(0.0f, (f32)((f64)used_bytes / (f64)cap_bytes), 1.0f);
    i32 used_w = (i32)((f32)r.w * frac + kRamTmHalf);
    if (used_w <= 0) {
        draw_rect_fill(c, r, slack);
        return;
    }
    if (used_w > r.w) used_w = r.w;

    Color used_col = base_fill;
    used_col.a = alpha;
    i32 fill_w = (used_w < r.w) ? (used_w - 1) : used_w;
    if (fill_w > 0) {
        draw_rect_fill(c, rect_make(r.x, r.y, fill_w, r.h), used_col);
    }
    if (used_w < r.w) {
        Color edge = oklab_adjust(base_fill, is_light ? kEdgeLightDL : kEdgeDarkDL, kEdgeChroma);
        edge.a = alpha;
        draw_rect_fill(c, rect_make(r.x + used_w - 1, r.y, 1, r.h), edge);
        draw_rect_fill(c, rect_make(r.x + used_w, r.y, r.w - used_w, r.h), slack);
    }
}

static i32 ram_tm_find_node_by_id(const RamTreemapState *st, u64 id) {
    if (id == 0) return 0;
    for (i32 i = 0; i < st->node_count; ++i) {
        if (st->nodes[i].id == id) return i;
    }
    return IDX_NONE;
}

static void ram_tm_record_zoom_chain(RamTreemapState *st, i32 node_idx) {
    u64 rev[RAM_TM_CRUMB_CAP];
    i32 n = 0;
    i32 cur = node_idx;
    while (cur >= 0 && cur < st->node_count && n < RAM_TM_CRUMB_CAP) {
        rev[n++] = st->nodes[cur].id;
        cur = st->nodes[cur].parent;
    }
    st->zoom_chain_len = n;
    for (i32 i = 0; i < n; ++i) st->zoom_chain[i] = rev[n - 1 - i];
}

static i32 ram_tm_resolve_zoom_idx(RamTreemapState *st) {
    i32 idx = ram_tm_find_node_by_id(st, st->zoom_id);
    if (idx >= 0 && st->nodes[idx].is_dir) {
        ram_tm_record_zoom_chain(st, idx);
        if (st->zoom_hist_len == 0 && st->node_count > 0) {
            st->zoom_hist[0] = st->nodes[idx].id;
            st->zoom_hist_len = 1;
            st->zoom_hist_idx = 0;
        }
        return idx;
    }
    for (i32 i = st->zoom_chain_len - 1; i >= 0; --i) {
        i32 anc = ram_tm_find_node_by_id(st, st->zoom_chain[i]);
        if (anc >= 0 && st->nodes[anc].is_dir) {
            st->zoom_id = st->nodes[anc].id;
            ram_tm_record_zoom_chain(st, anc);
            if (st->zoom_hist_len == 0 && st->node_count > 0) {
                st->zoom_hist[0] = st->zoom_id;
                st->zoom_hist_len = 1;
                st->zoom_hist_idx = 0;
            }
            return anc;
        }
    }
    st->zoom_id = st->node_count > 0 ? st->nodes[0].id : 0;
    ram_tm_record_zoom_chain(st, 0);
    if (st->zoom_hist_len == 0 && st->node_count > 0) {
        st->zoom_hist[0] = st->zoom_id;
        st->zoom_hist_len = 1;
        st->zoom_hist_idx = 0;
    }
    return 0;
}

static void ram_tm_relabel_tiles(RamTreemapState *st, i32 font_px) {
    for (i32 i = 0; i < st->tile_count; ++i) {
        const TreemapTile *t = &st->tiles[i];
        st->labels[i][0] = 0;
        st->subs[i][0] = 0;
        if (t->node_index < 0 || t->node_index >= st->node_count) continue;
        const RamNodeMeta *m = &st->meta[t->node_index];
        f32 w = t->w > kRamTmGutterMin ? (t->w - 1.0f) : t->w;
        f32 h = t->h > kRamTmGutterMin ? (t->h - 1.0f) : t->h;
        u64 bytes = (u64)(t->weight + kRamTmHalfD);
        char sz[RAM_TM_SZ_CAP];
        ram_fmt_bytes(bytes, sz, (isize)sizeof(sz));

        if (m->is_dir) {
            b32 compact = (t->header_h == 0.0f);
            if (w < kRamTmLabelMinW || (compact ? h : t->header_h) < kRamTmDirLblMinH) continue;
            char full[RAM_TM_LABEL_CAP];
            if (w >= kRamTmDirFullMinW) {
                cstr_fmt(full, (isize)sizeof(full), "%s%s  \xc2\xb7  %s",
                         m->name, compact ? "/" : "", sz);
            } else {
                cstr_fmt(full, (isize)sizeof(full), "%s%s", m->name, compact ? "/" : "");
            }
            ram_fit_ellipsis(OS_FONT_BOLD, font_px, full, (i32)w - RAM_TM_TILE_LBL_PAD,
                             st->labels[i], RAM_TM_LABEL_CAP);
        } else {
            if (w >= kRamTmLabelMinW && h >= kRamTmLeafLblMinH) {
                ram_fit_ellipsis(OS_FONT_REGULAR, font_px, m->name, (i32)w - RAM_TM_TILE_LBL_PAD,
                                 st->labels[i], RAM_TM_LABEL_CAP);
            }
            if (w >= kRamTmLeafSubMinW && h >= kRamTmLeafSubMinH) {
                i32 pct = (st->root_total_weight > 0.0)
                              ? (i32)((t->weight * (f64)RAM_TM_PCT_ROUND / st->root_total_weight) + kRamTmHalfD)
                              : 0;
                if (w >= kRamTmLeafPctMinW && pct > 0) {
                    cstr_fmt(st->subs[i], RAM_TM_SUB_CAP, "%s (%d%%)", sz, pct);
                } else {
                    cstr_copy_cstr(st->subs[i], RAM_TM_SUB_CAP, sz);
                }
            }
        }
    }
}

static i32 ram_tm_find_old(const RamTreemapState *st, u64 id) {
    for (i32 i = 0; i < st->old_count; ++i) {
        if (st->old_tiles[i].id == id) return i;
    }
    return IDX_NONE;
}

static void ram_tm_rebuild_layout(RamTreemapState *st, Rect canvas, f32 scale, i32 font_px,
                                  b32 is_light, f64 now_sec, b32 allow_anim) {
    i32 zoom_idx = ram_tm_resolve_zoom_idx(st);
    TreemapConfig cfg = {0};
    cfg.header_h = (f32)ui_sc(scale, kRamTmTileHdrDp, (i32)kRamTmDirLblMinH);
    cfg.inset    = (f32)ui_sc(scale, kRamTmTileInsetDp, 2);
    cfg.min_size = (f32)ui_sc(scale, kRamTmTileMinSzDp, (i32)kRamTmLabelMinW);
    cfg.max_depth = RAM_TM_MAX_DEPTH;
    cfg.flat_files = st->flat_mode;

    TreemapTreeScratch sc = {
        .agg_weights   = st->sc_agg,
        .visit_order   = st->sc_visit,
        .order_scratch = st->sc_order,
        .items         = st->sc_items,
        .rects         = st->sc_rects,
        .work          = st->sc_work,
        .work_cap      = RAM_TM_WORK_CAP,
    };

    i32 got = treemap_layout_tree(st->nodes, st->node_count, zoom_idx,
                                  (f32)canvas.x, (f32)canvas.y, (f32)canvas.w, (f32)canvas.h,
                                  cfg, st->tiles, RAM_TM_MAX_TILES, &sc);
    st->tile_count = i32_max(0, got);
    st->root_total_weight = (zoom_idx >= 0 && zoom_idx < st->node_count) ? st->sc_agg[zoom_idx] : 0.0;

    ram_tm_relabel_tiles(st, font_px);

    b32 do_anim = allow_anim && st->layout_valid && st->old_count > 0;
    u8 old_used[RAM_TM_MAX_TILES];
    mem_zero(old_used, sizeof(old_used));

    for (i32 i = 0; i < st->tile_count; ++i) {
        const TreemapTile *t = &st->tiles[i];
        RamTileAnim *a = &st->anims[i];
        a->kind = RAM_ANIM_NONE;
        a->start_sec = now_sec;
        a->dur_sec = 0.0f;
        a->fx = t->x;
        a->fy = t->y;
        a->fw = t->w;
        a->fh = t->h;
        if (!do_anim) continue;

        i32 oi = ram_tm_find_old(st, t->id);
        if (oi >= 0) {
            old_used[oi] = 1;
            const RamOldTile *o = &st->old_tiles[oi];
            b32 moved = f32_abs(o->x - t->x) > 1.0f || f32_abs(o->y - t->y) > 1.0f ||
                        f32_abs(o->w - t->w) > 1.0f || f32_abs(o->h - t->h) > 1.0f;
            if (moved) {
                a->kind = RAM_ANIM_MOVE;
                a->dur_sec = kRamTmAnimMoveSec;
                a->fx = o->x;
                a->fy = o->y;
                a->fw = o->w;
                a->fh = o->h;
            }
        } else {
            a->kind = RAM_ANIM_GROW;
            a->dur_sec = kRamTmAnimGrowSec;
            f32 cx = t->x + t->w * kRamTmHalf;
            f32 cy = t->y + t->h * kRamTmHalf;
            f32 sw = t->w * kRamTmGrowInitScale;
            f32 sh = t->h * kRamTmGrowInitScale;
            a->fx = cx - sw * kRamTmHalf;
            a->fy = cy - sh * kRamTmHalf;
            a->fw = sw;
            a->fh = sh;
        }
    }

    st->ghost_count = 0;
    if (do_anim) {
        for (i32 i = 0; i < st->old_count && st->ghost_count < RAM_TM_GHOST_CAP; ++i) {
            if (old_used[i] || st->old_tiles[i].is_dir) continue;
            RamGhostTile *g = &st->ghosts[st->ghost_count++];
            g->x = st->old_tiles[i].x;
            g->y = st->old_tiles[i].y;
            g->w = st->old_tiles[i].w;
            g->h = st->old_tiles[i].h;
            g->color = st->old_tiles[i].color;
            g->start_sec = now_sec;
            g->dur_sec = kRamTmAnimGhostSec;
            cstr_copy_cstr(g->label, RAM_TM_LABEL_CAP, st->old_tiles[i].label);
        }
    }

    st->old_count = st->tile_count;
    for (i32 i = 0; i < st->tile_count; ++i) {
        const TreemapTile *t = &st->tiles[i];
        const RamNodeMeta *m = &st->meta[t->node_index];
        Color col;
        if (m->is_dir) {
            Color bd, hd, br;
            ram_cat_dir_colors(m->cat, t->depth, is_light, &bd, &hd, &br);
            col = (t->header_h > 0.0f) ? bd : hd;
        } else {
            col = ram_cat_leaf_color(m->cat, t->depth, is_light);
        }
        st->old_tiles[i].id = t->id;
        st->old_tiles[i].is_dir = m->is_dir;
        st->old_tiles[i].x = t->x;
        st->old_tiles[i].y = t->y;
        st->old_tiles[i].w = t->w;
        st->old_tiles[i].h = t->h;
        st->old_tiles[i].color = col;
        cstr_copy_cstr(st->old_tiles[i].label, RAM_TM_LABEL_CAP, st->labels[i]);
    }

    st->last_canvas = canvas;
    st->last_flat_mode = st->flat_mode;
    st->last_show_os = st->show_os_overhead;
    st->last_zoom_id = st->zoom_id;
    st->layout_valid = 1;
}

static f32 ram_tm_ease_out(f32 t) {
    t = f32_clamp(0.0f, t, 1.0f);
    f32 inv = 1.0f - t;
    return 1.0f - inv * inv;
}

static b32 ram_tm_step_tile(RamTreemapState *st, i32 idx, f64 now_sec,
                            f32 *ox, f32 *oy, f32 *ow, f32 *oh, f32 *out_alpha) {
    const TreemapTile *t = &st->tiles[idx];
    RamTileAnim *a = &st->anims[idx];
    *ox = t->x;
    *oy = t->y;
    *ow = t->w;
    *oh = t->h;
    *out_alpha = 1.0f;
    if (a->kind == RAM_ANIM_NONE || a->dur_sec <= 0.0f) return 0;
    f32 el = (f32)(now_sec - a->start_sec);
    if (el < 0.0f) el = 0.0f;
    if (el >= a->dur_sec) {
        a->kind = RAM_ANIM_NONE;
        return 0;
    }
    f32 frac = el / a->dur_sec;
    f32 k = ram_tm_ease_out(frac);
    *ox = a->fx + (t->x - a->fx) * k;
    *oy = a->fy + (t->y - a->fy) * k;
    *ow = a->fw + (t->w - a->fw) * k;
    *oh = a->fh + (t->h - a->fh) * k;
    if (a->kind == RAM_ANIM_GROW) *out_alpha = f32_clamp(0.0f, frac, 1.0f);
    return 1;
}

/* ============================================================================
 * Rendering: Header, Canvas, Ghosts & Readout Bar
 * ============================================================================ */

static void ram_tm_zoom_apply(RamTreemapState *st, i32 node_idx, b32 push_hist) {
    if (node_idx < 0 || node_idx >= st->node_count) return;
    if (!st->nodes[node_idx].is_dir) return;
    if (st->zoom_id == st->nodes[node_idx].id) return;
    st->zoom_id = st->nodes[node_idx].id;
    ram_tm_record_zoom_chain(st, node_idx);
    if (push_hist) {
        if (st->zoom_hist_len == 0 && st->node_count > 0) {
            st->zoom_hist[0] = st->nodes[0].id;
            st->zoom_hist_len = 1;
            st->zoom_hist_idx = 0;
        }
        st->zoom_hist_len = st->zoom_hist_idx + 1;
        if (st->zoom_hist_len >= RAM_TM_HIST_CAP) {
            for (i32 i = 1; i < RAM_TM_HIST_CAP; ++i) {
                st->zoom_hist[i - 1] = st->zoom_hist[i];
            }
            st->zoom_hist_len = RAM_TM_HIST_CAP - 1;
        }
        st->zoom_hist[st->zoom_hist_len++] = st->zoom_id;
        st->zoom_hist_idx = st->zoom_hist_len - 1;
    }
}

static void ram_tm_zoom_to(RamTreemapState *st, i32 node_idx) {
    ram_tm_zoom_apply(st, node_idx, 1);
}

static void ram_tm_zoom_up(RamTreemapState *st) {
    i32 cur = ram_tm_resolve_zoom_idx(st);
    if (cur <= 0) return;
    i32 par = st->nodes[cur].parent;
    if (par >= 0 && par < st->node_count) ram_tm_zoom_to(st, par);
}

static b32 ram_tm_go_back(RamTreemapState *st) {
    for (i32 i = st->zoom_hist_idx - 1; i >= 0; --i) {
        i32 idx = ram_tm_find_node_by_id(st, st->zoom_hist[i]);
        if (idx >= 0 && st->nodes[idx].is_dir) {
            st->zoom_hist_idx = i;
            ram_tm_zoom_apply(st, idx, 0);
            return 1;
        }
    }
    if (ram_tm_resolve_zoom_idx(st) > 0) {
        ram_tm_zoom_up(st);
        return 1;
    }
    return 0;
}

static b32 ram_tm_go_forward(RamTreemapState *st) {
    for (i32 i = st->zoom_hist_idx + 1; i < st->zoom_hist_len; ++i) {
        i32 idx = ram_tm_find_node_by_id(st, st->zoom_hist[i]);
        if (idx >= 0 && st->nodes[idx].is_dir) {
            st->zoom_hist_idx = i;
            ram_tm_zoom_apply(st, idx, 0);
            return 1;
        }
    }
    return 0;
}

static void ram_tm_draw_header(ChanUi *ui, RamTreemapState *st, Rect hdr_r, b32 allow_input,
                               b32 *out_closed, b32 *out_relayout) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, ui->app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, ui->app->tw.font_ui_sm);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    i32 pad = ui_sc(z, kRamTmPadDp, RAM_TM_PAD_MIN);

    draw_rect_fill(c, hdr_r, th->bar_bg);
    draw_rect_fill(c, rect_get_bottom(hdr_r, 1), th->bar_border);

    UiFrame hf = ui->f;
    hf.allow_input = allow_input;
    i32 bh = i32_max(RAM_TM_BTN_MIN_H, hdr_r.h - pad * 2);
    Rect row = rect_center_y(rect_pad_xy(hdr_r, pad, 0), bh);

    i32 close_w = i32_max(RAM_TM_CLOSE_MIN_W, bh);
    Rect close_r = rect_cut_right(&row, close_w);
    rect_cut_right(&row, pad);
    if (ui_button(&hf, close_r, STR("x"), f11, 1, 0, 0, 1).clicked) {
        *out_closed = 1;
        *ui->f.needs_redraw = 1;
    }

    Str os_lbl = STR("OS");
    i32 os_w = i32_max(ui_sc(z, kRamTmOsBtnWDp, RAM_TM_OS_MIN_W),
                       os_text_width(OS_FONT_REGULAR, f11, os_lbl) + pad * RAM_TM_BTN_PAD_MULT);
    Rect os_r = rect_cut_right(&row, os_w);
    rect_cut_right(&row, pad);
    if (ui_button(&hf, os_r, os_lbl, f11, 1, st->show_os_overhead, 0, 0).clicked) {
        st->show_os_overhead = !st->show_os_overhead;
        st->dirty = 1;
        *out_relayout = 1;
        *ui->f.needs_redraw = 1;
    }

    Str grp_lbl = st->flat_mode ? STR("Flat") : STR("Groups");
    i32 grp_w = i32_max(ui_sc(z, kRamTmGrpBtnWDp, RAM_TM_GROUP_MIN_W),
                        os_text_width(OS_FONT_REGULAR, f11, STR("Groups")) + pad * RAM_TM_BTN_PAD_MULT);
    Rect grp_r = rect_cut_right(&row, grp_w);
    rect_cut_right(&row, pad);
    if (ui_button(&hf, grp_r, grp_lbl, f11, 1, !st->flat_mode, 0, 0).clicked) {
        st->flat_mode = !st->flat_mode;
        *out_relayout = 1;
        *ui->f.needs_redraw = 1;
    }

    Str usage_lbl = STR("Usage bar");
    i32 usage_w = ui_sc(z, UI_CHECK_BOX_SZ, UI_CHECK_BOX_MIN) +
                  ui_sc(z, UI_CHECK_PAD_X, UI_CHECK_INS_MIN) * 2 +
                  ui_sc(z, UI_CHECK_GAP, UI_CHECK_GAP_MIN) +
                  os_text_width(OS_FONT_REGULAR, f11, usage_lbl) + pad;
    Rect usage_r = rect_cut_right(&row, usage_w);
    rect_cut_right(&row, pad);
    if (ui_checkbox(&hf, usage_r, usage_lbl, f11, !st->hide_usage)) {
        st->hide_usage = !st->hide_usage;
        *ui->f.needs_redraw = 1;
    }

    i32 up_w = i32_max(RAM_TM_BTN_MIN_W, bh);
    Rect up_r = rect_cut_left(&row, up_w);
    rect_cut_left(&row, pad * 2);
    i32 zoom_idx = ram_tm_resolve_zoom_idx(st);
    b32 can_up = (zoom_idx > 0);
    if (ui_button(&hf, up_r, STR("\xe2\x86\x91"), f11, can_up, 0, 0, 1).clicked && can_up) {
        ram_tm_zoom_up(st);
        *out_relayout = 1;
        *ui->f.needs_redraw = 1;
    }

    rect_cut_right(&row, pad);
    Rect crumb_r = rect_make(row.x, hdr_r.y, row.w, hdr_r.h);
    i32 ty = hdr_r.y + (hdr_r.h - fm12.line_height) / 2;
    canvas_push_clip(c, crumb_r);
    for (i32 ci = 0; ci < st->zoom_chain_len && crumb_r.w > 0; ++ci) {
        i32 ni = ram_tm_find_node_by_id(st, st->zoom_chain[ci]);
        if (ni < 0) continue;
        if (ci > 0) {
            i32 sw = draw_text(c, OS_FONT_REGULAR, f12, crumb_r.x, ty, STR(" / "), th->muted_text);
            rect_cut_left(&crumb_r, sw);
        }
        b32 is_last = (ci == st->zoom_chain_len - 1);
        Str cname = str_from_cstr(st->meta[ni].name);
        if (is_last) {
            i32 cw = draw_text(c, OS_FONT_BOLD, f12, crumb_r.x, ty, cname, th->text);
            rect_cut_left(&crumb_r, cw);
        } else {
            UiFrame cr_f = ui->f;
            cr_f.allow_input = allow_input;
            i32 cw = 0;
            if (ui_link_text(&cr_f, crumb_r.x, ty, f12, cname, th->muted_text, th->quotelink, 0, &cw)) {
                ram_tm_zoom_to(st, ni);
                *out_relayout = 1;
                *ui->f.needs_redraw = 1;
            }
            rect_cut_left(&crumb_r, cw);
        }
    }
    canvas_pop_clip(c);
}

static void ram_tm_draw_canvas(ChanUi *ui, RamTreemapState *st, Rect cv, b32 is_light,
                               b32 allow_input, b32 *out_relayout, b32 *out_animating) {
    static const f32 kDirHoverLightDL  = -0.055f, kDirHoverDarkDL  =  0.080f, kDirHoverC  = 1.25f;
    static const f32 kBdrHoverLightDL  = -0.140f, kBdrHoverDarkDL  =  0.160f, kBdrHoverC  = 1.30f;
    static const f32 kLeafHoverLightDL = -0.060f, kLeafHoverDarkDL =  0.090f, kLeafHoverC = 1.18f;
    static const f32 kLeafEdgeLightDL  = -0.240f, kLeafEdgeDarkDL  =  0.240f, kLeafEdgeC  = 1.10f;
    static const f32 kSelLerp          =  0.85f;

    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, ui->app->tw.font_ui_xs);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);

    b32 cv_hot = chan_treemap_canvas_begin(c, inp, allow_input, cv);
    draw_rect_fill(c, cv, th->input_bg);

    i32 hover_tile = IDX_NONE;
    if (cv_hot) {
        for (i32 i = st->tile_count - 1; i >= 0; --i) {
            const TreemapTile *t = &st->tiles[i];
            if ((f32)inp->mouse_x >= t->x && (f32)inp->mouse_x < t->x + t->w &&
                (f32)inp->mouse_y >= t->y && (f32)inp->mouse_y < t->y + t->h) {
                hover_tile = i;
                break;
            }
        }
    }
    st->hover_id = (hover_tile >= 0) ? st->tiles[hover_tile].id : 0;

    if (hover_tile >= 0) {
        const TreemapTile *ht = &st->tiles[hover_tile];
        b32 can_zoom = ht->is_dir && (ht->header_h == 0.0f || (f32)inp->mouse_y < ht->y + ht->header_h);
        if (can_zoom) *ui->f.cursor = OS_CURSOR_HAND;
        if (inp->btn_pressed[OS_MBTN_LEFT]) {
            if (can_zoom) {
                ram_tm_zoom_to(st, ht->node_index);
                *out_relayout = 1;
            } else {
                st->selected_id = ht->id;
            }
            *ui->f.needs_redraw = 1;
        }
    }

    canvas_push_clip(c, cv);
    if (st->tile_count == 0) {
        draw_text(c, OS_FONT_REGULAR, f11, cv.x + RAM_TM_EMPTY_PAD, cv.y + RAM_TM_EMPTY_PAD,
                  STR("No tracked memory in this view"), th->muted_text);
    }

    for (i32 i = 0; i < st->tile_count; ++i) {
        const TreemapTile *t = &st->tiles[i];
        f32 x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f, alpha_f = 1.0f;
        if (ram_tm_step_tile(st, i, ui->now_sec, &x, &y, &w, &h, &alpha_f)) *out_animating = 1;
        if (w < 1.0f || h < 1.0f) continue;
        if (t->node_index < 0 || t->node_index >= st->node_count) continue;
        const RamNodeMeta *m = &st->meta[t->node_index];

        f32 iw_f = w > kRamTmGutterMin ? (w - 1.0f) : w;
        f32 ih_f = h > kRamTmGutterMin ? (h - 1.0f) : h;
        i32 ix = (i32)(x + kRamTmHalf);
        i32 iy = (i32)(y + kRamTmHalf);
        i32 iw = i32_max(1, (i32)(iw_f + kRamTmHalf));
        i32 ih = i32_max(1, (i32)(ih_f + kRamTmHalf));
        u8 alpha = (u8)((f32)RGBA_MAX * alpha_f + kRamTmHalf);
        b32 is_hover = (st->hover_id != 0 && t->id == st->hover_id);
        b32 is_sel = (st->selected_id != 0 && t->id == st->selected_id);

        if (m->is_dir) {
            Color body, hdr, border;
            ram_cat_dir_colors(m->cat, t->depth, is_light, &body, &hdr, &border);
            if (is_hover) {
                hdr = oklab_adjust(hdr, is_light ? kDirHoverLightDL : kDirHoverDarkDL, kDirHoverC);
                border = oklab_adjust(border, is_light ? kBdrHoverLightDL : kBdrHoverDarkDL, kBdrHoverC);
            }
            if (is_sel) border = oklab_lerp(border, th->quotelink, kSelLerp);
            body.a = alpha;
            hdr.a = alpha;
            border.a = alpha;

            draw_rect_fill(c, rect_make(ix, iy, iw, ih), border);
            if (iw > 2 && ih > 2) {
                draw_rect_fill(c, rect_make(ix + 1, iy + 1, iw - 2, ih - 2),
                               t->header_h > 0.0f ? body : hdr);
            }
            if (t->header_h == 0.0f && iw >= RAM_TM_COMPACT_MIN_W && ih >= RAM_TM_COMPACT_MIN_H) {
                i32 tw = i32_max(2, (i32)f32_min(kRamTmCompactTabW, (f32)iw * kRamTmCompactTabWF));
                i32 th_b = i32_max(2, (i32)f32_min(kRamTmCompactTabH, (f32)ih * kRamTmCompactTabHF));
                Color tab_c = th->muted_text;
                tab_c.a = alpha;
                draw_rect_fill(c, rect_make(ix, iy, tw, th_b), tab_c);
            }
            i32 hh = (i32)(t->header_h + kRamTmHalf);
            if (hh >= RAM_TM_TILE_HDR_MIN_H && iw > 2 && ih > hh + 1) {
                draw_rect_fill(c, rect_make(ix + 1, iy + 1, iw - 2, hh - 1), hdr);
                draw_rect_fill(c, rect_make(ix + 1, iy + hh, iw - 2, 1), border);
            }
            if (is_sel && alpha_f > kRamTmAlphaLabelMin) {
                draw_rect_outline(c, rect_make(ix, iy, iw, ih), th->quotelink, 2);
            }
        } else {
            Color fill = ram_cat_leaf_color(m->cat, t->depth, is_light);
            if (is_hover) fill = oklab_adjust(fill, is_light ? kLeafHoverLightDL : kLeafHoverDarkDL, kLeafHoverC);
            if (!st->hide_usage && m->has_used && m->bytes_cap > 0) {
                ram_tm_draw_arena_fill(c, rect_make(ix, iy, iw, ih), fill, is_light,
                                       m->bytes_used, m->bytes_cap, alpha);
            } else {
                fill.a = alpha;
                draw_rect_fill(c, rect_make(ix, iy, iw, ih), fill);
            }
            if (is_sel || is_hover) {
                Color edge = is_sel
                                 ? th->quotelink
                                 : oklab_adjust(fill, is_light ? kLeafEdgeLightDL : kLeafEdgeDarkDL, kLeafEdgeC);
                edge.a = alpha;
                draw_rect_outline(c, rect_make(ix, iy, iw, ih), edge, 1);
            }
        }

        if (alpha_f <= kRamTmAlphaLabelMin) continue;
        if (m->is_dir) {
            i32 lbl_h = (t->header_h > 0.0f) ? i32_min((i32)t->header_h, ih) : ih;
            if (lbl_h >= (i32)kRamTmDirLblMinH && iw >= (i32)kRamTmLabelMinW && st->labels[i][0]) {
                canvas_push_clip(c, rect_make(ix + RAM_TM_TILE_CLIP_X, iy + 1,
                                              i32_max(0, iw - RAM_TM_TILE_CLIP_W), i32_max(0, lbl_h - 2)));
                i32 ty = iy + i32_max(1, (lbl_h - fm11.line_height) / 2);
                draw_text(c, OS_FONT_BOLD, f11, ix + RAM_TM_TILE_PAD_X, ty,
                          str_from_cstr(st->labels[i]), th->text);
                canvas_pop_clip(c);
            }
        } else if (ih >= (i32)kRamTmLeafLblMinH && st->labels[i][0]) {
            canvas_push_clip(c, rect_make(ix + RAM_TM_TILE_CLIP_X, iy + 1,
                                          i32_max(0, iw - RAM_TM_TILE_CLIP_W), i32_max(0, ih - 2)));
            i32 ty = (ih >= RAM_TM_TILE_TALL_H) ? (iy + RAM_TM_TILE_TOP_Y) : (iy + 2);
            draw_text(c, OS_FONT_REGULAR, f11, ix + RAM_TM_TILE_PAD_X, ty,
                      str_from_cstr(st->labels[i]), th->text);
            if (ih >= (i32)kRamTmLeafSubMinH && st->subs[i][0]) {
                draw_text(c, OS_FONT_REGULAR, f11, ix + RAM_TM_TILE_PAD_X, ty + fm11.line_height + 2,
                          str_from_cstr(st->subs[i]), is_hover ? th->text : th->muted_text);
            }
            canvas_pop_clip(c);
        }
    }

    i32 live_ghosts = 0;
    for (i32 i = 0; i < st->ghost_count; ++i) {
        RamGhostTile *g = &st->ghosts[i];
        f32 el = (f32)(ui->now_sec - g->start_sec);
        if (el < 0.0f) el = 0.0f;
        if (g->dur_sec <= 0.0f || el >= g->dur_sec) continue;
        *out_animating = 1;
        f32 k = f32_clamp(0.0f, el / g->dur_sec, 1.0f);
        f32 shrink = 1.0f - kRamTmGhostShrink * k;
        f32 cx = g->x + g->w * kRamTmHalf;
        f32 cy = g->y + g->h * kRamTmHalf;
        f32 gw = g->w * shrink;
        f32 gh = g->h * shrink;
        Color col = g->color;
        col.a = (u8)((f32)col.a * (1.0f - k));
        draw_rect_fill(c, rect_make((i32)(cx - gw * kRamTmHalf), (i32)(cy - gh * kRamTmHalf),
                                    i32_max(1, (i32)gw), i32_max(1, (i32)gh)), col);
        if (live_ghosts != i) st->ghosts[live_ghosts] = *g;
        live_ghosts++;
    }
    st->ghost_count = live_ghosts;
    canvas_pop_clip(c);
    chan_treemap_canvas_end(c);
}

static void ram_tm_build_node_path(const RamTreemapState *st, i32 idx, char *out, isize cap) {
    i32 chain[RAM_TM_CRUMB_CAP];
    i32 n = 0;
    i32 cur = idx;
    while (cur > 0 && cur < st->node_count && n < RAM_TM_CRUMB_CAP) {
        chain[n++] = cur;
        cur = st->nodes[cur].parent;
    }
    out[0] = 0;
    StrBuf sb = sb_from_buf(out, cap);
    for (i32 i = n - 1; i >= 0; --i) {
        if (i < n - 1) sb_cstr(&sb, " / ");
        sb_cstr(&sb, st->meta[chain[i]].name);
    }
}

static void ram_tm_draw_readout(ChanUi *ui, const RamTreemapState *st, Rect foot_r) {
    SwCanvas *c = ui->f.c;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    i32 f11 = ui_font_px(z, ui->app->tw.font_ui_xs);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    i32 pad = ui_sc(z, kRamTmPadDp, RAM_TM_PAD_MIN) * 2;
    i32 ty = foot_r.y + (foot_r.h - fm11.line_height) / 2;

    draw_rect_fill(c, foot_r, th->bar_bg);
    draw_rect_fill(c, rect_get_top(foot_r, 1), th->bar_border);

    Rect row = rect_pad_xy(foot_r, pad, 0);
    char tr_s[RAM_TM_SZ_CAP], rss_s[RAM_TM_SZ_CAP], right_buf[RAM_TM_RIGHT_CAP];
    ram_fmt_bytes(st->tracked_bytes, tr_s, (isize)sizeof(tr_s));
    ram_fmt_bytes(st->rss_bytes, rss_s, (isize)sizeof(rss_s));
    cstr_fmt(right_buf, (isize)sizeof(right_buf), "Tracked %s / RSS %s", tr_s, rss_s);
    Str right_str = str_from_cstr(right_buf);
    i32 rw = os_text_width(OS_FONT_REGULAR, f11, right_str);
    Rect right_r = rect_cut_right(&row, rw);
    rect_cut_right(&row, pad);
    draw_text(c, OS_FONT_REGULAR, f11, right_r.x, ty, right_str, th->muted_text);

    u64 focus_id = st->hover_id ? st->hover_id : st->selected_id;
    i32 fi = focus_id ? ram_tm_find_node_by_id(st, focus_id) : IDX_NONE;
    char left_buf[RAM_TM_READOUT_CAP];
    left_buf[0] = 0;

    if (fi > 0 && fi < st->node_count) {
        const RamNodeMeta *m = &st->meta[fi];
        char pbuf[RAM_TM_PATH_CAP], cap_s[RAM_TM_SZ_CAP], used_s[RAM_TM_SZ_CAP];
        ram_tm_build_node_path(st, fi, pbuf, (isize)sizeof(pbuf));
        u64 node_bytes = (u64)(st->sc_agg[fi] > 0.0 ? (st->sc_agg[fi] + kRamTmHalfD) : (f64)m->bytes_cap);
        ram_fmt_bytes(node_bytes, cap_s, (isize)sizeof(cap_s));
        f64 pct = (st->root_total_weight > 0.0)
                      ? ((f64)node_bytes * (f64)RAM_TM_PCT_ROUND / st->root_total_weight)
                      : 0.0;
        if (!m->is_dir && m->has_used && m->bytes_cap > 0) {
            ram_fmt_bytes(m->bytes_used, used_s, (isize)sizeof(used_s));
            i32 upct = (i32)(((f64)m->bytes_used * (f64)RAM_TM_PCT_ROUND / (f64)m->bytes_cap) + kRamTmHalfD);
            if (m->detail[0]) {
                cstr_fmt(left_buf, (isize)sizeof(left_buf), "%s  \xc2\xb7  %s / %s (%d%% used)  \xc2\xb7  %s",
                         pbuf, used_s, cap_s, upct, m->detail);
            } else {
                cstr_fmt(left_buf, (isize)sizeof(left_buf), "%s  \xc2\xb7  %s / %s (%d%% used, %.1f%%)",
                         pbuf, used_s, cap_s, upct, pct);
            }
        } else if (m->detail[0]) {
            cstr_fmt(left_buf, (isize)sizeof(left_buf), "%s  \xc2\xb7  %s (%.1f%%)  \xc2\xb7  %s",
                     pbuf, cap_s, pct, m->detail);
        } else {
            cstr_fmt(left_buf, (isize)sizeof(left_buf), "%s  \xc2\xb7  %s (%.1f%%)", pbuf, cap_s, pct);
        }
    } else {
        i32 leaf_cnt = 0;
        for (i32 i = 1; i < st->node_count; ++i) {
            if (!st->nodes[i].is_dir) leaf_cnt++;
        }
        cstr_fmt(left_buf, (isize)sizeof(left_buf), "%s  \xc2\xb7  %d items",
                 st->show_os_overhead ? "Showing tracked + OS overhead" : "Showing tracked app RAM (OS off)",
                 leaf_cnt);
    }

    char fitted[RAM_TM_READOUT_CAP];
    ram_fit_ellipsis(OS_FONT_REGULAR, f11, left_buf, i32_max(0, row.w), fitted, (isize)sizeof(fitted));
    draw_text(c, OS_FONT_REGULAR, f11, row.x, ty, str_from_cstr(fitted), th->text);
}

/* ============================================================================
 * Public API
 * ============================================================================ */

void ram_treemap_shutdown(AppState *app) {
    if (!app) return;
    if (app->ram_treemap) {
        os_mem_free(app->ram_treemap);
        app->ram_treemap = 0;
    }
    app->ram_treemap_open = 0;
}

void ram_treemap_toggle(AppState *app, f64 now_sec) {
    if (!app) return;
    app->ram_treemap_open = !app->ram_treemap_open;
    if (app->ram_treemap_open) {
        if (!app->ram_treemap) {
            app->ram_treemap = (RamTreemapState *)os_mem_calloc(1, sizeof(RamTreemapState));
        }
        if (app->ram_treemap) {
            app->ram_treemap->dirty = 1;
            app->ram_treemap->layout_valid = 0;
            app->ram_treemap->old_count = 0;
            app->ram_treemap->ghost_count = 0;
            app->ram_treemap->last_snapshot_sec = now_sec - kRamTmRefreshSec;
        }
    }
}

void ram_treemap_mark_dirty(AppState *app) {
    if (app && app->ram_treemap) app->ram_treemap->dirty = 1;
}

f64 ram_treemap_next_refresh_sec(const AppState *app) {
    if (!app || !app->ram_treemap_open || !app->ram_treemap) return 0.0;
    return app->ram_treemap->last_snapshot_sec + kRamTmRefreshSec;
}

f64 app_ram_treemap_next_refresh_sec(const AppState *app) {
    return ram_treemap_next_refresh_sec(app);
}

Rect ram_treemap_panel_rect(const AppState *app, i32 win_w, i32 win_h, i32 status_h) {
    if (!app || !app->ram_treemap_open || win_w <= 0 || win_h <= 0) return rect_make(0, 0, 0, 0);
    f32 z = app->zoom > 0.0f ? app->zoom : 1.0f;
    i32 margin = ui_sc(z, kRamTmMarginDp, RAM_TM_MARGIN_MIN);
    i32 max_w = i32_min((i32)((f32)win_w * kRamTmWinWFrac), ui_sc(z, kRamTmMaxWDp, RAM_TM_MAX_W_MIN));
    i32 max_h = i32_min((i32)((f32)win_h * kRamTmWinHFrac), ui_sc(z, kRamTmMaxHDp, RAM_TM_MAX_H_MIN));
    i32 avail_w = i32_max(1, win_w - margin * 2);
    i32 avail_h = i32_max(1, win_h - status_h - margin * 2);
    i32 w = i32_min(avail_w, i32_min(max_w, ui_sc(z, kRamTmDefWDp, RAM_TM_MIN_W)));
    i32 h = i32_min(avail_h, i32_min(max_h, ui_sc(z, kRamTmDefHDp, RAM_TM_MIN_H)));
    i32 x = i32_max(margin, win_w - w - margin);
    i32 y = i32_max(margin, win_h - status_h - h - margin);
    return rect_make(x, y, w, h);
}

void draw_ram_treemap_panel(ChanUi *ui, const ChromeAnchors *ca) {
    AppState *app = ui->app;
    if (!app || !app->ram_treemap_open) return;
    if (!app->ram_treemap) {
        app->ram_treemap = (RamTreemapState *)os_mem_calloc(1, sizeof(RamTreemapState));
        if (!app->ram_treemap) return;
        app->ram_treemap->dirty = 1;
    }
    RamTreemapState *st = app->ram_treemap;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    b32 is_light = (app->theme_id != THEME_TOMORROW);
    b32 allow_input = (app->popover == POP_NONE);

    Rect pr = (ca->ram_tm_rect.w > 0 && ca->ram_tm_rect.h > 0)
                  ? ca->ram_tm_rect
                  : ram_treemap_panel_rect(app, c->w, c->h, ca->status_h);
    if (pr.w <= 0 || pr.h <= 0) return;

    i32 hdr_h = ui_sc(z, kRamTmHdrHDp, RAM_TM_HDR_MIN_H);
    i32 foot_h = ui_sc(z, kRamTmFootHDp, RAM_TM_FOOT_MIN_H);
    i32 pad = ui_sc(z, kRamTmPadDp, RAM_TM_PAD_MIN);
    Rect inner = rect_pad(pr, 1);
    Rect hdr_r = rect_cut_top(&inner, hdr_h);
    Rect foot_r = rect_cut_bottom(&inner, foot_h);
    Rect cv_r = rect_pad(inner, pad);
    if (cv_r.w < 1) cv_r.w = 1;
    if (cv_r.h < 1) cv_r.h = 1;

    b32 need_snap = st->dirty || !st->layout_valid || (ui->now_sec - st->last_snapshot_sec >= kRamTmRefreshSec);
    if (need_snap) ram_tm_snapshot(st, app, ui->now_sec);

    b32 relayout = 0;
    if (allow_input && ui_region_contains(pr, inp->mouse_x, inp->mouse_y)) {
        if (inp->btn_pressed[OS_MBTN_BACK]) {
            if (ram_tm_go_back(st)) {
                relayout = 1;
                *ui->f.needs_redraw = 1;
            }
        } else if (inp->btn_pressed[OS_MBTN_FWD]) {
            if (ram_tm_go_forward(st)) {
                relayout = 1;
                *ui->f.needs_redraw = 1;
            }
        }
    }

    b32 geom_changed = (cv_r.x != st->last_canvas.x || cv_r.y != st->last_canvas.y ||
                        cv_r.w != st->last_canvas.w || cv_r.h != st->last_canvas.h);
    b32 mode_changed = (st->flat_mode != st->last_flat_mode ||
                        st->show_os_overhead != st->last_show_os ||
                        st->zoom_id != st->last_zoom_id ||
                        (i32)app->theme_id != st->last_theme_id);
    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);

    if (need_snap || geom_changed || mode_changed || relayout || !st->layout_valid) {
        b32 allow_anim = !geom_changed && st->layout_valid;
        st->last_theme_id = (i32)app->theme_id;
        ram_tm_rebuild_layout(st, cv_r, z, f11, is_light, ui->now_sec, allow_anim);
    }

    chan_surface_begin(c, CHAN_WT_POPOVER, STR("ram_treemap"), pr, UI_WF_NONE);
    i32 sh = ui_sc(z, kRamTmShadowDp, 2);
    draw_rect_fill(c, rect_make(pr.x + sh, pr.y + sh, pr.w, pr.h), rgba(0, 0, 0, RAM_TM_SHADOW_ALPHA));
    draw_rect_fill(c, pr, th->reply_bg);
    draw_rect_outline(c, pr, th->bar_border, 1);

    b32 closed = 0;
    b32 hdr_relayout = 0;
    ram_tm_draw_header(ui, st, hdr_r, allow_input, &closed, &hdr_relayout);
    if (closed) {
        app->ram_treemap_open = 0;
        chan_surface_end(c);
        return;
    }
    if (hdr_relayout) {
        if (st->dirty) ram_tm_snapshot(st, app, ui->now_sec);
        ram_tm_rebuild_layout(st, cv_r, z, f11, is_light, ui->now_sec, 1);
    }

    b32 canvas_relayout = 0;
    b32 animating = 0;
    ram_tm_draw_canvas(ui, st, cv_r, is_light, allow_input, &canvas_relayout, &animating);
    if (canvas_relayout) {
        ram_tm_rebuild_layout(st, cv_r, z, f11, is_light, ui->now_sec, 1);
        animating = 1;
    }
    ram_tm_draw_readout(ui, st, foot_r);
    chan_surface_end(c);

    if (animating) *ui->f.needs_redraw = 1;
}
