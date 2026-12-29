/*
 * Shared Cross-Platform ChanDesk Async Worker Pool, Disk Cache,
 * Bounded RAM Image LRU Cache, Clipboard Media Bridge & Config I/O (Pure C11).
 *
 * Built strictly on base/base_os.h, base/base_gif.h, and app/chan_api.h.
 * Zero libc headers/calls, zero OS headers.
 */

#include "base/base_prof.h"
#include "app/chan_jobs.h"
#include "app/chan_api.h"
#include "base/base_gif.h"
#include "app/chan_disk_cache.h"

/* ============================================================================
 * Constants & Internal Types
 * ============================================================================ */

enum {
    CHAN_WORKER_THREADS       = 7,
    CHAN_JOB_QUEUE_CAP        = 256,
    CHAN_CDN_ACTIVE_CAP       = 64,
    CHAN_HTTP_RES_CAP         = 64,
    CHAN_IMG_CACHE_SLOTS      = 256,
    CHAN_IMG_HT_SIZE          = 512,
    CHAN_IMG_HT_MASK          = 511,
    CHAN_IMG_THUMB_LIMIT      = 128,
    CHAN_IMG_MEDIA_LIMIT      = 3,
    CHAN_CACHE_PRUNE_MAX      = 4096,
};

#define CHAN_IMG_RAM_BUDGET_BYTES   ((u64)MB(16))
#define CHAN_DISK_THUMBS_CAP_BYTES  ((u64)MB(120))
#define CHAN_DISK_MEDIA_CAP_BYTES   ((u64)MB(250))

typedef u32 ChanJobKind;
enum {
    CHAN_JOB_HTTP         = 1,
    CHAN_JOB_IMAGE        = 2,
    CHAN_JOB_SAVE         = 3,
    CHAN_JOB_COPY_MEDIA   = 4,
    CHAN_JOB_PRUNE_CACHE  = 5,
    CHAN_JOB_DECODE_MEM   = 6,
    CHAN_JOB_UPD_CHECK    = 7,
    CHAN_JOB_UPD_DOWNLOAD = 8,
};

typedef struct {
    ChanJobKind  kind;
    u64          id;
    u32          req_gen;
    ChanHttpKind http_kind;
    char         url[URL_CAP];
    char         ims[LM_CAP];
    char         board[CHAN_BOARD_CAP];
    char         save_name[CHAN_SAVE_NAME_CAP];
    char         extra[UPD_VER_CAP];
    i64          thread_no;
    i32          tab_index;
    i32          max_w;
    i32          max_h;
    b32          is_thumb;
    u8          *raw_bytes;
    isize        raw_len;
} ChanWorkerJob;

typedef struct {
    b32  used;
    u64  key_hash;
    char url[URL_CAP];
    i32  max_w;
    i32  max_h;
} ChanCdnActive;

typedef u8 ChanImgSlotState;
enum {
    IMG_SLOT_EMPTY   = 0,
    IMG_SLOT_LOADING = 1,
    IMG_SLOT_READY   = 2,
    IMG_SLOT_FAILED  = 3,
};

typedef u8 ChanPoolState;
enum {
    POOL_STOPPED  = 0,
    POOL_RUNNING  = 1,
    POOL_STOPPING = 2,
};

typedef struct {
    u64              key_hash;
    ChanImgSlotState state;
    b32              is_thumb;
    u64              last_use;
    f64              last_use_sec;
    u64              mem_bytes;
    f64              failed_at;
    OS_DecodedImage  img;
    i32              anim_frame;
    f64              anim_next_t;
    char             label[CHAN_IMG_LABEL_CAP];
} ChanImgSlot;

/* ============================================================================
 * Pool, Cache & Status State
 * ============================================================================ */

static OS_Mutex       g_pool_mu;
static OS_Cond        g_pool_cv;
static OS_Cond        g_cdn_cv;
static OS_Thread      g_workers[CHAN_WORKER_THREADS];
static OS_Thread      g_cdn_thread;
static ChanPoolState  g_pool_state = POOL_STOPPED;

static ChanWorkerJob  g_job_q[CHAN_JOB_QUEUE_CAP];
static i32            g_job_head = 0;
static i32            g_job_tail = 0;
static i32            g_job_count = 0;
static u32            g_view_gen = 1;

static ChanWorkerJob  g_cdn_q[CHAN_JOB_QUEUE_CAP];
static i32            g_cdn_head = 0;
static i32            g_cdn_tail = 0;
static i32            g_cdn_count = 0;
static ChanCdnActive  g_cdn_active[CHAN_CDN_ACTIVE_CAP];

static ChanHttpResult g_http_res[CHAN_HTTP_RES_CAP];
static i32            g_res_head = 0;
static i32            g_res_tail = 0;
static i32            g_res_count = 0;
static u64            g_next_req_id = 1;

static ChanImgSlot    g_img_cache[CHAN_IMG_CACHE_SLOTS];
static i16            g_img_ht[CHAN_IMG_HT_SIZE];
static b32            g_img_ht_inited = 0;
static u64            g_img_use_tick = 1;
static u64            g_img_ram_bytes = 0;
static OS_DecodedImage *g_retired_imgs = 0;
static i32              g_retired_count = 0;
static i32              g_retired_cap = 0;

static b32            g_clip_has_status = 0;
static char           g_clip_status[ERR_CAP];
static b32            g_jobs_wakeup_pending = 0;

/* ============================================================================
 * Bounded RAM Image LRU Cache Helpers (Must hold g_pool_mu)
 * ============================================================================ */

static u64 chan_img_calc_bytes(const OS_DecodedImage *img) {
    if (!img || !img->pixels || img->w <= 0 || img->h <= 0) return 0;
    i32 frames = i32_max(1, img->frame_count);
    return (u64)img->w * (u64)img->h * (u64)frames * (u64)CHAN_BYTES_PER_PIXEL;
}

static void chan_img_ht_rebuild_locked(void) {
    for (i32 i = 0; i < CHAN_IMG_HT_SIZE; ++i) g_img_ht[i] = -1;
    g_img_ht_inited = 1;
    for (i32 i = 0; i < CHAN_IMG_CACHE_SLOTS; ++i) {
        if (g_img_cache[i].state == IMG_SLOT_EMPTY || g_img_cache[i].key_hash == 0) continue;
        u32 idx = (u32)(g_img_cache[i].key_hash & (u64)CHAN_IMG_HT_MASK);
        while (g_img_ht[idx] >= 0) idx = (idx + 1u) & (u32)CHAN_IMG_HT_MASK;
        g_img_ht[idx] = (i16)i;
    }
}

static i32 chan_img_ht_find_locked(u64 key_hash) {
    if (!g_img_ht_inited) chan_img_ht_rebuild_locked();
    u32 idx = (u32)(key_hash & (u64)CHAN_IMG_HT_MASK);
    for (i32 probe = 0; probe < CHAN_IMG_HT_SIZE; ++probe) {
        i16 slot = g_img_ht[idx];
        if (slot < 0) return -1;
        if (g_img_cache[slot].state != IMG_SLOT_EMPTY && g_img_cache[slot].key_hash == key_hash) return (i32)slot;
        idx = (idx + 1u) & (u32)CHAN_IMG_HT_MASK;
    }
    return -1;
}

static void chan_img_retire_locked(OS_DecodedImage *img) {
    if (!img->pixels && !img->delays_ms) return;
    if (g_retired_count >= g_retired_cap) {
        i32 ncap = (g_retired_cap > 0) ? (g_retired_cap * 2) : CHAN_IMG_CACHE_SLOTS;
        OS_DecodedImage *nb = (OS_DecodedImage *)os_mem_realloc(
            g_retired_imgs, (usize)ncap * sizeof(OS_DecodedImage));
        if (!nb) return;
        g_retired_imgs = nb;
        g_retired_cap = ncap;
    }
    g_retired_imgs[g_retired_count++] = *img;
    OS_DecodedImage zero = {0};
    *img = zero;
}

void chan_image_flush_retired(void) {
    if (g_pool_state == POOL_STOPPED) return;
    for (;;) {
        OS_DecodedImage batch[CHAN_RETIRED_BATCH_CAP];
        i32 n = 0;
        os_mutex_lock(g_pool_mu);
        while (g_retired_count > 0 && n < (i32)countof(batch)) {
            batch[n++] = g_retired_imgs[--g_retired_count];
        }
        os_mutex_unlock(g_pool_mu);
        if (n == 0) break;
        for (i32 i = 0; i < n; ++i) {
            os_decoded_image_free(&batch[i]);
        }
    }
}

static b32 chan_job_push_locked(const ChanWorkerJob *job) {
    if (g_job_count >= CHAN_JOB_QUEUE_CAP) return 0;
    g_job_q[g_job_tail] = *job;
    g_job_tail = (g_job_tail + 1) % CHAN_JOB_QUEUE_CAP;
    g_job_count++;
    return 1;
}

static void chan_img_slot_clear_locked(ChanImgSlot *s) {
    if (g_img_ram_bytes >= s->mem_bytes) {
        g_img_ram_bytes -= s->mem_bytes;
    } else {
        g_img_ram_bytes = 0;
    }
    chan_img_retire_locked(&s->img);
    ChanImgSlot zero = {0};
    *s = zero;
    g_img_ht_inited = 0;
}

static void chan_img_label_from_url(const char *url, char out[CHAN_IMG_LABEL_CAP]) {
    out[0] = 0;
    if (!url || !url[0]) return;
    const char *end = url + cstr_len(url);
    const char *q = cstr_find_char(url, '?');
    if (q && q < end) end = q;
    const char *sl = cstr_find_last_char(url, '/');
    const char *base = (sl && sl + 1 < end) ? (sl + 1) : url;
    if (sl && sl > url) {
        const char *prev = sl - 1;
        while (prev > url && *prev != '/') --prev;
        if (*prev == '/') prev++;
        isize blen = (isize)(sl - prev);
        if (blen > 0 && blen <= CHAN_BOARD_CAP) base = prev;
    }
    cstr_copy(out, CHAN_IMG_LABEL_CAP, str_make(base, (isize)(end - base)));
}

static ChanImgSlot *chan_img_alloc_slot_locked(u64 key_hash, const char *url, b32 is_thumb, f64 now_sec) {
    i32 free_slot = -1;
    i32 lru_slot = -1;
    u64 oldest = ~(u64)0;
    for (i32 i = 0; i < CHAN_IMG_CACHE_SLOTS; ++i) {
        ChanImgSlot *s = &g_img_cache[i];
        if (s->state == IMG_SLOT_EMPTY && free_slot < 0) free_slot = i;
        if (s->state != IMG_SLOT_EMPTY && s->state != IMG_SLOT_LOADING && s->last_use < oldest) {
            oldest = s->last_use;
            lru_slot = i;
        }
    }
    i32 target = (free_slot >= 0) ? free_slot : lru_slot;
    if (target < 0) return 0;
    ChanImgSlot *s = &g_img_cache[target];
    chan_img_slot_clear_locked(s);
    s->key_hash = key_hash;
    s->state = IMG_SLOT_LOADING;
    s->is_thumb = is_thumb;
    s->last_use = ++g_img_use_tick;
    s->last_use_sec = now_sec;
    chan_img_label_from_url(url, s->label);
    g_img_ht_inited = 0;
    return s;
}

static void chan_img_evict_if_needed_locked(b32 is_thumb, u64 keep_key_hash) {
    i32 count = 0;
    i32 limit = is_thumb ? CHAN_IMG_THUMB_LIMIT : CHAN_IMG_MEDIA_LIMIT;
    for (i32 i = 0; i < CHAN_IMG_CACHE_SLOTS; ++i) {
        ChanImgSlot *s = &g_img_cache[i];
        if (s->state != IMG_SLOT_EMPTY && s->state != IMG_SLOT_LOADING && s->is_thumb == is_thumb) {
            count++;
        }
    }
    while (count > limit) {
        i32 victim = -1;
        u64 oldest = ~(u64)0;
        for (i32 i = 0; i < CHAN_IMG_CACHE_SLOTS; ++i) {
            ChanImgSlot *s = &g_img_cache[i];
            if (s->state != IMG_SLOT_EMPTY && s->state != IMG_SLOT_LOADING && s->is_thumb == is_thumb &&
                s->key_hash != keep_key_hash && s->last_use < oldest) {
                oldest = s->last_use;
                victim = i;
            }
        }
        if (victim < 0) break;
        chan_img_slot_clear_locked(&g_img_cache[victim]);
        count--;
    }

    /* Evict full-size media BEFORE thumbnails when over RAM budget so hover media never blanks thumbnails */
    while (g_img_ram_bytes > CHAN_IMG_RAM_BUDGET_BYTES) {
        i32 victim = -1;
        u64 oldest = ~(u64)0;
        for (i32 pass = 0; pass < 2 && victim < 0; ++pass) {
            b32 target_thumb = (pass == 1);
            for (i32 i = 0; i < CHAN_IMG_CACHE_SLOTS; ++i) {
                ChanImgSlot *s = &g_img_cache[i];
                if (s->state != IMG_SLOT_EMPTY && s->state != IMG_SLOT_LOADING && s->mem_bytes > 0 && s->is_thumb == target_thumb &&
                    s->key_hash != keep_key_hash && s->last_use < oldest) {
                    oldest = s->last_use;
                    victim = i;
                }
            }
        }
        if (victim < 0) break;
        chan_img_slot_clear_locked(&g_img_cache[victim]);
    }
}

static void chan_set_clip_status_and_wake(const char *msg) {
    os_mutex_lock(g_pool_mu);
    if (msg && msg[0]) {
        cstr_copy_cstr(g_clip_status, (isize)sizeof(g_clip_status), msg);
        g_clip_has_status = 1;
    }
    g_jobs_wakeup_pending = 1;
    os_mutex_unlock(g_pool_mu);
    os_wake_event_loop();
}

/* ============================================================================
 * Worker Job Execution
 * ============================================================================ */

static void chan_exec_http_job(const ChanWorkerJob *job) {
    ArenaTemp scratch = scratch_begin(0, 0);
    ChanHttpResult *res = arena_new(scratch.arena, ChanHttpResult);
    res->req_id = job->id;
    res->kind = job->http_kind;
    res->thread_no = job->thread_no;
    res->tab_index = job->tab_index;
    cstr_copy_cstr(res->board, (isize)sizeof(res->board), job->board);

    u8 *body = 0;
    isize len = 0;
    i32 status = 0;
    const char *net_lbl = (job->http_kind == CHAN_HTTP_BOARDS)  ? "http_boards_net"
                        : (job->http_kind == CHAN_HTTP_CATALOG) ? "http_catalog_net"
                        : (job->http_kind == CHAN_HTTP_THREAD)  ? "http_thread_net"
                        : "http_embed_net";
    prof_begin_len(net_lbl, cstr_len(net_lbl));
    b32 ok = os_http_get_sync(job->url, job->ims[0] ? job->ims : 0, MB(CHAN_IMG_RAM_MB),
                              &body, &len, &status, res->last_modified, res->error);
    PROF_END();
    res->status_code = status;

    if (ok && status == HTTP_NOT_MODIFIED) {
        res->not_modified = 1;
        os_mem_free(body);
    } else if (ok && status == HTTP_OK) {
        if (body && len > 0) {
            chan_parse_http_body(job->http_kind, job->board, job->thread_no, body, len, res);
            if (res->parsed_ok && job->http_kind == CHAN_HTTP_CATALOG) {
                chan_prefetch_catalog_thumbs(&res->catalog, CHAN_DEFAULT_THUMB_MAX, CHAN_DEFAULT_PREFETCH_N);
            }
        }
        os_mem_free(body);
    } else {
        os_mem_free(body);
        if (!res->error[0]) {
            cstr_fmt(res->error, (isize)sizeof(res->error), "HTTP %d", status);
        }
    }

    os_mutex_lock(g_pool_mu);
    if (g_res_count < CHAN_HTTP_RES_CAP) {
        g_http_res[g_res_tail] = *res;
        g_res_tail = (g_res_tail + 1) % CHAN_HTTP_RES_CAP;
        g_res_count++;
    } else {
        chan_http_result_free(res);
    }
    g_jobs_wakeup_pending = 1;
    os_mutex_unlock(g_pool_mu);
    scratch_end(scratch);
    os_wake_event_loop();
}

static void chan_finish_image_decode(u64 key_hash, b32 is_thumb, b32 ok, OS_DecodedImage dec) {
    os_mutex_lock(g_pool_mu);
    for (i32 i = 0; i < CHAN_IMG_CACHE_SLOTS; ++i) {
        ChanImgSlot *s = &g_img_cache[i];
        if (s->state != IMG_SLOT_EMPTY && s->key_hash == key_hash) {
            if (ok && dec.pixels && dec.w > 0 && dec.h > 0) {
                if (g_img_ram_bytes >= s->mem_bytes) g_img_ram_bytes -= s->mem_bytes;
                else g_img_ram_bytes = 0;
                chan_img_retire_locked(&s->img);
                s->img = dec;
                s->mem_bytes = chan_img_calc_bytes(&s->img);
                g_img_ram_bytes += s->mem_bytes;
                s->state = IMG_SLOT_READY;
                s->failed_at = 0.0;
                s->last_use_sec = os_now_sec();
                s->anim_frame = 0;
                i32 d0 = (dec.delays_ms && dec.delays_ms[0] >= CHAN_GIF_MIN_DELAY_MS) ? dec.delays_ms[0] : CHAN_GIF_DEF_DELAY_MS;
                s->anim_next_t = s->last_use_sec + (f64)d0 * kMsToSec;
                OS_DecodedImage zero_dec = {0};
                dec = zero_dec;
            } else {
                s->state = IMG_SLOT_FAILED;
                s->failed_at = os_now_sec();
            }
            break;
        }
    }
    os_decoded_image_free(&dec);
    chan_img_evict_if_needed_locked(is_thumb, key_hash);
    g_jobs_wakeup_pending = 1;
    os_mutex_unlock(g_pool_mu);
    os_wake_event_loop();
}

static void chan_exec_decode_mem_job(const ChanWorkerJob *job) {
    OS_DecodedImage dec = {0};
    b32 ok = 0;
    if (job->raw_bytes && job->raw_len > 0) {
        PROF_BEGIN("img_decode");
        ok = os_decode_image(job->raw_bytes, job->raw_len, job->max_w, job->max_h, &dec);
        PROF_END();
    }
    os_mem_free(job->raw_bytes);
    chan_finish_image_decode(job->id, job->is_thumb, ok, dec);
}

static void chan_exec_image_job(const ChanWorkerJob *job) {
    u8 *bytes = 0;
    isize blen = 0;
    OS_DecodedImage dec = {0};
    b32 ok = 0;

    if (job->is_thumb) {
        if (chan_media_read_disk_cache(job->url, 1, &bytes, &blen)) {
            PROF_BEGIN("img_decode");
            ok = os_decode_image(bytes, blen, job->max_w, job->max_h, &dec);
            PROF_END();
            os_mem_free(bytes);
            if (ok) {
                chan_finish_image_decode(job->id, 1, ok, dec);
                return;
            }
            /* Evict corrupt/truncated disk thumbnail and fall through to CDN re-fetch */
            char bad_path[CHAN_CACHE_PATH_CAP];
            chan_media_cache_path(job->url, 1, bad_path, (isize)sizeof(bad_path));
            os_fs_remove(bad_path);
            bytes = 0;
            blen = 0;
        }
        os_mutex_lock(g_pool_mu);
        if (g_cdn_count < CHAN_JOB_QUEUE_CAP) {
            g_cdn_q[g_cdn_tail] = *job;
            g_cdn_tail = (g_cdn_tail + 1) % CHAN_JOB_QUEUE_CAP;
            g_cdn_count++;
            os_cond_signal(g_cdn_cv);
        } else {
            i32 slot = chan_img_ht_find_locked(job->id);
            if (slot >= 0) {
                g_img_cache[slot].state = IMG_SLOT_FAILED;
                g_img_cache[slot].failed_at = os_now_sec();
            }
        }
        os_mutex_unlock(g_pool_mu);
        os_http_batch_wake();
        return;
    }

    char cpath[CHAN_CACHE_PATH_CAP];
    chan_media_cache_path(job->url, 0, cpath, (isize)sizeof(cpath));
    if (chan_media_read_disk_cache(job->url, 0, &bytes, &blen)) {
        PROF_BEGIN("img_decode");
        ok = os_decode_image(bytes, blen, job->max_w, job->max_h, &dec);
        PROF_END();
        os_mem_free(bytes);
        bytes = 0;
        blen = 0;
        if (!ok) {
            /* Evict stale/truncated cached file so a single fresh download can heal it */
            os_fs_remove(cpath);
        }
    }
    if (!ok && chan_media_download_to_cache(job->url, 0, cpath, (isize)sizeof(cpath), &bytes, &blen)) {
        PROF_BEGIN("img_decode");
        ok = os_decode_image(bytes, blen, job->max_w, job->max_h, &dec);
        PROF_END();
        os_mem_free(bytes);
    }
    chan_finish_image_decode(job->id, 0, ok, dec);
}

#include "app/chan_updater_jobs.h"

static i32 chan_job_priority(const ChanWorkerJob *j) {
    if (j->kind == CHAN_JOB_HTTP) return CHAN_JOB_PRI_HIGH;
    if (j->kind == CHAN_JOB_IMAGE && !j->is_thumb) return CHAN_JOB_PRI_HIGH;
    if (j->kind == CHAN_JOB_SAVE || j->kind == CHAN_JOB_COPY_MEDIA) return CHAN_JOB_PRI_MED;
    if (j->kind == CHAN_JOB_IMAGE) return CHAN_JOB_PRI_THUMB;
    return CHAN_JOB_PRI_LOW;
}

static ChanWorkerJob chan_pop_best_job_locked(void) {
    i32 best_pos = 0;
    i32 best_pri = CHAN_JOB_PRI_SENTINEL;
    u32 best_gen = 0;
    for (i32 k = 0; k < g_job_count; ++k) {
        i32 idx = (g_job_head + k) % CHAN_JOB_QUEUE_CAP;
        const ChanWorkerJob *j = &g_job_q[idx];
        i32 pri = chan_job_priority(j);
        /* For thumbnails (pri == 2): prefer newest view_gen, FIFO top-to-bottom within same gen! */
        if (pri < best_pri || (pri == CHAN_JOB_PRI_THUMB && best_pri == CHAN_JOB_PRI_THUMB && j->req_gen > best_gen)) {
            best_pri = pri;
            best_gen = j->req_gen;
            best_pos = k;
        }
    }
    i32 chosen = (g_job_head + best_pos) % CHAN_JOB_QUEUE_CAP;
    ChanWorkerJob job = g_job_q[chosen];
    for (i32 k = best_pos; k + 1 < g_job_count; ++k) {
        i32 dst = (g_job_head + k) % CHAN_JOB_QUEUE_CAP;
        i32 src = (g_job_head + k + 1) % CHAN_JOB_QUEUE_CAP;
        g_job_q[dst] = g_job_q[src];
    }
    g_job_count--;
    g_job_tail = (g_job_head + g_job_count) % CHAN_JOB_QUEUE_CAP;
    return job;
}

static void chan_worker_main(void *arg) {
    char wname[CHAN_WORKER_NAME_CAP];
    cstr_fmt(wname, (isize)sizeof(wname), "Worker-%lld", (i64)(uptr)arg);
    prof_name_thread(wname);
    for (;;) {
        ArenaTemp scratch = scratch_begin(0, 0);
        ChanWorkerJob *job = arena_push_raw(scratch.arena, ChanWorkerJob, 1);
        os_mutex_lock(g_pool_mu);
        while (g_job_count == 0 && g_pool_state != POOL_STOPPING) {
            os_cond_wait(g_pool_cv, g_pool_mu);
        }
        if (g_pool_state == POOL_STOPPING) {
            os_mutex_unlock(g_pool_mu);
            scratch_end(scratch);
            break;
        }
        *job = chan_pop_best_job_locked();
        os_mutex_unlock(g_pool_mu);

        switch (job->kind) {
            case CHAN_JOB_HTTP:       chan_exec_http_job(job); break;
            case CHAN_JOB_IMAGE:      chan_exec_image_job(job); break;
            case CHAN_JOB_DECODE_MEM: chan_exec_decode_mem_job(job); break;
            case CHAN_JOB_SAVE:         chan_exec_save_job(job); break;
            case CHAN_JOB_COPY_MEDIA:   chan_exec_copy_media_job(job); break;
            case CHAN_JOB_UPD_CHECK:    chan_exec_upd_check_job(job); break;
            case CHAN_JOB_UPD_DOWNLOAD: chan_exec_upd_download_job(job); break;
            case CHAN_JOB_PRUNE_CACHE:
                PROF_BEGIN("cache_prune_job");
                chan_media_cache_prune_dir(g_thumbs_dir, CHAN_DISK_THUMBS_CAP_BYTES, CHAN_CACHE_PRUNE_MAX);
                chan_media_cache_prune_dir(g_media_dir, CHAN_DISK_MEDIA_CAP_BYTES, CHAN_CACHE_PRUNE_MAX);
                PROF_END();
                break;
            default: break;
        }
        scratch_end(scratch);
    }
}

/* ============================================================================
 * Public Job Pool API
 * ============================================================================ */

void chan_jobs_init(void) {
    if (g_pool_state != POOL_STOPPED) return;
    chan_init_cache_dirs();

    g_pool_mu = os_mutex_create();
    g_pool_cv = os_cond_create();
    g_cdn_cv = os_cond_create();
    g_job_head = 0;
    g_job_tail = 0;
    g_job_count = 0;
    g_cdn_head = 0;
    g_cdn_tail = 0;
    g_cdn_count = 0;
    mem_zero(g_cdn_active, sizeof(g_cdn_active));
    g_res_head = 0;
    g_res_tail = 0;
    g_res_count = 0;
    g_img_ram_bytes = 0;
    g_clip_has_status = 0;
    g_clip_status[0] = 0;
    g_jobs_wakeup_pending = 0;
    g_pool_state = POOL_RUNNING;

    g_cdn_thread = os_thread_spawn(chan_cdn_thread_main, 0);
    for (i32 i = 0; i < CHAN_WORKER_THREADS; ++i) {
        g_workers[i] = os_thread_spawn(chan_worker_main, (void *)(uptr)i);
    }
}

void chan_schedule_cache_prune(void) {
    if (g_pool_state == POOL_STOPPED) return;
    ChanWorkerJob prune = {0};
    prune.kind = CHAN_JOB_PRUNE_CACHE;
    os_mutex_lock(g_pool_mu);
    if (chan_job_push_locked(&prune)) os_cond_signal(g_pool_cv);
    os_mutex_unlock(g_pool_mu);
}

void chan_jobs_shutdown(void) {
    if (g_pool_state == POOL_STOPPED) return;

    os_mutex_lock(g_pool_mu);
    g_pool_state = POOL_STOPPING;
    os_cond_broadcast(g_pool_cv);
    os_cond_broadcast(g_cdn_cv);
    os_mutex_unlock(g_pool_mu);
    os_http_batch_wake();

    os_thread_join(g_cdn_thread);
    g_cdn_thread.h = 0;
    for (i32 i = 0; i < CHAN_WORKER_THREADS; ++i) {
        os_thread_join(g_workers[i]);
        g_workers[i].h = 0;
    }

    for (i32 k = 0; k < g_job_count; ++k) {
        ChanWorkerJob *j = &g_job_q[(g_job_head + k) % CHAN_JOB_QUEUE_CAP];
        if (j->raw_bytes) {
            os_mem_free(j->raw_bytes);
            j->raw_bytes = 0;
        }
    }
    for (i32 i = 0; i < CHAN_IMG_CACHE_SLOTS; ++i) {
        if (g_img_cache[i].state != IMG_SLOT_EMPTY) chan_img_slot_clear_locked(&g_img_cache[i]);
    }
    chan_image_flush_retired();
    os_mem_free(g_retired_imgs);
    g_retired_imgs = 0;
    g_retired_count = 0;
    g_retired_cap = 0;
    g_img_ram_bytes = 0;
    for (i32 i = 0; i < g_res_count; ++i) {
        chan_http_result_free(&g_http_res[(g_res_head + i) % CHAN_HTTP_RES_CAP]);
    }
    g_res_head = 0;
    g_res_tail = 0;
    g_res_count = 0;
    g_job_head = 0;
    g_job_tail = 0;
    g_job_count = 0;
    g_cdn_head = 0;
    g_cdn_tail = 0;
    g_cdn_count = 0;
    g_clip_has_status = 0;
    g_jobs_wakeup_pending = 0;
    os_cond_destroy(g_cdn_cv);
    os_cond_destroy(g_pool_cv);
    os_mutex_destroy(g_pool_mu);
    g_cdn_cv.h = 0;
    g_pool_cv.h = 0;
    g_pool_mu.h = 0;
    g_pool_state = POOL_STOPPED;
}

b32 chan_jobs_take_wakeup(void) {
    if (g_pool_state == POOL_STOPPED) return 0;
    os_mutex_lock(g_pool_mu);
    b32 woke = g_jobs_wakeup_pending;
    g_jobs_wakeup_pending = 0;
    os_mutex_unlock(g_pool_mu);
    return woke;
}

u64 chan_http_fetch_async(ChanHttpKind kind, const char *url, const char *if_modified_since,
                          const char *board, i64 thread_no, i32 tab_index) {
    if (g_pool_state == POOL_STOPPED) chan_jobs_init();

    os_mutex_lock(g_pool_mu);
    u64 id = g_next_req_id++;
    ChanWorkerJob j = {0};
    j.kind = CHAN_JOB_HTTP;
    j.id = id;
    j.http_kind = kind;
    cstr_copy_cstr(j.url, (isize)sizeof(j.url), url ? url : "");
    if (if_modified_since) cstr_copy_cstr(j.ims, (isize)sizeof(j.ims), if_modified_since);
    if (board) cstr_copy_cstr(j.board, (isize)sizeof(j.board), board);
    j.thread_no = thread_no;
    j.tab_index = tab_index;
    b32 pushed = chan_job_push_locked(&j);
    if (pushed) os_cond_signal(g_pool_cv);
    os_mutex_unlock(g_pool_mu);
    return pushed ? id : 0;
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

ChanImageView chan_image_request(u64 key_hash, const char *url, i32 max_w, i32 max_h,
                                 b32 is_thumb, f64 now_sec, b32 *out_needs_redraw) {
    ChanImageView view = {0};
    view.key_hash = key_hash;
    if (!url || !url[0] || key_hash == 0) return view;
    if (g_pool_state == POOL_STOPPED) chan_jobs_init();

    os_mutex_lock(g_pool_mu);
    g_img_use_tick++;

    i32 hit = chan_img_ht_find_locked(key_hash);
    if (hit >= 0) {
        ChanImgSlot *s = &g_img_cache[hit];
        s->last_use = g_img_use_tick;
        s->last_use_sec = now_sec;
        /* Retry transient failures after 3s instead of leaving a permanent gray box */
        if (s->state == IMG_SLOT_FAILED && (now_sec - s->failed_at) >= (f64)CHAN_IMG_RETRY_SEC && g_job_count < CHAN_JOB_QUEUE_CAP) {
            s->state = IMG_SLOT_LOADING;
            ChanWorkerJob j = {0};
            j.kind = CHAN_JOB_IMAGE;
            j.id = key_hash;
            j.req_gen = g_view_gen;
            cstr_copy_cstr(j.url, (isize)sizeof(j.url), url);
            j.max_w = max_w;
            j.max_h = max_h;
            j.is_thumb = is_thumb;
            if (chan_job_push_locked(&j)) os_cond_signal(g_pool_cv);
            os_mutex_unlock(g_pool_mu);
            return view;
        }
        if (s->state == IMG_SLOT_READY && s->img.pixels) {
            if (s->img.frame_count > 1 && s->img.delays_ms) {
                if (now_sec >= s->anim_next_t) {
                    s->anim_frame = (s->anim_frame + 1) % s->img.frame_count;
                    i32 d_ms = s->img.delays_ms[s->anim_frame];
                    if (d_ms < CHAN_GIF_MIN_DELAY_MS) d_ms = CHAN_GIF_DEF_DELAY_MS;
                    s->anim_next_t = now_sec + (f64)d_ms * kMsToSec;
                }
                if (out_needs_redraw) *out_needs_redraw = 1;
            }
            usize frame_off = (usize)s->anim_frame * (usize)s->img.w * (usize)s->img.h;
            view.pixels = s->img.pixels + frame_off;
            view.w = s->img.w;
            view.h = s->img.h;
            view.ready = 1;
            view.is_animated = (s->img.frame_count > 1);
            view.frame_count = s->img.frame_count;
        }
        view.failed = (s->state == IMG_SLOT_FAILED);
        os_mutex_unlock(g_pool_mu);
        return view;
    }

    if (g_job_count < CHAN_JOB_QUEUE_CAP && chan_img_alloc_slot_locked(key_hash, url, is_thumb, now_sec)) {
        ChanWorkerJob j = {0};
        j.kind = CHAN_JOB_IMAGE;
        j.id = key_hash;
        j.req_gen = g_view_gen;
        cstr_copy_cstr(j.url, (isize)sizeof(j.url), url);
        j.max_w = max_w;
        j.max_h = max_h;
        j.is_thumb = is_thumb;
        if (chan_job_push_locked(&j)) os_cond_signal(g_pool_cv);
    }
    os_mutex_unlock(g_pool_mu);
    return view;
}

void chan_image_bump_view_gen(void) {
    if (g_pool_state == POOL_STOPPED) return;
    os_mutex_lock(g_pool_mu);
    g_view_gen++;
    /* Drop still-queued stale thumbnails from the previous board so workers focus on the new board */
    i32 write_k = 0;
    for (i32 k = 0; k < g_job_count; ++k) {
        i32 src = (g_job_head + k) % CHAN_JOB_QUEUE_CAP;
        ChanWorkerJob j = g_job_q[src];
        if (j.kind == CHAN_JOB_IMAGE && j.is_thumb && (i32)(j.req_gen - g_view_gen) < 0) {
            i32 slot = chan_img_ht_find_locked(j.id);
            if (slot >= 0 && g_img_cache[slot].state == IMG_SLOT_LOADING) {
                chan_img_slot_clear_locked(&g_img_cache[slot]);
            }
            continue;
        }
        i32 dst = (g_job_head + write_k) % CHAN_JOB_QUEUE_CAP;
        g_job_q[dst] = j;
        write_k++;
    }
    g_job_count = write_k;
    g_job_tail = (g_job_head + g_job_count) % CHAN_JOB_QUEUE_CAP;

    i32 cwrite = 0;
    for (i32 k = 0; k < g_cdn_count; ++k) {
        ChanWorkerJob j = g_cdn_q[(g_cdn_head + k) % CHAN_JOB_QUEUE_CAP];
        if ((i32)(j.req_gen - g_view_gen) < 0) {
            i32 slot = chan_img_ht_find_locked(j.id);
            if (slot >= 0 && g_img_cache[slot].state == IMG_SLOT_LOADING) {
                chan_img_slot_clear_locked(&g_img_cache[slot]);
            }
            continue;
        }
        g_cdn_q[(g_cdn_head + cwrite) % CHAN_JOB_QUEUE_CAP] = j;
        cwrite++;
    }
    g_cdn_count = cwrite;
    g_cdn_tail = (g_cdn_head + g_cdn_count) % CHAN_JOB_QUEUE_CAP;
    os_mutex_unlock(g_pool_mu);
}

void chan_prefetch_catalog_thumbs(const CatalogData *cat, i32 thumb_max, i32 max_count) {
    if (!cat || !cat->threads || cat->thread_count <= 0) return;
    if (g_pool_state == POOL_STOPPED) chan_jobs_init();
    isize lim = isize_min(cat->thread_count, (isize)max_count);
    i32 added = 0;
    f64 now_sec = os_now_sec();
    os_mutex_lock(g_pool_mu);
    for (isize i = 0; i < lim && g_job_count < CHAN_JOB_QUEUE_CAP; ++i) {
        const Post *p = &cat->threads[i];
        if (!post_has_media(p) || p->thumb_url.len <= 0 || p->thumb_hash == 0) continue;
        if (chan_img_ht_find_locked(p->thumb_hash) >= 0) continue;
        ChanWorkerJob j = {0};
        cstr_copy(j.url, (isize)sizeof(j.url), p->thumb_url);
        if (!chan_img_alloc_slot_locked(p->thumb_hash, j.url, 1, now_sec)) break;

        j.kind = CHAN_JOB_IMAGE;
        j.id = p->thumb_hash;
        j.req_gen = g_view_gen;
        j.max_w = thumb_max;
        j.max_h = thumb_max;
        j.is_thumb = 1;
        if (chan_job_push_locked(&j)) added++;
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
    for (isize i = 0; i < td->post_count && added < max_count && g_job_count < CHAN_JOB_QUEUE_CAP; ++i) {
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

void chan_image_evict_idle(f64 now_sec, f64 max_media_idle_sec, f64 max_thumb_idle_sec) {
    if (g_pool_state == POOL_STOPPED) return;
    b32 freed_any = 0;
    os_mutex_lock(g_pool_mu);
    for (i32 i = 0; i < CHAN_IMG_CACHE_SLOTS; ++i) {
        ChanImgSlot *s = &g_img_cache[i];
        if (s->state == IMG_SLOT_EMPTY || s->state == IMG_SLOT_LOADING || s->mem_bytes == 0) continue;
        f64 lim = s->is_thumb ? max_thumb_idle_sec : max_media_idle_sec;
        if (lim > 0.0 && s->last_use_sec > 0.0 && (now_sec - s->last_use_sec) >= lim) {
            chan_img_slot_clear_locked(s);
            freed_any = 1;
        }
    }
    os_mutex_unlock(g_pool_mu);
    if (freed_any) {
        chan_image_flush_retired();
        os_mem_trim();
    }
}

void chan_image_clear_ram_cache(void) {
    if (g_pool_state == POOL_STOPPED) return;
    os_mutex_lock(g_pool_mu);
    for (i32 i = 0; i < CHAN_IMG_CACHE_SLOTS; ++i) {
        if (g_img_cache[i].state != IMG_SLOT_EMPTY && g_img_cache[i].state != IMG_SLOT_LOADING) chan_img_slot_clear_locked(&g_img_cache[i]);
    }
    os_mutex_unlock(g_pool_mu);
    chan_image_flush_retired();
    os_mem_trim();
}

isize chan_image_ram_snapshot(ChanImgRamItem *out, isize cap, u64 *out_retired_bytes) {
    u64 retired = 0;
    isize count = 0;
    if (g_pool_state == POOL_STOPPED) {
        if (out_retired_bytes) *out_retired_bytes = 0;
        return 0;
    }
    os_mutex_lock(g_pool_mu);
    for (i32 i = 0; i < CHAN_IMG_CACHE_SLOTS; ++i) {
        const ChanImgSlot *s = &g_img_cache[i];
        if (s->state != IMG_SLOT_READY || s->mem_bytes == 0) continue;
        if (out && count < cap) {
            ChanImgRamItem *dst = &out[count];
            dst->key_hash = s->key_hash;
            dst->mem_bytes = s->mem_bytes;
            dst->w = s->img.w;
            dst->h = s->img.h;
            dst->frame_count = i32_max(1, s->img.frame_count);
            dst->is_thumb = s->is_thumb;
            cstr_copy_cstr(dst->label, CHAN_IMG_LABEL_CAP, s->label);
        }
        count++;
    }
    for (i32 i = 0; i < g_retired_count; ++i) {
        retired += chan_img_calc_bytes(&g_retired_imgs[i]);
    }
    os_mutex_unlock(g_pool_mu);
    if (out_retired_bytes) *out_retired_bytes = retired;
    return count;
}

static void chan_enqueue_url_job(ChanJobKind kind, const char *url, const char *save_name) {
    if (!url || !url[0]) return;
    if (g_pool_state == POOL_STOPPED) chan_jobs_init();
    ChanWorkerJob j = {0};
    j.kind = kind;
    cstr_copy_cstr(j.url, (isize)sizeof(j.url), url);
    if (save_name) cstr_copy_cstr(j.save_name, (isize)sizeof(j.save_name), save_name);
    os_mutex_lock(g_pool_mu);
    if (chan_job_push_locked(&j)) os_cond_signal(g_pool_cv);
    os_mutex_unlock(g_pool_mu);
}

void chan_save_media_async(const char *url, const char *suggested_filename) {
    chan_enqueue_url_job(CHAN_JOB_SAVE, url, suggested_filename);
}

void chan_clipboard_copy_media_async(const char *url) {
    chan_enqueue_url_job(CHAN_JOB_COPY_MEDIA, url, 0);
}

b32 chan_clipboard_poll_status(char out_msg[ERR_CAP]) {
    if (g_pool_state == POOL_STOPPED || !out_msg) return 0;
    b32 got = 0;
    os_mutex_lock(g_pool_mu);
    if (g_clip_has_status) {
        cstr_copy_cstr(out_msg, ERR_CAP, g_clip_status);
        g_clip_has_status = 0;
        got = 1;
    }
    os_mutex_unlock(g_pool_mu);
    return got;
}
