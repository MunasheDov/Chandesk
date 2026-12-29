/*
 * Code Block Helpers: Parse Flushing, Syntax Color Mapping, Box Chrome,
 * Gutter Line Numbers & Syntax+Find Highlighted Run Rendering (Pure C11).
 * Zero OS headers, zero JSON, zero libc.
 */

#ifdef CHAN_CODEBLOCK_PARSE_ONLY
#ifndef CHAN_CODEBLOCK_PARSE_H
#define CHAN_CODEBLOCK_PARSE_H

static inline isize parse_code_append_raw(u8 *dst, isize cur, isize cap, Str raw) {
    if (raw.len <= 0 || cur >= cap) return cur;
    isize n = html_unescape_into(dst + cur, cap - cur, raw);
    isize w = cur;
    for (isize r = cur; r < cur + n; ++r) {
        if (dst[r] == '\r') {
            if (r + 1 < cur + n && dst[r + 1] == '\n') continue;
            dst[w++] = '\n';
        } else {
            dst[w++] = dst[r];
        }
    }
    return w;
}

static inline void parse_flush_code_block(Arena *a, CommentTokenSlice *toks, CodeBlockSlice *blocks,
                                          Str raw, b32 is_pre, i32 spoiler_id) {
    isize s = 0;
    isize e = raw.len;
    if (is_pre && e > s) {
        if (raw.data[s] == '\n') s++;
        if (e > s && raw.data[e - 1] == '\n') e--;
    }
    if (e <= s) return;

    Str code_text = str_clone(a, str_slice(raw, s, e));
    i32 line_count = 1;
    for (isize k = 0; k < code_text.len; ++k) {
        if (code_text.data[k] == '\n') line_count++;
    }
    b32 is_inline = (!is_pre && line_count == 1);
    i16 block_id = 0;
    if (blocks && blocks->len < SYN_MAX_BLOCKS_PER_POST) {
        CodeBlock *cb = cblock_slice_push(a, blocks);
        cb->text = code_text;
        cb->line_count = line_count;
        cb->is_inline = (u8)is_inline;
        cb->lang = is_inline ? SYN_LANG_PLAIN : syn_detect_lang(code_text);
        cb->spans = syn_tokenize_arena(a, code_text, cb->lang, &cb->span_count);
        block_id = (i16)blocks->len;
    }

    isize pos = 0;
    while (pos <= code_text.len) {
        isize eol = pos;
        while (eol < code_text.len && code_text.data[eol] != '\n') eol++;
        if (eol > pos) {
            CommentToken *t = ctok_slice_push(a, toks);
            t->kind = TOK_CODE;
            t->code_block_id = block_id;
            t->code_byte_off = (i32)pos;
            t->spoiler_id = spoiler_id;
            t->text = str_slice(code_text, pos, eol);
        }
        if (eol < code_text.len) {
            CommentToken *nl = ctok_slice_push(a, toks);
            nl->kind = TOK_NEWLINE;
            nl->code_block_id = block_id;
            nl->code_byte_off = (i32)eol;
            nl->spoiler_id = spoiler_id;
            nl->text = STR("\n");
            pos = eol + 1;
        } else {
            break;
        }
    }
}

#endif /* CHAN_CODEBLOCK_PARSE_H */
#else /* Rendering & Layout Helpers */
#ifndef CHAN_CODEBLOCK_UI_H
#define CHAN_CODEBLOCK_UI_H

#include "app/chan_find.h"

enum {
    CODE_BOX_PAD_X        = 10,
    CODE_BOX_PAD_Y        = 6,
    CODE_BOX_MARGIN_Y     = 5,
    CODE_BOX_MIN_W        = 180,
    CODE_HDR_PAD_X        = 8,
    CODE_HDR_PAD_V        = 3,
    CODE_HDR_GAP_MIN      = 28,
    CODE_GUTTER_PAD_X     = 6,
    CODE_GUTTER_MIN_DIGS  = 2,
    CODE_INNER_MIN_W      = 120,
    CODE_LINE_NO_BUF_CAP  = 16,
    CODE_COPY_BTN_PAD_X   = 4,
};

static const f64 kCodeCopyFeedbackSec = 1.6;

static inline const CodeBlock *post_get_code_block(const Post *p, i32 code_block_id) {
    if (!p || code_block_id <= 0 || (isize)code_block_id > p->code_block_count) return 0;
    return &p->code_blocks[code_block_id - 1];
}

static inline Color syn_tok_color(const ThemePalette *th, SynTokKind kind) {
    switch (kind) {
        case SYN_KEYWORD: return th->syn_keyword;
        case SYN_TYPE:    return th->syn_type;
        case SYN_STRING:  return th->syn_string;
        case SYN_NUMBER:  return th->syn_number;
        case SYN_COMMENT: return th->syn_comment;
        case SYN_PREPROC: return th->syn_preproc;
        case SYN_FUNC:    return th->syn_func;
        default:          return th->code_fg;
    }
}

static inline const CodeBlockBox *comment_find_code_box(const CommentLayout *cl, i32 code_block_id) {
    if (!cl || code_block_id <= 0) return 0;
    for (isize i = 0; i < cl->code_box_count; ++i) {
        if (cl->code_boxes[i].code_block_id == code_block_id) return &cl->code_boxes[i];
    }
    return 0;
}

static inline void draw_code_block_boxes(PostRenderCtx *ctx, const Post *p, const CommentLayout *cl,
                                         i32 com_x0, i32 com_y0, i32 text_px,
                                         b32 *out_consumed_click) {
    if (!cl || cl->code_box_count <= 0) return;
    AppState *app = ctx->app;
    SwCanvas *c = ctx->canvas;
    const OS_Input *inp = ctx->inp;
    const ThemePalette *th = app_theme(app);

    i32 hdr_px = i32_max(COMMENT_MIN_FONT_PX, text_px - 2);
    OS_FontMetrics fm_hdr = os_font_metrics(OS_FONT_REGULAR, hdr_px);

    for (isize bi = 0; bi < cl->code_box_count; ++bi) {
        const CodeBlockBox *box = &cl->code_boxes[bi];
        const CodeBlock *cb = post_get_code_block(p, box->code_block_id);
        if (!cb) continue;

        Rect br = rect_make(com_x0 + box->x, com_y0 + box->y, box->w, box->h);
        Rect hr = rect_make(br.x, br.y, br.w, box->hdr_h);
        b32 box_vis = (br.y + br.h > c->clip.y && br.y < c->clip.y + c->clip.h);
        b32 hdr_vis = (hr.y + hr.h > c->clip.y && hr.y < c->clip.y + c->clip.h);
        chan_surface_begin(c, CHAN_WT_CODEBLOCK, syn_lang_label(cb->lang), br, UI_WF_ALLOW_OVERFLOW);
        if (box_vis) {
            draw_rect_fill(c, br, th->code_bg);
            if (hdr_vis) {
                draw_rect_fill(c, hr, th->code_hdr_bg);
                draw_rect_fill(c, rect_make(hr.x, hr.y + hr.h - 1, hr.w, 1), th->code_border);
            }
            if (box->gutter_w > 0 && br.h > box->hdr_h) {
                draw_rect_fill(c, rect_make(br.x + box->gutter_w, br.y + box->hdr_h, 1, br.h - box->hdr_h), th->code_border);
            }
            draw_rect_outline(c, br, th->code_border, 1);
        }

        i32 text_y = hr.y + (hr.h - fm_hdr.line_height) / 2;
        Str lang_s = syn_lang_label(cb->lang);
        if (hdr_vis) {
            draw_text_deco_bg(c, OS_FONT_BOLD, hdr_px, hr.x + CODE_HDR_PAD_X, text_y,
                              lang_s, th->muted_text, DECO_NONE, 1, color_pack_xrgb(th->code_hdr_bg));
        }

        if (!ctx->is_preview) {
            b32 copied = (app->copied_code_inst == ctx->instance_id &&
                          app->copied_code_block_id == box->code_block_id &&
                          ctx->now_sec < app->copied_code_until);
            Str clbl = copied ? STR("[Copied]") : STR("[Copy]");
            i32 cw = os_text_width(OS_FONT_REGULAR, hdr_px, clbl);
            i32 cx = hr.x + hr.w - CODE_HDR_PAD_X - cw;
            UiStyle uist = theme_to_ui_style(th);
            UiFrame cuf = { c, inp, &uist, app->zoom, 0.0f, ctx->allow_input && hdr_vis, ctx->out_cursor, ctx->out_needs_redraw };
            b32 clicked_copy = hdr_vis && ui_link_text(&cuf, cx, text_y, hdr_px, clbl,
                                                       copied ? th->greentext : th->link,
                                                       copied ? th->greentext : th->quotelink, 0, 0);
            if (clicked_copy) {
                os_clipboard_set(cb->text);
                app_set_status(app, "Copied %lld bytes (%.*s) to clipboard",
                               (i64)cb->text.len, (i32)lang_s.len, lang_s.cdata);
                app->copied_code_inst = ctx->instance_id;
                app->copied_code_block_id = box->code_block_id;
                app->copied_code_until = ctx->now_sec + kCodeCopyFeedbackSec;
                if (out_consumed_click) *out_consumed_click = 1;
                if (ctx->out_needs_redraw) *ctx->out_needs_redraw = 1;
            }
            if (!clicked_copy && ctx->allow_input) {
                if (ui_region_contains(hr, inp->mouse_x, inp->mouse_y) && inp->btn_pressed[OS_MBTN_LEFT]) {
                    if (out_consumed_click) *out_consumed_click = 1;
                } else {
                    Rect body_r = rect_make(br.x + box->gutter_w, br.y + box->hdr_h,
                                            i32_max(0, br.w - box->gutter_w), i32_max(0, br.h - box->hdr_h));
                    if (ui_region_contains(body_r, inp->mouse_x, inp->mouse_y) &&
                        ctx->out_cursor && *ctx->out_cursor == OS_CURSOR_ARROW) {
                        *ctx->out_cursor = OS_CURSOR_IBEAM;
                    }
                }
            }
        }
        chan_surface_end(c);
    }
}

static inline void draw_code_gutter_line_no(SwCanvas *c, const ThemePalette *th, const CodeBlockBox *box,
                                            i32 com_x0, i32 run_y, i32 code_px, i32 line_no) {
    if (!box || box->gutter_w <= 0 || line_no <= 0) return;
    char lbuf[CODE_LINE_NO_BUF_CAP];
    isize ln = cstr_fmt(lbuf, (isize)sizeof(lbuf), "%d", line_no);
    Str ls = str_make(lbuf, ln);
    i32 lw = os_text_width(OS_FONT_MONO, code_px, ls);
    i32 gx = com_x0 + box->x + box->gutter_w - CODE_GUTTER_PAD_X - lw;
    draw_text_deco_bg(c, OS_FONT_MONO, code_px, gx, run_y, ls, th->code_gutter,
                      DECO_NONE, 1, color_pack_xrgb(th->code_bg));
}

static inline i32 syn_find_first_span(const SynSpan *spans, i32 count, i32 byte_off) {
    i32 lo = 0;
    i32 hi = count;
    for (i32 step = 0; step < SYN_MAX_KW_STEPS && lo < hi; ++step) {
        i32 mid = lo + (hi - lo) / 2;
        if (spans[mid].end <= byte_off) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

static inline b32 code_seg_is_ascii_ws(Str seg, i32 *out_spaces, i32 *out_tabs) {
    i32 sp = 0;
    i32 tb = 0;
    for (isize i = 0; i < seg.len; ++i) {
        u8 ch = seg.data[i];
        if (ch == ' ') sp++;
        else if (ch == '\t') tb++;
        else return 0;
    }
    *out_spaces = sp;
    *out_tabs = tb;
    return 1;
}

static inline void draw_code_run_highlighted(SwCanvas *c, const ThemePalette *th, i32 px, Rect rr,
                                             const CodeBlock *cb, const CommentRun *r,
                                             const ChanFindSpan *com_spans, i32 com_span_n,
                                             i32 active_local, i32 sel_o0, i32 sel_o1,
                                             u32 bg_hint, u32 sel_bg_hint) {
    if (rr.y + rr.h <= c->clip.y || rr.y >= c->clip.y + c->clip.h) return;
    b32 has_sel = (sel_o1 > sel_o0);
    if (!cb || cb->span_count <= 0 || !cb->spans || r->text.len <= 0) {
        if (com_span_n <= 0 && !has_sel) {
            draw_text_deco_bg(c, OS_FONT_MONO, px, rr.x, rr.y, r->text, th->code_fg, DECO_NONE, 1, bg_hint);
        } else {
            draw_comment_run_find_hl(c, th, OS_FONT_MONO, px, rr, r->text, r->char_start, r->char_end,
                                     th->code_fg, DECO_NONE, com_spans, com_span_n, active_local);
        }
        return;
    }

    const OS_FontPage *pg = os_font_page(OS_FONT_MONO, px);
    i32 sp_adv_26_6 = (pg && pg->ascii_adv_26_6[0] > 0)
        ? (i32)pg->ascii_adv_26_6[0]
        : (i32_max(TAB_SPACE_COUNT, os_font_glyph(OS_FONT_MONO, px, ' ').advance) << OS_FONT_ADV_SHIFT);
    i32 tab_w_26_6 = i32_max(TAB_SPACE_COUNT << OS_FONT_ADV_SHIFT, sp_adv_26_6) * TAB_SPACE_COUNT;

    i32 run_s = r->code_byte_off;
    i32 run_len = (i32)r->text.len;
    i32 run_e = run_s + run_len;
    i32 si = syn_find_first_span(cb->spans, cb->span_count, run_s);
    i32 cur = 0;
    i32 pen_x_26_6 = rr.x << OS_FONT_ADV_SHIFT;

    for (i32 iter = 0; iter < run_len && cur < run_len; ++iter) {
        while (si < cb->span_count && cb->spans[si].end <= run_s + cur) si++;
        i32 next = run_len;
        Color col = th->code_fg;
        if (si < cb->span_count && cb->spans[si].start <= run_s + cur) {
            next = i32_min(run_len, cb->spans[si].end - run_s);
            col = syn_tok_color(th, cb->spans[si].kind);
        } else if (si < cb->span_count && cb->spans[si].start < run_e) {
            next = cb->spans[si].start - run_s;
            col = th->code_fg;
        }
        if (has_sel) {
            if (cur < sel_o0 && next > sel_o0) next = sel_o0;
            else if (cur < sel_o1 && next > sel_o1) next = sel_o1;
        }
        if (next <= cur) break;

        Str seg = str_slice(r->text, cur, next);
        i32 ws_sp = 0;
        i32 ws_tb = 0;
        if (com_span_n <= 0 && code_seg_is_ascii_ws(seg, &ws_sp, &ws_tb)) {
            pen_x_26_6 += ws_sp * sp_adv_26_6 + ws_tb * tab_w_26_6;
            cur = next;
            continue;
        }
        i32 pen_x = (pen_x_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
        i32 adv_px = 0;
        if (com_span_n <= 0) {
            u32 seg_bg = (has_sel && cur >= sel_o0 && next <= sel_o1) ? sel_bg_hint : bg_hint;
            adv_px = draw_text_deco_bg(c, OS_FONT_MONO, px, pen_x, rr.y, seg, col, DECO_NONE, 1, seg_bg);
        } else {
            Rect sr = rect_make(pen_x, rr.y, rr.w, rr.h);
            adv_px = draw_comment_run_find_hl(c, th, OS_FONT_MONO, px, sr, seg,
                                              r->char_start + cur, r->char_start + next,
                                              col, DECO_NONE, com_spans, com_span_n, active_local);
        }
        pen_x_26_6 = (pen_x + adv_px) << OS_FONT_ADV_SHIFT;
        cur = next;
    }
}

#endif /* CHAN_CODEBLOCK_UI_H */
#endif
