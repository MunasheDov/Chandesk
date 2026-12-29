/*
 * Windows Hardened Image Decoders (WIC for JPEG/PNG/WebP + base/base_gif.h for GIF),
 * WIC PNG Encoder for Clipboard, and Dynamically-Loaded Media Foundation + waveOut Video Playback.
 *
 * Pure C11 (-DCOBJMACROS), 100% CRT-free, zero app-domain types.
 */

#include "os_win32_internal.h"
#include "base/base_gif.h"

#include <objbase.h>
#include <wincodec.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mmsystem.h>

/* ---- Local GUID constants (avoids linking extra static GUID archives) ---- */

static const GUID kGUID_NULL = { 0, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } };
static const GUID kCLSID_WICImagingFactory = {
    0xcacaf262, 0x9370, 0x4615, { 0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a }
};
static const GUID kIID_IWICImagingFactory = {
    0xec5ec8a9, 0xc395, 0x4314, { 0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70 }
};
static const GUID kGUID_WICPixelFormat32bppBGRA = {
    0x6fddc324, 0x4e03, 0x4bfe, { 0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0f }
};
static const GUID kGUID_ContainerFormatPng = {
    0x1b7cfaf4, 0x713f, 0x473c, { 0xbb, 0xcd, 0x61, 0x37, 0x42, 0x5f, 0xae, 0xaf }
};

static const GUID kMF_MT_MAJOR_TYPE = {
    0x48eba18e, 0xf8c9, 0x4687, { 0xbf, 0x11, 0x0a, 0x74, 0xc9, 0xf9, 0x6a, 0x8f }
};
static const GUID kMF_MT_SUBTYPE = {
    0xf7e34c9a, 0x42e8, 0x4714, { 0xb7, 0x4b, 0xcb, 0x29, 0xd7, 0x2c, 0x35, 0xe5 }
};
static const GUID kMF_MT_FRAME_SIZE = {
    0x1652c33d, 0xd6b2, 0x4012, { 0xb8, 0x34, 0x72, 0x03, 0x08, 0x49, 0xa3, 0x7d }
};
static const GUID kMF_MT_AUDIO_NUM_CHANNELS = {
    0x37e48bf5, 0x645e, 0x4c5b, { 0x89, 0xde, 0xad, 0xa9, 0xe2, 0x9b, 0x69, 0x6a }
};
static const GUID kMF_MT_AUDIO_SAMPLES_PER_SECOND = {
    0x5faeeae7, 0x0290, 0x4c31, { 0x9e, 0x8a, 0xc5, 0x34, 0xf6, 0x8d, 0x9d, 0xba }
};
static const GUID kMF_MT_AUDIO_BITS_PER_SAMPLE = {
    0xf2deb57f, 0x40fa, 0x4764, { 0xaa, 0x33, 0xed, 0x4f, 0x2d, 0x1f, 0xf6, 0x69 }
};
static const GUID kMF_PD_DURATION = {
    0x6c990d33, 0xbb8e, 0x477a, { 0x85, 0x98, 0x0d, 0x5d, 0x96, 0xfc, 0xd8, 0x8a }
};
static const GUID kMFMediaType_Video = {
    0x73646976, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 }
};
static const GUID kMFMediaType_Audio = {
    0x73647561, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 }
};
static const GUID kMFVideoFormat_RGB32 = {
    0x00000016, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 }
};
static const GUID kMFAudioFormat_PCM = {
    0x00000001, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 }
};

enum {
    WIN_IMG_MIN_BYTES     = 8,
    WIN_GIF_MAGIC_LEN     = 4,
    WIN_PX_BYTES          = 4,
    WIN_VIDEO_URL_CAP     = 512,
    WIN_VID_SLOT_MASK     = 0xFFu,
    WIN_VID_GEN_SHIFT     = 8,
    WIN_GAIN_FIXED_SCALE  = 256,
    WIN_FILE_PREFIX_LEN   = 7,
    WIN_VIDEO_MAX_MB      = 48,
    WIN_EXT_SCAN_MAX      = 6,
    WIN_EXT_BUF_CAP       = 10,
    WIN_EXT_COPY_MAX      = 8,
    WIN_TEMP_NAME_CAP     = 64,
    WIN_PROBE_STREAM_MAX  = 8,
    WIN_LOW_U32_MASK      = 0xFFFFFFFFu,
    WIN_PCM_BITS          = 16,
    WIN_PAUSED_SLEEP_MS   = 15,
    WIN_EOS_SLEEP_MS      = 20,
    WIN_ALPHA_OPAQUE_MASK = 0xFF000000u,
};

#define WIN_GAIN_FIXED_F  256.0f
#define WIN_HNS_TO_SEC    1e-7
#define WIN_SEC_TO_HNS    1e7
#define WIN_SYNC_MIN_SEC  0.002
#define WIN_SYNC_MAX_SEC  0.5
#define WIN_SEC_TO_MS     1000.0
#define WIN_MUTE_EPS      0.001f

/* ============================================================================
 * Hardened WIC Image Decoder & PNG Encoder
 * ============================================================================ */

static HRESULT win32_create_wic_factory(IWICImagingFactory **out_fac, b32 *out_did_com_init) {
    *out_fac = 0;
    *out_did_com_init = 0;
    HRESULT hr = CoCreateInstance(&kCLSID_WICImagingFactory, 0, CLSCTX_INPROC_SERVER,
                                  &kIID_IWICImagingFactory, (void **)out_fac);
    if (hr == CO_E_NOTINITIALIZED) {
        if (SUCCEEDED(CoInitializeEx(0, COINIT_MULTITHREADED))) {
            *out_did_com_init = 1;
            hr = CoCreateInstance(&kCLSID_WICImagingFactory, 0, CLSCTX_INPROC_SERVER,
                                  &kIID_IWICImagingFactory, (void **)out_fac);
        }
    }
    return hr;
}

static b32 decode_wic(const u8 *data, isize len, OS_DecodedImage *out) {
    if (!data || len < WIN_IMG_MIN_BYTES) return 0;
    IWICImagingFactory *fac = 0;
    b32 did_com = 0;
    if (FAILED(win32_create_wic_factory(&fac, &did_com)) || !fac) {
        if (did_com) CoUninitialize();
        return 0;
    }

    b32 ok = 0;
    IWICStream *stream = 0;
    IWICBitmapDecoder *dec = 0;
    IWICBitmapFrameDecode *frame = 0;
    IWICFormatConverter *conv = 0;

    if (SUCCEEDED(IWICImagingFactory_CreateStream(fac, &stream)) && stream &&
        SUCCEEDED(IWICStream_InitializeFromMemory(stream, (BYTE *)data, (DWORD)len)) &&
        SUCCEEDED(IWICImagingFactory_CreateDecoderFromStream(fac, (IStream *)stream, 0,
                                                             WICDecodeMetadataCacheOnDemand, &dec)) &&
        dec &&
        SUCCEEDED(IWICBitmapDecoder_GetFrame(dec, 0, &frame)) && frame) {
        UINT w = 0;
        UINT h = 0;
        if (SUCCEEDED(IWICBitmapFrameDecode_GetSize(frame, &w, &h)) && base_img_dims_valid((i32)w, (i32)h)) {
            if (SUCCEEDED(IWICImagingFactory_CreateFormatConverter(fac, &conv)) && conv &&
                SUCCEEDED(IWICFormatConverter_Initialize(conv, (IWICBitmapSource *)frame,
                                                         &kGUID_WICPixelFormat32bppBGRA,
                                                         WICBitmapDitherTypeNone, 0, 0.0,
                                                         WICBitmapPaletteTypeCustom))) {
                u32 *pixels = (u32 *)os_mem_alloc((usize)w * (usize)h * sizeof(u32));
                if (pixels) {
                    if (SUCCEEDED(IWICFormatConverter_CopyPixels(conv, 0, w * WIN_PX_BYTES,
                                                                 w * h * WIN_PX_BYTES, (BYTE *)pixels))) {
                        out->pixels = pixels;
                        out->delays_ms = 0;
                        out->frame_count = 1;
                        out->w = (i32)w;
                        out->h = (i32)h;
                        ok = 1;
                    } else {
                        os_mem_free(pixels);
                    }
                }
            }
        }
    }

    if (conv) IWICFormatConverter_Release(conv);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    if (dec) IWICBitmapDecoder_Release(dec);
    if (stream) IWICStream_Release(stream);
    IWICImagingFactory_Release(fac);
    if (did_com) CoUninitialize();
    return ok;
}

b32 os_decode_image(const u8 *data, isize len, i32 max_w, i32 max_h, OS_DecodedImage *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    if (!data || len < WIN_IMG_MIN_BYTES) return 0;
    b32 ok = 0;
    if (mem_eq(data, "GIF8", WIN_GIF_MAGIC_LEN)) {
        ok = base_decode_gif(data, len, max_w, max_h, out);
    } else {
        ok = decode_wic(data, len, out);
    }
    if (ok) base_downscale_image_if_needed(out, max_w, max_h);
    return ok;
}

void os_decoded_image_free(OS_DecodedImage *img) {
    if (!img) return;
    os_mem_free(img->pixels);
    os_mem_free(img->delays_ms);
    mem_zero(img, sizeof(*img));
}

b32 os_encode_png(const u32 *pixels, i32 w, i32 h, u8 **out_data, isize *out_len) {
    if (out_data) *out_data = 0;
    if (out_len) *out_len = 0;
    if (!pixels || !base_img_dims_valid(w, h) || !out_data || !out_len) return 0;

    IWICImagingFactory *fac = 0;
    b32 did_com = 0;
    if (FAILED(win32_create_wic_factory(&fac, &did_com)) || !fac) {
        if (did_com) CoUninitialize();
        return 0;
    }

    b32 ok = 0;
    IStream *mem_stream = 0;
    IWICBitmapEncoder *enc = 0;
    IWICBitmapFrameEncode *frame = 0;

    if (SUCCEEDED(CreateStreamOnHGlobal(0, TRUE, &mem_stream)) && mem_stream &&
        SUCCEEDED(IWICImagingFactory_CreateEncoder(fac, &kGUID_ContainerFormatPng, 0, &enc)) && enc &&
        SUCCEEDED(IWICBitmapEncoder_Initialize(enc, mem_stream, WICBitmapEncoderNoCache)) &&
        SUCCEEDED(IWICBitmapEncoder_CreateNewFrame(enc, &frame, 0)) && frame &&
        SUCCEEDED(IWICBitmapFrameEncode_Initialize(frame, 0)) &&
        SUCCEEDED(IWICBitmapFrameEncode_SetSize(frame, (UINT)w, (UINT)h))) {
        WICPixelFormatGUID pf = kGUID_WICPixelFormat32bppBGRA;
        if (SUCCEEDED(IWICBitmapFrameEncode_SetPixelFormat(frame, &pf)) &&
            SUCCEEDED(IWICBitmapFrameEncode_WritePixels(frame, (UINT)h, (UINT)w * WIN_PX_BYTES,
                                                        (UINT)w * (UINT)h * WIN_PX_BYTES, (BYTE *)pixels)) &&
            SUCCEEDED(IWICBitmapFrameEncode_Commit(frame)) &&
            SUCCEEDED(IWICBitmapEncoder_Commit(enc))) {
            HGLOBAL hg = 0;
            STATSTG st = {0};
            if (SUCCEEDED(GetHGlobalFromStream(mem_stream, &hg)) && hg &&
                SUCCEEDED(IStream_Stat(mem_stream, &st, STATFLAG_NONAME)) && st.cbSize.QuadPart > 0) {
                isize sz = (isize)st.cbSize.QuadPart;
                void *src = GlobalLock(hg);
                if (src) {
                    u8 *copy = (u8 *)os_mem_alloc((usize)sz);
                    if (copy) {
                        mem_copy(copy, src, (usize)sz);
                        *out_data = copy;
                        *out_len = sz;
                        ok = 1;
                    }
                    GlobalUnlock(hg);
                }
            }
        }
    }

    if (frame) IWICBitmapFrameEncode_Release(frame);
    if (enc) IWICBitmapEncoder_Release(enc);
    if (mem_stream) IStream_Release(mem_stream);
    IWICImagingFactory_Release(fac);
    if (did_com) CoUninitialize();
    return ok;
}

/* ============================================================================
 * Video Playback (Dynamically Loaded Media Foundation + waveOut Audio)
 * ============================================================================ */

typedef struct {
    b32     tried;
    b32     ok;
    HMODULE mfplat;
    HMODULE mfrw;
    HRESULT (WINAPI *mf_startup)(ULONG, DWORD);
    HRESULT (WINAPI *mf_shutdown)(void);
    HRESULT (WINAPI *mf_create_media_type)(IMFMediaType **);
    HRESULT (WINAPI *mf_create_reader_from_url)(LPCWSTR, IMFAttributes *, IMFSourceReader **);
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
            g_mf.mf_create_media_type =
                (HRESULT (WINAPI *)(IMFMediaType **))(void *)GetProcAddress(g_mf.mfplat, "MFCreateMediaType");
            g_mf.mf_create_reader_from_url =
                (HRESULT (WINAPI *)(LPCWSTR, IMFAttributes *, IMFSourceReader **))(void *)
                GetProcAddress(g_mf.mfrw, "MFCreateSourceReaderFromURL");
            if (g_mf.mf_startup && g_mf.mf_create_media_type && g_mf.mf_create_reader_from_url) {
                if (SUCCEEDED(g_mf.mf_startup(MF_VERSION, MFSTARTUP_LITE))) {
                    g_mf.ok = 1;
                }
            }
        }
    }
    b32 ok = g_mf.ok;
    ReleaseSRWLockExclusive(&g_mf_dl_mu);
    return ok;
}

enum {
    WIN_VIDEO_SLOTS = 8,
    AUDIO_RING_BUFS = 8,
};

typedef struct {
    volatile LONG ref_count;
    char    url[WIN_VIDEO_URL_CAP];
    b32     stop_req;
    b32     playing;
    b32     loop;
    b32     muted;
    f32     volume;
    b32     seek_pending;
    f64     seek_target_sec;

    b32     ready;
    b32     failed;
    b32     has_audio;
    b32     new_frame;
    i32     w;
    i32     h;
    f64     pos_sec;
    f64     dur_sec;
    u32    *pixels;
    u32    *front_pixels; // stable buffer returned to caller on UI thread
    i32     front_w;
    i32     front_h;
    SRWLOCK lock;
} WinVidState;

typedef struct {
    b32          used;
    u32          gen;
    WinVidState *st;
} WinVideoSlot;

static WinVideoSlot g_videos[WIN_VIDEO_SLOTS] = {0};
static SRWLOCK      g_vid_mu = SRWLOCK_INIT;

static void win_vid_state_release(WinVidState *st) {
    if (st && InterlockedDecrement(&st->ref_count) == 0) {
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
    HWAVEOUT hwo;
    WAVEHDR  hdrs[AUDIO_RING_BUFS];
    u8      *bufs[AUDIO_RING_BUFS];
    DWORD    caps[AUDIO_RING_BUFS];
    int      next_idx;
} WavePlayer;

static void wave_player_close(WavePlayer *wp) {
    if (!wp->hwo) return;
    waveOutReset(wp->hwo);
    for (int i = 0; i < AUDIO_RING_BUFS; ++i) {
        if (wp->hdrs[i].dwFlags & WHDR_PREPARED) {
            waveOutUnprepareHeader(wp->hwo, &wp->hdrs[i], sizeof(WAVEHDR));
        }
        os_mem_free(wp->bufs[i]);
        wp->bufs[i] = 0;
        wp->caps[i] = 0;
    }
    waveOutClose(wp->hwo);
    wp->hwo = 0;
}

static void wave_player_write_pcm16(WavePlayer *wp, const u8 *pcm, DWORD nbytes, f32 gain) {
    if (!wp->hwo || !pcm || nbytes == 0) return;
    int idx = wp->next_idx;
    WAVEHDR *wh = &wp->hdrs[idx];
    if (wh->dwFlags & WHDR_PREPARED) {
        if (!(wh->dwFlags & WHDR_DONE)) return; // drop rather than stall video thread
        waveOutUnprepareHeader(wp->hwo, wh, sizeof(WAVEHDR));
    }
    if (wp->caps[idx] < nbytes) {
        u8 *nb = (u8 *)os_mem_realloc(wp->bufs[idx], nbytes);
        if (!nb) return;
        wp->bufs[idx] = nb;
        wp->caps[idx] = nbytes;
    }
    i16 *dst = (i16 *)wp->bufs[idx];
    const i16 *src = (const i16 *)pcm;
    DWORD nsamples = nbytes / 2u;
    i32 g256 = i32_clamp(0, (i32)(gain * WIN_GAIN_FIXED_F + 0.5f), WIN_GAIN_FIXED_SCALE);
    for (DWORD i = 0; i < nsamples; ++i) {
        dst[i] = (i16)(((i32)src[i] * g256) >> 8);
    }
    mem_zero(wh, sizeof(*wh));
    wh->lpData = (LPSTR)wp->bufs[idx];
    wh->dwBufferLength = nbytes;
    if (waveOutPrepareHeader(wp->hwo, wh, sizeof(WAVEHDR)) == MMSYSERR_NOERROR) {
        waveOutWrite(wp->hwo, wh, sizeof(WAVEHDR));
        wp->next_idx = (idx + 1) % AUDIO_RING_BUFS;
    }
}

static b32 win32_video_resolve_source(const char *url, wchar_t *out_path, int out_cap, b32 *out_is_temp) {
    *out_is_temp = 0;
    out_path[0] = 0;

    if (cstr_starts_with(url, "file://")) {
        const char *p = url + WIN_FILE_PREFIX_LEN;
        if (p[0] == '/' && ascii_is_alpha((u8)p[1]) && p[2] == ':') p++;
        win32_utf8_to_wide(p, cstr_len(p), out_path, out_cap);
        return out_path[0] != 0;
    }

    if (cstr_starts_with(url, "http://") || cstr_starts_with(url, "https://")) {
        u8 *body = 0;
        isize len = 0;
        i32 status = 0;
        char lm[LM_CAP];
        char err[ERR_CAP];
        if (!os_http_get_sync(url, 0, MB(WIN_VIDEO_MAX_MB), &body, &len, &status, lm, err) ||
            status != HTTP_OK || !body || len <= 0) {
            os_mem_free(body);
            return 0;
        }

        const char *ext = ".mp4";
        const char *q = cstr_find_char(url, '?');
        isize ulen = q ? (isize)(q - url) : cstr_len(url);
        for (isize i = ulen - 1; i >= 0 && i >= ulen - WIN_EXT_SCAN_MAX; --i) {
            if (url[i] == '.') {
                ext = url + i;
                break;
            }
        }
        char clean_ext[WIN_EXT_BUF_CAP] = {0};
        isize ei = 0;
        for (const char *p = ext; *p && *p != '?' && *p != '/' && ei < WIN_EXT_COPY_MAX; ++p) {
            if (ascii_is_alnum((u8)*p) || *p == '.') clean_ext[ei++] = *p;
        }
        if (ei == 0) cstr_copy_cstr(clean_ext, (isize)sizeof(clean_ext), ".mp4");

        wchar_t tdir[WIN32_PATH_CAP];
        DWORD tn = GetTempPathW(WIN32_PATH_CAP, tdir);
        if (tn == 0 || tn >= WIN32_PATH_CAP) {
            os_mem_free(body);
            return 0;
        }
        char fname[WIN_TEMP_NAME_CAP];
        u64 h = hash64_str(str_from_cstr(url));
        cstr_fmt(fname, (isize)sizeof(fname), "osvid_%016llx_%u%s", h, (u32)GetCurrentThreadId(), clean_ext);
        wstr_copy(out_path, out_cap, tdir);
        wstr_append_ascii(out_path, out_cap, fname);

        HANDLE wf = CreateFileW(out_path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        b32 wrote_ok = 0;
        if (wf != INVALID_HANDLE_VALUE) {
            DWORD wr = 0;
            wrote_ok = (WriteFile(wf, body, (DWORD)len, &wr, 0) && wr == (DWORD)len) ? 1 : 0;
            CloseHandle(wf);
        }
        os_mem_free(body);
        if (!wrote_ok) {
            DeleteFileW(out_path);
            out_path[0] = 0;
            return 0;
        }
        *out_is_temp = 1;
        return 1;
    }

    win32_utf8_to_wide(url, cstr_len(url), out_path, out_cap);
    return out_path[0] != 0;
}

static DWORD WINAPI win32_video_thread(LPVOID arg) {
    WinVidState *s = (WinVidState *)arg;
    CoInitializeEx(0, COINIT_MULTITHREADED);

    char url[WIN_VIDEO_URL_CAP];
    AcquireSRWLockExclusive(&s->lock);
    cstr_copy_cstr(url, (isize)sizeof(url), s->url);
    ReleaseSRWLockExclusive(&s->lock);

    wchar_t cpath[WIN32_PATH_CAP] = {0};
    b32 is_temp = 0;
    if (!win32_video_resolve_source(url, cpath, WIN32_PATH_CAP, &is_temp)) {
        AcquireSRWLockExclusive(&s->lock);
        s->failed = 1;
        ReleaseSRWLockExclusive(&s->lock);
        os_wake_event_loop();
        CoUninitialize();
        win_vid_state_release(s);
        return 0;
    }

    if (!mf_load_syms()) {
        if (is_temp) DeleteFileW(cpath);
        AcquireSRWLockExclusive(&s->lock);
        s->failed = 1;
        ReleaseSRWLockExclusive(&s->lock);
        os_wake_event_loop();
        CoUninitialize();
        win_vid_state_release(s);
        return 0;
    }

    IMFSourceReader *reader = 0;
    if (FAILED(g_mf.mf_create_reader_from_url(cpath, 0, &reader)) || !reader) {
        if (is_temp) DeleteFileW(cpath);
        AcquireSRWLockExclusive(&s->lock);
        s->failed = 1;
        ReleaseSRWLockExclusive(&s->lock);
        os_wake_event_loop();
        CoUninitialize();
        win_vid_state_release(s);
        return 0;
    }

    // Detect which stream index carries video (handles audio-first containers)
    DWORD video_stream_idx = 0;
    for (DWORD si = 0; si < WIN_PROBE_STREAM_MAX; ++si) {
        IMFMediaType *nt = 0;
        if (FAILED(IMFSourceReader_GetNativeMediaType(reader, si, 0, &nt)) || !nt) break;
        GUID major = {0};
        if (SUCCEEDED(IMFMediaType_GetGUID(nt, &kMF_MT_MAJOR_TYPE, &major)) &&
            mem_eq(&major, &kMFMediaType_Video, sizeof(GUID))) {
            video_stream_idx = si;
            IMFMediaType_Release(nt);
            break;
        }
        IMFMediaType_Release(nt);
    }

    // Configure video stream to 32-bit RGB32 (BGRA == 0xAARRGGBB)
    IMFMediaType *vtype = 0;
    b32 vid_ok = 0;
    if (SUCCEEDED(g_mf.mf_create_media_type(&vtype)) && vtype) {
        IMFMediaType_SetGUID(vtype, &kMF_MT_MAJOR_TYPE, &kMFMediaType_Video);
        IMFMediaType_SetGUID(vtype, &kMF_MT_SUBTYPE, &kMFVideoFormat_RGB32);
        if (SUCCEEDED(IMFSourceReader_SetCurrentMediaType(reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM,
                                                          0, vtype))) {
            vid_ok = 1;
        }
        IMFMediaType_Release(vtype);
    }
    if (!vid_ok) {
        IMFSourceReader_Release(reader);
        if (is_temp) DeleteFileW(cpath);
        AcquireSRWLockExclusive(&s->lock);
        s->failed = 1;
        ReleaseSRWLockExclusive(&s->lock);
        os_wake_event_loop();
        CoUninitialize();
        win_vid_state_release(s);
        return 0;
    }

    // Query actual video dimensions & duration
    i32 vw = 0;
    i32 vh = 0;
    IMFMediaType *cur_vt = 0;
    if (SUCCEEDED(IMFSourceReader_GetCurrentMediaType(reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM,
                                                      &cur_vt)) && cur_vt) {
        UINT64 fsz = 0;
        if (SUCCEEDED(IMFMediaType_GetUINT64(cur_vt, &kMF_MT_FRAME_SIZE, &fsz))) {
            vw = (i32)(fsz >> 32);
            vh = (i32)(fsz & WIN_LOW_U32_MASK);
        }
        IMFMediaType_Release(cur_vt);
    }
    f64 dur_sec = 0.0;
    PROPVARIANT pv = {0};
    if (SUCCEEDED(IMFSourceReader_GetPresentationAttribute(reader, (DWORD)MF_SOURCE_READER_MEDIASOURCE,
                                                           &kMF_PD_DURATION, &pv))) {
        if (pv.vt == VT_UI8) dur_sec = (f64)pv.uhVal.QuadPart * WIN_HNS_TO_SEC;
        else if (pv.vt == VT_I8) dur_sec = (f64)pv.hVal.QuadPart * WIN_HNS_TO_SEC;
        PropVariantClear(&pv);
    }

    // Optional audio stream (16-bit PCM via waveOut)
    b32 has_audio = 0;
    WavePlayer wp = {0};
    IMFMediaType *atype = 0;
    if (SUCCEEDED(g_mf.mf_create_media_type(&atype)) && atype) {
        IMFMediaType_SetGUID(atype, &kMF_MT_MAJOR_TYPE, &kMFMediaType_Audio);
        IMFMediaType_SetGUID(atype, &kMF_MT_SUBTYPE, &kMFAudioFormat_PCM);
        if (SUCCEEDED(IMFSourceReader_SetCurrentMediaType(reader, (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM,
                                                          0, atype))) {
            IMFMediaType *cur_at = 0;
            if (SUCCEEDED(IMFSourceReader_GetCurrentMediaType(reader, (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM,
                                                              &cur_at)) && cur_at) {
                UINT32 ch = 0;
                UINT32 sr = 0;
                UINT32 bps = 0;
                IMFMediaType_GetUINT32(cur_at, &kMF_MT_AUDIO_NUM_CHANNELS, &ch);
                IMFMediaType_GetUINT32(cur_at, &kMF_MT_AUDIO_SAMPLES_PER_SECOND, &sr);
                IMFMediaType_GetUINT32(cur_at, &kMF_MT_AUDIO_BITS_PER_SAMPLE, &bps);
                IMFMediaType_Release(cur_at);
                if (ch > 0 && sr > 0 && bps == WIN_PCM_BITS) {
                    WAVEFORMATEX wf = {0};
                    wf.wFormatTag = WAVE_FORMAT_PCM;
                    wf.nChannels = (WORD)ch;
                    wf.nSamplesPerSec = sr;
                    wf.wBitsPerSample = WIN_PCM_BITS;
                    wf.nBlockAlign = (WORD)(ch * 2);
                    wf.nAvgBytesPerSec = sr * wf.nBlockAlign;
                    if (waveOutOpen(&wp.hwo, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR) {
                        has_audio = 1;
                    }
                }
            }
        }
        IMFMediaType_Release(atype);
    }

    AcquireSRWLockExclusive(&s->lock);
    s->dur_sec = dur_sec;
    s->has_audio = has_audio;
    ReleaseSRWLockExclusive(&s->lock);

    f64 wall_base = os_now_sec();
    f64 pts_base = 0.0;
    b32 have_pts_base = 0;

    for (;;) {
        AcquireSRWLockExclusive(&s->lock);
        b32 stop = s->stop_req;
        b32 playing = s->playing;
        b32 loop = s->loop;
        f32 gain = s->muted ? 0.0f : s->volume;
        b32 do_seek = s->seek_pending;
        f64 seek_sec = s->seek_target_sec;
        s->seek_pending = 0;
        b32 is_ready = s->ready;
        ReleaseSRWLockExclusive(&s->lock);
        if (stop) break;

        if (do_seek) {
            PROPVARIANT sv = {0};
            sv.vt = VT_I8;
            sv.hVal.QuadPart = (LONGLONG)(seek_sec * WIN_SEC_TO_HNS);
            IMFSourceReader_SetCurrentPosition(reader, &kGUID_NULL, &sv);
            if (wp.hwo) waveOutReset(wp.hwo);
            have_pts_base = 0;
        }

        if (!playing && !do_seek && is_ready) {
            Sleep(WIN_PAUSED_SLEEP_MS);
            have_pts_base = 0;
            continue;
        }

        DWORD stream_idx = 0;
        DWORD flags = 0;
        LONGLONG ts = 0;
        IMFSample *sample = 0;
        HRESULT hr = IMFSourceReader_ReadSample(reader, (DWORD)MF_SOURCE_READER_ANY_STREAM,
                                                0, &stream_idx, &flags, &ts, &sample);
        if (FAILED(hr)) {
            AcquireSRWLockExclusive(&s->lock);
            s->failed = 1;
            ReleaseSRWLockExclusive(&s->lock);
            os_wake_event_loop();
            break;
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
            if (sample) IMFSample_Release(sample);
            if (loop) {
                PROPVARIANT sv = {0};
                sv.vt = VT_I8;
                sv.hVal.QuadPart = 0;
                IMFSourceReader_SetCurrentPosition(reader, &kGUID_NULL, &sv);
                have_pts_base = 0;
                continue;
            }
            AcquireSRWLockExclusive(&s->lock);
            s->playing = 0;
            ReleaseSRWLockExclusive(&s->lock);
            Sleep(WIN_EOS_SLEEP_MS);
            continue;
        }
        if (!sample) continue;

        IMFMediaBuffer *mb = 0;
        if (SUCCEEDED(IMFSample_ConvertToContiguousBuffer(sample, &mb)) && mb) {
            BYTE *ptr = 0;
            DWORD cur_len = 0;
            if (SUCCEEDED(IMFMediaBuffer_Lock(mb, &ptr, 0, &cur_len)) && ptr && cur_len > 0) {
                if (stream_idx == video_stream_idx && vw > 0 && vh > 0 &&
                    cur_len >= (DWORD)(vw * vh * WIN_PX_BYTES)) {
                    f64 pts = (f64)ts * WIN_HNS_TO_SEC;
                    if (!have_pts_base) {
                        pts_base = pts;
                        wall_base = os_now_sec();
                        have_pts_base = 1;
                    } else if (playing) {
                        f64 target_wall = wall_base + (pts - pts_base);
                        f64 diff = target_wall - os_now_sec();
                        if (diff > WIN_SYNC_MIN_SEC && diff < WIN_SYNC_MAX_SEC) Sleep((DWORD)(diff * WIN_SEC_TO_MS));
                    }
                    AcquireSRWLockExclusive(&s->lock);
                    if (s->w != vw || s->h != vh || !s->pixels) {
                        os_mem_free(s->pixels);
                        s->pixels = (u32 *)os_mem_alloc((usize)vw * (usize)vh * sizeof(u32));
                        s->w = vw;
                        s->h = vh;
                    }
                    if (s->pixels) {
                        // Force opaque alpha channel (RGB32 has undefined top byte)
                        const u32 *src = (const u32 *)ptr;
                        usize npx = (usize)vw * (usize)vh;
                        for (usize i = 0; i < npx; ++i) {
                            s->pixels[i] = src[i] | WIN_ALPHA_OPAQUE_MASK;
                        }
                        s->pos_sec = pts;
                        s->ready = 1;
                        s->new_frame = 1;
                    }
                    ReleaseSRWLockExclusive(&s->lock);
                    os_wake_event_loop();
                } else if (has_audio && stream_idx != video_stream_idx && playing) {
                    wave_player_write_pcm16(&wp, ptr, cur_len, gain);
                }
                IMFMediaBuffer_Unlock(mb);
            }
            IMFMediaBuffer_Release(mb);
        }
        IMFSample_Release(sample);
    }

    wave_player_close(&wp);
    IMFSourceReader_Release(reader);
    if (is_temp) DeleteFileW(cpath);
    CoUninitialize();
    win_vid_state_release(s);
    return 0;
}

OS_VideoHandle os_video_open(const char *url, f32 volume, b32 loop) {
    OS_VideoHandle h = {0};
    if (!url || !url[0] || !str_url_is_http(url)) return h;
    AcquireSRWLockExclusive(&g_vid_mu);
    int slot = IDX_NONE;
    for (int i = 0; i < WIN_VIDEO_SLOTS; ++i) {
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
    st->ref_count = 2; // 1 for slot, 1 for thread
    cstr_copy_cstr(st->url, (isize)sizeof(st->url), url);
    st->playing = 1;
    st->loop = loop;
    st->volume = f32_clamp(0.0f, volume, 1.0f);
    st->muted = (volume <= WIN_MUTE_EPS) ? 1 : 0;

    HANDLE th = CreateThread(0, 0, win32_video_thread, st, 0, 0);
    if (!th) {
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
    out.playing = s->playing;
    out.ready = (s->ready && s->front_pixels != 0) ? 1 : 0;
    out.failed = s->failed;
    ReleaseSRWLockExclusive(&s->lock);
    ReleaseSRWLockExclusive(&g_vid_mu);
    return out;
}

void os_video_set_playing(OS_VideoHandle h, b32 playing) {
    AcquireSRWLockExclusive(&g_vid_mu);
    WinVidState *s = win_vid_resolve(h);
    if (s) {
        AcquireSRWLockExclusive(&s->lock);
        s->playing = playing;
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
        st->stop_req = 1;
        ReleaseSRWLockExclusive(&st->lock);
        win_vid_state_release(st);
    }
}

void win32_video_close_all(void) {
    for (int i = 0; i < WIN_VIDEO_SLOTS; ++i) {
        if (g_videos[i].used) {
        OS_VideoHandle h = { ((u32)(i + 1)) | (g_videos[i].gen << WIN_VID_GEN_SHIFT) };
            os_video_close(h);
        }
    }
    if (g_mf.ok && g_mf.mf_shutdown) {
        g_mf.mf_shutdown();
        g_mf.ok = 0;
    }
}
