#pragma once

/*
 * Minimal ISO BMFF (MP4/MOV) top-level atom scanner for non-faststart streaming.
 * Detects trailing `moov` atoms placed after `mdat` so video players can fetch
 * the tail via a single HTTP Range request and start decoding from byte 0.
 * Pure freestanding C11, zero libc/OS dependencies.
 */

#include "base/base.h"

static inline b32 base_mp4_tail_moov_offset(const u8 *data, isize len, i64 content_len,
                                            i64 max_tail, i64 *out_off) {
    enum {
        MP4_HDR_SZ   = 8,
        MP4_EXT_SZ   = 16,
        MP4_TAG_OFF  = 4,
        MP4_TAG_LEN  = 4,
        MP4_SHIFT_24 = 24,
        MP4_SHIFT_16 = 16,
        MP4_SHIFT_8  = 8,
    };
    if (!data || !out_off || len < MP4_EXT_SZ || content_len <= 0 || max_tail <= 0) return 0;
    if (!mem_eq(data + MP4_TAG_OFF, "ftyp", MP4_TAG_LEN)) return 0;
    i64 pos = 0;
    while (pos + MP4_HDR_SZ <= len) {
        u32 sz32 = ((u32)data[pos] << MP4_SHIFT_24) | ((u32)data[pos + 1] << MP4_SHIFT_16) |
                   ((u32)data[pos + 2] << MP4_SHIFT_8) | (u32)data[pos + MP4_TAG_OFF - 1];
        const u8 *tag = data + pos + MP4_TAG_OFF;
        i64 box_sz = (i64)sz32;
        if (sz32 == 1) {
            if (pos + MP4_EXT_SZ > len) return 0;
            u64 sz64 = 0;
            for (i32 i = 0; i < MP4_HDR_SZ; ++i) {
                sz64 = (sz64 << MP4_SHIFT_8) | (u64)data[pos + MP4_HDR_SZ + i];
            }
            if (sz64 > (u64)content_len) return 0;
            box_sz = (i64)sz64;
        } else if (sz32 == 0) {
            return 0;
        }
        if (box_sz < MP4_HDR_SZ || box_sz > content_len - pos) return 0;
        if (mem_eq(tag, "moov", MP4_TAG_LEN)) return 0;
        if (mem_eq(tag, "mdat", MP4_TAG_LEN)) {
            i64 end_off = pos + box_sz;
            i64 tail_sz = content_len - end_off;
            if (end_off > len && tail_sz > 0 && tail_sz <= max_tail) {
                *out_off = end_off;
                return 1;
            }
            return 0;
        }
        pos += box_sz;
    }
    return 0;
}
