#pragma once

/*
 * Windows Video Pixel Converters (RGB32/NV12/IYUV/YV12/YUY2 -> BGRA),
 * Container Extension Sniffer, and waveOut PCM/Float Audio Ring.
 * Included from platform/os_win32_video.h (Pure C11, 100% CRT-free).
 */

/* ---- Local Media Foundation GUIDs (avoids linking extra static GUID libs) ---- */

static const GUID kGUID_NULL = { 0, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } };
static const GUID kIID_IMF2DBuffer = {
    0x7dc9d5f9, 0x9ed9, 0x44ec, { 0x9b, 0xbf, 0x06, 0x00, 0xbb, 0x58, 0x9f, 0xbb }
};
static const GUID kMF_SOURCE_READER_ENABLE_VIDEO_PROCESSING = {
    0xfb394f3d, 0xccf1, 0x42ee, { 0xbb, 0xb3, 0xf9, 0xb8, 0x45, 0xd5, 0x68, 0x1d }
};
static const GUID kMF_READWRITE_ENABLE_HARDWARE_TRANSFORMS = {
    0xa634a91c, 0x822b, 0x41b9, { 0xa4, 0x94, 0x4d, 0xe4, 0x64, 0x36, 0x12, 0xb0 }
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
static const GUID kMF_MT_DEFAULT_STRIDE = {
    0x644b4e48, 0x1e02, 0x4516, { 0xb0, 0xeb, 0xc0, 0x1c, 0xa9, 0xd4, 0x9a, 0xc6 }
};
static const GUID kMF_MT_MINIMUM_DISPLAY_APERTURE = {
    0xd7388766, 0x18fe, 0x48c6, { 0xa1, 0x77, 0xee, 0x89, 0x48, 0x67, 0xc8, 0xc4 }
};
static const GUID kMF_MT_GEOMETRIC_APERTURE = {
    0x66758743, 0x7e5f, 0x400d, { 0x98, 0x0a, 0xaa, 0x85, 0x96, 0xc8, 0x56, 0x96 }
};
static const GUID kMF_MT_YUV_MATRIX = {
    0x3e23d450, 0x2c75, 0x4d25, { 0xa0, 0x0e, 0xb9, 0x16, 0x70, 0xd1, 0x23, 0x27 }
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
static const GUID kMFVideoFormat_NV12 = {
    0x3231564E, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 }
};
static const GUID kMFVideoFormat_IYUV = {
    0x56555949, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 }
};
static const GUID kMFVideoFormat_YV12 = {
    0x32315659, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 }
};
static const GUID kMFVideoFormat_YUY2 = {
    0x32595559, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 }
};
static const GUID kMFAudioFormat_PCM = {
    0x00000001, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 }
};
static const GUID kMFAudioFormat_Float = {
    0x00000003, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 }
};

enum {
    WIN_VIDEO_URL_CAP        = 512,
    WIN_VID_SLOT_MASK        = 0xFFu,
    WIN_VID_GEN_SHIFT        = 8,
    WIN_GAIN_FIXED_SCALE     = 256,
    WIN_FILE_PREFIX_LEN      = 7,
    WIN_VIDEO_MAX_MB         = 256,
    WIN_EXT_SCAN_MAX         = 6,
    WIN_EXT_BUF_CAP          = 10,
    WIN_EXT_COPY_MAX         = 8,
    WIN_TEMP_NAME_CAP        = 64,
    WIN_PROBE_STREAM_MAX     = 16,
    WIN_STREAM_NONE          = 0xFFFFFFFFu,
    WIN_LOW_U32_MASK         = 0xFFFFFFFFu,
    WIN_PCM_BITS             = 16,
    WIN_FLOAT_BITS           = 32,
    WIN_FLOAT_BYTES          = 4,
    WIN_STEREO_CH            = 2,
    WIN_PCM16_MAX            = 32767,
    WIN_PCM16_MIN            = -32768,
    WIN_PAUSED_SLEEP_MS      = 15,
    WIN_EOS_SLEEP_MS         = 20,
    WIN_ALPHA_OPAQUE_MASK    = 0xFF000000u,
    WIN_VIDEO_SLOTS          = 8,
    WIN_AUDIO_RING_BUFS      = 24,
    WIN_VID_MAX_DIM          = 8192,
    WIN_HD_MIN_H             = 720,
    WIN_YUV_MATRIX_BT709     = 1,
    WIN_YUV_Y_OFF            = 16,
    WIN_YUV_UV_OFF           = 128,
    WIN_YUV_Y_SCALE          = 298,
    WIN_YUV_601_RV           = 409,
    WIN_YUV_601_GU           = 100,
    WIN_YUV_601_GV           = 208,
    WIN_YUV_601_BU           = 516,
    WIN_YUV_709_RV           = 459,
    WIN_YUV_709_GU           = 55,
    WIN_YUV_709_GV           = 136,
    WIN_YUV_709_BU           = 541,
    WIN_YUV_ROUND            = 128,
    WIN_YUV_SHIFT            = 8,
    WIN_BYTE_MAX             = 255,
    WIN_YUY2_V_OFF           = 3,
    WIN_SNIFF_MIN_BYTES      = 12,
    WIN_EBML_B0              = 0x1A,
    WIN_EBML_B1              = 0x45,
    WIN_EBML_B2              = 0xDF,
    WIN_EBML_B3              = 0xA3,
    WIN_FTYP_OFF             = 4,
    WIN_AVI_OFF              = 8,
    WIN_MAGIC_FOURCC_LEN     = 4,
    WIN_ATTR_INIT_CAP        = 2,
    WIN_MF_OPEN_ATTEMPTS     = 3,
    WIN_MF_AUD_MODES         = 3,
    WIN_RSHIFT_R             = 16,
    WIN_RSHIFT_G             = 8,
    WIN_HSHIFT_32            = 32,
};

#define WIN_MF_E_INVALIDSTREAMNUMBER ((HRESULT)0xC00D36B3L)
#define WIN_GAIN_FIXED_F  256.0f
#define WIN_PCM16_SCALE_F 32767.0f
#define WIN_HNS_TO_SEC    1e-7
#define WIN_SEC_TO_HNS    1e7
#define WIN_SYNC_MIN_SEC  0.002
#define WIN_SYNC_MAX_SEC  0.5
#define WIN_SEC_TO_MS     1000.0
#define WIN_MUTE_EPS      0.001f

typedef u8 WinVidFmt;
enum {
    WIN_VFMT_NONE  = 0,
    WIN_VFMT_RGB32 = 1,
    WIN_VFMT_NV12  = 2,
    WIN_VFMT_IYUV  = 3,
    WIN_VFMT_YV12  = 4,
    WIN_VFMT_YUY2  = 5,
};

typedef struct {
    WinVidFmt fmt;
    i32       buf_w;
    i32       buf_h;
    i32       crop_x;
    i32       crop_y;
    i32       disp_w;
    i32       disp_h;
    i32       def_stride;
    b32       bt709;
} WinMfVidFmt;

typedef struct {
    HWAVEOUT hwo;
    WAVEHDR  hdrs[WIN_AUDIO_RING_BUFS];
    u8      *bufs[WIN_AUDIO_RING_BUFS];
    DWORD    caps[WIN_AUDIO_RING_BUFS];
    i32      next_idx;
    u32      src_ch;
    u32      out_ch;
    b32      is_float;
} WavePlayer;

static void wave_player_close(WavePlayer *wp) {
    if (!wp) return;
    if (wp->hwo) {
        waveOutReset(wp->hwo);
        for (i32 i = 0; i < WIN_AUDIO_RING_BUFS; ++i) {
            if (wp->hdrs[i].dwFlags & WHDR_PREPARED) {
                waveOutUnprepareHeader(wp->hwo, &wp->hdrs[i], sizeof(WAVEHDR));
            }
        }
        waveOutClose(wp->hwo);
        wp->hwo = 0;
    }
    for (i32 i = 0; i < WIN_AUDIO_RING_BUFS; ++i) {
        os_mem_free(wp->bufs[i]);
        wp->bufs[i] = 0;
        wp->caps[i] = 0;
    }
    wp->next_idx = 0;
    wp->src_ch = 0;
    wp->out_ch = 0;
    wp->is_float = 0;
}

static void wave_player_write(WavePlayer *wp, const u8 *raw, DWORD nbytes, f32 gain) {
    if (!wp || !wp->hwo || !raw || nbytes == 0 || wp->src_ch == 0 || wp->out_ch == 0) return;
    i32 idx = wp->next_idx;
    WAVEHDR *wh = &wp->hdrs[idx];
    if (wh->dwFlags & WHDR_PREPARED) {
        if (!(wh->dwFlags & WHDR_DONE)) return;
        waveOutUnprepareHeader(wp->hwo, wh, sizeof(WAVEHDR));
    }

    DWORD in_sample_bytes = wp->is_float ? WIN_FLOAT_BYTES : (DWORD)sizeof(i16);
    DWORD frame_in_bytes = in_sample_bytes * wp->src_ch;
    if (frame_in_bytes == 0 || nbytes < frame_in_bytes) return;
    DWORD nframes = nbytes / frame_in_bytes;
    DWORD out_bytes = nframes * wp->out_ch * (DWORD)sizeof(i16);
    if (out_bytes == 0) return;

    if (wp->caps[idx] < out_bytes) {
        u8 *nb = (u8 *)os_mem_realloc(wp->bufs[idx], out_bytes);
        if (!nb) return;
        wp->bufs[idx] = nb;
        wp->caps[idx] = out_bytes;
    }

    i16 *dst = (i16 *)wp->bufs[idx];
    f32 g = f32_clamp(0.0f, gain, 1.0f);
    if (wp->is_float) {
        const f32 *src = (const f32 *)raw;
        for (DWORD f = 0; f < nframes; ++f) {
            const f32 *sf = src + (usize)f * (usize)wp->src_ch;
            for (u32 c = 0; c < wp->out_ch; ++c) {
                f32 v = f32_clamp(-1.0f, sf[c] * g, 1.0f);
                i32 iv = (i32)(v * WIN_PCM16_SCALE_F);
                dst[(usize)f * (usize)wp->out_ch + c] = (i16)i32_clamp(WIN_PCM16_MIN, iv, WIN_PCM16_MAX);
            }
        }
    } else {
        const i16 *src = (const i16 *)raw;
        i32 g256 = i32_clamp(0, (i32)(g * WIN_GAIN_FIXED_F + 0.5f), WIN_GAIN_FIXED_SCALE);
        for (DWORD f = 0; f < nframes; ++f) {
            const i16 *sf = src + (usize)f * (usize)wp->src_ch;
            for (u32 c = 0; c < wp->out_ch; ++c) {
                dst[(usize)f * (usize)wp->out_ch + c] = (i16)(((i32)sf[c] * g256) >> WIN_YUV_SHIFT);
            }
        }
    }

    mem_zero(wh, sizeof(*wh));
    wh->lpData = (LPSTR)wp->bufs[idx];
    wh->dwBufferLength = out_bytes;
    if (waveOutPrepareHeader(wp->hwo, wh, sizeof(WAVEHDR)) == MMSYSERR_NOERROR) {
        if (waveOutWrite(wp->hwo, wh, sizeof(WAVEHDR)) == MMSYSERR_NOERROR) {
            wp->next_idx = (idx + 1) % WIN_AUDIO_RING_BUFS;
        } else {
            waveOutUnprepareHeader(wp->hwo, wh, sizeof(WAVEHDR));
        }
    }
}

static inline u32 win32_yuv_to_bgra(i32 y, i32 u, i32 v, b32 bt709) {
    i32 c = y - WIN_YUV_Y_OFF;
    i32 d = u - WIN_YUV_UV_OFF;
    i32 e = v - WIN_YUV_UV_OFF;
    i32 y298 = WIN_YUV_Y_SCALE * c + WIN_YUV_ROUND;
    i32 r = 0;
    i32 g = 0;
    i32 b = 0;
    if (bt709) {
        r = (y298 + WIN_YUV_709_RV * e) >> WIN_YUV_SHIFT;
        g = (y298 - WIN_YUV_709_GU * d - WIN_YUV_709_GV * e) >> WIN_YUV_SHIFT;
        b = (y298 + WIN_YUV_709_BU * d) >> WIN_YUV_SHIFT;
    } else {
        r = (y298 + WIN_YUV_601_RV * e) >> WIN_YUV_SHIFT;
        g = (y298 - WIN_YUV_601_GU * d - WIN_YUV_601_GV * e) >> WIN_YUV_SHIFT;
        b = (y298 + WIN_YUV_601_BU * d) >> WIN_YUV_SHIFT;
    }
    u32 ru = (u32)i32_clamp(0, r, WIN_BYTE_MAX);
    u32 gu = (u32)i32_clamp(0, g, WIN_BYTE_MAX);
    u32 bu = (u32)i32_clamp(0, b, WIN_BYTE_MAX);
    return WIN_ALPHA_OPAQUE_MASK | (ru << WIN_RSHIFT_R) | (gu << WIN_RSHIFT_G) | bu;
}

static void win32_copy_rgb32_rows(u32 *dst, const u8 *scan0, isize pitch, const WinMfVidFmt *vf) {
    for (i32 y = 0; y < vf->disp_h; ++y) {
        const u32 *src_row = (const u32 *)(scan0 + (isize)(vf->crop_y + y) * pitch) + vf->crop_x;
        u32 *dst_row = dst + (usize)y * (usize)vf->disp_w;
        for (i32 x = 0; x < vf->disp_w; ++x) {
            dst_row[x] = src_row[x] | WIN_ALPHA_OPAQUE_MASK;
        }
    }
}

static b32 win32_decode_yuv_sample(u32 *dst, const u8 *ptr, usize cur_len, const WinMfVidFmt *vf) {
    i32 bw = vf->buf_w;
    i32 bh = vf->buf_h;
    if (vf->fmt == WIN_VFMT_NV12) {
        i32 stride = i32_max(bw, i32_abs(vf->def_stride));
        usize uv_h = (usize)((bh + 1) / 2);
        usize need = (usize)bh * (usize)stride + uv_h * (usize)stride;
        if (cur_len < need) {
            stride = bw;
            need = (usize)bh * (usize)stride + uv_h * (usize)stride;
            if (cur_len < need) return 0;
        }
        const u8 *y_pl = ptr;
        const u8 *uv_pl = ptr + (usize)bh * (usize)stride;
        for (i32 y = 0; y < vf->disp_h; ++y) {
            i32 sy = vf->crop_y + y;
            const u8 *y_row = y_pl + (usize)sy * (usize)stride;
            const u8 *uv_row = uv_pl + (usize)(sy >> 1) * (usize)stride;
            u32 *dst_row = dst + (usize)y * (usize)vf->disp_w;
            for (i32 x = 0; x < vf->disp_w; ++x) {
                i32 sx = vf->crop_x + x;
                i32 uvx = sx & ~1;
                dst_row[x] = win32_yuv_to_bgra(y_row[sx], uv_row[uvx], uv_row[uvx + 1], vf->bt709);
            }
        }
        return 1;
    }
    if (vf->fmt == WIN_VFMT_IYUV || vf->fmt == WIN_VFMT_YV12) {
        i32 y_stride = i32_max(bw, i32_abs(vf->def_stride));
        i32 c_stride = (y_stride + 1) / 2;
        usize c_h = (usize)((bh + 1) / 2);
        usize y_bytes = (usize)bh * (usize)y_stride;
        usize c_bytes = c_h * (usize)c_stride;
        if (cur_len < y_bytes + c_bytes * 2u) {
            y_stride = bw;
            c_stride = (y_stride + 1) / 2;
            y_bytes = (usize)bh * (usize)y_stride;
            c_bytes = c_h * (usize)c_stride;
            if (cur_len < y_bytes + c_bytes * 2u) return 0;
        }
        const u8 *y_pl = ptr;
        const u8 *p1 = ptr + y_bytes;
        const u8 *p2 = p1 + c_bytes;
        const u8 *u_pl = (vf->fmt == WIN_VFMT_IYUV) ? p1 : p2;
        const u8 *v_pl = (vf->fmt == WIN_VFMT_IYUV) ? p2 : p1;
        for (i32 y = 0; y < vf->disp_h; ++y) {
            i32 sy = vf->crop_y + y;
            const u8 *y_row = y_pl + (usize)sy * (usize)y_stride;
            const u8 *u_row = u_pl + (usize)(sy >> 1) * (usize)c_stride;
            const u8 *v_row = v_pl + (usize)(sy >> 1) * (usize)c_stride;
            u32 *dst_row = dst + (usize)y * (usize)vf->disp_w;
            for (i32 x = 0; x < vf->disp_w; ++x) {
                i32 sx = vf->crop_x + x;
                dst_row[x] = win32_yuv_to_bgra(y_row[sx], u_row[sx >> 1], v_row[sx >> 1], vf->bt709);
            }
        }
        return 1;
    }
    if (vf->fmt == WIN_VFMT_YUY2) {
        i32 stride = i32_max(bw * WIN_STEREO_CH, i32_abs(vf->def_stride));
        if (cur_len < (usize)bh * (usize)stride) {
            stride = bw * WIN_STEREO_CH;
            if (cur_len < (usize)bh * (usize)stride) return 0;
        }
        for (i32 y = 0; y < vf->disp_h; ++y) {
            const u8 *src_row = ptr + (usize)(vf->crop_y + y) * (usize)stride;
            u32 *dst_row = dst + (usize)y * (usize)vf->disp_w;
            for (i32 x = 0; x < vf->disp_w; ++x) {
                i32 sx = vf->crop_x + x;
                i32 pair = (sx & ~1) * WIN_STEREO_CH;
                i32 yv = (sx & 1) ? src_row[pair + 2] : src_row[pair];
                dst_row[x] = win32_yuv_to_bgra(yv, src_row[pair + 1], src_row[pair + WIN_YUY2_V_OFF], vf->bt709);
            }
        }
        return 1;
    }
    return 0;
}

static b32 win32_decode_video_buffer(IMFMediaBuffer *mb, const WinMfVidFmt *vf, u32 *dst) {
    if (vf->fmt == WIN_VFMT_RGB32) {
        IMF2DBuffer *b2d = 0;
        if (SUCCEEDED(IMFMediaBuffer_QueryInterface(mb, &kIID_IMF2DBuffer, (void **)&b2d)) && b2d) {
            BYTE *scan0 = 0;
            LONG pitch = 0;
            b32 ok = 0;
            if (SUCCEEDED(IMF2DBuffer_Lock2D(b2d, &scan0, &pitch)) && scan0) {
                if (i32_abs((i32)pitch) >= vf->buf_w * WIN_PX_BYTES) {
                    win32_copy_rgb32_rows(dst, scan0, (isize)pitch, vf);
                    ok = 1;
                }
                IMF2DBuffer_Unlock2D(b2d);
            }
            IMF2DBuffer_Release(b2d);
            if (ok) return 1;
        }
        BYTE *ptr = 0;
        DWORD cur_len = 0;
        b32 ok = 0;
        if (SUCCEEDED(IMFMediaBuffer_Lock(mb, &ptr, 0, &cur_len)) && ptr) {
            i32 abs_stride = i32_max(vf->buf_w * WIN_PX_BYTES, i32_abs(vf->def_stride));
            if ((usize)cur_len >= (usize)vf->buf_h * (usize)abs_stride) {
                const u8 *scan0 = (vf->def_stride < 0)
                                      ? (ptr + (usize)(vf->buf_h - 1) * (usize)abs_stride)
                                      : ptr;
                isize pitch = (vf->def_stride < 0) ? -(isize)abs_stride : (isize)abs_stride;
                win32_copy_rgb32_rows(dst, scan0, pitch, vf);
                ok = 1;
            }
            IMFMediaBuffer_Unlock(mb);
        }
        return ok;
    }

    BYTE *ptr = 0;
    DWORD cur_len = 0;
    b32 ok = 0;
    if (SUCCEEDED(IMFMediaBuffer_Lock(mb, &ptr, 0, &cur_len)) && ptr && cur_len > 0) {
        ok = win32_decode_yuv_sample(dst, ptr, (usize)cur_len, vf);
        IMFMediaBuffer_Unlock(mb);
    }
    return ok;
}
