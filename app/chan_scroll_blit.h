/*
 * Double-buffer-aware viewport scroll-blit (memmove + dirty strip redraw).
 * Pure C11, zero OS headers, zero libc.
 */

#ifndef CHAN_SCROLL_BLIT_TYPES_GUARD
#define CHAN_SCROLL_BLIT_TYPES_GUARD

enum {
    SBLIT_SLOTS = 2,
    SBLIT_ALIGN_MASK = 15,
    SBLIT_MISS_NONE     = 0,
    SBLIT_MISS_ARGS     = 1,
    SBLIT_MISS_VIEW     = 2,
    SBLIT_MISS_EMPTY    = 3,
    SBLIT_MISS_OVERLAY  = 4,
    SBLIT_MISS_HOVER    = 5,
    SBLIT_MISS_MODE     = 6,
    SBLIT_MISS_TREEMAP  = 7,
    SBLIT_MISS_LAYOUT   = 8,
    SBLIT_MISS_EXPANDED = 9,
    SBLIT_MISS_INPUT    = 10,
    SBLIT_MISS_BUTTON   = 11,
    SBLIT_MISS_CURSOR   = 12,
    SBLIT_MISS_BOUNDS   = 13,
    SBLIT_MISS_NO_SLOT  = 14,
    SBLIT_MISS_INVALID  = 15,
    SBLIT_MISS_SIG      = 16,
    SBLIT_MISS_DY_ZERO  = 17,
    SBLIT_MISS_DY_BIG   = 18,
};

typedef struct {
    u32       *pixels;
    i32        fb_w;
    i32        fb_h;
    Rect       content_rect; /* viewport excluding scrollbar */
    i32        tab_idx;
    ViewKind   view_kind;
    i64        thread_no;
    i32        scroll_y_px;
    i32        zoom_pct;
    ThemeId    theme_id;
    i32        font_size;
    u32        font_render_mode;
    u64        content_sig;
    i32        paint_x0;
    i32        paint_x1;
    b32        valid;
    u64        chrome_sig;
    b32        chrome_valid;
    b32        chrome_had_hover;
} ScrollBlitSlot;

typedef struct {
    ScrollBlitSlot slots[SBLIT_SLOTS];
    i32            next_slot;
    OS_Cursor      prev_cursor;
    b32            had_pending_media;
    i32            last_paint_x0;
    i32            last_paint_x1;
    u32            last_miss_reason;
    i32            hit_count;
    i32            miss_count;
} ScrollBlitCache;

static inline void scroll_blit_invalidate_cache(ScrollBlitCache *sb) {
    if (!sb) return;
    for (i32 i = 0; i < SBLIT_SLOTS; ++i) {
        sb->slots[i].valid = 0;
    }
}

#endif /* CHAN_SCROLL_BLIT_TYPES_GUARD */

#if !defined(CHAN_SCROLL_BLIT_TYPES_ONLY) && !defined(CHAN_SCROLL_BLIT_FUNCS_GUARD)
#define CHAN_SCROLL_BLIT_FUNCS_GUARD

#if defined(__SSE2__)
#include <emmintrin.h>
#endif

static inline BASE_DRAW_HOT void scroll_blit_copy_u32(u32 *dst, const u32 *src, usize count, b32 use_nt) {
    usize i = 0;
#if defined(__SSE2__)
    if (use_nt) {
        while (i < count && ((((usize)(dst + i)) & (usize)SBLIT_ALIGN_MASK) != 0u)) {
            dst[i] = src[i];
            i++;
        }
        for (; i + SSE2_BURST_U32 <= count; i += SSE2_BURST_U32) {
            __m128i v0 = _mm_loadu_si128((const __m128i *)(src + i));
            __m128i v1 = _mm_loadu_si128((const __m128i *)(src + i + SSE2_LANE_U32));
            __m128i v2 = _mm_loadu_si128((const __m128i *)(src + i + SSE2_OFF_2));
            __m128i v3 = _mm_loadu_si128((const __m128i *)(src + i + SSE2_OFF_3));
            _mm_stream_si128((__m128i *)(dst + i),                  v0);
            _mm_stream_si128((__m128i *)(dst + i + SSE2_LANE_U32),  v1);
            _mm_stream_si128((__m128i *)(dst + i + SSE2_OFF_2),     v2);
            _mm_stream_si128((__m128i *)(dst + i + SSE2_OFF_3),     v3);
        }
        for (; i + SSE2_LANE_U32 <= count; i += SSE2_LANE_U32) {
            _mm_stream_si128((__m128i *)(dst + i), _mm_loadu_si128((const __m128i *)(src + i)));
        }
    } else {
        for (; i + SSE2_BURST_U32 <= count; i += SSE2_BURST_U32) {
            __m128i v0 = _mm_loadu_si128((const __m128i *)(src + i));
            __m128i v1 = _mm_loadu_si128((const __m128i *)(src + i + SSE2_LANE_U32));
            __m128i v2 = _mm_loadu_si128((const __m128i *)(src + i + SSE2_OFF_2));
            __m128i v3 = _mm_loadu_si128((const __m128i *)(src + i + SSE2_OFF_3));
            _mm_storeu_si128((__m128i *)(dst + i),                  v0);
            _mm_storeu_si128((__m128i *)(dst + i + SSE2_LANE_U32),  v1);
            _mm_storeu_si128((__m128i *)(dst + i + SSE2_OFF_2),     v2);
            _mm_storeu_si128((__m128i *)(dst + i + SSE2_OFF_3),     v3);
        }
        for (; i + SSE2_LANE_U32 <= count; i += SSE2_LANE_U32) {
            _mm_storeu_si128((__m128i *)(dst + i), _mm_loadu_si128((const __m128i *)(src + i)));
        }
    }
#else
    (void)use_nt;
#endif
    for (; i < count; ++i) dst[i] = src[i];
}

static const u64 SBLIT_FNV_OFFSET    = 14695981039346656037ULL;
static const u64 SBLIT_FNV_PRIME     = 1099511628211ULL;
static const i32 SBLIT_MAX_SHIFT_DIV = 2;
static const f32 SBLIT_PCT_SCALE     = 100.0f;
static const f32 SBLIT_HALF          = 0.5f;

static inline i32 scroll_blit_zoom_pct(const AppState *app) {
    return (i32)(app->zoom * SBLIT_PCT_SCALE + SBLIT_HALF);
}

static inline u64 scroll_blit_fnv_u64(u64 h, u64 v) {
    h ^= v;
    h *= SBLIT_FNV_PRIME;
    return h;
}

static inline u64 scroll_blit_fnv_cstr(u64 h, const char *s) {
    if (!s) return h;
    for (const u8 *p = (const u8 *)s; *p; ++p) {
        h ^= (u64)(*p);
        h *= SBLIT_FNV_PRIME;
    }
    return h;
}

static inline u64 scroll_blit_content_sig(const AppState *app, const BrowserTab *tab, const HistoryEntry *ce) {
    u64 h = SBLIT_FNV_OFFSET;
    h = scroll_blit_fnv_cstr(h, ce->board);
    h = scroll_blit_fnv_cstr(h, app->font_family);
    isize item_count = 0;
    if (ce->kind == VIEW_THREAD) {
        item_count = tab->has_thread ? tab->thread.post_count : 0;
    } else if (ce->kind == VIEW_CATALOG) {
        for (i32 i = 0; i < app->catalog_count; ++i) {
            if (str_eq(str_from_cstr(app->catalogs[i].board), str_from_cstr(ce->board))) {
                item_count = app->catalogs[i].thread_count;
                break;
            }
        }
    }
    h = scroll_blit_fnv_u64(h, (u64)item_count);
    h = scroll_blit_fnv_u64(h, (u64)tab->sort_mode);
    h = scroll_blit_fnv_u64(h, (u64)app->board_view_mode);
    h = scroll_blit_fnv_u64(h, (u64)tab->filter_box.len);
    h = scroll_blit_fnv_u64(h, (u64)tab->inline_count);
    h = scroll_blit_fnv_u64(h, (u64)tab->expanded_count);
    h = scroll_blit_fnv_u64(h, (u64)tab->spoiler_count);
    h = scroll_blit_fnv_u64(h, (u64)tab->highlighted_post_no);
    b32 copy_fb = (app->copied_code_inst != 0 && app->last_time_sec < app->copied_code_until) ? 1 : 0;
    h = scroll_blit_fnv_u64(h, (u64)copy_fb);
    return h;
}

static inline b32 scroll_blit_rect_eq(Rect a, Rect b) {
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

static inline b32 scroll_blit_has_expanded_video(const BrowserTab *tab) {
    if (!tab || tab->expanded_count <= 0) return 0;
    for (i32 i = 0; i < MAX_EXPANDED_MEDIA; ++i) {
        if (tab->expanded[i].used && tab->expanded[i].is_video) return 1;
    }
    return 0;
}

static inline b32 scroll_blit_has_anim_media(const AppState *app, const BrowserTab *tab) {
    if (tab && tab->expanded_count > 0) {
        for (i32 i = 0; i < MAX_EXPANDED_MEDIA; ++i) {
            if (tab->expanded[i].used && (tab->expanded[i].is_video || tab->expanded[i].is_gif)) return 1;
        }
    }
    if (app && tab && app->embed_count > 0) {
        for (i32 i = 0; i < MAX_EMBEDDED_LINKS; ++i) {
            const EmbeddedLink *el = &app->embeds[i];
            if (el->used && el->tab_id == tab->tab_id &&
                (el->meta.media_is_video || el->meta.media_is_gif)) {
                return 1;
            }
        }
    }
    return 0;
}

static inline u32 scroll_blit_can_use_reason(const AppState *app, const BrowserTab *tab, const HistoryEntry *ce,
                                             const OS_Input *inp, Rect viewport) {
    if (!app || !tab || !ce || !inp) return SBLIT_MISS_ARGS;
    if (ce->kind != VIEW_THREAD && ce->kind != VIEW_CATALOG) return SBLIT_MISS_VIEW;
    if (viewport.w <= 0 || viewport.h <= 0) return SBLIT_MISS_EMPTY;
    if (app->popover != POP_NONE || app->find_open || app->find_anim > 0.0f) return SBLIT_MISS_OVERLAY;
    if (app->hover_quote.active || app->hover_media.active || app->hover_yt.active || app->hover_tooltip.active) {
        return SBLIT_MISS_HOVER;
    }
    if (app->autoscroll.mode != AUTOSCROLL_IDLE || app->selection.state != SEL_IDLE) return SBLIT_MISS_MODE;
    if (app->ram_treemap_open || app->qr_open) return SBLIT_MISS_TREEMAP;
    if ((ce->kind == VIEW_THREAD && tab->layout_gen != 0) || tab->pending_scroll_post != 0 ||
        tab->pending_scroll_media_inst != 0) {
        return SBLIT_MISS_LAYOUT;
    }
    if (scroll_blit_has_anim_media(app, tab)) return SBLIT_MISS_EXPANDED;
    if (inp->text_len != 0 || inp->exposed) return SBLIT_MISS_INPUT;
    for (i32 i = 0; i < OS_MBTN_COUNT; ++i) {
        if (i == OS_MBTN_LEFT && tab->scroll.dragging_bar && !inp->btn_pressed[i] && !inp->btn_released[i]) {
            continue;
        }
        if (inp->btn_down[i] || inp->btn_pressed[i] || inp->btn_released[i]) return SBLIT_MISS_BUTTON;
    }
    if ((ce->kind == VIEW_THREAD || app->board_view_mode == BOARD_DISP_CLASSIC) &&
        app->scroll_blit.prev_cursor == OS_CURSOR_HAND) {
        return SBLIT_MISS_CURSOR;
    }
    return SBLIT_MISS_NONE;
}

static inline b32 scroll_blit_can_use(const AppState *app, const BrowserTab *tab, const HistoryEntry *ce,
                                      const OS_Input *inp, Rect viewport) {
    return scroll_blit_can_use_reason(app, tab, ce, inp, viewport) == 0u;
}

static inline ScrollBlitSlot *scroll_blit_find_slot(AppState *app, const u32 *pixels) {
    for (i32 i = 0; i < SBLIT_SLOTS; ++i) {
        if (app->scroll_blit.slots[i].pixels == pixels) return &app->scroll_blit.slots[i];
    }
    return 0;
}

static inline ScrollBlitSlot *scroll_blit_get_or_alloc_slot(AppState *app, u32 *pixels) {
    ScrollBlitSlot *slot = scroll_blit_find_slot(app, pixels);
    if (!slot) {
        slot = &app->scroll_blit.slots[app->scroll_blit.next_slot];
        app->scroll_blit.next_slot = (app->scroll_blit.next_slot + 1) % SBLIT_SLOTS;
        mem_zero(slot, sizeof(*slot));
        slot->pixels = pixels;
    }
    return slot;
}

static inline void scroll_blit_invalidate_chrome_buf(AppState *app, const SwCanvas *c) {
    if (!app || !c || !c->pixels) return;
    ScrollBlitSlot *slot = scroll_blit_find_slot(app, c->pixels);
    if (slot) slot->chrome_valid = 0;
}

static inline BASE_DRAW_HOT void scroll_blit_shift_rows(u32 *dst_base, const u32 *src_base,
                                                        usize stride, Rect content_r, i32 dy) {
    usize row_px = (usize)content_r.w;
    b32 use_nt = (dst_base != src_base);
    if (dy > 0) {
        i32 keep_h = content_r.h - dy;
        for (i32 r = 0; r < keep_h; ++r) {
            u32 *dst = dst_base + (usize)(content_r.y + r) * stride + (usize)content_r.x;
            const u32 *src = src_base + (usize)(content_r.y + r + dy) * stride + (usize)content_r.x;
            scroll_blit_copy_u32(dst, src, row_px, use_nt);
        }
    } else {
        i32 ady = -dy;
        i32 keep_h = content_r.h - ady;
        for (i32 r = keep_h - 1; r >= 0; --r) {
            u32 *dst = dst_base + (usize)(content_r.y + r + ady) * stride + (usize)content_r.x;
            const u32 *src = src_base + (usize)(content_r.y + r) * stride + (usize)content_r.x;
            scroll_blit_copy_u32(dst, src, row_px, use_nt);
        }
    }
#if defined(__SSE2__)
    if (use_nt) _mm_sfence();
#endif
}

static inline b32 scroll_blit_try_shift(AppState *app, SwCanvas *c, const BrowserTab *tab, const HistoryEntry *ce,
                                        const OS_Input *inp, Rect content_r, i32 cur_scroll_px,
                                        Color bg_col, Rect *out_dirty_strip) {
    if (!c || !c->pixels || !out_dirty_strip) return 0;
#if defined(BASE_UI_VERIFY) && BASE_UI_VERIFY
    if (c->verify) return 0;
#endif
    u32 reason = scroll_blit_can_use_reason(app, tab, ce, inp, content_r);
    if (reason != SBLIT_MISS_NONE) {
        app->scroll_blit.last_miss_reason = reason;
        app->scroll_blit.miss_count++;
        return 0;
    }
    if (content_r.x < 0 || content_r.y < 0 ||
        content_r.x + content_r.w > c->w || content_r.y + content_r.h > c->h) {
        app->scroll_blit.last_miss_reason = SBLIT_MISS_BOUNDS;
        app->scroll_blit.miss_count++;
        return 0;
    }

    u64 sig = scroll_blit_content_sig(app, tab, ce);
    i32 zoom_pct = scroll_blit_zoom_pct(app);
    ScrollBlitSlot *best = 0;
    i32 best_abs_dy = content_r.h / SBLIT_MAX_SHIFT_DIV;
    u32 slot_fail = SBLIT_MISS_NO_SLOT;
    for (i32 i = 0; i < SBLIT_SLOTS; ++i) {
        ScrollBlitSlot *slot = &app->scroll_blit.slots[i];
        if (!slot->valid || !slot->pixels) {
            if (slot_fail == SBLIT_MISS_NO_SLOT) slot_fail = SBLIT_MISS_INVALID;
            continue;
        }
        if (slot->fb_w != c->w || slot->fb_h != c->h ||
            !scroll_blit_rect_eq(slot->content_rect, content_r) ||
            slot->tab_idx != app->active_tab ||
            slot->view_kind != ce->kind ||
            slot->thread_no != ce->thread_no ||
            slot->zoom_pct != zoom_pct ||
            slot->theme_id != app->theme_id ||
            slot->font_size != app->font_size ||
            slot->font_render_mode != (u32)app->font_render_mode ||
            slot->content_sig != sig) {
            slot_fail = SBLIT_MISS_SIG;
            continue;
        }
        i32 ady = i32_abs(cur_scroll_px - slot->scroll_y_px);
        if (ady > 0 && ady < best_abs_dy) {
            best = slot;
            best_abs_dy = ady;
        } else {
            slot_fail = (ady == 0) ? SBLIT_MISS_DY_ZERO : SBLIT_MISS_DY_BIG;
        }
    }
    if (!best) {
        app->scroll_blit.last_miss_reason = slot_fail;
        app->scroll_blit.miss_count++;
        return 0;
    }
    app->scroll_blit.last_miss_reason = SBLIT_MISS_NONE;
    app->scroll_blit.hit_count++;

    i32 dy = cur_scroll_px - best->scroll_y_px;
    ScrollBlitSlot *dst_slot = scroll_blit_find_slot(app, c->pixels);
    i32 copy_x0 = content_r.x;
    i32 copy_x1 = content_r.x + content_r.w;
    if (best->paint_x1 > best->paint_x0 &&
        dst_slot && dst_slot->valid && dst_slot->fb_w == c->w && dst_slot->fb_h == c->h &&
        scroll_blit_rect_eq(dst_slot->content_rect, content_r) && dst_slot->theme_id == app->theme_id) {
        i32 lo = i32_min(best->paint_x0, dst_slot->paint_x0);
        i32 hi = i32_max(best->paint_x1, dst_slot->paint_x1);
        copy_x0 = i32_clamp(content_r.x, lo, content_r.x + content_r.w);
        copy_x1 = i32_clamp(copy_x0, hi, content_r.x + content_r.w);
    }
    Rect shift_r = rect_make(copy_x0, content_r.y, i32_max(0, copy_x1 - copy_x0), content_r.h);
    app->scroll_blit.last_paint_x0 = best->paint_x0;
    app->scroll_blit.last_paint_x1 = best->paint_x1;
    PROF_BEGIN("scroll_blit_shift");
    if (shift_r.w > 0) {
        scroll_blit_shift_rows(c->pixels, best->pixels, (usize)c->w, shift_r, dy);
    }
    if (dy > 0) {
        *out_dirty_strip = rect_make(content_r.x, content_r.y + content_r.h - dy, content_r.w, dy);
    } else {
        *out_dirty_strip = rect_make(content_r.x, content_r.y, content_r.w, -dy);
    }
    draw_rect_fill(c, *out_dirty_strip, bg_col);
    PROF_END();
    return 1;
}

static inline void scroll_blit_record_span(AppState *app, const SwCanvas *c, const BrowserTab *tab, const HistoryEntry *ce,
                                           Rect content_r, i32 cur_scroll_px, b32 valid, OS_Cursor cur_cursor,
                                           i32 paint_x0, i32 paint_x1) {
    if (!app || !c || !c->pixels) return;
    app->scroll_blit.prev_cursor = cur_cursor;
    ScrollBlitSlot *slot = scroll_blit_get_or_alloc_slot(app, c->pixels);
    slot->fb_w = c->w;
    slot->fb_h = c->h;
    slot->content_rect = content_r;
    slot->tab_idx = app->active_tab;
    slot->view_kind = ce ? ce->kind : VIEW_CATALOG;
    slot->thread_no = ce ? ce->thread_no : 0;
    slot->scroll_y_px = cur_scroll_px;
    slot->zoom_pct = scroll_blit_zoom_pct(app);
    slot->theme_id = app->theme_id;
    slot->font_size = app->font_size;
    slot->font_render_mode = (u32)app->font_render_mode;
    slot->content_sig = (tab && ce) ? scroll_blit_content_sig(app, tab, ce) : 0;
    slot->paint_x0 = i32_clamp(content_r.x, paint_x0, content_r.x + content_r.w);
    slot->paint_x1 = i32_clamp(slot->paint_x0, paint_x1, content_r.x + content_r.w);
    slot->valid = valid;
}

static inline void scroll_blit_record(AppState *app, const SwCanvas *c, const BrowserTab *tab, const HistoryEntry *ce,
                                      Rect content_r, i32 cur_scroll_px, b32 valid, OS_Cursor cur_cursor) {
    scroll_blit_record_span(app, c, tab, ce, content_r, cur_scroll_px, valid, cur_cursor,
                            content_r.x, content_r.x + content_r.w);
}

static inline u64 scroll_blit_chrome_sig(const AppState *app, const BrowserTab *tab, const HistoryEntry *ce,
                                         const SwCanvas *c, const OS_Input *inp) {
    u64 h = SBLIT_FNV_OFFSET;
    h = scroll_blit_fnv_u64(h, (u64)c->w);
    h = scroll_blit_fnv_u64(h, (u64)c->h);
    h = scroll_blit_fnv_u64(h, (u64)scroll_blit_zoom_pct(app));
    h = scroll_blit_fnv_u64(h, (u64)app->theme_id);
    h = scroll_blit_fnv_u64(h, (u64)app->font_size);
    h = scroll_blit_fnv_u64(h, (u64)app->font_render_mode);
    h = scroll_blit_fnv_cstr(h, app->font_family);
    h = scroll_blit_fnv_u64(h, (u64)app->tab_count);
    h = scroll_blit_fnv_u64(h, (u64)app->active_tab);
    h = scroll_blit_fnv_u64(h, (u64)app->popover);
    h = scroll_blit_fnv_u64(h, (u64)app->focus);
    h = scroll_blit_fnv_u64(h, (u64)app->board_view_mode);
    h = scroll_blit_fnv_u64(h, (u64)app->gallery.open);
    h = scroll_blit_fnv_u64(h, (u64)app->qr_open);
    h = scroll_blit_fnv_u64(h, (u64)app->tab_drag_state);
    h = scroll_blit_fnv_u64(h, (u64)(inp ? inp->focused : 0));
    h = scroll_blit_fnv_u64(h, (u64)os_window_is_maximized());
    h = scroll_blit_fnv_u64(h, (u64)os_window_is_fullscreen());
    h = scroll_blit_fnv_u64(h, (u64)os_window_has_custom_chrome());
    h = scroll_blit_fnv_u64(h, (u64)app->jump_box.len);
    h = scroll_blit_fnv_u64(h, (u64)app->jump_box.cursor);
    h = scroll_blit_fnv_u64(h, (u64)app->quick_boards_box.len);
    h = scroll_blit_fnv_u64(h, (u64)app->hidden_thread_count);
    if (tab && ce) {
        h = scroll_blit_fnv_cstr(h, ce->board);
        h = scroll_blit_fnv_u64(h, (u64)ce->kind);
        h = scroll_blit_fnv_u64(h, (u64)ce->thread_no);
        h = scroll_blit_fnv_u64(h, (u64)tab->history_idx);
        h = scroll_blit_fnv_u64(h, (u64)tab->history_len);
        h = scroll_blit_fnv_u64(h, (u64)tab->sort_mode);
        h = scroll_blit_fnv_u64(h, (u64)tab->fetch_state);
        h = scroll_blit_fnv_u64(h, (u64)tab->images_expanded);
        h = scroll_blit_fnv_u64(h, (u64)tab->expanded_count);
        h = scroll_blit_fnv_u64(h, (u64)tab->prefetch_images);
        h = scroll_blit_fnv_u64(h, (u64)tab->is_dead);
        if (ce->kind == VIEW_CATALOG) {
            for (i32 ci = 0; ci < app->catalog_count; ++ci) {
                if (str_eq(str_from_cstr(app->catalogs[ci].board), str_from_cstr(ce->board))) {
                    h = scroll_blit_fnv_u64(h, (u64)app->catalogs[ci].thread_count);
                    break;
                }
            }
        }
    }
    for (i32 ti = 0; ti < app->tab_count; ++ti) {
        const BrowserTab *t = &app->tabs[ti];
        h = scroll_blit_fnv_u64(h, (u64)t->tab_id);
        h = scroll_blit_fnv_u64(h, (u64)t->read_post_count);
        h = scroll_blit_fnv_u64(h, (u64)(t->has_thread ? t->thread.post_count : 0));
        h = scroll_blit_fnv_u64(h, (u64)(t->has_thread ? t->thread.unread_from_idx : 0));
        h = scroll_blit_fnv_u64(h, (u64)((t->has_thread && t->thread.post_count > 0) ? t->thread.posts[0].unique_ips : 0));
        h = scroll_blit_fnv_u64(h, (u64)t->is_dead);
    }
    return h;
}

static inline b32 scroll_blit_can_skip_chrome(AppState *app, const SwCanvas *c, const BrowserTab *tab,
                                              const HistoryEntry *ce, const OS_Input *inp,
                                              i32 chrome_h, u64 *out_sig) {
    if (!app || !c || !c->pixels || !inp) return 0;
#if defined(BASE_UI_VERIFY) && BASE_UI_VERIFY
    if (c->verify) return 0;
#endif
    u64 sig = scroll_blit_chrome_sig(app, tab, ce, c, inp);
    if (out_sig) *out_sig = sig;
    if (app->popover != POP_NONE || app->focus != FOCUS_NONE || app->tab_drag_state != TAB_DRAG_IDLE) return 0;
    if (inp->exposed || inp->key_count != 0 || inp->text_len != 0) return 0;
    if (inp->mouse_y < chrome_h) return 0;
    for (i32 i = 0; i < OS_MBTN_COUNT; ++i) {
        if (inp->btn_pressed[i] || inp->btn_released[i]) return 0;
    }
    ScrollBlitSlot *slot = scroll_blit_find_slot(app, c->pixels);
    if (!slot || !slot->chrome_valid || slot->chrome_had_hover || slot->chrome_sig != sig) return 0;
    return 1;
}

static inline void scroll_blit_record_chrome(AppState *app, const SwCanvas *c, const OS_Input *inp,
                                             i32 chrome_h, u64 sig) {
    if (!app || !c || !c->pixels) return;
    ScrollBlitSlot *slot = scroll_blit_get_or_alloc_slot(app, c->pixels);
    slot->chrome_sig = sig;
    slot->chrome_valid = 1;
    slot->chrome_had_hover = (inp && inp->mouse_y < chrome_h) ? 1 : 0;
}

#endif /* CHAN_SCROLL_BLIT_TYPES_ONLY */
