#pragma once

/*
 * app/chan_ram_snap.h — RAM Treemap State, Static Oklch Category Palette & Tree Snapshot Builder.
 * Included by app/chan_ram_treemap.c so each file stays well under 1,000 LOC.
 */

#include "app/chan_ram_treemap.h"
#include "base/base_treemap.h"

typedef u8 RamCat;
enum {
    RAM_CAT_ROOT    = 0,
    RAM_CAT_IMAGES  = 1,
    RAM_CAT_TABS    = 2,
    RAM_CAT_CATALOG = 3,
    RAM_CAT_DISPLAY = 4,
    RAM_CAT_APP     = 5,
    RAM_CAT_OS      = 6,
    RAM_CAT_COUNT   = 7,
};

typedef u8 RamAnimKind;
enum {
    RAM_ANIM_NONE = 0,
    RAM_ANIM_MOVE = 1,
    RAM_ANIM_GROW = 2,
};

enum {
    RAM_TM_MAX_NODES       = 512,
    RAM_TM_MAX_TILES       = 512,
    RAM_TM_WORK_CAP        = 512,
    RAM_TM_GHOST_CAP       = 128,
    RAM_TM_IMG_CAP         = 512,
    RAM_TM_FONT_CAP        = 64,
    RAM_TM_CRUMB_CAP       = 12,
    RAM_TM_HIST_CAP        = 32,
    RAM_TM_NAME_CAP        = 64,
    RAM_TM_DETAIL_CAP      = 96,
    RAM_TM_LABEL_CAP       = 96,
    RAM_TM_SUB_CAP         = 48,
    RAM_TM_SZ_CAP          = 32,
    RAM_TM_PATH_CAP        = 128,
    RAM_TM_RIGHT_CAP       = 96,
    RAM_TM_READOUT_CAP     = 256,
    RAM_TM_MAX_DEPTH       = 8,
    RAM_TM_DEPTH_CLAMP     = 5,
    RAM_TM_SUBDEP_CLAMP    = 4,
    RAM_TM_UTF8_CONT_MASK  = 0xC0u,
    RAM_TM_UTF8_CONT_VAL   = 0x80u,
    RAM_TM_ELLIPSIS_BYTES  = 3,
    RAM_TM_ELLIPSIS_RESV   = 4,

    RAM_TM_MIN_W           = 340,
    RAM_TM_MIN_H           = 240,
    RAM_TM_MAX_W_MIN       = 480,
    RAM_TM_MAX_H_MIN       = 320,
    RAM_TM_MARGIN_MIN      = 6,
    RAM_TM_SHADOW_ALPHA    = 64,
    RAM_TM_HDR_MIN_H       = 22,
    RAM_TM_FOOT_MIN_H      = 20,
    RAM_TM_PAD_MIN         = 3,
    RAM_TM_BTN_MIN_H       = 16,
    RAM_TM_BTN_MIN_W       = 24,
    RAM_TM_CLOSE_MIN_W     = 20,
    RAM_TM_GROUP_MIN_W     = 44,
    RAM_TM_OS_MIN_W        = 28,
    RAM_TM_BTN_PAD_MULT    = 3,
    RAM_TM_TILE_PAD_X      = 5,
    RAM_TM_TILE_CLIP_X     = 4,
    RAM_TM_TILE_CLIP_W     = 8,
    RAM_TM_TILE_LBL_PAD    = 10,
    RAM_TM_TILE_HDR_MIN_H  = 12,
    RAM_TM_TILE_TALL_H     = 26,
    RAM_TM_TILE_TOP_Y      = 4,
    RAM_TM_COMPACT_MIN_W   = 5,
    RAM_TM_COMPACT_MIN_H   = 4,
    RAM_TM_EMPTY_PAD       = 12,
    RAM_TM_PCT_ROUND       = 100,
    RAM_TM_KB_BYTES        = 1024,
};

static const f32 kRamTmDefWDp        = 680.0f;
static const f32 kRamTmDefHDp        = 440.0f;
static const f32 kRamTmMaxWDp        = 860.0f;
static const f32 kRamTmMaxHDp        = 580.0f;
static const f32 kRamTmWinWFrac      = 0.75f;
static const f32 kRamTmWinHFrac      = 0.70f;
static const f32 kRamTmMarginDp      = 10.0f;
static const f32 kRamTmShadowDp      = 3.0f;
static const f32 kRamTmHdrHDp        = 28.0f;
static const f32 kRamTmFootHDp       = 24.0f;
static const f32 kRamTmPadDp         = 4.0f;
static const f32 kRamTmOsBtnWDp      = 34.0f;
static const f32 kRamTmGrpBtnWDp     = 54.0f;
static const f32 kRamTmTileHdrDp     = 21.0f;
static const f32 kRamTmTileInsetDp   = 3.0f;
static const f32 kRamTmTileMinSzDp   = 24.0f;
static const f32 kRamTmGutterMin     = 2.0f;
static const f32 kRamTmCompactTabW   = 24.0f;
static const f32 kRamTmCompactTabWF  = 0.45f;
static const f32 kRamTmCompactTabH   = 3.0f;
static const f32 kRamTmCompactTabHF  = 0.35f;
static const f32 kRamTmLabelMinW     = 24.0f;
static const f32 kRamTmDirLblMinH    = 16.0f;
static const f32 kRamTmDirFullMinW   = 120.0f;
static const f32 kRamTmLeafLblMinH   = 22.0f;
static const f32 kRamTmLeafSubMinW   = 58.0f;
static const f32 kRamTmLeafSubMinH   = 40.0f;
static const f32 kRamTmLeafPctMinW   = 110.0f;
static const f32 kRamTmAnimMoveSec   = 0.19f;
static const f32 kRamTmAnimGrowSec   = 0.21f;
static const f32 kRamTmAnimGhostSec  = 0.24f;
static const f32 kRamTmGrowInitScale = 0.82f;
static const f32 kRamTmGhostShrink   = 0.10f;
static const f32 kRamTmAlphaLabelMin = 0.45f;
static const f32 kRamTmHalf          = 0.5f;
static const f64 kRamTmRefreshSec    = 1.0;
static const f64 kRamTmMbDiv         = 1048576.0;
static const f64 kRamTmKbDiv         = 1024.0;
static const f64 kRamTmGbDiv         = 1073741824.0;
static const f64 kRamTmHalfD         = 0.5;

static const f32 kRamCatHue[RAM_CAT_COUNT] = {
    250.0f, /* RAM_CAT_ROOT */
    192.0f, /* RAM_CAT_IMAGES  — Teal / Cyan */
    248.0f, /* RAM_CAT_TABS    — Blue */
    302.0f, /* RAM_CAT_CATALOG — Purple */
     64.0f, /* RAM_CAT_DISPLAY — Amber / Orange */
    148.0f, /* RAM_CAT_APP     — Green */
    250.0f, /* RAM_CAT_OS      — Neutral Slate */
};

typedef struct {
    u64    id;
    RamCat cat;
    b32    is_dir;
    b32    has_used;
    u64    bytes_cap;
    u64    bytes_used;
    char   name[RAM_TM_NAME_CAP];
    char   detail[RAM_TM_DETAIL_CAP];
} RamNodeMeta;

typedef struct {
    u64   id;
    b32   is_dir;
    f32   x, y, w, h;
    Color color;
    char  label[RAM_TM_LABEL_CAP];
} RamOldTile;

typedef struct {
    f32   x, y, w, h;
    Color color;
    f64   start_sec;
    f32   dur_sec;
    char  label[RAM_TM_LABEL_CAP];
} RamGhostTile;

typedef struct {
    RamAnimKind kind;
    f64         start_sec;
    f32         dur_sec;
    f32         fx, fy, fw, fh;
} RamTileAnim;

struct RamTreemapState {
    b32  flat_mode;
    b32  show_os_overhead;
    b32  hide_usage;
    b32  dirty;
    b32  layout_valid;
    f64  last_snapshot_sec;

    u64  zoom_id;
    u64  zoom_chain[RAM_TM_CRUMB_CAP];
    i32  zoom_chain_len;
    u64  zoom_hist[RAM_TM_HIST_CAP];
    i32  zoom_hist_len;
    i32  zoom_hist_idx;
    u64  hover_id;
    u64  selected_id;

    Rect last_canvas;
    i32  last_theme_id;
    b32  last_flat_mode;
    b32  last_show_os;
    u64  last_zoom_id;

    u64  tracked_bytes;
    u64  rss_bytes;
    u64  shared_bytes;
    u64  private_bytes;
    b32  has_os_split;
    f64  root_total_weight;

    TreemapNode nodes[RAM_TM_MAX_NODES];
    RamNodeMeta meta[RAM_TM_MAX_NODES];
    i32         node_count;

    TreemapTile tiles[RAM_TM_MAX_TILES];
    RamTileAnim anims[RAM_TM_MAX_TILES];
    char        labels[RAM_TM_MAX_TILES][RAM_TM_LABEL_CAP];
    char        subs[RAM_TM_MAX_TILES][RAM_TM_SUB_CAP];
    i32         tile_count;

    RamOldTile   old_tiles[RAM_TM_MAX_TILES];
    i32          old_count;
    RamGhostTile ghosts[RAM_TM_GHOST_CAP];
    i32          ghost_count;

    f64              sc_agg[RAM_TM_MAX_NODES];
    i32              sc_visit[RAM_TM_MAX_NODES];
    i32              sc_order[RAM_TM_MAX_NODES];
    TreemapItem      sc_items[RAM_TM_MAX_NODES];
    TreemapRect      sc_rects[RAM_TM_MAX_NODES];
    TreemapWorkFrame sc_work[RAM_TM_WORK_CAP];
};

static inline void ram_fmt_bytes(u64 bytes, char *out, isize cap) {
    if (bytes >= (u64)GB(1)) {
        cstr_fmt(out, cap, "%.2f GB", (f64)bytes / kRamTmGbDiv);
    } else if (bytes >= (u64)MB(1)) {
        cstr_fmt(out, cap, "%.1f MB", (f64)bytes / kRamTmMbDiv);
    } else if (bytes >= (u64)RAM_TM_KB_BYTES) {
        cstr_fmt(out, cap, "%.1f KB", (f64)bytes / kRamTmKbDiv);
    } else {
        cstr_fmt(out, cap, "%llu B", (u64)bytes);
    }
}

static inline void ram_fit_ellipsis(OS_FontStyle st, i32 px, const char *src, i32 max_w,
                                    char *out, isize out_cap) {
    if (!out || out_cap <= 0) return;
    out[0] = 0;
    if (!src || !src[0] || max_w <= 0) return;
    Str s = str_from_cstr(src);
    if (os_text_width(st, px, s) <= max_w) {
        cstr_copy(out, out_cap, s);
        return;
    }
    Str ell = STR("\xe2\x80\xa6");
    i32 ew = os_text_width(st, px, ell);
    if (ew >= max_w) return;
    i32 avail = max_w - ew;
    isize lo = 0;
    isize hi = s.len;
    while (lo < hi) {
        isize mid = (lo + hi + 1) / 2;
        if (os_text_width(st, px, str_slice(s, 0, mid)) <= avail) lo = mid;
        else hi = mid - 1;
    }
    while (lo > 0 && (((u8)s.data[lo] & (u8)RAM_TM_UTF8_CONT_MASK) == (u8)RAM_TM_UTF8_CONT_VAL)) lo--;
    if (lo <= 0) return;
    isize copy_n = isize_min(lo, out_cap - RAM_TM_ELLIPSIS_RESV);
    if (copy_n <= 0) return;
    mem_copy(out, s.data, (usize)copy_n);
    mem_copy(out + copy_n, ell.data, (usize)RAM_TM_ELLIPSIS_BYTES);
    out[copy_n + RAM_TM_ELLIPSIS_BYTES] = 0;
}

static inline u64 ram_id_hash(const char *tag) {
    u64 h = hash64_str(str_from_cstr(tag ? tag : ""));
    return h ? h : 1u;
}

static inline void ram_cat_dir_colors(RamCat cat, i32 depth, b32 is_light,
                                      Color *out_body, Color *out_hdr, Color *out_border) {
    static const f32 kLightBodyL   = 0.945f, kLightBodyDL = 0.018f, kLightBodyC   = 0.022f;
    static const f32 kLightHdrL    = 0.892f, kLightHdrDL  = 0.016f, kLightHdrC    = 0.044f;
    static const f32 kLightBdrL    = 0.735f, kLightBdrDL  = 0.018f, kLightBdrC    = 0.062f;
    static const f32 kDarkBodyL    = 0.240f, kDarkBodyDL  = 0.022f, kDarkBodyC    = 0.036f;
    static const f32 kDarkHdrL     = 0.320f, kDarkHdrDL   = 0.020f, kDarkHdrC     = 0.068f;
    static const f32 kDarkBdrL     = 0.480f, kDarkBdrDL   = 0.015f, kDarkBdrC     = 0.088f;
    static const f32 kOsLightBodyL = 0.925f, kOsLightHdrL = 0.875f, kOsLightBdrL  = 0.725f;
    static const f32 kOsDarkBodyL  = 0.230f, kOsDarkHdrL  = 0.310f, kOsDarkBdrL   = 0.460f;
    static const f32 kOsBodyC      = 0.010f, kOsHdrC      = 0.015f, kOsBdrC       = 0.022f;

    f32 d = (f32)i32_clamp(0, depth, RAM_TM_DEPTH_CLAMP);
    f32 hue = kRamCatHue[cat < RAM_CAT_COUNT ? cat : RAM_CAT_ROOT];
    b32 neutral = (cat == RAM_CAT_OS || cat == RAM_CAT_ROOT);
    f32 bc = neutral ? kOsBodyC : (is_light ? kLightBodyC : kDarkBodyC);
    f32 hc = neutral ? kOsHdrC  : (is_light ? kLightHdrC  : kDarkHdrC);
    f32 rc = neutral ? kOsBdrC  : (is_light ? kLightBdrC  : kDarkBdrC);
    if (is_light) {
        f32 bl = (neutral ? kOsLightBodyL : kLightBodyL) - d * kLightBodyDL;
        f32 hl = (neutral ? kOsLightHdrL  : kLightHdrL)  - d * kLightHdrDL;
        f32 rl = (neutral ? kOsLightBdrL  : kLightBdrL)  - d * kLightBdrDL;
        *out_body   = oklch_deg_to_srgb(bl, bc, hue, RGBA_MAX);
        *out_hdr    = oklch_deg_to_srgb(hl, hc, hue, RGBA_MAX);
        *out_border = oklch_deg_to_srgb(rl, rc, hue, RGBA_MAX);
    } else {
        f32 bl = (neutral ? kOsDarkBodyL : kDarkBodyL) + d * kDarkBodyDL;
        f32 hl = (neutral ? kOsDarkHdrL  : kDarkHdrL)  + d * kDarkHdrDL;
        f32 rl = (neutral ? kOsDarkBdrL  : kDarkBdrL)  + d * kDarkBdrDL;
        *out_body   = oklch_deg_to_srgb(bl, bc, hue, RGBA_MAX);
        *out_hdr    = oklch_deg_to_srgb(hl, hc, hue, RGBA_MAX);
        *out_border = oklch_deg_to_srgb(rl, rc, hue, RGBA_MAX);
    }
}

static inline Color ram_cat_leaf_color(RamCat cat, i32 depth, b32 is_light) {
    static const f32 kLightBaseL = 0.860f, kLightMinL = 0.770f, kLightMaxL = 0.890f, kLightC = 0.082f;
    static const f32 kDarkBaseL  = 0.480f, kDarkMinL  = 0.380f, kDarkMaxL  = 0.540f, kDarkC  = 0.112f;
    static const f32 kStepL      = 0.018f;
    static const f32 kOsLightL   = 0.875f, kOsDarkL   = 0.390f, kOsLightC  = 0.016f, kOsDarkC = 0.022f;

    f32 sd = (f32)i32_clamp(0, depth - 1, RAM_TM_SUBDEP_CLAMP);
    f32 hue = kRamCatHue[cat < RAM_CAT_COUNT ? cat : RAM_CAT_ROOT];
    if (cat == RAM_CAT_OS || cat == RAM_CAT_ROOT) {
        if (is_light) return oklch_deg_to_srgb(kOsLightL - sd * kStepL, kOsLightC, hue, RGBA_MAX);
        return oklch_deg_to_srgb(kOsDarkL - sd * kStepL, kOsDarkC, hue, RGBA_MAX);
    }
    if (is_light) {
        return oklch_deg_to_srgb(f32_clamp(kLightMinL, kLightBaseL - sd * kStepL, kLightMaxL),
                                 kLightC, hue, RGBA_MAX);
    }
    return oklch_deg_to_srgb(f32_clamp(kDarkMinL, kDarkBaseL - sd * kStepL, kDarkMaxL),
                             kDarkC, hue, RGBA_MAX);
}

static inline i32 ram_tm_add_node(RamTreemapState *st, i32 parent, const char *path_key,
                                  RamCat cat, b32 is_dir, u64 bytes_cap, b32 has_used, u64 bytes_used,
                                  const char *name, const char *detail) {
    if (st->node_count >= RAM_TM_MAX_NODES) return IDX_NONE;
    if (!is_dir && bytes_cap == 0) return IDX_NONE;
    i32 idx = st->node_count++;
    u64 id = ram_id_hash(path_key);

    TreemapNode *n = &st->nodes[idx];
    n->id = id;
    n->parent = parent;
    n->first_child = IDX_NONE;
    n->next_sibling = IDX_NONE;
    n->is_dir = is_dir;
    n->self_weight = is_dir ? 0.0 : (f64)bytes_cap;

    if (parent >= 0 && parent < idx) {
        if (st->nodes[parent].first_child < 0) {
            st->nodes[parent].first_child = idx;
        } else {
            i32 sib = st->nodes[parent].first_child;
            while (st->nodes[sib].next_sibling >= 0) sib = st->nodes[sib].next_sibling;
            st->nodes[sib].next_sibling = idx;
        }
    }

    RamNodeMeta *m = &st->meta[idx];
    mem_zero(m, sizeof(*m));
    m->id = id;
    m->cat = cat;
    m->is_dir = is_dir;
    m->has_used = has_used;
    m->bytes_cap = bytes_cap;
    m->bytes_used = has_used ? (bytes_used <= bytes_cap ? bytes_used : bytes_cap) : bytes_cap;
    cstr_copy_cstr(m->name, RAM_TM_NAME_CAP, name ? name : "");
    cstr_copy_cstr(m->detail, RAM_TM_DETAIL_CAP, detail ? detail : "");
    return idx;
}

static inline const char *ram_font_style_name(OS_FontStyle s) {
    if (s == OS_FONT_BOLD) return "Bold";
    if (s == OS_FONT_MONO) return "Mono";
    return "Regular";
}

static inline void ram_tm_build_images(RamTreemapState *st, const AppState *app, i32 root, u64 *tracked) {
    ArenaTemp scratch = scratch_begin(0, 0);
    ChanImgRamItem *imgs = arena_push_raw(scratch.arena, ChanImgRamItem, RAM_TM_IMG_CAP);
    u64 retired_bytes = 0;
    isize img_n = chan_image_ram_snapshot(imgs, RAM_TM_IMG_CAP, &retired_bytes);
    isize copy_n = isize_min(img_n, (isize)RAM_TM_IMG_CAP);
    usize scaled_bytes = app->img_scale_cache.used_bytes;
    if (copy_n <= 0 && retired_bytes == 0 && scaled_bytes == 0) {
        scratch_end(scratch);
        return;
    }

    i32 g_img = ram_tm_add_node(st, root, "cat:images", RAM_CAT_IMAGES, 1, 0, 0, 0, "Image Cache", 0);
    i32 g_thumbs = IDX_NONE;
    i32 g_full = IDX_NONE;
    for (isize i = 0; i < copy_n; ++i) {
        const ChanImgRamItem *it = &imgs[i];
        if (it->mem_bytes == 0) continue;
        i32 grp = IDX_NONE;
        if (it->is_thumb) {
            if (g_thumbs < 0) {
                g_thumbs = ram_tm_add_node(st, g_img, "cat:images/thumbs", RAM_CAT_IMAGES, 1, 0, 0, 0,
                                           "Thumbnails", 0);
            }
            grp = g_thumbs;
        } else {
            if (g_full < 0) {
                g_full = ram_tm_add_node(st, g_img, "cat:images/full", RAM_CAT_IMAGES, 1, 0, 0, 0,
                                         "Full Images & GIFs", 0);
            }
            grp = g_full;
        }
        char key[RAM_TM_NAME_CAP], lbl[RAM_TM_NAME_CAP], det[RAM_TM_DETAIL_CAP];
        cstr_fmt(key, (isize)sizeof(key), "img:%c:%llx", it->is_thumb ? 't' : 'f', (u64)it->key_hash);
        if (it->label[0]) cstr_copy_cstr(lbl, (isize)sizeof(lbl), it->label);
        else cstr_fmt(lbl, (isize)sizeof(lbl), "img_%llx", (u64)it->key_hash);
        if (it->frame_count > 1) {
            cstr_fmt(det, (isize)sizeof(det), "%dx%d \xc2\xb7 %d frames", it->w, it->h, it->frame_count);
        } else {
            cstr_fmt(det, (isize)sizeof(det), "%dx%d", it->w, it->h);
        }
        if (ram_tm_add_node(st, grp, key, RAM_CAT_IMAGES, 0, it->mem_bytes, 0, 0, lbl, det) >= 0) {
            *tracked += it->mem_bytes;
        }
    }
    if (scaled_bytes > 0) {
        i32 g_sc = ram_tm_add_node(st, g_img, "cat:images/scaled", RAM_CAT_IMAGES, 1, 0, 0, 0,
                                   "Scaled Blit Cache", 0);
        for (i32 i = 0; i < IMG_CACHE_CAP; ++i) {
            const ImgScaleCacheEntry *e = &app->img_scale_cache.entries[i];
            if (!e->valid || !e->pixels || e->bytes == 0) continue;
            char key[RAM_TM_NAME_CAP], lbl[RAM_TM_NAME_CAP], det[RAM_TM_DETAIL_CAP];
            cstr_fmt(key, (isize)sizeof(key), "scaled:%llx:%dx%d", (u64)e->sig, e->dw, e->dh);
            cstr_fmt(lbl, (isize)sizeof(lbl), "%dx%d scaled", e->dw, e->dh);
            cstr_fmt(det, (isize)sizeof(det), "from %dx%d", e->sw, e->sh);
            if (ram_tm_add_node(st, g_sc, key, RAM_CAT_IMAGES, 0, (u64)e->bytes, 0, 0, lbl, det) >= 0) {
                *tracked += (u64)e->bytes;
            }
        }
    }
    if (retired_bytes > 0) {
        if (ram_tm_add_node(st, g_img, "cat:images/retired", RAM_CAT_IMAGES, 0, retired_bytes, 0, 0,
                            "Retired Queue", "Pending free") >= 0) {
            *tracked += retired_bytes;
        }
    }
    scratch_end(scratch);
}

static inline void ram_tm_build_tabs(RamTreemapState *st, const AppState *app, i32 root, u64 *tracked) {
    i32 g_tabs = ram_tm_add_node(st, root, "cat:tabs", RAM_CAT_TABS, 1, 0, 0, 0, "Tabs & Threads", 0);
    for (i32 i = 0; i < app->tab_count; ++i) {
        const BrowserTab *t = &app->tabs[i];
        u64 a_cap = (u64)isize_max(0, arena_capacity(&t->thread.arena));
        u64 a_used = (u64)isize_max(0, arena_used(&t->thread.arena));
        u64 ph_bytes = (t->post_heights && t->post_heights_cap > 0)
                           ? (u64)t->post_heights_cap * (u64)sizeof(i32) : 0;
        if (a_cap == 0 && ph_bytes == 0) continue;

        const HistoryEntry *he = tab_cur_entry_c(t);
        char tkey[RAM_TM_NAME_CAP], tname[RAM_TM_NAME_CAP];
        cstr_fmt(tkey, (isize)sizeof(tkey), "tab:%llu", (u64)t->tab_id);
        if (t->has_thread && t->thread.board[0]) {
            if (he && he->title[0]) cstr_fmt(tname, (isize)sizeof(tname), "/%s/ %s", t->thread.board, he->title);
            else cstr_fmt(tname, (isize)sizeof(tname), "/%s/ #%lld", t->thread.board, (i64)t->thread.op_no);
        } else if (he && he->board[0]) {
            cstr_fmt(tname, (isize)sizeof(tname), "Tab %d (/%s/)", i + 1, he->board);
        } else {
            cstr_fmt(tname, (isize)sizeof(tname), "Tab %d", i + 1);
        }

        if (a_cap > 0 && ph_bytes > 0) {
            i32 g_t = ram_tm_add_node(st, g_tabs, tkey, RAM_CAT_TABS, 1, 0, 0, 0, tname, 0);
            char akey[RAM_TM_NAME_CAP], pkey[RAM_TM_NAME_CAP], det[RAM_TM_DETAIL_CAP];
            cstr_fmt(akey, (isize)sizeof(akey), "%s/arena", tkey);
            cstr_fmt(pkey, (isize)sizeof(pkey), "%s/heights", tkey);
            cstr_fmt(det, (isize)sizeof(det), "%lld posts", (i64)t->thread.post_count);
            if (ram_tm_add_node(st, g_t, akey, RAM_CAT_TABS, 0, a_cap, 1, a_used, "Thread Arena", det) >= 0) {
                *tracked += a_cap;
            }
            if (ram_tm_add_node(st, g_t, pkey, RAM_CAT_TABS, 0, ph_bytes, 0, 0, "Layout Cache", det) >= 0) {
                *tracked += ph_bytes;
            }
        } else if (a_cap > 0) {
            char det[RAM_TM_DETAIL_CAP];
            cstr_fmt(det, (isize)sizeof(det), "%lld posts", (i64)t->thread.post_count);
            if (ram_tm_add_node(st, g_tabs, tkey, RAM_CAT_TABS, 0, a_cap, 1, a_used, tname, det) >= 0) {
                *tracked += a_cap;
            }
        } else if (ph_bytes > 0) {
            if (ram_tm_add_node(st, g_tabs, tkey, RAM_CAT_TABS, 0, ph_bytes, 0, 0, tname, "Layout Cache") >= 0) {
                *tracked += ph_bytes;
            }
        }
    }

    i32 g_pref = IDX_NONE;
    for (i32 i = 0; i < MAX_PREF_THREADS; ++i) {
        const PrefThreadSlot *ps = &app->pref_threads[i];
        if (ps->state != PREF_SLOT_READY) continue;
        u64 a_cap = (u64)isize_max(0, arena_capacity(&ps->thread.arena));
        u64 a_used = (u64)isize_max(0, arena_used(&ps->thread.arena));
        if (a_cap == 0) continue;
        if (g_pref < 0) {
            g_pref = ram_tm_add_node(st, g_tabs, "cat:tabs/pref", RAM_CAT_TABS, 1, 0, 0, 0,
                                     "Prefetched Threads", 0);
        }
        char pkey[RAM_TM_NAME_CAP], pname[RAM_TM_NAME_CAP], det[RAM_TM_DETAIL_CAP];
        cstr_fmt(pkey, (isize)sizeof(pkey), "pref:%s:%lld", ps->board, (i64)ps->thread_no);
        cstr_fmt(pname, (isize)sizeof(pname), "/%s/ #%lld", ps->board, (i64)ps->thread_no);
        cstr_fmt(det, (isize)sizeof(det), "%lld posts (prefetched)", (i64)ps->thread.post_count);
        if (ram_tm_add_node(st, g_pref, pkey, RAM_CAT_TABS, 0, a_cap, 1, a_used, pname, det) >= 0) {
            *tracked += a_cap;
        }
    }
}

static inline void ram_tm_build_catalogs(RamTreemapState *st, const AppState *app, i32 root, u64 *tracked) {
    i32 g_cat = ram_tm_add_node(st, root, "cat:catalogs", RAM_CAT_CATALOG, 1, 0, 0, 0,
                                "Catalogs & Boards", 0);
    for (i32 i = 0; i < app->catalog_count; ++i) {
        const CatalogData *cd = &app->catalogs[i];
        u64 a_cap = (u64)isize_max(0, arena_capacity(&cd->arena));
        u64 a_used = (u64)isize_max(0, arena_used(&cd->arena));
        if (a_cap == 0) continue;
        char key[RAM_TM_NAME_CAP], lbl[RAM_TM_NAME_CAP], det[RAM_TM_DETAIL_CAP];
        cstr_fmt(key, (isize)sizeof(key), "catalog:%s", cd->board);
        cstr_fmt(lbl, (isize)sizeof(lbl), "/%s/ Catalog", cd->board);
        cstr_fmt(det, (isize)sizeof(det), "%lld threads", (i64)cd->thread_count);
        if (ram_tm_add_node(st, g_cat, key, RAM_CAT_CATALOG, 0, a_cap, 1, a_used, lbl, det) >= 0) {
            *tracked += a_cap;
        }
    }
    u64 b_cap = (u64)isize_max(0, arena_capacity(&app->boards_arena));
    u64 b_used = (u64)isize_max(0, arena_used(&app->boards_arena));
    if (b_cap > 0) {
        char det[RAM_TM_DETAIL_CAP];
        cstr_fmt(det, (isize)sizeof(det), "%lld boards", (i64)app->board_count);
        if (ram_tm_add_node(st, g_cat, "catalog:boards", RAM_CAT_CATALOG, 0, b_cap, 1, b_used,
                            "Boards List", det) >= 0) {
            *tracked += b_cap;
        }
    }
}

static inline void ram_tm_build_display_and_app(RamTreemapState *st, const AppState *app,
                                                i32 root, u64 *tracked) {
    i32 g_disp = ram_tm_add_node(st, root, "cat:display", RAM_CAT_DISPLAY, 1, 0, 0, 0,
                                 "Display & Fonts", 0);
    i32 fb_n = 0, fb_w = 0, fb_h = 0;
    u64 fb_bytes = os_window_fb_bytes(&fb_n, &fb_w, &fb_h);
    if (fb_bytes > 0) {
        char det[RAM_TM_DETAIL_CAP];
        cstr_fmt(det, (isize)sizeof(det), "%dx %dx%d XRGB", fb_n, fb_w, fb_h);
        if (ram_tm_add_node(st, g_disp, "disp:fb", RAM_CAT_DISPLAY, 0, fb_bytes, 0, 0,
                            "Framebuffers", det) >= 0) {
            *tracked += fb_bytes;
        }
    }

    OS_FontAtlasStat fstats[RAM_TM_FONT_CAP];
    isize fn = isize_min(os_font_atlas_stats(fstats, RAM_TM_FONT_CAP), (isize)RAM_TM_FONT_CAP);
    if (fn > 0) {
        i32 g_fonts = ram_tm_add_node(st, g_disp, "disp:fonts", RAM_CAT_DISPLAY, 1, 0, 0, 0,
                                      "Font Atlases", 0);
        for (isize i = 0; i < fn; ++i) {
            char key[RAM_TM_NAME_CAP], lbl[RAM_TM_NAME_CAP];
            cstr_fmt(key, (isize)sizeof(key), "font:%u:%d", (u32)fstats[i].style, fstats[i].px);
            cstr_fmt(lbl, (isize)sizeof(lbl), "%s %dpx", ram_font_style_name(fstats[i].style), fstats[i].px);
            if (ram_tm_add_node(st, g_fonts, key, RAM_CAT_DISPLAY, 0, fstats[i].bytes_cap,
                                1, fstats[i].bytes_used, lbl, "Glyph slab atlas") >= 0) {
                *tracked += fstats[i].bytes_cap;
            }
        }
    }
    u64 fl_cap = (u64)isize_max(0, arena_capacity(&app->font_list_arena));
    u64 fl_used = (u64)isize_max(0, arena_used(&app->font_list_arena));
    if (fl_cap > 0) {
        char det[RAM_TM_DETAIL_CAP];
        cstr_fmt(det, (isize)sizeof(det), "%lld families", (i64)app->font_family_count);
        if (ram_tm_add_node(st, g_disp, "disp:fontlist", RAM_CAT_DISPLAY, 0, fl_cap, 1, fl_used,
                            "Font Families", det) >= 0) {
            *tracked += fl_cap;
        }
    }

    i32 g_app = ram_tm_add_node(st, root, "cat:app", RAM_CAT_APP, 1, 0, 0, 0, "App & Scratch", 0);
    u64 state_bytes = (u64)sizeof(AppState);
    if (ram_tm_add_node(st, g_app, "app:state", RAM_CAT_APP, 0, state_bytes, 0, 0,
                        "AppState", "Core UI state") >= 0) {
        *tracked += state_bytes;
    }
    u64 fr_cap = (u64)isize_max(0, arena_capacity(&app->frame));
    u64 fr_used = (u64)isize_max(0, arena_used(&app->frame));
    if (fr_cap > 0) {
        if (ram_tm_add_node(st, g_app, "app:frame", RAM_CAT_APP, 0, fr_cap, 1, fr_used,
                            "Frame Arena", "Per-frame layout") >= 0) {
            *tracked += fr_cap;
        }
    }
    Arena *sc_pool = os_scratch_pool();
    if (sc_pool) {
        u64 sc_cap = 0, sc_used = 0;
        for (i32 i = 0; i < BASE_SCRATCH_COUNT; ++i) {
            sc_cap += (u64)isize_max(0, arena_capacity(&sc_pool[i]));
            sc_used += (u64)isize_max(0, arena_used(&sc_pool[i]));
        }
        if (sc_cap > 0) {
            if (ram_tm_add_node(st, g_app, "app:scratch", RAM_CAT_APP, 0, sc_cap, 1, sc_used,
                                "Scratch Arenas", "TLS scratch pool") >= 0) {
                *tracked += sc_cap;
            }
        }
    }
    i32 vid_n = 0;
    u64 vid_bytes = os_video_ram_bytes(&vid_n);
    if (vid_bytes > 0) {
        char det[RAM_TM_DETAIL_CAP];
        cstr_fmt(det, (isize)sizeof(det), "%d active", vid_n);
        if (ram_tm_add_node(st, g_app, "app:video", RAM_CAT_APP, 0, vid_bytes, 0, 0,
                            "Video Buffers", det) >= 0) {
            *tracked += vid_bytes;
        }
    }
    u64 tm_bytes = (u64)sizeof(RamTreemapState);
    if (ram_tm_add_node(st, g_app, "app:treemap", RAM_CAT_APP, 0, tm_bytes, 0, 0,
                        "RAM Treemap", "This overlay") >= 0) {
        *tracked += tm_bytes;
    }
}

static inline void ram_tm_build_os_overhead(RamTreemapState *st, i32 root, u64 tracked) {
    if (!st->show_os_overhead || st->rss_bytes == 0) return;
    if (st->has_os_split) {
        u64 priv_unattr = st->private_bytes > tracked ? (st->private_bytes - tracked) : 0;
        u64 shared = st->shared_bytes;
        if (shared == 0 && priv_unattr == 0) return;
        i32 g_os = ram_tm_add_node(st, root, "cat:os", RAM_CAT_OS, 1, 0, 0, 0, "OS / Overhead", 0);
        if (shared > 0) {
            ram_tm_add_node(st, g_os, "os:shared", RAM_CAT_OS, 0, shared, 0, 0,
                            "Shared Libs", "Mapped shared pages");
        }
        if (priv_unattr > 0) {
            ram_tm_add_node(st, g_os, "os:private", RAM_CAT_OS, 0, priv_unattr, 0, 0,
                            "Private Unattributed", "Heap, stacks, runtime");
        }
    } else if (st->rss_bytes > tracked) {
        u64 unattr = st->rss_bytes - tracked;
        i32 g_os = ram_tm_add_node(st, root, "cat:os", RAM_CAT_OS, 1, 0, 0, 0, "OS / Overhead", 0);
        ram_tm_add_node(st, g_os, "os:unattr", RAM_CAT_OS, 0, unattr, 0, 0,
                        "Unattributed RSS", "Libs, heap, stacks");
    }
}

static inline void ram_tm_snapshot(RamTreemapState *st, AppState *app, f64 now_sec) {
    st->node_count = 0;
    st->tracked_bytes = 0;

    OS_MemInfo mi = {0};
    if (os_mem_info(&mi) && mi.rss_bytes > 0) {
        st->rss_bytes = mi.rss_bytes;
        st->private_bytes = mi.private_bytes;
        st->shared_bytes = mi.shared_bytes;
        st->has_os_split = mi.has_split;
        app->rss_mb = (f64)mi.rss_bytes / kRamTmMbDiv;
        app->last_rss_check_t = now_sec;
    } else {
        f64 mb = os_rss_mb();
        st->rss_bytes = (mb > 0.0) ? (u64)(mb * kRamTmMbDiv) : 0;
        st->private_bytes = 0;
        st->shared_bytes = 0;
        st->has_os_split = 0;
        if (mb > 0.0) app->rss_mb = mb;
    }

    i32 root = ram_tm_add_node(st, IDX_NONE, "ram:root", RAM_CAT_ROOT, 1, 0, 0, 0, "RAM", 0);
    if (root < 0) return;

    u64 tracked = 0;
    ram_tm_build_images(st, app, root, &tracked);
    ram_tm_build_tabs(st, app, root, &tracked);
    ram_tm_build_catalogs(st, app, root, &tracked);
    ram_tm_build_display_and_app(st, app, root, &tracked);
    st->tracked_bytes = tracked;
    ram_tm_build_os_overhead(st, root, tracked);

    st->last_snapshot_sec = now_sec;
    st->dirty = 0;
}
