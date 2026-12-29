#pragma once

/*
 * Video Playback via dlopen GStreamer 1.0 (playbin + BGRA appsink) (Pure C11).
 * Included directly from platform/os_linux_media.c.
 */

enum {
    OS_GST_STATE_NULL    = 1,
    OS_GST_STATE_PAUSED  = 3,
    OS_GST_STATE_PLAYING = 4,
    OS_GST_FORMAT_TIME   = 3,
    OS_GST_SEEK_FLUSH    = 1 << 0,
    OS_GST_SEEK_ACCURATE = 1 << 1,
    OS_GST_SEEK_KEY_UNIT = 1 << 2,
    OS_GST_MAP_READ      = 1 << 0,
    OS_GST_MSG_EOS       = 1 << 0,
    OS_GST_MSG_ERROR     = 1 << 1,
    VIDEO_SLOTS          = 8,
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
    void  (*mini_object_unref)(void *);
    void  (*object_unref)(void *);
    void *(*caps_from_string)(const char *);
    void *(*sample_get_buffer)(void *);
    void *(*sample_get_caps)(void *);
    void *(*caps_get_structure)(const void *, u32);
    i32   (*structure_get_int)(const void *, const char *, i32 *);
    i32   (*buffer_map)(void *, OS_GstMapInfo *, i32);
    void  (*buffer_unmap)(void *, OS_GstMapInfo *);
    void  (*app_sink_set_caps)(void *, const void *);
    void  (*app_sink_set_max_buffers)(void *, u32);
    void  (*app_sink_set_drop)(void *, i32);
    void *(*app_sink_try_pull_sample)(void *, u64);
    void  (*g_object_set)(void *, const char *, ...);
    void  (*g_object_get)(void *, const char *, ...);
} g_gst;

static pthread_mutex_t g_gst_mu = PTHREAD_MUTEX_INITIALIZER;

static b32 gst_load_syms(void) {
    pthread_mutex_lock(&g_gst_mu);
    if (!g_gst.tried) {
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
                DL_REQ_ENTRY(g_gst.mini_object_unref,      "gst_mini_object_unref"),
                DL_REQ_ENTRY(g_gst.object_unref,           "gst_object_unref"),
                DL_REQ_ENTRY(g_gst.caps_from_string,       "gst_caps_from_string"),
                DL_REQ_ENTRY(g_gst.sample_get_buffer,      "gst_sample_get_buffer"),
                DL_REQ_ENTRY(g_gst.sample_get_caps,        "gst_sample_get_caps"),
                DL_REQ_ENTRY(g_gst.caps_get_structure,     "gst_caps_get_structure"),
                DL_REQ_ENTRY(g_gst.structure_get_int,      "gst_structure_get_int"),
                DL_REQ_ENTRY(g_gst.buffer_map,             "gst_buffer_map"),
                DL_REQ_ENTRY(g_gst.buffer_unmap,           "gst_buffer_unmap"),
            };
            const DlSym kApp[] = {
                DL_REQ_ENTRY(g_gst.app_sink_set_caps,        "gst_app_sink_set_caps"),
                DL_REQ_ENTRY(g_gst.app_sink_set_max_buffers, "gst_app_sink_set_max_buffers"),
                DL_REQ_ENTRY(g_gst.app_sink_set_drop,        "gst_app_sink_set_drop"),
                DL_REQ_ENTRY(g_gst.app_sink_try_pull_sample, "gst_app_sink_try_pull_sample"),
            };
            const DlSym kGobj[] = {
                DL_REQ_ENTRY(g_gst.g_object_set, "g_object_set"),
                DL_REQ_ENTRY(g_gst.g_object_get, "g_object_get"),
            };
            if (dl_load_syms(lg, kGst, countof(kGst)) && dl_load_syms(la, kApp, countof(kApp)) && dl_load_syms(lo, kGobj, countof(kGobj))) {
                g_gst.init(0, 0);
                g_gst.lib_gst = lg;
                g_gst.lib_app = la;
                g_gst.lib_gobj = lo;
                g_gst.ok = 1;
            }
        }
    }
    b32 ok = g_gst.ok;
    pthread_mutex_unlock(&g_gst_mu);
    return ok;
}

typedef u8 GstSlotState;
enum {
    GST_SLOT_FREE        = 0,
    GST_SLOT_DOWNLOADING = 1,
    GST_SLOT_PLAYING     = 2,
    GST_SLOT_PAUSED      = 3,
    GST_SLOT_FAILED      = 4,
};

typedef struct {
    u32          gen;
    GstSlotState state;
    b32          loop, muted, owns_temp_file, has_audio;
    f32          volume;
    char         url[URL_CAP];
    char         local_path[MEDIA_VID_LOCAL_CAP];
    void        *playbin, *appsink, *bus;
    u32         *frame_pixels;
    i32          w, h;
    f64          pos_sec, dur_sec;
} VideoSlot;

static VideoSlot       g_videos[VIDEO_SLOTS] = {0};
static pthread_mutex_t g_vid_mu = PTHREAD_MUTEX_INITIALIZER;

static VideoSlot *video_resolve_locked(OS_VideoHandle h) {
    if (h.id == 0) return 0;
    u32 idx = (h.id - 1u) & BYTE_MASK;
    u32 gen = (h.id - 1u) >> 8;
    if (idx >= VIDEO_SLOTS) return 0;
    VideoSlot *s = &g_videos[idx];
    return (s->state != GST_SLOT_FREE && s->gen == gen) ? s : 0;
}

static void video_extract_ext(const char *url, char out_ext[MEDIA_VID_EXT_CAP]) {
    cstr_copy_cstr(out_ext, MEDIA_VID_EXT_CAP, ".bin");
    const char *end = url + cstr_len(url);
    const char *q = cstr_find_char(url, '?');
    const char *hash = cstr_find_char(url, '#');
    if (q && q < end) end = q;
    if (hash && hash < end) end = hash;
    const char *dot = 0, *sl = 0;
    for (const char *p = url; p < end; ++p) {
        if (*p == '/') sl = p;
        else if (*p == '.') dot = p;
    }
    if (!dot || (sl && dot <= sl)) return;
    isize elen = (isize)(end - dot);
    if (elen < 2 || elen > MEDIA_VID_EXT_MAX) return;
    for (isize i = 1; i < elen; ++i) {
        if (!ascii_is_alnum((u8)dot[i])) return;
    }
    mem_copy(out_ext, dot, (usize)elen);
    out_ext[elen] = 0;
}

static void video_start_pipeline_locked(VideoSlot *s) {
    if (!gst_load_syms() || !s->local_path[0]) {
        s->state = GST_SLOT_FAILED;
        return;
    }
    void *pb = g_gst.element_factory_make("playbin", 0);
    void *as = g_gst.element_factory_make("appsink", 0);
    if (!pb || !as) {
        if (pb) g_gst.object_unref(pb);
        if (as) g_gst.object_unref(as);
        s->state = GST_SLOT_FAILED;
        return;
    }
    void *caps = g_gst.caps_from_string("video/x-raw,format=BGRA");
    if (caps) {
        g_gst.app_sink_set_caps(as, caps);
        g_gst.mini_object_unref(caps);
    }
    g_gst.app_sink_set_max_buffers(as, 1);
    g_gst.app_sink_set_drop(as, 1);
    g_gst.g_object_set(as, "sync", (i32)1, (void *)0);

    char uri[MEDIA_VID_URI_CAP];
    cstr_fmt(uri, (isize)sizeof(uri), "file://%s", s->local_path);
    g_gst.g_object_set(pb, "uri", uri, "video-sink", as,
                       "buffer-size", (i32)MEDIA_VID_BUF_BYTES,
                       "volume", (f64)s->volume,
                       "mute", (i32)(s->muted || s->volume <= MEDIA_VID_MUTE_EPS), (void *)0);
    s->playbin = pb;
    s->appsink = as;
    s->bus = g_gst.element_get_bus(pb);
    s->state = GST_SLOT_PLAYING;
    g_gst.element_set_state(pb, OS_GST_STATE_PLAYING);
}

typedef struct {
    OS_VideoHandle h;
    u32            gen;
    char           url[URL_CAP];
} VidDlArg;

static void *video_dl_thread(void *argp) {
    VidDlArg *arg = (VidDlArg *)argp;
    u8 *body = 0;
    isize len = 0;
    i32 status = 0;
    char lm[LM_CAP];
    char err[ERR_CAP];
    b32 ok = os_http_get_sync(arg->url, 0, MB(MEDIA_VID_DL_MAX_MB), &body, &len, &status, lm, err);
    b32 wrote = 0;
    char tmp_path[MEDIA_VID_LOCAL_CAP] = {0};
    char cdir[MEDIA_VID_CACHE_DIR_CAP] = {0};
    if (ok && status == HTTP_OK && body && len > 0) {
        os_get_app_dir(OS_DIR_CACHE, "chandesk", cdir, (isize)sizeof(cdir));
        if (cdir[0]) {
            char vdir[PATH_CAP];
            char ext[MEDIA_VID_EXT_CAP];
            cstr_fmt(vdir, (isize)sizeof(vdir), "%s/tmp_vid", cdir);
            os_fs_mkdir_p(vdir);
            video_extract_ext(arg->url, ext);
            cstr_fmt(tmp_path, (isize)sizeof(tmp_path), "%s/vid_%lld_%u%s", vdir, (i64)getpid(), arg->gen, ext);
            wrote = os_fs_write_file_atomic(tmp_path, body, len);
        }
    }
    os_mem_free(body);
    pthread_mutex_lock(&g_vid_mu);
    VideoSlot *s = video_resolve_locked(arg->h);
    if (s && s->state == GST_SLOT_DOWNLOADING) {
        if (wrote) {
            cstr_fmt(s->local_path, (isize)sizeof(s->local_path), "%s", tmp_path);
            s->owns_temp_file = 1;
            video_start_pipeline_locked(s);
        } else {
            if (tmp_path[0]) os_fs_remove(tmp_path);
            s->state = GST_SLOT_FAILED;
        }
    } else if (wrote && tmp_path[0]) {
        os_fs_remove(tmp_path);
    }
    pthread_mutex_unlock(&g_vid_mu);
    os_mem_free(arg);
    os_wake_event_loop();
    return 0;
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
    s->state = GST_SLOT_DOWNLOADING;
    s->volume = f32_clamp(0.0f, volume, 1.0f);
    s->muted = (s->volume <= MEDIA_VID_MUTE_EPS) ? 1 : 0;
    s->loop = loop;
    cstr_fmt(s->url, (isize)sizeof(s->url), "%s", url);
    h.id = ((gen << 8) | (u32)free_i) + 1u;
#ifdef CHANDESK_BENCH
    if (cstr_starts_with(url, "file://") || url[0] == '/') {
        const char *lpath = cstr_starts_with(url, "file://") ? (url + MEDIA_VID_FILE_SCHEME_LEN) : url;
        cstr_fmt(s->local_path, (isize)sizeof(s->local_path), "%s", lpath);
        video_start_pipeline_locked(s);
        pthread_mutex_unlock(&g_vid_mu);
        return h;
    }
#endif
    pthread_mutex_unlock(&g_vid_mu);
    VidDlArg *arg = (VidDlArg *)os_mem_calloc(1, sizeof(VidDlArg));
    b32 spawned = 0;
    if (arg) {
        arg->h = h;
        arg->gen = gen;
        cstr_fmt(arg->url, (isize)sizeof(arg->url), "%s", url);
        pthread_t tid;
        if (pthread_create(&tid, 0, video_dl_thread, arg) == 0) {
            pthread_detach(tid);
            spawned = 1;
        } else {
            os_mem_free(arg);
        }
    }
    if (!spawned) {
        pthread_mutex_lock(&g_vid_mu);
        VideoSlot *slot = video_resolve_locked(h);
        if (slot) {
            slot->state = GST_SLOT_FAILED;
        }
        pthread_mutex_unlock(&g_vid_mu);
    }
    return h;
}

OS_VideoFrame os_video_poll(OS_VideoHandle h, b32 *out_new_frame) {
    OS_VideoFrame out = {0};
    if (out_new_frame) *out_new_frame = 0;
    pthread_mutex_lock(&g_vid_mu);
    VideoSlot *s = video_resolve_locked(h);
    if (!s) {
        pthread_mutex_unlock(&g_vid_mu);
        return out;
    }

    if (s->playbin && s->appsink && g_gst.ok) {
        if (s->bus) {
            void *err = g_gst.bus_pop_filtered(s->bus, OS_GST_MSG_ERROR);
            if (err) {
                s->state = GST_SLOT_FAILED;
                g_gst.element_set_state(s->playbin, OS_GST_STATE_NULL);
                g_gst.mini_object_unref(err);
            }
            void *eos = g_gst.bus_pop_filtered(s->bus, OS_GST_MSG_EOS);
            if (eos) {
                if (s->loop) {
                    g_gst.element_seek_simple(s->playbin, OS_GST_FORMAT_TIME, OS_GST_SEEK_FLUSH | OS_GST_SEEK_KEY_UNIT, 0);
                } else {
                    g_gst.element_set_state(s->playbin, OS_GST_STATE_PAUSED);
                    s->state = GST_SLOT_PAUSED;
                }
                g_gst.mini_object_unref(eos);
            }
            /* Drain remaining bus messages (tags, state changes, QoS) so they never pile up */
            void *other = 0;
            while ((other = g_gst.bus_pop_filtered(s->bus, ~(u32)(OS_GST_MSG_ERROR | OS_GST_MSG_EOS))) != 0) {
                g_gst.mini_object_unref(other);
            }
        }
        void *sample = g_gst.app_sink_try_pull_sample(s->appsink, 0);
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
        if (g_gst.element_query_duration(s->playbin, OS_GST_FORMAT_TIME, &dur) && dur > 0) s->dur_sec = (f64)dur * MEDIA_VID_INV_NS_PER_SEC;
        if (g_gst.element_query_position(s->playbin, OS_GST_FORMAT_TIME, &pos) && pos >= 0) s->pos_sec = (f64)pos * MEDIA_VID_INV_NS_PER_SEC;
        i32 n_audio = 0;
        g_gst.g_object_get(s->playbin, "n-audio", &n_audio, (void *)0);
        if (n_audio > 0) s->has_audio = 1;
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
    pthread_mutex_unlock(&g_vid_mu);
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
    b32 closed = 0;
    pthread_mutex_lock(&g_vid_mu);
    VideoSlot *s = video_resolve_locked(h);
    if (s) {
        if (s->playbin && g_gst.ok) {
            g_gst.element_set_state(s->playbin, OS_GST_STATE_NULL);
            if (s->bus) g_gst.object_unref(s->bus);
            g_gst.object_unref(s->playbin);
        }
        if (s->owns_temp_file && s->local_path[0]) os_fs_remove(s->local_path);
        os_mem_free(s->frame_pixels);
        u32 gen = s->gen + 1u;
        VideoSlot z = {0};
        *s = z;
        s->gen = gen;
        closed = 1;
    }
    pthread_mutex_unlock(&g_vid_mu);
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
    }
    pthread_mutex_unlock(&g_vid_mu);
    if (out_active_count) *out_active_count = active;
    return total;
}
