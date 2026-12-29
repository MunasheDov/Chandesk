#pragma once

/*
 * GENERATED FILE — DO NOT EDIT DIRECTLY.
 * Source: app/containers.def (regenerated automatically by ./nob via tools/gen_containers.c)
 */

#include "base/base.h"

#include "base/base_str.h"
#include "app/chan_types.h"
/* ---- Slice: StrSlice (Str) ---- */
typedef struct {
    Str *data;
    isize len;
    isize cap;
} StrSlice;

static inline StrSlice str_slice_arr_view(Str *data, isize len) {
    StrSlice s = { data, len, len };
    return s;
}

static inline Str *str_slice_arr_at(StrSlice s, isize i) {
    BASE_ASSERT(i >= 0 && i < s.len);
    return &s.data[i];
}

static inline Str *str_slice_arr_push(Arena *a, StrSlice *s) {
    if (s->len >= s->cap) {
        isize ncap = s->cap > 0 ? s->cap * 2 : 16;
        if (s->data && (u8 *)(s->data + s->cap) == a->beg) {
            arena_push(a, Str, ncap - s->cap);
            s->cap = ncap;
        } else {
            Str *nd = arena_push(a, Str, ncap);
            if (s->len > 0) mem_copy(nd, s->data, (usize)(s->len * (isize)sizeof(Str)));
            s->data = nd;
            s->cap = ncap;
        }
    }
    Str *slot = &s->data[s->len++];
    mem_zero(slot, sizeof(Str));
    return slot;
}

static inline void str_slice_arr_append(Arena *a, StrSlice *s, Str val) {
    *str_slice_arr_push(a, s) = val;
}

/* ---- Slice: BoardSlice (Board) ---- */
typedef struct {
    Board *data;
    isize len;
    isize cap;
} BoardSlice;

static inline BoardSlice board_slice_view(Board *data, isize len) {
    BoardSlice s = { data, len, len };
    return s;
}

static inline Board *board_slice_at(BoardSlice s, isize i) {
    BASE_ASSERT(i >= 0 && i < s.len);
    return &s.data[i];
}

static inline Board *board_slice_push(Arena *a, BoardSlice *s) {
    if (s->len >= s->cap) {
        isize ncap = s->cap > 0 ? s->cap * 2 : 16;
        if (s->data && (u8 *)(s->data + s->cap) == a->beg) {
            arena_push(a, Board, ncap - s->cap);
            s->cap = ncap;
        } else {
            Board *nd = arena_push(a, Board, ncap);
            if (s->len > 0) mem_copy(nd, s->data, (usize)(s->len * (isize)sizeof(Board)));
            s->data = nd;
            s->cap = ncap;
        }
    }
    Board *slot = &s->data[s->len++];
    mem_zero(slot, sizeof(Board));
    return slot;
}

static inline void board_slice_append(Arena *a, BoardSlice *s, Board val) {
    *board_slice_push(a, s) = val;
}

/* ---- Slice: PostSlice (Post) ---- */
typedef struct {
    Post *data;
    isize len;
    isize cap;
} PostSlice;

static inline PostSlice post_slice_view(Post *data, isize len) {
    PostSlice s = { data, len, len };
    return s;
}

static inline Post *post_slice_at(PostSlice s, isize i) {
    BASE_ASSERT(i >= 0 && i < s.len);
    return &s.data[i];
}

static inline Post *post_slice_push(Arena *a, PostSlice *s) {
    if (s->len >= s->cap) {
        isize ncap = s->cap > 0 ? s->cap * 2 : 16;
        if (s->data && (u8 *)(s->data + s->cap) == a->beg) {
            arena_push(a, Post, ncap - s->cap);
            s->cap = ncap;
        } else {
            Post *nd = arena_push(a, Post, ncap);
            if (s->len > 0) mem_copy(nd, s->data, (usize)(s->len * (isize)sizeof(Post)));
            s->data = nd;
            s->cap = ncap;
        }
    }
    Post *slot = &s->data[s->len++];
    mem_zero(slot, sizeof(Post));
    return slot;
}

static inline void post_slice_append(Arena *a, PostSlice *s, Post val) {
    *post_slice_push(a, s) = val;
}

/* ---- Slice: CommentTokenSlice (CommentToken) ---- */
typedef struct {
    CommentToken *data;
    isize len;
    isize cap;
} CommentTokenSlice;

static inline CommentTokenSlice ctok_slice_view(CommentToken *data, isize len) {
    CommentTokenSlice s = { data, len, len };
    return s;
}

static inline CommentToken *ctok_slice_at(CommentTokenSlice s, isize i) {
    BASE_ASSERT(i >= 0 && i < s.len);
    return &s.data[i];
}

static inline CommentToken *ctok_slice_push(Arena *a, CommentTokenSlice *s) {
    if (s->len >= s->cap) {
        isize ncap = s->cap > 0 ? s->cap * 2 : 16;
        if (s->data && (u8 *)(s->data + s->cap) == a->beg) {
            arena_push(a, CommentToken, ncap - s->cap);
            s->cap = ncap;
        } else {
            CommentToken *nd = arena_push(a, CommentToken, ncap);
            if (s->len > 0) mem_copy(nd, s->data, (usize)(s->len * (isize)sizeof(CommentToken)));
            s->data = nd;
            s->cap = ncap;
        }
    }
    CommentToken *slot = &s->data[s->len++];
    mem_zero(slot, sizeof(CommentToken));
    return slot;
}

static inline void ctok_slice_append(Arena *a, CommentTokenSlice *s, CommentToken val) {
    *ctok_slice_push(a, s) = val;
}

/* ---- Slice: CommentRunSlice (CommentRun) ---- */
typedef struct {
    CommentRun *data;
    isize len;
    isize cap;
} CommentRunSlice;

static inline CommentRunSlice crun_slice_view(CommentRun *data, isize len) {
    CommentRunSlice s = { data, len, len };
    return s;
}

static inline CommentRun *crun_slice_at(CommentRunSlice s, isize i) {
    BASE_ASSERT(i >= 0 && i < s.len);
    return &s.data[i];
}

static inline CommentRun *crun_slice_push(Arena *a, CommentRunSlice *s) {
    if (s->len >= s->cap) {
        isize ncap = s->cap > 0 ? s->cap * 2 : 16;
        if (s->data && (u8 *)(s->data + s->cap) == a->beg) {
            arena_push(a, CommentRun, ncap - s->cap);
            s->cap = ncap;
        } else {
            CommentRun *nd = arena_push(a, CommentRun, ncap);
            if (s->len > 0) mem_copy(nd, s->data, (usize)(s->len * (isize)sizeof(CommentRun)));
            s->data = nd;
            s->cap = ncap;
        }
    }
    CommentRun *slot = &s->data[s->len++];
    mem_zero(slot, sizeof(CommentRun));
    return slot;
}

static inline void crun_slice_append(Arena *a, CommentRunSlice *s, CommentRun val) {
    *crun_slice_push(a, s) = val;
}

/* ---- Slice: CodeBlockSlice (CodeBlock) ---- */
typedef struct {
    CodeBlock *data;
    isize len;
    isize cap;
} CodeBlockSlice;

static inline CodeBlockSlice cblock_slice_view(CodeBlock *data, isize len) {
    CodeBlockSlice s = { data, len, len };
    return s;
}

static inline CodeBlock *cblock_slice_at(CodeBlockSlice s, isize i) {
    BASE_ASSERT(i >= 0 && i < s.len);
    return &s.data[i];
}

static inline CodeBlock *cblock_slice_push(Arena *a, CodeBlockSlice *s) {
    if (s->len >= s->cap) {
        isize ncap = s->cap > 0 ? s->cap * 2 : 16;
        if (s->data && (u8 *)(s->data + s->cap) == a->beg) {
            arena_push(a, CodeBlock, ncap - s->cap);
            s->cap = ncap;
        } else {
            CodeBlock *nd = arena_push(a, CodeBlock, ncap);
            if (s->len > 0) mem_copy(nd, s->data, (usize)(s->len * (isize)sizeof(CodeBlock)));
            s->data = nd;
            s->cap = ncap;
        }
    }
    CodeBlock *slot = &s->data[s->len++];
    mem_zero(slot, sizeof(CodeBlock));
    return slot;
}

static inline void cblock_slice_append(Arena *a, CodeBlockSlice *s, CodeBlock val) {
    *cblock_slice_push(a, s) = val;
}

/* ---- Slice: CodeBoxSlice (CodeBlockBox) ---- */
typedef struct {
    CodeBlockBox *data;
    isize len;
    isize cap;
} CodeBoxSlice;

static inline CodeBoxSlice cbox_slice_view(CodeBlockBox *data, isize len) {
    CodeBoxSlice s = { data, len, len };
    return s;
}

static inline CodeBlockBox *cbox_slice_at(CodeBoxSlice s, isize i) {
    BASE_ASSERT(i >= 0 && i < s.len);
    return &s.data[i];
}

static inline CodeBlockBox *cbox_slice_push(Arena *a, CodeBoxSlice *s) {
    if (s->len >= s->cap) {
        isize ncap = s->cap > 0 ? s->cap * 2 : 16;
        if (s->data && (u8 *)(s->data + s->cap) == a->beg) {
            arena_push(a, CodeBlockBox, ncap - s->cap);
            s->cap = ncap;
        } else {
            CodeBlockBox *nd = arena_push(a, CodeBlockBox, ncap);
            if (s->len > 0) mem_copy(nd, s->data, (usize)(s->len * (isize)sizeof(CodeBlockBox)));
            s->data = nd;
            s->cap = ncap;
        }
    }
    CodeBlockBox *slot = &s->data[s->len++];
    mem_zero(slot, sizeof(CodeBlockBox));
    return slot;
}

static inline void cbox_slice_append(Arena *a, CodeBoxSlice *s, CodeBlockBox val) {
    *cbox_slice_push(a, s) = val;
}

/* ---- Hash Map: PostIdxMap (i64 -> i32) ---- */
typedef struct {
    i64   *keys;
    i32   *vals;
    u8   *used;
    isize len;
    isize cap;
} PostIdxMap;

static inline void post_idx_map_init(Arena *a, PostIdxMap *m, isize min_cap) {
    isize cap = 16;
    while (cap < min_cap * 2) cap <<= 1;
    m->keys = arena_push(a, i64, cap);
    m->vals = arena_push(a, i32, cap);
    m->used = arena_push(a, u8, cap);
    m->len = 0;
    m->cap = cap;
}

static inline b32 post_idx_map_put(PostIdxMap *m, i64 key, i32 val) {
    if (m->cap <= 0 || m->len + 1 >= m->cap) return 0;
    u64 mask = (u64)(m->cap - 1);
    u64 slot = hash64_u64((u64)key) & mask;
    for (isize step = 0; step < m->cap; ++step) {
        if (!m->used[slot]) {
            m->used[slot] = 1;
            m->keys[slot] = key;
            m->vals[slot] = val;
            m->len++;
            return 1;
        }
        if (m->keys[slot] == key) {
            m->vals[slot] = val;
            return 1;
        }
        slot = (slot + 1u) & mask;
    }
    return 0;
}

static inline i32 *post_idx_map_get(const PostIdxMap *m, i64 key) {
    if (m->cap <= 0) return 0;
    u64 mask = (u64)(m->cap - 1);
    u64 slot = hash64_u64((u64)key) & mask;
    for (isize step = 0; step < m->cap; ++step) {
        if (!m->used[slot]) return 0;
        if (m->keys[slot] == key) return &m->vals[slot];
        slot = (slot + 1u) & mask;
    }
    return 0;
}

