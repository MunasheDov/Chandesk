#pragma once

/* Only included by chan_jobs.c. */
u64 chan_http_fetch_async(ChanHttpKind kind, const char *url, const char *if_modified_since,
                          const char *board, i64 thread_no, i32 tab_index) {
    if (g_pool_state == POOL_STOPPED) chan_jobs_init();

    os_mutex_lock(g_pool_mu);
    ChanSubscriber sub = {g_next_req_id, kind, tab_index};
    b32 space = g_job_count + g_job_reserved < CHAN_JOB_QUEUE_CAP;
    u64 leader = 0;
    if (g_pool_state == POOL_RUNNING) {
        leader = chan_read_join(&g_reads, g_res_count, space, sub, url, if_modified_since, board, thread_no);
    }
    if (leader == sub.id) {
        ChanWorkerJob j = {0};
        j.kind = CHAN_JOB_HTTP;
        j.id = leader;
        j.http_kind = chan_read_kind(kind);
        cstr_copy_cstr(j.url, URL_CAP, url);
        if (if_modified_since) cstr_copy_cstr(j.ims, LM_CAP, if_modified_since);
        if (board) cstr_copy_cstr(j.board, CHAN_BOARD_CAP, board);
        j.thread_no = thread_no;
        /* Space checked under this same lock; followers need no queue slot. */
        chan_job_push_locked(&j);
        os_cond_signal(g_pool_cv);
    }
    if (leader) g_next_req_id++;
    os_mutex_unlock(g_pool_mu);
    return leader ? sub.id : 0;
}

b32 chan_http_poll_result(ChanHttpResult *out) {
    if (g_pool_state == POOL_STOPPED || !out) return 0;
    os_mutex_lock(g_pool_mu);
    if (g_res_count <= 0) {
        os_mutex_unlock(g_pool_mu);
        return 0;
    }
    *out = g_http_res[g_res_head];
    g_res_head = (g_res_head + 1) % CHAN_HTTP_RES_CAP;
    g_res_count--;
    os_mutex_unlock(g_pool_mu);
    return 1;
}

void chan_http_result_free(ChanHttpResult *res) {
    if (!res) return;
    arena_destroy(&res->boards_arena);
    arena_destroy(&res->catalog.arena);
    arena_destroy(&res->thread.arena);
    res->boards = 0;
    res->board_count = 0;
    CatalogData zcat = {0};
    ThreadData ztd = {0};
    res->catalog = zcat;
    res->thread = ztd;
}

static void chan_exec_http_job(ChanWorkerJob *job) {
    ArenaTemp scratch = scratch_begin(0, 0);
    ChanHttpResult *wire = arena_new(scratch.arena, ChanHttpResult);
    wire->thread_no = job->thread_no;
    cstr_copy_cstr(wire->board, (isize)sizeof(wire->board), job->board);

    u8 *body = 0;
    isize len = 0;
    i32 status = 0;
    const char *net_lbl = (job->http_kind == CHAN_HTTP_BOARDS)  ? "http_boards_net"
                        : (job->http_kind == CHAN_HTTP_CATALOG) ? "http_catalog_net"
                        : (job->http_kind == CHAN_HTTP_THREAD)  ? "http_thread_net"
                        : "http_embed_net";
    prof_begin_len(net_lbl, cstr_len(net_lbl));
    b32 ok = os_http_get_sync(job->url, job->ims[0] ? job->ims : 0, MB(CHAN_IMG_RAM_MB),
                              &body, &len, &status, wire->last_modified, wire->error);
    PROF_END();
    if (status == OS_HTTP_DEFERRED) {
        job->deferred = 1;
        os_mem_free(body);
        scratch_end(scratch);
        return;
    }
    wire->status_code = status;

    wire->not_modified = ok && status == HTTP_NOT_MODIFIED;
    if ((!ok || (status != HTTP_OK && !wire->not_modified)) && !wire->error[0]) {
        if (status == OS_HTTP_DENIED) {
            cstr_copy(wire->error, ERR_CAP, STR("Request blocked — refresh to retry"));
        } else {
            cstr_fmt(wire->error, ERR_CAP, "HTTP %d", status);
        }
    }

    ChanDelivery delivery;
    os_mutex_lock(g_pool_mu);
    chan_read_detach(&g_reads, job->id, &delivery);
    os_mutex_unlock(g_pool_mu);

    ChanHttpResult *res = arena_new(scratch.arena, ChanHttpResult);
    for (i32 i = 0; i < delivery.count; i++) {
        chan_read_result(res, wire, &delivery, i, ok ? body : 0, len, chan_parse_http_body);
        os_mutex_lock(g_pool_mu);
        g_reads.reserved--;
        g_http_res[g_res_tail] = *res;
        g_res_tail = (g_res_tail + 1) % CHAN_HTTP_RES_CAP;
        g_res_count++;
        g_jobs_wakeup_pending = 1;
        os_mutex_unlock(g_pool_mu);
    }
    os_mem_free(body);
    scratch_end(scratch);
    os_wake_event_loop();
}
