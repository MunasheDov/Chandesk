#pragma once

/*
 * In-Thread Websearch Matching, Highlighting & Measurement Helpers (Pure C11).
 * Shared by app/chan_post.c, app/chan_views.c, and app/chan_popovers.c.
 * Zero OS headers, zero JSON, zero libc.
 */

#include "app/chan_internal.h"

enum {
    FIND_PREFIX_LEN  = 3,
    FIND_ELLIP_LEN   = 3,
    FIND_NO_BUF_CAP  = 32,
    FIND_FN_SPAN_CAP = 32,
};

typedef u8 HdrKind;
enum {
    HDR_SUB = 0, HDR_NAME, HDR_TRIP, HDR_CAP, HDR_ID, HDR_COUNTRY,
    HDR_NOW, HDR_NO, HDR_OP, HDR_STICKY, HDR_CLOSED, HDR_ARCHIVED,
};

typedef struct {
    HdrKind      kind;
    OS_FontStyle style;
    i32          px;
    i32          x, y, w;
    Str          text;
} HdrSeg;

typedef struct {
    isize start;
    isize end;
    i32   match_idx;
} ChanFindSpan;

static inline Str chan_hdr_seg_searchable(const HdrSeg *hs, const Post *p, isize *out_prefix) {
    if (out_prefix) *out_prefix = 0;
    if (!hs || !p || hs->text.len <= 0) return STR_EMPTY;
    switch (hs->kind) {
        case HDR_SUB:
        case HDR_TRIP:
        case HDR_ID:
            return hs->text;
        case HDR_NAME:
            return post_name_is_searchable(p->name) ? hs->text : STR_EMPTY;
        case HDR_CAP:
        case HDR_NO:
            if (hs->text.len <= FIND_PREFIX_LEN) return STR_EMPTY;
            if (out_prefix) *out_prefix = FIND_PREFIX_LEN;
            return str_slice(hs->text, FIND_PREFIX_LEN, hs->text.len);
        default:
            return STR_EMPTY;
    }
}

static inline i32 chan_post_count_hdr_matches(const Post *p, Str q) {
    if (!p || q.len <= 0) return 0;
    i32 cnt = 0;
    if (p->sub.len > 0)                   cnt += str_count_nocase(p->sub, q);
    if (post_name_is_searchable(p->name)) cnt += str_count_nocase(p->name, q);
    if (p->trip.len > 0)                  cnt += str_count_nocase(p->trip, q);
    if (p->capcode.len > 0)               cnt += str_count_nocase(p->capcode, q);
    if (p->poster_id.len > 0)             cnt += str_count_nocase(p->poster_id, q);
    char nb[FIND_NO_BUF_CAP];
    isize nlen = cstr_fmt(nb, (isize)sizeof(nb), "%lld", p->no);
    cnt += str_count_nocase(str_make(nb, nlen), q);
    return cnt;
}

static inline i32 chan_post_count_file_matches(const Post *p, Str q) {
    if (!p || q.len <= 0 || !post_has_media(p) || p->display_fname.len <= 0) return 0;
    return str_count_nocase(p->display_fname, q);
}

static inline i32 chan_post_count_find_matches(const Post *p, Str q) {
    if (!p || q.len <= 0) return 0;
    return chan_post_count_hdr_matches(p, q) +
           chan_post_count_file_matches(p, q) +
           str_count_nocase(p->com_plain, q);
}

static inline i32 chan_collect_str_matches(Arena *a, Str hay, Str q, i32 base_idx,
                                           ChanFindSpan **out_spans) {
    if (out_spans) *out_spans = 0;
    if (!a || q.len <= 0 || q.len > hay.len) return 0;
    i32 cnt = str_count_nocase(hay, q);
    if (cnt <= 0) return 0;
    ChanFindSpan *spans = arena_push_raw(a, ChanFindSpan, cnt);
    isize pos = 0;
    i32 k = 0;
    while (k < cnt && pos <= hay.len - q.len) {
        isize found = str_find_nocase_from(hay, q, pos);
        if (found < 0) break;
        spans[k].start = found;
        spans[k].end = found + q.len;
        spans[k].match_idx = base_idx + k;
        k++;
        pos = found + q.len;
    }
    if (out_spans) *out_spans = spans;
    return k;
}

static inline i32 draw_text_find_hl(SwCanvas *c, const ThemePalette *th, OS_FontStyle st, i32 px,
                                    i32 x, i32 y, i32 bg_y, i32 bg_h, Str text, Color fg,
                                    TextDeco deco, Str q, isize prefix_len,
                                    i32 *match_cursor, i32 active_local_idx) {
    if (q.len <= 0 || text.len <= prefix_len) {
        return draw_text_deco(c, st, px, x, y, text, fg, deco);
    }
    Str body = str_slice(text, prefix_len, text.len);
    isize pos = str_find_nocase_from(body, q, 0);
    if (pos < 0) {
        return draw_text_deco(c, st, px, x, y, text, fg, deco);
    }

    i32 pen_x = x;
    if (prefix_len > 0) {
        pen_x += draw_text_deco(c, st, px, pen_x, y, str_slice(text, 0, prefix_len), fg, deco);
    }
    isize cur = 0;
    while (pos >= 0) {
        if (pos > cur) {
            pen_x += draw_text_deco(c, st, px, pen_x, y, str_slice(body, cur, pos), fg, deco);
        }
        i32 idx = match_cursor ? (*match_cursor)++ : -1;
        b32 is_act = (active_local_idx >= 0 && idx == active_local_idx);
        Str mseg = str_slice(body, pos, pos + q.len);
        i32 mw = os_text_width(st, px, mseg);
        draw_rect_fill(c, rect_make(pen_x, bg_y, i32_max(1, mw), bg_h),
                       is_act ? th->find_cur_bg : th->find_hl_bg);
        pen_x += draw_text_deco(c, st, px, pen_x, y, mseg,
                                is_act ? th->find_cur_fg : th->find_hl_fg, deco);
        cur = pos + q.len;
        pos = str_find_nocase_from(body, q, cur);
    }
    if (cur < body.len) {
        pen_x += draw_text_deco(c, st, px, pen_x, y, str_slice(body, cur, body.len), fg, deco);
    }
    return pen_x - x;
}

static inline isize chan_map_trunc_fname_pos(isize pos, isize keep, isize elide_end, b32 is_end) {
    if (pos < keep) return pos;
    if (pos >= elide_end) return keep + FIND_ELLIP_LEN + (pos - elide_end);
    return is_end ? (keep + FIND_ELLIP_LEN) : keep;
}

static inline i32 draw_fname_find_hl(SwCanvas *c, const ThemePalette *th, OS_FontStyle st, i32 px,
                                     i32 x, i32 y, i32 bg_h, Str short_fname, Str full_fname,
                                     isize ext_len, Color fg, TextDeco deco, Str q,
                                     i32 *match_cursor, i32 active_local_idx) {
    if (q.len <= 0 || full_fname.len <= 0) {
        return draw_text_deco(c, st, px, x, y, short_fname, fg, deco);
    }
    if (str_eq(short_fname, full_fname)) {
        return draw_text_find_hl(c, th, st, px, x, y, y, bg_h, short_fname, fg, deco,
                                 q, 0, match_cursor, active_local_idx);
    }
    isize first = str_find_nocase_from(full_fname, q, 0);
    if (first < 0) {
        return draw_text_deco(c, st, px, x, y, short_fname, fg, deco);
    }

    isize keep = isize_max(0, short_fname.len - FIND_ELLIP_LEN - ext_len);
    isize elide_end = isize_max(keep, full_fname.len - ext_len);

    isize v_start[FIND_FN_SPAN_CAP];
    isize v_end[FIND_FN_SPAN_CAP];
    b32   v_act[FIND_FN_SPAN_CAP];
    i32   v_cnt = 0;

    isize pos = first;
    while (pos >= 0) {
        i32 idx = match_cursor ? (*match_cursor)++ : -1;
        b32 is_act = (active_local_idx >= 0 && idx == active_local_idx);
        isize s0 = isize_clamp(0, chan_map_trunc_fname_pos(pos, keep, elide_end, 0), short_fname.len);
        isize s1 = isize_clamp(s0, chan_map_trunc_fname_pos(pos + q.len, keep, elide_end, 1), short_fname.len);
        if (s1 > s0) {
            if (v_cnt > 0 && s0 <= v_end[v_cnt - 1]) {
                if (s1 > v_end[v_cnt - 1]) v_end[v_cnt - 1] = s1;
                if (is_act) v_act[v_cnt - 1] = 1;
            } else if (v_cnt < FIND_FN_SPAN_CAP) {
                v_start[v_cnt] = s0;
                v_end[v_cnt] = s1;
                v_act[v_cnt] = is_act;
                v_cnt++;
            }
        }
        pos = str_find_nocase_from(full_fname, q, pos + q.len);
    }

    i32 pen_x = x;
    isize cur = 0;
    for (i32 i = 0; i < v_cnt; ++i) {
        if (v_start[i] > cur) {
            pen_x += draw_text_deco(c, st, px, pen_x, y, str_slice(short_fname, cur, v_start[i]), fg, deco);
        }
        Str mseg = str_slice(short_fname, v_start[i], v_end[i]);
        i32 mw = os_text_width(st, px, mseg);
        draw_rect_fill(c, rect_make(pen_x, y, i32_max(1, mw), bg_h),
                       v_act[i] ? th->find_cur_bg : th->find_hl_bg);
        pen_x += draw_text_deco(c, st, px, pen_x, y, mseg,
                                v_act[i] ? th->find_cur_fg : th->find_hl_fg, deco);
        cur = v_end[i];
    }
    if (cur < short_fname.len) {
        pen_x += draw_text_deco(c, st, px, pen_x, y, str_slice(short_fname, cur, short_fname.len), fg, deco);
    }
    return pen_x - x;
}

static inline i32 draw_comment_run_find_hl(SwCanvas *c, const ThemePalette *th, OS_FontStyle st,
                                           i32 px, Rect rr, Str text, i32 char_start, i32 char_end,
                                           Color fg, TextDeco deco, const ChanFindSpan *spans,
                                           i32 span_count, i32 active_local_idx) {
    if (span_count <= 0 || !spans || char_end <= char_start) {
        return draw_text_deco(c, st, px, rr.x, rr.y, text, fg, deco);
    }
    i32 si = 0;
    while (si < span_count && spans[si].end <= char_start) si++;
    if (si >= span_count || spans[si].start >= char_end) {
        return draw_text_deco(c, st, px, rr.x, rr.y, text, fg, deco);
    }

    i32 pen_x = rr.x;
    isize cur = 0;
    for (; si < span_count && spans[si].start < char_end; ++si) {
        isize o0 = isize_clamp(cur, spans[si].start - char_start, text.len);
        isize o1 = isize_clamp(o0, spans[si].end - char_start, text.len);
        if (o1 <= o0) continue;
        if (o0 > cur) {
            pen_x += draw_text_deco(c, st, px, pen_x, rr.y, str_slice(text, cur, o0), fg, deco);
        }
        b32 is_act = (active_local_idx >= 0 && spans[si].match_idx == active_local_idx);
        Str mseg = str_slice(text, o0, o1);
        i32 mw = os_text_width(st, px, mseg);
        draw_rect_fill(c, rect_make(pen_x, rr.y, i32_max(1, mw), rr.h),
                       is_act ? th->find_cur_bg : th->find_hl_bg);
        pen_x += draw_text_deco(c, st, px, pen_x, rr.y, mseg,
                                is_act ? th->find_cur_fg : th->find_hl_fg, deco);
        cur = o1;
    }
    if (cur < text.len) {
        pen_x += draw_text_deco(c, st, px, pen_x, rr.y, str_slice(text, cur, text.len), fg, deco);
    }
    return pen_x - rr.x;
}

static inline void chan_measure_post_find_match(const Post *p, Str q, i32 target_idx,
                                                b32 file_first, b32 has_file,
                                                i32 file_y, i32 file_h,
                                                const HdrSeg *hsegs, i32 hseg_n,
                                                i32 hdr_y, i32 hdr_line_h,
                                                const CommentLayout *cl, i32 com_y0,
                                                b32 *out_found, i32 *out_rel_y, i32 *out_h) {
    if (!p || q.len <= 0 || target_idx < 0 || !out_found) return;
    i32 cursor = 0;

    for (i32 pass = 0; pass < 2; ++pass) {
        b32 do_file = file_first ? (pass == 0) : (pass == 1);
        if (do_file) {
            if (has_file) {
                i32 fc = chan_post_count_file_matches(p, q);
                if (target_idx < cursor + fc) {
                    *out_found = 1;
                    if (out_rel_y) *out_rel_y = file_y;
                    if (out_h) *out_h = i32_max(1, file_h);
                    return;
                }
                cursor += fc;
            }
        } else {
            for (i32 i = 0; i < hseg_n; ++i) {
                Str s = chan_hdr_seg_searchable(&hsegs[i], p, 0);
                if (s.len <= 0) continue;
                i32 sc = str_count_nocase(s, q);
                if (target_idx < cursor + sc) {
                    *out_found = 1;
                    if (out_rel_y) *out_rel_y = hdr_y + hsegs[i].y;
                    if (out_h) *out_h = i32_max(1, hdr_line_h);
                    return;
                }
                cursor += sc;
            }
        }
    }

    i32 want_com = target_idx - cursor;
    isize pos = 0;
    for (i32 k = 0; k <= want_com; ++k) {
        isize found = str_find_nocase_from(p->com_plain, q, pos);
        if (found < 0) return;
        if (k == want_com) {
            i32 ry = com_y0;
            i32 rh = i32_max(1, hdr_line_h);
            for (isize ri = 0; ri < cl->run_count; ++ri) {
                const CommentRun *r = &cl->runs[ri];
                if (r->is_embed_btn) continue;
                if (r->char_end > found) {
                    ry = com_y0 + r->y;
                    rh = i32_max(1, r->h);
                    break;
                }
            }
            *out_found = 1;
            if (out_rel_y) *out_rel_y = ry;
            if (out_h) *out_h = rh;
            return;
        }
        pos = found + q.len;
    }
}

static inline void chan_handle_filter_box_input(AppState *app, BrowserTab *tab,
                                                const HistoryEntry *cur_entry,
                                                const OS_Input *inp, b32 *out_needs_redraw) {
    if (!app || !tab || !inp) return;
    b32 is_thread = (cur_entry && cur_entry->kind == VIEW_THREAD);
    b32 shift_return = 0;
    for (isize ki = 0; ki < inp->key_count; ++ki) {
        if (inp->keys[ki].key == OS_KEY_RETURN && (inp->keys[ki].mods & OS_MOD_SHIFT)) {
            shift_return = 1;
        }
    }

    b32 submit = 0;
    b32 changed = textbox_handle_input(&tab->filter_box, inp, &app->frame, &submit);
    if (is_thread) {
        if (changed) {
            tab->pending_find_action = FIND_ACT_QUERY;
            if (out_needs_redraw) *out_needs_redraw = 1;
        }
        if (submit) {
            if (textbox_str(&tab->filter_box).len == 0) {
                app->find_open = 0;
                app->focus = FOCUS_NONE;
            } else {
                tab->pending_find_action = shift_return ? FIND_ACT_PREV : FIND_ACT_NEXT;
            }
            if (out_needs_redraw) *out_needs_redraw = 1;
        }
        return;
    }

    if (changed) {
        Str fq = str_trim(textbox_str(&tab->filter_box));
        if (fq.len > 0) {
            if (!tab->has_filter_saved_scroll) {
                tab->has_filter_saved_scroll = 1;
                tab->filter_saved_scroll_y = tab->scroll.target_y;
            }
            tab->scroll.cur_y = 0.0f;
            tab->scroll.target_y = 0.0f;
        } else if (tab->has_filter_saved_scroll) {
            tab->scroll.cur_y = tab->filter_saved_scroll_y;
            tab->scroll.target_y = tab->filter_saved_scroll_y;
            tab->has_filter_saved_scroll = 0;
        } else {
            tab->scroll.cur_y = 0.0f;
            tab->scroll.target_y = 0.0f;
        }
        tab->layout_gen++;
    }
    if (submit) {
        tab->has_filter_saved_scroll = 0;
        if (str_trim(textbox_str(&tab->filter_box)).len == 0) {
            app->find_open = 0;
        }
        app->focus = FOCUS_NONE;
        if (out_needs_redraw) *out_needs_redraw = 1;
    }
}
