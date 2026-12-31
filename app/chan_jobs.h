#pragma once

/*
 * ChanDesk Async Job & Media Cache Contract (Shared Across Linux & Windows).
 * Keeps platform/ 100% free of 4chan domain types.
 */

#include "base/base_updater.h"
#include "base/base_ui_textarea.h"
#include "gen/containers.h"
#include "app/chan_post_api.h"

enum {
    CHAN_RETIRED_BATCH_CAP   = 32,
    CHAN_SAVE_NAME_CAP       = 160,
    CHAN_BYTES_PER_PIXEL     = 4,
    CHAN_DEFAULT_THUMB_MAX       = 148,
    CHAN_DEFAULT_OP_THUMB_MAX    = 250,
    CHAN_DEFAULT_REPLY_THUMB_MAX = 125,
    CHAN_DEFAULT_PREFETCH_N      = 36,
    CHAN_THREAD_THUMB_PREFETCH_N = 32,
    CHAN_HOVER_THUMB_PREFETCH_N  = 12,
    CHAN_THROTTLE_RETRY_MAX      = 2,
    CHAN_GIF_MIN_DELAY_MS        = 20,
    CHAN_GIF_DEF_DELAY_MS        = 80,
    CHAN_JOB_PRI_HIGH            = 0,
    CHAN_JOB_PRI_THUMB_VIS       = 1,
    CHAN_JOB_PRI_MED             = 2,
    CHAN_JOB_PRI_THUMB_NEAR      = 3,
    CHAN_JOB_PRI_THUMB_BG        = 4,
    CHAN_JOB_PRI_LOW             = 5,
    CHAN_JOB_PRI_SENTINEL        = 99,
    CHAN_WORKER_NAME_CAP     = 24,
    CHAN_IMG_RETRY_SEC       = 3,
    CHAN_CACHE_BOARD_CAP     = 24,
    CHAN_EXT_BUF_CAP         = 8,
    CHAN_EXT_MAX_LEN         = 6,
    CHAN_SHELL_GAP_FACTOR    = 3,
    CHAN_DOWNLOAD_PATH_CAP   = 768,
    CHAN_PRUNE_PATH_CAP      = 800,
    CHAN_CLIP_MIN_BYTES      = 8,
    CHAN_PNG_SIG_LEN         = 4,
    CHAN_GIF_SIG_LEN         = 4,
    CHAN_RESV_WIN_LEN        = 4,
    CHAN_RESV_PFX_LEN        = 3,
    CHAN_CACHE_PATH_CAP      = 600,
    CHAN_CONFIG_MAX_KB       = 256,
    CHAN_UNKNOWN_AGE_SEC     = 999999999,
    CHAN_LM_FILE_MAX_BYTES   = 128,
    CHAN_IMG_RAM_MB          = 16,
    CHAN_THUMB_MAX_MB        = 4,
    CHAN_BOARDS_MAX_MB       = 4,
    CHAN_FNV_OFFSET_LO       = 0,
    CHAN_IMG_LABEL_CAP       = 48,
};

static const f64 kMsToSec = 0.001;
static const u64 kFnvSeed1 = 0xcbf29ce484222325ull;
static const u64 kFnvSeed2 = 0x84222325cbf29ce4ull;

typedef struct {
    Arena  arena;
    char   board[CHAN_BOARD_CAP];
    Post  *threads;
    isize  thread_count;
    f64    fetched_at;
    char   last_modified[LM_CAP];
} CatalogData;

typedef struct {
    Arena      arena;
    char       board[CHAN_BOARD_CAP];
    i64        op_no;
    Post      *posts;
    isize      post_count;
    PostIdxMap idx_map;
    char       last_modified[LM_CAP];
    i32        unread_from_idx;
} ThreadData;

static inline i32 thread_find_post_idx(const ThreadData *td, i64 post_no) {
    if (!td || post_no <= 0) return IDX_NONE;
    i32 *slot = post_idx_map_get(&td->idx_map, post_no);
    return slot ? *slot : IDX_NONE;
}

static inline const Post *thread_find_post(const ThreadData *td, i64 post_no) {
    i32 idx = thread_find_post_idx(td, post_no);
    return (idx >= 0 && idx < td->post_count) ? &td->posts[idx] : 0;
}

typedef struct {
    u64        key_hash;
    const u32 *pixels;
    i32        w;
    i32        h;
    b32        ready;
    b32        failed;
    b32        is_animated;
    i32        frame_count;
} ChanImageView;

typedef u32 ChanHttpKind;
enum {
    CHAN_HTTP_BOARDS           = 1,
    CHAN_HTTP_CATALOG          = 2,
    CHAN_HTTP_THREAD           = 3,
    CHAN_HTTP_EMBED_YOUTUBE    = 4,
    CHAN_HTTP_EMBED_X          = 5,
    CHAN_HTTP_PREFETCH_CATALOG = 6,
    CHAN_HTTP_PREFETCH_THREAD  = 7,
};

typedef struct {
    u64          req_id;
    ChanHttpKind kind;
    i32          status_code;
    char         last_modified[LM_CAP];
    char         error[ERR_CAP];
    char         board[CHAN_BOARD_CAP];
    i64          thread_no;
    i32          tab_index;
    b32          not_modified;

    b32          parsed_ok;
    Arena        boards_arena;
    Board       *boards;
    isize        board_count;
    CatalogData  catalog;
    ThreadData   thread;
    EmbedMeta    embed_meta;
} ChanHttpResult;

/* Implemented in app/chan_jobs.c (or mocked in app/test_core.c) */
typedef struct {
    u64 starts, throttles;
    i32 active;
    f64 api_until, cdn_until, other_until;
} ChanNetStats;
ChanNetStats chan_net_stats(void);
void         chan_net_allow_retry(const char *url);
void          chan_jobs_init(void);
void          chan_jobs_shutdown(void);
void          chan_schedule_cache_prune(void);

u64           chan_http_fetch_async(ChanHttpKind kind, const char *url, const char *if_modified_since,
                                    const char *board, i64 thread_no, i32 tab_index);
b32           chan_http_poll_result(ChanHttpResult *out);
void          chan_http_result_free(ChanHttpResult *res);

typedef u8 ChanThumbUrgency;
enum {
    CHAN_THUMB_URG_VIS  = 0,
    CHAN_THUMB_URG_NEAR = 1,
    CHAN_THUMB_URG_BG   = 2,
};

typedef struct {
    u64         key_hash;
    const char *url;
    i32         max_w;
    i32         max_h;
} ChanThumbPrefetchItem;

ChanImageView chan_image_request(u64 key_hash, const char *url, i32 max_w, i32 max_h,
                                 b32 is_thumb, f64 now_sec, b32 *out_needs_redraw);
void          chan_image_end_frame(void);
void          chan_image_prefetch_batch(const ChanThumbPrefetchItem *items, i32 count, ChanThumbUrgency urgency);
void          chan_image_bump_view_gen(void);
void          chan_prefetch_catalog_thumbs(const CatalogData *cat, i32 thumb_max, i32 max_count);
void          chan_prefetch_thread_thumbs(const ThreadData *td, i32 op_thumb_max, i32 reply_thumb_max, i32 max_count);
void          chan_prefetch_thread_images(const ThreadData *td, i32 max_w, i32 max_h, i32 max_count);
void          chan_image_prefetch_media(u64 key_hash, const char *url, i32 max_w, i32 max_h);
void          chan_image_evict_idle(f64 now_sec, f64 max_media_idle_sec, f64 max_thumb_idle_sec);
typedef struct {
    u64  key_hash;
    u64  mem_bytes;
    i32  w;
    i32  h;
    i32  frame_count;
    b32  is_thumb;
    char label[CHAN_IMG_LABEL_CAP];
} ChanImgRamItem;

void          chan_image_flush_retired(void);
void          chan_image_clear_ram_cache(void);
isize         chan_image_ram_snapshot(ChanImgRamItem *out, isize cap, u64 *out_retired_bytes);
void          chan_save_media_async(const char *url, const char *suggested_filename);
void          chan_clipboard_copy_media_async(const char *url);
b32           chan_clipboard_poll_status(char out_msg[ERR_CAP]);

void          chan_updater_check_async(const char *manifest_ref, const char *current_ver);
void          chan_updater_download_async(const char *asset_ref, const char *expected_sha256,
                                          const char *avail_ver, i64 expected_size);
b32           chan_updater_poll(UpdaterInfo *out_info);

isize         chan_load_cached_boards(Arena *a, Board **out_boards, i64 *out_age_sec);
b32           chan_load_cached_catalog(const char *board, CatalogData *out_cat, char out_lm[LM_CAP]);
Str           chan_read_config_file(Arena *scratch);
void          chan_write_config_file(Str contents);
i64           chan_config_mtime_sec(void);

typedef u8 ChanQrEventKind;
enum {
    CHAN_QR_EV_NONE      = 0,
    CHAN_QR_EV_FILE      = 1,
    CHAN_QR_EV_CAPTCHA   = 2,
    CHAN_QR_EV_POST_DONE = 3,
};

typedef struct {
    ChanQrEventKind  kind;
    b32              ok;
    u64              req_id;
    char             error[CHAN_POST_ERR_CAP];

    /* CHAN_QR_EV_FILE */
    char             file_path[PATH_CAP];
    char             file_name[CHAN_POST_FNAME_CAP];
    i64              file_size;
    b32              is_video;
    OS_DecodedImage  preview;

    /* CHAN_QR_EV_CAPTCHA */
    char             challenge[CHAN_CAPTCHA_CHAL_CAP];
    i32              ttl_sec;
    i32              cd_sec;
    i32              img_w;
    i32              img_h;
    i32              bg_w;
    b32              noop;
    OS_DecodedImage  cap_img;
    OS_DecodedImage  cap_bg;

    /* CHAN_QR_EV_POST_DONE */
    char             board[CHAN_BOARD_CAP];
    i64              thread_no;
    i64              post_no;
} ChanQrEvent;

u64  chan_qr_pick_file_async(void);
u64  chan_qr_load_file_async(const char *path);
u64  chan_qr_fetch_captcha_async(const char *board, i64 thread_no, const char *pass_cookie);
u64  chan_qr_submit_post_async(const ChanPostForm *form);
b32  chan_qr_poll_event(ChanQrEvent *out);
void chan_qr_event_free(ChanQrEvent *ev);
