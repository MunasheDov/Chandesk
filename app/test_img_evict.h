#pragma once
#include "app/chan_img_evict.h"

static void test_img_evict(void) {
    /* 1. Background thumbnail decode must evict inactive thumbnails, NEVER the active hover image */
    ChanImgSlot slots[6];
    mem_zero(slots, sizeof(slots));
    u64 active_frame = 10;

    /* Slot 0: active hover full-size image (drawn on frame 10) */
    slots[0] = (ChanImgSlot){ .key_hash = 100, .state = IMG_SLOT_READY, .is_thumb = 0,
                              .last_use = 50, .last_frame = 10, .mem_bytes = MB(6) };
    /* Slot 1: old inactive hover image (last drawn on frame 4) */
    slots[1] = (ChanImgSlot){ .key_hash = 101, .state = IMG_SLOT_READY, .is_thumb = 0,
                              .last_use = 20, .last_frame = 4, .mem_bytes = MB(4) };
    /* Slot 2: inactive offscreen thumbnail (prefetched, last_frame = 0) */
    slots[2] = (ChanImgSlot){ .key_hash = 200, .state = IMG_SLOT_READY, .is_thumb = 1,
                              .last_use = 15, .last_frame = 0, .mem_bytes = KB(150) };
    /* Slot 3: active visible thumbnail (drawn on frame 10) */
    slots[3] = (ChanImgSlot){ .key_hash = 201, .state = IMG_SLOT_READY, .is_thumb = 1,
                              .last_use = 40, .last_frame = 10, .mem_bytes = KB(150) };
    /* Slot 4: newly decoded background thumbnail (inactive, keep_key_hash = 202) */
    slots[4] = (ChanImgSlot){ .key_hash = 202, .state = IMG_SLOT_READY, .is_thumb = 1,
                              .last_use = 60, .last_frame = 0, .mem_bytes = KB(150) };

    /* Pass 0 evicts inactive full-size media (slot 1) first */
    CHECK(chan_img_pick_ram_victim(slots, 6, 202, 0, active_frame) == 1);
    slots[1].state = IMG_SLOT_EMPTY;

    /* Pass 1 evicts inactive thumbnail (slot 2) instead of active hover image (slot 0) */
    CHECK(chan_img_pick_ram_victim(slots, 6, 202, 0, active_frame) == 2);
    slots[2].state = IMG_SLOT_EMPTY;

    /* With only active items remaining, an inactive prefetch (keep_active=0) returns IDX_NONE (must not evict active hover/thumb) */
    CHECK(chan_img_pick_ram_victim(slots, 6, 202, 0, active_frame) == IDX_NONE);

    /* An active demand decode (keep_active=1, e.g. new hover image) evicts inactive slot 4 first, then active slot 0 */
    slots[5] = (ChanImgSlot){ .key_hash = 105, .state = IMG_SLOT_READY, .is_thumb = 0,
                              .last_use = 70, .last_frame = 10, .mem_bytes = MB(6) };
    CHECK(chan_img_pick_ram_victim(slots, 6, 105, 1, active_frame) == 4);
    slots[4].state = IMG_SLOT_EMPTY;
    CHECK(chan_img_pick_ram_victim(slots, 6, 105, 1, active_frame) == 0);

    /* 2. Count limit eviction skips active full-size images and only evicts inactive ones */
    slots[1] = (ChanImgSlot){ .key_hash = 101, .state = IMG_SLOT_READY, .is_thumb = 0,
                              .last_use = 80, .last_frame = 9, .mem_bytes = MB(4) };
    CHECK(chan_img_pick_count_victim(slots, 6, 0, 105, active_frame) == 1);
    slots[1].state = IMG_SLOT_EMPTY;
    CHECK(chan_img_pick_count_victim(slots, 6, 0, 105, active_frame) == IDX_NONE);

    /* 3. Enqueue slot selection prefers inactive LRU and refuses to steal an active slot for background prefetch */
    ChanImgSlot full[2];
    mem_zero(full, sizeof(full));
    full[0] = (ChanImgSlot){ .key_hash = 1, .state = IMG_SLOT_READY, .is_thumb = 0,
                             .last_use = 10, .last_frame = 10, .mem_bytes = MB(4) };
    full[1] = (ChanImgSlot){ .key_hash = 2, .state = IMG_SLOT_READY, .is_thumb = 1,
                             .last_use = 50, .last_frame = 4, .mem_bytes = KB(100) };
    CHECK(chan_img_pick_enqueue_slot(full, 2, CHAN_THUMB_URG_NEAR, 1, active_frame) == 1);
    full[1].last_frame = 10;
    CHECK(chan_img_pick_enqueue_slot(full, 2, CHAN_THUMB_URG_NEAR, 1, active_frame) == IDX_NONE);
    CHECK(chan_img_pick_enqueue_slot(full, 2, CHAN_THUMB_URG_VIS, 1, active_frame) == 0);
}
