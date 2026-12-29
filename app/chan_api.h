#pragma once

/*
 * Network Boundary JSON Converters (ONLY included in app/chan_jobs.c & boundary tests).
 * Uses base/base_json.h pull cursors + generated slices (BoardSlice, PostSlice) to convert
 * external 4chan / YouTube oEmbed / FxTwitter JSON directly into native POD structs.
 */

#include "base/base_json.h"
#include "app/chan_parse.h"

static inline Str json_read_html_string(JsonReader *r, Arena *a) {
    Str raw = json_read_string(r, a);
    return html_unescape(a, raw);
}

static inline b32 boundary_parse_post_object_ex(JsonReader *r, Arena *a, Post *p, b32 parse_last_replies) {
    enum {
        PKL_COM            = 3,
        PKL_TIME           = 4,
        PKL_RESTO          = 5,
        PKL_STICKY         = 6,
        PKL_REPLIES        = 7,
        PKL_FILENAME       = 8,
        PKL_UNIQUE_IPS     = 10,
        PKL_FILEDELETED    = 11,
        PKL_COUNTRY_NAME   = 12,
        PKL_LAST_MODIFIED  = 13,
        PKL_OMITTED_IMAGES = 14,
    };
    mem_zero(p, sizeof(*p));
    if (!json_obj_begin(r)) return 0;
    Str key = STR_EMPTY;
    while (json_obj_next(r, &key)) {
        switch (key.len) {
            case 1:
                if (key.data[0] == 'w')      p->w = (i32)json_read_i64(r);
                else if (key.data[0] == 'h') p->h = (i32)json_read_i64(r);
                else json_skip_value(r);
                break;
            case 2:
                if (str_eq(key, STR("no")))      p->no = json_read_i64(r);
                else if (str_eq(key, STR("id"))) p->poster_id = json_read_string(r, a);
                else json_skip_value(r);
                break;
            case PKL_COM:
                if (str_eq(key, STR("com")))      p->com_raw = json_read_string(r, a);
                else if (str_eq(key, STR("now"))) p->now = json_read_html_string(r, a);
                else if (str_eq(key, STR("sub"))) p->sub = json_read_html_string(r, a);
                else if (str_eq(key, STR("ext"))) p->ext = json_read_string(r, a);
                else if (str_eq(key, STR("tim"))) {
                    p->tim = json_read_i64(r);
                    p->has_tim = 1;
                } else json_skip_value(r);
                break;
            case PKL_TIME:
                if (str_eq(key, STR("time")))      p->time = json_read_i64(r);
                else if (str_eq(key, STR("name"))) p->name = json_read_html_string(r, a);
                else if (str_eq(key, STR("trip"))) p->trip = json_read_html_string(r, a);
                else if (str_eq(key, STR("tn_w"))) p->tn_w = (i32)json_read_i64(r);
                else if (str_eq(key, STR("tn_h"))) p->tn_h = (i32)json_read_i64(r);
                else json_skip_value(r);
                break;
            case PKL_RESTO:
                if (str_eq(key, STR("resto")))      p->resto = json_read_i64(r);
                else if (str_eq(key, STR("fsize"))) p->fsize = json_read_i64(r);
                else json_skip_value(r);
                break;
            case PKL_STICKY:
                if (str_eq(key, STR("sticky")))      p->sticky = json_read_i64(r) != 0;
                else if (str_eq(key, STR("closed"))) p->closed = json_read_i64(r) != 0;
                else if (str_eq(key, STR("images"))) p->images = (i32)json_read_i64(r);
                else json_skip_value(r);
                break;
            case PKL_REPLIES:
                if (str_eq(key, STR("replies")))      p->replies = (i32)json_read_i64(r);
                else if (str_eq(key, STR("capcode"))) p->capcode = json_read_string(r, a);
                else if (str_eq(key, STR("country"))) p->country = json_read_string(r, a);
                else if (str_eq(key, STR("spoiler"))) p->spoiler = json_read_i64(r) != 0;
                else json_skip_value(r);
                break;
            case PKL_FILENAME:
                if (str_eq(key, STR("filename")))      p->filename = json_read_html_string(r, a);
                else if (str_eq(key, STR("archived"))) p->archived = json_read_i64(r) != 0;
                else json_skip_value(r);
                break;
            case PKL_UNIQUE_IPS:
                if (str_eq(key, STR("unique_ips"))) p->unique_ips = (i32)json_read_i64(r);
                else json_skip_value(r);
                break;
            case PKL_FILEDELETED:
                if (str_eq(key, STR("filedeleted"))) p->filedeleted = json_read_i64(r) != 0;
                else json_skip_value(r);
                break;
            case PKL_COUNTRY_NAME:
                if (str_eq(key, STR("country_name"))) p->country_name = json_read_html_string(r, a);
                else if (parse_last_replies && str_eq(key, STR("last_replies")) && json_peek(r, '[') && json_arr_begin(r)) {
                    PostSlice replies = {0};
                    while (json_arr_next(r)) {
                        Post rp = {0};
                        if (boundary_parse_post_object_ex(r, a, &rp, 0)) {
                            post_slice_append(a, &replies, rp);
                        }
                    }
                    p->last_replies = replies.data;
                    p->last_reply_count = (i32)replies.len;
                } else json_skip_value(r);
                break;
            case PKL_LAST_MODIFIED:
                if (str_eq(key, STR("last_modified"))) p->last_modified = json_read_i64(r);
                else if (str_eq(key, STR("omitted_posts"))) p->omitted_posts = (i32)json_read_i64(r);
                else json_skip_value(r);
                break;
            case PKL_OMITTED_IMAGES:
                if (str_eq(key, STR("omitted_images"))) p->omitted_images = (i32)json_read_i64(r);
                else json_skip_value(r);
                break;
            default:
                json_skip_value(r);
                break;
        }
    }
    return !r->error;
}

static inline b32 boundary_parse_post_object(JsonReader *r, Arena *a, Post *p) {
    return boundary_parse_post_object_ex(r, a, p, 0);
}

static inline isize boundary_parse_boards_json(Arena *a, Str body, Board **out_boards) {
    *out_boards = 0;
    JsonReader r = json_reader_make(body);
    BoardSlice boards = {0};
    if (json_obj_begin(&r)) {
        Str key = STR_EMPTY;
        while (json_obj_next(&r, &key)) {
            if (str_eq(key, STR("boards")) && json_arr_begin(&r)) {
                while (json_arr_next(&r)) {
                    Board b = {0};
                    if (json_obj_begin(&r)) {
                        Str bk = STR_EMPTY;
                        while (json_obj_next(&r, &bk)) {
                            if (str_eq(bk, STR("board")))         b.code = json_read_string(&r, a);
                            else if (str_eq(bk, STR("title")))    b.title = html_unescape(a, json_read_string(&r, a));
                            else if (str_eq(bk, STR("ws_board"))) b.ws_board = json_read_i64(&r) != 0;
                            else json_skip_value(&r);
                        }
                    }
                    if (b.code.len > 0) board_slice_append(a, &boards, b);
                }
            } else {
                json_skip_value(&r);
            }
        }
    }
    *out_boards = boards.data;
    return boards.len;
}

static inline b32 boundary_parse_catalog_json(CatalogData *cat, Str board_code, Str body) {
    Arena *a = &cat->arena;
    Str bcode = str_clone(a, board_code);
    cstr_copy(cat->board, (isize)sizeof(cat->board), bcode);
    JsonReader r = json_reader_make(body);
    PostSlice threads = {0};
    i32 bump_idx = 0;

    if (json_arr_begin(&r)) {
        while (json_arr_next(&r)) {
            if (json_obj_begin(&r)) {
                Str key = STR_EMPTY;
                i32 page_no = 0;
                isize page_start = threads.len;
                while (json_obj_next(&r, &key)) {
                    if (str_eq(key, STR("page"))) {
                        page_no = (i32)json_read_i64(&r);
                    } else if (str_eq(key, STR("threads")) && json_arr_begin(&r)) {
                        while (json_arr_next(&r)) {
                            Post p = {0};
                            if (boundary_parse_post_object_ex(&r, a, &p, 1)) {
                                p.bump_index = bump_idx++;
                                p.page_no = page_no;
                                if (p.last_modified == 0) p.last_modified = p.time;
                                post_finalize(a, &p, bcode, p.no, 0);
                                for (i32 ri = 0; ri < p.last_reply_count; ++ri) {
                                    post_finalize(a, &p.last_replies[ri], bcode, p.no, 0);
                                }
                                post_slice_append(a, &threads, p);
                            }
                        }
                    } else {
                        json_skip_value(&r);
                    }
                }
                if (page_no > 0) {
                    for (isize pi = page_start; pi < threads.len; ++pi) {
                        threads.data[pi].page_no = page_no;
                    }
                }
            }
        }
    }

    cat->threads = threads.data;
    cat->thread_count = threads.len;
    return !r.error && threads.len > 0;
}

static inline b32 boundary_parse_thread_json(ThreadData *td, Str board_code, i64 op_no, Str body) {
    Arena *a = &td->arena;
    Str bcode = str_clone(a, board_code);
    cstr_copy(td->board, (isize)sizeof(td->board), bcode);
    td->op_no = op_no;
    JsonReader r = json_reader_make(body);
    PostSlice posts = {0};

    if (json_obj_begin(&r)) {
        Str key = STR_EMPTY;
        while (json_obj_next(&r, &key)) {
            if (str_eq(key, STR("posts")) && json_arr_begin(&r)) {
                while (json_arr_next(&r)) {
                    Post p = {0};
                    if (boundary_parse_post_object(&r, a, &p)) {
                        i64 eff_op = (op_no > 0) ? op_no : p.no;
                        post_finalize(a, &p, bcode, eff_op, 1);
                        post_slice_append(a, &posts, p);
                    }
                }
            } else {
                json_skip_value(&r);
            }
        }
    }

    td->posts = posts.data;
    td->post_count = posts.len;
    if (td->post_count > 0 && td->op_no == 0) td->op_no = td->posts[0].no;
    thread_build_index_and_backlinks(td);
    return !r.error && td->post_count > 0;
}

static inline b32 boundary_parse_youtube_oembed_json(Arena *scratch, Str body, EmbedMeta *out) {
    mem_zero(out, sizeof(*out));
    JsonReader r = json_reader_make(body);
    if (json_obj_begin(&r)) {
        Str key = STR_EMPTY;
        while (json_obj_next(&r, &key)) {
            if (str_eq(key, STR("title")))                 cstr_copy(out->title, (isize)sizeof(out->title), json_read_string(&r, scratch));
            else if (str_eq(key, STR("author_name")))      cstr_copy(out->author, (isize)sizeof(out->author), json_read_string(&r, scratch));
            else if (str_eq(key, STR("thumbnail_url")))    cstr_copy(out->thumb_url, (isize)sizeof(out->thumb_url), json_read_string(&r, scratch));
            else if (str_eq(key, STR("thumbnail_width")))  out->media_w = (i32)json_read_i64(&r);
            else if (str_eq(key, STR("thumbnail_height"))) out->media_h = (i32)json_read_i64(&r);
            else json_skip_value(&r);
        }
    }
    if (out->thumb_url[0] && !str_url_is_http(out->thumb_url)) out->thumb_url[0] = 0;
    return !r.error && (out->title[0] != 0 || out->author[0] != 0);
}

static inline b32 boundary_parse_fxtwitter_json(Arena *scratch, Str body, EmbedMeta *out) {
    mem_zero(out, sizeof(*out));
    JsonReader r = json_reader_make(body);
    b32 got_tweet = 0;

    if (json_obj_begin(&r)) {
        Str key = STR_EMPTY;
        while (json_obj_next(&r, &key)) {
            if (str_eq(key, STR("tweet")) && json_peek(&r, '{') && json_obj_begin(&r)) {
                got_tweet = 1;
                Str tk = STR_EMPTY;
                while (json_obj_next(&r, &tk)) {
                    if (str_eq(tk, STR("text")))            cstr_copy(out->body_text, (isize)sizeof(out->body_text), json_read_string(&r, scratch));
                    else if (str_eq(tk, STR("created_at"))) cstr_copy(out->created_at, (isize)sizeof(out->created_at), json_read_string(&r, scratch));
                    else if (str_eq(tk, STR("replies")))    out->replies = json_read_i64(&r);
                    else if (str_eq(tk, STR("retweets")))   out->retweets = json_read_i64(&r);
                    else if (str_eq(tk, STR("likes")))      out->likes = json_read_i64(&r);
                    else if (str_eq(tk, STR("author")) && json_peek(&r, '{') && json_obj_begin(&r)) {
                        Str ak = STR_EMPTY;
                        while (json_obj_next(&r, &ak)) {
                            if (str_eq(ak, STR("name")))             cstr_copy(out->author, (isize)sizeof(out->author), json_read_string(&r, scratch));
                            else if (str_eq(ak, STR("screen_name"))) cstr_copy(out->handle, (isize)sizeof(out->handle), json_read_string(&r, scratch));
                            else json_skip_value(&r);
                        }
                    } else if (str_eq(tk, STR("media")) && json_peek(&r, '{') && json_obj_begin(&r)) {
                        Str mk = STR_EMPTY;
                        while (json_obj_next(&r, &mk)) {
                            if (str_eq(mk, STR("videos")) && json_peek(&r, '[') && json_arr_begin(&r)) {
                                b32 took = 0;
                                while (json_arr_next(&r)) {
                                    if (!took && json_peek(&r, '{') && json_obj_begin(&r)) {
                                        took = 1;
                                        out->media_is_video = 1;
                                        Str vk = STR_EMPTY;
                                        while (json_obj_next(&r, &vk)) {
                                            if (str_eq(vk, STR("url")))                cstr_copy(out->media_url, (isize)sizeof(out->media_url), json_read_string(&r, scratch));
                                            else if (str_eq(vk, STR("thumbnail_url"))) cstr_copy(out->thumb_url, (isize)sizeof(out->thumb_url), json_read_string(&r, scratch));
                                            else if (str_eq(vk, STR("width")))         out->media_w = (i32)json_read_i64(&r);
                                            else if (str_eq(vk, STR("height")))        out->media_h = (i32)json_read_i64(&r);
                                            else json_skip_value(&r);
                                        }
                                    } else {
                                        json_skip_value(&r);
                                    }
                                }
                            } else if (str_eq(mk, STR("photos")) && json_peek(&r, '[') && json_arr_begin(&r)) {
                                b32 took = 0;
                                while (json_arr_next(&r)) {
                                    if (!took && !out->media_is_video && json_peek(&r, '{') && json_obj_begin(&r)) {
                                        took = 1;
                                        Str pk = STR_EMPTY;
                                        while (json_obj_next(&r, &pk)) {
                                            if (str_eq(pk, STR("url"))) {
                                                Str u = json_read_string(&r, scratch);
                                                cstr_copy(out->media_url, (isize)sizeof(out->media_url), u);
                                                cstr_copy(out->thumb_url, (isize)sizeof(out->thumb_url), u);
                                            } else if (str_eq(pk, STR("width")))  out->media_w = (i32)json_read_i64(&r);
                                            else if (str_eq(pk, STR("height")))   out->media_h = (i32)json_read_i64(&r);
                                            else json_skip_value(&r);
                                        }
                                    } else {
                                        json_skip_value(&r);
                                    }
                                }
                            } else {
                                json_skip_value(&r);
                            }
                        }
                    } else {
                        json_skip_value(&r);
                    }
                }
            } else {
                json_skip_value(&r);
            }
        }
    }
    if (out->media_url[0] && !str_url_is_http(out->media_url)) out->media_url[0] = 0;
    if (out->thumb_url[0] && !str_url_is_http(out->thumb_url)) out->thumb_url[0] = 0;
    return !r.error && got_tweet && (out->author[0] != 0 || out->handle[0] != 0 || out->body_text[0] != 0);
}
