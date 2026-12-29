/*
 * Windows High-Quality Font & Glyph Atlas Engine:
 * DirectWrite (dwrite.dll, DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC + ClearType 3x1
 * supersampled grayscale) with automatic GDI GGO_GRAY8_BITMAP fallback,
 * Private Bundled Roboto/JetBrainsMono TTFs via AddFontMemResourceEx,
 * System Unicode Fallback & Gamma 0.78 LUT.
 *
 * Pure C11 (-DCOBJMACROS), 100% CRT-free, zero app-domain types.
 */

#include "os_win32_internal.h"
#include "os_font_atlas.h"

#include <dwrite.h>

static const GUID kIID_IDWriteFactory = {
    0xb859ee5a, 0xd838, 0x4b5b, { 0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48 }
};

typedef HRESULT (WINAPI *DWriteCreateFactoryFn)(DWRITE_FACTORY_TYPE, REFIID, IUnknown **);

enum {
    WIN_FONT_CACHE_SIZES  = 24,
    WIN_FALLBACK_MAX      = 6,
    WIN_PRIV_FONT_MAX     = 4,
    WIN_FONT_FILE_MAX_MB  = 16,
    WIN_PRIV_FONT_FILES   = 3,
    WIN_FONT_CAND_MAX     = 3,
    WIN_FONT_PX_MIN       = 8,
    WIN_FONT_PX_MAX       = 72,
    WIN_ASCENT_NUM        = 4,
    WIN_METRIC_DEN        = 5,
    WIN_FALLBACK_LEADING  = 3,
    WIN_BMP_CP_MAX        = 0xFFFFu,
    WIN_GID_MISSING       = 0xFFFFu,
    WIN_GLYPH_DIM_MAX     = 512,
    WIN_STRIDE_ALIGN      = 3,
    WIN_GRAY8_MAX         = 64u,
    WIN_GRAY8_HALF        = 32u,
    WIN_DW_SUBPX_CH       = 3,
};

typedef struct {
    OS_FontStyle      style;
    i32               px;
    b32               used;
    u64               last_use;
    HFONT             primary;
    HFONT             fallbacks[WIN_FALLBACK_MAX];
    IDWriteFontFace  *dw_primary;
    IDWriteFontFace  *dw_fallbacks[WIN_FALLBACK_MAX];
    OS_FontAtlas      atlas;
} WinFontBucket;

static HDC                g_font_dc = 0;
static HMODULE            g_dw_dll = 0;
static IDWriteFactory    *g_dw_factory = 0;
static IDWriteGdiInterop *g_dw_interop = 0;
static WinFontBucket      g_font_buckets[WIN_FONT_CACHE_SIZES] = {0};
static WinFontBucket *g_font_mru = 0;
static u64            g_font_tick = 1;
static b32           g_loaded_roboto = 0;
static b32           g_loaded_jbmono = 0;
static HANDLE        g_priv_font_handles[WIN_PRIV_FONT_MAX] = {0};
static int           g_priv_font_count = 0;

static const wchar_t *const kWinFallbackFamilies[WIN_FALLBACK_MAX] = {
    L"Segoe UI",
    L"Segoe UI Symbol",
    L"Yu Gothic UI",
    L"Microsoft YaHei UI",
    L"Malgun Gothic",
    L"Arial",
};

static b32 try_add_private_font_mem(const wchar_t *path) {
    HANDLE hf = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (hf == INVALID_HANDLE_VALUE) return 0;

    LARGE_INTEGER fsz = {0};
    if (!GetFileSizeEx(hf, &fsz) || fsz.QuadPart <= 0 || fsz.QuadPart > (LONGLONG)MB(WIN_FONT_FILE_MAX_MB)) {
        CloseHandle(hf);
        return 0;
    }

    DWORD len = (DWORD)fsz.QuadPart;
    u8 *buf = (u8 *)os_mem_alloc((usize)len);
    if (!buf) {
        CloseHandle(hf);
        return 0;
    }

    DWORD total = 0;
    while (total < len) {
        DWORD got = 0;
        if (!ReadFile(hf, buf + total, len - total, &got, 0) || got == 0) break;
        total += got;
    }
    CloseHandle(hf);

    b32 ok = 0;
    if (total == len) {
        DWORD installed = 0;
        HANDLE fh = AddFontMemResourceEx(buf, len, 0, &installed);
        if (fh && installed > 0 && g_priv_font_count < WIN_PRIV_FONT_MAX) {
            g_priv_font_handles[g_priv_font_count++] = fh;
            ok = 1;
        } else if (fh) {
            RemoveFontMemResourceEx(fh);
        }
    }
    os_mem_free(buf);
    return ok;
}

static void dw_ensure_init(void) {
    if (g_dw_factory || g_dw_dll) return;
    g_dw_dll = LoadLibraryA("dwrite.dll");
    if (!g_dw_dll) return;
    DWriteCreateFactoryFn create_fn = (DWriteCreateFactoryFn)(void *)GetProcAddress(g_dw_dll, "DWriteCreateFactory");
    if (!create_fn) return;
    IUnknown *unk = 0;
    if (SUCCEEDED(create_fn(DWRITE_FACTORY_TYPE_SHARED, &kIID_IDWriteFactory, &unk)) && unk) {
        g_dw_factory = (IDWriteFactory *)unk;
        if (FAILED(IDWriteFactory_GetGdiInterop(g_dw_factory, &g_dw_interop))) {
            g_dw_interop = 0;
        }
    }
}

static IDWriteFontFace *dw_face_from_hfont(HFONT hf) {
    if (!g_dw_interop || !g_font_dc || !hf) return 0;
    HGDIOBJ old = SelectObject(g_font_dc, hf);
    IDWriteFontFace *face = 0;
    if (FAILED(IDWriteGdiInterop_CreateFontFaceFromHdc(g_dw_interop, g_font_dc, &face))) {
        face = 0;
    }
    SelectObject(g_font_dc, old);
    return face;
}

void os_font_init(const char *exe_dir) {
    if (!g_font_dc) {
        g_font_dc = CreateCompatibleDC(0);
    }
    dw_ensure_init();

    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wexe = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *cand = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    if (exe_dir && exe_dir[0]) {
        win32_utf8_to_wide(exe_dir, cstr_len(exe_dir), wexe, WIN32_PATH_CAP);
    }

    static const wchar_t *const kFiles[WIN_PRIV_FONT_FILES] = {
        L"Roboto-Regular.ttf",
        L"Roboto-Bold.ttf",
        L"JetBrainsMono-Regular.ttf",
    };

    for (int i = 0; i < WIN_PRIV_FONT_FILES; ++i) {
        b32 loaded = 0;
        wstr_copy(cand, WIN32_PATH_CAP, L"assets\\fonts\\");
        wstr_append(cand, WIN32_PATH_CAP, kFiles[i]);
        loaded = try_add_private_font_mem(cand);
        if (!loaded && wexe[0]) {
            wstr_copy(cand, WIN32_PATH_CAP, wexe);
            wstr_append(cand, WIN32_PATH_CAP, L"\\..\\assets\\fonts\\");
            wstr_append(cand, WIN32_PATH_CAP, kFiles[i]);
            loaded = try_add_private_font_mem(cand);
        }
        if (!loaded && wexe[0]) {
            wstr_copy(cand, WIN32_PATH_CAP, wexe);
            wstr_append(cand, WIN32_PATH_CAP, L"\\assets\\fonts\\");
            wstr_append(cand, WIN32_PATH_CAP, kFiles[i]);
            loaded = try_add_private_font_mem(cand);
        }
        if (loaded) {
            if (i == 0 || i == 1) g_loaded_roboto = 1;
            if (i == 2) g_loaded_jbmono = 1;
        }
    }
    scratch_end(scratch);
}

void os_font_shutdown(void) {
    for (int i = 0; i < WIN_FONT_CACHE_SIZES; ++i) {
        WinFontBucket *b = &g_font_buckets[i];
        if (b->dw_primary) IDWriteFontFace_Release(b->dw_primary);
        for (int fi = 0; fi < WIN_FALLBACK_MAX; ++fi) {
            if (b->dw_fallbacks[fi]) IDWriteFontFace_Release(b->dw_fallbacks[fi]);
        }
        if (b->primary) DeleteObject(b->primary);
        for (int fi = 0; fi < WIN_FALLBACK_MAX; ++fi) {
            if (b->fallbacks[fi]) DeleteObject(b->fallbacks[fi]);
        }
        os_font_atlas_free(&b->atlas);
        mem_zero(b, sizeof(*b));
    }
    if (g_dw_interop) {
        IDWriteGdiInterop_Release(g_dw_interop);
        g_dw_interop = 0;
    }
    if (g_dw_factory) {
        IDWriteFactory_Release(g_dw_factory);
        g_dw_factory = 0;
    }
    if (g_dw_dll) {
        FreeLibrary(g_dw_dll);
        g_dw_dll = 0;
    }
    if (g_font_dc) {
        DeleteDC(g_font_dc);
        g_font_dc = 0;
    }
    for (int i = 0; i < g_priv_font_count; ++i) {
        if (g_priv_font_handles[i]) {
            RemoveFontMemResourceEx(g_priv_font_handles[i]);
            g_priv_font_handles[i] = 0;
        }
    }
    g_priv_font_count = 0;
    g_loaded_roboto = 0;
    g_loaded_jbmono = 0;
    g_font_mru = 0;
}

static HFONT create_font_w(const wchar_t *family, i32 px, b32 bold) {
    LOGFONTW lf = {0};
    lf.lfHeight = -px; // exact character height in pixels
    lf.lfWeight = bold ? FW_BOLD : FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfOutPrecision = OUT_TT_PRECIS;
    lf.lfClipPrecision = CLIP_DEFAULT_PRECIS;
    lf.lfQuality = ANTIALIASED_QUALITY;
    lf.lfPitchAndFamily = DEFAULT_PITCH | FF_DONTCARE;
    wstr_copy(lf.lfFaceName, LF_FACESIZE, family);
    return CreateFontIndirectW(&lf);
}

static WinFontBucket *win_font_get_bucket(OS_FontStyle style, i32 px) {
    if (!g_font_dc) {
        g_font_dc = CreateCompatibleDC(0);
    }
    if (style >= OS_FONT_COUNT) style = OS_FONT_REGULAR;
    px = i32_clamp(WIN_FONT_PX_MIN, px, WIN_FONT_PX_MAX);
    if (g_font_mru && g_font_mru->used && g_font_mru->style == style && g_font_mru->px == px) {
        return g_font_mru;
    }
    g_font_tick++;

    WinFontBucket *lru = &g_font_buckets[0];
    for (int i = 0; i < WIN_FONT_CACHE_SIZES; ++i) {
        WinFontBucket *b = &g_font_buckets[i];
        if (b->used && b->style == style && b->px == px) {
            b->last_use = g_font_tick;
            g_font_mru = b;
            return b;
        }
        if (!b->used) {
            lru = b;
            break;
        }
        if (b->last_use < lru->last_use) lru = b;
    }

    WinFontBucket *b = lru;
    if (b->dw_primary) {
        IDWriteFontFace_Release(b->dw_primary);
        b->dw_primary = 0;
    }
    for (int fi = 0; fi < WIN_FALLBACK_MAX; ++fi) {
        if (b->dw_fallbacks[fi]) {
            IDWriteFontFace_Release(b->dw_fallbacks[fi]);
            b->dw_fallbacks[fi] = 0;
        }
    }
    if (b->primary) {
        DeleteObject(b->primary);
        b->primary = 0;
    }
    for (int fi = 0; fi < WIN_FALLBACK_MAX; ++fi) {
        if (b->fallbacks[fi]) {
            DeleteObject(b->fallbacks[fi]);
            b->fallbacks[fi] = 0;
        }
    }
    os_font_atlas_reset(&b->atlas);
    b->style = style;
    b->px = px;
    b->used = 1;
    b->last_use = g_font_tick;

    const wchar_t *primary_name = L"Segoe UI";
    b32 bold = (style == OS_FONT_BOLD);
    if (style == OS_FONT_MONO) {
        primary_name = g_loaded_jbmono ? L"JetBrains Mono" : L"Consolas";
    } else {
        primary_name = g_loaded_roboto ? L"Roboto" : L"Segoe UI";
    }

    b->primary = create_font_w(primary_name, px, bold);
    b->dw_primary = dw_face_from_hfont(b->primary);
    for (int fi = 0; fi < WIN_FALLBACK_MAX; ++fi) {
        b->fallbacks[fi] = create_font_w(kWinFallbackFamilies[fi], px, bold);
        b->dw_fallbacks[fi] = dw_face_from_hfont(b->fallbacks[fi]);
    }

    if (b->dw_primary) {
        DWRITE_FONT_METRICS dfm = {0};
        IDWriteFontFace_GetMetrics(b->dw_primary, &dfm);
        f32 scale = (dfm.designUnitsPerEm > 0) ? ((f32)px / (f32)dfm.designUnitsPerEm) : 0.0f;
        i32 asc  = (i32)((f32)dfm.ascent * scale + 0.5f);
        i32 desc = (i32)((f32)dfm.descent * scale + 0.5f);
        i32 lh   = (i32)((f32)(dfm.ascent + dfm.descent + dfm.lineGap) * scale + 0.5f);
        if (asc <= 0) asc = (px * WIN_ASCENT_NUM) / WIN_METRIC_DEN;
        if (desc <= 0) desc = i32_max(2, px / WIN_METRIC_DEN);
        if (lh < asc + desc) lh = asc + desc + 1;
        b->atlas.page.metrics.ascent = asc;
        b->atlas.page.metrics.descent = desc;
        b->atlas.page.metrics.line_height = lh;
    } else if (g_font_dc && b->primary) {
        HGDIOBJ old = SelectObject(g_font_dc, b->primary);
        TEXTMETRICW tm = {0};
        if (GetTextMetricsW(g_font_dc, &tm)) {
            i32 asc  = (i32)tm.tmAscent;
            i32 desc = (i32)tm.tmDescent;
            i32 lh   = (i32)(tm.tmHeight + tm.tmExternalLeading);
            if (asc <= 0) asc = (px * WIN_ASCENT_NUM) / WIN_METRIC_DEN;
            if (desc <= 0) desc = i32_max(2, px / WIN_METRIC_DEN);
            if (lh < asc + desc) lh = asc + desc + 1;
            b->atlas.page.metrics.ascent = asc;
            b->atlas.page.metrics.descent = desc;
            b->atlas.page.metrics.line_height = lh;
        } else {
            b->atlas.page.metrics.ascent = (px * WIN_ASCENT_NUM) / WIN_METRIC_DEN;
            b->atlas.page.metrics.descent = px / WIN_METRIC_DEN;
            b->atlas.page.metrics.line_height = px + WIN_FALLBACK_LEADING;
        }
        SelectObject(g_font_dc, old);
    } else {
        b->atlas.page.metrics.ascent = (px * WIN_ASCENT_NUM) / WIN_METRIC_DEN;
        b->atlas.page.metrics.descent = px / WIN_METRIC_DEN;
        b->atlas.page.metrics.line_height = px + WIN_FALLBACK_LEADING;
    }
    g_font_mru = b;
    return b;
}

static b32 font_has_codepoint(HFONT hf, u32 cp, WORD *out_gid) {
    if (!hf || !g_font_dc || cp > WIN_BMP_CP_MAX) return 0;
    HGDIOBJ old = SelectObject(g_font_dc, hf);
    WCHAR wc = (WCHAR)cp;
    WORD gid = WIN_GID_MISSING;
    b32 ok = (GetGlyphIndicesW(g_font_dc, &wc, 1, &gid, GGI_MARK_NONEXISTING_GLYPHS) == 1 && gid != WIN_GID_MISSING);
    SelectObject(g_font_dc, old);
    if (ok) {
        *out_gid = gid;
        return 1;
    }
    return 0;
}

OS_FontMetrics os_font_metrics(OS_FontStyle style, i32 px) {
    return win_font_get_bucket(style, px)->atlas.page.metrics;
}

static b32 dw_rasterize_glyph(WinFontBucket *b, u32 cp, OS_GlyphSlot *s) {
    if (!g_dw_factory || !b->dw_primary) return 0;

    IDWriteFontFace *face = b->dw_primary;
    UINT32 ucp = (UINT32)cp;
    UINT16 gid = 0;
    if (FAILED(IDWriteFontFace_GetGlyphIndices(face, &ucp, 1, &gid)) || gid == 0) {
        for (int fi = 0; fi < WIN_FALLBACK_MAX; ++fi) {
            if (!b->dw_fallbacks[fi]) continue;
            UINT16 fgid = 0;
            if (SUCCEEDED(IDWriteFontFace_GetGlyphIndices(b->dw_fallbacks[fi], &ucp, 1, &fgid)) && fgid != 0) {
                face = b->dw_fallbacks[fi];
                gid = fgid;
                break;
            }
        }
        if (gid == 0 && cp != '?') {
            UINT32 qcp = '?';
            IDWriteFontFace_GetGlyphIndices(b->dw_primary, &qcp, 1, &gid);
            face = b->dw_primary;
        }
    }

    DWRITE_FONT_METRICS dfm = {0};
    IDWriteFontFace_GetMetrics(face, &dfm);
    DWRITE_GLYPH_METRICS dgm = {0};
    f32 adv_f = (f32)(b->px / 2);
    if (dfm.designUnitsPerEm > 0 && SUCCEEDED(IDWriteFontFace_GetDesignGlyphMetrics(face, &gid, 1, &dgm, FALSE))) {
        adv_f = (f32)dgm.advanceWidth * (f32)b->px / (f32)dfm.designUnitsPerEm;
    }
    i32 adv = (i32)(adv_f + 0.5f);
    if (adv < 1) adv = 1;
    s->advance = (i16)adv;

    DWRITE_GLYPH_OFFSET off = { 0.0f, 0.0f };
    DWRITE_GLYPH_RUN run = {0};
    run.fontFace = face;
    run.fontEmSize = (FLOAT)b->px;
    run.glyphCount = 1;
    run.glyphIndices = &gid;
    run.glyphAdvances = &adv_f;
    run.glyphOffsets = &off;

    IDWriteGlyphRunAnalysis *gra = 0;
    if (FAILED(IDWriteFactory_CreateGlyphRunAnalysis(
            g_dw_factory, &run, 1.0f, 0,
            DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC, DWRITE_MEASURING_MODE_NATURAL,
            0.0f, 0.0f, &gra)) || !gra) {
        return 1;
    }

    RECT r = {0};
    if (SUCCEEDED(IDWriteGlyphRunAnalysis_GetAlphaTextureBounds(gra, DWRITE_TEXTURE_CLEARTYPE_3x1, &r))) {
        i32 bw = (i32)(r.right - r.left);
        i32 bh = (i32)(r.bottom - r.top);
        if (bw > 0 && bh > 0 && bw <= WIN_GLYPH_DIM_MAX && bh <= WIN_GLYPH_DIM_MAX) {
            u32 px_cnt = (u32)(bw * bh);
            u32 raw_sz = px_cnt * WIN_DW_SUBPX_CH;
            u8 *tmp = (u8 *)os_mem_alloc(raw_sz);
            if (tmp) {
                if (SUCCEEDED(IDWriteGlyphRunAnalysis_CreateAlphaTexture(
                        gra, DWRITE_TEXTURE_CLEARTYPE_3x1, &r, tmp, raw_sz))) {
                    u8 *dst = os_font_atlas_alloc_glyph(&b->atlas, px_cnt);
                    if (dst) {
                        for (u32 i = 0; i < px_cnt; ++i) {
                            u32 sum = (u32)tmp[i * WIN_DW_SUBPX_CH] +
                                      (u32)tmp[i * WIN_DW_SUBPX_CH + 1u] +
                                      (u32)tmp[i * WIN_DW_SUBPX_CH + 2u];
                            u8 a8 = (u8)((sum + 1u) / WIN_DW_SUBPX_CH);
                            dst[i] = os_font_gamma_078(a8);
                        }
                        s->alpha = dst;
                        s->w = (i16)bw;
                        s->h = (i16)bh;
                        s->left = (i16)r.left;
                        s->top = (i16)(-r.top);
                    }
                }
                os_mem_free(tmp);
            }
        }
    }
    IDWriteGlyphRunAnalysis_Release(gra);
    return 1;
}

OS_Glyph os_font_glyph(OS_FontStyle style, i32 px, u32 cp) {
    WinFontBucket *b = win_font_get_bucket(style, px);
    b32 hit = 0;
    OS_GlyphSlot *s = os_font_atlas_lookup(&b->atlas, cp, &hit);
    if (!s) {
        OS_Glyph fallback = { 0, 0, 0, 0, 0, px / 2 };
        return fallback;
    }
    if (hit) {
        OS_Glyph g = { s->alpha, s->w, s->h, s->left, s->top, s->advance };
        return g;
    }

    s->codepoint = cp;
    s->valid = 1;
    s->alpha = 0;
    s->w = 0;
    s->h = 0;
    s->left = 0;
    s->top = 0;
    s->advance = (i16)(px / 2);

    if (dw_rasterize_glyph(b, cp, s)) {
        OS_Glyph g = { s->alpha, s->w, s->h, s->left, s->top, s->advance };
        return g;
    }

    if (g_font_dc && b->primary) {
        HFONT chosen = b->primary;
        WORD gid = 0;
        b32 found = font_has_codepoint(b->primary, cp, &gid);
        if (!found) {
            for (int fi = 0; fi < WIN_FALLBACK_MAX; ++fi) {
                if (font_has_codepoint(b->fallbacks[fi], cp, &gid)) {
                    chosen = b->fallbacks[fi];
                    found = 1;
                    break;
                }
            }
        }
        if (!found) {
            chosen = b->primary;
            font_has_codepoint(b->primary, '?', &gid);
        }

        HGDIOBJ old = SelectObject(g_font_dc, chosen);
        MAT2 mat = {0};
        mat.eM11.value = 1;
        mat.eM22.value = 1;
        GLYPHMETRICS gm = {0};
        DWORD sz = GetGlyphOutlineW(g_font_dc, gid, GGO_GRAY8_BITMAP | GGO_GLYPH_INDEX,
                                    &gm, 0, 0, &mat);
        if (sz != GDI_ERROR) {
            i32 adv = (i32)gm.gmCellIncX;
            if (adv <= 0 && gm.gmBlackBoxX > 0) adv = (i32)gm.gmBlackBoxX + 1;
            s->advance = (i16)adv;
            s->left = (i16)gm.gmptGlyphOrigin.x;
            s->top  = (i16)gm.gmptGlyphOrigin.y;
            i32 bw = (i32)gm.gmBlackBoxX;
            i32 bh = (i32)gm.gmBlackBoxY;
            if (sz > 0 && bw > 0 && bh > 0 && bw <= WIN_GLYPH_DIM_MAX && bh <= WIN_GLYPH_DIM_MAX) {
                u32 need = (u32)(bw * bh);
                u8 *tmp = (u8 *)os_mem_alloc(sz);
                if (tmp) {
                    if (GetGlyphOutlineW(g_font_dc, gid, GGO_GRAY8_BITMAP | GGO_GLYPH_INDEX,
                                         &gm, sz, tmp, &mat) != GDI_ERROR) {
                        i32 stride = (bw + WIN_STRIDE_ALIGN) & ~WIN_STRIDE_ALIGN;
                        if ((u64)bh * (u64)stride <= (u64)sz) {
                            u8 *dst = os_font_atlas_alloc_glyph(&b->atlas, need);
                            if (dst) {
                                for (i32 r = 0; r < bh; ++r) {
                                    const u8 *src = tmp + (usize)r * (usize)stride;
                                    for (i32 c = 0; c < bw; ++c) {
                                        // GGO_GRAY8_BITMAP outputs 0..64 -> scale cleanly to 0..255 + gamma LUT
                                        u32 v = src[c];
                                        u8 a8 = (v >= WIN_GRAY8_MAX)
                                            ? RGBA_MAX
                                            : (u8)((v * RGBA_MAX + WIN_GRAY8_HALF) / WIN_GRAY8_MAX);
                                        dst[r * bw + c] = os_font_gamma_078(a8);
                                    }
                                }
                                s->alpha = dst;
                                s->w = (i16)bw;
                                s->h = (i16)bh;
                            }
                        }
                    }
                    os_mem_free(tmp);
                }
            }
        } else {
            // Whitespace / empty glyph: query advance via GetCharABCWidthsI
            ABC abc = {0};
            if (GetCharABCWidthsI(g_font_dc, gid, 1, 0, &abc)) {
                s->advance = (i16)i32_max(1, abc.abcA + (i32)abc.abcB + abc.abcC);
            }
        }
        SelectObject(g_font_dc, old);
    }
    OS_Glyph g = { s->alpha, s->w, s->h, s->left, s->top, s->advance };
    return g;
}

const OS_FontPage *os_font_page(OS_FontStyle style, i32 px) {
    WinFontBucket *b = win_font_get_bucket(style, px);
    return os_font_atlas_ensure_page(&b->atlas, b->style, b->px);
}

i32 os_text_width(OS_FontStyle style, i32 px, Str text) {
    return os_font_atlas_text_width(style, px, text);
}
