#pragma once

/*
 * base/base_treemap.h — Freestanding Oklab/Oklch Color Math & Iterative Squarified
 * Hierarchical Treemap Layout (Zero libc, zero allocations, zero app-domain types).
 *
 * Adapted from FastC's oklab.h & treemap.h to integrate cleanly with base/base_draw.h.
 */

#include "base/base_draw.h"

/* ============================================================================
 * 1. Freestanding Oklab / Oklch Color Math
 * ============================================================================ */

typedef struct {
    f32 L;
    f32 a;
    f32 b;
} Oklab;

enum {
    OKLAB_F32_EXP_SHIFT    = 23,
    OKLAB_F32_EXP_MASK     = 0xFFu,
    OKLAB_F32_EXP_BIAS     = 127,
    OKLAB_F32_MANT_MASK    = 0x007FFFFFu,
    OKLAB_F32_ONE_BITS     = 0x3F800000u,
    OKLAB_CBRT_MAGIC       = 0x2A514067u,
    OKLAB_CBRT_DIV         = 3u,
    OKLAB_EXP_MIN_I        = -126,
    OKLAB_EXP_MAX_I        = 127,
    TREEMAP_MAX_DEPTH      = 32,
};

static inline u32 oklab__f2u(f32 x) {
    union { f32 f; u32 u; } v;
    v.f = x;
    return v.u;
}

static inline f32 oklab__u2f(u32 u) {
    union { f32 f; u32 u; } v;
    v.u = u;
    return v.f;
}

static inline f32 oklab__cbrtf(f32 x) {
    static const f32 kTwo   = 2.0f;
    static const f32 kThird = 0.33333334f;
    if (x == 0.0f) return 0.0f;
    f32 sign = x < 0.0f ? -1.0f : 1.0f;
    f32 ax = x < 0.0f ? -x : x;
    u32 u = oklab__f2u(ax);
    f32 y = oklab__u2f(u / OKLAB_CBRT_DIV + OKLAB_CBRT_MAGIC);
    y = (kTwo * y + ax / (y * y)) * kThird;
    y = (kTwo * y + ax / (y * y)) * kThird;
    y = (kTwo * y + ax / (y * y)) * kThird;
    return sign * y;
}

static inline f32 oklab__log2f(f32 x) {
    static const f32 kTwo     = 2.0f;
    static const f32 kSqrt2   = 1.41421356f;
    static const f32 kC3      = 0.33333334f;
    static const f32 kC5      = 0.20000000f;
    static const f32 kC7      = 0.14285715f;
    static const f32 kInvLn2  = 1.44269504f;
    static const f32 kHalf    = 0.5f;
    static const f32 kMinOut  = -126.0f;
    if (x <= 0.0f) return kMinOut;
    u32 u = oklab__f2u(x);
    i32 e = (i32)((u >> OKLAB_F32_EXP_SHIFT) & OKLAB_F32_EXP_MASK) - OKLAB_F32_EXP_BIAS;
    f32 m = oklab__u2f((u & OKLAB_F32_MANT_MASK) | OKLAB_F32_ONE_BITS);
    if (m > kSqrt2) {
        m *= kHalf;
        e++;
    }
    f32 f = (m - 1.0f) / (m + 1.0f);
    f32 f2 = f * f;
    f32 ln_m = kTwo * f * (1.0f + f2 * (kC3 + f2 * (kC5 + f2 * kC7)));
    return (f32)e + ln_m * kInvLn2;
}

static inline f32 oklab__exp2f(f32 x) {
    static const f32 kMinX = -126.0f;
    static const f32 kMaxX = 127.0f;
    static const f32 kP1   = 0.69314718f;
    static const f32 kP2   = 0.24022651f;
    static const f32 kP3   = 0.05550411f;
    static const f32 kP4   = 0.00961813f;
    static const f32 kP5   = 0.00133336f;
    if (x < kMinX) return 0.0f;
    if (x > kMaxX) x = kMaxX;
    i32 i = (i32)x;
    if ((f32)i > x) i--;
    f32 f = x - (f32)i;
    f32 p = 1.0f + f * (kP1 + f * (kP2 + f * (kP3 + f * (kP4 + f * kP5))));
    u32 scale = (u32)(i + OKLAB_F32_EXP_BIAS) << OKLAB_F32_EXP_SHIFT;
    return p * oklab__u2f(scale);
}

static inline f32 oklab__powf(f32 base, f32 exp) {
    if (base <= 0.0f) return 0.0f;
    return oklab__exp2f(exp * oklab__log2f(base));
}

static inline void oklab__sincos(f32 rad, f32 *out_sin, f32 *out_cos) {
    static const f32 kPi     = 3.14159265358979323846f;
    static const f32 kTwoPi  = 6.28318530717958647692f;
    static const f32 kHalfPi = 1.57079632679489661923f;
    static const f32 kS3     = -0.16666667f;
    static const f32 kS5     =  0.00833333f;
    static const f32 kS7     = -0.00019841f;
    i32 turns = (i32)(rad / kTwoPi);
    rad -= (f32)turns * kTwoPi;
    while (rad >  kPi) rad -= kTwoPi;
    while (rad < -kPi) rad += kTwoPi;

    f32 s_rad = rad;
    if (s_rad >  kHalfPi) s_rad =  kPi - s_rad;
    if (s_rad < -kHalfPi) s_rad = -kPi - s_rad;
    f32 s2 = s_rad * s_rad;
    *out_sin = s_rad * (1.0f + s2 * (kS3 + s2 * (kS5 + s2 * kS7)));

    f32 c_rad = rad + kHalfPi;
    if (c_rad >  kPi) c_rad -= kTwoPi;
    if (c_rad >  kHalfPi) c_rad =  kPi - c_rad;
    if (c_rad < -kHalfPi) c_rad = -kPi - c_rad;
    f32 c2 = c_rad * c_rad;
    *out_cos = c_rad * (1.0f + c2 * (kS3 + c2 * (kS5 + c2 * kS7)));
}

static inline f32 oklab__srgb_to_lin(f32 c) {
    static const f32 kThresh = 0.04045f;
    static const f32 kInv12  = 0.07739938f;
    static const f32 kOff    = 0.055f;
    static const f32 kInv105 = 0.94786730f;
    static const f32 kGamma  = 2.4f;
    if (c <= kThresh) return c * kInv12;
    return oklab__powf((c + kOff) * kInv105, kGamma);
}

static inline f32 oklab__lin_to_srgb(f32 c) {
    static const f32 kThresh   = 0.0031308f;
    static const f32 kSlope    = 12.92f;
    static const f32 kScale    = 1.055f;
    static const f32 kOff      = 0.055f;
    static const f32 kInvGamma = 0.41666666f;
    if (c <= 0.0f) return 0.0f;
    if (c >= 1.0f) return 1.0f;
    if (c <= kThresh) return kSlope * c;
    return kScale * oklab__powf(c, kInvGamma) - kOff;
}

static inline u8 oklab__to_u8(f32 v) {
    static const f32 kMaxU8 = 255.0f;
    static const f32 kHalf  = 0.5f;
    f32 s = oklab__lin_to_srgb(v) * kMaxU8 + kHalf;
    if (s < 0.0f) return 0;
    if (s > kMaxU8) return (u8)RGBA_MAX;
    return (u8)s;
}

static inline Oklab oklab_from_srgb(Color c) {
    static const f32 kInv255 = 0.0039215686f;
    static const f32 kLR = 0.4122214708f, kLG = 0.5363325363f, kLB = 0.0514459929f;
    static const f32 kMR = 0.2119034982f, kMG = 0.6806995451f, kMB = 0.1073969566f;
    static const f32 kSR = 0.0883024619f, kSG = 0.2817188376f, kSB = 0.6299787005f;
    static const f32 kAL = 0.2104542553f, kAM = 0.7936177850f, kAS = -0.0040720468f;
    static const f32 kBL = 1.9779984951f, kBM = -2.4285922050f, kBS = 0.4505937099f;
    static const f32 kCL = 0.0259040371f, kCM = 0.7827717662f, kCS = -0.8086757660f;
    f32 lr = oklab__srgb_to_lin((f32)c.r * kInv255);
    f32 lg = oklab__srgb_to_lin((f32)c.g * kInv255);
    f32 lb = oklab__srgb_to_lin((f32)c.b * kInv255);
    f32 l = oklab__cbrtf(kLR * lr + kLG * lg + kLB * lb);
    f32 m = oklab__cbrtf(kMR * lr + kMG * lg + kMB * lb);
    f32 s = oklab__cbrtf(kSR * lr + kSG * lg + kSB * lb);
    return (Oklab){
        .L = kAL * l + kAM * m + kAS * s,
        .a = kBL * l + kBM * m + kBS * s,
        .b = kCL * l + kCM * m + kCS * s,
    };
}

static inline Color oklab_to_srgb(Oklab lab, u8 alpha) {
    static const f32 kLa =  0.3963377774f, kLb =  0.2158037573f;
    static const f32 kMa = -0.1055613458f, kMb = -0.0638541728f;
    static const f32 kSa = -0.0894841775f, kSb = -1.2914855480f;
    static const f32 kRL =  4.0767416621f, kRM = -3.3077115913f, kRS =  0.2309699292f;
    static const f32 kGL = -1.2684380046f, kGM =  2.6097574011f, kGS = -0.3413193965f;
    static const f32 kBL = -0.0041960863f, kBM = -0.7034186147f, kBS =  1.7076147010f;
    f32 l_ = lab.L + kLa * lab.a + kLb * lab.b;
    f32 m_ = lab.L + kMa * lab.a + kMb * lab.b;
    f32 s_ = lab.L + kSa * lab.a + kSb * lab.b;
    f32 l = l_ * l_ * l_;
    f32 m = m_ * m_ * m_;
    f32 s = s_ * s_ * s_;
    f32 lr = kRL * l + kRM * m + kRS * s;
    f32 lg = kGL * l + kGM * m + kGS * s;
    f32 lb = kBL * l + kBM * m + kBS * s;
    return rgba(oklab__to_u8(lr), oklab__to_u8(lg), oklab__to_u8(lb), alpha);
}

static inline Color oklab_lerp(Color c0, Color c1, f32 t) {
    static const f32 kHalf = 0.5f;
    if (t <= 0.0f) return c0;
    if (t >= 1.0f) return c1;
    Oklab a = oklab_from_srgb(c0);
    Oklab b = oklab_from_srgb(c1);
    Oklab m = {
        .L = a.L + (b.L - a.L) * t,
        .a = a.a + (b.a - a.a) * t,
        .b = a.b + (b.b - a.b) * t,
    };
    u8 alpha = (u8)((f32)c0.a + ((f32)c1.a - (f32)c0.a) * t + kHalf);
    return oklab_to_srgb(m, alpha);
}

static inline Color oklab_adjust(Color c, f32 delta_L, f32 chroma_scale) {
    Oklab lab = oklab_from_srgb(c);
    lab.L = f32_clamp(0.0f, lab.L + delta_L, 1.0f);
    lab.a *= chroma_scale;
    lab.b *= chroma_scale;
    return oklab_to_srgb(lab, c.a);
}

static inline Color oklch_deg_to_srgb(f32 L, f32 C, f32 hue_deg, u8 alpha) {
    static const f32 kDegToRad = 0.017453292519943295f;
    f32 sh = 0.0f;
    f32 ch = 1.0f;
    oklab__sincos(hue_deg * kDegToRad, &sh, &ch);
    Oklab lab = { .L = L, .a = C * ch, .b = C * sh };
    return oklab_to_srgb(lab, alpha);
}

/* ============================================================================
 * 2. Pure Iterative Squarified Hierarchical Treemap Layout
 * ============================================================================ */

typedef struct {
    u64 id;
    f64 weight;
} TreemapItem;

typedef struct {
    u64 id;
    f32 x;
    f32 y;
    f32 w;
    f32 h;
} TreemapRect;

typedef struct {
    u64 id;
    i32 parent;       /* -1 for root */
    i32 first_child;  /* -1 if none */
    i32 next_sibling; /* -1 if none */
    b32 is_dir;
    f64 self_weight;
} TreemapNode;

typedef struct {
    u64 id;
    i32 node_index;
    i32 depth;
    b32 is_dir;
    f64 weight;
    f32 x;
    f32 y;
    f32 w;
    f32 h;
    f32 header_h;
} TreemapTile;

typedef struct {
    f32       header_h;
    f32       inset;
    f32       min_size;
    i32       max_depth;
    b32       flat_files;
    const u8 *hidden;
} TreemapConfig;

typedef struct {
    i32 node_index;
    i32 depth;
    f32 x;
    f32 y;
    f32 w;
    f32 h;
} TreemapWorkFrame;

typedef struct {
    f64              *agg_weights;   /* capacity >= node_count */
    i32              *visit_order;   /* capacity >= node_count */
    i32              *order_scratch; /* capacity >= node_count */
    TreemapItem      *items;         /* capacity >= node_count */
    TreemapRect      *rects;         /* capacity >= node_count */
    TreemapWorkFrame *work;          /* capacity >= work_cap */
    i32               work_cap;
} TreemapTreeScratch;

static inline b32 treemap__valid_weight(f64 w) {
    return (w > 0.0) && (w == w) && ((w - w) == 0.0);
}

static inline b32 treemap__before(const TreemapItem *items, i32 a, i32 b) {
    f64 wa = items[a].weight;
    f64 wb = items[b].weight;
    if (wa != wb) return wa > wb;
    return items[a].id < items[b].id;
}

static inline void treemap__sift_down(const TreemapItem *items, i32 *idx, i32 root, i32 limit) {
    for (;;) {
        i32 child = root * 2 + 1;
        if (child >= limit) break;
        if (child + 1 < limit && treemap__before(items, idx[child], idx[child + 1])) child++;
        if (treemap__before(items, idx[root], idx[child])) {
            i32 tmp = idx[root];
            idx[root] = idx[child];
            idx[child] = tmp;
            root = child;
        } else {
            break;
        }
    }
}

static inline void treemap__sort_indices(const TreemapItem *items, i32 *idx, i32 n) {
    for (i32 start = (n / 2) - 1; start >= 0; --start) {
        treemap__sift_down(items, idx, start, n);
    }
    for (i32 end = n - 1; end > 0; --end) {
        i32 tmp = idx[0];
        idx[0] = idx[end];
        idx[end] = tmp;
        treemap__sift_down(items, idx, 0, end);
    }
}

static inline f64 treemap__worst_aspect(f64 row_sum, f64 row_max, f64 row_min,
                                        f64 rem_weight, f64 short_side, f64 long_side) {
    static const f64 kInfAspect = 1e300;
    if (!(row_sum > 0.0) || !(rem_weight > 0.0) || !(short_side > 0.0) || !(long_side > 0.0)) {
        return kInfAspect;
    }
    f64 thickness = (row_sum / rem_weight) * long_side;
    if (!(thickness > 0.0)) return kInfAspect;
    f64 len_max = (row_max / row_sum) * short_side;
    f64 len_min = (row_min / row_sum) * short_side;
    if (!(len_min > 0.0)) return kInfAspect;
    f64 r1 = len_max / thickness;
    f64 r2 = thickness / len_min;
    if (r1 < 1.0) r1 = 1.0 / r1;
    if (r2 < 1.0) r2 = 1.0 / r2;
    return r1 > r2 ? r1 : r2;
}

static inline i32 treemap_layout_aspect(const TreemapItem *items, i32 count, f64 aspect,
                                        TreemapRect *out, i32 *scratch_order) {
    if (!items || !out || !scratch_order || count <= 0) return 0;
    if (!treemap__valid_weight(aspect)) aspect = 1.0;

    i32 valid = 0;
    f64 total = 0.0;
    for (i32 i = 0; i < count; ++i) {
        if (treemap__valid_weight(items[i].weight)) {
            scratch_order[valid++] = i;
            total += items[i].weight;
        }
    }
    if (valid == 0 || !treemap__valid_weight(total)) return 0;

    treemap__sort_indices(items, scratch_order, valid);

    f64 inv_aspect = 1.0 / aspect;
    f64 rx = 0.0;
    f64 ry = 0.0;
    f64 rw = aspect;
    f64 rh = 1.0;
    f64 rem_weight = total;
    i32 out_count = 0;
    i32 pos = 0;

    while (pos < valid && rem_weight > 0.0) {
        b32 vertical_strip = (rw >= rh);
        f64 short_side = vertical_strip ? rh : rw;
        f64 long_side  = vertical_strip ? rw : rh;

        f64 row_max = items[scratch_order[pos]].weight;
        f64 row_min = row_max;
        f64 row_sum = row_max;
        f64 best_worst = treemap__worst_aspect(row_sum, row_max, row_min,
                                               rem_weight, short_side, long_side);
        i32 end = pos + 1;
        while (end < valid) {
            f64 w_next = items[scratch_order[end]].weight;
            f64 next_sum = row_sum + w_next;
            f64 next_worst = treemap__worst_aspect(next_sum, row_max, w_next,
                                                   rem_weight, short_side, long_side);
            if (next_worst <= best_worst) {
                row_sum = next_sum;
                row_min = w_next;
                best_worst = next_worst;
                end++;
            } else {
                break;
            }
        }

        b32 last_strip = (end == valid);
        f64 strip_thick = last_strip ? long_side : (row_sum / rem_weight) * long_side;
        if (strip_thick > long_side) strip_thick = long_side;
        if (strip_thick < 0.0) strip_thick = 0.0;

        f64 cursor = 0.0;
        for (i32 i = pos; i < end; ++i) {
            const TreemapItem *it = &items[scratch_order[i]];
            b32 last_in_row = (i == end - 1);
            f64 span = last_in_row ? (short_side - cursor) : (it->weight / row_sum) * short_side;
            if (span < 0.0) span = 0.0;
            if (cursor + span > short_side) span = short_side - cursor;

            TreemapRect *r = &out[out_count++];
            r->id = it->id;
            if (vertical_strip) {
                r->x = (f32)(rx * inv_aspect);
                r->y = (f32)(ry + cursor);
                r->w = (f32)(strip_thick * inv_aspect);
                r->h = (f32)span;
            } else {
                r->x = (f32)((rx + cursor) * inv_aspect);
                r->y = (f32)ry;
                r->w = (f32)(span * inv_aspect);
                r->h = (f32)strip_thick;
            }
            cursor += span;
        }

        if (vertical_strip) {
            rx += strip_thick;
            rw = rw > strip_thick ? rw - strip_thick : 0.0;
        } else {
            ry += strip_thick;
            rh = rh > strip_thick ? rh - strip_thick : 0.0;
        }
        rem_weight -= row_sum;
        pos = end;
    }
    return out_count;
}

static inline i32 treemap_layout_tree(const TreemapNode *nodes, i32 node_count, i32 root_index,
                                      f32 x, f32 y, f32 w, f32 h, TreemapConfig cfg,
                                      TreemapTile *out, i32 out_cap,
                                      TreemapTreeScratch *scratch) {
    static const f32 kDefaultMinSz = 4.0f;
    if (!nodes || !out || !scratch || node_count <= 0 || out_cap <= 0) return 0;
    if (!scratch->agg_weights || !scratch->visit_order || !scratch->order_scratch ||
        !scratch->items || !scratch->rects || !scratch->work || scratch->work_cap <= 0) {
        return 0;
    }
    if (root_index < 0 || root_index >= node_count) return 0;
    if (!(w > 0.0f && h > 0.0f)) return 0;

    i32 max_depth = cfg.max_depth;
    if (max_depth <= 0 || max_depth > TREEMAP_MAX_DEPTH) max_depth = TREEMAP_MAX_DEPTH;
    f32 inset = cfg.inset > 0.0f ? cfg.inset : 0.0f;
    f32 header_h = cfg.header_h > 0.0f ? cfg.header_h : 0.0f;
    f32 min_size = cfg.min_size > 0.0f ? cfg.min_size : kDefaultMinSz;

    if (cfg.hidden && cfg.hidden[root_index]) return 0;
    i32 *visit = scratch->visit_order;
    f64 *agg = scratch->agg_weights;
    for (i32 i = 0; i < node_count; ++i) agg[i] = 0.0;

    i32 head = 0;
    i32 tail = 0;
    visit[tail++] = root_index;
    while (head < tail) {
        i32 u = visit[head++];
        const TreemapNode *un = &nodes[u];
        agg[u] = (!un->is_dir && treemap__valid_weight(un->self_weight)) ? un->self_weight : 0.0;
        for (i32 c = un->first_child; c >= 0 && c < node_count; c = nodes[c].next_sibling) {
            if (cfg.hidden && cfg.hidden[c]) continue;
            if (tail < node_count) visit[tail++] = c;
        }
    }
    for (i32 i = tail - 1; i > 0; --i) {
        i32 u = visit[i];
        i32 p = nodes[u].parent;
        if (p >= 0 && p < node_count) agg[p] += agg[u];
    }

    if (!treemap__valid_weight(agg[root_index])) return 0;

    if (cfg.flat_files) {
        i32 file_count = 0;
        for (i32 i = 0; i < tail; ++i) {
            i32 u = visit[i];
            if (!nodes[u].is_dir && treemap__valid_weight(agg[u]) && file_count < node_count) {
                scratch->items[file_count].id = (u64)(u32)u;
                scratch->items[file_count].weight = agg[u];
                file_count++;
            }
        }
        if (file_count == 0) return 0;
        f64 aspect = (h > 0.0f) ? ((f64)w / (f64)h) : 1.0;
        i32 laid = treemap_layout_aspect(scratch->items, file_count, aspect,
                                         scratch->rects, scratch->order_scratch);
        i32 out_count = 0;
        for (i32 i = 0; i < laid && out_count < out_cap; ++i) {
            i32 ci = (i32)(u32)scratch->rects[i].id;
            f32 tx = x + scratch->rects[i].x * w;
            f32 ty = y + scratch->rects[i].y * h;
            f32 tw = scratch->rects[i].w * w;
            f32 th = scratch->rects[i].h * h;
            if (tw < 1.0f || th < 1.0f) continue;
            out[out_count++] = (TreemapTile){
                .id = nodes[ci].id,
                .node_index = ci,
                .depth = 1,
                .is_dir = 0,
                .weight = agg[ci],
                .x = tx, .y = ty, .w = tw, .h = th,
                .header_h = 0.0f,
            };
        }
        return out_count;
    }

    TreemapWorkFrame *work = scratch->work;
    i32 work_cap = scratch->work_cap;
    i32 sp = 0;
    i32 out_count = 0;

    if (!nodes[root_index].is_dir) {
        out[0] = (TreemapTile){
            .id = nodes[root_index].id,
            .node_index = root_index,
            .depth = 0,
            .is_dir = 0,
            .weight = agg[root_index],
            .x = x, .y = y, .w = w, .h = h,
            .header_h = 0.0f,
        };
        return 1;
    }

    work[sp++] = (TreemapWorkFrame){ root_index, 0, x, y, w, h };

    while (sp > 0 && out_count < out_cap) {
        TreemapWorkFrame frame = work[--sp];
        const TreemapNode *dir = &nodes[frame.node_index];

        i32 child_count = 0;
        for (i32 c = dir->first_child; c >= 0 && c < node_count; c = nodes[c].next_sibling) {
            if (treemap__valid_weight(agg[c]) && child_count < node_count) {
                scratch->items[child_count].id = (u64)(u32)c;
                scratch->items[child_count].weight = agg[c];
                child_count++;
            }
        }
        if (child_count == 0) continue;

        f64 aspect = (frame.h > 0.0f) ? ((f64)frame.w / (f64)frame.h) : 1.0;
        i32 laid = treemap_layout_aspect(scratch->items, child_count, aspect,
                                         scratch->rects, scratch->order_scratch);
        i32 push_start = out_count;
        for (i32 i = 0; i < laid && out_count < out_cap; ++i) {
            i32 ci = (i32)(u32)scratch->rects[i].id;
            const TreemapNode *cn = &nodes[ci];
            f32 tx = frame.x + scratch->rects[i].x * frame.w;
            f32 ty = frame.y + scratch->rects[i].y * frame.h;
            f32 tw = scratch->rects[i].w * frame.w;
            f32 th = scratch->rects[i].h * frame.h;
            if (tw < 1.0f || th < 1.0f) continue;

            out[out_count++] = (TreemapTile){
                .id = cn->id,
                .node_index = ci,
                .depth = frame.depth + 1,
                .is_dir = cn->is_dir,
                .weight = agg[ci],
                .x = tx, .y = ty, .w = tw, .h = th,
                .header_h = 0.0f,
            };
        }

        if (frame.depth > 0 && out_count > push_start) {
            out[visit[frame.node_index]].header_h = header_h;
        }
        for (i32 i = out_count - 1; i >= push_start && sp < work_cap; --i) {
            const TreemapTile *t = &out[i];
            if (!t->is_dir || t->depth >= max_depth) continue;
            f32 ix = t->x + inset;
            f32 iy = t->y + header_h + inset;
            f32 inset2 = inset + inset;
            f32 iw = t->w - inset2;
            f32 ih = t->h - header_h - inset2;
            if (iw >= min_size && ih >= min_size) {
                visit[t->node_index] = i;
                work[sp++] = (TreemapWorkFrame){ t->node_index, t->depth, ix, iy, iw, ih };
            }
        }
    }
    return out_count;
}
