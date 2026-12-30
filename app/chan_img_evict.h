#pragma once

/*
 * Active-frame-aware image RAM LRU eviction helpers (Pure C11, zero OS/libc).
 * Included by app/chan_jobs.c and unit-tested directly in app/test_core.c.
 */

typedef u8 ChanImgSlotState;
enum {
    IMG_SLOT_EMPTY   = 0,
    IMG_SLOT_LOADING = 1,
    IMG_SLOT_READY   = 2,
};

typedef struct {
    u64              key_hash;
    ChanImgSlotState state;
    b32              is_thumb;
    u64              last_use;
    u64              last_frame;
    f64              last_use_sec;
    u64              mem_bytes;
    ChanImgRetry    *retry;
    ChanThumbUrgency urgency;
    OS_DecodedImage  img;
    i32              anim_frame;
    f64              anim_next_t;
    char             label[CHAN_IMG_LABEL_CAP];
} ChanImgSlot;

enum {
    CHAN_EVICT_PASS_INACTIVE_CAP = 2,
    CHAN_EVICT_PASS_ALL_CAP      = 4,
};

static inline b32 chan_img_slot_is_active(const ChanImgSlot *s, u64 active_frame) {
    return s->last_frame > 0 && s->last_frame >= active_frame;
}

static inline i32 chan_img_find_oldest(const ChanImgSlot *slots, i32 cap,
                                       b32 filter_thumb, b32 target_thumb,
                                       b32 target_active, b32 need_mem,
                                       u64 skip_key, u64 active_frame) {
    i32 victim = IDX_NONE;
    u64 oldest = ~(u64)0;
    for (i32 i = 0; i < cap; ++i) {
        const ChanImgSlot *s = &slots[i];
        if (s->state == IMG_SLOT_EMPTY || s->state == IMG_SLOT_LOADING) continue;
        if (need_mem && s->mem_bytes == 0) continue;
        if (filter_thumb && s->is_thumb != target_thumb) continue;
        if (skip_key != 0 && s->key_hash == skip_key) continue;
        if (chan_img_slot_is_active(s, active_frame) != target_active) continue;
        if (s->last_use < oldest) {
            oldest = s->last_use;
            victim = i;
        }
    }
    return victim;
}

static inline i32 chan_img_pick_enqueue_slot(const ChanImgSlot *slots, i32 cap,
                                             ChanThumbUrgency urg, i32 prefetch_loading_cap,
                                             u64 active_frame) {
    i32 free_slot = IDX_NONE;
    i32 loading_count = 0;
    for (i32 i = 0; i < cap; ++i) {
        if (slots[i].state == IMG_SLOT_EMPTY && free_slot < 0) free_slot = i;
        if (slots[i].state == IMG_SLOT_LOADING) loading_count++;
    }
    if (urg != CHAN_THUMB_URG_VIS && loading_count >= prefetch_loading_cap) return IDX_NONE;
    if (free_slot >= 0) return free_slot;
    i32 victim = chan_img_find_oldest(slots, cap, 0, 0, 0, 0, 0, active_frame);
    if (victim >= 0 || urg != CHAN_THUMB_URG_VIS) return victim;
    return chan_img_find_oldest(slots, cap, 0, 0, 1, 0, 0, active_frame);
}

static inline i32 chan_img_pick_count_victim(const ChanImgSlot *slots, i32 cap,
                                             b32 is_thumb, u64 keep_key_hash, u64 active_frame) {
    return chan_img_find_oldest(slots, cap, 1, is_thumb, 0, 0, keep_key_hash, active_frame);
}

/*
 * Pick the next RAM-budget eviction victim in strict priority order:
 *   Pass 0: inactive full-size media (unhovered / collapsed / prefetched)
 *   Pass 1: inactive thumbnails (offscreen / other tabs / lookahead)
 *   Pass 2: active full-size media (only when keep_active is true)
 *   Pass 3: active thumbnails (only when keep_active is true)
 * An offscreen background prefetch (keep_active == 0) never evicts an actively
 * displayed hover preview or visible thumbnail.
 */
static inline i32 chan_img_pick_ram_victim(const ChanImgSlot *slots, i32 cap,
                                           u64 keep_key_hash, b32 keep_active, u64 active_frame) {
    i32 pass_cap = keep_active ? CHAN_EVICT_PASS_ALL_CAP : CHAN_EVICT_PASS_INACTIVE_CAP;
    for (i32 pass = 0; pass < pass_cap; ++pass) {
        b32 target_active = (pass >= CHAN_EVICT_PASS_INACTIVE_CAP);
        b32 target_thumb  = (pass & 1) != 0;
        i32 victim = chan_img_find_oldest(slots, cap, 1, target_thumb, target_active, 1,
                                          keep_key_hash, active_frame);
        if (victim >= 0) return victim;
    }
    return IDX_NONE;
}
