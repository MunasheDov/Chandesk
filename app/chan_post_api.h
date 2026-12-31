#pragma once

/*
 * app/chan_post_api.h — 4chan Manual CAPTCHA JSON Parser, Multipart Post Builder & HTML Response Parser.
 * Pure C11, zero libc, zero POSIX, zero OS headers. Unit-tested directly in app/test_core.c.
 */

#include "base/base_json.h"
#include "base/base_codec.h"

enum {
    CHAN_CAPTCHA_CHAL_CAP  = 512,
    CHAN_CAPTCHA_ERR_CAP   = 256,
    CHAN_POST_ERR_CAP      = 256,
    CHAN_POST_PWD_CAP      = 24,
    CHAN_POST_PASS_CAP     = 128,
    CHAN_POST_NAME_CAP     = 128,
    CHAN_POST_OPT_CAP      = 128,
    CHAN_POST_SUB_CAP      = 160,
    CHAN_POST_FNAME_CAP    = 160,
    CHAN_POST_MAX_UPLOAD   = 16 * 1024 * 1024,
    CHAN_POST_MAX_FILESIZE = 4194304,
    CHAN_POST_NUM_CAP      = 32,
    CHAN_ENT_QUOT_SKIP     = 5,
    CHAN_ENT_AMP_SKIP      = 4,
    CHAN_ENT_LTGT_SKIP     = 3,
    CHAN_ENT_APOS_SKIP     = 5,
    CHAN_THREAD_PFX_LEN    = 12,
    CHAN_NO_PFX_LEN        = 3,
    CHAN_HTTP_FORBIDDEN    = 403,
};

typedef struct {
    char  challenge[CHAN_CAPTCHA_CHAL_CAP];
    char  error[CHAN_CAPTCHA_ERR_CAP];
    i32   ttl_sec;
    i32   cd_sec;
    i32   img_w;
    i32   img_h;
    i32   bg_w;
    b32   noop;
    u8   *img_png;
    isize img_png_len;
    u8   *bg_png;
    isize bg_png_len;
} ChanCaptchaData;

static inline void chan_captcha_data_free(ChanCaptchaData *cd) {
    if (!cd) return;
    os_mem_free(cd->img_png);
    os_mem_free(cd->bg_png);
    mem_zero(cd, sizeof(*cd));
}

static inline b32 chan_parse_captcha_json(Str json, ChanCaptchaData *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    if (!json.data || json.len <= 0) {
        cstr_copy_cstr(out->error, (isize)sizeof(out->error), "Empty CAPTCHA response");
        return 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    JsonReader jr = json_reader_make(json);
    if (!json_obj_begin(&jr)) {
        scratch_end(scratch);
        cstr_copy_cstr(out->error, (isize)sizeof(out->error), "Invalid CAPTCHA JSON");
        return 0;
    }

    Str img_b64 = STR_EMPTY;
    Str bg_b64 = STR_EMPTY;
    Str key = STR_EMPTY;
    while (json_obj_next(&jr, &key)) {
        if (str_eq(key, STR("challenge"))) {
            Str chal = json_read_string(&jr, scratch.arena);
            cstr_copy(out->challenge, (isize)sizeof(out->challenge), chal);
            out->noop = str_eq_nocase(chal, STR("noop"));
        } else if (str_eq(key, STR("error"))) {
            Str err = json_read_string(&jr, scratch.arena);
            cstr_copy(out->error, (isize)sizeof(out->error), err);
        } else if (str_eq(key, STR("ttl"))) {
            out->ttl_sec = (i32)json_read_i64(&jr);
        } else if (str_eq(key, STR("cd"))) {
            out->cd_sec = (i32)json_read_i64(&jr);
        } else if (str_eq(key, STR("img_width"))) {
            out->img_w = (i32)json_read_i64(&jr);
        } else if (str_eq(key, STR("img_height"))) {
            out->img_h = (i32)json_read_i64(&jr);
        } else if (str_eq(key, STR("bg_width"))) {
            out->bg_w = (i32)json_read_i64(&jr);
        } else if (str_eq(key, STR("img"))) {
            img_b64 = json_read_string(&jr, scratch.arena);
        } else if (str_eq(key, STR("bg"))) {
            bg_b64 = json_read_string(&jr, scratch.arena);
        } else {
            json_skip_value(&jr);
        }
    }

    if (img_b64.len > 0) {
        (void)base64_decode_alloc(img_b64, &out->img_png, &out->img_png_len);
    }
    if (bg_b64.len > 0) {
        (void)base64_decode_alloc(bg_b64, &out->bg_png, &out->bg_png_len);
    }

    scratch_end(scratch);
    return (out->challenge[0] != 0 || out->cd_sec > 0 || out->error[0] != 0);
}

static inline const char *chan_infer_media_mime(Str filename) {
    if (str_ends_with_nocase(filename, STR(".png")))  return "image/png";
    if (str_ends_with_nocase(filename, STR(".jpg")))  return "image/jpeg";
    if (str_ends_with_nocase(filename, STR(".jpeg"))) return "image/jpeg";
    if (str_ends_with_nocase(filename, STR(".gif")))  return "image/gif";
    if (str_ends_with_nocase(filename, STR(".webp"))) return "image/webp";
    if (str_ends_with_nocase(filename, STR(".webm"))) return "video/webm";
    if (str_ends_with_nocase(filename, STR(".mp4")))  return "video/mp4";
    return 0;
}

static inline b32 chan_filename_is_video(Str filename) {
    return str_ends_with_nocase(filename, STR(".webm")) || str_ends_with_nocase(filename, STR(".mp4"));
}

typedef struct {
    char board[CHAN_BOARD_CAP];
    i64  resto;
    char name[CHAN_POST_NAME_CAP];
    char options[CHAN_POST_OPT_CAP];
    char subject[CHAN_POST_SUB_CAP];
    char comment[BASE_TEXTAREA_CAP];
    char file_path[PATH_CAP];
    char file_name[CHAN_POST_FNAME_CAP];
    b32  spoiler;
    char captcha_challenge[CHAN_CAPTCHA_CHAL_CAP];
    char captcha_response[CHAN_CAPTCHA_CHAL_CAP];
    char pass_cookie[CHAN_POST_PASS_CAP];
    char pwd[CHAN_POST_PWD_CAP];
} ChanPostForm;

static inline b32 chan_build_post_multipart(HttpMultipart *mp, const ChanPostForm *f,
                                            const u8 *file_bytes, isize file_len,
                                            u64 seed, char *out_ct, isize ct_cap) {
    if (!mp || !f) return 0;
    http_mp_init(mp, seed);
    if (!http_mp_add_field(mp, "mode", STR("regist"))) return 0;

    char max_sz[CHAN_POST_NUM_CAP];
    cstr_fmt(max_sz, (isize)sizeof(max_sz), "%d", (i32)CHAN_POST_MAX_FILESIZE);
    if (!http_mp_add_field(mp, "MAX_FILE_SIZE", str_from_cstr(max_sz))) return 0;

    if (f->resto > 0) {
        char resto_s[CHAN_POST_NUM_CAP];
        cstr_fmt(resto_s, (isize)sizeof(resto_s), "%lld", f->resto);
        if (!http_mp_add_field(mp, "resto", str_from_cstr(resto_s))) return 0;
    } else {
        if (!http_mp_add_field(mp, "sub", str_from_cstr(f->subject))) return 0;
    }

    if (!http_mp_add_field(mp, "name", str_from_cstr(f->name))) return 0;
    if (!http_mp_add_field(mp, "email", str_from_cstr(f->options))) return 0;
    if (!http_mp_add_field(mp, "com", str_from_cstr(f->comment))) return 0;
    if (!http_mp_add_field(mp, "pwd", str_from_cstr(f->pwd[0] ? f->pwd : "chandesk"))) return 0;

    if (f->captcha_challenge[0] && !str_eq_nocase(str_from_cstr(f->captcha_challenge), STR("noop"))) {
        if (!http_mp_add_field(mp, "t-challenge", str_from_cstr(f->captcha_challenge))) return 0;
        if (!http_mp_add_field(mp, "t-response", str_from_cstr(f->captcha_response))) return 0;
    }

    if (file_bytes && file_len > 0) {
        if (f->spoiler) {
            if (!http_mp_add_field(mp, "spoiler", STR("on"))) return 0;
        }
        const char *fn = f->file_name[0] ? f->file_name : "upload.png";
        const char *mime = chan_infer_media_mime(str_from_cstr(fn));
        if (!mime) mime = "application/octet-stream";
        if (!http_mp_add_file(mp, "upfile", fn, mime, file_bytes, file_len)) return 0;
    }

    return http_mp_finish(mp, out_ct, ct_cap);
}

typedef struct {
    b32  ok;
    i64  thread_no;
    i64  post_no;
    char error[CHAN_POST_ERR_CAP];
} ChanPostReplyInfo;

static inline void chan_strip_html_into(Str html, char *dst, isize cap) {
    if (!dst || cap <= 0) return;
    isize w = 0;
    b32 in_tag = 0;
    b32 prev_sp = 1;
    for (isize i = 0; i < html.len && w + 1 < cap; ++i) {
        u8 ch = html.data[i];
        if (ch == '<') {
            in_tag = 1;
            continue;
        }
        if (ch == '>') {
            in_tag = 0;
            continue;
        }
        if (in_tag) continue;
        if (ch == '&') {
            Str rem = str_slice(html, i, html.len);
            if (str_starts_with(rem, STR("&quot;"))) {
                dst[w++] = '"';
                i += CHAN_ENT_QUOT_SKIP;
                prev_sp = 0;
                continue;
            }
            if (str_starts_with(rem, STR("&amp;"))) {
                dst[w++] = '&';
                i += CHAN_ENT_AMP_SKIP;
                prev_sp = 0;
                continue;
            }
            if (str_starts_with(rem, STR("&lt;"))) {
                dst[w++] = '<';
                i += CHAN_ENT_LTGT_SKIP;
                prev_sp = 0;
                continue;
            }
            if (str_starts_with(rem, STR("&gt;"))) {
                dst[w++] = '>';
                i += CHAN_ENT_LTGT_SKIP;
                prev_sp = 0;
                continue;
            }
            if (str_starts_with(rem, STR("&#039;"))) {
                dst[w++] = '\'';
                i += CHAN_ENT_APOS_SKIP;
                prev_sp = 0;
                continue;
            }
        }
        if (ch == '\r' || ch == '\n' || ch == '\t' || ch == ' ') {
            if (!prev_sp) dst[w++] = ' ';
            prev_sp = 1;
        } else {
            dst[w++] = (char)ch;
            prev_sp = 0;
        }
    }
    while (w > 0 && dst[w - 1] == ' ') w--;
    dst[w] = 0;
}

static inline b32 chan_parse_post_response(Str html, i32 http_status, ChanPostReplyInfo *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    if (http_status == HTTP_TOO_MANY_REQUESTS) {
        cstr_copy_cstr(out->error, (isize)sizeof(out->error), "Rate limited (HTTP 429) — wait before posting");
        return 0;
    }
    if (http_status == CHAN_HTTP_FORBIDDEN) {
        cstr_copy_cstr(out->error, (isize)sizeof(out->error), "HTTP 403 (Cloudflare blocked — use Browser or Pass)");
        return 0;
    }

    /* 1. Check 4chan success marker: <!-- thread:12345,no:67890 --> */
    isize mpos = str_find(html, STR("<!-- thread:"));
    if (mpos >= 0) {
        Str tail = str_slice(html, mpos + CHAN_THREAD_PFX_LEN, html.len);
        isize end_m = str_find(tail, STR("-->"));
        if (end_m > 0) tail = str_slice(tail, 0, end_m);
        Cut c = str_cut(tail, ',');
        i64 th = 0;
        i64 no = 0;
        (void)str_parse_i64(str_trim(c.head), &th);
        if (c.ok) {
            Str np = str_trim(c.tail);
            if (str_starts_with(np, STR("no:"))) {
                (void)str_parse_i64(str_trim(str_slice(np, CHAN_NO_PFX_LEN, np.len)), &no);
            }
        }
        out->ok = 1;
        out->thread_no = (th > 0) ? th : no;
        out->post_no = no;
        return 1;
    }

    /* 2. Check <span id="errmsg"...>...</span> */
    isize epos = str_find(html, STR("id=\"errmsg\""));
    if (epos >= 0) {
        Str tail = str_slice(html, epos, html.len);
        isize gt = str_find(tail, STR(">"));
        if (gt >= 0) {
            Str inner = str_slice(tail, gt + 1, tail.len);
            isize end_sp = str_find(inner, STR("</span>"));
            if (end_sp > 0) inner = str_slice(inner, 0, end_sp);
            chan_strip_html_into(inner, out->error, (isize)sizeof(out->error));
        }
        if (!out->error[0]) {
            cstr_copy_cstr(out->error, (isize)sizeof(out->error), "Post rejected by 4chan");
        }
        return 0;
    }

    if (str_contains_nocase(html, STR("Post successful!"))) {
        out->ok = 1;
        return 1;
    }

    if (http_status != HTTP_OK && http_status > 0) {
        cstr_fmt(out->error, (isize)sizeof(out->error), "HTTP %d error submitting post", http_status);
    } else {
        cstr_copy_cstr(out->error, (isize)sizeof(out->error), "Unexpected response from 4chan");
    }
    return 0;
}
