#pragma once

/*
 * os_font_atlas.h — Shared Freestanding Glyph Slab Allocator, ASCII Page Pre-Warmer
 *                   & Text Width Measurement (Shared by Linux FreeType & Win32 GDI).
 *
 * Eliminates duplicated font atlas & width logic across platform backends.
 */

#include "base/base_os.h"

enum {
    OS_FONT_GLYPH_TABLE_CAP = 512,
    OS_FONT_SLAB_BYTES      = 32768,
    OS_FONT_MAX_SLABS       = 16,
    OS_FONT_GLYPH_MAX_DIM   = 256,
    OS_FONT_ASCII_LAST      = 126,
    OS_FONT_TAB_SPACES      = 4,
    OS_FONT_HASH_MULT       = 2654435761u,
};

typedef struct {
    u32  codepoint;
    u8  *alpha;
    i16  w;
    i16  h;
    i16  left;
    i16  top;
    i16  advance;
    u8   valid;
} OS_GlyphSlot;

typedef struct {
    u8          *slabs[OS_FONT_MAX_SLABS];
    i32          slab_idx;
    u32          slab_used;
    OS_GlyphSlot slots[OS_FONT_GLYPH_TABLE_CAP];
    OS_FontPage  page;
    b32          page_ready;
} OS_FontAtlas;

static inline void os_font_atlas_reset(OS_FontAtlas *a) {
    for (i32 si = 1; si < OS_FONT_MAX_SLABS; ++si) {
        if (a->slabs[si]) {
            os_mem_free(a->slabs[si]);
            a->slabs[si] = 0;
        }
    }
    a->slab_idx   = 0;
    a->slab_used  = 0u;
    a->page_ready = 0;
    mem_zero(a->slots, sizeof(a->slots));
}

static inline void os_font_atlas_free(OS_FontAtlas *a) {
    for (i32 si = 0; si < OS_FONT_MAX_SLABS; ++si) {
        if (a->slabs[si]) {
            os_mem_free(a->slabs[si]);
            a->slabs[si] = 0;
        }
    }
    a->slab_idx   = 0;
    a->slab_used  = 0u;
    a->page_ready = 0;
}

static inline u8 *os_font_atlas_alloc_glyph(OS_FontAtlas *a, u32 need) {
    if (need == 0u || need > OS_FONT_SLAB_BYTES) return 0;
    if (a->slab_used + need > OS_FONT_SLAB_BYTES && a->slab_idx + 1 < OS_FONT_MAX_SLABS) {
        a->slab_idx++;
        a->slab_used = 0u;
    }
    if (!a->slabs[a->slab_idx]) {
        a->slabs[a->slab_idx] = (u8 *)os_mem_alloc(OS_FONT_SLAB_BYTES);
    }
    u8 *slab = a->slabs[a->slab_idx];
    if (!slab || a->slab_used + need > OS_FONT_SLAB_BYTES) return 0;
    u8 *dst = slab + a->slab_used;
    a->slab_used += need;
    return dst;
}

static inline OS_GlyphSlot *os_font_atlas_lookup(OS_FontAtlas *a, u32 cp, b32 *out_hit) {
    u32 mask = OS_FONT_GLYPH_TABLE_CAP - 1u;
    u32 slot = (cp * OS_FONT_HASH_MULT) & mask;
    for (u32 probe = 0u; probe < OS_FONT_GLYPH_TABLE_CAP; ++probe) {
        OS_GlyphSlot *s = &a->slots[(slot + probe) & mask];
        if (s->valid && s->codepoint == cp) {
            *out_hit = 1;
            return s;
        }
        if (!s->valid) {
            *out_hit = 0;
            return s;
        }
    }
    *out_hit = 0;
    return 0;
}

static inline const OS_FontPage *os_font_atlas_ensure_page(OS_FontAtlas *a, OS_FontStyle style, i32 px) {
    if (!a->page_ready) {
        for (u32 cp = ASCII_SPACE; cp <= OS_FONT_ASCII_LAST; ++cp) {
            OS_Glyph g = os_font_glyph(style, px, cp);
            a->page.ascii_glyph[cp - ASCII_SPACE] = g;
            a->page.ascii_adv[cp - ASCII_SPACE]   = (i16)g.advance;
        }
        a->page_ready = 1;
    }
    return &a->page;
}

static inline i32 os_font_atlas_text_width(OS_FontStyle style, i32 px, Str text) {
    if (text.len <= 0 || !text.data) return 0;
    const OS_FontPage *pg = os_font_page(style, px);
    i32 tab_w = i32_max(OS_FONT_TAB_SPACES, (i32)pg->ascii_adv[0]) * OS_FONT_TAB_SPACES;
    i32 w = 0;
    const u8 *p = text.data;
    const u8 *end = text.data + text.len;
    while (p < end) {
        u8 b0 = *p;
        if (b0 >= ASCII_SPACE && b0 <= OS_FONT_ASCII_LAST) {
            w += (i32)pg->ascii_adv[b0 - ASCII_SPACE];
            p++;
        } else {
            u32 cp = utf8_next(&p, end);
            if (cp == '\n' || cp == '\r') continue;
            if (cp == '\t') {
                w += tab_w;
                continue;
            }
            w += os_font_glyph(style, px, cp).advance;
        }
    }
    return w;
}
