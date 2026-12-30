#pragma once
#define CHAN_NET_POLICY_ONLY
#include "app/chan_net.h"
#undef CHAN_NET_POLICY_ONLY

#include "app/test_share.h"
#include "app/test_img_retry.h"
#include "app/test_img_evict.h"
#include "app/test_hover_net.h"

static void test_net_policy(void) {
    test_share();
    test_img_retry();
    test_img_evict();
    test_hover_net();
    static ChanNetwork net;
    mem_zero(&net, sizeof(net));
    OS_HttpPermit a = {0}, b = {0}, c = {0}, d = {0}, e = {0}, v = {0};
    const char *thread = "https://a.4cdn.org/g/thread/1.json";
    const char *image = "https://i.4cdn.org/g/1.jpg";
    const char *thumb = "https://I.4CDN.ORG:443/g/2s.jpg";
    CHECK(chan_net_direct(thread));
    CHECK(!chan_net_direct("https://example.org/i.4cdn.org"));
    CHECK(chan_net_admit(&net, &a, image, 0, 0) == 0);
    CHECK(chan_net_admit(&net, &b, thumb, 0.05, 0) == OS_HTTP_DEFERRED);
    CHECK(chan_net_admit(&net, &b, image, 0.1, 0) == OS_HTTP_DEFERRED);
    CHECK(chan_net_admit(&net, &b, thumb, 0.1, 0) == 0);
    CHECK(chan_net_admit(&net, &c, "https://i.4cdn.org/g/3s.jpg", 0.2, 0) == 0);
    CHECK(chan_net_admit(&net, &d, "https://i.4cdn.org/g/4s.jpg", 0.3, 0) == 0);
    CHECK(chan_net_admit(&net, &e, "https://i.4cdn.org/g/5s.jpg", 0.4, 0) == OS_HTTP_DEFERRED);
    /* Urgent video stream preempts thumbnail spacing and active cap immediately. */
    CHECK(chan_net_admit(&net, &v, "https://i.4cdn.org/g/3.webm", 0.31, 1) == 0);
    CHECK(net.origins[0].urgent_active == 1);
    chan_net_complete(v.token, OS_HTTP_CANCELED, 0, 0.32);
    CHECK(net.origins[0].urgent_active == 0);
    chan_net_complete(c.token, 200, 1, 0.4);
    chan_net_complete(d.token, 200, 1, 0.4);
    chan_net_response(a.token, 429, 150, 1);
    chan_net_complete(a.token, 429, 0, 1);
    chan_net_response(b.token, 503, 200, 2);
    chan_net_complete(b.token, 503, 1, 2);
    CHECK(net.origins[0].active == 0);
    ChanNetStats stats = chan_net_snapshot(&net);
    CHECK(stats.throttles == 2 && stats.starts == 5 && !stats.active);
    CHECK(stats.cdn_until == 202 && !stats.api_until);
    /* Cooldown strictly blocks even urgent video streams. */
    CHECK(chan_net_admit(&net, &v, "https://i.4cdn.org/g/3.webm", 10, 1) == OS_HTTP_DEFERRED);
    CHECK(chan_net_admit(&net, &a, thread, 2, 0) == 0);
    chan_net_complete(a.token, 200, 1, 2);
    CHECK(chan_net_admit(&net, 0, "https://a.4cdn.org/boards.json", 3, 0) == OS_HTTP_DEFERRED);
    CHECK(chan_net_admit(&net, 0, thread, 11.9, 0) == OS_HTTP_DEFERRED);
    CHECK(chan_net_admit(&net, 0, thread, 12, 0) == 0);
    CHECK(chan_net_admit(&net, &c, image, 201, 0) == OS_HTTP_DEFERRED);
    CHECK(chan_net_admit(&net, &c, image, 202, 0) == 0);
    chan_net_complete(c.token, 200, 1, 202);

    /* Re-submit more keys than the pixel LRU retains, without any UI suppression. */
    mem_zero(&net, sizeof(net));
    for (i32 pass = 0; pass < 20; pass++) {
        for (i32 i = 0; i < 10; i++) {
            char url[URL_CAP];
            cstr_fmt(url, URL_CAP, "https://i.4cdn.org/g/%d.jpg", i);
            f64 now = pass * 30 + i;
            if (!chan_net_admit(&net, &a, url, now, 0)) chan_net_complete(a.token, i ? 404 : 0, 0, now);
        }
    }
    CHECK(net.origins[0].starts == 9 + NET_MAX_TRIES);
    CHECK(net.origins[0].active == 0);
    for (i32 i = 0; i < NET_KEYS; i++) net.keys[i].failures = NET_MAX_TRIES;
    CHECK(chan_net_admit(&net, &a, thumb, 999, 0) == OS_HTTP_DENIED);

    /* 5 consecutive 429/503 throttles never permanently deny a URL. */
    mem_zero(&net, sizeof(net));
    f64 t = 10;
    for (i32 i = 0; i < 5; i++) {
        CHECK(chan_net_admit(&net, &a, image, t, 0) == 0);
        i32 code = (i & 1) ? HTTP_SERVICE_UNAVAILABLE : HTTP_TOO_MANY_REQUESTS;
        chan_net_response(a.token, code, 60, t);
        chan_net_complete(a.token, code, 0, t);
        t = chan_net_snapshot(&net).cdn_until;
    }
    CHECK(chan_net_admit(&net, &a, image, t, 0) == 0);
    chan_net_complete(a.token, HTTP_OK, 1, t);

    /* Huge Retry-After is clamped to NET_RETRY_MAX_SEC. */
    mem_zero(&net, sizeof(net));
    CHECK(chan_net_admit(&net, &a, image, 100, 0) == 0);
    chan_net_response(a.token, HTTP_TOO_MANY_REQUESTS, 999999999, 100);
    chan_net_complete(a.token, HTTP_TOO_MANY_REQUESTS, 0, 100);
    CHECK(chan_net_snapshot(&net).cdn_until == 100 + NET_RETRY_MAX_SEC);

    /* OS_HTTP_CANCELED releases active without changing failures or strikes. */
    mem_zero(&net, sizeof(net));
    CHECK(chan_net_admit(&net, &a, image, 10, 0) == 0);
    chan_net_complete(a.token, 0, 0, 10);
    CHECK(((ChanResource *)a.token)->failures == 1);
    CHECK(chan_net_admit(&net, &a, image, 20, 0) == 0);
    chan_net_response(a.token, HTTP_TOO_MANY_REQUESTS, 60, 20);
    i32 strikes_before = net.origins[0].strikes;
    chan_net_complete(a.token, OS_HTTP_CANCELED, 0, 20);
    CHECK(net.origins[0].active == 0);
    CHECK(!((ChanResource *)a.token)->active);
    CHECK(((ChanResource *)a.token)->failures == 1);
    CHECK(net.origins[0].strikes == strikes_before);

    /* chan_net_reset_url clears transient failures (0/403) but not 404/410 or cooldown. */
    mem_zero(&net, sizeof(net));
    const char *url_403 = "https://i.4cdn.org/g/403.jpg";
    const char *url_404 = "https://i.4cdn.org/g/404.jpg";
    const char *url_410 = "https://i.4cdn.org/g/410.jpg";
    for (i32 i = 0; i < NET_MAX_TRIES; i++) {
        CHECK(chan_net_admit(&net, &a, url_403, i * 30.0, 0) == 0);
        chan_net_complete(a.token, NET_FORBIDDEN, 0, i * 30.0);
    }
    CHECK(chan_net_admit(&net, &a, url_403, 200, 0) == OS_HTTP_DENIED);
    chan_net_reset_url(&net, url_403, 79.0);
    CHECK(chan_net_admit(&net, &a, url_403, 200, 0) == OS_HTTP_DENIED);
    chan_net_reset_url(&net, url_403, 200);
    CHECK(chan_net_admit(&net, &a, url_403, 200, 0) == 0);
    chan_net_complete(a.token, HTTP_OK, 1, 200);

    CHECK(chan_net_admit(&net, &a, url_404, 210, 0) == 0);
    chan_net_complete(a.token, HTTP_NOT_FOUND, 0, 210);
    chan_net_reset_url(&net, url_404, 220);
    CHECK(chan_net_admit(&net, &a, url_404, 220, 0) == OS_HTTP_DENIED);

    CHECK(chan_net_admit(&net, &a, url_410, 220, 0) == 0);
    chan_net_complete(a.token, NET_GONE, 0, 220);
    chan_net_reset_url(&net, url_410, 230);
    CHECK(chan_net_admit(&net, &a, url_410, 230, 0) == OS_HTTP_DENIED);
}
