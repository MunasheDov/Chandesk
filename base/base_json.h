#pragma once

/*
 * Reusable Zero-Alloc Arena JSON Scanner / Cursor (Pure C11, Zero Libc).
 * Intended strictly for network/external API boundary conversion into native POD structs.
 */

#include "base_str.h"

enum {
    JSON_HEX_DIGITS       = 4,
    JSON_HEX_SHIFT        = 4,
    JSON_HEX_ALPHA_BASE   = 10,
    JSON_STR_PAD_BYTES    = 4,
    JSON_ESCAPE_U_LEN     = 4,
    JSON_ESCAPE_SUR_LEN   = 6,
    JSON_UTF16_HI_MIN     = 0xD800u,
    JSON_UTF16_HI_MAX     = 0xDBFFu,
    JSON_UTF16_LO_MIN     = 0xDC00u,
    JSON_UTF16_LO_MAX     = 0xDFFFu,
    JSON_UTF16_SUR_BASE   = 0x10000u,
    JSON_UTF16_SUR_SHIFT  = 10,
    JSON_DECIMAL_BASE     = 10u,
    JSON_MAX_DEPTH        = 48,
};

typedef struct {
    const u8 *p;
    const u8 *end;
    b32       error;
} JsonReader;

static inline JsonReader json_reader_make(Str src) {
    JsonReader r = { src.data, src.data + src.len, 0 };
    return r;
}

static inline void json_skip_ws(JsonReader *r) {
    while (r->p < r->end && ascii_is_space(*r->p)) r->p++;
}

static inline b32 json_peek(JsonReader *r, u8 ch) {
    json_skip_ws(r);
    return (r->p < r->end && *r->p == ch);
}

static inline b32 json_expect(JsonReader *r, u8 ch) {
    json_skip_ws(r);
    if (r->p < r->end && *r->p == ch) {
        r->p++;
        return 1;
    }
    r->error = 1;
    return 0;
}

static inline u32 json_hex4(const u8 *s) {
    u32 v = 0;
    for (i32 k = 0; k < JSON_HEX_DIGITS; ++k) {
        u8 c = s[k];
        v <<= JSON_HEX_SHIFT;
        if (c >= '0' && c <= '9') v |= (u32)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (u32)(c - 'a' + JSON_HEX_ALPHA_BASE);
        else if (c >= 'A' && c <= 'F') v |= (u32)(c - 'A' + JSON_HEX_ALPHA_BASE);
    }
    return v;
}

static inline Str json_read_string(JsonReader *r, Arena *a) {
    json_skip_ws(r);
    if (r->p >= r->end || *r->p != '"') {
        r->error = 1;
        return STR_EMPTY;
    }
    r->p++;
    const u8 *start = r->p;
    b32 has_escape = 0;
    while (r->p < r->end && *r->p != '"') {
        if (*r->p == '\\') {
            has_escape = 1;
            r->p += (r->p + 1 < r->end) ? 2 : 1;
        } else {
            r->p++;
        }
    }
    isize raw_len = (isize)(r->p - start);
    if (r->p < r->end && *r->p == '"') {
        r->p++;
    } else {
        r->error = 1;
        return STR_EMPTY;
    }

    if (!a) return str_make(start, raw_len);
    if (!has_escape) return str_clone(a, str_make(start, raw_len));

    u8 *dst = arena_push_raw(a, u8, raw_len + JSON_STR_PAD_BYTES);
    isize out = 0;
    const u8 *s = start;
    const u8 *send = start + raw_len;
    while (s < send) {
        if (*s == '\\' && s + 1 < send) {
            s++;
            u8 esc = *s++;
            switch (esc) {
                case '"':  dst[out++] = '"';  break;
                case '\\': dst[out++] = '\\'; break;
                case '/':  dst[out++] = '/';  break;
                case 'b':  dst[out++] = '\b'; break;
                case 'f':  dst[out++] = '\f'; break;
                case 'n':  dst[out++] = '\n'; break;
                case 'r':  dst[out++] = '\r'; break;
                case 't':  dst[out++] = '\t'; break;
                case 'u': {
                    if (s + JSON_ESCAPE_U_LEN <= send) {
                        u32 cp = json_hex4(s);
                        s += JSON_ESCAPE_U_LEN;
                        if (cp >= JSON_UTF16_HI_MIN && cp <= JSON_UTF16_HI_MAX &&
                            s + JSON_ESCAPE_SUR_LEN <= send && s[0] == '\\' && s[1] == 'u') {
                            u32 lo = json_hex4(s + 2);
                            if (lo >= JSON_UTF16_LO_MIN && lo <= JSON_UTF16_LO_MAX) {
                                cp = JSON_UTF16_SUR_BASE +
                                     (((cp - JSON_UTF16_HI_MIN) << JSON_UTF16_SUR_SHIFT) | (lo - JSON_UTF16_LO_MIN));
                                s += JSON_ESCAPE_SUR_LEN;
                            }
                        }
                        u8 enc[JSON_STR_PAD_BYTES];
                        isize en = utf8_encode(cp, enc);
                        mem_copy(dst + out, enc, (usize)en);
                        out += en;
                    }
                    break;
                }
                default: dst[out++] = esc; break;
            }
        } else {
            dst[out++] = *s++;
        }
    }
    dst[out] = 0;
    return str_make(dst, out);
}

static inline i64 json_read_i64(JsonReader *r) {
    json_skip_ws(r);
    b32 neg = 0;
    if (r->p < r->end && *r->p == '-') {
        neg = 1;
        r->p++;
    }
    u64 v = 0;
    while (r->p < r->end && ascii_is_digit(*r->p)) {
        v = v * JSON_DECIMAL_BASE + (u64)(*r->p - '0');
        r->p++;
    }
    if (r->p < r->end && (*r->p == '.' || *r->p == 'e' || *r->p == 'E')) {
        while (r->p < r->end && (ascii_is_alnum(*r->p) || *r->p == '.' || *r->p == '+' || *r->p == '-')) r->p++;
    }
    return neg ? -(i64)v : (i64)v;
}

static inline void json_skip_value_depth(JsonReader *r, i32 depth) {
    if (depth > JSON_MAX_DEPTH) {
        r->error = 1;
        return;
    }
    json_skip_ws(r);
    if (r->p >= r->end) {
        r->error = 1;
        return;
    }
    u8 c = *r->p;
    if (c == '"') {
        json_read_string(r, 0);
    } else if (c == '{') {
        r->p++;
        if (json_peek(r, '}')) {
            r->p++;
            return;
        }
        while (r->p < r->end && !r->error) {
            json_read_string(r, 0);
            if (!json_expect(r, ':')) return;
            json_skip_value_depth(r, depth + 1);
            if (json_peek(r, ',')) {
                r->p++;
                continue;
            }
            json_expect(r, '}');
            return;
        }
    } else if (c == '[') {
        r->p++;
        if (json_peek(r, ']')) {
            r->p++;
            return;
        }
        while (r->p < r->end && !r->error) {
            json_skip_value_depth(r, depth + 1);
            if (json_peek(r, ',')) {
                r->p++;
                continue;
            }
            json_expect(r, ']');
            return;
        }
    } else {
        while (r->p < r->end && *r->p != ',' && *r->p != '}' && *r->p != ']' && !ascii_is_space(*r->p)) {
            r->p++;
        }
    }
}

static inline void json_skip_value(JsonReader *r) {
    json_skip_value_depth(r, 0);
}

/* Pull-style object & array cursors (zero callbacks / zero lambdas). */

static inline b32 json_obj_begin(JsonReader *r) {
    return json_expect(r, '{');
}

static inline b32 json_obj_next(JsonReader *r, Str *out_key) {
    if (r->error) return 0;
    json_skip_ws(r);
    if (r->p >= r->end) {
        r->error = 1;
        return 0;
    }
    if (*r->p == '}') {
        r->p++;
        return 0;
    }
    if (*r->p == ',') {
        r->p++;
        json_skip_ws(r);
        if (r->p >= r->end) {
            r->error = 1;
            return 0;
        }
    }
    if (*r->p == '}') {
        r->p++;
        return 0;
    }
    *out_key = json_read_string(r, 0);
    return json_expect(r, ':');
}

static inline b32 json_arr_begin(JsonReader *r) {
    return json_expect(r, '[');
}

static inline b32 json_arr_next(JsonReader *r) {
    if (r->error) return 0;
    json_skip_ws(r);
    if (r->p >= r->end) {
        r->error = 1;
        return 0;
    }
    if (*r->p == ']') {
        r->p++;
        return 0;
    }
    if (*r->p == ',') {
        r->p++;
        json_skip_ws(r);
        if (r->p >= r->end) {
            r->error = 1;
            return 0;
        }
    }
    if (*r->p == ']') {
        r->p++;
        return 0;
    }
    return 1;
}
