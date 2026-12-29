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

/* ---- Local WIC GUID constants (avoids linking extra static GUID archives) ---- */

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

enum {
    WIN_IMG_MIN_BYTES = 8,
    WIN_GIF_MAGIC_LEN = 4,
    WIN_PX_BYTES      = 4,
};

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

#include "platform/os_win32_video.h"
