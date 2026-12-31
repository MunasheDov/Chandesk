#pragma once

/*
 * app/chan_qr_jobs.h — Quick Reply Async Worker Jobs (File Picker, Drop Preview,
 * Manual 4chan CAPTCHA Fetch, and Multipart Post Submission).
 * Included by app/chan_jobs.c. Pure C11, zero libc/POSIX/OS headers.
 */

enum {
    QR_EV_Q_CAP           = 16,
    QR_PREVIEW_MAX_DIM    = 128,
    QR_CAPTCHA_MAX_BYTES  = 256 * 1024,
    QR_POST_RESP_MAX      = 256 * 1024,
    QR_EXTRA_HDR_CAP      = 512,
    QR_CT_CAP             = 128,
    QR_CAP_IMG_MAX_W      = 1024,
    QR_CAP_IMG_MAX_H      = 256,
};

static ChanQrEvent g_qr_ev_q[QR_EV_Q_CAP];
static i32         g_qr_ev_head = 0;
static i32         g_qr_ev_tail = 0;
static i32         g_qr_ev_count = 0;
static u64         g_qr_next_req_id = 1;

void chan_qr_event_free(ChanQrEvent *ev) {
    if (!ev) return;
    os_decoded_image_free(&ev->preview);
    os_decoded_image_free(&ev->cap_img);
    os_decoded_image_free(&ev->cap_bg);
    mem_zero(ev, sizeof(*ev));
}

static void chan_qr_events_clear_locked(void) {
    while (g_qr_ev_count > 0) {
        chan_qr_event_free(&g_qr_ev_q[g_qr_ev_head]);
        g_qr_ev_head = (g_qr_ev_head + 1) % QR_EV_Q_CAP;
        g_qr_ev_count--;
    }
    g_qr_ev_head = 0;
    g_qr_ev_tail = 0;
}

static void chan_qr_push_event(ChanQrEvent *ev) {
    os_mutex_lock(g_pool_mu);
    if (g_qr_ev_count >= QR_EV_Q_CAP) {
        chan_qr_event_free(&g_qr_ev_q[g_qr_ev_head]);
        g_qr_ev_head = (g_qr_ev_head + 1) % QR_EV_Q_CAP;
        g_qr_ev_count--;
    }
    g_qr_ev_q[g_qr_ev_tail] = *ev;
    mem_zero(ev, sizeof(*ev));
    g_qr_ev_tail = (g_qr_ev_tail + 1) % QR_EV_Q_CAP;
    g_qr_ev_count++;
    g_jobs_wakeup_pending = 1;
    os_mutex_unlock(g_pool_mu);
    os_wake_event_loop();
}

b32 chan_qr_poll_event(ChanQrEvent *out) {
    if (g_pool_state == POOL_STOPPED || !out) return 0;
    b32 got = 0;
    os_mutex_lock(g_pool_mu);
    if (g_qr_ev_count > 0) {
        *out = g_qr_ev_q[g_qr_ev_head];
        mem_zero(&g_qr_ev_q[g_qr_ev_head], sizeof(g_qr_ev_q[g_qr_ev_head]));
        g_qr_ev_head = (g_qr_ev_head + 1) % QR_EV_Q_CAP;
        g_qr_ev_count--;
        got = 1;
    }
    os_mutex_unlock(g_pool_mu);
    return got;
}

static void chan_qr_build_4chan_headers(const char *board, const char *pass_cookie, char *out, isize cap) {
    if (pass_cookie && pass_cookie[0]) {
        cstr_fmt(out, cap,
                 "Referer: https://boards.4chan.org/%s/\r\n"
                 "Origin: https://boards.4chan.org\r\n"
                 "Cookie: pass_id=%s\r\n",
                 board, pass_cookie);
    } else {
        cstr_fmt(out, cap,
                 "Referer: https://boards.4chan.org/%s/\r\n"
                 "Origin: https://boards.4chan.org\r\n",
                 board);
    }
}

static void chan_qr_populate_file_event(ChanQrEvent *ev, const char *path) {
    if (!path || !path[0]) return;
    const char *sl = cstr_find_last_char(path, '/');
    const char *bs = cstr_find_last_char(path, '\\');
    const char *base = path;
    if (sl && sl + 1 > base) base = sl + 1;
    if (bs && bs + 1 > base) base = bs + 1;

    Str fn = str_from_cstr(base);
    if (!chan_infer_media_mime(fn)) {
        cstr_copy_cstr(ev->error, (isize)sizeof(ev->error),
                       "Unsupported file type (use PNG, JPG, GIF, WebP, WebM, or MP4)");
        return;
    }

    u8 *data = 0;
    isize len = 0;
    if (!os_fs_read_file(path, CHAN_POST_MAX_UPLOAD, &data, &len) || !data || len <= 0) {
        os_mem_free(data);
        cstr_copy_cstr(ev->error, (isize)sizeof(ev->error), "Failed to read file (or exceeds 16 MB limit)");
        return;
    }

    cstr_copy_cstr(ev->file_path, (isize)sizeof(ev->file_path), path);
    cstr_copy_cstr(ev->file_name, (isize)sizeof(ev->file_name), base);
    ev->file_size = (i64)len;
    ev->is_video = chan_filename_is_video(fn);
    if (!ev->is_video) {
        (void)os_decode_image(data, len, QR_PREVIEW_MAX_DIM, QR_PREVIEW_MAX_DIM, &ev->preview);
    }
    os_mem_free(data);
    ev->ok = 1;
}

static void chan_exec_qr_pick_job(const ChanWorkerJob *job) {
    ArenaTemp scratch = scratch_begin(0, 0);
    ChanQrEvent *ev = arena_new(scratch.arena, ChanQrEvent);
    ev->kind = CHAN_QR_EV_FILE;
    ev->req_id = job->id;

    char init_dir[PATH_CAP];
    init_dir[0] = 0;
    os_get_app_dir(OS_DIR_DOWNLOADS, "chandesk", init_dir, (isize)sizeof(init_dir));
    char picked[PATH_CAP];
    picked[0] = 0;
    if (os_dialog_open_file("Attach Image or Video", init_dir, picked, (isize)sizeof(picked)) && picked[0]) {
        chan_qr_populate_file_event(ev, picked);
        chan_qr_push_event(ev);
    }
    scratch_end(scratch);
}

static void chan_exec_qr_load_file_job(const ChanWorkerJob *job) {
    ArenaTemp scratch = scratch_begin(0, 0);
    ChanQrEvent *ev = arena_new(scratch.arena, ChanQrEvent);
    ev->kind = CHAN_QR_EV_FILE;
    ev->req_id = job->id;
    chan_qr_populate_file_event(ev, job->save_path);
    chan_qr_push_event(ev);
    scratch_end(scratch);
}

static void chan_exec_qr_captcha_job(const ChanWorkerJob *job) {
    ArenaTemp scratch = scratch_begin(0, 0);
    ChanQrEvent *ev = arena_new(scratch.arena, ChanQrEvent);
    ev->kind = CHAN_QR_EV_CAPTCHA;
    ev->req_id = job->id;

    char url[URL_CAP];
    if (job->thread_no > 0) {
        cstr_fmt(url, (isize)sizeof(url), "https://sys.4chan.org/captcha?board=%s&thread_id=%lld",
                 job->board, job->thread_no);
    } else {
        cstr_fmt(url, (isize)sizeof(url), "https://sys.4chan.org/captcha?board=%s", job->board);
    }
    char hdrs[QR_EXTRA_HDR_CAP];
    chan_qr_build_4chan_headers(job->board, job->ims, hdrs, (isize)sizeof(hdrs));

    u8 *body = 0;
    isize len = 0;
    i32 status = 0;
    char err[ERR_CAP] = {0};
    b32 ok = os_http_get_sync_hdr(url, hdrs, QR_CAPTCHA_MAX_BYTES, &body, &len, &status, err);
    if (!ok) {
        os_mem_free(body);
        cstr_copy_cstr(ev->error, (isize)sizeof(ev->error),
                       err[0] ? err : (status == OS_HTTP_DEFERRED ? "Cooldown active — wait a moment" : "Failed to fetch CAPTCHA"));
        chan_qr_push_event(ev);
        scratch_end(scratch);
        return;
    }
    if (status == NET_FORBIDDEN) {
        os_mem_free(body);
        cstr_copy_cstr(ev->error, (isize)sizeof(ev->error), "HTTP 403 (Cloudflare blocked — use Browser or Pass)");
        chan_qr_push_event(ev);
        scratch_end(scratch);
        return;
    }
    if (status == HTTP_TOO_MANY_REQUESTS) {
        os_mem_free(body);
        cstr_copy_cstr(ev->error, (isize)sizeof(ev->error), "Rate limited (HTTP 429) — wait before retrying");
        chan_qr_push_event(ev);
        scratch_end(scratch);
        return;
    }
    if (status != HTTP_OK || !body || len <= 0) {
        os_mem_free(body);
        cstr_fmt(ev->error, (isize)sizeof(ev->error), "CAPTCHA HTTP %d", status);
        chan_qr_push_event(ev);
        scratch_end(scratch);
        return;
    }

    ChanCaptchaData *cd = arena_new(scratch.arena, ChanCaptchaData);
    if (chan_parse_captcha_json(str_make((const char *)body, len), cd)) {
        cstr_copy_cstr(ev->challenge, (isize)sizeof(ev->challenge), cd->challenge);
        cstr_copy_cstr(ev->error, (isize)sizeof(ev->error), cd->error);
        ev->ttl_sec = cd->ttl_sec;
        ev->cd_sec = cd->cd_sec;
        ev->img_w = cd->img_w;
        ev->img_h = cd->img_h;
        ev->bg_w = cd->bg_w;
        ev->noop = cd->noop;
        if (cd->img_png && cd->img_png_len > 0) {
            (void)os_decode_image(cd->img_png, cd->img_png_len, QR_CAP_IMG_MAX_W, QR_CAP_IMG_MAX_H, &ev->cap_img);
        }
        if (cd->bg_png && cd->bg_png_len > 0) {
            (void)os_decode_image(cd->bg_png, cd->bg_png_len, QR_CAP_IMG_MAX_W, QR_CAP_IMG_MAX_H, &ev->cap_bg);
        }
        ev->ok = (ev->challenge[0] != 0 || ev->cd_sec > 0);
    } else {
        cstr_copy_cstr(ev->error, (isize)sizeof(ev->error),
                       cd->error[0] ? cd->error : "Failed to parse CAPTCHA");
    }
    chan_captcha_data_free(cd);
    os_mem_free(body);
    chan_qr_push_event(ev);
    scratch_end(scratch);
}

static void chan_exec_qr_post_job(ChanWorkerJob *job) {
    ArenaTemp scratch = scratch_begin(0, 0);
    ChanQrEvent *ev = arena_new(scratch.arena, ChanQrEvent);
    ev->kind = CHAN_QR_EV_POST_DONE;
    ev->req_id = job->id;

    ChanPostForm *form = (ChanPostForm *)job->raw_bytes;
    job->raw_bytes = 0;
    job->raw_len = 0;
    if (!form) {
        cstr_copy_cstr(ev->error, (isize)sizeof(ev->error), "Internal error: missing post form");
        chan_qr_push_event(ev);
        scratch_end(scratch);
        return;
    }

    cstr_copy_cstr(ev->board, (isize)sizeof(ev->board), form->board);
    u8 *file_bytes = 0;
    isize file_len = 0;
    if (form->file_path[0]) {
        if (!os_fs_read_file(form->file_path, CHAN_POST_MAX_UPLOAD, &file_bytes, &file_len) ||
            !file_bytes || file_len <= 0) {
            os_mem_free(file_bytes);
            os_mem_free(form);
            cstr_copy_cstr(ev->error, (isize)sizeof(ev->error), "Could not read attached file");
            chan_qr_push_event(ev);
            scratch_end(scratch);
            return;
        }
    }

    HttpMultipart mp;
    char ct[QR_CT_CAP] = {0};
    b32 built = chan_build_post_multipart(&mp, form, file_bytes, file_len,
                                          os_now_ns() ^ job->id, ct, (isize)sizeof(ct));
    os_mem_free(file_bytes);
    if (!built) {
        http_mp_free(&mp);
        os_mem_free(form);
        cstr_copy_cstr(ev->error, (isize)sizeof(ev->error), "Out of memory preparing post");
        chan_qr_push_event(ev);
        scratch_end(scratch);
        return;
    }

    char url[URL_CAP];
    cstr_fmt(url, (isize)sizeof(url), "https://sys.4chan.org/%s/post", form->board);
    char hdrs[QR_EXTRA_HDR_CAP];
    chan_qr_build_4chan_headers(form->board, form->pass_cookie, hdrs, (isize)sizeof(hdrs));

    u8 *resp = 0;
    isize resp_len = 0;
    i32 status = 0;
    char err[ERR_CAP] = {0};
    b32 sent = os_http_post_sync(url, ct, hdrs, mp.data, mp.len, QR_POST_RESP_MAX,
                                 &resp, &resp_len, &status, err);
    http_mp_free(&mp);
    os_mem_free(form);

    if (!sent) {
        os_mem_free(resp);
        cstr_copy_cstr(ev->error, (isize)sizeof(ev->error), err[0] ? err : "Failed to submit post");
        chan_qr_push_event(ev);
        scratch_end(scratch);
        return;
    }

    ChanPostReplyInfo info;
    if (chan_parse_post_response(str_make((const char *)resp, resp_len), status, &info)) {
        ev->ok = 1;
        ev->thread_no = info.thread_no;
        ev->post_no = info.post_no;
    } else {
        cstr_copy_cstr(ev->error, (isize)sizeof(ev->error),
                       info.error[0] ? info.error : "Post rejected");
    }
    os_mem_free(resp);
    chan_qr_push_event(ev);
    scratch_end(scratch);
}

u64 chan_qr_pick_file_async(void) {
    if (g_pool_state == POOL_STOPPED) chan_jobs_init();
    ChanWorkerJob j = {0};
    j.kind = CHAN_JOB_QR_PICK;
    os_mutex_lock(g_pool_mu);
    j.id = g_qr_next_req_id++;
    if (chan_job_push_locked(&j)) os_cond_signal(g_pool_cv);
    else j.id = 0;
    os_mutex_unlock(g_pool_mu);
    return j.id;
}

u64 chan_qr_load_file_async(const char *path) {
    if (!path || !path[0]) return 0;
    if (g_pool_state == POOL_STOPPED) chan_jobs_init();
    ChanWorkerJob j = {0};
    j.kind = CHAN_JOB_QR_LOAD_FILE;
    cstr_copy_cstr(j.save_path, (isize)sizeof(j.save_path), path);
    os_mutex_lock(g_pool_mu);
    j.id = g_qr_next_req_id++;
    if (chan_job_push_locked(&j)) os_cond_signal(g_pool_cv);
    else j.id = 0;
    os_mutex_unlock(g_pool_mu);
    return j.id;
}

u64 chan_qr_fetch_captcha_async(const char *board, i64 thread_no, const char *pass_cookie) {
    if (!board || !board[0]) return 0;
    if (g_pool_state == POOL_STOPPED) chan_jobs_init();
    ChanWorkerJob j = {0};
    j.kind = CHAN_JOB_QR_CAPTCHA;
    cstr_copy_cstr(j.board, (isize)sizeof(j.board), board);
    j.thread_no = thread_no;
    if (pass_cookie && pass_cookie[0]) cstr_copy_cstr(j.ims, (isize)sizeof(j.ims), pass_cookie);
    os_mutex_lock(g_pool_mu);
    j.id = g_qr_next_req_id++;
    if (chan_job_push_locked(&j)) os_cond_signal(g_pool_cv);
    else j.id = 0;
    os_mutex_unlock(g_pool_mu);
    return j.id;
}

u64 chan_qr_submit_post_async(const ChanPostForm *form) {
    if (!form || !form->board[0]) return 0;
    if (g_pool_state == POOL_STOPPED) chan_jobs_init();
    ChanPostForm *copy = (ChanPostForm *)os_mem_alloc(sizeof(ChanPostForm));
    if (!copy) return 0;
    *copy = *form;
    ChanWorkerJob j = {0};
    j.kind = CHAN_JOB_QR_POST;
    j.raw_bytes = (u8 *)copy;
    j.raw_len = (isize)sizeof(ChanPostForm);
    os_mutex_lock(g_pool_mu);
    j.id = g_qr_next_req_id++;
    if (chan_job_push_locked(&j)) {
        os_cond_signal(g_pool_cv);
    } else {
        os_mem_free(copy);
        j.id = 0;
    }
    os_mutex_unlock(g_pool_mu);
    return j.id;
}
