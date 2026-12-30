#pragma once

/* The batch and synchronous transports share permits but pull independently.
 * Yield speculative starts to eligible demand on the same origin, never to
 * an unrelated host or a resource still in backoff. */
static b32 chan_media_yield_locked(const ChanWorkerJob *job) {
    if (job->thumb_urg == CHAN_THUMB_URG_VIS) return 0;
    Str path;
    Str host = chan_net_host(str_from_cstr(job->url), &path);
    if (chan_net_urgent_active(host)) return 1;
    for (i32 k = 0; k < g_job_count + g_cdn_count; ++k) {
        const ChanWorkerJob *j = k < g_job_count ? &g_job_q[(g_job_head + k) % CHAN_JOB_QUEUE_CAP]
            : &g_cdn_q[(g_cdn_head + k - g_job_count) % CHAN_JOB_QUEUE_CAP];
        if (j->kind == CHAN_JOB_IMAGE) {
            if (j->thumb_urg >= job->thumb_urg) continue;
        } else if (j->kind != CHAN_JOB_SAVE && j->kind != CHAN_JOB_COPY_MEDIA) {
            continue;
        }
        if (str_eq_nocase(host, chan_net_host(str_from_cstr(j->url), &path)) && !chan_net_waiting(j->url)) return 1;
    }
    return 0;
}

/* No timed condvar in the portable OS interface. Skip redundant short polls
 * during known origin spacing/cooldowns, bounding shutdown and new-work lag.
 * The gate still decides actual eligibility on every start. */
static i32 chan_queue_delay_locked(const ChanWorkerJob *queue, i32 head, i32 count) {
    enum { MAX_SLEEP_MS = 250, MS_PER_SEC = 1000 };
    i32 delay = MAX_SLEEP_MS;
    os_mutex_lock(g_net_mu);
    f64 now = os_now_sec();
    for (i32 k = 0; k < count; ++k) {
        Str path;
        Str host = chan_net_host(str_from_cstr(queue[(head + k) % CHAN_JOB_QUEUE_CAP].url), &path);
        f64 until = now;
        for (i32 i = 0; i < NET_HOSTS && g_net.origins[i].host[0]; ++i) {
            const ChanOrigin *o = &g_net.origins[i];
            if (!str_eq_nocase(host, str_from_cstr(o->host))) continue;
            until = o->next > o->cooldown ? o->next : o->cooldown;
            break;
        }
        f64 ms = (until - now) * MS_PER_SEC;
        if (ms <= CHAN_RECHECK_MS) {
            delay = CHAN_RECHECK_MS;
            break;
        }
        if (ms < delay) delay = (i32)ms + 1;
    }
    os_mutex_unlock(g_net_mu);
    return delay;
}
