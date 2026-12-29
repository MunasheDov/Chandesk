#pragma once

/*
 * Reusable High-Performance Pure-CPU XRGB (0xAARRGGBB) 2D Software Canvas & Glyph Blitter (Pure C11).
 * Zero OS/X11/Win32/OpenGL headers — SSE2 vectorized pixel kernels + zero-div SWAR blending
 * + O(1) ASCII font page lookup; runs identically in headless tests and platform framebuffers.
 */

#include "base_img_cache.h"
#include "base_os.h"

#if defined(__SSE2__)
#include <emmintrin.h>
#endif

#if (defined(__GNUC__) || defined(__clang__)) && !defined(__OPTIMIZE_SIZE__)
#define BASE_DRAW_HOT __attribute__((hot))
#elif defined(__GNUC__) && !defined(__clang__)
#define BASE_DRAW_HOT __attribute__((hot, optimize("O3")))
#else
#define BASE_DRAW_HOT
#endif

enum {
    ARGB_ALPHA_MASK    = 0xFF000000u,
    ARGB_RB_MASK       = 0x00FF00FFu,
    SWAR_RB_ROUND      = 0x00800080u,
    SWAR_ROUND         = 128u,
    RGBA_OPAQUE_MIN    = 254u,
    CLIP_STACK_MAX     = 32,
    RECT_DIM_MAX       = 0x7FFFFFFF,
    SSE2_LANE_U32      = 4,
    SSE2_OFF_2         = 8,
    SSE2_OFF_3         = 12,
    SSE2_BURST_U32     = 16,
    SSE2_ALPHA_EQ_MASK = 0x8888,
    FX16_HALF          = 32768,
    FX16_MAX_DIM       = 65535,
    BILIN_WEIGHT_UNIT  = 256,
    BILIN_SHIFT_BITS   = 8,
    DRAW_TEXT_CLIP_PAD = 4,
    TAB_SPACE_COUNT    = 4,
    ASCII_END          = 128u,
    GLYPH_U32_BATCH    = 4,
    GLYPH_BATCH_OFF3   = 3,
    GLYPH_A4_OPAQUE    = 0xFFFFFFFFu,
    DECO_UNDER_OFF     = 2,
    DECO_DBL_OFF2      = 3,
    DECO_STRIKE_DEN    = 3,
};

typedef struct {
    u8 r, g, b, a;
} Color;

static inline Color rgba(u8 r, u8 g, u8 b, u8 a) {
    Color c = { r, g, b, a };
    return c;
}

static inline Color rgb_hex(u32 hex) {
    Color c = { (u8)((hex >> 16) & BYTE_MASK), (u8)((hex >> 8) & BYTE_MASK), (u8)(hex & BYTE_MASK), RGBA_MAX };
    return c;
}

static inline u32 color_pack_xrgb(Color c) {
    return ARGB_ALPHA_MASK | ((u32)c.r << 16) | ((u32)c.g << 8) | (u32)c.b;
}

typedef struct {
    i32 x, y, w, h;
} Rect;

static inline Rect rect_make(i32 x, i32 y, i32 w, i32 h) {
    Rect r = { x, y, w, h };
    return r;
}

static inline b32 rect_contains(Rect r, i32 px, i32 py) {
    return px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h;
}

static inline Rect rect_intersect(Rect a, Rect b) {
    i64 x0 = (a.x > b.x) ? (i64)a.x : (i64)b.x;
    i64 y0 = (a.y > b.y) ? (i64)a.y : (i64)b.y;
    i64 ax1 = (i64)a.x + (i64)i32_max(0, a.w);
    i64 bx1 = (i64)b.x + (i64)i32_max(0, b.w);
    i64 ay1 = (i64)a.y + (i64)i32_max(0, a.h);
    i64 by1 = (i64)b.y + (i64)i32_max(0, b.h);
    i64 x1 = (ax1 < bx1) ? ax1 : bx1;
    i64 y1 = (ay1 < by1) ? ay1 : by1;
    i32 w = (x1 > x0) ? (i32)i64_min(x1 - x0, (i64)RECT_DIM_MAX) : 0;
    i32 h = (y1 > y0) ? (i32)i64_min(y1 - y0, (i64)RECT_DIM_MAX) : 0;
    return rect_make((i32)x0, (i32)y0, w, h);
}

static inline Rect rect_clamp_in(Rect r, Rect bounds, i32 margin) {
    i32 min_x = bounds.x + margin;
    i32 min_y = bounds.y + margin;
    i32 max_x = bounds.x + bounds.w - r.w - margin;
    i32 max_y = bounds.y + bounds.h - r.h - margin;
    if (max_x < min_x) max_x = min_x;
    if (max_y < min_y) max_y = min_y;
    r.x = i32_clamp(min_x, r.x, max_x);
    r.y = i32_clamp(min_y, r.y, max_y);
    return r;
}

typedef struct {
    u32  *pixels;
    i32   w;
    i32   h;
    Rect  clip_stack[CLIP_STACK_MAX];
    i32            clip_depth;
    Rect           clip;
    ImgScaleCache *img_cache;
} SwCanvas;

static inline void canvas_init(SwCanvas *c, u32 *pixels, i32 w, i32 h) {
    c->pixels = pixels;
    c->w = i32_max(0, w);
    c->h = i32_max(0, h);
    c->clip_depth = 0;
    c->clip = rect_make(0, 0, c->w, c->h);
    c->img_cache = 0;
}

static inline void canvas_push_clip(SwCanvas *c, Rect r) {
    if (c->clip_depth < countof(c->clip_stack)) {
        c->clip_stack[c->clip_depth++] = c->clip;
    }
    c->clip = rect_intersect(c->clip, r);
}

static inline void canvas_pop_clip(SwCanvas *c) {
    if (c->clip_depth > 0) {
        c->clip = c->clip_stack[--c->clip_depth];
    } else {
        c->clip = rect_make(0, 0, c->w, c->h);
    }
}

/* Exact zero-division /255 SWAR alpha blend: bit-identical to (x + 127) / 255 for all 0..65025. */
static inline u32 blend_xrgb_rb(u32 dst, u32 s_rb, u32 sg, u32 sa) {
    u32 inv = RGBA_MAX - sa;
    u32 d_rb = dst & ARGB_RB_MASK;
    u32 d_g  = (dst >> 8) & BYTE_MASK;
    u32 rb = s_rb * sa + d_rb * inv + SWAR_RB_ROUND;
    rb = ((rb + ((rb >> 8) & ARGB_RB_MASK)) >> 8) & ARGB_RB_MASK;
    u32 g = sg * sa + d_g * inv + SWAR_ROUND;
    g = ((g + (g >> 8)) >> 8) & BYTE_MASK;
    return ARGB_ALPHA_MASK | rb | (g << 8);
}

static inline u32 blend_xrgb(u32 dst, u32 sr, u32 sg, u32 sb, u32 sa) {
    if (sa == 0) return dst;
    if (sa >= RGBA_MAX) return ARGB_ALPHA_MASK | (sr << 16) | (sg << 8) | sb;
    return blend_xrgb_rb(dst, (sr << 16) | sb, sg, sa);
}

static inline BASE_DRAW_HOT void fill_u32_span(u32 *dst, usize count, u32 val) {
    usize i = 0;
#if defined(__SSE2__)
    __m128i v = _mm_set1_epi32((i32)val);
    for (; i + SSE2_BURST_U32 <= count; i += SSE2_BURST_U32) {
        _mm_storeu_si128((__m128i *)(dst + i),              v);
        _mm_storeu_si128((__m128i *)(dst + i + SSE2_LANE_U32), v);
        _mm_storeu_si128((__m128i *)(dst + i + SSE2_OFF_2), v);
        _mm_storeu_si128((__m128i *)(dst + i + SSE2_OFF_3), v);
    }
    for (; i + SSE2_LANE_U32 <= count; i += SSE2_LANE_U32) {
        _mm_storeu_si128((__m128i *)(dst + i), v);
    }
#endif
    for (; i < count; ++i) dst[i] = val;
}

static inline BASE_DRAW_HOT void canvas_clear(SwCanvas *c, Color col) {
    if (!c->pixels || c->w <= 0 || c->h <= 0) return;
    fill_u32_span(c->pixels, (usize)c->w * (usize)c->h, color_pack_xrgb(col));
}

static inline BASE_DRAW_HOT void draw_rect_fill(SwCanvas *c, Rect r, Color col) {
    if (!c->pixels || col.a == 0 || r.w <= 0 || r.h <= 0) return;
    Rect cr = rect_intersect(r, c->clip);
    if (cr.w <= 0 || cr.h <= 0) return;
    i32 x0 = cr.x;
    i32 w  = cr.w;
    i32 y0 = cr.y;
    i32 y1 = cr.y + cr.h;
    if (col.a == RGBA_MAX) {
        u32 px = color_pack_xrgb(col);
        for (i32 y = y0; y < y1; ++y) {
            fill_u32_span(c->pixels + (usize)y * (usize)c->w + (usize)x0, (usize)w, px);
        }
    } else {
        u32 sa = col.a;
        u32 inv = RGBA_MAX - sa;
        u32 s_rb = (((u32)col.r << 16) | (u32)col.b) * sa + SWAR_RB_ROUND;
        u32 s_g  = (u32)col.g * sa + SWAR_ROUND;
        for (i32 y = y0; y < y1; ++y) {
            u32 *row = c->pixels + (usize)y * (usize)c->w + (usize)x0;
            for (i32 x = 0; x < w; ++x) {
                u32 dst = row[x];
                u32 rb = s_rb + (dst & ARGB_RB_MASK) * inv;
                rb = ((rb + ((rb >> 8) & ARGB_RB_MASK)) >> 8) & ARGB_RB_MASK;
                u32 g = s_g + ((dst >> 8) & BYTE_MASK) * inv;
                g = ((g + (g >> 8)) >> 8) & BYTE_MASK;
                row[x] = ARGB_ALPHA_MASK | rb | (g << 8);
            }
        }
    }
}

static inline void draw_rect_outline(SwCanvas *c, Rect r, Color col, i32 thickness) {
    if (r.w <= 0 || r.h <= 0 || thickness <= 0 || col.a == 0) return;
    draw_rect_fill(c, rect_make(r.x, r.y, r.w, thickness), col);
    draw_rect_fill(c, rect_make(r.x, r.y + r.h - thickness, r.w, thickness), col);
    draw_rect_fill(c, rect_make(r.x, r.y + thickness, thickness, r.h - thickness * 2), col);
    draw_rect_fill(c, rect_make(r.x + r.w - thickness, r.y + thickness, thickness, r.h - thickness * 2), col);
}

static inline BASE_DRAW_HOT void draw_image_scaled(SwCanvas *c, const u32 *src, i32 sw, i32 sh, Rect dst) {
    if (!c->pixels || !src || sw <= 0 || sh <= 0 || dst.w <= 0 || dst.h <= 0) return;
    Rect cr = rect_intersect(dst, c->clip);
    if (cr.w <= 0 || cr.h <= 0) return;

    i32 cw = cr.w;
    i32 ox = cr.x - dst.x;

    if (c->img_cache && img_scale_cache_eligible(sw, sh, dst.w, dst.h)) {
        u64 sig = 0;
        const u32 *cached = img_scale_cache_lookup(c->img_cache, src, sw, sh, dst.w, dst.h, &sig);
        if (!cached) {
            u32 *buf = img_scale_cache_begin_insert(c->img_cache, src, sw, sh, dst.w, dst.h, sig);
            if (buf) {
                SwCanvas tmp;
                canvas_init(&tmp, buf, dst.w, dst.h);
                draw_image_scaled(&tmp, src, sw, sh, rect_make(0, 0, dst.w, dst.h));
                cached = buf;
            }
        }
        if (cached) {
            src = cached;
            sw = dst.w;
            sh = dst.h;
        }
    }

    /* Fast 1:1 path with 4-pixel-wide SSE2 opaque burst copy */
    if (sw == dst.w && sh == dst.h) {
#if defined(__SSE2__)
        __m128i alpha_ff = _mm_set1_epi32((i32)ARGB_ALPHA_MASK);
#endif
        for (i32 y = cr.y; y < cr.y + cr.h; ++y) {
            const u32 *srow = src + (usize)(y - dst.y) * (usize)sw + (usize)ox;
            u32 *drow = c->pixels + (usize)y * (usize)c->w + (usize)cr.x;
            i32 x = 0;
#if defined(__SSE2__)
            for (; x + SSE2_LANE_U32 <= cw; x += SSE2_LANE_U32) {
                __m128i v = _mm_loadu_si128((const __m128i *)(srow + x));
                __m128i aeq = _mm_cmpeq_epi8(v, alpha_ff);
                if ((_mm_movemask_epi8(aeq) & SSE2_ALPHA_EQ_MASK) == SSE2_ALPHA_EQ_MASK) {
                    _mm_storeu_si128((__m128i *)(drow + x), v);
                } else {
                    for (i32 k = 0; k < SSE2_LANE_U32; ++k) {
                        u32 sp = srow[x + k];
                        u32 sa = sp >> 24;
                        if (sa == RGBA_MAX) drow[x + k] = sp;
                        else if (sa > 0u) drow[x + k] = blend_xrgb_rb(drow[x + k], sp & ARGB_RB_MASK, (sp >> 8) & BYTE_MASK, sa);
                    }
                }
            }
#endif
            for (; x < cw; ++x) {
                u32 sp = srow[x];
                u32 sa = sp >> 24;
                if (sa == RGBA_MAX) drow[x] = sp;
                else if (sa > 0u) drow[x] = blend_xrgb_rb(drow[x], sp & ARGB_RB_MASK, (sp >> 8) & BYTE_MASK, sa);
            }
        }
        return;
    }

    /* Fixed-point 16.16 precomputed X coordinate LUT + SSE2 4-channel parallel bilinear */
    i32 max_sx = sw - 1;
    i32 max_sy = sh - 1;
    u64 step_x = ((u64)sw << 16) / (u64)dst.w;
    u64 step_y = ((u64)sh << 16) / (u64)dst.h;

    ArenaTemp scratch = scratch_begin(0, 0);
    b32 use_lut = (sw <= FX16_MAX_DIM);
    u16 *x_s0 = use_lut ? arena_push_raw(scratch.arena, u16, cw) : 0;
    u16 *x_s1 = use_lut ? arena_push_raw(scratch.arena, u16, cw) : 0;
    u16 *x_w1 = use_lut ? arena_push_raw(scratch.arena, u16, cw) : 0;
    if (use_lut) {
        i64 fx0 = ((i64)ox * (i64)step_x) + ((i64)step_x >> 1) - FX16_HALF;
        for (i32 x = 0; x < cw; ++x) {
            i64 fx = fx0 + (i64)x * (i64)step_x;
            if (fx < 0) fx = 0;
            i32 s0 = (i32)(fx >> 16);
            if (s0 > max_sx) s0 = max_sx;
            i32 s1 = (s0 < max_sx) ? (s0 + 1) : max_sx;
            x_s0[x] = (u16)s0;
            x_s1[x] = (u16)s1;
            x_w1[x] = (u16)((fx >> 8) & BYTE_MASK);
        }
    }

#if defined(__SSE2__)
    __m128i zero128 = _mm_setzero_si128();
    __m128i c256    = _mm_set1_epi16(BILIN_WEIGHT_UNIT);
#endif

    for (i32 y = cr.y; y < cr.y + cr.h; ++y) {
        i64 fy = ((i64)(y - dst.y) * (i64)step_y) + ((i64)step_y >> 1) - FX16_HALF;
        if (fy < 0) fy = 0;
        i32 sy0 = (i32)(fy >> 16);
        if (sy0 > max_sy) sy0 = max_sy;
        i32 sy1 = (sy0 < max_sy) ? (sy0 + 1) : max_sy;
        u32 wy1 = (u32)((fy >> 8) & BYTE_MASK);
#if !defined(__SSE2__)
        u32 wy0 = (u32)BILIN_WEIGHT_UNIT - wy1;
#endif

        const u32 *srow0 = src + (usize)sy0 * (usize)sw;
        const u32 *srow1 = src + (usize)sy1 * (usize)sw;
        u32 *drow = c->pixels + (usize)y * (usize)c->w + (usize)cr.x;

#if defined(__SSE2__)
        __m128i vwy1 = _mm_set1_epi16((i16)wy1);
        __m128i vwy0 = _mm_sub_epi16(c256, vwy1);
        __m128i alpha_ff_q = _mm_set1_epi32((i32)ARGB_ALPHA_MASK);
#endif
        i64 fx_run = ((i64)ox * (i64)step_x) + ((i64)step_x >> 1) - FX16_HALF;
        i32 x = 0;

#if defined(__SSE2__)
        if (use_lut) {
            for (; x + 2 <= cw; x += 2) {
                i32 sx0a = x_s0[x];
                i32 sx1a = x_s1[x];
                i32 sx0b = x_s0[x + 1];
                i32 sx1b = x_s1[x + 1];
                u32 p00a = srow0[sx0a];
                u32 p10a = srow0[sx1a];
                u32 p01a = srow1[sx0a];
                u32 p11a = srow1[sx1a];
                u32 p00b = srow0[sx0b];
                u32 p10b = srow0[sx1b];
                u32 p01b = srow1[sx0b];
                u32 p11b = srow1[sx1b];

                __m128i v00 = _mm_unpacklo_epi8(_mm_set_epi32(0, 0, (i32)p00b, (i32)p00a), zero128);
                __m128i v10 = _mm_unpacklo_epi8(_mm_set_epi32(0, 0, (i32)p10b, (i32)p10a), zero128);
                __m128i v01 = _mm_unpacklo_epi8(_mm_set_epi32(0, 0, (i32)p01b, (i32)p01a), zero128);
                __m128i v11 = _mm_unpacklo_epi8(_mm_set_epi32(0, 0, (i32)p11b, (i32)p11a), zero128);
                i16 wa = (i16)x_w1[x];
                i16 wb = (i16)x_w1[x + 1];
                __m128i vwx1 = _mm_set_epi16(wb, wb, wb, wb, wa, wa, wa, wa);
                __m128i vwx0 = _mm_sub_epi16(c256, vwx1);

                __m128i top = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(v00, vwx0), _mm_mullo_epi16(v10, vwx1)), BILIN_SHIFT_BITS);
                __m128i bot = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(v01, vwx0), _mm_mullo_epi16(v11, vwx1)), BILIN_SHIFT_BITS);
                __m128i res = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(top, vwy0), _mm_mullo_epi16(bot, vwy1)), BILIN_SHIFT_BITS);
                __m128i pk = _mm_packus_epi16(res, zero128);

                if (((p00a & p10a & p01a & p11a & p00b & p10b & p01b & p11b) >= ARGB_ALPHA_MASK)) {
                    _mm_storel_epi64((__m128i *)(drow + x), _mm_or_si128(pk, alpha_ff_q));
                } else {
                    u32 o0 = (u32)_mm_cvtsi128_si32(pk);
                    u32 o1 = (u32)_mm_cvtsi128_si32(_mm_srli_si128(pk, SSE2_LANE_U32));
                    u32 sa0 = o0 >> 24;
                    if (sa0 >= RGBA_OPAQUE_MIN) drow[x] = o0 | ARGB_ALPHA_MASK;
                    else if (sa0 > 0u) drow[x] = blend_xrgb_rb(drow[x], o0 & ARGB_RB_MASK, (o0 >> 8) & BYTE_MASK, sa0);
                    u32 sa1 = o1 >> 24;
                    if (sa1 >= RGBA_OPAQUE_MIN) drow[x + 1] = o1 | ARGB_ALPHA_MASK;
                    else if (sa1 > 0u) drow[x + 1] = blend_xrgb_rb(drow[x + 1], o1 & ARGB_RB_MASK, (o1 >> 8) & BYTE_MASK, sa1);
                }
            }
        }
#endif

        for (; x < cw; ++x) {
            i32 sx0 = 0;
            i32 sx1 = 0;
            u32 wx1 = 0;
            if (use_lut) {
                sx0 = x_s0[x];
                sx1 = x_s1[x];
                wx1 = x_w1[x];
            } else {
                i64 fx = fx_run > 0 ? fx_run : 0;
                fx_run += (i64)step_x;
                sx0 = (i32)(fx >> 16);
                if (sx0 > max_sx) sx0 = max_sx;
                sx1 = (sx0 < max_sx) ? (sx0 + 1) : max_sx;
                wx1 = (u32)((fx >> 8) & BYTE_MASK);
            }

            u32 p00 = srow0[sx0];
            u32 p10 = srow0[sx1];
            u32 p01 = srow1[sx0];
            u32 p11 = srow1[sx1];
            b32 all_opaque = ((p00 & p10 & p01 & p11) >= ARGB_ALPHA_MASK);

#if defined(__SSE2__)
            __m128i v00 = _mm_unpacklo_epi8(_mm_cvtsi32_si128((i32)p00), zero128);
            __m128i v10 = _mm_unpacklo_epi8(_mm_cvtsi32_si128((i32)p10), zero128);
            __m128i v01 = _mm_unpacklo_epi8(_mm_cvtsi32_si128((i32)p01), zero128);
            __m128i v11 = _mm_unpacklo_epi8(_mm_cvtsi32_si128((i32)p11), zero128);
            __m128i vwx1 = _mm_set1_epi16((i16)wx1);
            __m128i vwx0 = _mm_sub_epi16(c256, vwx1);
            __m128i top = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(v00, vwx0), _mm_mullo_epi16(v10, vwx1)), BILIN_SHIFT_BITS);
            __m128i bot = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(v01, vwx0), _mm_mullo_epi16(v11, vwx1)), BILIN_SHIFT_BITS);
            __m128i res = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(top, vwy0), _mm_mullo_epi16(bot, vwy1)), BILIN_SHIFT_BITS);
            u32 out_px = (u32)_mm_cvtsi128_si32(_mm_packus_epi16(res, zero128));
            if (all_opaque) {
                drow[x] = out_px | ARGB_ALPHA_MASK;
            } else {
                u32 sa = out_px >> 24;
                if (sa >= RGBA_OPAQUE_MIN) drow[x] = out_px | ARGB_ALPHA_MASK;
                else if (sa > 0u) drow[x] = blend_xrgb_rb(drow[x], out_px & ARGB_RB_MASK, (out_px >> 8) & BYTE_MASK, sa);
            }
#else
            u32 wx0 = (u32)BILIN_WEIGHT_UNIT - wx1;
            u32 w00 = (wx0 * wy0) >> 8;
            u32 w10 = (wx1 * wy0) >> 8;
            u32 w01 = (wx0 * wy1) >> 8;
            u32 w11 = (wx1 * wy1) >> 8;
            u32 sr = (((p00 >> 16) & BYTE_MASK) * w00 + ((p10 >> 16) & BYTE_MASK) * w10 +
                      ((p01 >> 16) & BYTE_MASK) * w01 + ((p11 >> 16) & BYTE_MASK) * w11) >> 8;
            u32 sg = (((p00 >>  8) & BYTE_MASK) * w00 + ((p10 >>  8) & BYTE_MASK) * w10 +
                      ((p01 >>  8) & BYTE_MASK) * w01 + ((p11 >>  8) & BYTE_MASK) * w11) >> 8;
            u32 sb = (( p00        & BYTE_MASK) * w00 + ( p10        & BYTE_MASK) * w10 +
                      ( p01        & BYTE_MASK) * w01 + ( p11        & BYTE_MASK) * w11) >> 8;
            if (all_opaque) {
                drow[x] = ARGB_ALPHA_MASK | (sr << 16) | (sg << 8) | sb;
            } else {
                u32 sa = (((p00 >> 24) & BYTE_MASK) * w00 + ((p10 >> 24) & BYTE_MASK) * w10 +
                          ((p01 >> 24) & BYTE_MASK) * w01 + ((p11 >> 24) & BYTE_MASK) * w11) >> 8;
                if (sa >= RGBA_OPAQUE_MIN) drow[x] = ARGB_ALPHA_MASK | (sr << 16) | (sg << 8) | sb;
                else if (sa > 0u) drow[x] = blend_xrgb_rb(drow[x], (sr << 16) | sb, sg, sa);
            }
#endif
        }
    }
    scratch_end(scratch);
}

typedef u32 TextDeco;
enum {
    DECO_NONE             = 0,
    DECO_UNDERLINE        = 1u << 0,
    DECO_DOUBLE_UNDERLINE = 1u << 1,
    DECO_STRIKETHROUGH    = 1u << 2,
};

#include "base_text_blend.h"

static inline BASE_DRAW_HOT i32 draw_text_deco(SwCanvas *c, OS_FontStyle style, i32 px, i32 x, i32 y,
                                               Str text, Color col, TextDeco deco) {
    if (text.len <= 0 || col.a == 0) return 0;
    const OS_FontPage *pg = os_font_page(style, px);
    OS_FontMetrics fm = pg ? pg->metrics : os_font_metrics(style, px);
    i32 base_y = y + fm.ascent;
    i32 pen_x_26_6 = x << OS_FONT_ADV_SHIFT;

    if (c->pixels && (y + fm.line_height + DRAW_TEXT_CLIP_PAD < c->clip.y || y - DRAW_TEXT_CLIP_PAD >= c->clip.y + c->clip.h)) {
        return os_text_width(style, px, text);
    }

    const u8 *clut = text_select_contrast_lut(col);
    OS_FontRenderMode eff_mode = os_font_effective_render_mode();
    b32 is_lcd_mode = (eff_mode == OS_FONT_RENDER_RGB || eff_mode == OS_FONT_RENDER_BGR);
    u32 str_bg = 0;
    const TextBlendPairLut *str_lut = 0;
    if (c->pixels && c->clip.w > 0 && c->clip.h > 0) {
        i32 sx = i32_clamp(c->clip.x, x, c->clip.x + c->clip.w - 1);
        i32 sy = i32_clamp(c->clip.y, y, c->clip.y + c->clip.h - 1);
        str_bg = c->pixels[(usize)sy * (usize)c->w + (usize)sx] | ARGB_ALPHA_MASK;
        str_lut = text_blend_lut_get(col, str_bg, clut);
    }
    i32 sp_adv_26_6 = (pg && pg->ascii_adv_26_6[0] > 0)
        ? (i32)pg->ascii_adv_26_6[0]
        : (i32_max(TAB_SPACE_COUNT, os_font_glyph_subpx(style, px, ' ', 0).advance) << OS_FONT_ADV_SHIFT);
    i32 tab_w_26_6 = i32_max(TAB_SPACE_COUNT << OS_FONT_ADV_SHIFT, sp_adv_26_6) * TAB_SPACE_COUNT;

    u32 prev_cp = 0;
    const u8 *p = text.data;
    const u8 *end = text.data + text.len;
    while (p < end) {
        u8 b0 = *p;
        u32 cp = 0;
        b32 is_ascii = (pg && b0 >= ASCII_SPACE && b0 < ASCII_END);
        if (is_ascii) {
            cp = (u32)b0;
            p++;
            if (prev_cp >= ASCII_SPACE && prev_cp < ASCII_END) {
                pen_x_26_6 += (i32)pg->ascii_kern_26_6[prev_cp - ASCII_SPACE][cp - ASCII_SPACE];
            } else if (prev_cp != 0u) {
                pen_x_26_6 += os_font_kerning_26_6(style, px, prev_cp, cp);
            }
        } else {
            cp = utf8_next(&p, end);
            if (cp == '\n' || cp == '\r') {
                prev_cp = 0;
                continue;
            }
            if (cp == '\t') {
                pen_x_26_6 += tab_w_26_6;
                prev_cp = 0;
                continue;
            }
            if (prev_cp != 0u) {
                pen_x_26_6 += os_font_kerning_26_6(style, px, prev_cp, cp);
            }
        }

        i32 px_x = 0;
        i32 phase = 0;
        i32 lcd_shift = 0;
        if (is_lcd_mode) {
            /* Exact 1/3-px positioning via zero-cost physical subpixel shift of phase-0 LCD glyph! */
            i32 sub_x = (pen_x_26_6 * OS_FONT_SUBPX_CH + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
            px_x = (sub_x >= 0) ? (sub_x / OS_FONT_SUBPX_CH)
                                : ((sub_x - (OS_FONT_SUBPX_CH - 1)) / OS_FONT_SUBPX_CH);
            lcd_shift = sub_x - px_x * OS_FONT_SUBPX_CH;
            phase = 0;
        } else {
            i32 q = pen_x_26_6 + OS_FONT_PHASE_HALF;
            px_x = q >> OS_FONT_ADV_SHIFT;
            phase = (q >> OS_FONT_PHASE_SHIFT) & OS_FONT_PHASE_MASK;
        }
        OS_Glyph g;
        if (is_ascii && pg->ascii_subpx_ready[phase][cp - ASCII_SPACE]) {
            g = pg->ascii_subpx[phase][cp - ASCII_SPACE];
        } else {
            g = os_font_glyph_subpx(style, px, cp, phase);
        }

        if (c->pixels && str_lut && g.alpha && g.w > 0 && g.h > 0) {
            i32 gx = px_x + g.left;
            i32 gy = base_y - g.top;
            if (gx + g.w + 1 > c->clip.x && gx < c->clip.x + c->clip.w) {
                if (g.format == OS_GLYPH_SUBPX_RGB || g.format == OS_GLYPH_SUBPX_BGR) {
                    text_blit_glyph_subpx_cached(c->pixels, c->w, c->clip, &g, gx, gy, lcd_shift, col, clut, str_bg, str_lut);
                } else {
                    text_blit_glyph_gray_cached(c->pixels, c->w, c->clip, &g, gx, gy, col, clut, str_bg, str_lut);
                }
            }
        }
        i32 adv_26_6 = (g.adv_26_6 > 0) ? g.adv_26_6 : (g.advance << OS_FONT_ADV_SHIFT);
        pen_x_26_6 += adv_26_6;
        prev_cp = cp;
    }

    i32 w = ((pen_x_26_6 - (x << OS_FONT_ADV_SHIFT)) + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
    if (c->pixels && w > 0 && deco != DECO_NONE) {
        if (deco & DECO_UNDERLINE) {
            draw_rect_fill(c, rect_make(x, base_y + DECO_UNDER_OFF, w, 1), col);
        }
        if (deco & DECO_DOUBLE_UNDERLINE) {
            draw_rect_fill(c, rect_make(x, base_y + 1, w, 1), col);
            draw_rect_fill(c, rect_make(x, base_y + DECO_DBL_OFF2, w, 1), col);
        }
        if (deco & DECO_STRIKETHROUGH) {
            draw_rect_fill(c, rect_make(x, y + (fm.ascent * 2) / DECO_STRIKE_DEN, w, 1), col);
        }
    }
    return w;
}

static inline i32 draw_text(SwCanvas *c, OS_FontStyle style, i32 px, i32 x, i32 y, Str text, Color col) {
    return draw_text_deco(c, style, px, x, y, text, col, DECO_NONE);
}

/* ---- Anti-Aliased Analytical SDF Vector Primitives (Zero libm, Subpixel Accurate) ---- */

enum {
    DRAW_SQRT_ITERS = 6,
    DRAW_TRI_VERTS  = 3,
    DRAW_DIV255_MUL = 257u,
    DRAW_SHIFT_A    = 24,
    DRAW_SHIFT_R    = 16,
    DRAW_SHIFT_G    = 8,
};

static const f32 DRAW_AA_HALF     = 0.5f;
static const f32 DRAW_AA_MIN_LEN  = 0.0001f;
static const f32 DRAW_AA_ROUND    = 0.5f;
static const f32 DRAW_AA_PAD      = 2.0f;
static const f32 DRAW_LINE_PAD    = 1.5f;

static inline f32 draw_f32_sqrt(f32 x) {
    if (x <= 0.0f) return 0.0f;
#if defined(__SSE2__)
    return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x)));
#else
    f32 g = x;
    for (i32 i = 0; i < DRAW_SQRT_ITERS; ++i) g = DRAW_AA_HALF * (g + x / g);
    return g;
#endif
}

static inline void draw_blend_aa_px(u32 *dst, Color col, f32 cov) {
    if (cov <= 0.0f || col.a == 0) return;
    if (cov > 1.0f) cov = 1.0f;
    u32 a = (u32)(cov * (f32)col.a + DRAW_AA_ROUND);
    if (a == 0u) return;
    if (a >= RGBA_MAX) {
        *dst = color_pack_xrgb(col);
    } else {
        *dst = blend_xrgb(*dst, col.r, col.g, col.b, a);
    }
}

static inline void draw_premul_over_px(u32 *dst, Color col, f32 cov) {
    if (cov <= 0.0f || col.a == 0) return;
    if (cov > 1.0f) cov = 1.0f;
    u32 la = (u32)(cov * (f32)col.a + DRAW_AA_ROUND);
    if (la == 0u) return;
    u32 d = *dst;
    u32 da = (d >> DRAW_SHIFT_A) & BYTE_MASK;
    u32 dr = (d >> DRAW_SHIFT_R) & BYTE_MASK;
    u32 dg = (d >> DRAW_SHIFT_G) & BYTE_MASK;
    u32 db = d & BYTE_MASK;
    u32 inv = RGBA_MAX - la;
    u32 oa = la + (((da * inv + SWAR_ROUND) * DRAW_DIV255_MUL) >> DRAW_SHIFT_R);
    u32 or_ = ((col.r * la + dr * inv + SWAR_ROUND) * DRAW_DIV255_MUL) >> DRAW_SHIFT_R;
    u32 og  = ((col.g * la + dg * inv + SWAR_ROUND) * DRAW_DIV255_MUL) >> DRAW_SHIFT_R;
    u32 ob  = ((col.b * la + db * inv + SWAR_ROUND) * DRAW_DIV255_MUL) >> DRAW_SHIFT_R;
    if (oa > RGBA_MAX) oa = RGBA_MAX;
    if (or_ > oa) or_ = oa;
    if (og > oa)  og = oa;
    if (ob > oa)  ob = oa;
    *dst = (oa << DRAW_SHIFT_A) | (or_ << DRAW_SHIFT_R) | (og << DRAW_SHIFT_G) | ob;
}

static inline void draw_aa_px(u32 *dst, Color col, f32 cov, b32 premul) {
    if (premul) draw_premul_over_px(dst, col, cov);
    else draw_blend_aa_px(dst, col, cov);
}

static inline void draw_circle_aa_impl(SwCanvas *c, f32 cx, f32 cy, f32 radius,
                                       Color fill, Color border, f32 border_w, b32 premul) {
    if (!c || !c->pixels || radius <= 0.0f || (fill.a == 0 && border.a == 0)) return;
    f32 pad = radius + DRAW_AA_PAD;
    i32 x0 = i32_max(c->clip.x, (i32)f32_floor(cx - pad));
    i32 y0 = i32_max(c->clip.y, (i32)f32_floor(cy - pad));
    i32 x1 = i32_min(c->clip.x + c->clip.w, (i32)f32_floor(cx + pad) + 1);
    i32 y1 = i32_min(c->clip.y + c->clip.h, (i32)f32_floor(cy + pad) + 1);
    if (x0 >= x1 || y0 >= y1) return;

    f32 inner_r = f32_max(0.0f, radius - border_w);
    b32 has_border = (border.a > 0 && border_w > 0.0f);
    for (i32 y = y0; y < y1; ++y) {
        f32 dy = ((f32)y + DRAW_AA_HALF) - cy;
        f32 dy2 = dy * dy;
        u32 *row = c->pixels + (usize)y * (usize)c->w;
        for (i32 x = x0; x < x1; ++x) {
            f32 dx = ((f32)x + DRAW_AA_HALF) - cx;
            f32 d = draw_f32_sqrt(dx * dx + dy2);
            f32 outer_cov = f32_clamp(0.0f, radius - d + DRAW_AA_HALF, 1.0f);
            if (outer_cov <= 0.0f) continue;
            if (has_border) {
                f32 inner_cov = f32_clamp(0.0f, inner_r - d + DRAW_AA_HALF, 1.0f);
                if (fill.a > 0 && inner_cov > 0.0f) draw_aa_px(&row[x], fill, inner_cov, premul);
                f32 ring_cov = f32_max(0.0f, outer_cov - inner_cov);
                if (ring_cov > 0.0f) draw_aa_px(&row[x], border, ring_cov, premul);
            } else if (fill.a > 0) {
                draw_aa_px(&row[x], fill, outer_cov, premul);
            }
        }
    }
}

static inline void draw_circle_aa(SwCanvas *c, f32 cx, f32 cy, f32 radius,
                                  Color fill, Color border, f32 border_w) {
    draw_circle_aa_impl(c, cx, cy, radius, fill, border, border_w, 0);
}

static inline void draw_circle_premul_aa(SwCanvas *c, f32 cx, f32 cy, f32 radius,
                                         Color fill, Color border, f32 border_w) {
    draw_circle_aa_impl(c, cx, cy, radius, fill, border, border_w, 1);
}

static inline void draw_tri_aa_impl(SwCanvas *c, f32 x0, f32 y0, f32 x1, f32 y1,
                                    f32 x2, f32 y2, Color col, b32 premul) {
    if (!c || !c->pixels || col.a == 0) return;
    f32 area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
    if (f32_abs(area) < DRAW_AA_MIN_LEN) return;
    f32 sgn = (area > 0.0f) ? 1.0f : -1.0f;

    f32 vx[DRAW_TRI_VERTS] = { x0, x1, x2 };
    f32 vy[DRAW_TRI_VERTS] = { y0, y1, y2 };
    f32 nx[DRAW_TRI_VERTS];
    f32 ny[DRAW_TRI_VERTS];
    for (i32 i = 0; i < DRAW_TRI_VERTS; ++i) {
        i32 j = (i + 1) % DRAW_TRI_VERTS;
        f32 ex = vx[j] - vx[i];
        f32 ey = vy[j] - vy[i];
        f32 inv = 1.0f / f32_max(DRAW_AA_MIN_LEN, draw_f32_sqrt(ex * ex + ey * ey));
        nx[i] =  ey * inv * sgn;
        ny[i] = -ex * inv * sgn;
    }

    f32 min_x = f32_min(x0, f32_min(x1, x2)) - 1.0f;
    f32 max_x = f32_max(x0, f32_max(x1, x2)) + 1.0f;
    f32 min_y = f32_min(y0, f32_min(y1, y2)) - 1.0f;
    f32 max_y = f32_max(y0, f32_max(y1, y2)) + 1.0f;
    i32 bx0 = i32_max(c->clip.x, (i32)f32_floor(min_x));
    i32 by0 = i32_max(c->clip.y, (i32)f32_floor(min_y));
    i32 bx1 = i32_min(c->clip.x + c->clip.w, (i32)f32_floor(max_x) + 1);
    i32 by1 = i32_min(c->clip.y + c->clip.h, (i32)f32_floor(max_y) + 1);
    if (bx0 >= bx1 || by0 >= by1) return;

    for (i32 y = by0; y < by1; ++y) {
        f32 py = (f32)y + DRAW_AA_HALF;
        u32 *row = c->pixels + (usize)y * (usize)c->w;
        for (i32 x = bx0; x < bx1; ++x) {
            f32 px = (f32)x + DRAW_AA_HALF;
            f32 d0 = (px - vx[0]) * nx[0] + (py - vy[0]) * ny[0];
            f32 d1 = (px - vx[1]) * nx[1] + (py - vy[1]) * ny[1];
            f32 d2 = (px - vx[2]) * nx[2] + (py - vy[2]) * ny[2];
            f32 sd = f32_max(d0, f32_max(d1, d2));
            f32 cov = f32_clamp(0.0f, DRAW_AA_HALF - sd, 1.0f);
            if (cov > 0.0f) draw_aa_px(&row[x], col, cov, premul);
        }
    }
}

static inline void draw_tri_aa(SwCanvas *c, f32 x0, f32 y0, f32 x1, f32 y1, f32 x2, f32 y2, Color col) {
    draw_tri_aa_impl(c, x0, y0, x1, y1, x2, y2, col, 0);
}

static inline void draw_tri_premul_aa(SwCanvas *c, f32 x0, f32 y0, f32 x1, f32 y1, f32 x2, f32 y2, Color col) {
    draw_tri_aa_impl(c, x0, y0, x1, y1, x2, y2, col, 1);
}

static inline void draw_line_aa(SwCanvas *c, f32 x0, f32 y0, f32 x1, f32 y1, f32 thickness, Color col) {
    if (!c || !c->pixels || col.a == 0 || thickness <= 0.0f) return;
    f32 half_t = thickness * DRAW_AA_HALF;
    f32 pad = half_t + DRAW_LINE_PAD;
    i32 bx0 = i32_max(c->clip.x, (i32)f32_floor(f32_min(x0, x1) - pad));
    i32 by0 = i32_max(c->clip.y, (i32)f32_floor(f32_min(y0, y1) - pad));
    i32 bx1 = i32_min(c->clip.x + c->clip.w, (i32)f32_floor(f32_max(x0, x1) + pad) + 1);
    i32 by1 = i32_min(c->clip.y + c->clip.h, (i32)f32_floor(f32_max(y0, y1) + pad) + 1);
    if (bx0 >= bx1 || by0 >= by1) return;

    f32 bax = x1 - x0;
    f32 bay = y1 - y0;
    f32 ba_len2 = f32_max(DRAW_AA_MIN_LEN, bax * bax + bay * bay);
    for (i32 y = by0; y < by1; ++y) {
        f32 py = (f32)y + DRAW_AA_HALF;
        u32 *row = c->pixels + (usize)y * (usize)c->w;
        for (i32 x = bx0; x < bx1; ++x) {
            f32 px = (f32)x + DRAW_AA_HALF;
            f32 pax = px - x0;
            f32 pay = py - y0;
            f32 h = f32_clamp(0.0f, (pax * bax + pay * bay) / ba_len2, 1.0f);
            f32 dx = pax - bax * h;
            f32 dy = pay - bay * h;
            f32 sd = draw_f32_sqrt(dx * dx + dy * dy) - half_t;
            f32 cov = f32_clamp(0.0f, DRAW_AA_HALF - sd, 1.0f);
            if (cov > 0.0f) draw_blend_aa_px(&row[x], col, cov);
        }
    }
}

/* ---- Analytical SDF Vector UI Icons (Zero libm, Subpixel Accurate) ---- */

typedef enum {
    DRAW_ICON_NONE = 0,
    DRAW_ICON_ARROW_LEFT,
    DRAW_ICON_ARROW_RIGHT,
    DRAW_ICON_ARROW_UP,
    DRAW_ICON_ARROW_DOWN,
    DRAW_ICON_REFRESH,
    DRAW_ICON_GEAR,
    DRAW_ICON_CLOSE,
    DRAW_ICON_EXPAND,
    DRAW_ICON_BOLT,
    DRAW_ICON_HOME,
} DrawIconId;

enum {
    DRAW_ICON_MAX_PX = 64,
    DRAW_GEAR_TEETH  = 8,
};

static const f32 DRAW_ICON_SW_BASE  = 0.115f;
static const f32 DRAW_ICON_SW_MINPX = 0.80f;
static const f32 DRAW_ICON_SW_MAX   = 0.175f;
static const f32 DRAW_ARR_TIP_X     = -0.58f;
static const f32 DRAW_ARR_TAIL_X    =  0.58f;
static const f32 DRAW_ARR_WING_X    = -0.06f;
static const f32 DRAW_ARR_WING_Y    =  0.48f;
static const f32 DRAW_REF_ARC_R     =  0.56f;
static const f32 DRAW_REF_HD_TIP_X  =  0.38f;
static const f32 DRAW_REF_HD_BASE_X = -0.02f;
static const f32 DRAW_REF_HD_TOP_Y  = -0.84f;
static const f32 DRAW_REF_HD_BOT_Y  = -0.28f;
static const f32 DRAW_GEAR_BODY_R   =  0.590f;
static const f32 DRAW_GEAR_TOOTH_IN =  0.487f;
static const f32 DRAW_GEAR_TOOTH_OUT = 0.731f;
static const f32 DRAW_GEAR_TOOTH_R  =  0.135f;
static const f32 DRAW_GEAR_HOLE_R   =  0.276f;
static const f32 DRAW_GEAR_COS[DRAW_GEAR_TEETH] = {
    1.0f, 0.70710678f, 0.0f, -0.70710678f, -1.0f, -0.70710678f, 0.0f, 0.70710678f
};
static const f32 DRAW_GEAR_SIN[DRAW_GEAR_TEETH] = {
    0.0f, 0.70710678f, 1.0f, 0.70710678f, 0.0f, -0.70710678f, -1.0f, -0.70710678f
};
static const f32 DRAW_CLOSE_EXTENT  =  0.48f;
static const f32 DRAW_EXP_IN        =  0.14f;
static const f32 DRAW_EXP_OUT       =  0.62f;
static const f32 DRAW_EXP_WING      =  0.20f;
static const f32 DRAW_BOLT_TIP_X    =  0.20f;
static const f32 DRAW_BOLT_TIP_Y    =  0.82f;
static const f32 DRAW_BOLT_OUT_X    =  0.54f;
static const f32 DRAW_BOLT_IN_X     =  0.14f;
static const f32 DRAW_BOLT_WAIST_Y  =  0.12f;
static const f32 DRAW_HOME_ROOF_TOP = -0.68f;
static const f32 DRAW_HOME_ROOF_W   =  0.72f;
static const f32 DRAW_HOME_WALL_W   =  0.46f;
static const f32 DRAW_HOME_WALL_TOP = -0.04f;
static const f32 DRAW_HOME_WALL_BOT =  0.62f;
static const f32 DRAW_HOME_DOOR_W   =  0.16f;
static const f32 DRAW_HOME_DOOR_TOP =  0.22f;
static const f32 DRAW_HOME_DOOR_BOT =  0.66f;

static inline f32 draw_sdf_seg(f32 px, f32 py, f32 ax, f32 ay, f32 bx, f32 by) {
    f32 pax = px - ax;
    f32 pay = py - ay;
    f32 bax = bx - ax;
    f32 bay = by - ay;
    f32 den = bax * bax + bay * bay;
    f32 h = (den > DRAW_AA_MIN_LEN) ? f32_clamp(0.0f, (pax * bax + pay * bay) / den, 1.0f) : 0.0f;
    f32 dx = pax - bax * h;
    f32 dy = pay - bay * h;
    return draw_f32_sqrt(dx * dx + dy * dy);
}

static inline f32 draw_sdf_tri(f32 px, f32 py, f32 ax, f32 ay, f32 bx, f32 by, f32 cx, f32 cy) {
    f32 d0 = draw_sdf_seg(px, py, ax, ay, bx, by);
    f32 d1 = draw_sdf_seg(px, py, bx, by, cx, cy);
    f32 d2 = draw_sdf_seg(px, py, cx, cy, ax, ay);
    f32 d = f32_min(d0, f32_min(d1, d2));
    f32 c0 = (bx - ax) * (py - ay) - (by - ay) * (px - ax);
    f32 c1 = (cx - bx) * (py - by) - (cy - by) * (px - bx);
    f32 c2 = (ax - cx) * (py - cy) - (ay - cy) * (px - cx);
    if ((c0 >= 0.0f && c1 >= 0.0f && c2 >= 0.0f) || (c0 <= 0.0f && c1 <= 0.0f && c2 <= 0.0f)) {
        return -d;
    }
    return d;
}

static inline f32 draw_sdf_arrow_left(f32 u, f32 v, f32 sw) {
    f32 d0 = draw_sdf_seg(u, v, DRAW_ARR_TIP_X, 0.0f, DRAW_ARR_TAIL_X, 0.0f);
    f32 d1 = draw_sdf_seg(u, v, DRAW_ARR_WING_X, -DRAW_ARR_WING_Y, DRAW_ARR_TIP_X, 0.0f);
    f32 d2 = draw_sdf_seg(u, v, DRAW_ARR_TIP_X, 0.0f, DRAW_ARR_WING_X, DRAW_ARR_WING_Y);
    return f32_min(d0, f32_min(d1, d2)) - sw;
}

static inline f32 draw_sdf_icon(f32 u, f32 v, DrawIconId icon, f32 sw) {
    switch (icon) {
        case DRAW_ICON_ARROW_LEFT:  return draw_sdf_arrow_left(u, v, sw);
        case DRAW_ICON_ARROW_RIGHT: return draw_sdf_arrow_left(-u, v, sw);
        case DRAW_ICON_ARROW_UP:    return draw_sdf_arrow_left(v, u, sw);
        case DRAW_ICON_ARROW_DOWN:  return draw_sdf_arrow_left(-v, u, sw);
        case DRAW_ICON_REFRESH: {
            f32 d_arc = 0.0f;
            if (u > 0.0f && v < 0.0f) {
                f32 dy1 = v + DRAW_REF_ARC_R;
                f32 dx2 = u - DRAW_REF_ARC_R;
                f32 de1 = draw_f32_sqrt(u * u + dy1 * dy1);
                f32 de2 = draw_f32_sqrt(dx2 * dx2 + v * v);
                d_arc = f32_min(de1, de2) - sw;
            } else {
                f32 r = draw_f32_sqrt(u * u + v * v);
                d_arc = f32_abs(r - DRAW_REF_ARC_R) - sw;
            }
            f32 d_head = draw_sdf_tri(u, v, DRAW_REF_HD_TIP_X, -DRAW_REF_ARC_R,
                                      DRAW_REF_HD_BASE_X, DRAW_REF_HD_TOP_Y,
                                      DRAW_REF_HD_BASE_X, DRAW_REF_HD_BOT_Y);
            return f32_min(d_arc, d_head);
        }
        case DRAW_ICON_GEAR: {
            f32 r = draw_f32_sqrt(u * u + v * v);
            f32 body = r - DRAW_GEAR_BODY_R;
            for (i32 k = 0; k < DRAW_GEAR_TEETH; ++k) {
                f32 cx = DRAW_GEAR_COS[k];
                f32 cy = DRAW_GEAR_SIN[k];
                f32 tooth = draw_sdf_seg(u, v,
                                         cx * DRAW_GEAR_TOOTH_IN, cy * DRAW_GEAR_TOOTH_IN,
                                         cx * DRAW_GEAR_TOOTH_OUT, cy * DRAW_GEAR_TOOTH_OUT) - DRAW_GEAR_TOOTH_R;
                body = f32_min(body, tooth);
            }
            f32 hole = r - DRAW_GEAR_HOLE_R;
            return f32_max(body, -hole);
        }
        case DRAW_ICON_CLOSE: {
            f32 d0 = draw_sdf_seg(u, v, -DRAW_CLOSE_EXTENT, -DRAW_CLOSE_EXTENT,
                                  DRAW_CLOSE_EXTENT, DRAW_CLOSE_EXTENT);
            f32 d1 = draw_sdf_seg(u, v, DRAW_CLOSE_EXTENT, -DRAW_CLOSE_EXTENT,
                                  -DRAW_CLOSE_EXTENT, DRAW_CLOSE_EXTENT);
            return f32_min(d0, d1) - sw;
        }
        case DRAW_ICON_EXPAND: {
            f32 da0 = draw_sdf_seg(u, v, DRAW_EXP_IN, -DRAW_EXP_IN, DRAW_EXP_OUT, -DRAW_EXP_OUT);
            f32 da1 = draw_sdf_seg(u, v, DRAW_EXP_WING, -DRAW_EXP_OUT, DRAW_EXP_OUT, -DRAW_EXP_OUT);
            f32 da2 = draw_sdf_seg(u, v, DRAW_EXP_OUT, -DRAW_EXP_OUT, DRAW_EXP_OUT, -DRAW_EXP_WING);
            f32 db0 = draw_sdf_seg(-u, -v, DRAW_EXP_IN, -DRAW_EXP_IN, DRAW_EXP_OUT, -DRAW_EXP_OUT);
            f32 db1 = draw_sdf_seg(-u, -v, DRAW_EXP_WING, -DRAW_EXP_OUT, DRAW_EXP_OUT, -DRAW_EXP_OUT);
            f32 db2 = draw_sdf_seg(-u, -v, DRAW_EXP_OUT, -DRAW_EXP_OUT, DRAW_EXP_OUT, -DRAW_EXP_WING);
            f32 da = f32_min(da0, f32_min(da1, da2));
            f32 db = f32_min(db0, f32_min(db1, db2));
            return f32_min(da, db) - sw;
        }
        case DRAW_ICON_BOLT: {
            f32 t0 = draw_sdf_tri(u, v, DRAW_BOLT_TIP_X, -DRAW_BOLT_TIP_Y,
                                  -DRAW_BOLT_OUT_X, DRAW_BOLT_WAIST_Y,
                                  DRAW_BOLT_IN_X, DRAW_BOLT_WAIST_Y);
            f32 t1 = draw_sdf_tri(u, v, -DRAW_BOLT_TIP_X, DRAW_BOLT_TIP_Y,
                                  DRAW_BOLT_OUT_X, -DRAW_BOLT_WAIST_Y,
                                  -DRAW_BOLT_IN_X, -DRAW_BOLT_WAIST_Y);
            return f32_min(t0, t1);
        }
        case DRAW_ICON_HOME: {
            f32 roof = draw_sdf_tri(u, v, 0.0f, DRAW_HOME_ROOF_TOP,
                                    -DRAW_HOME_ROOF_W, 0.0f, DRAW_HOME_ROOF_W, 0.0f);
            f32 wx = f32_abs(u) - DRAW_HOME_WALL_W;
            f32 wy = f32_max(DRAW_HOME_WALL_TOP - v, v - DRAW_HOME_WALL_BOT);
            f32 walls = f32_max(wx, wy);
            f32 dx = f32_abs(u) - DRAW_HOME_DOOR_W;
            f32 dy = f32_max(DRAW_HOME_DOOR_TOP - v, v - DRAW_HOME_DOOR_BOT);
            f32 door = f32_max(dx, dy);
            return f32_max(f32_min(roof, walls), -door);
        }
        default: return 1.0f;
    }
}

static inline void draw_icon_aa(SwCanvas *c, Rect r, DrawIconId icon, Color col) {
    if (!c || !c->pixels || icon == DRAW_ICON_NONE || col.a == 0 || r.w <= 2 || r.h <= 2) return;
    i32 rw = i32_min(r.w, DRAW_ICON_MAX_PX);
    i32 rh = i32_min(r.h, DRAW_ICON_MAX_PX);
    i32 ms = i32_min(rw, rh);
    f32 half_s = (f32)ms * DRAW_AA_HALF;
    if (half_s < 1.0f) return;

    i32 x0 = i32_max(c->clip.x, r.x);
    i32 y0 = i32_max(c->clip.y, r.y);
    i32 x1 = i32_min(c->clip.x + c->clip.w, r.x + rw);
    i32 y1 = i32_min(c->clip.y + c->clip.h, r.y + rh);
    if (x0 >= x1 || y0 >= y1) return;

    f32 inv_hs = 1.0f / half_s;
    f32 ccx = (f32)r.x + (f32)rw * DRAW_AA_HALF;
    f32 ccy = (f32)r.y + (f32)rh * DRAW_AA_HALF;
    f32 sw = f32_clamp(DRAW_ICON_SW_BASE, DRAW_ICON_SW_MINPX * inv_hs, DRAW_ICON_SW_MAX);

    for (i32 y = y0; y < y1; ++y) {
        f32 v = ((f32)y + DRAW_AA_HALF - ccy) * inv_hs;
        u32 *row = c->pixels + (usize)y * (usize)c->w;
        for (i32 x = x0; x < x1; ++x) {
            f32 u = ((f32)x + DRAW_AA_HALF - ccx) * inv_hs;
            f32 d = draw_sdf_icon(u, v, icon, sw);
            f32 cov = f32_clamp(0.0f, DRAW_AA_HALF - d * half_s, 1.0f);
            if (cov > 0.0f) draw_blend_aa_px(&row[x], col, cov);
        }
    }
}
