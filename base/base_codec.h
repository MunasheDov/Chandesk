#pragma once

/*
 * Freestanding Base64 Decoder & HTTP multipart/form-data Builder (Pure C11).
 * Zero libc, zero POSIX, zero OS headers.
 */

#include "base/base_os.h"

enum {
    B64_SHIFT_1        = 18,
    B64_SHIFT_2        = 12,
    B64_SHIFT_3        = 6,
    B64_BYTE_SHIFT_1   = 16,
    B64_BYTE_SHIFT_2   = 8,
    B64_QUARTET_LEN    = 4,
    B64_TRIPLE_LEN     = 3,
    B64_DIGIT_BASE     = 52,
    B64_LOWER_BASE     = 26,
    B64_PLUS_VAL       = 62,
    B64_SLASH_VAL      = 63,
    MP_INIT_CAP        = 4096,
    MP_HDR_TMP_CAP     = 512,
    MP_BOUNDARY_CAP    = 64,
};

static inline i32 base64_char_val(u8 ch) {
    if (ch >= 'A' && ch <= 'Z') return (i32)(ch - 'A');
    if (ch >= 'a' && ch <= 'z') return (i32)(ch - 'a') + B64_LOWER_BASE;
    if (ch >= '0' && ch <= '9') return (i32)(ch - '0') + B64_DIGIT_BASE;
    if (ch == '+' || ch == '-') return B64_PLUS_VAL;
    if (ch == '/' || ch == '_') return B64_SLASH_VAL;
    return -1;
}

static inline b32 base64_decode_alloc(Str src, u8 **out_data, isize *out_len) {
    if (out_data) *out_data = 0;
    if (out_len) *out_len = 0;
    if (!src.data || src.len <= 0 || !out_data || !out_len) return 0;

    isize max_out = ((src.len + B64_QUARTET_LEN - 1) / B64_QUARTET_LEN) * B64_TRIPLE_LEN + 1;
    u8 *dst = (u8 *)os_mem_alloc((usize)max_out);
    if (!dst) return 0;

    isize w = 0;
    u32 acc = 0;
    i32 n = 0;
    for (isize i = 0; i < src.len; ++i) {
        u8 ch = src.data[i];
        if (ch == '=') break;
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') continue;
        i32 v = base64_char_val(ch);
        if (v < 0) continue;
        acc = (acc << B64_SHIFT_3) | (u32)v;
        n++;
        if (n == B64_QUARTET_LEN) {
            dst[w++] = (u8)((acc >> B64_BYTE_SHIFT_1) & BYTE_MASK);
            dst[w++] = (u8)((acc >> B64_BYTE_SHIFT_2) & BYTE_MASK);
            dst[w++] = (u8)(acc & BYTE_MASK);
            acc = 0;
            n = 0;
        }
    }
    if (n == 2) {
        acc <<= B64_SHIFT_2;
        dst[w++] = (u8)((acc >> B64_BYTE_SHIFT_1) & BYTE_MASK);
    } else if (n == B64_TRIPLE_LEN) {
        acc <<= B64_SHIFT_3;
        dst[w++] = (u8)((acc >> B64_BYTE_SHIFT_1) & BYTE_MASK);
        dst[w++] = (u8)((acc >> B64_BYTE_SHIFT_2) & BYTE_MASK);
    }
    dst[w] = 0;
    *out_data = dst;
    *out_len = w;
    return w > 0;
}

typedef struct {
    u8   *data;
    isize len;
    isize cap;
    b32   oom;
    char  boundary[MP_BOUNDARY_CAP];
} HttpMultipart;

static const u64 MP_DEFAULT_SEED = 0x4368616e4465736bull;

static inline void http_mp_init(HttpMultipart *mp, u64 seed) {
    mem_zero(mp, sizeof(*mp));
    cstr_fmt(mp->boundary, (isize)sizeof(mp->boundary), "----ChanDeskForm%016llx", seed ? seed : MP_DEFAULT_SEED);
}

static inline void http_mp_free(HttpMultipart *mp) {
    if (!mp) return;
    os_mem_free(mp->data);
    mp->data = 0;
    mp->len = 0;
    mp->cap = 0;
}

static inline b32 http_mp_append_bytes(HttpMultipart *mp, const u8 *bytes, isize n) {
    if (!mp || mp->oom) return 0;
    if (n <= 0) return 1;
    if (mp->len + n + 1 > mp->cap) {
        isize ncap = mp->cap > 0 ? mp->cap * 2 : MP_INIT_CAP;
        while (ncap < mp->len + n + 1) ncap *= 2;
        u8 *nb = (u8 *)os_mem_realloc(mp->data, (usize)ncap);
        if (!nb) {
            mp->oom = 1;
            return 0;
        }
        mp->data = nb;
        mp->cap = ncap;
    }
    mem_copy(mp->data + mp->len, bytes, (usize)n);
    mp->len += n;
    mp->data[mp->len] = 0;
    return 1;
}

static inline b32 http_mp_append_cstr(HttpMultipart *mp, const char *s) {
    return (s && s[0]) ? http_mp_append_bytes(mp, (const u8 *)s, cstr_len(s)) : 1;
}

static inline void http_mp_sanitize_quoted(const char *src, char *dst, isize cap) {
    if (!dst || cap <= 0) return;
    isize w = 0;
    if (src) {
        for (const char *p = src; *p && w + 1 < cap; ++p) {
            char ch = *p;
            if (ch == '"' || ch == '\r' || ch == '\n' || ch == '\\') ch = '_';
            dst[w++] = ch;
        }
    }
    dst[w] = 0;
}

static inline b32 http_mp_add_field(HttpMultipart *mp, const char *name, Str value) {
    if (!mp || !name || !name[0]) return 0;
    char hdr[MP_HDR_TMP_CAP];
    isize hn = cstr_fmt(hdr, (isize)sizeof(hdr),
                        "--%s\r\nContent-Disposition: form-data; name=\"%s\"\r\n\r\n",
                        mp->boundary, name);
    if (!http_mp_append_bytes(mp, (const u8 *)hdr, hn)) return 0;
    if (value.len > 0 && !http_mp_append_bytes(mp, value.data, value.len)) return 0;
    return http_mp_append_cstr(mp, "\r\n");
}

static inline b32 http_mp_add_file(HttpMultipart *mp, const char *field_name, const char *filename,
                                   const char *mime_type, const u8 *bytes, isize len) {
    if (!mp || !field_name || !field_name[0]) return 0;
    char safe_fn[PATH_CAP];
    http_mp_sanitize_quoted((filename && filename[0]) ? filename : "upload.bin", safe_fn, (isize)sizeof(safe_fn));
    const char *mt = (mime_type && mime_type[0]) ? mime_type : "application/octet-stream";
    char hdr[MP_HDR_TMP_CAP];
    isize hn = cstr_fmt(hdr, (isize)sizeof(hdr),
                        "--%s\r\nContent-Disposition: form-data; name=\"%s\"; filename=\"%s\"\r\n"
                        "Content-Type: %s\r\n\r\n",
                        mp->boundary, field_name, safe_fn, mt);
    if (!http_mp_append_bytes(mp, (const u8 *)hdr, hn)) return 0;
    if (bytes && len > 0 && !http_mp_append_bytes(mp, bytes, len)) return 0;
    return http_mp_append_cstr(mp, "\r\n");
}

static inline b32 http_mp_finish(HttpMultipart *mp, char *out_content_type, isize ct_cap) {
    if (!mp || mp->oom) return 0;
    char tail[MP_HDR_TMP_CAP];
    isize tn = cstr_fmt(tail, (isize)sizeof(tail), "--%s--\r\n", mp->boundary);
    if (!http_mp_append_bytes(mp, (const u8 *)tail, tn)) return 0;
    if (out_content_type && ct_cap > 0) {
        cstr_fmt(out_content_type, ct_cap, "multipart/form-data; boundary=%s", mp->boundary);
    }
    return 1;
}
