#pragma once

/*
 * Windows Video Playback (Dynamically Loaded Media Foundation + waveOut Audio).
 * Included directly from platform/os_win32_media.c.
 *
 * Pure C11 (-DCOBJMACROS), 100% CRT-free, zero app-domain types.
 */

#include "platform/os_win32_video_dec.h"
#include "platform/os_win32_vstream.h"

typedef u8 WinVidPhase;
enum {
    WINVID_PLAYING  = 0,
    WINVID_PAUSED   = 1,
    WINVID_FAILED   = 2,
    WINVID_STOPPING = 3,
};

typedef struct {
    b32     tried;
    b32     ok;
    HMODULE mfplat;
    HMODULE mfrw;
    HRESULT (WINAPI *mf_startup)(ULONG, DWORD);
    HRESULT (WINAPI *mf_shutdown)(void);
    HRESULT (WINAPI *mf_create_attributes)(IMFAttributes **, UINT32);
    HRESULT (WINAPI *mf_create_media_type)(IMFMediaType **);
    HRESULT (WINAPI *mf_create_async_result)(IUnknown *, IMFAsyncCallback *, IUnknown *, IMFAsyncResult **);
    HRESULT (WINAPI *mf_invoke_callback)(IMFAsyncResult *);
    HRESULT (WINAPI *mf_create_reader_from_url)(LPCWSTR, IMFAttributes *, IMFSourceReader **);
    HRESULT (WINAPI *mf_create_reader_from_stream)(IMFByteStream *, IMFAttributes *, IMFSourceReader **);
} WinMfState;

static WinMfState g_mf = {0};
static SRWLOCK    g_mf_dl_mu = SRWLOCK_INIT;

static b32 mf_load_syms(void) {
    AcquireSRWLockExclusive(&g_mf_dl_mu);
    if (!g_mf.tried) {
        g_mf.tried = 1;
        g_mf.mfplat = LoadLibraryA("mfplat.dll");
        g_mf.mfrw   = LoadLibraryA("mfreadwrite.dll");
        if (g_mf.mfplat && g_mf.mfrw) {
            g_mf.mf_startup = (HRESULT (WINAPI *)(ULONG, DWORD))(void *)GetProcAddress(g_mf.mfplat, "MFStartup");
            g_mf.mf_shutdown = (HRESULT (WINAPI *)(void))(void *)GetProcAddress(g_mf.mfplat, "MFShutdown");
            g_mf.mf_create_attributes =
                (HRESULT (WINAPI *)(IMFAttributes **, UINT32))(void *)GetProcAddress(g_mf.mfplat, "MFCreateAttributes");
            g_mf.mf_create_media_type =
                (HRESULT (WINAPI *)(IMFMediaType **))(void *)GetProcAddress(g_mf.mfplat, "MFCreateMediaType");
            g_mf.mf_create_async_result = (HRESULT (WINAPI *)(IUnknown *, IMFAsyncCallback *, IUnknown *, IMFAsyncResult **))(void *)GetProcAddress(g_mf.mfplat, "MFCreateAsyncResult");
            g_mf.mf_invoke_callback = (HRESULT (WINAPI *)(IMFAsyncResult *))(void *)GetProcAddress(g_mf.mfplat, "MFInvokeCallback");
            g_mf.mf_create_reader_from_url =
                (HRESULT (WINAPI *)(LPCWSTR, IMFAttributes *, IMFSourceReader **))(void *)
                GetProcAddress(g_mf.mfrw, "MFCreateSourceReaderFromURL");
            g_mf.mf_create_reader_from_stream = (HRESULT (WINAPI *)(IMFByteStream *, IMFAttributes *, IMFSourceReader **))(void *)GetProcAddress(g_mf.mfrw, "MFCreateSourceReaderFromByteStream");
            if (g_mf.mf_startup && g_mf.mf_create_media_type && g_mf.mf_create_reader_from_url) {
                if (SUCCEEDED(g_mf.mf_startup(MF_VERSION, MFSTARTUP_FULL)) ||
                    SUCCEEDED(g_mf.mf_startup(MF_VERSION, MFSTARTUP_LITE))) {
                    g_mf.ok = 1;
                }
            }
        }
    }
    b32 ok = g_mf.ok;
    ReleaseSRWLockExclusive(&g_mf_dl_mu);
    return ok;
}

typedef struct {
    volatile LONG ref_count;
    char        url[WIN_VIDEO_URL_CAP];
    WinVidPhase phase;
    b32         loop;
    b32         muted;
    f32         volume;
    b32         seek_pending;
    f64         seek_target_sec;

    b32         has_audio;
    b32         new_frame;
    i32         w;
    i32         h;
    f64         pos_sec;
    f64         dur_sec;
    u32        *pixels;
    u32        *front_pixels;
    i32         front_w;
    i32         front_h;
    WinVidStream *stream;
    SRWLOCK     lock;
} WinVidState;

typedef struct {
    b32          used;
    u32          gen;
    WinVidState *st;
} WinVideoSlot;

static WinVideoSlot g_videos[WIN_VIDEO_SLOTS] = {0};
static char         g_vid_cache_dir[PATH_CAP] = {0};
static SRWLOCK      g_vid_mu = SRWLOCK_INIT;
static volatile LONG g_win_vid_threads = 0;

void os_video_prewarm(void) {
    (void)mf_load_syms();
}

void os_video_set_cache_dir(const char *dir) {
    AcquireSRWLockExclusive(&g_vid_mu);
    if (dir && dir[0]) {
        cstr_copy_cstr(g_vid_cache_dir, (isize)sizeof(g_vid_cache_dir), dir);
        os_fs_mkdir_p(g_vid_cache_dir);
    } else {
        g_vid_cache_dir[0] = 0;
    }
    ReleaseSRWLockExclusive(&g_vid_mu);
}

b32 os_video_is_cached(const char *url) {
    AcquireSRWLockShared(&g_vid_mu);
    b32 ok = win32_url_is_cached_in_dir(g_vid_cache_dir, url);
    ReleaseSRWLockShared(&g_vid_mu);
    return ok;
}

static void win_vid_state_release(WinVidState *st) {
    if (st && InterlockedDecrement(&st->ref_count) == 0) {
        win_vstream_unref(st->stream);
        os_mem_free(st->pixels);
        os_mem_free(st->front_pixels);
        os_mem_free(st);
    }
}

static WinVidState *win_vid_resolve(OS_VideoHandle h) {
    if (h.id == 0) return 0;
    u32 idx = (h.id & WIN_VID_SLOT_MASK) - 1u;
    u32 gen = h.id >> WIN_VID_GEN_SHIFT;
    if (idx >= WIN_VIDEO_SLOTS) return 0;
    WinVideoSlot *s = &g_videos[idx];
    return (s->used && s->gen == gen) ? s->st : 0;
}

typedef struct {
    b32 stop;
    b32 playing;
    b32 loop;
    f32 gain;
    b32 do_seek;
    f64 seek_sec;
    b32 has_frame;
} WinVidCtrl;

typedef struct {
    f64 wall_base;
    f64 pts_base;
    b32 have_base;
} WinVidClock;

static WinVidCtrl win_vid_poll_ctrl(WinVidState *s) {
    WinVidCtrl c = {0};
    AcquireSRWLockExclusive(&s->lock);
    c.stop = (s->phase == WINVID_STOPPING);
    c.playing = (s->phase == WINVID_PLAYING);
    c.loop = s->loop;
    c.gain = s->muted ? 0.0f : s->volume;
    c.do_seek = s->seek_pending;
    c.seek_sec = s->seek_target_sec;
    s->seek_pending = 0;
    c.has_frame = (s->pixels != 0);
    ReleaseSRWLockExclusive(&s->lock);
    return c;
}

static void win_vid_clock_pace(WinVidClock *clk, f64 pts, b32 playing) {
    if (!clk->have_base) {
        clk->pts_base = pts;
        clk->wall_base = os_now_sec();
        clk->have_base = 1;
    } else if (playing) {
        f64 target_wall = clk->wall_base + (pts - clk->pts_base);
        f64 diff = target_wall - os_now_sec();
        if (diff > WIN_SYNC_MIN_SEC && diff < WIN_SYNC_MAX_SEC) {
            Sleep((DWORD)(diff * WIN_SEC_TO_MS));
        } else if (diff >= WIN_SYNC_MAX_SEC || diff < -WIN_SYNC_MAX_SEC) {
            clk->pts_base = pts;
            clk->wall_base = os_now_sec();
        }
    }
}

static u32 *win_vid_begin_frame(WinVidState *s, i32 w, i32 h) {
    AcquireSRWLockExclusive(&s->lock);
    if (s->w != w || s->h != h || !s->pixels) {
        os_mem_free(s->pixels);
        s->pixels = (u32 *)os_mem_alloc((usize)w * (usize)h * sizeof(u32));
        s->w = w;
        s->h = h;
    }
    return s->pixels;
}

static void win_vid_end_frame(WinVidState *s, f64 pts, b32 ok) {
    if (ok) {
        s->pos_sec = pts;
        s->new_frame = 1;
    }
    ReleaseSRWLockExclusive(&s->lock);
    os_wake_event_loop();
}

static void win_vid_mark_failed(WinVidState *s) {
    AcquireSRWLockExclusive(&s->lock);
    s->phase = WINVID_FAILED;
    ReleaseSRWLockExclusive(&s->lock);
    os_wake_event_loop();
}

static void win_vid_pause_on_eos(WinVidState *s) {
    AcquireSRWLockExclusive(&s->lock);
    if (s->phase == WINVID_PLAYING) s->phase = WINVID_PAUSED;
    ReleaseSRWLockExclusive(&s->lock);
    Sleep(WIN_EOS_SLEEP_MS);
}

#include "platform/os_win32_webm.h"

static b32 win32_bytes_are_ebml(const u8 *hdr, i32 len) {
    return (hdr && len >= WIN_MAGIC_FOURCC_LEN &&
            hdr[0] == WIN_EBML_B0 && hdr[1] == WIN_EBML_B1 &&
            hdr[2] == WIN_EBML_B2 && hdr[WIN_FTYP_OFF - 1] == WIN_EBML_B3) ? 1 : 0;
}

static b32 win32_file_is_ebml(const wchar_t *cpath) {
    HANDLE hf = CreateFileW(cpath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (hf == INVALID_HANDLE_VALUE) return 0;
    u8 hdr[WIN_MAGIC_FOURCC_LEN] = {0};
    DWORD got = 0;
    b32 ok = ReadFile(hf, hdr, WIN_MAGIC_FOURCC_LEN, &got, 0) &&
             win32_bytes_are_ebml(hdr, (i32)got);
    CloseHandle(hf);
    return ok ? 1 : 0;
}

static b32 win32_vstream_write_temp(const WinVidStream *st, wchar_t *out_path, i32 out_cap) {
    out_path[0] = 0;
    if (!st || !st->data || st->len <= 0) return 0;
    const char *ext = ".mp4";
    if (win32_bytes_are_ebml(st->data, (i32)isize_min(st->len, WIN_VSTREAM_HDR_BYTES))) {
        ext = ".webm";
    } else if (st->len >= WIN_SNIFF_MIN_BYTES && mem_eq(st->data, "OggS", WIN_MAGIC_FOURCC_LEN)) {
        ext = ".ogv";
    } else if (st->len >= WIN_SNIFF_MIN_BYTES && mem_eq(st->data, "RIFF", WIN_MAGIC_FOURCC_LEN) &&
               mem_eq(st->data + WIN_AVI_OFF, "AVI ", WIN_MAGIC_FOURCC_LEN)) {
        ext = ".avi";
    }
    ArenaTemp sc = scratch_begin(0, 0);
    wchar_t *tdir = arena_push(sc.arena, wchar_t, WIN32_PATH_CAP);
    DWORD tn = GetTempPathW(WIN32_PATH_CAP, tdir);
    b32 ok = 0;
    if (tn > 0 && tn < WIN32_PATH_CAP) {
        char fname[WIN_TEMP_NAME_CAP];
        u64 h = hash64_str(str_from_cstr(st->url));
        cstr_fmt(fname, (isize)sizeof(fname), "osvid_%016llx_%u%s", h, (u32)GetCurrentThreadId(), ext);
        wstr_copy(out_path, out_cap, tdir);
        wstr_append_ascii(out_path, out_cap, fname);
        HANDLE wf = CreateFileW(out_path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (wf != INVALID_HANDLE_VALUE) {
            DWORD wr = 0;
            ok = (WriteFile(wf, st->data, (DWORD)st->len, &wr, 0) && wr == (DWORD)st->len) ? 1 : 0;
            CloseHandle(wf);
        }
        if (!ok) {
            DeleteFileW(out_path);
            out_path[0] = 0;
        }
    }
    scratch_end(sc);
    return ok;
}

static void win32_video_set_stream(WinVidState *s, WinVidStream *st) {
    AcquireSRWLockExclusive(&s->lock);
    WinVidStream *prev = s->stream;
    s->stream = st;
    if (st) win_vstream_ref(st);
    b32 already_stopping = (s->phase == WINVID_STOPPING) ? 1 : 0;
    ReleaseSRWLockExclusive(&s->lock);
    if (prev) win_vstream_unref(prev);
    if (already_stopping && st) win_vstream_cancel(st);
}

/* ---- Media Foundation Reader & Stream Setup ---- */

static const GUID *win_vfmt_to_guid(WinVidFmt fmt) {
    switch (fmt) {
        case WIN_VFMT_RGB32: return &kMFVideoFormat_RGB32;
        case WIN_VFMT_NV12:  return &kMFVideoFormat_NV12;
        case WIN_VFMT_IYUV:  return &kMFVideoFormat_IYUV;
        case WIN_VFMT_YV12:  return &kMFVideoFormat_YV12;
        case WIN_VFMT_YUY2:  return &kMFVideoFormat_YUY2;
        default:             return 0;
    }
}

static WinVidFmt win_guid_to_vfmt(const GUID *g) {
    if (mem_eq(g, &kMFVideoFormat_RGB32, sizeof(GUID))) return WIN_VFMT_RGB32;
    if (mem_eq(g, &kMFVideoFormat_NV12,  sizeof(GUID))) return WIN_VFMT_NV12;
    if (mem_eq(g, &kMFVideoFormat_IYUV,  sizeof(GUID))) return WIN_VFMT_IYUV;
    if (mem_eq(g, &kMFVideoFormat_YV12,  sizeof(GUID))) return WIN_VFMT_YV12;
    if (mem_eq(g, &kMFVideoFormat_YUY2,  sizeof(GUID))) return WIN_VFMT_YUY2;
    return WIN_VFMT_NONE;
}

static b32 win32_mf_query_video_fmt(IMFSourceReader *reader, DWORD vid_idx, WinMfVidFmt *out) {
    IMFMediaType *cur = 0;
    if (FAILED(IMFSourceReader_GetCurrentMediaType(reader, vid_idx, &cur)) || !cur) return 0;

    GUID sub = {0};
    if (SUCCEEDED(IMFMediaType_GetGUID(cur, &kMF_MT_SUBTYPE, &sub))) {
        WinVidFmt f = win_guid_to_vfmt(&sub);
        if (f != WIN_VFMT_NONE) out->fmt = f;
    }

    UINT64 fsz = 0;
    if (SUCCEEDED(IMFMediaType_GetUINT64(cur, &kMF_MT_FRAME_SIZE, &fsz))) {
        out->buf_w = (i32)(fsz >> WIN_HSHIFT_32);
        out->buf_h = (i32)(fsz & WIN_LOW_U32_MASK);
    }

    UINT32 raw_stride = 0;
    if (SUCCEEDED(IMFMediaType_GetUINT32(cur, &kMF_MT_DEFAULT_STRIDE, &raw_stride)) && raw_stride != 0) {
        out->def_stride = (i32)raw_stride;
    } else if (out->fmt == WIN_VFMT_RGB32) {
        out->def_stride = out->buf_w * WIN_PX_BYTES;
    } else if (out->fmt == WIN_VFMT_YUY2) {
        out->def_stride = out->buf_w * WIN_STEREO_CH;
    } else {
        out->def_stride = out->buf_w;
    }

    out->crop_x = 0;
    out->crop_y = 0;
    out->disp_w = out->buf_w;
    out->disp_h = out->buf_h;
    MFVideoArea area = {0};
    UINT32 blob_sz = 0;
    if ((SUCCEEDED(IMFMediaType_GetBlob(cur, &kMF_MT_MINIMUM_DISPLAY_APERTURE,
                                        (UINT8 *)&area, sizeof(area), &blob_sz)) ||
         SUCCEEDED(IMFMediaType_GetBlob(cur, &kMF_MT_GEOMETRIC_APERTURE,
                                        (UINT8 *)&area, sizeof(area), &blob_sz))) &&
        blob_sz == sizeof(area) && area.Area.cx > 0 && area.Area.cy > 0) {
        i32 ax = i32_clamp(0, (i32)area.OffsetX.value, i32_max(0, out->buf_w - 1));
        i32 ay = i32_clamp(0, (i32)area.OffsetY.value, i32_max(0, out->buf_h - 1));
        i32 aw = i32_min((i32)area.Area.cx, out->buf_w - ax);
        i32 ah = i32_min((i32)area.Area.cy, out->buf_h - ay);
        if (aw > 0 && ah > 0) {
            out->crop_x = ax;
            out->crop_y = ay;
            out->disp_w = aw;
            out->disp_h = ah;
        }
    }

    UINT32 yuv_mat = 0;
    if (SUCCEEDED(IMFMediaType_GetUINT32(cur, &kMF_MT_YUV_MATRIX, &yuv_mat)) && yuv_mat != 0) {
        out->bt709 = (yuv_mat == WIN_YUV_MATRIX_BT709) ? 1 : 0;
    } else {
        out->bt709 = (out->disp_h >= WIN_HD_MIN_H) ? 1 : 0;
    }

    IMFMediaType_Release(cur);
    return (out->fmt != WIN_VFMT_NONE && out->buf_w > 0 && out->buf_h > 0 &&
            out->disp_w > 0 && out->disp_h > 0 &&
            out->disp_w <= WIN_VID_MAX_DIM && out->disp_h <= WIN_VID_MAX_DIM) ? 1 : 0;
}

static void win32_mf_find_streams(IMFSourceReader *reader, DWORD *out_vid, DWORD *out_aud) {
    *out_vid = WIN_STREAM_NONE;
    *out_aud = WIN_STREAM_NONE;
    for (DWORD si = 0; si < WIN_PROBE_STREAM_MAX; ++si) {
        IMFMediaType *nt = 0;
        HRESULT hr = IMFSourceReader_GetNativeMediaType(reader, si, 0, &nt);
        if (hr == WIN_MF_E_INVALIDSTREAMNUMBER) break;
        if (FAILED(hr) || !nt) continue;
        GUID major = {0};
        if (SUCCEEDED(IMFMediaType_GetGUID(nt, &kMF_MT_MAJOR_TYPE, &major))) {
            if (*out_vid == WIN_STREAM_NONE && mem_eq(&major, &kMFMediaType_Video, sizeof(GUID))) {
                *out_vid = si;
            } else if (*out_aud == WIN_STREAM_NONE && mem_eq(&major, &kMFMediaType_Audio, sizeof(GUID))) {
                *out_aud = si;
            }
        }
        IMFMediaType_Release(nt);
        if (*out_vid != WIN_STREAM_NONE && *out_aud != WIN_STREAM_NONE) break;
    }
}

static b32 win32_mf_try_set_vfmt(IMFSourceReader *reader, DWORD vid_idx, WinVidFmt fmt) {
    const GUID *sub = win_vfmt_to_guid(fmt);
    if (!sub) return 0;
    IMFMediaType *vtype = 0;
    if (FAILED(g_mf.mf_create_media_type(&vtype)) || !vtype) return 0;
    IMFMediaType_SetGUID(vtype, &kMF_MT_MAJOR_TYPE, &kMFMediaType_Video);
    IMFMediaType_SetGUID(vtype, &kMF_MT_SUBTYPE, sub);
    b32 ok = SUCCEEDED(IMFSourceReader_SetCurrentMediaType(reader, vid_idx, 0, vtype)) ? 1 : 0;
    IMFMediaType_Release(vtype);
    return ok;
}

#include "platform/os_win32_mfstream.h"
static IMFSourceReader *win32_mf_open_reader(const wchar_t *cpath, IMFByteStream *bstream,
                                             DWORD *out_vid_idx, DWORD *out_aud_idx, WinMfVidFmt *out_vfmt) {
    static const WinVidFmt kSoftOrder[] = {
        WIN_VFMT_RGB32, WIN_VFMT_NV12, WIN_VFMT_IYUV, WIN_VFMT_YV12, WIN_VFMT_YUY2
    };
    static const WinVidFmt kHwOrder[] = {
        WIN_VFMT_NV12, WIN_VFMT_IYUV, WIN_VFMT_YV12, WIN_VFMT_YUY2, WIN_VFMT_RGB32
    };

    for (i32 attempt = 0; attempt < WIN_MF_OPEN_ATTEMPTS; ++attempt) {
        IMFAttributes *attrs = 0;
        if (g_mf.mf_create_attributes && attempt < 2) {
            if (SUCCEEDED(g_mf.mf_create_attributes(&attrs, WIN_ATTR_INIT_CAP)) && attrs) {
                if (attempt == 0) {
                    IMFAttributes_SetUINT32(attrs, &kMF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
                } else {
                    IMFAttributes_SetUINT32(attrs, &kMF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
                }
            }
        }

        IMFSourceReader *reader = 0;
        HRESULT hr = bstream ? g_mf.mf_create_reader_from_stream(bstream, attrs, &reader)
                             : g_mf.mf_create_reader_from_url(cpath, attrs, &reader);
        if (attrs) IMFAttributes_Release(attrs);
        if (FAILED(hr) || !reader) continue;

        DWORD vid_idx = WIN_STREAM_NONE;
        DWORD aud_idx = WIN_STREAM_NONE;
        win32_mf_find_streams(reader, &vid_idx, &aud_idx);
        if (vid_idx == WIN_STREAM_NONE) {
            IMFSourceReader_Release(reader);
            return 0;
        }

        IMFSourceReader_SetStreamSelection(reader, (DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
        IMFSourceReader_SetStreamSelection(reader, vid_idx, TRUE);

        const WinVidFmt *order = (attempt == 0) ? kSoftOrder : kHwOrder;
        isize order_n = (attempt == 0) ? countof(kSoftOrder) : countof(kHwOrder);
        WinVidFmt chosen = WIN_VFMT_NONE;
        for (isize i = 0; i < order_n; ++i) {
            if (win32_mf_try_set_vfmt(reader, vid_idx, order[i])) {
                chosen = order[i];
                break;
            }
        }
        if (chosen != WIN_VFMT_NONE) {
            mem_zero(out_vfmt, sizeof(*out_vfmt));
            out_vfmt->fmt = chosen;
            if (win32_mf_query_video_fmt(reader, vid_idx, out_vfmt)) {
                *out_vid_idx = vid_idx;
                *out_aud_idx = aud_idx;
                return reader;
            }
        }
        IMFSourceReader_Release(reader);
    }
    return 0;
}

static b32 win32_mf_open_wave_from_current(IMFSourceReader *reader, DWORD aud_idx, WavePlayer *wp) {
    wave_player_close(wp);
    IMFMediaType *cur_at = 0;
    if (FAILED(IMFSourceReader_GetCurrentMediaType(reader, aud_idx, &cur_at)) || !cur_at) return 0;

    GUID sub = {0};
    UINT32 ch = 0;
    UINT32 sr = 0;
    UINT32 bps = 0;
    IMFMediaType_GetGUID(cur_at, &kMF_MT_SUBTYPE, &sub);
    IMFMediaType_GetUINT32(cur_at, &kMF_MT_AUDIO_NUM_CHANNELS, &ch);
    IMFMediaType_GetUINT32(cur_at, &kMF_MT_AUDIO_SAMPLES_PER_SECOND, &sr);
    IMFMediaType_GetUINT32(cur_at, &kMF_MT_AUDIO_BITS_PER_SAMPLE, &bps);
    IMFMediaType_Release(cur_at);

    b32 is_pcm16 = mem_eq(&sub, &kMFAudioFormat_PCM, sizeof(GUID)) && bps == WIN_PCM_BITS;
    b32 is_f32   = mem_eq(&sub, &kMFAudioFormat_Float, sizeof(GUID)) && bps == WIN_FLOAT_BITS;
    if (ch == 0 || sr == 0 || (!is_pcm16 && !is_f32)) return 0;

    u32 out_ch = (ch > WIN_STEREO_CH) ? WIN_STEREO_CH : ch;
    WAVEFORMATEX wf = {0};
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = (WORD)out_ch;
    wf.nSamplesPerSec = sr;
    wf.wBitsPerSample = WIN_PCM_BITS;
    wf.nBlockAlign = (WORD)(out_ch * sizeof(i16));
    wf.nAvgBytesPerSec = sr * wf.nBlockAlign;
    if (waveOutOpen(&wp->hwo, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        wp->hwo = 0;
        return 0;
    }
    wp->src_ch = ch;
    wp->out_ch = out_ch;
    wp->is_float = is_f32;
    return 1;
}

static b32 win32_mf_setup_audio(IMFSourceReader *reader, DWORD aud_idx, WavePlayer *wp) {
    if (aud_idx == WIN_STREAM_NONE) return 0;
    b32 fmt_ok = 0;
    for (i32 mode = 0; mode < WIN_MF_AUD_MODES && !fmt_ok; ++mode) {
        IMFMediaType *atype = 0;
        if (FAILED(g_mf.mf_create_media_type(&atype)) || !atype) break;
        IMFMediaType_SetGUID(atype, &kMF_MT_MAJOR_TYPE, &kMFMediaType_Audio);
        if (mode == 0) {
            IMFMediaType_SetGUID(atype, &kMF_MT_SUBTYPE, &kMFAudioFormat_PCM);
            IMFMediaType_SetUINT32(atype, &kMF_MT_AUDIO_BITS_PER_SAMPLE, WIN_PCM_BITS);
        } else if (mode == 1) {
            IMFMediaType_SetGUID(atype, &kMF_MT_SUBTYPE, &kMFAudioFormat_PCM);
        } else {
            IMFMediaType_SetGUID(atype, &kMF_MT_SUBTYPE, &kMFAudioFormat_Float);
        }
        if (SUCCEEDED(IMFSourceReader_SetCurrentMediaType(reader, aud_idx, 0, atype))) {
            fmt_ok = win32_mf_open_wave_from_current(reader, aud_idx, wp);
        }
        IMFMediaType_Release(atype);
    }
    if (fmt_ok) {
        IMFSourceReader_SetStreamSelection(reader, aud_idx, TRUE);
    }
    return fmt_ok;
}

/* ---- Decode Thread ---- */

static DWORD WINAPI win32_video_thread(LPVOID arg) {
    WinVidState *s = (WinVidState *)arg;
    b32 com_ok = SUCCEEDED(CoInitializeEx(0, COINIT_MULTITHREADED)) ? 1 : 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    char *url = arena_push(scratch.arena, char, WIN_VIDEO_URL_CAP);
    AcquireSRWLockExclusive(&s->lock);
    cstr_copy_cstr(url, WIN_VIDEO_URL_CAP, s->url);
    ReleaseSRWLockExclusive(&s->lock);

    wchar_t *cpath = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    char *cache_u8 = arena_push(scratch.arena, char, PATH_CAP);
    WavePlayer *wp = arena_new(scratch.arena, WavePlayer);
    b32 is_temp = 0;
    b32 from_disk_cache = 0;
    WinVidStream *vstream = 0;
    IMFSourceReader *reader = 0;
    DWORD video_stream_idx = WIN_STREAM_NONE;
    DWORD audio_stream_idx = WIN_STREAM_NONE;
    WinMfVidFmt vfmt = {0};

    cpath[0] = 0;
    cache_u8[0] = 0;

    if (cstr_starts_with(url, "file://")) {
        const char *p = url + WIN_FILE_PREFIX_LEN;
        if (p[0] == '/' && ascii_is_alpha((u8)p[1]) && p[2] == ':') p++;
        win32_utf8_to_wide(p, cstr_len(p), cpath, WIN32_PATH_CAP);
    } else if (str_url_is_http(url)) {
        char cdir[PATH_CAP];
        cdir[0] = 0;
        AcquireSRWLockShared(&g_vid_mu);
        cstr_copy_cstr(cdir, (isize)sizeof(cdir), g_vid_cache_dir);
        ReleaseSRWLockShared(&g_vid_mu);
        if (cdir[0] && base_url_cache_path(cdir, url, cache_u8, PATH_CAP)) {
            win32_utf8_to_wide(cache_u8, cstr_len(cache_u8), cpath, WIN32_PATH_CAP);
            if (win32_file_exists_nonempty_w(cpath)) {
                os_fs_touch(cache_u8);
                from_disk_cache = 1;
            } else {
                cpath[0] = 0;
            }
        }

        if (!from_disk_cache) {
            vstream = win_vstream_create(url, cache_u8);
            if (!vstream) goto fail_open;
            win32_video_set_stream(s, vstream);
            if (!win_vstream_start_download(vstream)) goto fail_open;

            u8 hdr[WIN_VSTREAM_HDR_BYTES] = {0};
            i32 got_hdr = 0;
            if (!win_vstream_wait_header(vstream, WIN_VSTREAM_HDR_BYTES, hdr, &got_hdr)) {
                goto fail_open;
            }
            if (win32_bytes_are_ebml(hdr, got_hdr) && win32_webm_play_source(s, 0, vstream, wp)) {
                goto done_vid;
            }
            if (mf_load_syms() && g_mf.mf_create_reader_from_stream &&
                g_mf.mf_create_async_result && g_mf.mf_invoke_callback) {
                IMFByteStream *bstream = win_mf_byte_stream_create(vstream);
                if (bstream) {
                    reader = win32_mf_open_reader(0, bstream, &video_stream_idx, &audio_stream_idx, &vfmt);
                    IMFByteStream_Release(bstream);
                    if (reader) goto got_reader;
                }
            }
            if (!win_vstream_wait_eof(vstream)) goto fail_open;
            if (cache_u8[0] && win_vstream_saved_cache(vstream)) {
                win32_utf8_to_wide(cache_u8, cstr_len(cache_u8), cpath, WIN32_PATH_CAP);
            } else if (cache_u8[0] && os_fs_write_file_atomic(cache_u8, vstream->data, vstream->len)) {
                win32_utf8_to_wide(cache_u8, cstr_len(cache_u8), cpath, WIN32_PATH_CAP);
            } else if (win32_vstream_write_temp(vstream, cpath, WIN32_PATH_CAP)) {
                is_temp = 1;
            } else {
                goto fail_open;
            }
        }
    } else {
        win32_utf8_to_wide(url, cstr_len(url), cpath, WIN32_PATH_CAP);
    }

    if (!cpath[0]) goto fail_open;
    if (win32_file_is_ebml(cpath) && win32_webm_play_source(s, cpath, 0, wp)) goto done_vid;

    if (!mf_load_syms()) {
        goto fail_open;
    }

    reader = win32_mf_open_reader(cpath, 0, &video_stream_idx, &audio_stream_idx, &vfmt);
    if (!reader) {
        if (win32_webm_play_source(s, cpath, 0, wp)) goto done_vid;
        if (from_disk_cache && cpath[0]) DeleteFileW(cpath);
        goto fail_open;
    }
got_reader:;

    f64 dur_sec = 0.0;
    PROPVARIANT pv = {0};
    if (SUCCEEDED(IMFSourceReader_GetPresentationAttribute(reader, (DWORD)MF_SOURCE_READER_MEDIASOURCE,
                                                           &kMF_PD_DURATION, &pv))) {
        if (pv.vt == VT_UI8) dur_sec = (f64)pv.uhVal.QuadPart * WIN_HNS_TO_SEC;
        else if (pv.vt == VT_I8) dur_sec = (f64)pv.hVal.QuadPart * WIN_HNS_TO_SEC;
        PropVariantClear(&pv);
    }

    b32 has_audio = win32_mf_setup_audio(reader, audio_stream_idx, wp);

    AcquireSRWLockExclusive(&s->lock);
    s->dur_sec = dur_sec;
    s->has_audio = has_audio;
    ReleaseSRWLockExclusive(&s->lock);

    WinVidClock clk = {0};

    for (;;) {
        WinVidCtrl ctrl = win_vid_poll_ctrl(s);
        if (ctrl.stop) break;

        if (ctrl.do_seek) {
            PROPVARIANT sv = {0};
            sv.vt = VT_I8;
            sv.hVal.QuadPart = (LONGLONG)(ctrl.seek_sec * WIN_SEC_TO_HNS);
            IMFSourceReader_SetCurrentPosition(reader, &kGUID_NULL, &sv);
            if (wp->hwo) waveOutReset(wp->hwo);
            clk.have_base = 0;
        }

        if (!ctrl.playing && !ctrl.do_seek && ctrl.has_frame) {
            Sleep(WIN_PAUSED_SLEEP_MS);
            clk.have_base = 0;
            continue;
        }

        DWORD stream_idx = 0;
        DWORD flags = 0;
        LONGLONG ts = 0;
        IMFSample *sample = 0;
        HRESULT hr = IMFSourceReader_ReadSample(reader, (DWORD)MF_SOURCE_READER_ANY_STREAM,
                                                0, &stream_idx, &flags, &ts, &sample);
        if (FAILED(hr) || (flags & MF_SOURCE_READERF_ERROR)) {
            if (sample) IMFSample_Release(sample);
            win_vid_mark_failed(s);
            break;
        }
        if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
            if (stream_idx == video_stream_idx) {
                win32_mf_query_video_fmt(reader, video_stream_idx, &vfmt);
            } else if (has_audio && stream_idx == audio_stream_idx) {
                has_audio = win32_mf_open_wave_from_current(reader, audio_stream_idx, wp);
                if (!has_audio) IMFSourceReader_SetStreamSelection(reader, audio_stream_idx, FALSE);
            }
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
            if (sample) IMFSample_Release(sample);
            if (ctrl.loop) {
                PROPVARIANT sv = {0};
                sv.vt = VT_I8;
                sv.hVal.QuadPart = 0;
                IMFSourceReader_SetCurrentPosition(reader, &kGUID_NULL, &sv);
                if (wp->hwo) waveOutReset(wp->hwo);
                clk.have_base = 0;
                continue;
            }
            win_vid_pause_on_eos(s);
            continue;
        }
        if (!sample) continue;

        IMFMediaBuffer *mb = 0;
        if (SUCCEEDED(IMFSample_ConvertToContiguousBuffer(sample, &mb)) && mb) {
            if (stream_idx == video_stream_idx && vfmt.disp_w > 0 && vfmt.disp_h > 0) {
                f64 pts = (f64)ts * WIN_HNS_TO_SEC;
                win_vid_clock_pace(&clk, pts, ctrl.playing);
                u32 *px = win_vid_begin_frame(s, vfmt.disp_w, vfmt.disp_h);
                b32 ok = (px && win32_decode_video_buffer(mb, &vfmt, px)) ? 1 : 0;
                win_vid_end_frame(s, pts, ok);
            } else if (has_audio && stream_idx == audio_stream_idx && ctrl.playing) {
                BYTE *ptr = 0;
                DWORD cur_len = 0;
                if (SUCCEEDED(IMFMediaBuffer_Lock(mb, &ptr, 0, &cur_len)) && ptr && cur_len > 0) {
                    wave_player_write(wp, ptr, cur_len, ctrl.gain);
                    IMFMediaBuffer_Unlock(mb);
                }
            }
            IMFMediaBuffer_Release(mb);
        }
        IMFSample_Release(sample);
    }

    wave_player_close(wp);
    IMFSourceReader_Release(reader);
done_vid:
    if (is_temp && cpath[0]) DeleteFileW(cpath);
    if (vstream) {
        win_vstream_cancel(vstream);
        win_vstream_unref(vstream);
    }
    scratch_end(scratch);
    os_scratch_release();
    if (com_ok) CoUninitialize();
    win_vid_state_release(s);
    InterlockedDecrement(&g_win_vid_threads);
    return 0;

fail_open:
    if (is_temp && cpath[0]) DeleteFileW(cpath);
    if (vstream) {
        win_vstream_cancel(vstream);
        win_vstream_unref(vstream);
    }
    AcquireSRWLockExclusive(&s->lock);
    if (s->phase != WINVID_STOPPING) s->phase = WINVID_FAILED;
    ReleaseSRWLockExclusive(&s->lock);
    os_wake_event_loop();
    scratch_end(scratch);
    os_scratch_release();
    if (com_ok) CoUninitialize();
    win_vid_state_release(s);
    InterlockedDecrement(&g_win_vid_threads);
    return 0;
}

/* ---- Public OS Video API ---- */

OS_VideoHandle os_video_open(const char *url, f32 volume, b32 loop) {
    OS_VideoHandle h = {0};
    if (!url || !url[0] || !str_url_is_http(url)) return h;
    AcquireSRWLockExclusive(&g_vid_mu);
    i32 slot = IDX_NONE;
    for (i32 i = 0; i < WIN_VIDEO_SLOTS; ++i) {
        if (!g_videos[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        ReleaseSRWLockExclusive(&g_vid_mu);
        return h;
    }

    WinVidState *st = (WinVidState *)os_mem_calloc(1, sizeof(WinVidState));
    if (!st) {
        ReleaseSRWLockExclusive(&g_vid_mu);
        return h;
    }
    InitializeSRWLock(&st->lock);
    st->ref_count = 2;
    cstr_copy_cstr(st->url, (isize)sizeof(st->url), url);
    st->phase = WINVID_PLAYING;
    st->loop = loop;
    st->volume = f32_clamp(0.0f, volume, 1.0f);
    st->muted = (volume <= WIN_MUTE_EPS) ? 1 : 0;

    InterlockedIncrement(&g_win_vid_threads);
    HANDLE th = CreateThread(0, 0, win32_video_thread, st, 0, 0);
    if (!th) {
        InterlockedDecrement(&g_win_vid_threads);
        os_mem_free(st);
        ReleaseSRWLockExclusive(&g_vid_mu);
        return h;
    }
    CloseHandle(th);

    WinVideoSlot *vs = &g_videos[slot];
    u32 next_gen = vs->gen + 1;
    if (next_gen == 0) next_gen = 1;
    vs->used = 1;
    vs->gen = next_gen;
    vs->st = st;
    h.id = ((u32)(slot + 1)) | (next_gen << WIN_VID_GEN_SHIFT);
    ReleaseSRWLockExclusive(&g_vid_mu);
    return h;
}

OS_VideoFrame os_video_poll(OS_VideoHandle h, b32 *out_new_frame) {
    OS_VideoFrame out = {0};
    if (out_new_frame) *out_new_frame = 0;
    AcquireSRWLockExclusive(&g_vid_mu);
    WinVidState *s = win_vid_resolve(h);
    if (!s) {
        ReleaseSRWLockExclusive(&g_vid_mu);
        return out;
    }

    AcquireSRWLockExclusive(&s->lock);
    if (s->new_frame && s->pixels && s->w > 0 && s->h > 0) {
        if (s->front_w != s->w || s->front_h != s->h || !s->front_pixels) {
            os_mem_free(s->front_pixels);
            s->front_pixels = (u32 *)os_mem_alloc((usize)s->w * (usize)s->h * sizeof(u32));
            s->front_w = s->w;
            s->front_h = s->h;
        }
        if (s->front_pixels) {
            mem_copy(s->front_pixels, s->pixels, (usize)s->w * (usize)s->h * sizeof(u32));
            if (out_new_frame) *out_new_frame = 1;
        }
        s->new_frame = 0;
    }
    out.pixels = s->front_pixels;
    out.w = s->front_w;
    out.h = s->front_h;
    out.pos_sec = s->pos_sec;
    out.dur_sec = s->dur_sec;
    out.has_audio = s->has_audio;
    out.playing = (s->phase == WINVID_PLAYING);
    out.ready = (s->front_pixels != 0) ? 1 : 0;
    out.failed = (s->phase == WINVID_FAILED);
    if (s->stream) win_vstream_get_status(s->stream, &out.http_status, &out.retry_after_sec);
    ReleaseSRWLockExclusive(&s->lock);
    ReleaseSRWLockExclusive(&g_vid_mu);
    return out;
}

void os_video_set_playing(OS_VideoHandle h, b32 playing) {
    AcquireSRWLockExclusive(&g_vid_mu);
    WinVidState *s = win_vid_resolve(h);
    if (s) {
        AcquireSRWLockExclusive(&s->lock);
        if (s->phase == WINVID_PLAYING || s->phase == WINVID_PAUSED) {
            s->phase = playing ? WINVID_PLAYING : WINVID_PAUSED;
        }
        ReleaseSRWLockExclusive(&s->lock);
    }
    ReleaseSRWLockExclusive(&g_vid_mu);
}

void os_video_set_volume(OS_VideoHandle h, f32 volume, b32 muted) {
    AcquireSRWLockExclusive(&g_vid_mu);
    WinVidState *s = win_vid_resolve(h);
    if (s) {
        AcquireSRWLockExclusive(&s->lock);
        s->volume = f32_clamp(0.0f, volume, 1.0f);
        s->muted = muted;
        ReleaseSRWLockExclusive(&s->lock);
    }
    ReleaseSRWLockExclusive(&g_vid_mu);
}

void os_video_set_loop(OS_VideoHandle h, b32 loop) {
    AcquireSRWLockExclusive(&g_vid_mu);
    WinVidState *s = win_vid_resolve(h);
    if (s) {
        AcquireSRWLockExclusive(&s->lock);
        s->loop = loop;
        ReleaseSRWLockExclusive(&s->lock);
    }
    ReleaseSRWLockExclusive(&g_vid_mu);
}

void os_video_seek(OS_VideoHandle h, f64 seconds, b32 accurate) {
    (void)accurate;
    AcquireSRWLockExclusive(&g_vid_mu);
    WinVidState *s = win_vid_resolve(h);
    if (s) {
        AcquireSRWLockExclusive(&s->lock);
        s->seek_target_sec = f64_max(0.0, seconds);
        s->seek_pending = 1;
        ReleaseSRWLockExclusive(&s->lock);
    }
    ReleaseSRWLockExclusive(&g_vid_mu);
}

void os_video_close(OS_VideoHandle h) {
    WinVidState *st = 0;
    AcquireSRWLockExclusive(&g_vid_mu);
    if (h.id != 0) {
        u32 idx = (h.id & WIN_VID_SLOT_MASK) - 1u;
        u32 gen = h.id >> WIN_VID_GEN_SHIFT;
        if (idx < WIN_VIDEO_SLOTS && g_videos[idx].used && g_videos[idx].gen == gen) {
            st = g_videos[idx].st;
            g_videos[idx].st = 0;
            g_videos[idx].used = 0;
            g_videos[idx].gen = gen + 1;
            if (g_videos[idx].gen == 0) g_videos[idx].gen = 1;
        }
    }
    ReleaseSRWLockExclusive(&g_vid_mu);
    if (st) {
        AcquireSRWLockExclusive(&st->lock);
        st->phase = WINVID_STOPPING;
        WinVidStream *vst = st->stream;
        if (vst) win_vstream_ref(vst);
        ReleaseSRWLockExclusive(&st->lock);
        if (vst) {
            win_vstream_cancel(vst);
            win_vstream_unref(vst);
        }
        win_vid_state_release(st);
    }
}

void win32_video_close_all(void) {
    for (i32 i = 0; i < WIN_VIDEO_SLOTS; ++i) {
        if (g_videos[i].used) {
            OS_VideoHandle h = { ((u32)(i + 1)) | (g_videos[i].gen << WIN_VID_GEN_SHIFT) };
            os_video_close(h);
        }
    }
    enum { WIN_MF_SHUTDOWN_POLL_MS = 10, WIN_MF_SHUTDOWN_WAIT_ITERS = 200 };
    for (i32 i = 0; i < WIN_MF_SHUTDOWN_WAIT_ITERS; ++i) {
        if (InterlockedCompareExchange(&g_win_vid_threads, 0, 0) <= 0) break;
        Sleep(WIN_MF_SHUTDOWN_POLL_MS);
    }
    if (g_mf.ok && g_mf.mf_shutdown) {
        g_mf.mf_shutdown();
        g_mf.ok = 0;
    }
}

u64 os_video_ram_bytes(i32 *out_active_count) {
    u64 total = 0;
    i32 active = 0;
    AcquireSRWLockShared(&g_vid_mu);
    for (i32 i = 0; i < WIN_VIDEO_SLOTS; ++i) {
        if (!g_videos[i].used || !g_videos[i].st) continue;
        WinVidState *st = g_videos[i].st;
        active++;
        total += (u64)sizeof(*st);
        AcquireSRWLockShared(&st->lock);
        if (st->pixels && st->w > 0 && st->h > 0) {
            total += (u64)st->w * (u64)st->h * (u64)sizeof(u32);
        }
        if (st->front_pixels && st->front_w > 0 && st->front_h > 0) {
            total += (u64)st->front_w * (u64)st->front_h * (u64)sizeof(u32);
        }
        if (st->stream) {
            total += win_vstream_ram_bytes(st->stream);
        }
        ReleaseSRWLockShared(&st->lock);
    }
    ReleaseSRWLockShared(&g_vid_mu);
    if (out_active_count) *out_active_count = active;
    return total;
}
