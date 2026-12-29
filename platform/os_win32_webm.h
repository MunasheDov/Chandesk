#pragma once

/*
 * Windows Self-Contained Static WebM Decoder (VP8 / VP9 + Vorbis / Opus + waveOut).
 * Built directly on vendored third_party/nestegg, libvpx, libopus, and stb_vorbis.
 * Zero external DLLs, zero Windows Store codec extensions, 100% CRT-free.
 * Included from platform/os_win32_video.h.
 */

#include "third_party/nestegg/include/nestegg/nestegg.h"
#include "third_party/libvpx/vpx/vpx_decoder.h"
#include "third_party/libvpx/vpx/vp8dx.h"
#include "third_party/opus/include/opus.h"
#include "third_party/opus/include/opus_multistream.h"
#define STB_VORBIS_HEADER_ONLY
#include "third_party/stb/stb_vorbis.c"

enum {
    WEBM_OGG_HDR_BYTES      = 27,
    WEBM_OGG_SEG_MAX        = 255,
    WEBM_OGG_CRC_OFF        = 22,
    WEBM_OGG_CRC_POLY       = 0x04C11DB7u,
    WEBM_OGG_CRC_TOP_BIT    = 0x80000000u,
    WEBM_OGG_BITS_PER_BYTE  = 8,
    WEBM_OGG_BOS_FLAG       = 0x02,
    WEBM_OGG_GRANULE_OFF    = 6,
    WEBM_OGG_SERIAL_OFF     = 14,
    WEBM_OGG_SEQ_OFF        = 18,
    WEBM_OGG_NSEG_OFF       = 26,
    WEBM_OPUS_SR            = 48000,
    WEBM_OPUS_MAX_FRAME     = 5760,
    WEBM_OPUS_HEAD_MIN_LEN  = 19,
    WEBM_OPUS_HEAD_MAP_OFF  = 18,
    WEBM_OPUS_HEAD_STR_OFF  = 19,
    WEBM_OPUS_HEAD_CPL_OFF  = 20,
    WEBM_OPUS_HEAD_TBL_OFF  = 21,
    WEBM_OPUS_MAX_CH        = 8,
    WEBM_VORB_HDR_COUNT     = 3,
    WEBM_VORB_MAX_OUT_SAMP  = 8192,
    WEBM_VPX_THREADS        = 1,
    WEBM_VPX_8BIT           = 8,
    WEBM_TRACK_NONE         = 0xFFFFFFFFu,
    WEBM_SHIFT_24           = 24,
};

#define WEBM_NS_TO_SEC 1e-9
#define WEBM_SEC_TO_NS 1e9

typedef u8 WebmAudKind;
enum {
    WEBM_AUD_NONE   = 0,
    WEBM_AUD_OPUS   = 1,
    WEBM_AUD_VORBIS = 2,
};

/* ---- Win32 HANDLE I/O callbacks for Nestegg ---- */

typedef struct {
    HANDLE hf;
    i64    size;
} WebmFileIo;

static i64 webm_io_read(void *buf, usize len, void *ud) {
    WebmFileIo *fio = (WebmFileIo *)ud;
    if (!fio || fio->hf == INVALID_HANDLE_VALUE) return -1;
    DWORD got = 0;
    if (!ReadFile(fio->hf, buf, (DWORD)len, &got, 0)) return -1;
    return (i64)got;
}

static i32 webm_io_seek(i64 offset, i32 whence, void *ud) {
    WebmFileIo *fio = (WebmFileIo *)ud;
    if (!fio || fio->hf == INVALID_HANDLE_VALUE) return -1;
    DWORD method = FILE_BEGIN;
    if (whence == NESTEGG_SEEK_CUR) method = FILE_CURRENT;
    else if (whence == NESTEGG_SEEK_END) method = FILE_END;
    LARGE_INTEGER li = {0};
    li.QuadPart = offset;
    return SetFilePointerEx(fio->hf, li, 0, method) ? 0 : -1;
}

static i64 webm_io_tell(void *ud) {
    WebmFileIo *fio = (WebmFileIo *)ud;
    if (!fio || fio->hf == INVALID_HANDLE_VALUE) return -1;
    LARGE_INTEGER zero = {0};
    LARGE_INTEGER cur = {0};
    if (!SetFilePointerEx(fio->hf, zero, &cur, FILE_CURRENT)) return -1;
    return (i64)cur.QuadPart;
}

/* ---- Minimal Ogg Page Framing for Vorbis Pushdata ---- */

static void webm_put_le32(u8 *p, u32 v) {
    p[0] = (u8)(v & WIN_BYTE_MAX);
    p[1] = (u8)((v >> WIN_RSHIFT_G) & WIN_BYTE_MAX);
    p[2] = (u8)((v >> WIN_RSHIFT_R) & WIN_BYTE_MAX);
    p[WIN_YUY2_V_OFF] = (u8)((v >> WEBM_SHIFT_24) & WIN_BYTE_MAX);
}

static void webm_put_le64(u8 *p, u64 v) {
    webm_put_le32(p, (u32)(v & WIN_LOW_U32_MASK));
    webm_put_le32(p + WIN_PX_BYTES, (u32)(v >> WIN_HSHIFT_32));
}

static u32 webm_ogg_crc32(const u8 *data, usize len) {
    u32 crc = 0;
    for (usize i = 0; i < len; ++i) {
        crc ^= ((u32)data[i]) << WEBM_SHIFT_24;
        for (i32 b = 0; b < WEBM_OGG_BITS_PER_BYTE; ++b) {
            crc = (crc & WEBM_OGG_CRC_TOP_BIT) ? ((crc << 1) ^ WEBM_OGG_CRC_POLY) : (crc << 1);
        }
    }
    return crc;
}

static usize webm_ogg_build_page(u8 **buf_io, usize *cap_io, u8 hdr_type, u64 granule,
                                 u32 seq, const u8 *const *pkts, const usize *lens, i32 npkts) {
    usize total_segs = 0;
    usize total_payload = 0;
    for (i32 i = 0; i < npkts; ++i) {
        total_segs += (lens[i] / WEBM_OGG_SEG_MAX) + 1u;
        total_payload += lens[i];
    }
    if (total_segs > WEBM_OGG_SEG_MAX) return 0;
    usize page_len = WEBM_OGG_HDR_BYTES + total_segs + total_payload;
    if (*cap_io < page_len) {
        u8 *nb = (u8 *)os_mem_realloc(*buf_io, page_len);
        if (!nb) return 0;
        *buf_io = nb;
        *cap_io = page_len;
    }
    u8 *p = *buf_io;
    mem_copy(p, "OggS", WIN_MAGIC_FOURCC_LEN);
    p[WIN_MAGIC_FOURCC_LEN] = 0;
    p[WIN_MAGIC_FOURCC_LEN + 1] = hdr_type;
    webm_put_le64(p + WEBM_OGG_GRANULE_OFF, granule);
    webm_put_le32(p + WEBM_OGG_SERIAL_OFF, 1u);
    webm_put_le32(p + WEBM_OGG_SEQ_OFF, seq);
    webm_put_le32(p + WEBM_OGG_CRC_OFF, 0u);
    p[WEBM_OGG_NSEG_OFF] = (u8)total_segs;

    usize si = WEBM_OGG_HDR_BYTES;
    for (i32 i = 0; i < npkts; ++i) {
        usize rem = lens[i];
        while (rem >= WEBM_OGG_SEG_MAX) {
            p[si++] = WEBM_OGG_SEG_MAX;
            rem -= WEBM_OGG_SEG_MAX;
        }
        p[si++] = (u8)rem;
    }
    for (i32 i = 0; i < npkts; ++i) {
        if (lens[i] > 0) {
            mem_copy(p + si, pkts[i], lens[i]);
            si += lens[i];
        }
    }
    webm_put_le32(p + WEBM_OGG_CRC_OFF, webm_ogg_crc32(p, page_len));
    return page_len;
}

/* ---- WebM Decoder Session ---- */

typedef struct {
    WebmFileIo         fio;
    nestegg           *ne;
    u32                vid_track;
    u32                aud_track;
    b32                vid_is_vp9;
    b32                vpx_inited;
    vpx_codec_ctx_t    vpx;
    WebmAudKind        aud_kind;
    OpusDecoder       *opus;
    OpusMSDecoder     *opus_ms;
    stb_vorbis        *vorbis;
    u32                aud_ch;
    u32                aud_sr;
    u32                ogg_seq;
    u8                *ogg_buf;
    usize              ogg_cap;
    i16               *pcm_buf;
    usize              pcm_cap;
    f64                dur_sec;
} WebmPlayer;

static void webm_player_destroy(WebmPlayer *p) {
    if (!p) return;
    if (p->vpx_inited) {
        vpx_codec_destroy(&p->vpx);
        p->vpx_inited = 0;
    }
    if (p->opus) {
        opus_decoder_destroy(p->opus);
        p->opus = 0;
    }
    if (p->opus_ms) {
        opus_multistream_decoder_destroy(p->opus_ms);
        p->opus_ms = 0;
    }
    if (p->vorbis) {
        stb_vorbis_close(p->vorbis);
        p->vorbis = 0;
    }
    if (p->ne) {
        nestegg_destroy(p->ne);
        p->ne = 0;
    }
    if (p->fio.hf != 0 && p->fio.hf != INVALID_HANDLE_VALUE) {
        CloseHandle(p->fio.hf);
        p->fio.hf = INVALID_HANDLE_VALUE;
    }
    os_mem_free(p->ogg_buf);
    os_mem_free(p->pcm_buf);
    p->ogg_buf = 0;
    p->ogg_cap = 0;
    p->pcm_buf = 0;
    p->pcm_cap = 0;
}

static b32 webm_setup_opus(WebmPlayer *p, const nestegg_audio_params *ap) {
    u32 ch = (ap->channels > 0 && ap->channels <= WEBM_OPUS_MAX_CH) ? (u32)ap->channels : WIN_STEREO_CH;
    i32 err = OPUS_OK;
    if (ch <= WIN_STEREO_CH) {
        p->opus = opus_decoder_create(WEBM_OPUS_SR, (i32)ch, &err);
        if (!p->opus || err != OPUS_OK) {
            if (p->opus) opus_decoder_destroy(p->opus);
            p->opus = 0;
            return 0;
        }
    } else {
        u8 *cd = 0;
        usize cd_len = 0;
        if (nestegg_track_codec_data(p->ne, p->aud_track, 0, &cd, &cd_len) != 0 ||
            !cd || cd_len < WEBM_OPUS_HEAD_MIN_LEN + (usize)ch || cd[WEBM_OPUS_HEAD_MAP_OFF] == 0) {
            return 0;
        }
        i32 streams = (i32)cd[WEBM_OPUS_HEAD_STR_OFF];
        i32 coupled = (i32)cd[WEBM_OPUS_HEAD_CPL_OFF];
        p->opus_ms = opus_multistream_decoder_create(WEBM_OPUS_SR, (i32)ch, streams, coupled,
                                                     cd + WEBM_OPUS_HEAD_TBL_OFF, &err);
        if (!p->opus_ms || err != OPUS_OK) {
            if (p->opus_ms) opus_multistream_decoder_destroy(p->opus_ms);
            p->opus_ms = 0;
            return 0;
        }
    }
    p->aud_kind = WEBM_AUD_OPUS;
    p->aud_ch = ch;
    p->aud_sr = WEBM_OPUS_SR;
    p->pcm_cap = (usize)WEBM_OPUS_MAX_FRAME * (usize)ch;
    p->pcm_buf = (i16 *)os_mem_alloc(p->pcm_cap * sizeof(i16));
    return p->pcm_buf != 0;
}

static b32 webm_setup_vorbis(WebmPlayer *p, const nestegg_audio_params *ap) {
    u32 n_cd = 0;
    if (nestegg_track_codec_data_count(p->ne, p->aud_track, &n_cd) != 0 || n_cd < WEBM_VORB_HDR_COUNT) {
        return 0;
    }
    u8 *h0 = 0;
    u8 *h1 = 0;
    u8 *h2 = 0;
    usize l0 = 0;
    usize l1 = 0;
    usize l2 = 0;
    if (nestegg_track_codec_data(p->ne, p->aud_track, 0, &h0, &l0) != 0 ||
        nestegg_track_codec_data(p->ne, p->aud_track, 1, &h1, &l1) != 0 ||
        nestegg_track_codec_data(p->ne, p->aud_track, 2, &h2, &l2) != 0 ||
        !h0 || !h1 || !h2 || l0 == 0 || l1 == 0 || l2 == 0) {
        return 0;
    }

    u8 *pg0 = 0;
    usize pg0_cap = 0;
    const u8 *p0_arr[1] = { h0 };
    const usize l0_arr[1] = { l0 };
    usize len0 = webm_ogg_build_page(&pg0, &pg0_cap, WEBM_OGG_BOS_FLAG, 0, 0, p0_arr, l0_arr, 1);

    u8 *pg1 = 0;
    usize pg1_cap = 0;
    const u8 *p12_arr[2] = { h1, h2 };
    const usize l12_arr[2] = { l1, l2 };
    usize len1 = webm_ogg_build_page(&pg1, &pg1_cap, 0, 0, 1, p12_arr, l12_arr, 2);

    b32 ok = 0;
    if (len0 > 0 && len1 > 0) {
        u8 *comb = (u8 *)os_mem_alloc(len0 + len1);
        if (comb) {
            mem_copy(comb, pg0, len0);
            mem_copy(comb + len0, pg1, len1);
            i32 used = 0;
            i32 err = 0;
            p->vorbis = stb_vorbis_open_pushdata(comb, (i32)(len0 + len1), &used, &err, 0);
            os_mem_free(comb);
            if (p->vorbis) {
                stb_vorbis_info vi = stb_vorbis_get_info(p->vorbis);
                p->aud_kind = WEBM_AUD_VORBIS;
                p->aud_ch = (vi.channels > 0) ? (u32)vi.channels : (u32)ap->channels;
                p->aud_sr = (vi.sample_rate > 0) ? (u32)vi.sample_rate : (u32)ap->rate;
                p->ogg_seq = 2;
                p->pcm_cap = (usize)WEBM_VORB_MAX_OUT_SAMP * (usize)i32_max(1, (i32)p->aud_ch);
                p->pcm_buf = (i16 *)os_mem_alloc(p->pcm_cap * sizeof(i16));
                ok = (p->pcm_buf != 0 && p->aud_ch > 0 && p->aud_sr > 0) ? 1 : 0;
            }
        }
    }
    os_mem_free(pg0);
    os_mem_free(pg1);
    return ok;
}

static b32 webm_player_open(WebmPlayer *p, const wchar_t *cpath, WavePlayer *wp) {
    mem_zero(p, sizeof(*p));
    p->vid_track = WEBM_TRACK_NONE;
    p->aud_track = WEBM_TRACK_NONE;
    p->fio.hf = CreateFileW(cpath, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (p->fio.hf == INVALID_HANDLE_VALUE) return 0;

    LARGE_INTEGER fsz = {0};
    if (!GetFileSizeEx(p->fio.hf, &fsz) || fsz.QuadPart <= 0) {
        webm_player_destroy(p);
        return 0;
    }
    p->fio.size = (i64)fsz.QuadPart;

    nestegg_io io = { webm_io_read, webm_io_seek, webm_io_tell, &p->fio };
    if (nestegg_init(&p->ne, io, 0, p->fio.size) != 0 || !p->ne) {
        webm_player_destroy(p);
        return 0;
    }

    u64 dur_ns = 0;
    if (nestegg_duration(p->ne, &dur_ns) == 0 && dur_ns > 0) {
        p->dur_sec = (f64)dur_ns * WEBM_NS_TO_SEC;
    }

    u32 ntracks = 0;
    if (nestegg_track_count(p->ne, &ntracks) != 0) {
        webm_player_destroy(p);
        return 0;
    }
    for (u32 ti = 0; ti < ntracks; ++ti) {
        i32 ttype = nestegg_track_type(p->ne, ti);
        i32 cid = nestegg_track_codec_id(p->ne, ti);
        if (p->vid_track == WEBM_TRACK_NONE && ttype == NESTEGG_TRACK_VIDEO &&
            (cid == NESTEGG_CODEC_VP8 || cid == NESTEGG_CODEC_VP9)) {
            p->vid_track = ti;
            p->vid_is_vp9 = (cid == NESTEGG_CODEC_VP9) ? 1 : 0;
        } else if (p->aud_track == WEBM_TRACK_NONE && ttype == NESTEGG_TRACK_AUDIO &&
                   (cid == NESTEGG_CODEC_OPUS || cid == NESTEGG_CODEC_VORBIS)) {
            p->aud_track = ti;
        }
    }
    if (p->vid_track == WEBM_TRACK_NONE) {
        webm_player_destroy(p);
        return 0;
    }

    vpx_codec_dec_cfg_t cfg = { WEBM_VPX_THREADS, 0, 0 };
    vpx_codec_iface_t *iface = p->vid_is_vp9 ? vpx_codec_vp9_dx() : vpx_codec_vp8_dx();
    if (vpx_codec_dec_init(&p->vpx, iface, &cfg, 0) != VPX_CODEC_OK) {
        webm_player_destroy(p);
        return 0;
    }
    p->vpx_inited = 1;

    if (p->aud_track != WEBM_TRACK_NONE) {
        nestegg_audio_params ap = {0};
        if (nestegg_track_audio_params(p->ne, p->aud_track, &ap) == 0) {
            i32 cid = nestegg_track_codec_id(p->ne, p->aud_track);
            b32 dec_ok = (cid == NESTEGG_CODEC_OPUS) ? webm_setup_opus(p, &ap)
                       : (cid == NESTEGG_CODEC_VORBIS) ? webm_setup_vorbis(p, &ap) : 0;
            if (dec_ok && p->aud_ch > 0 && p->aud_sr > 0) {
                u32 out_ch = (p->aud_ch > WIN_STEREO_CH) ? WIN_STEREO_CH : p->aud_ch;
                WAVEFORMATEX wf = {0};
                wf.wFormatTag = WAVE_FORMAT_PCM;
                wf.nChannels = (WORD)out_ch;
                wf.nSamplesPerSec = p->aud_sr;
                wf.wBitsPerSample = WIN_PCM_BITS;
                wf.nBlockAlign = (WORD)(out_ch * sizeof(i16));
                wf.nAvgBytesPerSec = p->aud_sr * wf.nBlockAlign;
                if (waveOutOpen(&wp->hwo, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR) {
                    wp->src_ch = p->aud_ch;
                    wp->out_ch = out_ch;
                    wp->is_float = 0;
                } else {
                    wp->hwo = 0;
                    p->aud_kind = WEBM_AUD_NONE;
                }
            } else {
                p->aud_kind = WEBM_AUD_NONE;
            }
        }
    }
    return 1;
}

static void webm_reset_audio_dec(WebmPlayer *p) {
    if (p->opus) opus_decoder_ctl(p->opus, OPUS_RESET_STATE);
    if (p->opus_ms) opus_multistream_decoder_ctl(p->opus_ms, OPUS_RESET_STATE);
    if (p->vorbis) stb_vorbis_flush_pushdata(p->vorbis);
}

static b32 webm_reopen_demux_start(WebmPlayer *p) {
    if (p->ne) {
        nestegg_destroy(p->ne);
        p->ne = 0;
    }
    if (webm_io_seek(0, NESTEGG_SEEK_SET, &p->fio) != 0) return 0;
    nestegg_io io = { webm_io_read, webm_io_seek, webm_io_tell, &p->fio };
    if (nestegg_init(&p->ne, io, 0, p->fio.size) != 0 || !p->ne) return 0;
    webm_reset_audio_dec(p);
    return 1;
}

static void webm_convert_vpx_image(const vpx_image_t *img, u32 *dst) {
    i32 w = (i32)img->d_w;
    i32 h = (i32)img->d_h;
    i32 x_sh = (i32)img->x_chroma_shift;
    i32 y_sh = (i32)img->y_chroma_shift;
    b32 bt709 = (img->cs == VPX_CS_BT_709 || img->cs == VPX_CS_BT_2020 ||
                 (img->cs == VPX_CS_UNKNOWN && h >= WIN_HD_MIN_H)) ? 1 : 0;
    b32 hbd = (img->fmt & VPX_IMG_FMT_HIGHBITDEPTH) ? 1 : 0;
    i32 bit_sh = (img->bit_depth > WEBM_VPX_8BIT) ? (i32)(img->bit_depth - WEBM_VPX_8BIT) : 0;

    const u8 *y_pl = img->planes[VPX_PLANE_Y];
    const u8 *u_pl = img->planes[VPX_PLANE_U];
    const u8 *v_pl = img->planes[VPX_PLANE_V];
    i32 ys = img->stride[VPX_PLANE_Y];
    i32 us = img->stride[VPX_PLANE_U];
    i32 vs = img->stride[VPX_PLANE_V];

    if (!hbd) {
        for (i32 y = 0; y < h; ++y) {
            const u8 *yr = y_pl + (isize)y * (isize)ys;
            const u8 *ur = u_pl + (isize)(y >> y_sh) * (isize)us;
            const u8 *vr = v_pl + (isize)(y >> y_sh) * (isize)vs;
            u32 *dr = dst + (usize)y * (usize)w;
            for (i32 x = 0; x < w; ++x) {
                i32 cx = x >> x_sh;
                dr[x] = win32_yuv_to_bgra(yr[x], ur[cx], vr[cx], bt709);
            }
        }
    } else {
        for (i32 y = 0; y < h; ++y) {
            const u16 *yr = (const u16 *)(y_pl + (isize)y * (isize)ys);
            const u16 *ur = (const u16 *)(u_pl + (isize)(y >> y_sh) * (isize)us);
            const u16 *vr = (const u16 *)(v_pl + (isize)(y >> y_sh) * (isize)vs);
            u32 *dr = dst + (usize)y * (usize)w;
            for (i32 x = 0; x < w; ++x) {
                i32 cx = x >> x_sh;
                dr[x] = win32_yuv_to_bgra(yr[x] >> bit_sh, ur[cx] >> bit_sh, vr[cx] >> bit_sh, bt709);
            }
        }
    }
}

static void webm_decode_audio_chunk(WebmPlayer *p, WavePlayer *wp, const u8 *data, usize len, f32 gain) {
    if (!wp->hwo || !p->pcm_buf || len == 0) return;
    if (p->aud_kind == WEBM_AUD_OPUS) {
        i32 nsamp = 0;
        if (p->opus) {
            nsamp = opus_decode(p->opus, data, (opus_int32)len, p->pcm_buf, WEBM_OPUS_MAX_FRAME, 0);
        } else if (p->opus_ms) {
            nsamp = opus_multistream_decode(p->opus_ms, data, (opus_int32)len, p->pcm_buf, WEBM_OPUS_MAX_FRAME, 0);
        }
        if (nsamp > 0) {
            DWORD nbytes = (DWORD)((usize)nsamp * (usize)p->aud_ch * sizeof(i16));
            wave_player_write(wp, (const u8 *)p->pcm_buf, nbytes, gain);
        }
    } else if (p->aud_kind == WEBM_AUD_VORBIS && p->vorbis) {
        const u8 *parr[1] = { data };
        const usize larr[1] = { len };
        usize pg_len = webm_ogg_build_page(&p->ogg_buf, &p->ogg_cap, 0, 0, p->ogg_seq++, parr, larr, 1);
        if (pg_len == 0) return;
        const u8 *cur = p->ogg_buf;
        i32 rem = (i32)pg_len;
        while (rem > 0) {
            i32 ch = 0;
            f32 **outs = 0;
            i32 nsamp = 0;
            i32 used = stb_vorbis_decode_frame_pushdata(p->vorbis, cur, rem, &ch, &outs, &nsamp);
            if (used <= 0) break;
            cur += used;
            rem -= used;
            if (nsamp > 0 && outs && ch > 0) {
                u32 use_ch = (u32)ch;
                if (use_ch > p->aud_ch) use_ch = p->aud_ch;
                usize need = (usize)nsamp * (usize)p->aud_ch;
                if (need > p->pcm_cap) {
                    i16 *nb = (i16 *)os_mem_realloc(p->pcm_buf, need * sizeof(i16));
                    if (!nb) break;
                    p->pcm_buf = nb;
                    p->pcm_cap = need;
                }
                for (i32 i = 0; i < nsamp; ++i) {
                    for (u32 c = 0; c < p->aud_ch; ++c) {
                        f32 fv = (c < use_ch) ? outs[c][i] : 0.0f;
                        i32 iv = (i32)(f32_clamp(-1.0f, fv, 1.0f) * WIN_PCM16_SCALE_F);
                        p->pcm_buf[(usize)i * (usize)p->aud_ch + c] =
                            (i16)i32_clamp(WIN_PCM16_MIN, iv, WIN_PCM16_MAX);
                    }
                }
                wave_player_write(wp, (const u8 *)p->pcm_buf, (DWORD)(need * sizeof(i16)), gain);
            }
        }
    }
}

/* Returns 1 if the file was handled as WebM (VP8/VP9), 0 to fall back to Media Foundation. */
static b32 win32_webm_play_file(WinVidState *s, const wchar_t *cpath, WavePlayer *wp) {
    WebmPlayer *p = (WebmPlayer *)os_mem_calloc(1, sizeof(WebmPlayer));
    if (!p) return 0;
    if (!webm_player_open(p, cpath, wp)) {
        os_mem_free(p);
        return 0;
    }

    AcquireSRWLockExclusive(&s->lock);
    s->dur_sec = p->dur_sec;
    s->has_audio = (wp->hwo != 0) ? 1 : 0;
    ReleaseSRWLockExclusive(&s->lock);

    f64 wall_base = os_now_sec();
    f64 pts_base = 0.0;
    b32 have_pts_base = 0;
    f64 skip_until_sec = -1.0;

    for (;;) {
        AcquireSRWLockExclusive(&s->lock);
        WinVidPhase phase = s->phase;
        b32 stop = (phase == WINVID_STOPPING);
        b32 playing = (phase == WINVID_PLAYING);
        b32 loop = s->loop;
        f32 gain = s->muted ? 0.0f : s->volume;
        b32 do_seek = s->seek_pending;
        f64 seek_sec = s->seek_target_sec;
        s->seek_pending = 0;
        b32 has_frame = (s->pixels != 0);
        ReleaseSRWLockExclusive(&s->lock);
        if (stop) break;

        if (do_seek) {
            u64 target_ns = (u64)(f64_max(0.0, seek_sec) * WEBM_SEC_TO_NS);
            if (nestegg_track_seek(p->ne, p->vid_track, target_ns) == 0) {
                webm_reset_audio_dec(p);
                skip_until_sec = -1.0;
            } else if (webm_reopen_demux_start(p)) {
                skip_until_sec = (seek_sec > 0.0) ? seek_sec : -1.0;
            } else {
                AcquireSRWLockExclusive(&s->lock);
                s->phase = WINVID_FAILED;
                ReleaseSRWLockExclusive(&s->lock);
                os_wake_event_loop();
                break;
            }
            if (wp->hwo) waveOutReset(wp->hwo);
            have_pts_base = 0;
        }

        if (!playing && !do_seek && has_frame && skip_until_sec < 0.0) {
            Sleep(WIN_PAUSED_SLEEP_MS);
            have_pts_base = 0;
            continue;
        }

        nestegg_packet *pkt = 0;
        i32 rr = nestegg_read_packet(p->ne, &pkt);
        if (rr < 0) {
            if (pkt) nestegg_free_packet(pkt);
            AcquireSRWLockExclusive(&s->lock);
            s->phase = WINVID_FAILED;
            ReleaseSRWLockExclusive(&s->lock);
            os_wake_event_loop();
            break;
        }
        if (rr == 0 || !pkt) {
            if (pkt) nestegg_free_packet(pkt);
            skip_until_sec = -1.0;
            if (loop) {
                if (nestegg_track_seek(p->ne, p->vid_track, 0) == 0) {
                    webm_reset_audio_dec(p);
                } else if (!webm_reopen_demux_start(p)) {
                    break;
                }
                if (wp->hwo) waveOutReset(wp->hwo);
                have_pts_base = 0;
                continue;
            }
            AcquireSRWLockExclusive(&s->lock);
            if (s->phase == WINVID_PLAYING) s->phase = WINVID_PAUSED;
            ReleaseSRWLockExclusive(&s->lock);
            Sleep(WIN_EOS_SLEEP_MS);
            continue;
        }

        u32 track = 0;
        u64 tstamp_ns = 0;
        u32 chunks = 0;
        nestegg_packet_track(pkt, &track);
        nestegg_packet_tstamp(pkt, &tstamp_ns);
        nestegg_packet_count(pkt, &chunks);
        f64 pts = (f64)tstamp_ns * WEBM_NS_TO_SEC;

        if (track == p->vid_track) {
            for (u32 ci = 0; ci < chunks; ++ci) {
                u8 *data = 0;
                usize dlen = 0;
                if (nestegg_packet_data(pkt, ci, &data, &dlen) != 0 || !data || dlen == 0) continue;
                if (vpx_codec_decode(&p->vpx, data, (u32)dlen, 0, 0) != VPX_CODEC_OK) continue;

                vpx_codec_iter_t iter = 0;
                vpx_image_t *img = 0;
                while ((img = vpx_codec_get_frame(&p->vpx, &iter)) != 0) {
                    if (skip_until_sec >= 0.0 && pts < skip_until_sec) continue;
                    skip_until_sec = -1.0;

                    i32 fw = (i32)img->d_w;
                    i32 fh = (i32)img->d_h;
                    if (fw <= 0 || fh <= 0 || fw > WIN_VID_MAX_DIM || fh > WIN_VID_MAX_DIM) continue;

                    if (!have_pts_base) {
                        pts_base = pts;
                        wall_base = os_now_sec();
                        have_pts_base = 1;
                    } else if (playing) {
                        f64 target_wall = wall_base + (pts - pts_base);
                        f64 diff = target_wall - os_now_sec();
                        if (diff > WIN_SYNC_MIN_SEC && diff < WIN_SYNC_MAX_SEC) {
                            Sleep((DWORD)(diff * WIN_SEC_TO_MS));
                        } else if (diff >= WIN_SYNC_MAX_SEC || diff < -WIN_SYNC_MAX_SEC) {
                            pts_base = pts;
                            wall_base = os_now_sec();
                        }
                    }

                    AcquireSRWLockExclusive(&s->lock);
                    if (s->w != fw || s->h != fh || !s->pixels) {
                        os_mem_free(s->pixels);
                        s->pixels = (u32 *)os_mem_alloc((usize)fw * (usize)fh * sizeof(u32));
                        s->w = fw;
                        s->h = fh;
                    }
                    if (s->pixels) {
                        webm_convert_vpx_image(img, s->pixels);
                        s->pos_sec = pts;
                        s->new_frame = 1;
                    }
                    ReleaseSRWLockExclusive(&s->lock);
                    os_wake_event_loop();
                }
            }
        } else if (track == p->aud_track && p->aud_kind != WEBM_AUD_NONE && playing && skip_until_sec < 0.0) {
            for (u32 ci = 0; ci < chunks; ++ci) {
                u8 *data = 0;
                usize dlen = 0;
                if (nestegg_packet_data(pkt, ci, &data, &dlen) == 0 && data && dlen > 0) {
                    webm_decode_audio_chunk(p, wp, data, dlen, gain);
                }
            }
        }
        nestegg_free_packet(pkt);
    }

    wave_player_close(wp);
    webm_player_destroy(p);
    os_mem_free(p);
    return 1;
}
