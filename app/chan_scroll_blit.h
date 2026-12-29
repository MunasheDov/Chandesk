/*
 * Double-buffer-aware viewport scroll-blit (memmove + dirty strip redraw).
 * Pure C11, zero OS headers, zero libc.
 */

#ifndef CHAN_SCROLL_BLIT_TYPES_GUARD
#define CHAN_SCROLL_BLIT_TYPES_GUARD

enum {
    SBLIT_SLOTS = 2,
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
    b32        valid;
} ScrollBlitSlot;

typedef struct {
    ScrollBlitSlot slots[SBLIT_SLOTS];
    i32            next_slot;
    OS_Cursor      prev_cursor;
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

static inline BASE_DRAW_HOT void scroll_blit_copy_u32(u32 *dst, const u32 *src, usize count) {
    usize i = 0;
#if defined(__SSE2__)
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
    return h;
}

static inline b32 scroll_blit_rect_eq(Rect a, Rect b) {
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

static inline b32 scroll_blit_can_use(const AppState *app, const BrowserTab *tab, const HistoryEntry *ce,
                                      const OS_Input *inp, Rect viewport) {
    if (!app || !tab || !ce || !inp) return 0;
    if (ce->kind != VIEW_THREAD && ce->kind != VIEW_CATALOG) return 0;
    if (viewport.w <= 0 || viewport.h <= 0) return 0;
    if (app->popover != POP_NONE || app->find_open || app->find_anim > 0.0f) return 0;
    if (app->hover_quote.active || app->hover_media.active || app->hover_tooltip.active) return 0;
    if (app->autoscroll.mode != AUTOSCROLL_IDLE || app->selection.state != SEL_IDLE) return 0;
    if (app->ram_treemap_open) return 0;
    if ((ce->kind == VIEW_THREAD && tab->layout_gen != 0) || tab->pending_scroll_post != 0 ||
        tab->pending_scroll_media_inst != 0 || tab->highlighted_post_no != 0) {
        return 0;
    }
    if (tab->expanded_count != 0 || tab->inline_count != 0) return 0;
    if (inp->key_count != 0 || inp->text_len != 0 || inp->exposed) return 0;
    for (i32 i = 0; i < OS_MBTN_COUNT; ++i) {
        if (inp->btn_down[i] || inp->btn_pressed[i] || inp->btn_released[i]) return 0;
    }
    if (ce->kind == VIEW_THREAD && app->scroll_blit.prev_cursor == OS_CURSOR_HAND) return 0;
    return 1;
}

static inline ScrollBlitSlot *scroll_blit_find_slot(AppState *app, const u32 *pixels) {
    for (i32 i = 0; i < SBLIT_SLOTS; ++i) {
        if (app->scroll_blit.slots[i].pixels == pixels) return &app->scroll_blit.slots[i];
    }
    return 0;
}

static inline b32 scroll_blit_try_shift(AppState *app, SwCanvas *c, const BrowserTab *tab, const HistoryEntry *ce,
                                        const OS_Input *inp, Rect content_r, i32 cur_scroll_px,
                                        Color bg_col, Rect *out_dirty_strip) {
    if (!c || !c->pixels || !out_dirty_strip) return 0;
    if (!scroll_blit_can_use(app, tab, ce, inp, content_r)) return 0;
    if (content_r.x < 0 || content_r.y < 0 ||
        content_r.x + content_r.w > c->w || content_r.y + content_r.h > c->h) {
        return 0;
    }

    u64 sig = scroll_blit_content_sig(app, tab, ce);
    i32 zoom_pct = scroll_blit_zoom_pct(app);
    ScrollBlitSlot *best = 0;
    i32 best_abs_dy = content_r.h / SBLIT_MAX_SHIFT_DIV;
    for (i32 i = 0; i < SBLIT_SLOTS; ++i) {
        ScrollBlitSlot *slot = &app->scroll_blit.slots[i];
        if (!slot->valid || !slot->pixels) continue;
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
            continue;
        }
        i32 ady = i32_abs(cur_scroll_px - slot->scroll_y_px);
        if (ady > 0 && ady < best_abs_dy) {
            best = slot;
            best_abs_dy = ady;
        }
    }
    if (!best) return 0;

    i32 dy = cur_scroll_px - best->scroll_y_px;
    PROF_BEGIN("scroll_blit_shift");
    u32 *dst_base = c->pixels;
    const u32 *src_base = best->pixels;
    usize stride = (usize)c->w;
    usize row_px = (usize)content_r.w;

    if (dy > 0) {
        i32 keep_h = content_r.h - dy;
        for (i32 r = 0; r < keep_h; ++r) {
            u32 *dst = dst_base + (usize)(content_r.y + r) * stride + (usize)content_r.x;
            const u32 *src = src_base + (usize)(content_r.y + r + dy) * stride + (usize)content_r.x;
            scroll_blit_copy_u32(dst, src, row_px);
        }
        *out_dirty_strip = rect_make(content_r.x, content_r.y + keep_h, content_r.w, dy);
    } else {
        i32 ady = -dy;
        i32 keep_h = content_r.h - ady;
        for (i32 r = keep_h - 1; r >= 0; --r) {
            u32 *dst = dst_base + (usize)(content_r.y + r + ady) * stride + (usize)content_r.x;
            const u32 *src = src_base + (usize)(content_r.y + r) * stride + (usize)content_r.x;
            scroll_blit_copy_u32(dst, src, row_px);
        }
        *out_dirty_strip = rect_make(content_r.x, content_r.y, content_r.w, ady);
    }

    draw_rect_fill(c, *out_dirty_strip, bg_col);
    PROF_END();
    return 1;
}

static inline void scroll_blit_record(AppState *app, const SwCanvas *c, const BrowserTab *tab, const HistoryEntry *ce,
                                      Rect content_r, i32 cur_scroll_px, b32 valid, OS_Cursor cur_cursor) {
    if (!app || !c || !c->pixels) return;
    app->scroll_blit.prev_cursor = cur_cursor;
    ScrollBlitSlot *slot = scroll_blit_find_slot(app, c->pixels);
    if (!slot) {
        slot = &app->scroll_blit.slots[app->scroll_blit.next_slot];
        app->scroll_blit.next_slot = (app->scroll_blit.next_slot + 1) % SBLIT_SLOTS;
    }
    slot->pixels = c->pixels;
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
    slot->valid = valid;
}

#endif /* CHAN_SCROLL_BLIT_TYPES_ONLY */
