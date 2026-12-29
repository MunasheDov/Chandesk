/*
 * Linux High-Quality FreeType2 + Fontconfig Font Engine (Pure C11, 100% dlopen).
 */

#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include "platform/os_linux_internal.h"
#include "platform/os_font_atlas.h"
#include "base/base_dl.h"

#include <ft2build.h>
#include FT_FREETYPE_H

static struct {
    void *lib;
    b32   ok;
    FT_Error (*init_freetype)(FT_Library *);
    FT_Error (*done_freetype)(FT_Library);
    FT_Error (*new_face)(FT_Library, const char *, FT_Long, FT_Face *);
    FT_Error (*new_memory_face)(FT_Library, const FT_Byte *, FT_Long, FT_Long, FT_Face *);
    FT_Error (*done_face)(FT_Face);
    FT_Error (*set_pixel_sizes)(FT_Face, FT_UInt, FT_UInt);
    FT_UInt  (*get_char_index)(FT_Face, FT_ULong);
    FT_Error (*load_glyph)(FT_Face, FT_UInt, FT_Int32);
} g_ft;

static struct {
    void *lib;
    b32   ok;
    int   (*init)(void);
    void *(*pattern_create)(void);
    void  (*pattern_destroy)(void *);
    int   (*pattern_add_string)(void *, const char *, const unsigned char *);
    int   (*config_substitute)(void *, void *, int);
    void  (*default_substitute)(void *);
    void *(*font_match)(void *, void *, int *);
    int   (*pattern_get_string)(const void *, const char *, int, unsigned char **);
} g_fc;

enum {
    FONT_CACHE_SIZES   = 24,
    FT_FALLBACK_MAX    = 10,
    FONT_PATH_CAP      = 512,
    FONT_CANDIDATE_MAX = 3,
    FONT_PX_MIN        = 8,
    FONT_PX_MAX        = 72,
    FT_FIXED_HALF      = 32,
    FT_FIXED_SHIFT     = 6,
    FONT_ASC_NUM       = 4,
    FONT_ASC_DEN       = 5,
    FONT_FALLBACK_LH_ADD = 3,
    GLYPH_MAX_DIM      = 512,
};

typedef struct {
    OS_FontStyle style;
    i32          px;
    b32          used;
    u64          last_use;
    OS_FontAtlas atlas;
} FontSizeBucket;

static FT_Library      g_ft_lib = 0;
static FT_Face         g_ft_faces[OS_FONT_COUNT] = {0};
static FT_Face         g_ft_fallbacks[FT_FALLBACK_MAX] = {0};
static i32             g_ft_fallback_count = 0;
static b32             g_ft_fallbacks_loaded = 0;
static b32             g_fc_tried = 0;
static FontSizeBucket  g_font_buckets[FONT_CACHE_SIZES] = {0};
static FontSizeBucket *g_font_mru = 0;
static u64             g_font_use_tick = 1;

static b32 fc_ensure_loaded(void) {
    if (g_fc_tried) return g_fc.ok;
    g_fc_tried = 1;
    static const char *const kFcNames[] = { "libfontconfig.so.1" };
    g_fc.lib = dl_open_any(kFcNames, countof(kFcNames));
    if (g_fc.lib) {
        const DlSym kFcSyms[] = {
            DL_REQ_ENTRY(g_fc.init,               "FcInit"),
            DL_REQ_ENTRY(g_fc.pattern_create,     "FcPatternCreate"),
            DL_REQ_ENTRY(g_fc.pattern_destroy,    "FcPatternDestroy"),
            DL_REQ_ENTRY(g_fc.pattern_add_string, "FcPatternAddString"),
            DL_REQ_ENTRY(g_fc.config_substitute,  "FcConfigSubstitute"),
            DL_REQ_ENTRY(g_fc.default_substitute, "FcDefaultSubstitute"),
            DL_REQ_ENTRY(g_fc.font_match,         "FcFontMatch"),
            DL_REQ_ENTRY(g_fc.pattern_get_string, "FcPatternGetString"),
        };
        if (dl_load_syms(g_fc.lib, kFcSyms, countof(kFcSyms))) {
            g_fc.init();
            g_fc.ok = 1;
        }
    }
    return g_fc.ok;
}

static b32 fc_find_font(const char *family, char *out_path, isize out_cap) {
    if (!fc_ensure_loaded()) return 0;
    void *pat = g_fc.pattern_create();
    if (!pat) {
        return 0;
    }
    g_fc.pattern_add_string(pat, "family", (const unsigned char *)family);
    g_fc.config_substitute(0, pat, 0);
    g_fc.default_substitute(pat);
    int res = 0;
    void *match = g_fc.font_match(0, pat, &res);
    g_fc.pattern_destroy(pat);
    if (!match) {
        return 0;
    }
    unsigned char *file = 0;
    b32 found = 0;
    if (g_fc.pattern_get_string(match, "file", 0, &file) == 0 && file && file[0]) {
        cstr_fmt(out_path, out_cap, "%s", (const char *)file);
        found = 1;
    }
    g_fc.pattern_destroy(match);
    return found;
}

static void font_ensure_fallbacks(void) {
    if (g_ft_fallbacks_loaded) return;
    g_ft_fallbacks_loaded = 1;
    if (!g_ft.ok || !g_ft_lib || !fc_ensure_loaded()) return;
    static const char *const kFbFamilies[] = {
        "DejaVu Sans",
        "Noto Sans Symbols2",
        "Noto Sans Symbols",
        "Symbola",
        "Noto Sans CJK JP",
        "Liberation Sans",
        "FreeSans",
    };
    for (isize i = 0; i < countof(kFbFamilies) && g_ft_fallback_count < FT_FALLBACK_MAX; ++i) {
        char fp[FONT_PATH_CAP];
        if (fc_find_font(kFbFamilies[i], fp, (isize)sizeof(fp))) {
            FT_Face face = 0;
            if (g_ft.new_face(g_ft_lib, fp, 0, &face) == 0) {
                g_ft_fallbacks[g_ft_fallback_count++] = face;
            }
        }
    }
}

void os_font_init(const char *exe_dir) {
    if (!g_ft.lib) {
        static const char *const kFtNames[] = {
            "libfreetype.so.6",
            "libfreetype.so",
        };
        g_ft.lib = dl_open_any(kFtNames, countof(kFtNames));
        if (g_ft.lib) {
            const DlSym kFtSyms[] = {
                DL_REQ_ENTRY(g_ft.init_freetype,   "FT_Init_FreeType"),
                DL_REQ_ENTRY(g_ft.done_freetype,   "FT_Done_FreeType"),
                DL_REQ_ENTRY(g_ft.new_face,        "FT_New_Face"),
                DL_REQ_ENTRY(g_ft.new_memory_face, "FT_New_Memory_Face"),
                DL_REQ_ENTRY(g_ft.done_face,       "FT_Done_Face"),
                DL_REQ_ENTRY(g_ft.set_pixel_sizes, "FT_Set_Pixel_Sizes"),
                DL_REQ_ENTRY(g_ft.get_char_index,  "FT_Get_Char_Index"),
                DL_REQ_ENTRY(g_ft.load_glyph,      "FT_Load_Glyph"),
            };
            if (dl_load_syms(g_ft.lib, kFtSyms, countof(kFtSyms))) {
                g_ft.ok = 1;
            }
        }
    }
    if (g_ft.ok && !g_ft_lib) {
        if (g_ft.init_freetype(&g_ft_lib) != 0) {
            g_ft.ok = 0;
            g_ft_lib = 0;
        }
    }

    static const char *const kNames[OS_FONT_COUNT] = {
        "Roboto-Regular.ttf",
        "Roboto-Bold.ttf",
        "JetBrainsMono-Regular.ttf",
    };
    static const char *const kSysFallbacks[OS_FONT_COUNT] = {
        "DejaVu Sans",
        "DejaVu Sans:bold",
        "DejaVu Sans Mono",
    };

    for (u32 s = 0; s < OS_FONT_COUNT; ++s) {
        const char *candidates[FONT_CANDIDATE_MAX];
        i32 nc = 0;
        char c0[FONT_PATH_CAP];
        char c1[FONT_PATH_CAP];
        char c2[FONT_PATH_CAP];

        cstr_fmt(c0, (isize)sizeof(c0), "assets/fonts/%s", kNames[s]);
        candidates[nc++] = c0;
        if (exe_dir && exe_dir[0]) {
            cstr_fmt(c1, (isize)sizeof(c1), "%s/../assets/fonts/%s", exe_dir, kNames[s]);
            candidates[nc++] = c1;
            cstr_fmt(c2, (isize)sizeof(c2), "%s/assets/fonts/%s", exe_dir, kNames[s]);
            candidates[nc++] = c2;
        }

        b32 loaded = 0;
        for (i32 ci = 0; ci < nc; ++ci) {
            if (g_ft.ok && g_ft_lib &&
                g_ft.new_face(g_ft_lib, candidates[ci], 0, &g_ft_faces[s]) == 0) {
                loaded = 1;
                break;
            }
        }
        /* Only touch fontconfig if a bundled TTF was not found locally */
        if (!loaded && g_ft.ok && g_ft_lib) {
            char c3[FONT_PATH_CAP];
            if (fc_find_font(kSysFallbacks[s], c3, (isize)sizeof(c3))) {
                g_ft.new_face(g_ft_lib, c3, 0, &g_ft_faces[s]);
            }
        }
    }
}

void os_font_shutdown(void) {
    for (i32 i = 0; i < FONT_CACHE_SIZES; ++i) {
        os_font_atlas_free(&g_font_buckets[i].atlas);
        FontSizeBucket z = {0};
        g_font_buckets[i] = z;
    }
    if (g_ft.ok && g_ft.done_face) {
        for (u32 s = 0; s < OS_FONT_COUNT; ++s) {
            if (g_ft_faces[s]) {
                g_ft.done_face(g_ft_faces[s]);
                g_ft_faces[s] = 0;
            }
        }
        for (i32 i = 0; i < g_ft_fallback_count; ++i) {
            if (g_ft_fallbacks[i]) {
                g_ft.done_face(g_ft_fallbacks[i]);
                g_ft_fallbacks[i] = 0;
            }
        }
    }
    g_ft_fallback_count = 0;
    g_ft_fallbacks_loaded = 0;
    if (g_ft.ok && g_ft_lib && g_ft.done_freetype) {
        g_ft.done_freetype(g_ft_lib);
        g_ft_lib = 0;
    }
    g_font_mru = 0;
    g_font_use_tick = 1;
}

static FontSizeBucket *font_get_bucket(OS_FontStyle style, i32 px) {
    if (style >= OS_FONT_COUNT) {
        style = OS_FONT_REGULAR;
    }
    px = i32_clamp(FONT_PX_MIN, px, FONT_PX_MAX);
    if (g_font_mru && g_font_mru->used && g_font_mru->style == style && g_font_mru->px == px) {
        return g_font_mru;
    }
    g_font_use_tick++;

    FontSizeBucket *lru = &g_font_buckets[0];
    for (i32 i = 0; i < FONT_CACHE_SIZES; ++i) {
        FontSizeBucket *b = &g_font_buckets[i];
        if (b->used && b->style == style && b->px == px) {
            b->last_use = g_font_use_tick;
            g_font_mru = b;
            return b;
        }
        if (!b->used) {
            lru = b;
            break;
        }
        if (b->last_use < lru->last_use) {
            lru = b;
        }
    }

    FontSizeBucket *b = lru;
    os_font_atlas_reset(&b->atlas);
    b->style = style;
    b->px = px;
    b->used = 1;
    b->last_use = g_font_use_tick;

    if (g_ft.ok && g_ft_faces[style]) {
        FT_Face face = g_ft_faces[style];
        g_ft.set_pixel_sizes(face, 0, (FT_UInt)px);
        i32 asc = (i32)((face->size->metrics.ascender + FT_FIXED_HALF) >> FT_FIXED_SHIFT);
        i32 desc = (i32)((-face->size->metrics.descender + FT_FIXED_HALF) >> FT_FIXED_SHIFT);
        i32 lh = (i32)((face->size->metrics.height + FT_FIXED_HALF) >> FT_FIXED_SHIFT);
        if (asc <= 0) asc = (px * FONT_ASC_NUM) / FONT_ASC_DEN;
        if (desc <= 0) desc = i32_max(2, px / FONT_ASC_DEN);
        if (lh < asc + desc) lh = asc + desc + 1;
        b->atlas.page.metrics = (OS_FontMetrics){ asc, desc, lh };
    } else {
        b->atlas.page.metrics = (OS_FontMetrics){ (px * FONT_ASC_NUM) / FONT_ASC_DEN, px / FONT_ASC_DEN, px + FONT_FALLBACK_LH_ADD };
    }
    g_font_mru = b;
    return b;
}

OS_FontMetrics os_font_metrics(OS_FontStyle style, i32 px) {
    return font_get_bucket(style, px)->atlas.page.metrics;
}

OS_Glyph os_font_glyph(OS_FontStyle style, i32 px, u32 codepoint) {
    FontSizeBucket *b = font_get_bucket(style, px);
    b32 hit = 0;
    OS_GlyphSlot *s = os_font_atlas_lookup(&b->atlas, codepoint, &hit);
    if (!s) {
        return (OS_Glyph){ 0, 0, 0, 0, 0, px / 2 };
    }
    if (hit) {
        return (OS_Glyph){ s->alpha, s->w, s->h, s->left, s->top, s->advance };
    }

    s->codepoint = codepoint;
    s->valid = 1;
    s->alpha = 0;
    s->w = 0;
    s->h = 0;
    s->left = 0;
    s->top = 0;
    s->advance = (i16)(b->px / 2);

    if (g_ft.ok && g_ft_faces[b->style]) {
        FT_Face face = g_ft_faces[b->style];
        FT_UInt gid = g_ft.get_char_index(face, codepoint);
        if (!gid) {
            font_ensure_fallbacks();
            for (i32 fi = 0; fi < g_ft_fallback_count; ++fi) {
                FT_UInt fgid = g_ft.get_char_index(g_ft_fallbacks[fi], codepoint);
                if (fgid) {
                    face = g_ft_fallbacks[fi];
                    gid = fgid;
                    break;
                }
            }
        }
        if (!gid && codepoint != '?') {
            gid = g_ft.get_char_index(face, '?');
        }
        g_ft.set_pixel_sizes(face, 0, (FT_UInt)b->px);
        if (g_ft.load_glyph(face, gid, FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT) == 0) {
            FT_GlyphSlot gs = face->glyph;
            FT_Bitmap *bmp = &gs->bitmap;
            i32 bw = (i32)bmp->width;
            i32 bh = (i32)bmp->rows;
            i32 adv = (i32)((gs->advance.x + FT_FIXED_HALF) >> FT_FIXED_SHIFT);
            if (adv <= 0 && bw > 0) {
                adv = bw + 1;
            }
            s->advance = (i16)adv;
            s->left = (i16)gs->bitmap_left;
            s->top = (i16)gs->bitmap_top;
            if (bw > 0 && bh > 0 && bw <= GLYPH_MAX_DIM && bh <= GLYPH_MAX_DIM) {
                u32 need = (u32)(bw * bh);
                u8 *dst = os_font_atlas_alloc_glyph(&b->atlas, need);
                if (dst) {
                    i32 pitch = bmp->pitch >= 0 ? bmp->pitch : -bmp->pitch;
                    for (i32 r = 0; r < bh; ++r) {
                        const u8 *src = bmp->buffer + (usize)r * (usize)pitch;
                        for (i32 col = 0; col < bw; ++col) {
                            dst[r * bw + col] = os_font_gamma_078(src[col]);
                        }
                    }
                    s->alpha = dst;
                    s->w = (i16)bw;
                    s->h = (i16)bh;
                }
            }
        }
    }
    return (OS_Glyph){ s->alpha, s->w, s->h, s->left, s->top, s->advance };
}

const OS_FontPage *os_font_page(OS_FontStyle style, i32 px) {
    FontSizeBucket *b = font_get_bucket(style, px);
    return os_font_atlas_ensure_page(&b->atlas, b->style, b->px);
}

i32 os_text_width(OS_FontStyle style, i32 px, Str text) {
    return os_font_atlas_text_width(style, px, text);
}
