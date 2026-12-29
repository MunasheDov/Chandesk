#pragma once

/*
 * Bidirectional Velocity-Aware Thumbnail Lookahead Prefetching (Pure C11).
 * Included by app/chan_views.c. Zero OS headers, zero JSON, zero libc.
 */

enum {
    PF_CAT_ROWS_AHEAD   = 8,
    PF_CAT_ROWS_BEHIND  = 3,
    PF_CAT_BATCH_CAP    = 128,
    PF_CAT_BG_ROWS      = 8,
    PF_VIEW_AHEAD_MUL   = 3,
    PF_VIEW_BEHIND_MUL  = 3,
    PF_VIEW_BEHIND_DIV  = 2,
    PF_TH_AHEAD_CAP     = 48,
    PF_TH_BEHIND_CAP    = 24,
    PF_TH_BATCH_CAP     = 72,
    PF_CL_BATCH_CAP     = 96,
};

static inline void chan_pf_push_post(Arena *a, ChanThumbPrefetchItem *items, i32 *count, i32 cap,
                                     const Post *p, i32 thumb_max) {
    if (!p || *count >= cap || !post_has_media(p) || p->thumb_url.len <= 0 || p->thumb_hash == 0) return;
    char *u = arena_push_raw(a, char, p->thumb_url.len + 1);
    mem_copy(u, p->thumb_url.data, (usize)p->thumb_url.len);
    u[p->thumb_url.len] = 0;
    ChanThumbPrefetchItem *it = &items[(*count)++];
    it->key_hash = p->thumb_hash;
    it->url = u;
    it->max_w = thumb_max;
    it->max_h = thumb_max;
}

static inline void chan_pf_push_cat_row(Arena *a, ChanThumbPrefetchItem *items, i32 *count, i32 cap,
                                        const CatalogData *cat, const i32 *idxs, isize shown,
                                        i32 cols, i32 row, i32 thumb_max) {
    if (row < 0) return;
    for (i32 col = 0; col < cols && *count < cap; ++col) {
        isize item_i = (isize)row * cols + col;
        if (item_i >= shown) break;
        chan_pf_push_post(a, items, count, cap, &cat->threads[idxs[item_i]], thumb_max);
    }
}

static inline void chan_prefetch_catalog_lookahead(AppState *app, const CatalogData *cat,
                                                   const i32 *idxs, isize shown, i32 cols, i32 rows,
                                                   i32 first_row, i32 last_row, i32 thumb_max,
                                                   i32 scroll_dir, b32 non_default_order) {
    if (!app || !cat || !idxs || shown <= 0 || cols <= 0 || rows <= 0) return;
    ArenaTemp tmp = arena_temp_begin(&app->frame);
    ChanThumbPrefetchItem *items = arena_push_raw(&app->frame, ChanThumbPrefetchItem, PF_CAT_BATCH_CAP);
    i32 count = 0;
    if (scroll_dir >= 0) {
        for (i32 d = 1; d <= PF_CAT_ROWS_AHEAD && last_row + d < rows; ++d) {
            chan_pf_push_cat_row(&app->frame, items, &count, PF_CAT_BATCH_CAP, cat, idxs, shown, cols, last_row + d, thumb_max);
        }
        for (i32 d = 1; d <= PF_CAT_ROWS_BEHIND && first_row - d >= 0; ++d) {
            chan_pf_push_cat_row(&app->frame, items, &count, PF_CAT_BATCH_CAP, cat, idxs, shown, cols, first_row - d, thumb_max);
        }
    } else {
        for (i32 d = 1; d <= PF_CAT_ROWS_AHEAD && first_row - d >= 0; ++d) {
            chan_pf_push_cat_row(&app->frame, items, &count, PF_CAT_BATCH_CAP, cat, idxs, shown, cols, first_row - d, thumb_max);
        }
        for (i32 d = 1; d <= PF_CAT_ROWS_BEHIND && last_row + d < rows; ++d) {
            chan_pf_push_cat_row(&app->frame, items, &count, PF_CAT_BATCH_CAP, cat, idxs, shown, cols, last_row + d, thumb_max);
        }
    }
    if (count > 0) {
        chan_image_prefetch_batch(items, count, CHAN_THUMB_URG_NEAR);
    }
    if (non_default_order) {
        i32 bg_count = 0;
        if (scroll_dir >= 0) {
            for (i32 d = PF_CAT_ROWS_AHEAD + 1; d <= PF_CAT_ROWS_AHEAD + PF_CAT_BG_ROWS && last_row + d < rows; ++d) {
                chan_pf_push_cat_row(&app->frame, items, &bg_count, PF_CAT_BATCH_CAP, cat, idxs, shown, cols, last_row + d, thumb_max);
            }
        } else {
            for (i32 d = PF_CAT_ROWS_AHEAD + 1; d <= PF_CAT_ROWS_AHEAD + PF_CAT_BG_ROWS && first_row - d >= 0; ++d) {
                chan_pf_push_cat_row(&app->frame, items, &bg_count, PF_CAT_BATCH_CAP, cat, idxs, shown, cols, first_row - d, thumb_max);
            }
        }
        if (bg_count > 0) {
            chan_image_prefetch_batch(items, bg_count, CHAN_THUMB_URG_BG);
        }
    }
    arena_temp_end(tmp);
}

static inline void chan_pf_scan_thread_fwd(Arena *a, ChanThumbPrefetchItem *items, i32 *count, i32 cap,
                                           const ThreadData *td, const i32 *post_y, const i32 *post_heights,
                                           isize start_idx, isize n, i32 max_y, i32 op_tmax, i32 rep_tmax) {
    for (isize i = start_idx; i < n && *count < cap; ++i) {
        if (post_heights[i] <= 0) continue;
        if (post_y[i] > max_y) break;
        const Post *p = &td->posts[i];
        i32 tmax = (i == 0 && post_is_op(p)) ? op_tmax : rep_tmax;
        chan_pf_push_post(a, items, count, cap, p, tmax);
    }
}

static inline void chan_pf_scan_thread_bwd(Arena *a, ChanThumbPrefetchItem *items, i32 *count, i32 cap,
                                           const ThreadData *td, const i32 *post_y, const i32 *post_heights,
                                           isize start_idx, i32 min_y, i32 op_tmax, i32 rep_tmax) {
    for (isize i = start_idx; i >= 0 && *count < cap; --i) {
        if (post_heights[i] <= 0) continue;
        if (post_y[i] + post_heights[i] < min_y) break;
        const Post *p = &td->posts[i];
        i32 tmax = (i == 0 && post_is_op(p)) ? op_tmax : rep_tmax;
        chan_pf_push_post(a, items, count, cap, p, tmax);
    }
}

static inline void chan_prefetch_thread_lookahead(AppState *app, const ThreadData *td,
                                                  const i32 *post_y, const i32 *post_heights, isize n,
                                                  isize first_vis, isize last_vis,
                                                  i32 view_top, i32 view_bot, i32 viewport_h,
                                                  i32 op_tmax, i32 rep_tmax, i32 scroll_dir) {
    if (!app || !td || !td->posts || !post_y || !post_heights || n <= 0) return;
    if (first_vis < 0 || last_vis < 0) return;
    i32 ahead_px  = viewport_h * PF_VIEW_AHEAD_MUL;
    i32 behind_px = (viewport_h * PF_VIEW_BEHIND_MUL) / PF_VIEW_BEHIND_DIV;

    ArenaTemp tmp = arena_temp_begin(&app->frame);
    ChanThumbPrefetchItem *items = arena_push_raw(&app->frame, ChanThumbPrefetchItem, PF_TH_BATCH_CAP);
    i32 count = 0;
    if (scroll_dir >= 0) {
        chan_pf_scan_thread_fwd(&app->frame, items, &count, PF_TH_AHEAD_CAP, td, post_y, post_heights,
                                last_vis + 1, n, view_bot + ahead_px, op_tmax, rep_tmax);
        chan_pf_scan_thread_bwd(&app->frame, items, &count, PF_TH_BATCH_CAP, td, post_y, post_heights,
                                first_vis - 1, view_top - behind_px, op_tmax, rep_tmax);
    } else {
        chan_pf_scan_thread_bwd(&app->frame, items, &count, PF_TH_AHEAD_CAP, td, post_y, post_heights,
                                first_vis - 1, view_top - ahead_px, op_tmax, rep_tmax);
        chan_pf_scan_thread_fwd(&app->frame, items, &count, PF_TH_BATCH_CAP, td, post_y, post_heights,
                                last_vis + 1, n, view_bot + behind_px, op_tmax, rep_tmax);
    }
    if (count > 0) {
        chan_image_prefetch_batch(items, count, CHAN_THUMB_URG_NEAR);
    }
    arena_temp_end(tmp);
}

static inline void chan_pf_push_classic_thread(Arena *a, ChanThumbPrefetchItem *items, i32 *count, i32 cap,
                                               const Post *op, i32 op_tmax, i32 rep_tmax) {
    chan_pf_push_post(a, items, count, cap, op, op_tmax);
    for (i32 ri = 0; ri < op->last_reply_count && *count < cap; ++ri) {
        chan_pf_push_post(a, items, count, cap, &op->last_replies[ri], rep_tmax);
    }
}

static inline void chan_prefetch_classic_lookahead(AppState *app, const CatalogData *cat,
                                                   const i32 *idxs, const i32 *thread_y,
                                                   const i32 *post_heights, isize shown,
                                                   isize first_vis, isize last_vis,
                                                   i32 view_top, i32 view_bot, i32 viewport_h,
                                                   i32 op_tmax, i32 rep_tmax, i32 scroll_dir) {
    if (!app || !cat || !idxs || !thread_y || !post_heights || shown <= 0) return;
    if (first_vis < 0 || last_vis < 0) return;
    i32 ahead_px  = viewport_h * PF_VIEW_AHEAD_MUL;
    i32 behind_px = (viewport_h * PF_VIEW_BEHIND_MUL) / PF_VIEW_BEHIND_DIV;

    ArenaTemp tmp = arena_temp_begin(&app->frame);
    ChanThumbPrefetchItem *items = arena_push_raw(&app->frame, ChanThumbPrefetchItem, PF_CL_BATCH_CAP);
    i32 count = 0;
    if (scroll_dir >= 0) {
        for (isize ti = last_vis + 1; ti < shown && count < PF_CL_BATCH_CAP; ++ti) {
            if (thread_y[ti] > view_bot + ahead_px) break;
            chan_pf_push_classic_thread(&app->frame, items, &count, PF_CL_BATCH_CAP, &cat->threads[idxs[ti]], op_tmax, rep_tmax);
        }
        for (isize ti = first_vis - 1; ti >= 0 && count < PF_CL_BATCH_CAP; --ti) {
            if (thread_y[ti] + post_heights[ti] < view_top - behind_px) break;
            chan_pf_push_classic_thread(&app->frame, items, &count, PF_CL_BATCH_CAP, &cat->threads[idxs[ti]], op_tmax, rep_tmax);
        }
    } else {
        for (isize ti = first_vis - 1; ti >= 0 && count < PF_CL_BATCH_CAP; --ti) {
            if (thread_y[ti] + post_heights[ti] < view_top - ahead_px) break;
            chan_pf_push_classic_thread(&app->frame, items, &count, PF_CL_BATCH_CAP, &cat->threads[idxs[ti]], op_tmax, rep_tmax);
        }
        for (isize ti = last_vis + 1; ti < shown && count < PF_CL_BATCH_CAP; ++ti) {
            if (thread_y[ti] > view_bot + behind_px) break;
            chan_pf_push_classic_thread(&app->frame, items, &count, PF_CL_BATCH_CAP, &cat->threads[idxs[ti]], op_tmax, rep_tmax);
        }
    }
    if (count > 0) {
        chan_image_prefetch_batch(items, count, CHAN_THUMB_URG_NEAR);
    }
    arena_temp_end(tmp);
}
