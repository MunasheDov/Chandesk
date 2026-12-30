#pragma once
#include "base/base_os.h"

/* One authority for all network workers. No calls into job queues under this lock. */
enum {
    NET_HOSTS = 64, NET_KEYS = 4096, NET_PROBES = 32, NET_MAX_TRIES = 3,
    NET_FORBIDDEN = 403, NET_GONE = 410, NET_BUSY = 503,
    NET_COOLDOWN = 60, NET_MAX_SHIFT = 4, NET_RETRY = 5, NET_THREAD_SEC = 10,
    NET_RETRY_MAX_SEC = 3600,
    NET_MAX_ACTIVE = 4,
    NET_URGENT_ACTIVE = 6,
};
static const f64 kApiSpacing = 1.15;
static const f64 kMediaSpacing = 0.08;

typedef struct {
    char host[URL_CAP];
    f64 next, cooldown;
    i32 active, urgent_active, strikes;
    u64 starts, throttles;
} ChanOrigin;

typedef struct {
    ChanOrigin *origin;
    char path[URL_CAP];
    f64 next;
    i32 failures;
    b32 active, throttled, permanent, urgent;
} ChanResource;

typedef struct {
    ChanOrigin origins[NET_HOSTS];
    ChanResource keys[NET_KEYS];
    b32 stopped;
} ChanNetwork;

/* Group ports and schemes conservatively. Ignore fragments; preserve query case. */
static Str chan_net_host(Str url, Str *path) {
    isize start = str_find(url, STR("://"));
    if (start < 0) return STR_EMPTY;
    start += STR("://").len;
    isize end = start;
    while (end < url.len && url.data[end] != '/' && url.data[end] != '?' && url.data[end] != '#') {
        if (url.data[end] == '@' || url.data[end] == '\\') return STR_EMPTY;
        end++;
    }
    Str tail = str_slice(url, end, url.len);
    isize fragment = str_find(tail, STR("#"));
    *path = fragment < 0 ? tail : str_slice(tail, 0, fragment);
    Str host = str_slice(url, start, end);
    isize port = str_find(host, STR(":"));
    if (port >= 0 && host.data[0] != '[') host = str_slice(host, 0, port);
    while (host.len && host.data[host.len - 1] == '.') host.len--;
    return host;
}

static b32 chan_net_direct(const char *url) {
    Str path;
    return str_ends_with_nocase(chan_net_host(str_from_cstr(url), &path), STR(".4cdn.org"));
}

/* A null permit is a non-reserving scheduler query. Never evict live failure
 * history for a new key, even under pressure from speculative prefetches. */
static ChanOrigin *chan_net_find_origin(ChanNetwork *net, Str host, b32 allow_empty) {
    for (i32 i = 0; i < NET_HOSTS; ++i) {
        ChanOrigin *o = &net->origins[i];
        if (!o->host[0]) return allow_empty ? o : 0;
        if (str_eq_nocase(host, str_from_cstr(o->host))) return o;
    }
    return 0;
}

static i32 chan_net_admit(ChanNetwork *net, OS_HttpPermit *p, const char *url, f64 now, b32 urgent) {
    Str full = str_from_cstr(url);
    Str path = STR_EMPTY;
    Str host = chan_net_host(full, &path);
    if (net->stopped || !host.len || full.len >= URL_CAP) return OS_HTTP_DENIED;
    ChanOrigin *origin = chan_net_find_origin(net, host, 1);
    if (!origin) return OS_HTTP_DENIED;
    b32 api = str_eq_nocase(host, STR("a.4cdn.org"));
    if (now < origin->cooldown) return OS_HTTP_DEFERRED;
    if (api) {
        if (now < origin->next || origin->active >= 1) return OS_HTTP_DEFERRED;
    } else if (urgent) {
        if (origin->active >= NET_URGENT_ACTIVE) return OS_HTTP_DEFERRED;
    } else {
        if (now < origin->next || origin->active >= NET_MAX_ACTIVE) return OS_HTTP_DEFERRED;
    }
    ChanResource *key = 0;
    u64 hash = hash64_str(path);
    for (i32 i = 0; i < NET_PROBES; ++i) {
        ChanResource *r = &net->keys[(hash + (u64)i) % NET_KEYS];
        if (r->origin == origin && str_eq_cstr(path, r->path)) {
            if (r->failures >= NET_MAX_TRIES) return OS_HTTP_DENIED;
            if (r->active || now < r->next) return OS_HTTP_DEFERRED;
            key = r;
            break;
        }
        if (!key && !r->active && !r->failures && r->next <= now) key = r;
    }
    if (!key) return OS_HTTP_DENIED;
    if (!p) return 0;
    if (!origin->host[0]) cstr_copy(origin->host, URL_CAP, host);
    f64 next_t = now + (api ? kApiSpacing : kMediaSpacing);
    if (next_t > origin->next) origin->next = next_t;
    origin->active++;
    if (!api && urgent) origin->urgent_active++;
    origin->starts++;
    key->origin = origin;
    cstr_copy(key->path, URL_CAP, path);
    if (!key->failures) key->permanent = 0;
    key->active = 1;
    key->throttled = 0;
    key->urgent = !api && urgent;
    key->next = api && str_find(path, STR("/thread/")) >= 0 ? now + NET_THREAD_SEC : now;
    p->token = key;
    return 0;
}

static void chan_net_response(ChanResource *r, i32 status, i32 retry, f64 now) {
    if (r->throttled || (status != HTTP_TOO_MANY_REQUESTS && status != NET_BUSY)) return;
    r->throttled = 1;
    ChanOrigin *o = r->origin;
    o->throttles++;
    i32 wait = i32_max(retry, NET_COOLDOWN << o->strikes);
    if (wait > NET_RETRY_MAX_SEC) wait = NET_RETRY_MAX_SEC;
    f64 until = now + wait;
    if (until > o->cooldown) o->cooldown = until;
    if (o->strikes < NET_MAX_SHIFT) o->strikes++;
}

static void chan_net_complete(ChanResource *r, i32 status, b32 ok, f64 now) {
    ChanOrigin *o = r->origin;
    if (r->urgent) {
        o->urgent_active--;
        r->urgent = 0;
    }
    if (status == OS_HTTP_CANCELED) {
        o->active--;
        r->active = 0;
        return;
    }
    chan_net_response(r, status, 0, now);
    o->active--;
    r->active = 0;
    if (r->throttled) {
        return;
    } else if (ok && (status == HTTP_OK || status == HTTP_PARTIAL_CONTENT || status == HTTP_NOT_MODIFIED)) {
        r->failures = 0;
        r->permanent = 0;
        if (now >= o->cooldown) o->strikes = 0;
    } else if (status == HTTP_NOT_FOUND || status == NET_GONE) {
        r->failures = NET_MAX_TRIES;
        r->permanent = 1;
    } else {
        f64 next = now + (NET_RETRY << r->failures);
        r->failures++;
        if (next > r->next) r->next = next;
    }
}

static void chan_net_reset_url(ChanNetwork *net, const char *url, f64 now) {
    Str full = str_from_cstr(url);
    Str path = STR_EMPTY;
    Str host = chan_net_host(full, &path);
    if (!host.len || full.len >= URL_CAP) return;
    ChanOrigin *origin = chan_net_find_origin(net, host, 0);
    if (!origin) return;
    u64 hash = hash64_str(path);
    for (i32 i = 0; i < NET_PROBES; ++i) {
        ChanResource *r = &net->keys[(hash + (u64)i) % NET_KEYS];
        if (r->origin == origin && str_eq_cstr(path, r->path)) {
            if (!r->active && !r->permanent && now >= r->next) r->failures = 0;
            return;
        }
    }
}

static ChanNetStats chan_net_snapshot(const ChanNetwork *net) {
    ChanNetStats stats = {0};
    for (i32 i = 0; i < NET_HOSTS; i++) {
        const ChanOrigin *o = &net->origins[i];
        if (!o->host[0]) break;
        stats.starts += o->starts;
        stats.active += o->active;
        stats.throttles += o->throttles;
        Str host = str_from_cstr(o->host);
        if (str_eq_nocase(host, STR("a.4cdn.org"))) stats.api_until = o->cooldown;
        else if (str_eq_nocase(host, STR("i.4cdn.org"))) stats.cdn_until = o->cooldown;
        else if (o->cooldown > stats.other_until) stats.other_until = o->cooldown;
    }
    return stats;
}

#ifndef CHAN_NET_POLICY_ONLY
/* Process lifetime: video download callbacks can outlive the job pool. */
static OS_Mutex g_net_mu;
static ChanNetwork g_net;

ChanNetStats chan_net_stats(void) {
    os_mutex_lock(g_net_mu);
    ChanNetStats stats = chan_net_snapshot(&g_net);
    os_mutex_unlock(g_net_mu);
    return stats;
}

static i32 chan_net_begin(OS_HttpPermit *p, const char *url, b32 urgent) {
    os_mutex_lock(g_net_mu);
    i32 result = chan_net_admit(&g_net, p, url, os_now_sec(), urgent);
    os_mutex_unlock(g_net_mu);
    return result;
}

static b32 chan_net_waiting(const char *url) {
    return chan_net_begin(0, url, 0) == OS_HTTP_DEFERRED;
}

static b32 chan_net_urgent_active(Str host) {
    os_mutex_lock(g_net_mu);
    const ChanOrigin *o = chan_net_find_origin(&g_net, host, 0);
    b32 busy = o && o->urgent_active > 0;
    os_mutex_unlock(g_net_mu);
    return busy;
}

static void chan_net_headers(OS_HttpPermit *p, i32 status, i32 retry) {
    os_mutex_lock(g_net_mu);
    chan_net_response(p->token, status, retry, os_now_sec());
    os_mutex_unlock(g_net_mu);
}

static void chan_net_finish(OS_HttpPermit *p, i32 status, b32 ok) {
    os_mutex_lock(g_net_mu);
    chan_net_complete(p->token, status, ok, os_now_sec());
    os_mutex_unlock(g_net_mu);
}

static void chan_net_init(void) {
    if (!g_net_mu.h) {
        g_net_mu = os_mutex_create();
        OS_HttpGate gate = {chan_net_begin, chan_net_headers, chan_net_finish, chan_net_direct};
        os_http_set_gate(gate);
    }
    os_mutex_lock(g_net_mu);
    g_net.stopped = 0;
    os_mutex_unlock(g_net_mu);
}

void chan_net_allow_retry(const char *url) {
    os_mutex_lock(g_net_mu);
    chan_net_reset_url(&g_net, url, os_now_sec());
    os_mutex_unlock(g_net_mu);
}

static void chan_net_stop(void) {
    os_mutex_lock(g_net_mu);
    g_net.stopped = 1;
    os_mutex_unlock(g_net_mu);
}
#endif
