#pragma once

/*
 * Zero-JSON Core Parsers (Pure C11):
 * - Unified URL parser + 4chan board/thread/post reference parser + external embed classifier
 * - 4chan HTML comment parser & entity unescaper
 * - Post finalizer & O(N) Arena backlink graph builder (using generated PostIdxMap!)
 */

#include "app/chan_jobs.h"

/* ============================================================================
 * Unified URL & 4chan Reference Parser
 * ============================================================================ */

enum {
    PARSE_HTTPS_LEN        = 8,
    PARSE_HTTP_LEN         = 7,
    PARSE_WWW_LEN          = 4,
    PARSE_BOARD_MAX_LEN    = 12,
    PARSE_THREAD_KW_LEN    = 7,
    PARSE_RES_KW_LEN       = 4,
    PARSE_CATALOG_PFX_LEN  = 8,
    PARSE_HEX_SHIFT        = 4,
    PARSE_YT_ID_MIN        = 10,
    PARSE_YT_ID_MAX        = 16,
    PARSE_SHORTS_LEN       = 8,
    PARSE_EMBED_LEN        = 7,
    PARSE_LIVE_LEN         = 6,
    PARSE_STATUS_LEN       = 8,
    PARSE_STATUSES_LEN     = 10,
    PARSE_X_ID_MAX         = 24,
    PARSE_ENTITY_MAX_LEN   = 12,
    PARSE_HEX_BASE         = 16,
    PARSE_DEC_BASE         = 10,
    PARSE_UTF8_ENC_CAP     = 4,
    PARSE_TEASER_PAD       = 16,
    PARSE_TEASER_DEC_CAP   = 512,
    PARSE_TEASER_CHUNK     = 256,
    PARSE_TEASER_BACKTRACK = 10,
    PARSE_TEASER_MAX       = 340,
    PARSE_TAG_STACK_CAP    = 32,
    PARSE_WBR_LEN          = 4,
    PARSE_URL_SCAN_TAIL    = 5,
    PARSE_WWW_SCAN_TAIL    = 6,
    PARSE_SIZE_BUF_CAP     = 32,
    PARSE_QUOTE_TARGET_CAP = 32,
    PARSE_BYTES_PER_KB     = 1024,
    PARSE_QL_MIN_LEN       = 3,
    PARSE_ELLIP_LEN        = 3,
};

typedef struct {
    b32 has_scheme;
    Str host;
    Str path;
    Str query;
    Str fragment;
} ParsedUrl;

static inline ParsedUrl url_parse(Str raw) {
    ParsedUrl u = {0};
    Str s = str_trim(raw);
    if (str_starts_with_nocase(s, STR("https://"))) {
        u.has_scheme = 1;
        s = str_slice(s, PARSE_HTTPS_LEN, s.len);
    } else if (str_starts_with_nocase(s, STR("http://"))) {
        u.has_scheme = 1;
        s = str_slice(s, PARSE_HTTP_LEN, s.len);
    } else {
        return u;
    }

    isize sl = 0;
    while (sl < s.len && s.data[sl] != '/' && s.data[sl] != '?' && s.data[sl] != '#') sl++;
    u.host = str_slice(s, 0, sl);
    if (str_starts_with_nocase(u.host, STR("www."))) u.host = str_slice(u.host, PARSE_WWW_LEN, u.host.len);

    Str rest = str_slice(s, sl, s.len);
    Cut frag = str_cut(rest, '#');
    Str pq = frag.head;
    if (frag.ok) u.fragment = frag.tail;

    Cut qry = str_cut(pq, '?');
    u.path = qry.head;
    if (qry.ok) u.query = qry.tail;
    return u;
}

static inline b32 is_4chan_host(Str host) {
    return str_eq_nocase(host, STR("boards.4chan.org")) ||
           str_eq_nocase(host, STR("boards.4channel.org")) ||
           str_eq_nocase(host, STR("4chan.org")) ||
           str_eq_nocase(host, STR("4channel.org")) ||
           str_eq_nocase(host, STR("a.4cdn.org"));
}

static inline i32 parse_hex_nibble(u8 c) {
    if (c >= '0' && c <= '9') return (i32)(c - '0');
    if (c >= 'a' && c <= 'f') return (i32)(c - 'a' + PARSE_DEC_BASE);
    if (c >= 'A' && c <= 'F') return (i32)(c - 'A' + PARSE_DEC_BASE);
    return -1;
}

static inline isize chan_decode_search_query(char *dst, isize cap, Str src) {
    if (!dst || cap <= 0) return 0;
    isize out = 0;
    for (isize i = 0; i < src.len && out + 1 < cap; ++i) {
        if (src.data[i] == '%' && i + 2 < src.len) {
            i32 hi = parse_hex_nibble(src.data[i + 1]);
            i32 lo = parse_hex_nibble(src.data[i + 2]);
            if (hi >= 0 && lo >= 0) {
                u8 byte = (u8)((hi << PARSE_HEX_SHIFT) | lo);
                if (byte != 0) dst[out++] = (char)byte;
                i += 2;
                continue;
            }
        }
        dst[out++] = (char)src.data[i];
    }
    dst[out] = 0;
    return out;
}

static inline Str parse_catalog_frag_search(Str frag) {
    if (frag.len >= 2 && (frag.data[0] == 's' || frag.data[0] == 'S') && frag.data[1] == '=') {
        return str_trim(str_slice(frag, 2, frag.len));
    }
    return STR_EMPTY;
}

static inline b32 parse_4chan_ref_ex(Str raw, b32 allow_shorthand,
                                     Str *out_board, i64 *out_thread, i64 *out_post,
                                     Str *out_search) {
    Str s = str_trim(raw);
    if (out_search) *out_search = STR_EMPTY;
    if (s.len == 0) return 0;

    Str path = s;
    Str frag = STR_EMPTY;
    b32 had_host = 0;
    ParsedUrl u = url_parse(s);
    if (u.has_scheme) {
        if (!is_4chan_host(u.host)) return 0;
        had_host = 1;
        path = u.path;
        frag = u.fragment;
    } else {
        if (allow_shorthand) {
            while (s.len > 0 && s.data[0] == '>') s = str_slice(s, 1, s.len);
        }
        Cut fc = str_cut(s, '#');
        Str pq = fc.head;
        if (fc.ok) frag = fc.tail;
        Cut qc = str_cut(pq, '?');
        path = qc.head;

        /* Accept scheme-less & protocol-relative browser URLs like //boards.4chan.org/g/thread/12345#p12345 */
        b32 proto_rel = str_starts_with(path, STR("//"));
        Str host_src = proto_rel ? str_slice(path, 2, path.len) : path;
        Cut hc = str_cut(host_src, '/');
        Str cand_host = hc.head;
        if (str_starts_with_nocase(cand_host, STR("www."))) {
            cand_host = str_slice(cand_host, PARSE_WWW_LEN, cand_host.len);
        }
        if (is_4chan_host(cand_host)) {
            had_host = 1;
            path = hc.ok ? hc.tail : STR_EMPTY;
        } else if (proto_rel || (!allow_shorthand && s.data[0] != '/')) {
            return 0;
        }
    }

    while (path.len > 0 && path.data[0] == '/') path = str_slice(path, 1, path.len);
    while (path.len > 0 && path.data[path.len - 1] == '/') path.len--;
    if (path.len == 0) return 0;

    Cut c1 = str_cut(path, '/');
    Str board = c1.head;
    if (board.len == 0 || board.len > PARSE_BOARD_MAX_LEN) return 0;
    for (isize i = 0; i < board.len; ++i) {
        if (!ascii_is_alnum(board.data[i])) return 0;
    }

    if (out_board) *out_board = board;
    if (out_thread) *out_thread = 0;
    if (out_post) *out_post = 0;

    Str frag_search = parse_catalog_frag_search(frag);
    if (!c1.ok || c1.tail.len == 0) {
        if (out_search && frag_search.len > 0) *out_search = frag_search;
        return allow_shorthand || (s.len > 0 && (had_host || s.data[s.len - 1] == '/'));
    }

    Str rest = c1.tail;
    if (str_eq_nocase(rest, STR("catalog")) || str_eq_nocase(rest, STR("catalog.json")) ||
        str_eq_nocase(rest, STR("archive"))) {
        if (out_search && frag_search.len > 0) *out_search = frag_search;
        return 1;
    }
    if (str_starts_with_nocase(rest, STR("catalog/"))) {
        if (out_search) *out_search = str_trim(str_slice(rest, PARSE_CATALOG_PFX_LEN, rest.len));
        return 1;
    }
    b32 had_thread_kw = str_starts_with_nocase(rest, STR("thread/"));
    if (had_thread_kw) rest = str_slice(rest, PARSE_THREAD_KW_LEN, rest.len);
    else if (str_starts_with_nocase(rest, STR("res/"))) {
        had_thread_kw = 1;
        rest = str_slice(rest, PARSE_RES_KW_LEN, rest.len);
    } else if (!allow_shorthand) {
        i64 page_no = 0;
        if (had_host && str_parse_i64(rest, &page_no) && page_no >= 1 && page_no <= PARSE_DEC_BASE) return 1;
        return 0;
    }

    Cut c_slug = str_cut(rest, '/');
    Str id_tok = c_slug.head;
    if (str_ends_with_nocase(id_tok, STR(".json"))) {
        id_tok = str_slice(id_tok, 0, id_tok.len - PARSE_URL_SCAN_TAIL);
    }
    i64 th_no = 0;
    if (!str_parse_i64(id_tok, &th_no) || th_no <= 0) {
        if (allow_shorthand && !had_thread_kw && out_search) {
            *out_search = str_trim(rest);
        }
        return allow_shorthand;
    }
    if (!had_thread_kw && had_host && th_no <= PARSE_DEC_BASE) {
        if (out_search && frag_search.len > 0) *out_search = frag_search;
        return 1;
    }
    if (out_thread) *out_thread = th_no;
    i64 pno = th_no;
    if (frag.len >= 2 && (frag.data[0] == 'p' || frag.data[0] == 'P')) {
        i64 parsed_p = 0;
        if (str_parse_i64(str_slice(frag, 1, frag.len), &parsed_p) && parsed_p > 0) pno = parsed_p;
    }
    if (out_post) *out_post = pno;
    return 1;
}

static inline b32 parse_4chan_ref(Str raw, b32 allow_shorthand,
                                  Str *out_board, i64 *out_thread, i64 *out_post) {
    return parse_4chan_ref_ex(raw, allow_shorthand, out_board, out_thread, out_post, 0);
}

static inline b32 parse_href_post_no(Str href, i64 *out_no) {
    Cut fc = str_cut(href, '#');
    if (fc.ok && fc.tail.len >= 2 && (fc.tail.data[0] == 'p' || fc.tail.data[0] == 'P')) {
        i64 v = 0;
        if (str_parse_i64(str_slice(fc.tail, 1, fc.tail.len), &v) && v > 0) {
            *out_no = v;
            return 1;
        }
    }
    return 0;
}

static inline b32 is_yt_id_char(u8 c) {
    return ascii_is_alnum(c) || c == '-' || c == '_';
}

static inline EmbedKind classify_embed_url(Str url, char out_id[CHAN_EMBED_HANDLE_CAP], b32 *out_is_gif) {
    if (out_id) out_id[0] = 0;
    if (out_is_gif) *out_is_gif = 0;
    ParsedUrl u = url_parse(url);
    if (!u.has_scheme || is_4chan_host(u.host)) return EMBED_NONE;

    if (str_ends_with_nocase(u.path, STR(".gif"))) {
        if (out_is_gif) *out_is_gif = 1;
        return EMBED_IMAGE;
    }
    if (str_ends_with_nocase(u.path, STR(".png")) || str_ends_with_nocase(u.path, STR(".jpg")) ||
        str_ends_with_nocase(u.path, STR(".jpeg")) || str_ends_with_nocase(u.path, STR(".webp"))) {
        return EMBED_IMAGE;
    }
    if (str_eq_nocase(u.host, STR("pbs.twimg.com")) && str_starts_with_nocase(u.path, STR("/media/"))) {
        if (str_contains_nocase(u.query, STR("format=jpg")) || str_contains_nocase(u.query, STR("format=jpeg")) ||
            str_contains_nocase(u.query, STR("format=png")) || str_contains_nocase(u.query, STR("format=webp"))) {
            return EMBED_IMAGE;
        }
    }

    if (str_ends_with_nocase(u.path, STR(".webm")) || str_ends_with_nocase(u.path, STR(".mp4")) ||
        str_ends_with_nocase(u.path, STR(".mov"))  || str_ends_with_nocase(u.path, STR(".m4v")) ||
        str_ends_with_nocase(u.path, STR(".mkv"))  || str_ends_with_nocase(u.path, STR(".ogv"))) {
        return EMBED_VIDEO;
    }

    if (str_eq_nocase(u.host, STR("youtu.be"))) {
        Str seg = (u.path.len > 0 && u.path.data[0] == '/') ? str_slice(u.path, 1, u.path.len) : u.path;
        isize e = 0;
        while (e < seg.len && is_yt_id_char(seg.data[e])) e++;
        if (e >= PARSE_YT_ID_MIN && e <= PARSE_YT_ID_MAX) {
            if (out_id) cstr_copy(out_id, CHAN_EMBED_HANDLE_CAP, str_slice(seg, 0, e));
            return EMBED_YOUTUBE;
        }
    } else if (str_eq_nocase(u.host, STR("youtube.com")) || str_eq_nocase(u.host, STR("m.youtube.com")) ||
               str_eq_nocase(u.host, STR("music.youtube.com")) || str_eq_nocase(u.host, STR("youtube-nocookie.com"))) {
        Str vid = STR_EMPTY;
        if (str_starts_with_nocase(u.path, STR("/watch"))) {
            Str rem = u.query;
            while (rem.len > 0) {
                Cut kv = str_cut(rem, '&');
                if (str_starts_with(kv.head, STR("v="))) {
                    Str val = str_slice(kv.head, 2, kv.head.len);
                    isize e = 0;
                    while (e < val.len && is_yt_id_char(val.data[e])) e++;
                    vid = str_slice(val, 0, e);
                    break;
                }
                if (!kv.ok) break;
                rem = kv.tail;
            }
        } else if (str_starts_with_nocase(u.path, STR("/shorts/")) ||
                   str_starts_with_nocase(u.path, STR("/embed/"))  ||
                   str_starts_with_nocase(u.path, STR("/live/"))) {
            isize off = str_starts_with_nocase(u.path, STR("/shorts/")) ? PARSE_SHORTS_LEN :
                        (str_starts_with_nocase(u.path, STR("/embed/")) ? PARSE_EMBED_LEN : PARSE_LIVE_LEN);
            Str seg = str_slice(u.path, off, u.path.len);
            isize e = 0;
            while (e < seg.len && is_yt_id_char(seg.data[e])) e++;
            vid = str_slice(seg, 0, e);
        }
        if (vid.len >= PARSE_YT_ID_MIN && vid.len <= PARSE_YT_ID_MAX) {
            if (out_id) cstr_copy(out_id, CHAN_EMBED_HANDLE_CAP, vid);
            return EMBED_YOUTUBE;
        }
    }

    if (str_eq_nocase(u.host, STR("x.com")) || str_eq_nocase(u.host, STR("twitter.com")) ||
        str_eq_nocase(u.host, STR("mobile.x.com")) || str_eq_nocase(u.host, STR("mobile.twitter.com")) ||
        str_eq_nocase(u.host, STR("fxtwitter.com")) || str_eq_nocase(u.host, STR("vxtwitter.com")) ||
        str_eq_nocase(u.host, STR("fixupx.com")) || str_eq_nocase(u.host, STR("fixvx.com"))) {
        for (isize i = 0; i + PARSE_STATUS_LEN < u.path.len; ++i) {
            isize off = 0;
            if (str_starts_with_nocase(str_slice(u.path, i, u.path.len), STR("/status/"))) off = i + PARSE_STATUS_LEN;
            else if (i + PARSE_STATUSES_LEN < u.path.len && str_starts_with_nocase(str_slice(u.path, i, u.path.len), STR("/statuses/"))) off = i + PARSE_STATUSES_LEN;
            if (off > 0) {
                isize d = off;
                while (d < u.path.len && ascii_is_digit(u.path.data[d])) d++;
                if (d > off && (d - off) <= PARSE_X_ID_MAX) {
                    if (out_id) cstr_copy(out_id, CHAN_EMBED_HANDLE_CAP, str_slice(u.path, off, d));
                    return EMBED_X;
                }
            }
        }
    }
    return EMBED_NONE;
}

/* ============================================================================
 * HTML Entity Unescaping & 4chan Comment Parser
 * ============================================================================ */

static inline isize html_unescape_into(u8 *dst, isize dst_cap, Str src) {
    isize out = 0;
    for (isize i = 0; i < src.len && out < dst_cap; ) {
        if (src.data[i] == '&') {
            isize semi = -1;
            isize lim = isize_min(src.len, i + PARSE_ENTITY_MAX_LEN);
            for (isize j = i + 1; j < lim; ++j) {
                if (src.data[j] == ';') {
                    semi = j;
                    break;
                }
            }
            if (semi > i + 1) {
                Str ent = str_slice(src, i + 1, semi);
                u32 cp = 0;
                b32 matched = 1;
                if (str_eq(ent, STR("gt")))        cp = '>';
                else if (str_eq(ent, STR("lt")))   cp = '<';
                else if (str_eq(ent, STR("amp")))  cp = '&';
                else if (str_eq(ent, STR("quot"))) cp = '"';
                else if (str_eq(ent, STR("apos"))) cp = '\'';
                else if (str_eq(ent, STR("nbsp"))) cp = ' ';
                else if (ent.len >= 2 && ent.data[0] == '#') {
                    b32 is_hex = (ent.data[1] == 'x' || ent.data[1] == 'X');
                    u32 v = 0;
                    b32 ok = (ent.len > (is_hex ? 2 : 1));
                    for (isize k = is_hex ? 2 : 1; k < ent.len; ++k) {
                        u8 c = ent.data[k];
                        if (c >= '0' && c <= '9') v = (is_hex ? (v << PARSE_WWW_LEN) : (v * (u32)PARSE_DEC_BASE)) + (u32)(c - '0');
                        else if (is_hex && c >= 'a' && c <= 'f') v = (v << PARSE_WWW_LEN) | (u32)(c - 'a' + PARSE_DEC_BASE);
                        else if (is_hex && c >= 'A' && c <= 'F') v = (v << PARSE_WWW_LEN) | (u32)(c - 'A' + PARSE_DEC_BASE);
                        else {
                            ok = 0;
                            break;
                        }
                    }
                    static const u32 kUnicodeMax = 0x10FFFFu;
                    static const u32 kSurrogateLo = 0xD800u;
                    static const u32 kSurrogateHi = 0xDFFFu;
                    if (ok && v > 0 && v <= kUnicodeMax && !(v >= kSurrogateLo && v <= kSurrogateHi)) cp = v;
                    else matched = 0;
                } else {
                    matched = 0;
                }
                if (matched) {
                    u8 enc[PARSE_UTF8_ENC_CAP];
                    isize en = utf8_encode(cp, enc);
                    if (out + en <= dst_cap) {
                        mem_copy(dst + out, enc, (usize)en);
                        out += en;
                    }
                    i = semi + 1;
                    continue;
                }
            }
        }
        dst[out++] = src.data[i++];
    }
    return out;
}

static inline Str html_unescape(Arena *a, Str src) {
    if (src.len <= 0) return STR_EMPTY;
    b32 has_amp = 0;
    for (isize i = 0; i < src.len; ++i) {
        if (src.data[i] == '&') {
            has_amp = 1;
            break;
        }
    }
    if (!has_amp) return str_clone(a, src);
    u8 *buf = arena_push_raw(a, u8, src.len + 1);
    isize n = html_unescape_into(buf, src.len, src);
    buf[n] = 0;
    return str_make(buf, n);
}

static inline Str html_strip_teaser(Arena *a, Str com_html, isize max_chars) {
    static const u8 kUtf8ContMask = 0xC0u;
    static const u8 kUtf8ContVal  = 0x80u;
    static const u8 kEllip0 = 0xE2;
    static const u8 kEllip1 = 0x80;
    static const u8 kEllip2 = 0xA6;
    if (com_html.len <= 0) return STR_EMPTY;
    u8 *tmp = arena_push_raw(a, u8, com_html.len + PARSE_UTF8_ENC_CAP);
    isize out = 0;
    b32 prev_space = 1;
    for (isize i = 0; i < com_html.len && out < max_chars + PARSE_TEASER_PAD; ) {
        if (com_html.data[i] == '<') {
            isize gt = i + 1;
            while (gt < com_html.len && com_html.data[gt] != '>') gt++;
            Str tag = str_slice(com_html, i + 1, gt);
            if (str_starts_with_nocase(tag, STR("br")) && !prev_space && out < max_chars + PARSE_TEASER_PAD) {
                tmp[out++] = ' ';
                prev_space = 1;
            }
            i = (gt < com_html.len) ? gt + 1 : com_html.len;
            continue;
        }
        isize start = i;
        while (i < com_html.len && com_html.data[i] != '<') i++;
        Str chunk = str_slice(com_html, start, i);
        u8 dec[PARSE_TEASER_DEC_CAP];
        isize pos = 0;
        while (pos < chunk.len && out < max_chars + PARSE_TEASER_PAD) {
            isize take = isize_min(chunk.len - pos, PARSE_TEASER_CHUNK);
            for (isize back = 0; back < PARSE_TEASER_BACKTRACK && take > 1 && pos + take < chunk.len; ++back) {
                if (chunk.data[pos + take - 1 - back] == '&') {
                    take -= (back + 1);
                    break;
                }
                if (chunk.data[pos + take - 1 - back] == ';') break;
            }
            isize dn = html_unescape_into(dec, (isize)sizeof(dec), str_slice(chunk, pos, pos + take));
            for (isize k = 0; k < dn && out < max_chars + PARSE_TEASER_PAD; ++k) {
                u8 c = dec[k];
                if (ascii_is_space(c)) {
                    if (!prev_space) {
                        tmp[out++] = ' ';
                        prev_space = 1;
                    }
                } else {
                    tmp[out++] = c;
                    prev_space = 0;
                }
            }
            pos += take;
        }
    }
    while (out > 0 && tmp[out - 1] == ' ') out--;
    if (out > max_chars) {
        out = max_chars;
        while (out > 0 && (tmp[out] & kUtf8ContMask) == kUtf8ContVal) out--;
        while (out > 0 && tmp[out - 1] == ' ') out--;
        if (out + PARSE_ELLIP_LEN <= com_html.len + PARSE_UTF8_ENC_CAP) {
            tmp[out++] = kEllip0;
            tmp[out++] = kEllip1;
            tmp[out++] = kEllip2;
        }
    }
    tmp[out] = 0;
    return str_make(tmp, out);
}

static inline Str html_extract_attr(Str tag_body, Str attr_name) {
    isize i = 0;
    while (i < tag_body.len) {
        while (i < tag_body.len && ascii_is_space(tag_body.data[i])) i++;
        isize k0 = i;
        while (i < tag_body.len && !ascii_is_space(tag_body.data[i]) && tag_body.data[i] != '=' && tag_body.data[i] != '/') i++;
        Str key = str_slice(tag_body, k0, i);
        while (i < tag_body.len && ascii_is_space(tag_body.data[i])) i++;
        if (i < tag_body.len && tag_body.data[i] == '=') {
            i++;
            while (i < tag_body.len && ascii_is_space(tag_body.data[i])) i++;
            Str val = STR_EMPTY;
            if (i < tag_body.len && (tag_body.data[i] == '"' || tag_body.data[i] == '\'')) {
                u8 q = tag_body.data[i++];
                isize v0 = i;
                while (i < tag_body.len && tag_body.data[i] != q) i++;
                val = str_slice(tag_body, v0, i);
                if (i < tag_body.len) i++;
            } else {
                isize v0 = i;
                while (i < tag_body.len && !ascii_is_space(tag_body.data[i])) i++;
                val = str_slice(tag_body, v0, i);
            }
            if (str_eq_nocase(key, attr_name)) return val;
        }
    }
    return STR_EMPTY;
}

static inline void emit_text_with_urls(Arena *a, CommentTokenSlice *toks,
                                       Str text, TokenKind base_kind, i32 spoiler_id) {
    isize pos = 0;
    while (pos < text.len) {
        isize found = -1;
        b32 is_bare_www = 0;
        for (isize i = pos; i + PARSE_URL_SCAN_TAIL < text.len; ++i) {
            u8 ch = ascii_lower(text.data[i]);
            if (ch == 'h' &&
                (str_starts_with_nocase(str_slice(text, i, text.len), STR("https://")) ||
                 str_starts_with_nocase(str_slice(text, i, text.len), STR("http://")))) {
                found = i;
                is_bare_www = 0;
                break;
            }
            if (ch == 'w' &&
                (i == pos || ascii_is_space(text.data[i - 1]) || text.data[i - 1] == '(' || text.data[i - 1] == '[') &&
                str_starts_with_nocase(str_slice(text, i, text.len), STR("www.")) &&
                i + PARSE_WWW_SCAN_TAIL < text.len && ascii_is_alnum(text.data[i + PARSE_WWW_LEN])) {
                found = i;
                is_bare_www = 1;
                break;
            }
        }
        if (found < 0) {
            if (pos < text.len) {
                CommentToken *t = ctok_slice_push(a, toks);
                t->kind = base_kind;
                t->spoiler_id = spoiler_id;
                t->text = str_slice(text, pos, text.len);
            }
            break;
        }
        if (found > pos) {
            CommentToken *t = ctok_slice_push(a, toks);
            t->kind = base_kind;
            t->spoiler_id = spoiler_id;
            t->text = str_slice(text, pos, found);
        }
        isize end = found;
        while (end < text.len && !ascii_is_space(text.data[end]) &&
               text.data[end] != '<' && text.data[end] != '>' &&
               text.data[end] != '"' && text.data[end] != '\'') {
            end++;
        }
        isize trim_end = end;
        while (trim_end > found) {
            u8 c = text.data[trim_end - 1];
            if (c == '.' || c == ',' || c == ';' || c == ':' || c == '!' || c == '?' || c == ')' || c == ']') trim_end--;
            else break;
        }
        if (trim_end > found) {
            CommentToken *t = ctok_slice_push(a, toks);
            t->kind = TOK_URL;
            t->spoiler_id = spoiler_id;
            t->text = str_slice(text, found, trim_end);
            t->url  = is_bare_www ? str_fmt(a, "https://%.*s", (i32)t->text.len, t->text.cdata) : t->text;
        }
        if (end > trim_end) {
            CommentToken *t = ctok_slice_push(a, toks);
            t->kind = base_kind;
            t->spoiler_id = spoiler_id;
            t->text = str_slice(text, trim_end, end);
        }
        pos = end;
    }
}

typedef struct {
    Str tag;
    Str cls;
    Str href;
} HtmlTagCtx;

#define CHAN_CODEBLOCK_PARSE_ONLY
#include "app/chan_codeblock.h"
#undef CHAN_CODEBLOCK_PARSE_ONLY

static inline void parse_comment_tokens_ex(Arena *a, Str com_html, Str board_code, i64 op_no,
                                           CommentToken **out_tokens, isize *out_count,
                                           CodeBlock **out_blocks, isize *out_block_count) {
    *out_tokens = 0;
    *out_count = 0;
    if (out_blocks) *out_blocks = 0;
    if (out_block_count) *out_block_count = 0;
    if (com_html.len <= 0) return;

    u8 *clean = arena_push_raw(a, u8, com_html.len + 1);
    isize clen = 0;
    for (isize i = 0; i < com_html.len; ) {
        if (com_html.data[i] == '<' && i + PARSE_WBR_LEN < com_html.len &&
            ascii_lower(com_html.data[i + 1]) == 'w' &&
            ascii_lower(com_html.data[i + 2]) == 'b' &&
            ascii_lower(com_html.data[i + PARSE_ELLIP_LEN]) == 'r') {
            isize gt = i + PARSE_WBR_LEN;
            while (gt < com_html.len && com_html.data[gt] != '>') gt++;
            if (gt < com_html.len) {
                i = gt + 1;
                continue;
            }
        }
        clean[clen++] = com_html.data[i++];
    }
    clean[clen] = 0;
    Str src = str_make(clean, clen);

    CommentTokenSlice toks = {0};
    CodeBlockSlice blocks = {0};
    CodeBlockSlice *blocks_ptr = out_blocks ? &blocks : 0;
    HtmlTagCtx stack[PARSE_TAG_STACK_CAP];
    isize depth = 0;
    i32 spoiler_counter = 0;
    i32 active_spoiler = 0;
    i32 code_depth = 0;
    b32 code_is_pre = 0;
    i32 code_spoiler = 0;
    ArenaTemp code_scratch = {0};
    u8 *code_buf = 0;
    isize code_len = 0;
    isize code_cap = 0;

    for (isize i = 0; i < src.len; ) {
        if (src.data[i] == '<') {
            isize gt = i + 1;
            while (gt < src.len && src.data[gt] != '>') gt++;
            Str inner = str_trim(str_slice(src, i + 1, gt));
            i = (gt < src.len) ? gt + 1 : src.len;
            if (inner.len == 0) continue;

            if (inner.data[0] == '/') {
                Str ename = str_trim(str_slice(inner, 1, inner.len));
                if (code_depth > 0) {
                    if (str_eq_nocase(ename, STR("pre")) || str_eq_nocase(ename, STR("code"))) {
                        code_depth--;
                        if (code_depth == 0) {
                            parse_flush_code_block(a, &toks, blocks_ptr, str_make(code_buf, code_len), code_is_pre, code_spoiler);
                            code_len = 0;
                        }
                    }
                    continue;
                }
                for (isize k = depth - 1; k >= 0; --k) {
                    if (str_eq_nocase(stack[k].tag, ename)) {
                        if (str_eq_nocase(ename, STR("s"))) active_spoiler = 0;
                        for (isize m = k; m + 1 < depth; ++m) stack[m] = stack[m + 1];
                        depth--;
                        break;
                    }
                }
            } else {
                isize sp = 0;
                while (sp < inner.len && !ascii_is_space(inner.data[sp]) && inner.data[sp] != '/') sp++;
                Str tname = str_slice(inner, 0, sp);
                Str attrs = str_slice(inner, sp, inner.len);
                b32 is_pre_tag = str_eq_nocase(tname, STR("pre"));
                b32 is_code_tag = str_eq_nocase(tname, STR("code"));
                if (code_depth > 0) {
                    if (str_eq_nocase(tname, STR("br"))) {
                        if (code_buf && code_len < code_cap) code_buf[code_len++] = '\n';
                    } else if ((is_pre_tag || is_code_tag) && inner.data[inner.len - 1] != '/') {
                        code_depth++;
                    }
                    continue;
                }
                if (str_eq_nocase(tname, STR("br"))) {
                    CommentToken *t = ctok_slice_push(a, &toks);
                    t->kind = TOK_NEWLINE;
                    t->text = STR("\n");
                    continue;
                }
                if (inner.data[inner.len - 1] == '/') continue;
                if (is_pre_tag || is_code_tag) {
                    if (!code_buf) {
                        code_scratch = scratch_begin(&a, 1);
                        code_cap = src.len + 1;
                        code_buf = arena_push_raw(code_scratch.arena, u8, code_cap);
                    }
                    code_depth = 1;
                    code_is_pre = is_pre_tag;
                    code_spoiler = active_spoiler;
                    code_len = 0;
                    continue;
                }
                if (str_eq_nocase(tname, STR("s"))) {
                    spoiler_counter++;
                    active_spoiler = spoiler_counter;
                }
                if (depth < countof(stack)) {
                    HtmlTagCtx ctx = { tname, html_extract_attr(attrs, STR("class")), html_extract_attr(attrs, STR("href")) };
                    stack[depth++] = ctx;
                }
            }
            continue;
        }

        isize start = i;
        while (i < src.len && src.data[i] != '<') i++;
        Str raw = str_slice(src, start, i);
        if (raw.len == 0) continue;
        if (code_depth > 0) {
            code_len = parse_code_append_raw(code_buf, code_len, code_cap, raw);
            continue;
        }
        Str text = html_unescape(a, raw);
        if (text.len == 0) continue;

        b32 in_quote = 0;
        b32 in_deadlink = 0;
        b32 in_bold = 0;
        b32 in_link = 0;
        Str link_cls = STR_EMPTY;
        Str link_href = STR_EMPTY;
        for (isize k = 0; k < depth; ++k) {
            if (str_eq_nocase(stack[k].tag, STR("a"))) {
                in_link = 1;
                link_cls = stack[k].cls;
                link_href = stack[k].href;
            } else if (str_eq_nocase(stack[k].tag, STR("span"))) {
                if (str_contains_nocase(stack[k].cls, STR("quote")))    in_quote = 1;
                if (str_contains_nocase(stack[k].cls, STR("deadlink"))) in_deadlink = 1;
            } else if (str_eq_nocase(stack[k].tag, STR("b")) || str_eq_nocase(stack[k].tag, STR("strong"))) {
                in_bold = 1;
            }
        }

        if (in_link) {
            Str trimmed = str_trim(text);
            b32 is_ql = str_contains_nocase(link_cls, STR("quotelink")) ||
                        (trimmed.len >= PARSE_QL_MIN_LEN && trimmed.data[0] == '>' && trimmed.data[1] == '>');
            if (is_ql) {
                Str cboard = STR_EMPTY;
                i64 cthread = 0;
                i64 cpost = 0;
                b32 is_cross = parse_4chan_ref(link_href, 0, &cboard, &cthread, &cpost);
                if (!is_cross && board_code.len > 0) {
                    Cut fc = str_cut(str_trim(link_href), '#');
                    i64 rel_th = 0;
                    if (fc.head.len > 0 && str_parse_i64(fc.head, &rel_th) && rel_th > 0) {
                        i64 rel_pno = rel_th;
                        if (fc.ok) (void)parse_href_post_no(link_href, &rel_pno);
                        if (op_no <= 0 || rel_th != op_no) {
                            is_cross = 1;
                            cboard = board_code;
                            cthread = rel_th;
                            cpost = rel_pno;
                        }
                    }
                }
                if (is_cross && cthread > 0 && op_no > 0 && cthread == op_no &&
                    board_code.len > 0 && str_eq_nocase(cboard, board_code)) {
                    is_cross = 0;
                }
                if (is_cross) {
                    CommentToken *t = ctok_slice_push(a, &toks);
                    t->kind = TOK_CROSSLINK;
                    t->spoiler_id = active_spoiler;
                    t->text = (cthread > 0)
                                  ? str_fmt(a, "%.*s  (Cross-thread)", (i32)text.len, text.cdata)
                                  : text;
                    t->target_board = str_clone(a, cboard);
                    t->target_thread = cthread;
                    t->target_no = cpost;
                    continue;
                }
                i64 pno = 0;
                if (parse_href_post_no(link_href, &pno) ||
                    (trimmed.len >= PARSE_QL_MIN_LEN && trimmed.data[0] == '>' && trimmed.data[1] == '>' &&
                     str_parse_i64(str_slice(trimmed, 2, trimmed.len), &pno))) {
                    CommentToken *t = ctok_slice_push(a, &toks);
                    t->kind = TOK_QUOTELINK;
                    t->spoiler_id = active_spoiler;
                    t->target_no = pno;
                    t->text = (op_no > 0 && pno == op_no) ? str_fmt(a, "%.*s (OP)", (i32)text.len, text.cdata) : text;
                    continue;
                }
            }
            if (str_starts_with_nocase(link_href, STR("http://")) || str_starts_with_nocase(link_href, STR("https://"))) {
                CommentToken *t = ctok_slice_push(a, &toks);
                t->kind = TOK_URL;
                t->spoiler_id = active_spoiler;
                t->text = text;
                t->url  = html_unescape(a, link_href);
                continue;
            }
        }

        if (in_deadlink) {
            CommentToken *t = ctok_slice_push(a, &toks);
            t->kind = TOK_DEADLINK;
            t->spoiler_id = active_spoiler;
            t->text = text;
            continue;
        }
        TokenKind base = in_quote ? TOK_QUOTE : (in_bold ? TOK_BOLD : (active_spoiler > 0 ? TOK_SPOILER : TOK_TEXT));
        emit_text_with_urls(a, &toks, text, base, active_spoiler);
    }

    if (code_depth > 0 && code_len > 0) {
        parse_flush_code_block(a, &toks, blocks_ptr, str_make(code_buf, code_len), code_is_pre, code_spoiler);
    }
    if (code_buf) scratch_end(code_scratch);

    *out_tokens = toks.data;
    *out_count  = toks.len;
    if (out_blocks) *out_blocks = blocks.data;
    if (out_block_count) *out_block_count = blocks.len;
}

static inline void parse_comment_tokens(Arena *a, Str com_html, Str board_code, i64 op_no,
                                        CommentToken **out_tokens, isize *out_count) {
    parse_comment_tokens_ex(a, com_html, board_code, op_no, out_tokens, out_count, 0, 0);
}

/* ============================================================================
 * Post Finalizer & Arena-Only O(N) Backlinks Builder (uses generated PostIdxMap!)
 * ============================================================================ */

static inline b32 post_name_is_searchable(Str name) {
    Str trimmed = str_trim(name);
    return trimmed.len > 0 && !str_eq(trimmed, STR("Anonymous"));
}

static inline void post_finalize(Arena *a, Post *p, Str board_code, i64 op_no, b32 parse_tokens) {
    p->board = board_code;
    if (p->name.len == 0) p->name = STR("Anonymous");

    if (post_has_media(p)) {
        p->thumb_url  = str_fmt(a, "https://i.4cdn.org/%.*s/%lld%s",
                                (i32)board_code.len, board_code.cdata, p->tim, "s.jpg");
        p->media_url  = str_fmt(a, "https://i.4cdn.org/%.*s/%lld%.*s",
                                (i32)board_code.len, board_code.cdata, p->tim,
                                (i32)p->ext.len, p->ext.cdata);
        p->thumb_hash = hash64_str(p->thumb_url);
        p->media_hash = hash64_str(p->media_url);

        if (p->filename.len > 0) {
            p->display_fname = str_fmt(a, "%.*s%.*s", (i32)p->filename.len, p->filename.cdata,
                                       (i32)p->ext.len, p->ext.cdata);
        } else {
            p->display_fname = str_fmt(a, "%lld%.*s", p->tim, (i32)p->ext.len, p->ext.cdata);
        }

        char sz_buf[PARSE_SIZE_BUF_CAP];
        if (p->fsize < PARSE_BYTES_PER_KB) cstr_fmt(sz_buf, (isize)sizeof(sz_buf), "%lld B", p->fsize);
        else if (p->fsize < PARSE_BYTES_PER_KB * PARSE_BYTES_PER_KB) cstr_fmt(sz_buf, (isize)sizeof(sz_buf), "%lld KB", p->fsize / PARSE_BYTES_PER_KB);
        else cstr_fmt(sz_buf, (isize)sizeof(sz_buf), "%.2f MB", (f64)p->fsize / ((f64)PARSE_BYTES_PER_KB * (f64)PARSE_BYTES_PER_KB));

        p->file_meta_str = (p->w > 0 && p->h > 0)
                               ? str_fmt(a, "(%s, %dx%d)", sz_buf, p->w, p->h)
                               : str_fmt(a, "(%s)", sz_buf);
    }

    p->teaser = html_strip_teaser(a, p->com_raw, PARSE_TEASER_MAX);
    if (parse_tokens && p->com_raw.len > 0) {
        parse_comment_tokens_ex(a, p->com_raw, board_code, op_no,
                                &p->tokens, &p->token_count,
                                &p->code_blocks, &p->code_block_count);
    }
    if (p->token_count > 0) {
        isize total_len = 0;
        for (isize ti = 0; ti < p->token_count; ++ti) total_len += p->tokens[ti].text.len;
        if (total_len > 0) {
            u8 *buf = arena_push_raw(a, u8, total_len + 1);
            isize off = 0;
            for (isize ti = 0; ti < p->token_count; ++ti) {
                Str tt = p->tokens[ti].text;
                if (tt.len > 0) {
                    mem_copy(buf + off, tt.data, (usize)tt.len);
                    off += tt.len;
                }
            }
            buf[off] = 0;
            p->com_plain = str_make(buf, off);
        }
    }

    Str sname = post_name_is_searchable(p->name) ? p->name : STR_EMPTY;
    p->search_blob = str_fmt(a, "%lld %.*s %.*s %.*s %.*s %.*s %.*s",
                             p->no,
                             (i32)p->sub.len, p->sub.cdata,
                             (i32)sname.len, sname.cdata,
                             (i32)p->trip.len, p->trip.cdata,
                             (i32)p->poster_id.len, p->poster_id.cdata,
                             (i32)p->filename.len, p->filename.cdata,
                             (i32)p->teaser.len, p->teaser.cdata);
}

static inline isize collect_unique_quote_targets(const ThreadData *td, const Post *p, i32 out_idxs[PARSE_QUOTE_TARGET_CAP]) {
    i64 seen[PARSE_QUOTE_TARGET_CAP];
    isize seen_n = 0;
    isize out_n = 0;
    for (isize t = 0; t < p->token_count; ++t) {
        if (p->tokens[t].kind != TOK_QUOTELINK) continue;
        i64 target = p->tokens[t].target_no;
        if (target == p->no) continue;
        b32 dup = 0;
        for (isize s = 0; s < seen_n; ++s) {
            if (seen[s] == target) {
                dup = 1;
                break;
            }
        }
        if (dup) continue;
        if (seen_n < countof(seen)) seen[seen_n++] = target;
        i32 tidx = thread_find_post_idx(td, target);
        if (tidx >= 0 && out_n < PARSE_QUOTE_TARGET_CAP) out_idxs[out_n++] = tidx;
    }
    return out_n;
}

static inline void thread_build_index_and_backlinks(ThreadData *td) {
    Arena *a = &td->arena;
    isize n = td->post_count;
    if (n <= 0) return;

    post_idx_map_init(a, &td->idx_map, n);
    for (isize i = 0; i < n; ++i) {
        i64 no = td->posts[i].no;
        if (no > 0) post_idx_map_put(&td->idx_map, no, (i32)i);
    }

    i32 *counts = arena_push(a, i32, n);
    for (isize i = 0; i < n; ++i) {
        i32 targets[PARSE_QUOTE_TARGET_CAP];
        isize tn = collect_unique_quote_targets(td, &td->posts[i], targets);
        for (isize k = 0; k < tn; ++k) counts[targets[k]]++;
    }

    isize total_bl = 0;
    for (isize i = 0; i < n; ++i) total_bl += counts[i];

    i64 *bl_pool = total_bl > 0 ? arena_push(a, i64, total_bl) : 0;
    isize cursor = 0;
    for (isize i = 0; i < n; ++i) {
        if (counts[i] > 0) {
            td->posts[i].backlinks = bl_pool + cursor;
            cursor += counts[i];
        }
        td->posts[i].backlink_count = 0;
    }

    for (isize i = 0; i < n; ++i) {
        i64 src_no = td->posts[i].no;
        i32 targets[PARSE_QUOTE_TARGET_CAP];
        isize tn = collect_unique_quote_targets(td, &td->posts[i], targets);
        for (isize k = 0; k < tn; ++k) {
            i32 tidx = targets[k];
            if (td->posts[tidx].backlink_count < counts[tidx]) {
                td->posts[tidx].backlinks[td->posts[tidx].backlink_count++] = src_no;
            }
        }
    }
}
