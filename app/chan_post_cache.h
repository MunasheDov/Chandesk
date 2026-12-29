/*
 * Core Helper: Visible-Post CommentLayout Cache & Fast ASCII Width Helpers (Pure C11).
 * Zero OS headers, zero JSON, zero libc.
 */

#ifndef CHAN_POST_CACHE_H
#define CHAN_POST_CACHE_H

#include "app/chan_internal.h"

enum {
    POST_LAY_CACHE_CAP     = 64,
    POST_LAY_MAX_RUNS      = 256,
    POST_LAY_MAX_CODE_BOX  = 16,
    POST_FP_ROUND_26_6     = 32,
    POST_FP_SHIFT_26_6   = 6,
    POST_DECIMAL_BASE    = 10,
    POST_HASH_MIX_SHL    = 6,
    POST_HASH_MIX_SHR    = 2,
    POST_HASH_MIX_SHIFT  = 17,
};

#define POST_HASH_GOLDEN 0x9e3779b97f4a7c15ULL

typedef struct {
    b32        valid;
    i64        post_no;
    u64        instance_id;
    i32        com_max_w;
    i32        text_px;
    b32        is_preview;
    u64        state_sig;
    isize        run_count;
    isize        code_box_count;
    i32          natural_w;
    i32          total_h;
    CommentRun   runs[POST_LAY_MAX_RUNS];
    CodeBlockBox code_boxes[POST_LAY_MAX_CODE_BOX];
} PostLayoutCacheEntry;

static PostLayoutCacheEntry g_post_lay_cache[POST_LAY_CACHE_CAP];

static u64 post_lay_hash_mix(u64 h, u64 v) {
    h ^= v + POST_HASH_GOLDEN + (h << POST_HASH_MIX_SHL) + (h >> POST_HASH_MIX_SHR);
    return h;
}

static u64 post_lay_state_sig(const AppState *app, const Post *p, const BrowserTab *tab) {
    u64 h = post_lay_hash_mix(0, (u64)app->font_family);
    h = post_lay_hash_mix(h, (u64)p->token_count);
    h = post_lay_hash_mix(h, (u64)p->code_block_count);
    h = post_lay_hash_mix(h, (u64)(usize)p->tokens);
    if (tab) {
        h = post_lay_hash_mix(h, (u64)tab->inline_count);
        h = post_lay_hash_mix(h, (u64)tab->spoiler_count);
    }
    return h;
}

static CommentLayout post_layout_comment_cached(Arena *a, const AppState *app, const Post *p,
                                                i32 com_max_w, i32 text_px,
                                                const BrowserTab *tab, u64 instance_id,
                                                b32 is_preview) {
    if (!p || p->token_count <= 0) return (CommentLayout){0};

    u64 state_sig = post_lay_state_sig(app, p, tab);
    u64 key_h = post_lay_hash_mix((u64)p->no, instance_id);
    key_h = post_lay_hash_mix(key_h, (u64)(u32)com_max_w);
    key_h = post_lay_hash_mix(key_h, (u64)(u32)text_px);
    key_h ^= (key_h >> POST_HASH_MIX_SHIFT);
    PostLayoutCacheEntry *e = &g_post_lay_cache[key_h & (POST_LAY_CACHE_CAP - 1)];

    if (e->valid &&
        e->post_no == p->no &&
        e->instance_id == instance_id &&
        e->com_max_w == com_max_w &&
        e->text_px == text_px &&
        e->is_preview == is_preview &&
        e->state_sig == state_sig) {
        return (CommentLayout){ e->runs, e->run_count, e->code_boxes, e->code_box_count, e->natural_w, e->total_h };
    }

    CommentLayout cl = layout_comment_tokens(a, app, p, com_max_w, text_px,
                                             tab, instance_id, is_preview);
    if (cl.run_count <= POST_LAY_MAX_RUNS && cl.code_box_count <= POST_LAY_MAX_CODE_BOX) {
        e->valid          = 1;
        e->post_no        = p->no;
        e->instance_id    = instance_id;
        e->com_max_w      = com_max_w;
        e->text_px        = text_px;
        e->is_preview     = is_preview;
        e->state_sig      = state_sig;
        e->run_count      = cl.run_count;
        e->code_box_count = cl.code_box_count;
        e->natural_w      = cl.natural_w;
        e->total_h        = cl.total_h;
        for (isize i = 0; i < cl.run_count; ++i) {
            e->runs[i] = cl.runs[i];
        }
        for (isize i = 0; i < cl.code_box_count; ++i) {
            e->code_boxes[i] = cl.code_boxes[i];
        }
    }
    return cl;
}

static i32 post_count_digits(i64 num) {
    if (num == 0) return 1;
    i32 d = 0;
    u64 v = (num < 0) ? (u64)(-(num + 1)) + 1 : (u64)num;
    if (num < 0) d = 1;
    while (v > 0) {
        ++d;
        v /= POST_DECIMAL_BASE;
    }
    return d;
}

static i32 post_digits_width(OS_FontStyle st, i32 px, i64 num) {
    i32 digits = post_count_digits(num);
    const OS_FontPage *pg = os_font_page(st, px);
    if (pg && pg->ascii_adv_26_6['0' - ASCII_SPACE] > 0) {
        i32 adv = (i32)pg->ascii_adv_26_6['0' - ASCII_SPACE];
        return (digits * adv + POST_FP_ROUND_26_6) >> POST_FP_SHIFT_26_6;
    }
    return os_text_width(st, px, STR("0")) * digits;
}

static i32 post_backlink_width(OS_FontStyle st, i32 px, i64 target_no) {
    i32 digits = post_count_digits(target_no);
    const OS_FontPage *pg = os_font_page(st, px);
    if (pg &&
        pg->ascii_adv_26_6['>' - ASCII_SPACE] > 0 &&
        pg->ascii_adv_26_6['0' - ASCII_SPACE] > 0) {
        i32 gt_adv  = (i32)pg->ascii_adv_26_6['>' - ASCII_SPACE];
        i32 dig_adv = (i32)pg->ascii_adv_26_6['0' - ASCII_SPACE];
        return (gt_adv * 2 + dig_adv * digits + POST_FP_ROUND_26_6) >> POST_FP_SHIFT_26_6;
    }
    return os_text_width(st, px, STR(">>")) + os_text_width(st, px, STR("0")) * digits;
}

#endif /* CHAN_POST_CACHE_H */
