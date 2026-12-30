#pragma once

/* Independent of the pixel LRU. Reserve before enqueue so even a burst of
 * concurrent bad decodes cannot displace live retry history. Pool lock only. */
typedef struct {
    u64 key;
    f64 next;
    i32 failures;
} ChanImgRetry;

typedef struct {
    ChanImgRetry entries[NET_KEYS];
} ChanImgRetries;

static ChanImgRetry *chan_img_retry_find(ChanImgRetries *table, u64 key) {
    ChanImgRetry *empty = 0;
    for (i32 i = 0; i < NET_PROBES; ++i) {
        ChanImgRetry *r = &table->entries[(key + (u64)i) % NET_KEYS];
        if (r->key == key) return r;
        if (!r->key && !empty) empty = r;
    }
    return empty;
}

static b32 chan_img_retry_blocked(const ChanImgRetry *r, f64 now) {
    return !r || r->failures >= NET_MAX_TRIES || now < r->next;
}

/* Failed transfers and bad pixels both count. Cancellation (including queue
 * pressure) releases the reservation without forgiving earlier failures. */
static void chan_img_retry_finish(ChanImgRetry *r, b32 success, b32 cancelled, f64 now) {
    if (success || (cancelled && !r->failures)) {
        mem_zero(r, sizeof(*r));
    } else if (!cancelled && r->failures < NET_MAX_TRIES) {
        r->next = now + (NET_RETRY << r->failures);
        r->failures++;
    }
}
