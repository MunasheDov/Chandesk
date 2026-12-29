#pragma once

/*
 * Internal header included by app/chan_jobs.c:
 * Async updater check & download worker jobs supporting HTTP(S) and local paths.
 * Pure C11, zero libc headers/calls, zero OS headers.
 */

enum {
    CHAN_UPD_MANIFEST_MAX_BYTES = 262144,
    CHAN_UPD_ASSET_MAX_MB       = 64,
    CHAN_CAT_NEAR_COUNT         = 24,
    CHAN_CAT_REPLY_PREF_CAP     = 64,
    CHAN_TH_NEAR_COUNT          = 16,
    CHAN_THUMB_URG_SENTINEL     = 99,
};

/* ---- Thumbnail Urgency Promotion & Prefetch Helpers ---- */

static void chan_thumb_promote_locked(u64 key_hash, ChanThumbUrgency urg) {
    for (i32 k = 0; k < g_job_count; ++k) {
        ChanWorkerJob *j = &g_job_q[(g_job_head + k) % CHAN_JOB_QUEUE_CAP];
        if ((j->kind == CHAN_JOB_IMAGE || j->kind == CHAN_JOB_DECODE_MEM) &&
            j->is_thumb && j->id == key_hash) {
            if (j->thumb_urg > urg || j->req_gen < g_view_gen) {
                j->thumb_urg = urg;
                j->req_gen = g_view_gen;
            }
        }
    }
    for (i32 k = 0; k < g_cdn_count; ++k) {
        ChanWorkerJob *j = &g_cdn_q[(g_cdn_head + k) % CHAN_JOB_QUEUE_CAP];
        if (j->id == key_hash) {
            if (j->thumb_urg > urg || j->req_gen < g_view_gen) {
                j->thumb_urg = urg;
                j->req_gen = g_view_gen;
            }
        }
    }
    for (i32 i = 0; i < CHAN_CDN_ACTIVE_CAP; ++i) {
        if (g_cdn_active[i].used && g_cdn_active[i].key_hash == key_hash &&
            g_cdn_active[i].thumb_urg > urg) {
            g_cdn_active[i].thumb_urg = urg;
        }
    }
}

static b32 chan_enqueue_thumb_pref_locked(u64 key_hash, const char *url, i32 max_w, i32 max_h,
                                          ChanThumbUrgency urg, f64 now_sec) {
    if (key_hash == 0 || !url || !url[0]) return 0;
    i32 hit = chan_img_ht_find_locked(key_hash);
    if (hit >= 0) {
        ChanImgSlot *s = &g_img_cache[hit];
        if (urg <= CHAN_THUMB_URG_NEAR) {
            s->last_use = ++g_img_use_tick;
            s->last_use_sec = now_sec;
        }
        if (s->state == IMG_SLOT_LOADING) {
            chan_thumb_promote_locked(key_hash, urg);
        }
        return 0;
    }
    i32 qcap = (urg == CHAN_THUMB_URG_VIS) ? CHAN_JOB_QUEUE_CAP : CHAN_JOB_PREFETCH_CAP;
    if (g_job_count >= qcap) return 0;
    if (!chan_img_alloc_slot_locked(key_hash, url, 1, now_sec)) return 0;
    ChanWorkerJob j = {0};
    j.kind = CHAN_JOB_IMAGE;
    j.id = key_hash;
    j.req_gen = g_view_gen;
    cstr_copy_cstr(j.url, (isize)sizeof(j.url), url);
    j.max_w = max_w;
    j.max_h = max_h;
    j.is_thumb = 1;
    j.thumb_urg = urg;
    return chan_job_push_locked(&j);
}

void chan_image_prefetch_batch(const ChanThumbPrefetchItem *items, i32 count, ChanThumbUrgency urgency) {
    if (!items || count <= 0) return;
    if (g_pool_state == POOL_STOPPED) chan_jobs_init();
    i32 added = 0;
    f64 now_sec = os_now_sec();
    os_mutex_lock(g_pool_mu);
    for (i32 i = 0; i < count; ++i) {
        const ChanThumbPrefetchItem *it = &items[i];
        if (chan_enqueue_thumb_pref_locked(it->key_hash, it->url, it->max_w, it->max_h, urgency, now_sec)) {
            added++;
        }
    }
    if (added > 0) os_cond_broadcast(g_pool_cv);
    os_mutex_unlock(g_pool_mu);
}

void chan_prefetch_catalog_thumbs(const CatalogData *cat, i32 thumb_max, i32 max_count) {
    if (!cat || !cat->threads || cat->thread_count <= 0) return;
    if (g_pool_state == POOL_STOPPED) chan_jobs_init();
    isize lim = isize_min(cat->thread_count, (isize)max_count);
    i32 added = 0;
    f64 now_sec = os_now_sec();
    os_mutex_lock(g_pool_mu);
    for (isize i = 0; i < lim && g_job_count < CHAN_JOB_PREFETCH_CAP; ++i) {
        const Post *p = &cat->threads[i];
        if (!post_has_media(p) || p->thumb_url.len <= 0 || p->thumb_hash == 0) continue;
        char url[URL_CAP];
        cstr_copy(url, (isize)sizeof(url), p->thumb_url);
        ChanThumbUrgency urg = (i < CHAN_CAT_NEAR_COUNT) ? CHAN_THUMB_URG_NEAR : CHAN_THUMB_URG_BG;
        if (chan_enqueue_thumb_pref_locked(p->thumb_hash, url, thumb_max, thumb_max, urg, now_sec)) {
            added++;
        }
    }
    i32 reply_added = 0;
    for (isize i = 0; i < lim && reply_added < CHAN_CAT_REPLY_PREF_CAP && g_job_count < CHAN_JOB_PREFETCH_CAP; ++i) {
        const Post *op = &cat->threads[i];
        for (i32 ri = 0; ri < op->last_reply_count && reply_added < CHAN_CAT_REPLY_PREF_CAP && g_job_count < CHAN_JOB_PREFETCH_CAP; ++ri) {
            const Post *rp = &op->last_replies[ri];
            if (!post_has_media(rp) || rp->thumb_url.len <= 0 || rp->thumb_hash == 0) continue;
            char url[URL_CAP];
            cstr_copy(url, (isize)sizeof(url), rp->thumb_url);
            if (chan_enqueue_thumb_pref_locked(rp->thumb_hash, url, CHAN_DEFAULT_REPLY_THUMB_MAX,
                                               CHAN_DEFAULT_REPLY_THUMB_MAX, CHAN_THUMB_URG_BG, now_sec)) {
                added++;
                reply_added++;
            }
        }
    }
    if (added > 0) os_cond_broadcast(g_pool_cv);
    os_mutex_unlock(g_pool_mu);
}

void chan_prefetch_thread_thumbs(const ThreadData *td, i32 op_thumb_max, i32 reply_thumb_max, i32 max_count) {
    if (!td || !td->posts || td->post_count <= 0 || max_count <= 0) return;
    if (g_pool_state == POOL_STOPPED) chan_jobs_init();
    i32 added = 0;
    i32 seen = 0;
    f64 now_sec = os_now_sec();
    os_mutex_lock(g_pool_mu);
    for (isize i = 0; i < td->post_count && seen < max_count && g_job_count < CHAN_JOB_PREFETCH_CAP; ++i) {
        const Post *p = &td->posts[i];
        if (!post_has_media(p) || p->thumb_url.len <= 0 || p->thumb_hash == 0) continue;
        seen++;
        char url[URL_CAP];
        cstr_copy(url, (isize)sizeof(url), p->thumb_url);
        i32 tmax = (i == 0 && post_is_op(p)) ? op_thumb_max : reply_thumb_max;
        ChanThumbUrgency urg = (seen <= CHAN_TH_NEAR_COUNT) ? CHAN_THUMB_URG_NEAR : CHAN_THUMB_URG_BG;
        if (chan_enqueue_thumb_pref_locked(p->thumb_hash, url, tmax, tmax, urg, now_sec)) {
            added++;
        }
    }
    if (added > 0) os_cond_broadcast(g_pool_cv);
    os_mutex_unlock(g_pool_mu);
}

void chan_prefetch_thread_images(const ThreadData *td, i32 max_w, i32 max_h, i32 max_count) {
    if (!td || !td->posts || td->post_count <= 0) return;
    if (g_pool_state == POOL_STOPPED) chan_jobs_init();
    i32 added = 0;
    f64 now_sec = os_now_sec();
    os_mutex_lock(g_pool_mu);
    for (isize i = 0; i < td->post_count && added < max_count && g_job_count < CHAN_JOB_PREFETCH_CAP; ++i) {
        const Post *p = &td->posts[i];
        if (!post_has_media(p) || post_is_video(p) || p->media_url.len <= 0 || p->media_hash == 0) continue;
        if (chan_img_ht_find_locked(p->media_hash) >= 0) continue;
        ChanWorkerJob j = {0};
        cstr_copy(j.url, (isize)sizeof(j.url), p->media_url);
        if (!chan_img_alloc_slot_locked(p->media_hash, j.url, 0, now_sec)) break;

        j.kind = CHAN_JOB_IMAGE;
        j.id = p->media_hash;
        j.req_gen = g_view_gen;
        j.max_w = max_w;
        j.max_h = max_h;
        j.is_thumb = 0;
        if (chan_job_push_locked(&j)) added++;
    }
    if (added > 0) os_cond_broadcast(g_pool_cv);
    os_mutex_unlock(g_pool_mu);
}

/* ---- CDN HTTP/2 Batch Callbacks & Save/Copy Helpers ---- */

static b32 chan_cdn_pull_cb(OS_HttpBatchReq *out_req, void *ctx) {
    (void)ctx;
    os_mutex_lock(g_pool_mu);
    while (g_cdn_count > 0 && g_pool_state != POOL_STOPPING) {
        i32 best_pos = 0;
        u32 best_gen = 0;
        i32 best_urg = CHAN_THUMB_URG_SENTINEL;
        for (i32 k = 0; k < g_cdn_count; ++k) {
            const ChanWorkerJob *j = &g_cdn_q[(g_cdn_head + k) % CHAN_JOB_QUEUE_CAP];
            i32 jurg = (i32)j->thumb_urg;
            if (j->req_gen > best_gen || (j->req_gen == best_gen && jurg < best_urg)) {
                best_gen = j->req_gen;
                best_urg = jurg;
                best_pos = k;
            }
        }
        ChanWorkerJob job = g_cdn_q[(g_cdn_head + best_pos) % CHAN_JOB_QUEUE_CAP];
        for (i32 k = best_pos; k + 1 < g_cdn_count; ++k) {
            g_cdn_q[(g_cdn_head + k) % CHAN_JOB_QUEUE_CAP] = g_cdn_q[(g_cdn_head + k + 1) % CHAN_JOB_QUEUE_CAP];
        }
        g_cdn_count--;
        g_cdn_tail = (g_cdn_head + g_cdn_count) % CHAN_JOB_QUEUE_CAP;

        if ((i32)(job.req_gen - g_view_gen) < 0) {
            i32 slot = chan_img_ht_find_locked(job.id);
            if (slot >= 0 && g_img_cache[slot].state == IMG_SLOT_LOADING) {
                chan_img_slot_clear_locked(&g_img_cache[slot]);
            }
            continue;
        }
        i32 act_i = -1;
        for (i32 i = 0; i < CHAN_CDN_ACTIVE_CAP; ++i) {
            if (!g_cdn_active[i].used) {
                act_i = i;
                break;
            }
        }
        if (act_i < 0) {
            g_cdn_q[g_cdn_tail] = job;
            g_cdn_tail = (g_cdn_tail + 1) % CHAN_JOB_QUEUE_CAP;
            g_cdn_count++;
            os_mutex_unlock(g_pool_mu);
            return 0;
        }
        g_cdn_active[act_i].used = 1;
        g_cdn_active[act_i].key_hash = job.id;
        cstr_copy_cstr(g_cdn_active[act_i].url, (isize)sizeof(g_cdn_active[act_i].url), job.url);
        g_cdn_active[act_i].max_w = job.max_w;
        g_cdn_active[act_i].max_h = job.max_h;
        g_cdn_active[act_i].thumb_urg = job.thumb_urg;
        cstr_copy_cstr(out_req->url, (isize)sizeof(out_req->url), job.url);
        out_req->max_bytes = MB(CHAN_THUMB_MAX_MB);
        out_req->user_id = job.id;
        os_mutex_unlock(g_pool_mu);
        return 1;
    }
    os_mutex_unlock(g_pool_mu);
    return 0;
}

static void chan_cdn_done_cb(u64 user_id, b32 ok, i32 status, u8 *body, isize len, void *ctx) {
    (void)ctx;
    char url[URL_CAP] = {0};
    i32 max_w = CHAN_DEFAULT_THUMB_MAX;
    i32 max_h = CHAN_DEFAULT_THUMB_MAX;
    ChanThumbUrgency urg = CHAN_THUMB_URG_BG;
    os_mutex_lock(g_pool_mu);
    for (i32 i = 0; i < CHAN_CDN_ACTIVE_CAP; ++i) {
        if (g_cdn_active[i].used && g_cdn_active[i].key_hash == user_id) {
            cstr_copy_cstr(url, (isize)sizeof(url), g_cdn_active[i].url);
            max_w = g_cdn_active[i].max_w;
            max_h = g_cdn_active[i].max_h;
            urg = g_cdn_active[i].thumb_urg;
            g_cdn_active[i].used = 0;
            break;
        }
    }
    os_mutex_unlock(g_pool_mu);

    if (ok && status == HTTP_OK && body && len > 0) {
        /* Hand off immediately to a worker thread for decode + post-decode disk cache write */
        ChanWorkerJob j = {0};
        j.kind = CHAN_JOB_DECODE_MEM;
        j.id = user_id;
        j.req_gen = g_view_gen;
        cstr_copy_cstr(j.url, (isize)sizeof(j.url), url);
        j.max_w = max_w;
        j.max_h = max_h;
        j.is_thumb = 1;
        j.thumb_urg = urg;
        j.raw_bytes = body;
        j.raw_len = len;
        os_mutex_lock(g_pool_mu);
        if (chan_job_push_locked(&j)) {
            os_cond_signal(g_pool_cv);
            os_mutex_unlock(g_pool_mu);
            return;
        }
        os_mutex_unlock(g_pool_mu);
    }
    os_mem_free(body);
    os_mutex_lock(g_pool_mu);
    i32 slot = chan_img_ht_find_locked(user_id);
    if (slot >= 0) {
        g_img_cache[slot].state = IMG_SLOT_FAILED;
        g_img_cache[slot].failed_at = os_now_sec();
    }
    g_jobs_wakeup_pending = 1;
    os_mutex_unlock(g_pool_mu);
    os_wake_event_loop();
}

static void chan_cdn_thread_main(void *arg) {
    (void)arg;
    prof_name_thread("CDN-H2");
    PROF_BEGIN("cdn_h2_preconnect");
    os_http_preconnect("https://i.4cdn.org/");
    PROF_END();
    PROF_BEGIN("video_prewarm");
    os_video_prewarm();
    PROF_END();
    for (;;) {
        os_mutex_lock(g_pool_mu);
        while (g_cdn_count == 0 && g_pool_state != POOL_STOPPING) {
            os_cond_wait(g_cdn_cv, g_pool_mu);
        }
        if (g_pool_state == POOL_STOPPING) {
            os_mutex_unlock(g_pool_mu);
            break;
        }
        os_mutex_unlock(g_pool_mu);
        PROF_BEGIN("cdn_h2_batch");
        os_http_get_batch(chan_cdn_pull_cb, chan_cdn_done_cb, 0);
        PROF_END();
    }
}

static void chan_exec_save_job(const ChanWorkerJob *job) {
    char msg[ERR_CAP];
    msg[0] = 0;
    chan_save_media_with_dialog(job->url, job->save_name, g_pool_mu, msg, (isize)sizeof(msg));
    if (msg[0]) chan_set_clip_status_and_wake(msg);
}

static void chan_exec_copy_media_job(const ChanWorkerJob *job) {
    chan_set_clip_status_and_wake(chan_copy_media_to_clipboard(job->url));
}

/* ---- Updater Worker Jobs ---- */

static UpdaterInfo g_upd_info;
static b32         g_upd_dirty = 0;

static void chan_upd_set_error_and_wake(const char *msg) {
    os_mutex_lock(g_pool_mu);
    g_upd_info.stage = UPD_STAGE_ERROR;
    cstr_copy_cstr(g_upd_info.error, (isize)sizeof(g_upd_info.error), msg ? msg : "Update error");
    g_upd_dirty = 1;
    g_jobs_wakeup_pending = 1;
    os_mutex_unlock(g_pool_mu);
    os_wake_event_loop();
}

static b32 chan_upd_read_ref(const char *ref, isize max_bytes, u8 **out_data, isize *out_len,
                             char *out_err, isize err_cap) {
    *out_data = 0;
    *out_len = 0;
    if (!ref || !ref[0]) {
        cstr_copy_cstr(out_err, err_cap, "Empty update reference");
        return 0;
    }
    if (str_url_is_http(ref)) {
        i32 status = 0;
        char lm[LM_CAP] = {0};
        b32 ok = os_http_get_sync(ref, 0, max_bytes, out_data, out_len, &status, lm, out_err);
        if (!ok || status != HTTP_OK || !*out_data || *out_len <= 0) {
            if (!out_err[0]) cstr_fmt(out_err, err_cap, "HTTP %d fetching update", status);
            os_mem_free(*out_data);
            *out_data = 0;
            *out_len = 0;
            return 0;
        }
        return 1;
    }
    if (!os_fs_read_file(ref, max_bytes, out_data, out_len) || !*out_data || *out_len <= 0) {
        os_mem_free(*out_data);
        *out_data = 0;
        *out_len = 0;
        cstr_copy_cstr(out_err, err_cap, "Failed to read local update file");
        return 0;
    }
    return 1;
}

static b32 chan_upd_is_native_binary(const u8 *data, isize len) {
    static const isize kMinExeBytes = 4096;
    if (!data || len < kMinExeBytes) return 0;
#ifdef _WIN32
    return data[0] == 'M' && data[1] == 'Z';
#else
    static const u8 kElf0 = 0x7Fu;
    return data[0] == kElf0 && data[1] == 'E' && data[2] == 'L' && data[CHAN_PNG_SIG_LEN - 1] == 'F';
#endif
}

static b32 chan_upd_running_exe_sha(char out_hex[UPD_SHA256_HEX_CAP]) {
    out_hex[0] = 0;
    char exe_path[PATH_CAP] = {0};
    if (!os_get_exe_path(exe_path, (isize)sizeof(exe_path)) || !exe_path[0]) return 0;
    u8 *bytes = 0;
    isize len = 0;
    if (!os_fs_read_file(exe_path, MB(CHAN_UPD_ASSET_MAX_MB), &bytes, &len) || !bytes || len <= 0) {
        os_mem_free(bytes);
        return 0;
    }
    upd_sha256_hex(bytes, (usize)len, out_hex);
    os_mem_free(bytes);
    return 1;
}

static void chan_upd_trim_ref(const char *src, char *out, isize cap) {
    Str s = str_trim(str_from_cstr(src));
    while (s.len > 1 && (s.data[s.len - 1] == '/' || s.data[s.len - 1] == '\\')) {
        s.len--;
    }
    cstr_copy(out, cap, s);
}

static void chan_upd_join_rel(const char *base, const char *rel, char *out, isize cap) {
    if (!rel || !rel[0]) cstr_copy_cstr(out, cap, base);
    else cstr_fmt(out, cap, "%s/%s", base, rel);
}

static b32 chan_upd_try_local_binary(const char *base_dir, const char *current_ver,
                                     const char *running_sha) {
#ifdef _WIN32
    static const char *const kRelBins[] = {
        "", "chandesk.exe", "chandesk-win64.exe", "bin/chandesk.exe",
        "dist/chandesk-win64/chandesk.exe", "dist/chandesk-win64.exe",
    };
#else
    static const char *const kRelBins[] = {
        "", "chandesk", "chandesk-linux-x64", "bin/chandesk",
        "dist/chandesk-linux/chandesk", "dist/chandesk-linux-x64",
    };
#endif
    for (isize ci = 0; ci < countof(kRelBins); ++ci) {
        char cand[UPD_URL_CAP];
        chan_upd_join_rel(base_dir, kRelBins[ci], cand, (isize)sizeof(cand));
        u8 *bytes = 0;
        isize blen = 0;
        if (!os_fs_read_file(cand, MB(CHAN_UPD_ASSET_MAX_MB), &bytes, &blen)) continue;
        b32 valid_bin = chan_upd_is_native_binary(bytes, blen);
        char cand_sha[UPD_SHA256_HEX_CAP] = {0};
        if (valid_bin) upd_sha256_hex(bytes, (usize)blen, cand_sha);
        os_mem_free(bytes);
        if (!valid_bin) continue;

        b32 differs = !running_sha[0] || !str_eq_nocase(str_from_cstr(cand_sha), str_from_cstr(running_sha));
        os_mutex_lock(g_pool_mu);
        cstr_copy_cstr(g_upd_info.current_version, (isize)sizeof(g_upd_info.current_version), current_ver);
        cstr_copy_cstr(g_upd_info.available_version, (isize)sizeof(g_upd_info.available_version), "local");
        cstr_copy_cstr(g_upd_info.download_url, (isize)sizeof(g_upd_info.download_url), cand);
        cstr_copy_cstr(g_upd_info.expected_sha256, (isize)sizeof(g_upd_info.expected_sha256), cand_sha);
        cstr_fmt(g_upd_info.notes, (isize)sizeof(g_upd_info.notes), "Local binary: %s", cand);
        g_upd_info.changelog[0] = 0;
        g_upd_info.expected_size = (i64)blen;
        g_upd_info.error[0] = 0;
        g_upd_info.stage = differs ? UPD_STAGE_AVAILABLE : UPD_STAGE_UP_TO_DATE;
        g_upd_dirty = 1;
        g_jobs_wakeup_pending = 1;
        os_mutex_unlock(g_pool_mu);
        os_wake_event_loop();
        return 1;
    }
    return 0;
}

static void chan_exec_upd_check_job(const ChanWorkerJob *job) {
    u8 *data = 0;
    isize len = 0;
    char err[UPD_ERR_CAP] = {0};
    char manifest_ref[UPD_URL_CAP] = {0};
    UpdateManifest *m = (UpdateManifest *)os_mem_calloc(1, sizeof(UpdateManifest));
    if (!m) {
        chan_upd_set_error_and_wake("Out of memory");
        return;
    }
    b32 parsed = 0;
    b32 is_http = str_url_is_http(job->url);

    if (is_http) {
        Str u = str_trim(str_from_cstr(job->url));
        if (u.len > 0 && u.data[u.len - 1] == '/') {
            cstr_fmt(manifest_ref, (isize)sizeof(manifest_ref), "%.*schandesk-manifest.ini", (i32)u.len, u.cdata);
        } else {
            cstr_copy(manifest_ref, (isize)sizeof(manifest_ref), u);
        }
        if (!chan_upd_read_ref(manifest_ref, CHAN_UPD_MANIFEST_MAX_BYTES, &data, &len, err, (isize)sizeof(err))) {
            os_mem_free(m);
            chan_upd_set_error_and_wake(err);
            return;
        }
        parsed = upd_manifest_parse(str_make(data, len), m);
        os_mem_free(data);
        if (!parsed) {
            os_mem_free(m);
            chan_upd_set_error_and_wake("Invalid update manifest");
            return;
        }
    } else {
        char clean_ref[UPD_URL_CAP];
        chan_upd_trim_ref(job->url, clean_ref, (isize)sizeof(clean_ref));
        if (!clean_ref[0]) {
            os_mem_free(m);
            chan_upd_set_error_and_wake("Empty update path");
            return;
        }
        static const char *const kRelManifests[] = {
            "", "chandesk-manifest.ini", "dist/chandesk-manifest.ini",
        };
        for (isize mi = 0; mi < countof(kRelManifests); ++mi) {
            chan_upd_join_rel(clean_ref, kRelManifests[mi], manifest_ref, (isize)sizeof(manifest_ref));
            if (os_fs_read_file(manifest_ref, CHAN_UPD_MANIFEST_MAX_BYTES, &data, &len) && data && len > 0) {
                parsed = upd_manifest_parse(str_make(data, len), m);
                os_mem_free(data);
                data = 0;
                if (parsed) break;
            } else {
                os_mem_free(data);
                data = 0;
            }
        }
        if (!parsed) {
            os_mem_free(m);
            char running_sha[UPD_SHA256_HEX_CAP] = {0};
            chan_upd_running_exe_sha(running_sha);
            if (chan_upd_try_local_binary(clean_ref, job->save_name, running_sha)) return;
            chan_upd_set_error_and_wake("No manifest or binary found at path");
            return;
        }
    }

#ifdef _WIN32
    const char *raw_asset = m->win_url;
    const char *raw_sha   = m->win_sha256;
    i64         raw_size  = m->win_size;
#else
    const char *raw_asset = m->linux_url;
    const char *raw_sha   = m->linux_sha256;
    i64         raw_size  = m->linux_size;
#endif

    char resolved_url[UPD_URL_CAP];
    upd_resolve_asset_ref(manifest_ref, raw_asset, resolved_url, (isize)sizeof(resolved_url));

    b32 newer = (upd_semver_cmp(m->version, job->save_name) > 0);
    if (!newer && !is_http && raw_sha[0]) {
        char running_sha[UPD_SHA256_HEX_CAP] = {0};
        if (chan_upd_running_exe_sha(running_sha) &&
            !str_eq_nocase(str_from_cstr(raw_sha), str_from_cstr(running_sha))) {
            newer = 1;
        }
    }

    os_mutex_lock(g_pool_mu);
    cstr_copy_cstr(g_upd_info.current_version, (isize)sizeof(g_upd_info.current_version), job->save_name);
    cstr_copy_cstr(g_upd_info.available_version, (isize)sizeof(g_upd_info.available_version), m->version);
    cstr_copy_cstr(g_upd_info.download_url, (isize)sizeof(g_upd_info.download_url), resolved_url);
    cstr_copy_cstr(g_upd_info.expected_sha256, (isize)sizeof(g_upd_info.expected_sha256), raw_sha);
    cstr_copy_cstr(g_upd_info.notes, (isize)sizeof(g_upd_info.notes), m->notes);
    cstr_copy_cstr(g_upd_info.changelog, (isize)sizeof(g_upd_info.changelog), m->changelog);
    g_upd_info.expected_size = raw_size;
    g_upd_info.error[0] = 0;
    os_mem_free(m);

    if (newer) {
        if (!resolved_url[0]) {
            g_upd_info.stage = UPD_STAGE_ERROR;
            cstr_copy_cstr(g_upd_info.error, (isize)sizeof(g_upd_info.error), "No update binary for this platform");
        } else {
            g_upd_info.stage = UPD_STAGE_AVAILABLE;
        }
    } else {
        g_upd_info.stage = UPD_STAGE_UP_TO_DATE;
    }
    g_upd_dirty = 1;
    g_jobs_wakeup_pending = 1;
    os_mutex_unlock(g_pool_mu);
    os_wake_event_loop();
}

static void chan_exec_upd_download_job(const ChanWorkerJob *job) {
    u8 *data = 0;
    isize len = 0;
    char err[UPD_ERR_CAP] = {0};
    if (!chan_upd_read_ref(job->url, MB(CHAN_UPD_ASSET_MAX_MB), &data, &len, err, (isize)sizeof(err))) {
        chan_upd_set_error_and_wake(err);
        return;
    }

    if (job->save_name[0]) {
        char got_hex[UPD_SHA256_HEX_CAP];
        upd_sha256_hex(data, (usize)len, got_hex);
        if (!str_eq_nocase(str_from_cstr(got_hex), str_from_cstr(job->save_name))) {
            os_mem_free(data);
            chan_upd_set_error_and_wake("SHA-256 verification failed");
            return;
        }
    }

    char cache_dir[PATH_CAP] = {0};
    os_get_app_dir(OS_DIR_CACHE, "chandesk", cache_dir, (isize)sizeof(cache_dir));
    if (cache_dir[0]) os_fs_mkdir_p(cache_dir);
    char staged[PATH_CAP];
    if (cache_dir[0]) {
        cstr_fmt(staged, (isize)sizeof(staged), "%s/chandesk_update.stage", cache_dir);
    } else {
        cstr_copy_cstr(staged, (isize)sizeof(staged), "chandesk_update.stage");
    }
    b32 wrote = os_fs_write_file_atomic(staged, data, len);
    os_mem_free(data);
    if (!wrote) {
        chan_upd_set_error_and_wake("Failed to write staged update file");
        return;
    }

    os_mutex_lock(g_pool_mu);
    cstr_copy_cstr(g_upd_info.staged_path, (isize)sizeof(g_upd_info.staged_path), staged);
    if (job->extra[0]) {
        cstr_copy_cstr(g_upd_info.available_version, (isize)sizeof(g_upd_info.available_version), job->extra);
    }
    g_upd_info.error[0] = 0;
    g_upd_info.stage = UPD_STAGE_READY_RESTART;
    g_upd_dirty = 1;
    g_jobs_wakeup_pending = 1;
    os_mutex_unlock(g_pool_mu);
    os_wake_event_loop();
}

void chan_updater_check_async(const char *manifest_ref, const char *current_ver) {
    if (!manifest_ref || !manifest_ref[0]) {
        chan_upd_set_error_and_wake("Enter an update manifest URL or local path");
        return;
    }
    if (g_pool_state == POOL_STOPPED) chan_jobs_init();
    os_mutex_lock(g_pool_mu);
    g_upd_info.stage = UPD_STAGE_CHECKING;
    g_upd_info.error[0] = 0;
    cstr_copy_cstr(g_upd_info.current_version, (isize)sizeof(g_upd_info.current_version), current_ver ? current_ver : "");
    g_upd_dirty = 1;
    ChanWorkerJob j = {0};
    j.kind = CHAN_JOB_UPD_CHECK;
    cstr_copy_cstr(j.url, (isize)sizeof(j.url), manifest_ref);
    if (current_ver) cstr_copy_cstr(j.save_name, (isize)sizeof(j.save_name), current_ver);
    if (chan_job_push_locked(&j)) os_cond_signal(g_pool_cv);
    os_mutex_unlock(g_pool_mu);
}

void chan_updater_download_async(const char *asset_ref, const char *expected_sha256,
                                 const char *avail_ver, i64 expected_size) {
    if (!asset_ref || !asset_ref[0]) {
        chan_upd_set_error_and_wake("Missing update download URL");
        return;
    }
    if (g_pool_state == POOL_STOPPED) chan_jobs_init();
    os_mutex_lock(g_pool_mu);
    g_upd_info.stage = UPD_STAGE_DOWNLOADING;
    g_upd_info.error[0] = 0;
    g_upd_info.expected_size = expected_size;
    g_upd_dirty = 1;
    ChanWorkerJob j = {0};
    j.kind = CHAN_JOB_UPD_DOWNLOAD;
    cstr_copy_cstr(j.url, (isize)sizeof(j.url), asset_ref);
    if (expected_sha256) cstr_copy_cstr(j.save_name, (isize)sizeof(j.save_name), expected_sha256);
    if (avail_ver) cstr_copy_cstr(j.extra, (isize)sizeof(j.extra), avail_ver);
    j.thread_no = expected_size;
    if (chan_job_push_locked(&j)) os_cond_signal(g_pool_cv);
    os_mutex_unlock(g_pool_mu);
}

b32 chan_updater_poll(UpdaterInfo *out_info) {
    if (g_pool_state == POOL_STOPPED || !out_info) return 0;
    b32 got = 0;
    os_mutex_lock(g_pool_mu);
    if (g_upd_dirty) {
        *out_info = g_upd_info;
        g_upd_dirty = 0;
        got = 1;
    }
    os_mutex_unlock(g_pool_mu);
    return got;
}
