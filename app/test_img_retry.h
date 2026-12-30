#pragma once
#include "app/chan_img_retry.h"

static void test_img_retry(void) {
    static ChanImgRetries retries;
    mem_zero(&retries, sizeof(retries));
    /* Even successful HTTP responses can repeatedly fail decode. Interleave
     * more keys than the full-size LRU holds, without retaining pixels. */
    i32 attempts = 0;
    for (i32 pass = 0; pass < 20; ++pass) {
        for (u64 key = 1; key <= 10; ++key) {
            f64 now = pass * 30;
            ChanImgRetry *r = chan_img_retry_find(&retries, key);
            if (chan_img_retry_blocked(r, now)) continue;
            r->key = key;
            attempts++;
            chan_img_retry_finish(r, 0, 0, now);
            CHECK(chan_img_retry_blocked(r, now + NET_RETRY - 1));
        }
    }
    CHECK(attempts == 10 * NET_MAX_TRIES);
    ChanImgRetry *r = chan_img_retry_find(&retries, NET_KEYS + 1);
    CHECK(r && !r->key);
    if (!r) return;
    r->key = NET_KEYS + 1;
    chan_img_retry_finish(r, 0, 1, 0);
    CHECK(!r->key);
    r->key = NET_KEYS + 1;
    chan_img_retry_finish(r, 0, 0, 0);
    chan_img_retry_finish(r, 0, 1, NET_RETRY);
    CHECK(r->failures == 1 && !chan_img_retry_blocked(r, NET_RETRY));
    chan_img_retry_finish(r, 0, 0, NET_RETRY);
    CHECK(chan_img_retry_blocked(r, NET_RETRY * 2));
    chan_img_retry_finish(r, 1, 0, NET_RETRY * 3);
    CHECK(!r->key && !r->failures && !r->next);
    CHECK(chan_img_retry_blocked(chan_img_retry_find(&retries, 1), 999));
    for (i32 i = 0; i < NET_KEYS; ++i) retries.entries[i].key = 1;
    CHECK(chan_img_retry_blocked(chan_img_retry_find(&retries, 2), 999));
}
