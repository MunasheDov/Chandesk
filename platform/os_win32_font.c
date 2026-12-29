/*
 * Windows High-Quality Font & Glyph Atlas Engine (GDI TrueType GGO_GRAY8_BITMAP +
 * Private Bundled Roboto/JetBrainsMono TTFs via AddFontMemResourceEx +
 * System Unicode Fallback + Gamma 0.78 LUT).
 *
 * Pure C11, 100% CRT-free, zero app-domain types.
 */

#include "os_win32_internal.h"
#include "os_font_atlas.h"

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
};

typedef struct {
    OS_FontStyle   style;
    i32            px;
    b32            used;
    u64            last_use;
    HFONT          primary;
    HFONT          fallbacks[WIN_FALLBACK_MAX];
    OS_FontAtlas   atlas;
} WinFontBucket;

static HDC            g_font_dc = 0;
static WinFontBucket  g_font_buckets[WIN_FONT_CACHE_SIZES] = {0};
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
        if (fh && installed > 0) {
            if (g_priv_font_count < WIN_PRIV_FONT_MAX) {
                g_priv_font_handles[g_priv_font_count++] = fh;
            }
            ok = 1;
        }
    }
    os_mem_free(buf);
    return ok;
}

void os_font_init(const char *exe_dir) {
    if (!g_font_dc) {
        g_font_dc = CreateCompatibleDC(0);
    }

    wchar_t wexe[WIN32_PATH_CAP];
    wexe[0] = 0;
    if (exe_dir && exe_dir[0]) {
        win32_utf8_to_wide(exe_dir, cstr_len(exe_dir), wexe, WIN32_PATH_CAP);
    }

    static const wchar_t *const kFiles[WIN_PRIV_FONT_FILES] = {
        L"Roboto-Regular.ttf",
        L"Roboto-Bold.ttf",
        L"JetBrainsMono-Regular.ttf",
    };

    for (int i = 0; i < WIN_PRIV_FONT_FILES; ++i) {
        wchar_t cand[WIN_FONT_CAND_MAX][WIN32_PATH_CAP];
        wstr_copy(cand[0], WIN32_PATH_CAP, L"assets\\fonts\\");
        wstr_append(cand[0], WIN32_PATH_CAP, kFiles[i]);
        int nc = 1;
        if (wexe[0]) {
            wstr_copy(cand[nc], WIN32_PATH_CAP, wexe);
            wstr_append(cand[nc], WIN32_PATH_CAP, L"\\..\\assets\\fonts\\");
            wstr_append(cand[nc], WIN32_PATH_CAP, kFiles[i]);
            nc++;
            wstr_copy(cand[nc], WIN32_PATH_CAP, wexe);
            wstr_append(cand[nc], WIN32_PATH_CAP, L"\\assets\\fonts\\");
            wstr_append(cand[nc], WIN32_PATH_CAP, kFiles[i]);
            nc++;
        }
        for (int c = 0; c < nc; ++c) {
            if (try_add_private_font_mem(cand[c])) {
                if (i == 0 || i == 1) g_loaded_roboto = 1;
                if (i == 2) g_loaded_jbmono = 1;
                break;
            }
        }
    }
}

void os_font_shutdown(void) {
    for (int i = 0; i < WIN_FONT_CACHE_SIZES; ++i) {
        WinFontBucket *b = &g_font_buckets[i];
        if (b->primary) DeleteObject(b->primary);
        for (int fi = 0; fi < WIN_FALLBACK_MAX; ++fi) {
            if (b->fallbacks[fi]) DeleteObject(b->fallbacks[fi]);
        }
        os_font_atlas_free(&b->atlas);
        mem_zero(b, sizeof(*b));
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
    for (int fi = 0; fi < WIN_FALLBACK_MAX; ++fi) {
        b->fallbacks[fi] = create_font_w(kWinFallbackFamilies[fi], px, bold);
    }

    if (g_font_dc && b->primary) {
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
    SelectObject(g_font_dc, hf);
    WCHAR wc = (WCHAR)cp;
    WORD gid = WIN_GID_MISSING;
    if (GetGlyphIndicesW(g_font_dc, &wc, 1, &gid, GGI_MARK_NONEXISTING_GLYPHS) == 1 && gid != WIN_GID_MISSING) {
        *out_gid = gid;
        return 1;
    }
    return 0;
}

OS_FontMetrics os_font_metrics(OS_FontStyle style, i32 px) {
    return win_font_get_bucket(style, px)->atlas.page.metrics;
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
