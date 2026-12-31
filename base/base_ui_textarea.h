#pragma once

/*
 * base/base_ui_textarea.h — NoteDesk-Grade Multiline Word-Wrapped Text Editor Widget (Pure C11).
 *
 * Ported from NoteDesk's subpixel 26.6 measurement, midpoint hit-testing, word-wrapping,
 * visual-line Up/Down navigation with preferred X, multi-click word/line selection, and
 * coalesced Undo/Redo. Zero libc/POSIX, Win64 -Wstack-usage=4096 safe.
 */

#include "base/base_ui.h"

enum {
    BASE_TEXTAREA_CAP      = 2048,
    BASE_TA_UNDO_CAP       = 48,
    BASE_TA_MAX_VIS_ROWS   = 256,
    BASE_TA_PAD_MIN        = 5,
    BASE_TA_SBAR_MIN_W     = 7,
    BASE_TA_MIN_WRAP_W     = 40,
    BASE_TA_MID_SCALE      = 2,
    BASE_TA_ASCII_PRINT_HI = 0x7Eu,
    BASE_TA_CLICK_DIST_PX  = 6,
    BASE_TA_CARET_W        = 2,
    BASE_TA_QUOTE_CAP     = 48,
    BASE_TA_UNDO_DEL      = 3,
    BASE_TA_CLICK_CYCLE   = 3,
    BASE_TA_MIN_SEL_W     = 4,
};
static const f32 BASE_TA_EPS = 0.001f;

static const f32 BASE_TA_PAD_DP         = 6.0f;
static const f32 BASE_TA_SBAR_W_DP      = 8.0f;
static const f32 BASE_TA_WHEEL_STEP_DP  = 54.0f;
static const f64 BASE_TA_COALESCE_SEC   = 0.75;
static const f64 BASE_TA_DBLCLICK_SEC   = 0.45;

typedef struct {
    i32   start;
    i32   end;
    i32   width_px;
    b32   hard_end;
} TaVisRow;

typedef struct {
    char  buf[BASE_TEXTAREA_CAP];
    isize len;
    isize cursor;
    isize sel_anchor;
    b32   has_sel;
    f64   at_sec;
    u8    kind;
} TaUndoSnap;

typedef struct {
    TaUndoSnap snaps[BASE_TA_UNDO_CAP];
    i32        count;
    i32        pos;
} TaUndoStack;

typedef struct {
    char         buf[BASE_TEXTAREA_CAP];
    isize        len;
    isize        cursor;
    isize        sel_anchor;
    b32          has_sel;
    b32          dragging;
    i32          preferred_x;
    i32          click_count;
    i32          last_click_x;
    i32          last_click_y;
    f64          last_click_t;
    b32          ensure_caret_vis;
    ScrollState  scroll;
    TaUndoStack *undo;
} TextArea;

static inline Str textarea_str(const TextArea *ta) {
    return str_make(ta->buf, ta->len);
}

static inline void textarea_free(TextArea *ta) {
    if (!ta) return;
    os_mem_free(ta->undo);
    ta->undo = 0;
}

static inline void textarea_clear_sel(TextArea *ta) {
    ta->has_sel = 0;
    ta->sel_anchor = ta->cursor;
}

static inline b32 textarea_sel_range(const TextArea *ta, isize *out_lo, isize *out_hi) {
    if (!ta->has_sel || ta->sel_anchor == ta->cursor) return 0;
    isize a = isize_clamp(0, ta->sel_anchor, ta->len);
    isize b = isize_clamp(0, ta->cursor, ta->len);
    if (out_lo) *out_lo = a < b ? a : b;
    if (out_hi) *out_hi = a < b ? b : a;
    return a != b;
}

static inline void textarea_push_undo(TextArea *ta, u8 kind, f64 now_sec) {
    if (!ta) return;
    if (!ta->undo) {
        ta->undo = (TaUndoStack *)os_mem_calloc(1, sizeof(TaUndoStack));
        if (!ta->undo) return;
    }
    TaUndoStack *u = ta->undo;
    if (u->pos > 0 && kind != 0 && u->snaps[u->pos - 1].kind == kind &&
        (now_sec - u->snaps[u->pos - 1].at_sec) <= BASE_TA_COALESCE_SEC) {
        u->snaps[u->pos - 1].at_sec = now_sec;
        return;
    }
    if (u->pos >= BASE_TA_UNDO_CAP) {
        mem_move(&u->snaps[0], &u->snaps[1], sizeof(TaUndoSnap) * (usize)(BASE_TA_UNDO_CAP - 1));
        u->pos = BASE_TA_UNDO_CAP - 1;
    }
    TaUndoSnap *sn = &u->snaps[u->pos++];
    mem_copy(sn->buf, ta->buf, (usize)ta->len + 1);
    sn->len = ta->len;
    sn->cursor = ta->cursor;
    sn->sel_anchor = ta->sel_anchor;
    sn->has_sel = ta->has_sel;
    sn->at_sec = now_sec;
    sn->kind = kind;
    u->count = u->pos;
}

static inline b32 textarea_undo(TextArea *ta) {
    if (!ta || !ta->undo || ta->undo->pos <= 0) return 0;
    TaUndoStack *u = ta->undo;
    if (u->pos == u->count && u->count < BASE_TA_UNDO_CAP) {
        TaUndoSnap *cur = &u->snaps[u->count];
        mem_copy(cur->buf, ta->buf, (usize)ta->len + 1);
        cur->len = ta->len;
        cur->cursor = ta->cursor;
        cur->sel_anchor = ta->sel_anchor;
        cur->has_sel = ta->has_sel;
        cur->kind = 0;
    }
    const TaUndoSnap *sn = &u->snaps[--u->pos];
    mem_copy(ta->buf, sn->buf, (usize)sn->len + 1);
    ta->len = sn->len;
    ta->cursor = sn->cursor;
    ta->sel_anchor = sn->sel_anchor;
    ta->has_sel = sn->has_sel;
    ta->preferred_x = IDX_NONE;
    ta->ensure_caret_vis = 1;
    return 1;
}

static inline b32 textarea_redo(TextArea *ta) {
    if (!ta || !ta->undo || ta->undo->pos >= ta->undo->count) return 0;
    TaUndoStack *u = ta->undo;
    u->pos++;
    if (u->pos < BASE_TA_UNDO_CAP) {
        const TaUndoSnap *sn = &u->snaps[u->pos];
        mem_copy(ta->buf, sn->buf, (usize)sn->len + 1);
        ta->len = sn->len;
        ta->cursor = sn->cursor;
        ta->sel_anchor = sn->sel_anchor;
        ta->has_sel = sn->has_sel;
        ta->preferred_x = IDX_NONE;
        ta->ensure_caret_vis = 1;
        return 1;
    }
    u->pos--;
    return 0;
}

static inline void textarea_clear(TextArea *ta) {
    ta->buf[0] = 0;
    ta->len = 0;
    ta->cursor = 0;
    ta->sel_anchor = 0;
    ta->has_sel = 0;
    ta->dragging = 0;
    ta->preferred_x = IDX_NONE;
    mem_zero(&ta->scroll, sizeof(ta->scroll));
    if (ta->undo) {
        ta->undo->count = 0;
        ta->undo->pos = 0;
    }
}

static inline void textarea_select_all(TextArea *ta) {
    ta->sel_anchor = 0;
    ta->cursor = ta->len;
    ta->has_sel = (ta->len > 0);
}

static inline b32 textarea_delete_range(TextArea *ta, isize lo, isize hi) {
    lo = isize_clamp(0, lo, ta->len);
    hi = isize_clamp(lo, hi, ta->len);
    if (hi <= lo) return 0;
    mem_move(ta->buf + lo, ta->buf + hi, (usize)(ta->len - hi));
    ta->len -= (hi - lo);
    ta->buf[ta->len] = 0;
    ta->cursor = lo;
    textarea_clear_sel(ta);
    ta->preferred_x = IDX_NONE;
    ta->ensure_caret_vis = 1;
    return 1;
}

static inline b32 textarea_delete_sel(TextArea *ta) {
    isize lo = 0;
    isize hi = 0;
    if (!textarea_sel_range(ta, &lo, &hi)) return 0;
    return textarea_delete_range(ta, lo, hi);
}

static inline b32 textarea_insert(TextArea *ta, const u8 *bytes, isize len, f64 now_sec, u8 undo_kind) {
    if (!bytes || len <= 0) return 0;
    textarea_push_undo(ta, undo_kind, now_sec);
    b32 changed = textarea_delete_sel(ta);
    isize avail = (isize)BASE_TEXTAREA_CAP - 1 - ta->len;
    if (avail <= 0) return changed;

    isize clean_len = 0;
    for (isize i = 0; i < len && clean_len < avail; ++i) {
        u8 b = bytes[i];
        if (b == '\r') {
            if (i + 1 < len && bytes[i + 1] == '\n') continue;
            clean_len++;
        } else {
            clean_len++;
        }
    }
    if (clean_len <= 0) return changed;
    mem_move(ta->buf + ta->cursor + clean_len, ta->buf + ta->cursor, (usize)(ta->len - ta->cursor));
    isize w = 0;
    for (isize i = 0; i < len && w < clean_len; ++i) {
        u8 b = bytes[i];
        if (b == '\r') {
            if (i + 1 < len && bytes[i + 1] == '\n') continue;
            ta->buf[ta->cursor + w++] = '\n';
        } else {
            ta->buf[ta->cursor + w++] = (char)b;
        }
    }
    ta->len += clean_len;
    ta->cursor += clean_len;
    ta->buf[ta->len] = 0;
    textarea_clear_sel(ta);
    ta->preferred_x = IDX_NONE;
    ta->ensure_caret_vis = 1;
    return 1;
}

static inline b32 textarea_insert_quote(TextArea *ta, i64 post_no, f64 now_sec) {
    if (!ta || post_no <= 0) return 0;
    char q[BASE_TA_QUOTE_CAP];
    b32 need_nl = (ta->cursor > 0 && ta->buf[ta->cursor - 1] != '\n');
    isize n = cstr_fmt(q, (isize)sizeof(q), "%s>>%lld\n", need_nl ? "\n" : "", post_no);
    return textarea_insert(ta, (const u8 *)q, n, now_sec, 0);
}

static inline isize ta_step_left(const TextArea *ta, isize pos) {
    if (pos <= 0) return 0;
    pos--;
    while (pos > 0 && ((u8)ta->buf[pos] & UTF8_CONT_MASK) == UTF8_CONT_TAG) pos--;
    return pos;
}

static inline isize ta_step_right(const TextArea *ta, isize pos) {
    if (pos >= ta->len) return ta->len;
    pos++;
    while (pos < ta->len && ((u8)ta->buf[pos] & UTF8_CONT_MASK) == UTF8_CONT_TAG) pos++;
    return pos;
}

static inline isize ta_word_left(const TextArea *ta, isize pos) {
    if (pos > 0 && ta->buf[pos - 1] == '\n') return pos - 1;
    while (pos > 0 && ta->buf[pos - 1] != '\n' && !textbox_is_word_byte((u8)ta->buf[pos - 1])) {
        pos = ta_step_left(ta, pos);
    }
    while (pos > 0 && textbox_is_word_byte((u8)ta->buf[pos - 1])) {
        pos = ta_step_left(ta, pos);
    }
    return pos;
}

static inline isize ta_word_right(const TextArea *ta, isize pos) {
    if (pos < ta->len && ta->buf[pos] == '\n') return pos + 1;
    while (pos < ta->len && ta->buf[pos] != '\n' && !textbox_is_word_byte((u8)ta->buf[pos])) {
        pos = ta_step_right(ta, pos);
    }
    while (pos < ta->len && textbox_is_word_byte((u8)ta->buf[pos])) {
        pos = ta_step_right(ta, pos);
    }
    return pos;
}

static inline void ta_move_cursor(TextArea *ta, isize target, b32 extend_sel) {
    if (extend_sel) {
        if (!ta->has_sel) {
            ta->has_sel = 1;
            ta->sel_anchor = ta->cursor;
        }
    } else {
        textarea_clear_sel(ta);
    }
    ta->cursor = isize_clamp(0, target, ta->len);
    if (ta->has_sel && ta->sel_anchor == ta->cursor) textarea_clear_sel(ta);
    ta->ensure_caret_vis = 1;
}

/* ---- NoteDesk-Ported Subpixel 26.6 Measurement, Hit-Testing & Word Wrap ---- */

static inline i64 ta_next_glyph_26_6(Str text, isize p, isize end, const OS_FontPage *pg,
                                     OS_FontStyle st, i32 px, u32 *io_prev, u32 *out_cp, isize *out_next) {
    u8 b = text.data[p];
    i64 adv = 0;
    u32 prev = *io_prev;
    if (pg && b >= (u8)ASCII_SPACE && b <= (u8)BASE_TA_ASCII_PRINT_HI) {
        u32 idx = (u32)b - (u32)ASCII_SPACE;
        if (prev >= (u32)ASCII_SPACE && prev <= (u32)BASE_TA_ASCII_PRINT_HI) {
            adv += (i64)pg->ascii_kern_26_6[prev - (u32)ASCII_SPACE][idx];
        }
        adv += (pg->ascii_adv_26_6[idx] > 0) ? (i64)pg->ascii_adv_26_6[idx] : ((i64)pg->ascii_adv[idx] << OS_FONT_ADV_SHIFT);
        *io_prev = (u32)b;
        if (out_cp) *out_cp = (u32)b;
        *out_next = p + 1;
        return adv;
    }
    const u8 *pp = text.data + p;
    u32 cp = utf8_next(&pp, text.data + end);
    if (prev != 0) adv += (i64)os_font_kerning_26_6(st, px, prev, cp);
    OS_Glyph g = os_font_glyph(st, px, cp);
    adv += (g.adv_26_6 > 0) ? (i64)g.adv_26_6 : ((i64)g.advance << OS_FONT_ADV_SHIFT);
    *io_prev = cp;
    if (out_cp) *out_cp = cp;
    *out_next = (isize)(pp - text.data);
    return adv;
}

static inline i32 ta_measure_span_px(Str text, isize s0, isize s1, OS_FontStyle st, i32 px) {
    s0 = isize_clamp(0, s0, text.len);
    s1 = isize_clamp(s0, s1, text.len);
    if (s0 >= s1) return 0;
    const OS_FontPage *pg = os_font_page(st, px);
    i64 x = 0;
    u32 prev = 0;
    isize p = s0;
    while (p < s1) {
        isize next_p = p + 1;
        x += ta_next_glyph_26_6(text, p, s1, pg, st, px, &prev, 0, &next_p);
        p = next_p;
    }
    return (i32)((x + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT);
}

static inline isize ta_byte_from_x_px(Str text, isize s0, isize s1, i32 target_x, OS_FontStyle st, i32 px) {
    s0 = isize_clamp(0, s0, text.len);
    s1 = isize_clamp(s0, s1, text.len);
    if (s0 >= s1 || target_x <= 0) return s0;
    const OS_FontPage *pg = os_font_page(st, px);
    i64 tgt = (i64)target_x << OS_FONT_ADV_SHIFT;
    i64 x = 0;
    u32 prev = 0;
    isize p = s0;
    while (p < s1) {
        isize next_p = p + 1;
        i64 adv = ta_next_glyph_26_6(text, p, s1, pg, st, px, &prev, 0, &next_p);
        if (adv > 0 && tgt < x + adv) {
            return ((tgt - x) * (i64)BASE_TA_MID_SCALE < adv) ? p : next_p;
        }
        x += adv;
        p = next_p;
    }
    return s1;
}

static inline b32 ta_is_break_punct(u32 cp) {
    return cp == ' ' || cp == '\t' || cp == '-' || cp == '/' || cp == '\\' || cp == ',' || cp == ';' || cp == ':';
}

static inline i32 ta_layout_rows(Str text, OS_FontStyle st, i32 px, i32 max_w, TaVisRow *out, i32 max_rows) {
    if (!out || max_rows <= 0) return 0;
    if (text.len <= 0) {
        out[0] = (TaVisRow){ 0, 0, 0, 1 };
        return 1;
    }
    max_w = i32_max(BASE_TA_MIN_WRAP_W, max_w);
    const OS_FontPage *pg = os_font_page(st, px);
    i64 max_26_6 = (i64)max_w << OS_FONT_ADV_SHIFT;

    i32 n = 0;
    isize line_s = 0;
    while (line_s <= text.len && n < max_rows) {
        isize line_e = line_s;
        while (line_e < text.len && text.data[line_e] != '\n') line_e++;
        if (line_e == line_s) {
            out[n++] = (TaVisRow){ (i32)line_s, (i32)line_s, 0, 1 };
            if (line_e >= text.len) break;
            line_s = line_e + 1;
            continue;
        }
        isize seg_s = line_s;
        while (seg_s < line_e && n < max_rows) {
            if (n == max_rows - 1) {
                out[n++] = (TaVisRow){ (i32)seg_s, (i32)line_e, ta_measure_span_px(text, seg_s, line_e, st, px), 1 };
                seg_s = line_e;
                break;
            }
            isize p = seg_s;
            isize last_brk = seg_s;
            i64 last_brk_w = 0;
            i64 cur_x = 0;
            u32 prev = 0;
            b32 wrapped = 0;
            while (p < line_e) {
                isize next_p = p + 1;
                u32 cp = 0;
                u32 next_prev = prev;
                i64 adv = ta_next_glyph_26_6(text, p, line_e, pg, st, px, &next_prev, &cp, &next_p);
                if (p > seg_s && adv > 0 && cur_x + adv > max_26_6) {
                    isize brk = (last_brk > seg_s) ? last_brk : p;
                    i64 brk_w = (last_brk > seg_s) ? last_brk_w : cur_x;
                    out[n++] = (TaVisRow){ (i32)seg_s, (i32)brk, (i32)((brk_w + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT), 0 };
                    seg_s = brk;
                    wrapped = 1;
                    break;
                }
                cur_x += adv;
                if (ta_is_break_punct(cp)) {
                    last_brk = next_p;
                    last_brk_w = cur_x;
                }
                prev = next_prev;
                p = next_p;
            }
            if (!wrapped) {
                out[n++] = (TaVisRow){ (i32)seg_s, (i32)line_e, (i32)((cur_x + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT), 1 };
                seg_s = line_e;
            }
        }
        if (line_e >= text.len) break;
        line_s = line_e + 1;
    }
    return n > 0 ? n : 1;
}

static inline i32 ta_find_caret_row(const TaVisRow *rows, i32 nrows, isize cursor) {
    for (i32 i = 0; i < nrows; ++i) {
        if (cursor >= (isize)rows[i].start &&
            (cursor < (isize)rows[i].end || (cursor == (isize)rows[i].end && (rows[i].hard_end || i == nrows - 1)))) {
            return i;
        }
    }
    return i32_max(0, nrows - 1);
}

static inline b32 textarea_handle_input(TextArea *ta, const OS_Input *inp, Arena *scratch,
                                        i32 font_px, i32 wrap_w, f64 now_sec, b32 *out_submit) {
    b32 changed = 0;
    if (out_submit) *out_submit = 0;
    if (inp->text_len > 0) {
        changed |= textarea_insert(ta, inp->text_utf8, inp->text_len, now_sec, 1);
    }

    for (isize i = 0; i < inp->key_count; ++i) {
        OS_Key k = inp->keys[i].key;
        u32 m = inp->keys[i].mods;
        b32 ctrl  = (m & OS_MOD_CTRL) != 0;
        b32 shift = (m & OS_MOD_SHIFT) != 0;
        isize lo = 0;
        isize hi = 0;

        if (k == OS_KEY_RETURN) {
            if (ctrl) {
                if (out_submit) *out_submit = 1;
            } else {
                u8 nl = '\n';
                changed |= textarea_insert(ta, &nl, 1, now_sec, 0);
            }
        } else if (k == OS_KEY_BACKSPACE) {
            if (textarea_sel_range(ta, &lo, &hi)) {
                textarea_push_undo(ta, 0, now_sec);
                changed |= textarea_delete_range(ta, lo, hi);
            } else if (ta->cursor > 0) {
                textarea_push_undo(ta, 2, now_sec);
                isize dst = ctrl ? ta_word_left(ta, ta->cursor) : ta_step_left(ta, ta->cursor);
                changed |= textarea_delete_range(ta, dst, ta->cursor);
            }
        } else if (k == OS_KEY_DELETE) {
            if (textarea_sel_range(ta, &lo, &hi)) {
                textarea_push_undo(ta, 0, now_sec);
                changed |= textarea_delete_range(ta, lo, hi);
            } else if (ta->cursor < ta->len) {
                textarea_push_undo(ta, BASE_TA_UNDO_DEL, now_sec);
                isize dst = ctrl ? ta_word_right(ta, ta->cursor) : ta_step_right(ta, ta->cursor);
                changed |= textarea_delete_range(ta, ta->cursor, dst);
            }
        } else if (k == OS_KEY_LEFT) {
            isize dst = (!shift && !ctrl && textarea_sel_range(ta, &lo, &hi))
                            ? lo : (ctrl ? ta_word_left(ta, ta->cursor) : ta_step_left(ta, ta->cursor));
            ta_move_cursor(ta, dst, shift);
            ta->preferred_x = IDX_NONE;
        } else if (k == OS_KEY_RIGHT) {
            isize dst = (!shift && !ctrl && textarea_sel_range(ta, &lo, &hi))
                            ? hi : (ctrl ? ta_word_right(ta, ta->cursor) : ta_step_right(ta, ta->cursor));
            ta_move_cursor(ta, dst, shift);
            ta->preferred_x = IDX_NONE;
        } else if (k == OS_KEY_UP || k == OS_KEY_DOWN) {
            ArenaTemp tmp = arena_temp_begin(scratch);
            TaVisRow *rows = arena_push_raw(scratch, TaVisRow, BASE_TA_MAX_VIS_ROWS);
            Str ts = textarea_str(ta);
            i32 nr = ta_layout_rows(ts, OS_FONT_REGULAR, font_px, wrap_w, rows, BASE_TA_MAX_VIS_ROWS);
            i32 cr = ta_find_caret_row(rows, nr, ta->cursor);
            if (ta->preferred_x < 0) {
                ta->preferred_x = ta_measure_span_px(ts, (isize)rows[cr].start, ta->cursor, OS_FONT_REGULAR, font_px);
            }
            i32 dr = i32_clamp(0, cr + (k == OS_KEY_DOWN ? 1 : -1), nr - 1);
            if (dr == cr) {
                ta_move_cursor(ta, k == OS_KEY_UP ? 0 : ta->len, shift);
            } else {
                isize hit = ta_byte_from_x_px(ts, (isize)rows[dr].start, (isize)rows[dr].end,
                                              ta->preferred_x, OS_FONT_REGULAR, font_px);
                if (!rows[dr].hard_end && hit >= (isize)rows[dr].end && rows[dr].end > rows[dr].start) {
                    hit = ta_step_left(ta, (isize)rows[dr].end);
                }
                ta_move_cursor(ta, hit, shift);
            }
            arena_temp_end(tmp);
        } else if (k == OS_KEY_HOME || k == OS_KEY_END) {
            if (ctrl) {
                ta_move_cursor(ta, k == OS_KEY_HOME ? 0 : ta->len, shift);
            } else {
                ArenaTemp tmp = arena_temp_begin(scratch);
                TaVisRow *rows = arena_push_raw(scratch, TaVisRow, BASE_TA_MAX_VIS_ROWS);
                Str ts = textarea_str(ta);
                i32 nr = ta_layout_rows(ts, OS_FONT_REGULAR, font_px, wrap_w, rows, BASE_TA_MAX_VIS_ROWS);
                i32 cr = ta_find_caret_row(rows, nr, ta->cursor);
                isize dst = (k == OS_KEY_HOME) ? (isize)rows[cr].start : (isize)rows[cr].end;
                if (k == OS_KEY_END && !rows[cr].hard_end && dst > (isize)rows[cr].start) {
                    dst = ta_step_left(ta, dst);
                }
                ta_move_cursor(ta, dst, shift);
                arena_temp_end(tmp);
            }
            ta->preferred_x = IDX_NONE;
        } else if (ctrl && k == OS_KEY_A) {
            textarea_select_all(ta);
        } else if (ctrl && k == OS_KEY_Z) {
            changed |= shift ? textarea_redo(ta) : textarea_undo(ta);
        } else if (ctrl && k == OS_KEY_Y) {
            changed |= textarea_redo(ta);
        } else if (ctrl && k == OS_KEY_V) {
            Str clip = os_clipboard_get(scratch);
            if (clip.len > 0) changed |= textarea_insert(ta, clip.data, clip.len, now_sec, 0);
        } else if (ctrl && (k == OS_KEY_C || k == OS_KEY_X)) {
            b32 has_s = textarea_sel_range(ta, &lo, &hi);
            os_clipboard_set(has_s ? str_make(ta->buf + lo, hi - lo) : textarea_str(ta));
            if (k == OS_KEY_X) {
                textarea_push_undo(ta, 0, now_sec);
                if (has_s) changed |= textarea_delete_range(ta, lo, hi);
                else {
                    ta->buf[0] = 0;
                    ta->len = 0;
                    ta->cursor = 0;
                    textarea_clear_sel(ta);
                    changed = 1;
                }
            }
        }
    }
    return changed;
}

static inline b32 ui_textarea_impl(const UiFrame *ui, Arena *scratch, Rect r, TextArea *ta,
                                   i32 font_px, Str placeholder, b32 focused,
                                   Color greentext_col, Color quotelink_col,
                                   f64 now_sec, b32 *out_scroll_consumed UI_SRC_PARAMS) {
    i32 pad = ui_sc(ui->scale, BASE_TA_PAD_DP, BASE_TA_PAD_MIN);
    i32 sb_w = ui_sc(ui->scale, BASE_TA_SBAR_W_DP, BASE_TA_SBAR_MIN_W);
    OS_FontMetrics fm = os_font_metrics(OS_FONT_REGULAR, font_px);
    i32 lh = i32_max(1, fm.line_height);

    Rect inner_probe = rect_pad(r, 1);
    i32 probe_w = i32_max(BASE_TA_MIN_WRAP_W, inner_probe.w - sb_w - pad * 2);
    ArenaTemp tmp = arena_temp_begin(scratch);
    TaVisRow *rows = arena_push_raw(scratch, TaVisRow, BASE_TA_MAX_VIS_ROWS);
    Str ts = textarea_str(ta);
    i32 nr = ta_layout_rows(ts, OS_FONT_REGULAR, font_px, probe_w, rows, BASE_TA_MAX_VIS_ROWS);
    f32 tot_h = (f32)(nr * lh);
    i32 text_h = i32_max(1, inner_probe.h - pad * 2);
    f32 max_s = f32_max(0.0f, tot_h - (f32)text_h);
    b32 show_sb = (max_s > BASE_TA_EPS);

    Rect box_r = r;
    Rect sbar_r = show_sb ? rect_cut_right(&box_r, sb_w) : rect_make(0, 0, 0, 0);
    Rect inner = rect_pad(box_r, 1);
    Rect text_r = rect_pad_xy(inner, pad, pad);
    if (!show_sb) {
        i32 full_w = i32_max(BASE_TA_MIN_WRAP_W, text_r.w);
        if (full_w != probe_w) {
            nr = ta_layout_rows(ts, OS_FONT_REGULAR, font_px, full_w, rows, BASE_TA_MAX_VIS_ROWS);
            tot_h = (f32)(nr * lh);
            max_s = f32_max(0.0f, tot_h - (f32)text_r.h);
        }
    }

    UI_VERIFY_SCOPE_BEGIN(ui->c, UI_WT_TEXTBOX, UI_WK_INTERACTIVE,
                          placeholder.len > 0 ? placeholder : STR("textarea"), box_r,
                          UI_WF_ENABLED | UI_WF_ALLOW_TEXT_CLIP | (focused ? UI_WF_FOCUSED : 0),
                          __FILE__, ui_f_, ui_l_);

    if (ta->ensure_caret_vis && focused) {
        i32 cr = ta_find_caret_row(rows, nr, ta->cursor);
        f32 cy0 = (f32)(cr * lh);
        f32 cy1 = cy0 + (f32)lh;
        if (cy0 < ta->scroll.target_y) ta->scroll.target_y = cy0;
        else if (cy1 > ta->scroll.target_y + (f32)text_r.h) ta->scroll.target_y = cy1 - (f32)text_r.h;
        ta->scroll.target_y = f32_clamp(0.0f, ta->scroll.target_y, max_s);
        ta->scroll.cur_y = ta->scroll.target_y;
        ta->ensure_caret_vis = 0;
    }

    b32 hot = ui->allow_input && rect_contains_raw(box_r, ui->inp->mouse_x, ui->inp->mouse_y);
    b32 in_text = ui->allow_input && ui_region_contains(inner, ui->inp->mouse_x, ui->inp->mouse_y);
    if (in_text && ui->cursor) *ui->cursor = OS_CURSOR_IBEAM;

    if (hot && f32_abs(ui->inp->scroll_y) > BASE_TA_EPS) {
        ta->scroll.target_y = f32_clamp(0.0f, ta->scroll.target_y + ui->inp->scroll_y * BASE_TA_WHEEL_STEP_DP * ui->scale, max_s);
        ta->scroll.cur_y = ta->scroll.target_y;
        if (out_scroll_consumed) *out_scroll_consumed = 1;
        if (ui->needs_redraw) *ui->needs_redraw = 1;
    }
    if (smooth_scroll_step(&ta->scroll, max_s, ui->dt, 0) && ui->needs_redraw) *ui->needs_redraw = 1;

    i32 sy = (i32)(ta->scroll.cur_y + 0.5f);
    b32 clicked = 0;
    if (in_text && ui->inp->btn_pressed[OS_MBTN_LEFT]) {
        clicked = 1;
        i32 ry = i32_clamp(0, (ui->inp->mouse_y - text_r.y + sy) / lh, nr - 1);
        isize hit = ta_byte_from_x_px(ts, (isize)rows[ry].start, (isize)rows[ry].end,
                                      ui->inp->mouse_x - text_r.x, OS_FONT_REGULAR, font_px);
        b32 same_spot = (now_sec - ta->last_click_t <= BASE_TA_DBLCLICK_SEC &&
                         i32_abs(ui->inp->mouse_x - ta->last_click_x) <= BASE_TA_CLICK_DIST_PX &&
                         i32_abs(ui->inp->mouse_y - ta->last_click_y) <= BASE_TA_CLICK_DIST_PX);
        ta->click_count = same_spot ? ((ta->click_count % BASE_TA_CLICK_CYCLE) + 1) : 1;
        ta->last_click_t = now_sec;
        ta->last_click_x = ui->inp->mouse_x;
        ta->last_click_y = ui->inp->mouse_y;
        if (ta->click_count == 2) {
            isize w0 = hit;
            isize w1 = hit;
            while (w0 > 0 && textbox_is_word_byte((u8)ta->buf[w0 - 1])) w0 = ta_step_left(ta, w0);
            while (w1 < ta->len && textbox_is_word_byte((u8)ta->buf[w1])) w1 = ta_step_right(ta, w1);
            ta->sel_anchor = w0;
            ta->cursor = w1;
            ta->has_sel = (w1 > w0);
        } else if (ta->click_count == BASE_TA_CLICK_CYCLE) {
            isize l0 = hit;
            isize l1 = hit;
            while (l0 > 0 && ta->buf[l0 - 1] != '\n') l0--;
            while (l1 < ta->len && ta->buf[l1] != '\n') l1++;
            ta->sel_anchor = l0;
            ta->cursor = l1;
            ta->has_sel = (l1 > l0);
        } else {
            ta_move_cursor(ta, hit, (ui->inp->mods & OS_MOD_SHIFT) != 0);
            ta->dragging = 1;
        }
        ta->preferred_x = IDX_NONE;
        if (ui->needs_redraw) *ui->needs_redraw = 1;
    }
    if (ta->dragging) {
        if (ui->inp->btn_down[OS_MBTN_LEFT]) {
            i32 ry = i32_clamp(0, (ui->inp->mouse_y - text_r.y + sy) / lh, nr - 1);
            isize hit = ta_byte_from_x_px(ts, (isize)rows[ry].start, (isize)rows[ry].end,
                                          ui->inp->mouse_x - text_r.x, OS_FONT_REGULAR, font_px);
            ta_move_cursor(ta, hit, 1);
            if (ui->needs_redraw) *ui->needs_redraw = 1;
        } else {
            ta->dragging = 0;
        }
    }

    draw_rect_fill(ui->c, box_r, ui->style->input_bg);
    draw_rect_outline(ui->c, box_r, focused ? ui->style->highlight : ui->style->input_border, 1);

    isize sel_lo = 0;
    isize sel_hi = 0;
    b32 has_sel = focused && textarea_sel_range(ta, &sel_lo, &sel_hi);

    canvas_push_clip(ui->c, text_r);
    if (ta->len == 0 && placeholder.len > 0) {
        draw_text(ui->c, OS_FONT_REGULAR, font_px, text_r.x, text_r.y, placeholder, ui->style->muted);
    } else {
        i32 cur_row = ta_find_caret_row(rows, nr, ta->cursor);
        for (i32 ri = 0; ri < nr; ++ri) {
            i32 ry = text_r.y + ri * lh - sy;
            if (ry + lh < text_r.y || ry > text_r.y + text_r.h) continue;
            isize s0 = (isize)rows[ri].start;
            isize s1 = (isize)rows[ri].end;

            if (has_sel && sel_hi > s0 && sel_lo < s1) {
                isize hl0 = isize_max(sel_lo, s0);
                isize hl1 = isize_min(sel_hi, s1);
                i32 x0 = text_r.x + ta_measure_span_px(ts, s0, hl0, OS_FONT_REGULAR, font_px);
                i32 x1 = text_r.x + ta_measure_span_px(ts, s0, hl1, OS_FONT_REGULAR, font_px);
                draw_rect_fill(ui->c, rect_make(x0, ry, i32_max(BASE_TA_MIN_SEL_W, x1 - x0), lh), ui->style->active_bg);
            }

            /* Determine line start for greentext / >>quote live coloring */
            isize lstart = s0;
            while (lstart > 0 && ta->buf[lstart - 1] != '\n') lstart--;
            Color col = ui->style->text;
            if (lstart < ta->len && ta->buf[lstart] == '>') {
                if (lstart + 1 < ta->len && ta->buf[lstart + 1] == '>' && quotelink_col.a > 0) col = quotelink_col;
                else if (greentext_col.a > 0) col = greentext_col;
            }
            if (s1 > s0) {
                draw_text(ui->c, OS_FONT_REGULAR, font_px, text_r.x, ry, str_slice(ts, s0, s1), col);
            }
            if (focused && ri == cur_row) {
                i32 cx = text_r.x + ta_measure_span_px(ts, s0, ta->cursor, OS_FONT_REGULAR, font_px);
                draw_rect_fill(ui->c, rect_make(cx, ry + 1, BASE_TA_CARET_W, i32_max(2, lh - 2)), ui->style->text);
            }
        }
    }
    canvas_pop_clip(ui->c);
    UI_VERIFY_SCOPE_END(ui->c);

    if (show_sb) {
        ui_scrollbar(ui, sbar_r, tot_h, (f32)text_r.h, &ta->scroll);
    }
    arena_temp_end(tmp);
    return clicked;
}

#if defined(BASE_UI_VERIFY) && BASE_UI_VERIFY
#define ui_textarea(ui, sc, r, ta, px, ph, foc, gt, ql, now, sc_out) \
    ui_textarea_impl((ui), (sc), (r), (ta), (px), (ph), (foc), (gt), (ql), (now), (sc_out), __FILE__, __LINE__)
#else
#define ui_textarea ui_textarea_impl
#endif
