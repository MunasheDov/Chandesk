#pragma once

#include "base/base_http_retry.h"
#include "base/base_mp4.h"

/*
 * Video Playback via dlopen GStreamer 1.0 (playbin + BGRA appsink + progressive appsrc) (Pure C11).
 * Included directly from platform/os_linux_media.c.
 *
 * Features:
 *   - Persistent content-addressed disk cache hit -> instant file:// playback (0ms network)
 *   - Cold network videos -> progressive appsrc:// streaming via os_http_get_stream (first frame
 *     decodes from the initial ~64 KB while the rest downloads in parallel)
 *   - Instant mid-flight download cancellation on os_video_close
 *   - Atomic disk cache save on clean EOF for instant replay / Save / Copy reuse
 */

enum {
    OS_GST_STATE_NULL         = 1,
    OS_GST_STATE_PAUSED       = 3,
    OS_GST_STATE_PLAYING      = 4,
    OS_GST_FORMAT_BYTES       = 2,
    OS_GST_FORMAT_TIME        = 3,
    OS_GST_APP_STREAM_SEEKABLE = 1,
    OS_GST_PLAY_FLAGS_LEAN    = 0x13,
    OS_GST_SEEK_FLUSH         = 1 << 0,
    OS_GST_SEEK_ACCURATE      = 1 << 1,
    OS_GST_SEEK_KEY_UNIT      = 1 << 2,
    OS_GST_MAP_READ           = 1 << 0,
    OS_GST_MSG_EOS            = 1 << 0,
    OS_GST_MSG_ERROR          = 1 << 1,
    VIDEO_SLOTS               = 8,
    VID_STREAM_INIT_CAP       = 65536,
    VID_STREAM_PREALLOC_MAX   = 8 * 1024 * 1024,
    VID_STREAM_CHUNK_MIN      = 16384,
    VID_STREAM_CHUNK_DEF      = 32768,
    VID_STREAM_CHUNK_MAX      = 65536,
    VID_APPSRC_MAX_BYTES      = 512 * 1024,
    VID_TAIL_FETCH_MAX        = 4 * 1024 * 1024,
    VID_TAIL_FETCH_MAX_REQS   = 3,
    VID_GST_RESERVED_SLOTS    = 4,
};

typedef struct {
    void  *memory;
    i32    flags;
    u8    *data;
    usize  size;
    usize  maxsize;
    void  *user_data[MEDIA_GST_PTR_SLOTS];
    void  *_gst_reserved[MEDIA_GST_PTR_SLOTS];
} OS_GstMapInfo;

typedef struct {
    void (*need_data)(void *src, u32 length, void *user_data);
    void (*enough_data)(void *src, void *user_data);
    i32  (*seek_data)(void *src, u64 offset, void *user_data);
    void *_gst_reserved[VID_GST_RESERVED_SLOTS];
} OS_GstAppSrcCallbacks;

typedef struct {
    void (*eos)(void *sink, void *user_data);
    i32  (*new_preroll)(void *sink, void *user_data);
    i32  (*new_sample)(void *sink, void *user_data);
    void *_gst_reserved[VID_GST_RESERVED_SLOTS];
} OS_GstAppSinkCallbacks;

static struct {
    void *lib_gst;
    void *lib_app;
    void *lib_gobj;
    b32   tried;
    b32   ok;
    void  (*init)(int *, char ***);
    void *(*element_factory_make)(const char *, const char *);
    i32   (*element_set_state)(void *, i32);
    void *(*element_get_bus)(void *);
    i32   (*element_seek_simple)(void *, i32, i32, i64);
    i32   (*element_query_duration)(void *, i32, i64 *);
    i32   (*element_query_position)(void *, i32, i64 *);
    void *(*bus_pop_filtered)(void *, u32);
    i32   (*message_has_name)(void *, const char *);
    void  (*mini_object_unref)(void *);
    void  (*object_unref)(void *);
    void *(*caps_from_string)(const char *);
    void *(*sample_get_buffer)(void *);
    void *(*sample_get_caps)(void *);
    void *(*caps_get_structure)(const void *, u32);
    i32   (*structure_get_int)(const void *, const char *, i32 *);
    i32   (*buffer_map)(void *, OS_GstMapInfo *, i32);
    void  (*buffer_unmap)(void *, OS_GstMapInfo *);
    void *(*buffer_new_allocate)(void *, usize, void *);
    usize (*buffer_fill)(void *, usize, const void *, usize);
    void  (*app_sink_set_caps)(void *, const void *);
    void  (*app_sink_set_max_buffers)(void *, u32);
    void  (*app_sink_set_drop)(void *, i32);
    void *(*app_sink_try_pull_sample)(void *, u64);
    void *(*app_sink_try_pull_preroll)(void *, u64);
    void  (*app_sink_set_callbacks)(void *, OS_GstAppSinkCallbacks *, void *, void (*)(void *));
    void  (*app_src_set_callbacks)(void *, OS_GstAppSrcCallbacks *, void *, void (*)(void *));
    void  (*app_src_set_stream_type)(void *, i32);
    void  (*app_src_set_size)(void *, i64);
    void  (*app_src_set_max_bytes)(void *, u64);
    i32   (*app_src_push_buffer)(void *, void *);
    i32   (*app_src_end_of_stream)(void *);
    void  (*g_object_set)(void *, const char *, ...);
    void  (*g_object_get)(void *, const char *, ...);
    u64   (*g_signal_connect_data)(void *, const char *, void *, void *, void (*)(void *, void *), i32);
} g_gst;

static pthread_mutex_t g_gst_mu = PTHREAD_MUTEX_INITIALIZER;

static b32 gst_load_syms(void) {
    pthread_mutex_lock(&g_gst_mu);
    if (!g_gst.tried) {
        PROF_BEGIN("gst_load_syms");
        g_gst.tried = 1;
        void *lg = dlopen("libgstreamer-1.0.so.0", RTLD_LAZY);
        void *la = dlopen("libgstapp-1.0.so.0", RTLD_LAZY);
        void *lo = dlopen("libgobject-2.0.so.0", RTLD_LAZY);
        if (lg && la && lo) {
            const DlSym kGst[] = {
                DL_REQ_ENTRY(g_gst.init,                   "gst_init"),
                DL_REQ_ENTRY(g_gst.element_factory_make,   "gst_element_factory_make"),
                DL_REQ_ENTRY(g_gst.element_set_state,      "gst_element_set_state"),
                DL_REQ_ENTRY(g_gst.element_get_bus,        "gst_element_get_bus"),
                DL_REQ_ENTRY(g_gst.element_seek_simple,    "gst_element_seek_simple"),
                DL_REQ_ENTRY(g_gst.element_query_duration, "gst_element_query_duration"),
                DL_REQ_ENTRY(g_gst.element_query_position, "gst_element_query_position"),
                DL_REQ_ENTRY(g_gst.bus_pop_filtered,       "gst_bus_pop_filtered"),
                DL_REQ_ENTRY(g_gst.message_has_name,       "gst_message_has_name"),
                DL_REQ_ENTRY(g_gst.mini_object_unref,      "gst_mini_object_unref"),
                DL_REQ_ENTRY(g_gst.object_unref,           "gst_object_unref"),
                DL_REQ_ENTRY(g_gst.caps_from_string,       "gst_caps_from_string"),
                DL_REQ_ENTRY(g_gst.sample_get_buffer,      "gst_sample_get_buffer"),
                DL_REQ_ENTRY(g_gst.sample_get_caps,        "gst_sample_get_caps"),
                DL_REQ_ENTRY(g_gst.caps_get_structure,     "gst_caps_get_structure"),
                DL_REQ_ENTRY(g_gst.structure_get_int,      "gst_structure_get_int"),
                DL_REQ_ENTRY(g_gst.buffer_map,             "gst_buffer_map"),
                DL_REQ_ENTRY(g_gst.buffer_unmap,           "gst_buffer_unmap"),
                DL_REQ_ENTRY(g_gst.buffer_new_allocate,    "gst_buffer_new_allocate"),
                DL_REQ_ENTRY(g_gst.buffer_fill,            "gst_buffer_fill"),
            };
            const DlSym kApp[] = {
                DL_REQ_ENTRY(g_gst.app_sink_set_caps,        "gst_app_sink_set_caps"),
                DL_REQ_ENTRY(g_gst.app_sink_set_max_buffers, "gst_app_sink_set_max_buffers"),
                DL_REQ_ENTRY(g_gst.app_sink_set_drop,        "gst_app_sink_set_drop"),
                DL_REQ_ENTRY(g_gst.app_sink_try_pull_sample, "gst_app_sink_try_pull_sample"),
                DL_OPT_ENTRY(g_gst.app_sink_try_pull_preroll, "gst_app_sink_try_pull_preroll"),
                DL_OPT_ENTRY(g_gst.app_sink_set_callbacks,   "gst_app_sink_set_callbacks"),
                DL_REQ_ENTRY(g_gst.app_src_set_callbacks,    "gst_app_src_set_callbacks"),
                DL_REQ_ENTRY(g_gst.app_src_set_stream_type,  "gst_app_src_set_stream_type"),
                DL_REQ_ENTRY(g_gst.app_src_set_size,         "gst_app_src_set_size"),
                DL_REQ_ENTRY(g_gst.app_src_set_max_bytes,    "gst_app_src_set_max_bytes"),
                DL_REQ_ENTRY(g_gst.app_src_push_buffer,      "gst_app_src_push_buffer"),
                DL_REQ_ENTRY(g_gst.app_src_end_of_stream,    "gst_app_src_end_of_stream"),
            };
            const DlSym kGobj[] = {
                DL_REQ_ENTRY(g_gst.g_object_set,          "g_object_set"),
                DL_REQ_ENTRY(g_gst.g_object_get,          "g_object_get"),
                DL_REQ_ENTRY(g_gst.g_signal_connect_data, "g_signal_connect_data"),
            };
            if (dl_load_syms(lg, kGst, countof(kGst)) &&
                dl_load_syms(la, kApp, countof(kApp)) &&
                dl_load_syms(lo, kGobj, countof(kGobj))) {
                PROF_BEGIN("gst_init");
                g_gst.init(0, 0);
                PROF_END();
                g_gst.lib_gst = lg;
                g_gst.lib_app = la;
                g_gst.lib_gobj = lo;
                g_gst.ok = 1;
            }
        }
        PROF_END();
    }
    b32 ok = g_gst.ok;
    pthread_mutex_unlock(&g_gst_mu);
    return ok;
}

/* ---- Refcounted Progressive Stream Buffer ---- */

typedef struct {
    pthread_mutex_t mu;
    pthread_cond_t  cv;
    i32             ref_count;
    u8             *data;
    isize           len;
    isize           cap;
    u8             *tail_data;
    i64             tail_off;
    isize           tail_len;
    i64             tail_req_off;
    b32             tail_inflight;
    i32             tail_fetches;
    i64             content_len;
    i64             read_pos;
    b32             size_reported;
    b32             eof;
    b32             failed;
    b32             cancelled;
    b32             woke_first;
    i32             http_status;
    i32             retry_after_sec;
    char            url[URL_CAP];
    char            cache_path[MEDIA_VID_LOCAL_CAP];
} LinuxVidStream;

static LinuxVidStream *gst_stream_create(const char *url, const char *cache_path) {
    LinuxVidStream *st = (LinuxVidStream *)os_mem_calloc(1, sizeof(LinuxVidStream));
    if (!st) return 0;
    pthread_mutex_init(&st->mu, 0);
    pthread_cond_init(&st->cv, 0);
    st->ref_count = 1;
    st->content_len = -1;
    if (url) cstr_copy_cstr(st->url, (isize)sizeof(st->url), url);
    if (cache_path) cstr_copy_cstr(st->cache_path, (isize)sizeof(st->cache_path), cache_path);
    return st;
}

static void gst_stream_ref(LinuxVidStream *st) {
    if (!st) return;
    pthread_mutex_lock(&st->mu);
    st->ref_count++;
    pthread_mutex_unlock(&st->mu);
}

static void gst_stream_unref(LinuxVidStream *st) {
    if (!st) return;
    pthread_mutex_lock(&st->mu);
    i32 rem = --st->ref_count;
    pthread_mutex_unlock(&st->mu);
    if (rem <= 0) {
        os_mem_free(st->data);
        os_mem_free(st->tail_data);
        pthread_cond_destroy(&st->cv);
        pthread_mutex_destroy(&st->mu);
        os_mem_free(st);
    }
}

static void gst_stream_destroy_cb(void *data) {
    gst_stream_unref((LinuxVidStream *)data);
}

static void gst_stream_closure_notify(void *data, void *closure) {
    (void)closure;
    gst_stream_unref((LinuxVidStream *)data);
}

static void gst_stream_cancel(LinuxVidStream *st) {
    if (!st) return;
    pthread_mutex_lock(&st->mu);
    st->cancelled = 1;
    pthread_cond_broadcast(&st->cv);
    pthread_mutex_unlock(&st->mu);
}

static void *video_stream_tail_thread(void *argp) {
    LinuxVidStream *st = (LinuxVidStream *)argp;
    prof_name_thread("VidStream-Tail");
    pthread_mutex_lock(&st->mu);
    i64 off = st->tail_req_off;
    i64 end = st->content_len - 1;
    b32 dead = st->cancelled || st->failed || st->eof;
    pthread_mutex_unlock(&st->mu);
    u8 *tbuf = 0;
    isize tlen = 0;
    if (!dead && off > 0 && end >= off && (end - off + 1) <= VID_TAIL_FETCH_MAX) {
        i32 status = 0;
        if (!linux_http_get_range(st->url, off, end, VID_TAIL_FETCH_MAX, &tbuf, &tlen, &status)) {
            os_mem_free(tbuf);
            tbuf = 0;
            tlen = 0;
        }
    }
    u8 *old_tail = 0;
    pthread_mutex_lock(&st->mu);
    st->tail_inflight = 0;
    if (!st->cancelled && tbuf && tlen > 0) {
        old_tail = st->tail_data;
        st->tail_data = tbuf;
        st->tail_off = off;
        st->tail_len = tlen;
        tbuf = 0;
    }
    pthread_cond_broadcast(&st->cv);
    pthread_mutex_unlock(&st->mu);
    os_mem_free(old_tail);
    os_mem_free(tbuf);
    os_wake_event_loop();
    gst_stream_unref(st);
    return 0;
}

static void gst_stream_maybe_fetch_tail_locked(LinuxVidStream *st, i64 off) {
    if (st->tail_inflight || st->tail_fetches >= VID_TAIL_FETCH_MAX_REQS ||
        st->cancelled || st->failed || st->eof || st->content_len <= 0) return;
    if (st->tail_data && off >= st->tail_off && off < st->tail_off + (i64)st->tail_len) return;
    i64 tail_sz = st->content_len - off;
    if (off <= st->len || tail_sz <= 0 || tail_sz > VID_TAIL_FETCH_MAX) return;
    st->tail_inflight = 1;
    st->tail_fetches++;
    st->tail_req_off = off;
    st->ref_count++;
    pthread_t tid;
    if (pthread_create(&tid, 0, video_stream_tail_thread, st) == 0) {
        pthread_detach(tid);
    } else {
        st->tail_inflight = 0;
        st->ref_count--;
    }
}

static void gst_appsrc_need_data(void *appsrc, u32 length, void *ud) {
    LinuxVidStream *st = (LinuxVidStream *)ud;
    if (!st) {
        g_gst.app_src_end_of_stream(appsrc);
        return;
    }

    PROF_BEGIN("gst_appsrc_need_data");
    pthread_mutex_lock(&st->mu);
    for (;;) {
        if (st->cancelled || st->failed) break;
        if (st->content_len > 0 && st->read_pos >= st->content_len) break;
        if (st->read_pos < st->len) break;
        if (st->tail_data && st->read_pos >= st->tail_off && st->read_pos < st->tail_off + (i64)st->tail_len) break;
        if (st->eof) break;
        pthread_cond_wait(&st->cv, &st->mu);
    }
    b32 at_end = (st->content_len > 0 && st->read_pos >= st->content_len) ? 1 : 0;
    b32 in_tail = (!at_end && st->tail_data && st->read_pos >= st->tail_off &&
                   st->read_pos < st->tail_off + (i64)st->tail_len);
    if (st->cancelled || st->failed || at_end || (!in_tail && st->read_pos >= st->len)) {
        pthread_mutex_unlock(&st->mu);
        g_gst.app_src_end_of_stream(appsrc);
        PROF_END();
        return;
    }

    i64 report_sz = -1;
    if (!st->size_reported) {
        if (st->content_len > 0) {
            report_sz = st->content_len;
            st->size_reported = 1;
        } else if (st->eof && st->len > 0) {
            report_sz = (i64)st->len;
            st->size_reported = 1;
        }
    }

    const u8 *src_ptr = in_tail ? (st->tail_data + (isize)(st->read_pos - st->tail_off))
                                : (st->data + (isize)st->read_pos);
    isize avail = in_tail ? (st->tail_len - (isize)(st->read_pos - st->tail_off))
                          : (st->len - (isize)st->read_pos);
    isize want = (length > 0) ? (isize)length : VID_STREAM_CHUNK_DEF;
    want = isize_clamp(VID_STREAM_CHUNK_MIN, want, VID_STREAM_CHUNK_MAX);
    isize chunk = isize_min(avail, want);

    void *buf = g_gst.buffer_new_allocate(0, (usize)chunk, 0);
    if (buf) {
        g_gst.buffer_fill(buf, 0, src_ptr, (usize)chunk);
        st->read_pos += (i64)chunk;
    }
    pthread_mutex_unlock(&st->mu);

    if (report_sz > 0) {
        g_gst.app_src_set_size(appsrc, report_sz);
    }
    if (buf) {
        g_gst.app_src_push_buffer(appsrc, buf);
    } else {
        g_gst.app_src_end_of_stream(appsrc);
    }
    PROF_END();
}

static i32 gst_appsrc_seek_data(void *appsrc, u64 offset, void *ud) {
    (void)appsrc;
    LinuxVidStream *st = (LinuxVidStream *)ud;
    if (!st) return 0;

    pthread_mutex_lock(&st->mu);
    b32 ok = 0;
    if (!st->cancelled && !st->failed) {
        if ((!st->eof || (i64)offset <= st->len) &&
            (st->content_len <= 0 || (i64)offset <= st->content_len)) {
            st->read_pos = (i64)offset;
            gst_stream_maybe_fetch_tail_locked(st, (i64)offset);
            pthread_cond_broadcast(&st->cv);
            ok = 1;
        }
    }
    pthread_mutex_unlock(&st->mu);
    return ok ? 1 : 0;
}

static void gst_on_source_setup(void *playbin, void *source, void *ud) {
    (void)playbin;
    LinuxVidStream *st = (LinuxVidStream *)ud;
    if (!source || !st) return;

    g_gst.g_object_set(source, "format", (i32)OS_GST_FORMAT_BYTES, "block", (i32)0, (void *)0);
    g_gst.app_src_set_stream_type(source, OS_GST_APP_STREAM_SEEKABLE);
    g_gst.app_src_set_max_bytes(source, (u64)VID_APPSRC_MAX_BYTES);

    pthread_mutex_lock(&st->mu);
    i64 cl = st->content_len;
    if (cl > 0) st->size_reported = 1;
    pthread_mutex_unlock(&st->mu);
    if (cl > 0) {
        g_gst.app_src_set_size(source, cl);
    }

    OS_GstAppSrcCallbacks cbs = {0};
    cbs.need_data = gst_appsrc_need_data;
    cbs.seek_data = gst_appsrc_seek_data;
    gst_stream_ref(st);
    g_gst.app_src_set_callbacks(source, &cbs, st, gst_stream_destroy_cb);
}

static b32 gst_stream_on_chunk(const u8 *chunk, isize len, isize content_length, void *ctx) {
    LinuxVidStream *st = (LinuxVidStream *)ctx;
    b32 wake = 0;
    pthread_mutex_lock(&st->mu);
    if (st->cancelled) {
        pthread_mutex_unlock(&st->mu);
        return 0;
    }
    if (content_length > 0 && st->content_len <= 0) {
        st->content_len = (i64)content_length;
        if (st->cap == 0) {
            isize pre = isize_min(content_length, VID_STREAM_PREALLOC_MAX);
            if (pre >= VID_STREAM_INIT_CAP) {
                u8 *nb = (u8 *)os_mem_alloc((usize)pre);
                if (nb) {
                    st->data = nb;
                    st->cap = pre;
                }
            }
        }
    }
    if (chunk && len > 0) {
        isize limit = MB(MEDIA_VID_DL_MAX_MB);
        if (st->len >= limit || len > limit - st->len) {
            st->failed = 1;
            pthread_cond_broadcast(&st->cv);
            pthread_mutex_unlock(&st->mu);
            return 0;
        }
        isize need = st->len + len;
        if (need > st->cap) {
            isize ncap = st->cap > 0 ? st->cap * 2 : VID_STREAM_INIT_CAP;
            while (ncap < need && ncap < limit) ncap *= 2;
            if (ncap > limit) ncap = limit;
            u8 *nb = (u8 *)os_mem_realloc(st->data, (usize)ncap);
            if (!nb) {
                st->failed = 1;
                pthread_cond_broadcast(&st->cv);
                pthread_mutex_unlock(&st->mu);
                return 0;
            }
            st->data = nb;
            st->cap = ncap;
        }
        mem_copy(st->data + st->len, chunk, (usize)len);
        st->len += len;
        if (st->tail_fetches == 0 && st->content_len > 0) {
            i64 moov_off = 0;
            if (base_mp4_tail_moov_offset(st->data, st->len, st->content_len, VID_TAIL_FETCH_MAX, &moov_off)) {
                gst_stream_maybe_fetch_tail_locked(st, moov_off);
            }
        }
        if (!st->woke_first) {
            st->woke_first = 1;
            wake = 1;
        }
        pthread_cond_broadcast(&st->cv);
    }
    pthread_mutex_unlock(&st->mu);
    if (wake) os_wake_event_loop();
    return 1;
}

static void *video_stream_dl_thread(void *argp) {
    LinuxVidStream *st = (LinuxVidStream *)argp;
    prof_name_thread("VidStream-DL");
    PROF_BEGIN("vid_stream_dl_total");
    i32 status = 0;
    char err[ERR_CAP];
    b32 ok = os_http_get_stream(st->url, MB(MEDIA_VID_DL_MAX_MB),
                                gst_stream_on_chunk, st, &status, err);

    b32 save_cache = 0;
    pthread_mutex_lock(&st->mu);
    st->http_status = status;
    st->retry_after_sec = os_http_parse_retry_after_err(err);
    if (ok && status == HTTP_OK && !st->cancelled && !st->failed && st->len > 0) {
        st->eof = 1;
        if (st->content_len <= 0) st->content_len = (i64)st->len;
        save_cache = (st->cache_path[0] != 0) ? 1 : 0;
    } else {
        st->failed = 1;
        st->eof = 1;
    }
    pthread_cond_broadcast(&st->cv);
    pthread_mutex_unlock(&st->mu);

    if (save_cache) {
        PROF_BEGIN("vid_stream_cache_write");
        os_fs_write_file_atomic(st->cache_path, st->data, st->len);
        PROF_END();
    }
    PROF_END();
    os_wake_event_loop();
    gst_stream_unref(st);
    return 0;
}

/* ---- Video Slot Management ---- */

typedef u8 GstSlotState;
enum {
    GST_SLOT_FREE    = 0,
    GST_SLOT_PLAYING = 1,
    GST_SLOT_PAUSED  = 2,
    GST_SLOT_FAILED  = 3,
};

typedef struct {
    u32             gen;
    GstSlotState    state;
    b32             loop;
    b32             muted;
    b32             from_disk_cache;
    b32             has_audio;
    f32             volume;
    char            url[URL_CAP];
    char            local_path[MEDIA_VID_LOCAL_CAP];
    void           *playbin;
    void           *appsink;
    void           *bus;
    LinuxVidStream *stream;
    u32            *frame_pixels;
    i32             w;
    i32             h;
    f64             pos_sec;
    f64             dur_sec;
} VideoSlot;

static VideoSlot       g_videos[VIDEO_SLOTS] = {0};
static char            g_vid_cache_dir[PATH_CAP] = {0};
static pthread_mutex_t g_vid_mu = PTHREAD_MUTEX_INITIALIZER;

static b32 video_file_exists_nonempty(const char *path) {
    if (!path || !path[0]) return 0;
    struct stat st;
    return (stat(path, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0) ? 1 : 0;
}

void os_video_prewarm(void) {
    (void)gst_load_syms();
}

void os_video_set_cache_dir(const char *dir) {
    pthread_mutex_lock(&g_vid_mu);
    if (dir && dir[0]) {
        cstr_copy_cstr(g_vid_cache_dir, (isize)sizeof(g_vid_cache_dir), dir);
        os_fs_mkdir_p(g_vid_cache_dir);
    } else {
        g_vid_cache_dir[0] = 0;
    }
    pthread_mutex_unlock(&g_vid_mu);
}

b32 os_video_is_cached(const char *url) {
    if (!url || !url[0]) return 0;
    char cdir[PATH_CAP] = {0};
    pthread_mutex_lock(&g_vid_mu);
    cstr_copy_cstr(cdir, (isize)sizeof(cdir), g_vid_cache_dir);
    pthread_mutex_unlock(&g_vid_mu);
    if (!cdir[0]) return 0;
    char cpath[MEDIA_VID_LOCAL_CAP] = {0};
    if (!base_url_cache_path(cdir, url, cpath, (isize)sizeof(cpath))) return 0;
    return video_file_exists_nonempty(cpath);
}

static VideoSlot *video_resolve_locked(OS_VideoHandle h) {
    if (h.id == 0) return 0;
    u32 idx = (h.id - 1u) & BYTE_MASK;
    u32 gen = (h.id - 1u) >> 8;
    if (idx >= VIDEO_SLOTS) return 0;
    VideoSlot *s = &g_videos[idx];
    return (s->state != GST_SLOT_FREE && s->gen == gen) ? s : 0;
}

static i32 gst_appsink_on_wake(void *appsink, void *ud) {
    (void)appsink;
    (void)ud;
    os_wake_event_loop();
    return 0;
}

static b32 video_start_pipeline_locked(VideoSlot *s, const char *uri, LinuxVidStream *stream) {
    PROF_BEGIN("gst_pipeline_start");
    if (!gst_load_syms() || !uri || !uri[0]) {
        s->state = GST_SLOT_FAILED;
        PROF_END();
        return 0;
    }
    void *pb = g_gst.element_factory_make("playbin", 0);
    void *as = g_gst.element_factory_make("appsink", 0);
    if (!pb || !as) {
        if (pb) g_gst.object_unref(pb);
        if (as) g_gst.object_unref(as);
        s->state = GST_SLOT_FAILED;
        PROF_END();
        return 0;
    }
    void *caps = g_gst.caps_from_string("video/x-raw,format=BGRA");
    if (caps) {
        g_gst.app_sink_set_caps(as, caps);
        g_gst.mini_object_unref(caps);
    }
    g_gst.app_sink_set_max_buffers(as, 1);
    g_gst.app_sink_set_drop(as, 1);
    g_gst.g_object_set(as, "sync", (i32)1, (void *)0);
    if (g_gst.app_sink_set_callbacks) {
        OS_GstAppSinkCallbacks scbs = {0};
        scbs.new_preroll = gst_appsink_on_wake;
        scbs.new_sample = gst_appsink_on_wake;
        g_gst.app_sink_set_callbacks(as, &scbs, 0, 0);
    }

    if (stream) {
        gst_stream_ref(stream);
        g_gst.g_signal_connect_data(pb, "source-setup", (void *)gst_on_source_setup,
                                    stream, gst_stream_closure_notify, 0);
    }

    g_gst.g_object_set(pb, "uri", uri, "video-sink", as,
                       "flags", (i32)OS_GST_PLAY_FLAGS_LEAN,
                       "buffer-size", (i32)MEDIA_VID_BUF_BYTES,
                       "volume", (f64)s->volume,
                       "mute", (i32)(s->muted || s->volume <= MEDIA_VID_MUTE_EPS), (void *)0);
    s->playbin = pb;
    s->appsink = as;
    s->bus = g_gst.element_get_bus(pb);
    s->stream = stream;
    s->state = GST_SLOT_PLAYING;
    PROF_BEGIN("gst_set_state_playing");
    g_gst.element_set_state(pb, OS_GST_STATE_PLAYING);
    PROF_END();
    PROF_END();
    return 1;
}

OS_VideoHandle os_video_open(const char *url, f32 volume, b32 loop) {
    OS_VideoHandle h = {0};
    if (!url || !url[0]) return h;
#ifndef CHANDESK_BENCH
    if (!str_url_is_http(url)) return h;
#endif
    pthread_mutex_lock(&g_vid_mu);
    i32 free_i = -1;
    for (i32 i = 0; i < VIDEO_SLOTS; ++i) {
        if (g_videos[i].state == GST_SLOT_FREE) {
            free_i = i;
            break;
        }
    }
    if (free_i < 0) {
        pthread_mutex_unlock(&g_vid_mu);
        return h;
    }

    VideoSlot *s = &g_videos[free_i];
    u32 gen = s->gen + 1u;
    VideoSlot z = {0};
    *s = z;
    s->gen = gen;
    s->state = GST_SLOT_PLAYING;
    s->volume = f32_clamp(0.0f, volume, 1.0f);
    s->muted = (s->volume <= MEDIA_VID_MUTE_EPS) ? 1 : 0;
    s->loop = loop;
    cstr_copy_cstr(s->url, (isize)sizeof(s->url), url);
    h.id = ((gen << 8) | (u32)free_i) + 1u;

#ifdef CHANDESK_BENCH
    if (cstr_starts_with(url, "file://") || url[0] == '/') {
        const char *lpath = cstr_starts_with(url, "file://") ? (url + MEDIA_VID_FILE_SCHEME_LEN) : url;
        cstr_copy_cstr(s->local_path, (isize)sizeof(s->local_path), lpath);
        char uri[MEDIA_VID_URI_CAP];
        cstr_fmt(uri, (isize)sizeof(uri), "file://%s", s->local_path);
        video_start_pipeline_locked(s, uri, 0);
        pthread_mutex_unlock(&g_vid_mu);
        return h;
    }
#endif

    char cpath[MEDIA_VID_LOCAL_CAP] = {0};
    if (g_vid_cache_dir[0]) {
        base_url_cache_path(g_vid_cache_dir, url, cpath, (isize)sizeof(cpath));
    }
    if (cpath[0] && video_file_exists_nonempty(cpath)) {
        os_fs_touch(cpath);
        cstr_copy_cstr(s->local_path, (isize)sizeof(s->local_path), cpath);
        s->from_disk_cache = 1;
        char uri[MEDIA_VID_URI_CAP];
        cstr_fmt(uri, (isize)sizeof(uri), "file://%s", s->local_path);
        video_start_pipeline_locked(s, uri, 0);
        pthread_mutex_unlock(&g_vid_mu);
        return h;
    }

    LinuxVidStream *st = gst_stream_create(url, cpath);
    if (!st) {
        s->state = GST_SLOT_FAILED;
        pthread_mutex_unlock(&g_vid_mu);
        return h;
    }
    if (!video_start_pipeline_locked(s, "appsrc://", st)) {
        gst_stream_cancel(st);
        gst_stream_unref(st);
        pthread_mutex_unlock(&g_vid_mu);
        return h;
    }
    gst_stream_ref(st);
    pthread_mutex_unlock(&g_vid_mu);

    pthread_t tid;
    if (pthread_create(&tid, 0, video_stream_dl_thread, st) == 0) {
        pthread_detach(tid);
    } else {
        pthread_mutex_lock(&st->mu);
        st->failed = 1;
        st->eof = 1;
        pthread_cond_broadcast(&st->cv);
        pthread_mutex_unlock(&st->mu);
        gst_stream_unref(st);
    }
    return h;
}

OS_VideoFrame os_video_poll(OS_VideoHandle h, b32 *out_new_frame) {
    PROF_BEGIN("os_video_poll");
    OS_VideoFrame out = {0};
    if (out_new_frame) *out_new_frame = 0;
    pthread_mutex_lock(&g_vid_mu);
    VideoSlot *s = video_resolve_locked(h);
    if (!s) {
        pthread_mutex_unlock(&g_vid_mu);
        PROF_END();
        return out;
    }

    if (s->playbin && s->appsink && g_gst.ok) {
        if (s->bus) {
            void *msg = 0;
            while ((msg = g_gst.bus_pop_filtered(s->bus, OS_GST_MSG_ERROR | OS_GST_MSG_EOS)) != 0) {
                if (g_gst.message_has_name(msg, "GstMessageError")) {
                    if (s->from_disk_cache && !s->frame_pixels && s->local_path[0]) {
                        os_fs_remove(s->local_path);
                    }
                    if (s->stream) gst_stream_cancel(s->stream);
                    s->state = GST_SLOT_FAILED;
                    g_gst.element_set_state(s->playbin, OS_GST_STATE_NULL);
                } else if (s->state != GST_SLOT_FAILED) {
                    if (!s->frame_pixels) {
                        if (s->from_disk_cache && s->local_path[0]) os_fs_remove(s->local_path);
                        s->state = GST_SLOT_FAILED;
                    } else if (s->loop) {
                        g_gst.element_seek_simple(s->playbin, OS_GST_FORMAT_TIME,
                                                  OS_GST_SEEK_FLUSH | OS_GST_SEEK_KEY_UNIT, 0);
                    } else {
                        g_gst.element_set_state(s->playbin, OS_GST_STATE_PAUSED);
                        s->state = GST_SLOT_PAUSED;
                    }
                }
                g_gst.mini_object_unref(msg);
            }
        }
        void *sample = g_gst.app_sink_try_pull_sample(s->appsink, 0);
        if (!sample && !s->frame_pixels && g_gst.app_sink_try_pull_preroll) {
            sample = g_gst.app_sink_try_pull_preroll(s->appsink, 0);
        }
        if (sample) {
            void *buf = g_gst.sample_get_buffer(sample);
            void *caps = g_gst.sample_get_caps(sample);
            i32 fw = 0;
            i32 fh = 0;
            if (caps) {
                void *st = g_gst.caps_get_structure(caps, 0);
                if (st) {
                    g_gst.structure_get_int(st, "width", &fw);
                    g_gst.structure_get_int(st, "height", &fh);
                }
            }
            if (buf && fw > 0 && fh > 0 && fw <= MEDIA_VID_MAX_DIM && fh <= MEDIA_VID_MAX_DIM) {
                OS_GstMapInfo map = {0};
                if (g_gst.buffer_map(buf, &map, OS_GST_MAP_READ)) {
                    usize need = (usize)fw * (usize)fh * MEDIA_RGBA_BYTES;
                    if (map.size >= need) {
                        if (s->w != fw || s->h != fh || !s->frame_pixels) {
                            os_mem_free(s->frame_pixels);
                            s->frame_pixels = (u32 *)os_mem_alloc(need);
                            s->w = fw;
                            s->h = fh;
                        }
                        if (s->frame_pixels) {
                            mem_copy(s->frame_pixels, map.data, need);
                            if (out_new_frame) *out_new_frame = 1;
                        }
                    }
                    g_gst.buffer_unmap(buf, &map);
                }
            }
            g_gst.mini_object_unref(sample);
        }
        i64 dur = 0;
        i64 pos = 0;
        if (s->dur_sec <= 0.0 && g_gst.element_query_duration(s->playbin, OS_GST_FORMAT_TIME, &dur) && dur > 0) {
            s->dur_sec = (f64)dur * MEDIA_VID_INV_NS_PER_SEC;
        }
        if (s->frame_pixels && g_gst.element_query_position(s->playbin, OS_GST_FORMAT_TIME, &pos) && pos >= 0) {
            s->pos_sec = (f64)pos * MEDIA_VID_INV_NS_PER_SEC;
        }
        if (!s->has_audio) {
            i32 n_audio = 0;
            g_gst.g_object_get(s->playbin, "n-audio", &n_audio, (void *)0);
            if (n_audio > 0) s->has_audio = 1;
        }
    }

    i32 http_status = 0;
    i32 retry_after = 0;
    if (s->stream) {
        pthread_mutex_lock(&s->stream->mu);
        b32 st_failed = s->stream->failed;
        isize st_len = s->stream->len;
        http_status = s->stream->http_status;
        retry_after = s->stream->retry_after_sec;
        pthread_mutex_unlock(&s->stream->mu);
        if (st_failed && !s->frame_pixels && (st_len == 0 || http_status >= HTTP_BAD_REQUEST)) {
            s->state = GST_SLOT_FAILED;
        }
    }

    out.pixels = s->frame_pixels;
    out.w = s->w;
    out.h = s->h;
    out.pos_sec = s->pos_sec;
    out.dur_sec = s->dur_sec;
    out.has_audio = s->has_audio;
    out.playing = (s->state == GST_SLOT_PLAYING);
    out.ready = (s->frame_pixels != 0) ? 1 : 0;
    out.failed = (s->state == GST_SLOT_FAILED);
    out.http_status = http_status;
    out.retry_after_sec = retry_after;
    pthread_mutex_unlock(&g_vid_mu);
    PROF_END();
    return out;
}

void os_video_set_playing(OS_VideoHandle h, b32 playing) {
    pthread_mutex_lock(&g_vid_mu);
    VideoSlot *s = video_resolve_locked(h);
    if (s && s->playbin && g_gst.ok && s->state != GST_SLOT_FAILED) {
        s->state = playing ? GST_SLOT_PLAYING : GST_SLOT_PAUSED;
        g_gst.element_set_state(s->playbin, playing ? OS_GST_STATE_PLAYING : OS_GST_STATE_PAUSED);
    }
    pthread_mutex_unlock(&g_vid_mu);
}

void os_video_set_volume(OS_VideoHandle h, f32 volume, b32 muted) {
    pthread_mutex_lock(&g_vid_mu);
    VideoSlot *s = video_resolve_locked(h);
    if (s) {
        s->volume = f32_clamp(0.0f, volume, 1.0f);
        s->muted = (muted || s->volume <= MEDIA_VID_MUTE_EPS) ? 1 : 0;
        if (s->playbin && g_gst.ok) {
            g_gst.g_object_set(s->playbin, "volume", (f64)s->volume, "mute", (i32)s->muted, (void *)0);
        }
    }
    pthread_mutex_unlock(&g_vid_mu);
}

void os_video_set_loop(OS_VideoHandle h, b32 loop) {
    pthread_mutex_lock(&g_vid_mu);
    VideoSlot *s = video_resolve_locked(h);
    if (s) s->loop = loop ? 1 : 0;
    pthread_mutex_unlock(&g_vid_mu);
}

void os_video_seek(OS_VideoHandle h, f64 seconds, b32 accurate) {
    pthread_mutex_lock(&g_vid_mu);
    VideoSlot *s = video_resolve_locked(h);
    if (s && s->playbin && g_gst.ok) {
        f64 clamped = f64_clamp(0.0, seconds, s->dur_sec > 0.0 ? s->dur_sec : MEDIA_VID_DEFAULT_DUR_SEC);
        i64 ns = (i64)(clamped * MEDIA_VID_NS_PER_SEC);
        b32 use_acc = accurate || (s->dur_sec > 0.0 && s->dur_sec <= MEDIA_VID_ACCURATE_DUR_SEC);
        i32 flags = OS_GST_SEEK_FLUSH | (use_acc ? OS_GST_SEEK_ACCURATE : OS_GST_SEEK_KEY_UNIT);
        if (!g_gst.element_seek_simple(s->playbin, OS_GST_FORMAT_TIME, flags, ns) && use_acc) {
            g_gst.element_seek_simple(s->playbin, OS_GST_FORMAT_TIME,
                                      OS_GST_SEEK_FLUSH | OS_GST_SEEK_KEY_UNIT, ns);
        }
        s->pos_sec = clamped;
    }
    pthread_mutex_unlock(&g_vid_mu);
}

void os_video_close(OS_VideoHandle h) {
    void *pb = 0;
    void *bus = 0;
    LinuxVidStream *st = 0;
    u32 *px = 0;
    b32 closed = 0;

    pthread_mutex_lock(&g_vid_mu);
    VideoSlot *s = video_resolve_locked(h);
    if (s) {
        pb = s->playbin;
        bus = s->bus;
        st = s->stream;
        px = s->frame_pixels;
        u32 gen = s->gen + 1u;
        VideoSlot z = {0};
        *s = z;
        s->gen = gen;
        closed = 1;
    }
    pthread_mutex_unlock(&g_vid_mu);

    if (st) gst_stream_cancel(st);
    if (pb && g_gst.ok) g_gst.element_set_state(pb, OS_GST_STATE_NULL);
    if (bus && g_gst.ok) g_gst.object_unref(bus);
    if (pb && g_gst.ok) g_gst.object_unref(pb);
    if (st) gst_stream_unref(st);
    os_mem_free(px);
    if (closed) os_mem_trim();
}

u64 os_video_ram_bytes(i32 *out_active_count) {
    u64 total = 0;
    i32 active = 0;
    pthread_mutex_lock(&g_vid_mu);
    for (i32 i = 0; i < VIDEO_SLOTS; ++i) {
        VideoSlot *s = &g_videos[i];
        if (s->state == GST_SLOT_FREE) continue;
        active++;
        if (s->frame_pixels && s->w > 0 && s->h > 0) {
            total += (u64)s->w * (u64)s->h * (u64)sizeof(u32);
        }
        if (s->stream) {
            pthread_mutex_lock(&s->stream->mu);
            total += (u64)s->stream->cap;
            pthread_mutex_unlock(&s->stream->mu);
        }
    }
    pthread_mutex_unlock(&g_vid_mu);
    if (out_active_count) *out_active_count = active;
    return total;
}
