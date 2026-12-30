/*
 * Core Module: Comment Wrapping/Layout, Spoiler/Inline/Embed State Pools,
 * Inline External Embeds Rendering & Text Selection Extraction (Pure C11).
 * Zero OS headers, zero JSON, zero libc.
 */

#include "base/base_prof.h"
#include "app/chan_codeblock.h"

i32 comment_token_font(TokenKind kind, i32 text_px, OS_FontStyle *out_style) {
    if (out_style) {
        *out_style = (kind == TOK_CODE) ? OS_FONT_MONO
                   : (kind == TOK_BOLD) ? OS_FONT_BOLD : OS_FONT_REGULAR;
    }
    return (kind == TOK_CODE) ? i32_max(COMMENT_MIN_FONT_PX, text_px - 1) : text_px;
}

OS_FontStyle comment_token_font_style(const CommentToken *tok, const BrowserTab *tab,
                                      u64 instance_id, b32 is_preview) {
    if (tok->kind == TOK_CODE) return OS_FONT_MONO;
    if (tok->kind == TOK_BOLD) return OS_FONT_BOLD;
    if (tok->kind == TOK_QUOTELINK && !is_preview && tab &&
        tab_is_inlined(tab, instance_id, tok->target_no)) {
        return OS_FONT_BOLD;
    }
    return OS_FONT_REGULAR;
}

static i32 code_block_gutter_width(i32 line_count, i32 code_px, i32 max_w) {
    if (line_count < 2) return 0;
    i32 digs = 1;
    i32 n = line_count;
    while (n >= PARSE_DEC_BASE) {
        n /= PARSE_DEC_BASE;
        digs++;
    }
    if (digs < CODE_GUTTER_MIN_DIGS) digs = CODE_GUTTER_MIN_DIGS;
    i32 dw = os_text_width(OS_FONT_MONO, code_px, STR("0"));
    i32 gw = digs * dw + CODE_GUTTER_PAD_X * 2;
    if (max_w - gw - CODE_BOX_PAD_X * 2 < CODE_INNER_MIN_W) return 0;
    return gw;
}

typedef struct {
    i32   cb_id;
    isize box_idx;
    i32   line_no;
    i32   max_w;
    i32   x0;
    b32   line_started;
} ActiveCodeBox;

static void close_active_code_box(Arena *a, const Post *p, CommentRunSlice *runs, CodeBoxSlice *boxes,
                                  ActiveCodeBox *acb, i32 max_w, i32 hdr_px, i32 code_line_h,
                                  i32 char_cursor, i32 *pen_x, i32 *pen_y, i32 *max_line_w) {
    if (acb->cb_id <= 0 || acb->box_idx < 0 || acb->box_idx >= boxes->len) return;
    CodeBlockBox *box = &boxes->data[acb->box_idx];
    const CodeBlock *cb = post_get_code_block(p, acb->cb_id);
    if (!acb->line_started) {
        CommentRun *er = crun_slice_push(a, runs);
        er->x = acb->x0;
        er->y = *pen_y;
        er->w = 0;
        er->h = code_line_h;
        er->kind = TOK_CODE;
        er->code_block_id = (i16)acb->cb_id;
        er->code_line_no = acb->line_no;
        er->spoiler_id = box->spoiler_id;
        er->char_start = char_cursor;
        er->char_end = char_cursor;
    }
    i32 cur_w = *pen_x - acb->x0;
    if (cur_w > acb->max_w) acb->max_w = cur_w;
    *pen_y += code_line_h + CODE_BOX_PAD_Y;

    Str lbl = cb ? syn_lang_label(cb->lang) : STR("Code");
    i32 hdr_min_w = os_text_width(OS_FONT_BOLD, hdr_px, lbl) +
                    os_text_width(OS_FONT_REGULAR, hdr_px, STR("[Copied]")) +
                    CODE_HDR_GAP_MIN;
    i32 content_w = box->gutter_w + box->pad_x + acb->max_w + box->pad_x;
    i32 min_w = i32_min(max_w, i32_max(CODE_BOX_MIN_W, hdr_min_w));
    box->w = i32_clamp(min_w, content_w, max_w);
    box->h = *pen_y - box->y;
    if (box->w > *max_line_w) *max_line_w = box->w;
    *pen_x = 0;
    *pen_y += CODE_BOX_MARGIN_Y;
    mem_zero(acb, sizeof(*acb));
    acb->box_idx = -1;
}

CommentLayout layout_comment_tokens(Arena *a, const AppState *app, const Post *p, i32 max_w, i32 font_px,
                                    const BrowserTab *tab, u64 instance_id, b32 is_preview) {
    CommentLayout out = {0};
    if (!p || p->token_count <= 0) return out;
    PROF_BEGIN("layout_comment_tokens");

    max_w = i32_max(COMMENT_MIN_WRAP_W, max_w);
    i32 code_px = i32_max(COMMENT_MIN_FONT_PX, font_px - 1);
    i32 hdr_px  = i32_max(COMMENT_MIN_FONT_PX, font_px - 2);
    OS_FontMetrics fm_reg  = os_font_metrics(OS_FONT_REGULAR, font_px);
    OS_FontMetrics fm_mono = os_font_metrics(OS_FONT_MONO, code_px);
    OS_FontMetrics fm_hdr  = os_font_metrics(OS_FONT_REGULAR, hdr_px);
    i32 line_h      = i32_max(fm_reg.line_height, fm_mono.line_height) + 2;
    i32 code_line_h = fm_mono.line_height + 2;
    i32 cb_hdr_h    = fm_hdr.line_height + CODE_HDR_PAD_V * 2;

    CommentRunSlice runs = {0};
    CodeBoxSlice boxes = {0};
    ActiveCodeBox acb = {0};
    acb.box_idx = -1;
    b32 just_closed_box = 0;

    i32 pen_x = 0;
    i32 pen_y = 0;
    i32 max_line_w = 0;
    i32 char_cursor = 0;

    for (isize ti = 0; ti < p->token_count; ++ti) {
        const CommentToken *tok = &p->tokens[ti];
        const CodeBlock *tok_cb = post_get_code_block(p, tok->code_block_id);
        b32 tok_is_box = (tok_cb != 0 && !tok_cb->is_inline);

        if (acb.cb_id > 0 && (!tok_is_box || tok->code_block_id != acb.cb_id)) {
            close_active_code_box(a, p, &runs, &boxes, &acb, max_w, hdr_px, code_line_h,
                                  char_cursor, &pen_x, &pen_y, &max_line_w);
            just_closed_box = 1;
        }

        if (tok_is_box && acb.cb_id == 0) {
            if (pen_x > 0) {
                if (pen_x > max_line_w) max_line_w = pen_x;
                pen_x = 0;
                pen_y += line_h;
            } else if (pen_y > 0 && !just_closed_box) {
                pen_y += CODE_BOX_MARGIN_Y;
            }
            just_closed_box = 0;
            CodeBlockBox *box = cbox_slice_push(a, &boxes);
            i32 gw = code_block_gutter_width(tok_cb->line_count, code_px, max_w);
            box->x = 0;
            box->y = pen_y;
            box->hdr_h = cb_hdr_h;
            box->gutter_w = gw;
            box->pad_x = CODE_BOX_PAD_X;
            box->code_block_id = tok->code_block_id;
            box->spoiler_id = tok->spoiler_id;
            box->line_count = tok_cb->line_count;

            pen_y += cb_hdr_h + CODE_BOX_PAD_Y;
            acb.cb_id = tok->code_block_id;
            acb.box_idx = boxes.len - 1;
            acb.line_no = 1;
            acb.max_w = 0;
            acb.x0 = gw + CODE_BOX_PAD_X;
            acb.line_started = 0;
            pen_x = acb.x0;
        }

        if (tok->kind == TOK_NEWLINE) {
            if (acb.cb_id > 0) {
                if (!acb.line_started) {
                    CommentRun *er = crun_slice_push(a, &runs);
                    er->x = acb.x0;
                    er->y = pen_y;
                    er->w = 0;
                    er->h = code_line_h;
                    er->tok_idx = ti;
                    er->kind = TOK_CODE;
                    er->code_block_id = (i16)acb.cb_id;
                    er->code_byte_off = tok->code_byte_off;
                    er->code_line_no = acb.line_no;
                    er->spoiler_id = tok->spoiler_id;
                    er->char_start = char_cursor;
                    er->char_end = char_cursor;
                }
                i32 used_w = pen_x - acb.x0;
                if (used_w > acb.max_w) acb.max_w = used_w;
                pen_x = acb.x0;
                pen_y += code_line_h;
                acb.line_no++;
                acb.line_started = 0;
                char_cursor++;
                continue;
            }
            if (just_closed_box) {
                just_closed_box = 0;
                char_cursor++;
                continue;
            }
            if (pen_x > max_line_w) max_line_w = pen_x;
            pen_x = 0;
            pen_y += line_h;
            char_cursor++;
            continue;
        }

        just_closed_box = 0;
        OS_FontStyle st = comment_token_font_style(tok, tab, instance_id, is_preview);
        i32 px = (tok->kind == TOK_CODE) ? code_px : font_px;
        i32 row_start_x = (acb.cb_id > 0) ? acb.x0 : 0;
        i32 row_max_x   = (acb.cb_id > 0) ? i32_max(acb.x0 + CODE_INNER_MIN_W, max_w - CODE_BOX_PAD_X) : max_w;
        i32 row_h       = (acb.cb_id > 0) ? code_line_h : line_h;

        const OS_FontPage *pg = os_font_page(st, px);
        i32 tab_w = pg ? (i32_max(COMMENT_TAB_SPACES, (i32)pg->ascii_adv[0]) * COMMENT_TAB_SPACES)
                       : (i32_max(COMMENT_TAB_SPACES, os_font_glyph(st, px, ' ').advance) * COMMENT_TAB_SPACES);

        isize pos = 0;
        while (pos < tok->text.len) {
            isize seg_start = pos;
            isize seg_end = pos;
            i32 seg_w = 0;
            i32 seg_w_26_6 = 0;
            u32 prev_cp = 0;
            isize last_space_end = -1;
            i32 last_space_w = 0;
            i32 last_space_w_26_6 = 0;

            const u8 *cur = tok->text.data + pos;
            const u8 *end = tok->text.data + tok->text.len;
            while (cur < end) {
                u8 b0 = *cur;
                u32 cp = 0;
                i32 adv_26_6 = 0;
                i32 kern_26_6 = 0;
                if (pg && b0 >= (u8)COMMENT_ASCII_FIRST && b0 < (u8)COMMENT_ASCII_END) {
                    cp = b0;
                    i32 idx = (i32)b0 - COMMENT_ASCII_FIRST;
                    adv_26_6 = (i32)pg->ascii_adv_26_6[idx];
                    if (prev_cp >= (u32)COMMENT_ASCII_FIRST && prev_cp < (u32)COMMENT_ASCII_END) {
                        kern_26_6 = (i32)pg->ascii_kern_26_6[(i32)prev_cp - COMMENT_ASCII_FIRST][idx];
                    }
                    cur++;
                } else {
                    cp = utf8_next(&cur, end);
                    if (cp == '\n' || cp == '\r') {
                        adv_26_6 = 0;
                    } else if (cp == '\t') {
                        adv_26_6 = tab_w << OS_FONT_ADV_SHIFT;
                    } else {
                        adv_26_6 = os_font_glyph(st, px, cp).adv_26_6;
                        if (prev_cp) kern_26_6 = os_font_kerning_26_6(st, px, prev_cp, cp);
                    }
                }
                i32 next_w_26_6 = seg_w_26_6 + kern_26_6 + adv_26_6;
                i32 next_w = (next_w_26_6 + OS_FONT_ADV_HALF) >> OS_FONT_ADV_SHIFT;
                if (pen_x + next_w > row_max_x && (pen_x > row_start_x || seg_end > seg_start)) {
                    if (last_space_end > seg_start) {
                        seg_end = last_space_end;
                        seg_w   = last_space_w;
                        seg_w_26_6 = last_space_w_26_6;
                    } else if (pen_x > row_start_x) {
                        seg_end = seg_start;
                        seg_w   = 0;
                        seg_w_26_6 = 0;
                    }
                    break;
                }
                seg_w_26_6 = next_w_26_6;
                seg_w = next_w;
                prev_cp = cp;
                seg_end = (isize)(cur - tok->text.data);
                if (cp == ' ' || cp == '/' || cp == '-' || cp == '_') {
                    last_space_end = seg_end;
                    last_space_w = seg_w;
                    last_space_w_26_6 = seg_w_26_6;
                }
            }

            if (seg_end == seg_start) {
                if (pen_x > row_start_x) {
                    if (acb.cb_id > 0) {
                        i32 used_w = pen_x - acb.x0;
                        if (used_w > acb.max_w) acb.max_w = used_w;
                    } else if (pen_x > max_line_w) {
                        max_line_w = pen_x;
                    }
                    pen_x = row_start_x;
                    pen_y += row_h;
                    if (tok->text.data[pos] == ' ' && tok->kind != TOK_CODE) {
                        pos++;
                        char_cursor++;
                    }
                    continue;
                }
                const u8 *c2 = tok->text.data + pos;
                u32 cp = utf8_next(&c2, end);
                seg_end = (isize)(c2 - tok->text.data);
                seg_w = (cp == '\n' || cp == '\r') ? 0 : os_font_glyph(st, px, cp).advance;
            }

            Str chunk = str_slice(tok->text, seg_start, seg_end);
            CommentRun *r = crun_slice_push(a, &runs);
            r->x = pen_x;
            r->y = pen_y;
            r->w = seg_w;
            r->h = row_h;
            r->tok_idx = ti;
            r->text = chunk;
            r->kind = tok->kind;
            r->code_block_id = tok->code_block_id;
            r->code_byte_off = tok->code_byte_off + (i32)seg_start;
            if (acb.cb_id > 0) {
                r->code_line_no = acb.line_started ? 0 : acb.line_no;
                acb.line_started = 1;
            }
            r->spoiler_id = tok->spoiler_id;
            r->char_start = char_cursor;
            char_cursor += (i32)chunk.len;
            r->char_end = char_cursor;

            pen_x += seg_w;
            if (acb.cb_id > 0) {
                i32 used_w = pen_x - acb.x0;
                if (used_w > acb.max_w) acb.max_w = used_w;
            } else if (pen_x > max_line_w) {
                max_line_w = pen_x;
            }
            pos = seg_end;
            if (pos < tok->text.len) {
                pen_x = row_start_x;
                pen_y += row_h;
                if (tok->text.data[pos] == ' ' && tok->kind != TOK_CODE) {
                    pos++;
                    char_cursor++;
                }
            }
        }

        /* Inline [Embed] / [Unembed] toggle directly after embeddable external links */
        if (!is_preview && tab && tok->kind == TOK_URL && tok->url.len > 0 &&
            classify_embed_url(tok->url, 0, 0) != EMBED_NONE) {
            b32 is_emb = (app_find_embed_c(app, tab->tab_id, instance_id, (i32)ti) != 0);
            Str elbl = is_emb ? STR("[Unembed]") : STR("[Embed]");
            i32 epx = i32_max(COMMENT_MIN_FONT_PX, font_px - 1);
            i32 ew = os_text_width(OS_FONT_REGULAR, epx, elbl);
            i32 egap = i32_max(COMMENT_TAB_SPACES, font_px / COMMENT_EMBED_GAP_DIV);
            if (pen_x > 0 && pen_x + egap + ew > max_w) {
                if (pen_x > max_line_w) max_line_w = pen_x;
                pen_x = 0;
                pen_y += line_h;
                egap = 0;
            }
            CommentRun *er = crun_slice_push(a, &runs);
            er->x = pen_x + egap;
            er->y = pen_y;
            er->w = ew;
            er->h = line_h;
            er->tok_idx = ti;
            er->text = elbl;
            er->kind = TOK_URL;
            er->spoiler_id = 0;
            er->char_start = char_cursor;
            er->char_end = char_cursor;
            er->is_embed_btn = 1;
            pen_x = er->x + ew;
            if (pen_x > max_line_w) max_line_w = pen_x;
        }
    }

    if (acb.cb_id > 0) {
        close_active_code_box(a, p, &runs, &boxes, &acb, max_w, hdr_px, code_line_h,
                              char_cursor, &pen_x, &pen_y, &max_line_w);
        just_closed_box = 1;
    }

    out.runs = runs.data;
    out.run_count = runs.len;
    out.code_boxes = boxes.data;
    out.code_box_count = boxes.len;
    out.natural_w = max_line_w;
    out.total_h = just_closed_box ? pen_y : ((runs.len > 0 || p->token_count > 0) ? (pen_y + line_h) : 0);
    PROF_END();
    return out;
}

/* ---- Spoiler, Inline Reply, Expanded Media & Embed Pool State ---- */

b32 tab_is_spoiler_pinned(const BrowserTab *tab, i64 post_no, i32 spoiler_id) {
    if (!tab || spoiler_id <= 0) return 0;
    for (i32 i = 0; i < tab->spoiler_count; ++i) {
        if (tab->spoilers[i].post_no == post_no && tab->spoilers[i].spoiler_id == spoiler_id) return 1;
    }
    return 0;
}

void tab_toggle_spoiler(BrowserTab *tab, i64 post_no, i32 spoiler_id) {
    if (!tab || spoiler_id <= 0) return;
    for (i32 i = 0; i < tab->spoiler_count; ++i) {
        if (tab->spoilers[i].post_no == post_no && tab->spoilers[i].spoiler_id == spoiler_id) {
            tab->spoilers[i] = tab->spoilers[--tab->spoiler_count];
            return;
        }
    }
    if (tab->spoiler_count < MAX_PINNED_SPOILERS) {
        PinnedSpoiler ps = { post_no, spoiler_id };
        tab->spoilers[tab->spoiler_count++] = ps;
    }
}

b32 tab_is_inlined(const BrowserTab *tab, u64 parent_id, i64 target_no) {
    if (!tab || tab->inline_count <= 0) return 0;
    for (i32 i = 0; i < MAX_INLINED_REPLIES; ++i) {
        if (tab->inlines[i].used && tab->inlines[i].parent_id == parent_id &&
            tab->inlines[i].target_no == target_no) {
            return 1;
        }
    }
    return 0;
}

void tab_remove_inline_subtree(AppState *app, BrowserTab *tab, u64 child_id) {
    if (!tab) return;
    if (tab->expanded_count > 0) {
        for (i32 i = 0; i < MAX_EXPANDED_MEDIA; ++i) {
            if (tab->expanded[i].used && tab->expanded[i].instance_id == child_id) {
                if (tab->expanded[i].vp.video.id != 0) os_video_close(tab->expanded[i].vp.video);
                mem_zero(&tab->expanded[i], sizeof(tab->expanded[i]));
                if (tab->expanded_count > 0) tab->expanded_count--;
            }
        }
    }
    if (app && app->embed_count > 0) {
        for (i32 i = 0; i < MAX_EMBEDDED_LINKS; ++i) {
            if (app->embeds[i].used && app->embeds[i].tab_id == tab->tab_id &&
                app->embeds[i].instance_id == child_id) {
                app_close_embed(app, tab, &app->embeds[i]);
            }
        }
    }
    if (tab->inline_count > 0) {
        for (i32 i = 0; i < MAX_INLINED_REPLIES; ++i) {
            if (tab->inlines[i].used && tab->inlines[i].parent_id == child_id) {
                u64 sub = tab->inlines[i].child_id;
                mem_zero(&tab->inlines[i], sizeof(tab->inlines[i]));
                if (tab->inline_count > 0) tab->inline_count--;
                tab_remove_inline_subtree(app, tab, sub);
            }
        }
    }
}

void tab_toggle_inline(AppState *app, BrowserTab *tab, u64 parent_id, i64 target_no, i32 parent_depth) {
    if (!tab || target_no <= 0 || parent_depth >= COMMENT_INLINE_MAX_DEPTH) return;
    if (tab->inline_count > 0) {
        for (i32 i = 0; i < MAX_INLINED_REPLIES; ++i) {
            if (tab->inlines[i].used && tab->inlines[i].parent_id == parent_id &&
                tab->inlines[i].target_no == target_no) {
                u64 cid = tab->inlines[i].child_id;
                mem_zero(&tab->inlines[i], sizeof(tab->inlines[i]));
                if (tab->inline_count > 0) tab->inline_count--;
                tab_remove_inline_subtree(app, tab, cid);
                tab->layout_gen++;
                return;
            }
        }
    }
    for (i32 i = 0; i < MAX_INLINED_REPLIES; ++i) {
        if (!tab->inlines[i].used) {
            tab->inlines[i].used = 1;
            tab->inlines[i].parent_id = parent_id;
            tab->inlines[i].target_no = target_no;
            tab->inlines[i].child_id = ++tab->next_instance_id;
            tab->inlines[i].depth = parent_depth + 1;
            tab->inline_count++;
            tab->layout_gen++;
            return;
        }
    }
}

ExpandedMedia *tab_find_expanded(BrowserTab *tab, u64 instance_id) {
    if (!tab || tab->expanded_count <= 0) return 0;
    for (i32 i = 0; i < MAX_EXPANDED_MEDIA; ++i) {
        if (tab->expanded[i].used && tab->expanded[i].instance_id == instance_id) {
            return &tab->expanded[i];
        }
    }
    return 0;
}

void tab_collapse_instance_media(BrowserTab *tab, u64 instance_id) {
    ExpandedMedia *em = tab_find_expanded(tab, instance_id);
    if (em) {
        if (em->vp.video.id != 0) os_video_close(em->vp.video);
        mem_zero(em, sizeof(*em));
        if (tab->expanded_count > 0) tab->expanded_count--;
        tab->layout_gen++;
    }
}

void tab_expand_instance_media(AppState *app, BrowserTab *tab, u64 instance_id, const Post *p) {
    if (!tab || !p || !post_has_media(p) || tab_find_expanded(tab, instance_id)) return;
    i32 slot = -1;
    for (i32 i = 0; i < MAX_EXPANDED_MEDIA; ++i) {
        if (!tab->expanded[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0) return;
    ExpandedMedia *em = &tab->expanded[slot];
    mem_zero(em, sizeof(*em));
    em->used = 1;
    em->instance_id = instance_id;
    em->post_no = p->no;
    em->is_video = post_is_video(p);
    em->is_gif = post_is_gif(p);
    em->vp.playing = 1;
    em->vp.loop = 1;
    em->vp.muted = (app->volume <= kMuteEps);
    if (em->is_video && p->media_url.len > 0) {
        OS_VideoHandle hv = hover_media_take_video(app, p->media_hash);
        if (hv.id != 0) {
            em->vp.video = hv;
        } else {
            char url_c[EMBED_URL_CAP];
            cstr_copy(url_c, (isize)sizeof(url_c), p->media_url);
            if (app_cdn_video_blocked(app, url_c)) {
                mem_zero(em, sizeof(*em));
                return;
            }
            em->vp.video = os_video_open(url_c, app->volume, 1);
        }
    }
    tab->expanded_count++;
    tab->layout_gen++;
}
EmbeddedLink *app_find_embed(AppState *app, u64 tab_id, u64 instance_id, i32 tok_idx) {
    if (!app || app->embed_count <= 0) return 0;
    for (i32 i = 0; i < MAX_EMBEDDED_LINKS; ++i) {
        if (app->embeds[i].used && app->embeds[i].tab_id == tab_id &&
            app->embeds[i].instance_id == instance_id && app->embeds[i].tok_idx == tok_idx) return &app->embeds[i];
    }
    return 0;
}
const EmbeddedLink *app_find_embed_c(const AppState *app, u64 tab_id, u64 instance_id, i32 tok_idx) {
    return app_find_embed((AppState *)app, tab_id, instance_id, tok_idx);
}

void tab_toggle_embed(AppState *app, BrowserTab *tab, i32 tab_idx, u64 instance_id, i32 tok_idx, Str url) {
    if (!app || !tab || url.len <= 0) return;
    EmbeddedLink *existing = app_find_embed(app, tab->tab_id, instance_id, tok_idx);
    if (existing) {
        app_close_embed(app, tab, existing);
        return;
    }

    char item_id[EMBED_ITEM_ID_BUF] = {0};
    b32 is_gif = 0;
    EmbedKind kind = classify_embed_url(url, item_id, &is_gif);
    if (kind == EMBED_NONE) return;
    if (kind == EMBED_VIDEO) {
        char url_c[EMBED_URL_CAP];
        cstr_copy(url_c, (isize)sizeof(url_c), url);
        if (app_cdn_video_blocked(app, url_c)) return;
    }
    i32 slot = -1;
    for (i32 i = 0; i < MAX_EMBEDDED_LINKS; ++i) {
        if (!app->embeds[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        app_close_embed(app, tab, &app->embeds[0]);
        slot = 0;
    }
    EmbeddedLink *el = &app->embeds[slot];
    mem_zero(el, sizeof(*el));
    el->used = 1;
    app->embed_count++;
    el->tab_id = tab->tab_id;
    el->instance_id = instance_id;
    el->tok_idx = tok_idx;
    el->kind = kind;
    cstr_copy(el->url, (isize)sizeof(el->url), url);
    cstr_fmt(el->item_id, (isize)sizeof(el->item_id), "%s", item_id);
    el->media_hash = hash64_str(url);
    el->meta.media_is_gif = is_gif;
    el->vp.loop = 1;
    el->vp.muted = (app->volume <= kMuteEps);

    if (kind == EMBED_IMAGE) {
        cstr_copy(el->meta.media_url, (isize)sizeof(el->meta.media_url), url);
    } else if (kind == EMBED_VIDEO) {
        cstr_copy(el->meta.media_url, (isize)sizeof(el->meta.media_url), url);
        el->meta.media_is_video = 1;
        el->video_started = 1;
        el->vp.playing = 1;
        el->vp.video = os_video_open(el->url, app->volume, 1);
    } else if (kind == EMBED_YOUTUBE) {
        cstr_fmt(el->meta.thumb_url, (isize)sizeof(el->meta.thumb_url),
                 "https://i.ytimg.com/vi/%s/hqdefault.jpg", el->item_id);
        el->thumb_hash = hash64_str(str_from_cstr(el->meta.thumb_url));
        el->meta.media_w = EMBED_YT_DEF_W;
        el->meta.media_h = EMBED_YT_DEF_H;
        const YtMetaCacheSlot *slot_yt = chan_yt_meta_ensure(app, el->item_id);
        if (slot_yt) {
            el->meta_req_id = slot_yt->req_id;
            el->meta_state = slot_yt->state;
            cstr_copy_cstr(el->meta.title, (isize)sizeof(el->meta.title), slot_yt->title);
            cstr_copy_cstr(el->meta.author, (isize)sizeof(el->meta.author), slot_yt->author);
        }
    } else if (kind == EMBED_X) {
        char api_url[EMBED_X_API_URL_CAP];
        cstr_fmt(api_url, (isize)sizeof(api_url), "https://api.fxtwitter.com/status/%s", el->item_id);
        el->meta_state = EMBED_META_LOADING;
        el->meta_req_id = chan_http_fetch_async(CHAN_HTTP_EMBED_X, api_url, 0, "", 0, tab_idx);
    }
    if ((kind == EMBED_X || kind == EMBED_YOUTUBE) && !el->meta_req_id && el->meta_state != EMBED_META_READY) {
        el->meta_state = EMBED_META_FAILED;
        cstr_copy(el->meta_err, (isize)sizeof(el->meta_err), STR("Request queue busy"));
    }
    tab->pending_scroll_media_inst = instance_id;
    tab->pending_scroll_embed_tok = tok_idx;
    tab->layout_gen++;
}

/* ---- Inline External Embeds Rendering ---- */

static b32 draw_embed_actions(const ChanUi *ui, i32 right_x, i32 y, i32 font_px, const char *url) {
    const ThemePalette *th = ui->th;
    i32 rx = right_x;
    rx -= os_text_width(OS_FONT_REGULAR, font_px, STR("[Unembed]"));
    b32 unembed_clicked = ui_link_text(&ui->f, rx, y, font_px, STR("[Unembed]"), th->link, th->quotelink, 0, 0);
    rx -= (os_text_width(OS_FONT_REGULAR, font_px, STR("[Open]")) + ui_sc(ui->f.scale, kEmbedActionGap, EMBED_ACTION_GAP_MIN));
    if (ui_link_text(&ui->f, rx, y, font_px, STR("[Open]"), th->link, th->quotelink, 0, 0)) {
        os_open_url(url);
    }
    return unembed_clicked;
}

i32 render_or_measure_embeds(PostRenderCtx *ctx, i32 x0, i32 y0, i32 max_w, b32 draw, i32 *out_max_w) {
    if (out_max_w) *out_max_w = 0;
    if (ctx->is_preview || !ctx->tab || !ctx->app || ctx->app->embed_count <= 0) return 0;

    AppState *app = ctx->app;
    BrowserTab *tab = ctx->tab;
    SwCanvas *c = ctx->canvas;
    const OS_Input *inp = ctx->inp;
    const ThemePalette *th = app_theme(app);
    f32 z = app->zoom;

    UiStyle uist = theme_to_ui_style(th);
    ChanUi ui = {0};
    ui.app = app;
    ui.th = th;
    ui.now_sec = ctx->now_sec;
    ui.f.c = c;
    ui.f.inp = inp;
    ui.f.style = &uist;
    ui.f.scale = z;
    ui.f.allow_input = ctx->allow_input;
    ui.f.cursor = ctx->out_cursor;
    ui.f.needs_redraw = ctx->out_needs_redraw;

    f32 fs = app_font_scale(app);
    i32 f13 = ui_font_px(z * fs, app->tw.font_ui_md);
    i32 f12 = ui_font_px(z * fs, app->tw.font_ui_sm);
    i32 f11 = ui_font_px(z * fs, app->tw.font_ui_xs);
    OS_FontMetrics fm13 = os_font_metrics(OS_FONT_REGULAR, f13);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_REGULAR, f12);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    i32 pad = ui_sc(z, kEmbedPad, EMBED_PAD_MIN);
    i32 gap_v = ui_sc(z, kEmbedGapV, EMBED_GAP_V_MIN);
    i32 ctrl_h = ui_sc(z, kEmbedCtrlH, EMBED_CTRL_H_MIN);

    i32 cur_y = y0;
    i32 widest = 0;

    for (i32 ei = 0; ei < MAX_EMBEDDED_LINKS; ++ei) {
        EmbeddedLink *el = &app->embeds[ei];
        if (!el->used || el->tab_id != tab->tab_id || el->instance_id != ctx->instance_id) continue;
        i32 item_y = cur_y;

        if (el->kind == EMBED_IMAGE) {
            i32 max_mw = i32_max(EMBED_IMG_MIN_MAX_W, i32_min(max_w, ui_sc(z, kEmbedImgMaxW, EMBED_IMG_MAX_W_MIN)));
            i32 max_mh = ui_sc(z, kEmbedImgMaxH, EMBED_IMG_MAX_H_MIN);
            i32 nw = el->meta.media_w > 0 ? el->meta.media_w : ui_sc(z, kEmbedImgDefW, EMBED_IMG_DEF_W_MIN);
            i32 nh = el->meta.media_h > 0 ? el->meta.media_h : ui_sc(z, kEmbedImgDefH, EMBED_IMG_DEF_H_MIN);
            f32 sc = f32_min(1.0f, f32_min((f32)max_mw / (f32)nw, (f32)max_mh / (f32)nh));
            i32 dw = i32_max(EMBED_IMG_MIN_W, (i32)((f32)nw * sc + 0.5f));
            i32 dh = i32_max(EMBED_IMG_MIN_H, (i32)((f32)nh * sc + 0.5f));

            if (draw) {
                Rect mr = rect_make(x0, cur_y, dw, dh);
                ChanImageView iv = chan_image_request(el->media_hash, el->meta.media_url, max_mw, max_mh, 0,
                                                      ctx->now_sec, ctx->out_needs_redraw);
                b32 emb_hot = chan_media_slot_begin(c, inp, ctx->allow_input, STR("embed_img"), mr);
                if (iv.ready && iv.pixels) {
                    if (iv.w > 0 && iv.h > 0 && (el->meta.media_w != iv.w || el->meta.media_h != iv.h)) {
                        el->meta.media_w = iv.w;
                        el->meta.media_h = iv.h;
                        tab->layout_gen++;
                        if (ctx->out_needs_redraw) *ctx->out_needs_redraw = 1;
                    }
                    draw_image_scaled(c, iv.pixels, iv.w, iv.h, mr);
                } else {
                    draw_rect_fill(c, mr, th->input_bg);
                    draw_text(c, OS_FONT_REGULAR, f12, mr.x + pad, mr.y + pad,
                              iv.failed ? STR("Failed to load embedded image") : STR("Loading embedded image…"),
                              th->muted_text);
                }
                draw_rect_outline(c, mr, th->inline_border, 1);

                if (emb_hot) {
                    if (ctx->out_cursor) *ctx->out_cursor = OS_CURSOR_HAND;
                    Str eu = str_from_cstr(el->url);
                    if (chan_ctx_menu_if_rclick(app, inp, eu, eu, eu, STR_EMPTY, 1, el->meta.media_is_gif,
                                                ctx->out_opened_ctx, ctx->out_needs_redraw)) {
                    } else if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_MIDDLE]) {
                        app_close_embed(app, tab, el);
                        if (ctx->out_needs_redraw) *ctx->out_needs_redraw = 1;
                        chan_media_slot_end(c);
                        continue;
                    }
                }
                chan_media_slot_end(c);
            }
            if (dw > widest) widest = dw;
            cur_y += dh + gap_v;
        } else if (el->kind == EMBED_VIDEO) {
            i32 max_mw = i32_max(EMBED_VID_MIN_W, i32_min(max_w, ui_sc(z, kEmbedImgMaxW, EMBED_IMG_MAX_W_MIN)));
            i32 max_mh = ui_sc(z, kEmbedVidMaxH, EMBED_VID_MAX_H_MIN);
            i32 nw = el->meta.media_w > 0 ? el->meta.media_w : EMBED_VID_DEF_W;
            i32 nh = el->meta.media_h > 0 ? el->meta.media_h : EMBED_VID_DEF_H;
            f32 sc = f32_min(1.0f, f32_min((f32)max_mw / (f32)nw, (f32)max_mh / (f32)nh));
            i32 dw = i32_max(EMBED_VID_MIN_W, (i32)((f32)nw * sc + 0.5f));
            i32 dh = i32_max(EMBED_VID_MIN_H, (i32)((f32)nh * sc + 0.5f));

            if (draw) {
                i32 vw = 0;
                i32 vh = 0;
                Str eu = str_from_cstr(el->url);
                if (chan_inline_video(&ui, rect_make(x0, cur_y, dw, dh), ctrl_h, &el->vp, eu, STR_EMPTY,
                                      "Loading embedded video…", "Failed to load embedded video",
                                      ctx->out_scroll_consumed, ctx->out_opened_ctx, &vw, &vh)) {
                    app_close_embed(app, tab, el);
                    if (ctx->out_needs_redraw) *ctx->out_needs_redraw = 1;
                    continue;
                }
                if (vw > 0 && vh > 0 && (el->meta.media_w != vw || el->meta.media_h != vh)) {
                    el->meta.media_w = vw;
                    el->meta.media_h = vh;
                    tab->layout_gen++;
                    if (ctx->out_needs_redraw) *ctx->out_needs_redraw = 1;
                }
            }
            if (dw > widest) widest = dw;
            cur_y += dh + ctrl_h + gap_v;
        } else if (el->kind == EMBED_YOUTUBE) {
            i32 card_w = i32_min(max_w, ui_sc(z, kEmbedYtCardW, EMBED_YT_CARD_W_MIN));
            i32 thumb_h = (card_w * EMBED_YT_RATIO_NUM) / EMBED_YT_RATIO_DEN;
            Str ttl = el->meta.title[0] ? str_from_cstr(el->meta.title)
                    : ((el->meta_state == EMBED_META_FAILED) ? STR("YouTube Video") : STR("Loading YouTube info…"));
            WrappedTextLines tlines = wrap_plain_text_lines(&app->frame, ttl, OS_FONT_BOLD, f13, card_w - pad * 2, 2);
            i32 info_h = pad + (i32)isize_max(1, tlines.count) * (fm13.line_height + 2) + fm11.line_height + pad;
            i32 total_h = thumb_h + info_h;

            if (draw) {
                Rect cr = rect_make(x0, cur_y, card_w, total_h);
                draw_rect_fill(c, cr, th->inline_bg);

                Rect tr = rect_make(x0, cur_y, card_w, thumb_h);
                ChanImageView iv = chan_image_request(el->thumb_hash, el->meta.thumb_url, card_w, thumb_h, 0,
                                                      ctx->now_sec, ctx->out_needs_redraw);
                if (iv.ready && iv.pixels) {
                    draw_image_scaled(c, iv.pixels, iv.w, iv.h, tr);
                } else {
                    draw_rect_fill(c, tr, rgb_hex(EMBED_YT_BG_HEX));
                }

                /* Centered YouTube play badge */
                b32 th_hot = chan_media_slot_begin(c, inp, ctx->allow_input, STR("yt_thumb"), tr);
                i32 pw = ui_sc(z, kEmbedYtPw, EMBED_YT_PW_MIN);
                i32 ph = ui_sc(z, kEmbedYtPh, EMBED_YT_PH_MIN);
                Rect play_r = rect_make(tr.x + (tr.w - pw) / 2, tr.y + (tr.h - ph) / 2, pw, ph);
                draw_rect_fill(c, play_r, th_hot ? rgba(EMBED_YT_PLAY_R, EMBED_YT_PLAY_G, EMBED_YT_PLAY_B, EMBED_YT_PLAY_A_HOT)
                                                 : rgba(EMBED_YT_IDLE_RGB, EMBED_YT_IDLE_RGB, EMBED_YT_IDLE_RGB, EMBED_YT_IDLE_A));
                draw_rect_outline(c, play_r, rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, EMBED_YT_OUTLINE_A), 1);
                i32 tri_h = i32_max(EMBED_YT_TRI_MIN_H, ph / 2);
                i32 tri_w = i32_max(EMBED_YT_TRI_MIN_W, (tri_h * EMBED_YT_TRI_NUM) / EMBED_YT_TRI_DEN);
                i32 tx0 = play_r.x + (play_r.w - tri_w) / 2 + 2;
                i32 ty0 = play_r.y + (play_r.h - tri_h) / 2;
                for (i32 row = 0; row < tri_h; ++row) {
                    i32 dist = i32_abs(row - tri_h / 2);
                    i32 span = i32_max(1, tri_w - (dist * tri_w * 2) / i32_max(1, tri_h));
                    draw_rect_fill(c, rect_make(tx0, ty0 + row, span, 1), rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, RGBA_MAX));
                }

                if (th_hot) {
                    if (ctx->out_cursor) *ctx->out_cursor = OS_CURSOR_HAND;
                    if (chan_ctx_menu_if_rclick(app, inp, str_from_cstr(el->meta.thumb_url),
                                                str_from_cstr(el->url), str_from_cstr(el->meta.thumb_url),
                                                STR("youtube_thumb.jpg"), 1, 0,
                                                ctx->out_opened_ctx, ctx->out_needs_redraw)) {
                    } else if (inp->btn_pressed[OS_MBTN_LEFT] || inp->btn_pressed[OS_MBTN_MIDDLE]) {
                        os_open_url(el->url);
                    }
                }
                chan_media_slot_end(c);

                i32 iy = cur_y + thumb_h + pad;
                for (isize li = 0; li < tlines.count; ++li) {
                    draw_text(c, OS_FONT_BOLD, f13, x0 + pad, iy, tlines.lines[li], th->text);
                    iy += fm13.line_height + 2;
                }
                Str sub = el->meta.author[0] ? str_fmt(&app->frame, "YouTube - %s", el->meta.author) : STR("YouTube");
                draw_text(c, OS_FONT_REGULAR, f11, x0 + pad, iy, sub, th->muted_text);

                /* Right-aligned [Open] [Unembed] */
                b32 unembed_clicked = draw_embed_actions(&ui, x0 + card_w - pad, iy, f11, el->url);

                draw_rect_outline(c, cr, th->inline_border, 1);

                if (unembed_clicked) {
                    app_close_embed(app, tab, el);
                    if (ctx->out_needs_redraw) *ctx->out_needs_redraw = 1;
                    continue;
                }
            }
            if (card_w > widest) widest = card_w;
            cur_y += total_h + gap_v;
        } else if (el->kind == EMBED_X) {
            i32 card_w = i32_min(max_w, ui_sc(z, kEmbedXCardW, EMBED_X_CARD_W_MIN));
            i32 inner_w = i32_max(EMBED_CARD_MIN_INNER_W, card_w - pad * 2);
            i32 hdr_h = fm13.line_height + ui_sc(z, kEmbedXHdrGap, EMBED_SM_GAP_MIN);
            Str body_s = (el->meta_state == EMBED_META_READY) ? str_from_cstr(el->meta.body_text)
                       : ((el->meta_state == EMBED_META_FAILED) ? str_fmt(&app->frame, "Could not load X post (%s)", el->meta_err)
                                                                : STR("Loading X post…"));
            WrappedTextLines blines = wrap_plain_text_lines(&app->frame, body_s, OS_FONT_REGULAR, f13, inner_w, EMBED_X_MAX_LINES);
            i32 body_h = (blines.count > 0) ? ((i32)blines.count * (fm13.line_height + 2) + ui_sc(z, kEmbedXBodyGap, 2)) : 0;

            b32 has_x_media = (el->meta_state == EMBED_META_READY) && (el->meta.media_url[0] != 0);
            i32 xm_w = 0;
            i32 xm_h = 0;
            i32 xm_ctrl_h = 0;
            if (has_x_media) {
                i32 nw = el->meta.media_w > 0 ? el->meta.media_w : EMBED_X_DEF_W;
                i32 nh = el->meta.media_h > 0 ? el->meta.media_h : EMBED_X_DEF_H;
                i32 max_mh = ui_sc(z, kEmbedXMaxMh, EMBED_X_MAX_MH_MIN);
                f32 sc = f32_min(1.0f, f32_min((f32)inner_w / (f32)nw, (f32)max_mh / (f32)nh));
                xm_w = i32_max(EMBED_X_MIN_W, (i32)((f32)nw * sc + 0.5f));
                xm_h = i32_max(EMBED_X_MIN_H, (i32)((f32)nh * sc + 0.5f));
                if (el->meta.media_is_video && el->video_started) xm_ctrl_h = ctrl_h;
            }
            i32 foot_h = (el->meta_state == EMBED_META_READY) ? (fm11.line_height + ui_sc(z, kEmbedXHdrGap, EMBED_SM_GAP_MIN)) : 0;
            i32 total_h = pad + hdr_h + body_h + (has_x_media ? (xm_h + xm_ctrl_h + ui_sc(z, kEmbedXMediaGap, EMBED_XS_GAP_MIN)) : 0) + foot_h + pad;

            if (draw) {
                Rect cr = rect_make(x0, cur_y, card_w, total_h);
                draw_rect_fill(c, cr, th->inline_bg);

                i32 iy = cur_y + pad;
                i32 hx = x0 + pad;
                if ((el->meta_state == EMBED_META_READY) && el->meta.author[0]) {
                    hx += draw_text(c, OS_FONT_BOLD, f13, hx, iy, str_from_cstr(el->meta.author), th->text);
                    hx += ui_sc(z, kEmbedXHdrGap, EMBED_SM_GAP_MIN);
                }
                if ((el->meta_state == EMBED_META_READY) && el->meta.handle[0]) {
                    Str hs = str_fmt(&app->frame, "@%s", el->meta.handle);
                    draw_text(c, OS_FONT_REGULAR, f12, hx, iy + 1, hs, th->muted_text);
                } else if (el->meta_state != EMBED_META_READY) {
                    draw_text(c, OS_FONT_BOLD, f13, hx, iy, STR("X / Twitter"), th->subject);
                }

                b32 close_now = draw_embed_actions(&ui, x0 + card_w - pad, iy + 1, f11, el->url);
                iy += hdr_h;

                Color bcol = (el->meta_state == EMBED_META_FAILED) ? th->capcode : ((el->meta_state == EMBED_META_READY) ? th->text : th->muted_text);
                for (isize li = 0; li < blines.count; ++li) {
                    draw_text(c, OS_FONT_REGULAR, f13, x0 + pad, iy, blines.lines[li], bcol);
                    iy += fm13.line_height + 2;
                }
                if (blines.count > 0) iy += ui_sc(z, kEmbedXBodyGap, 2);

                if (has_x_media) {
                    Rect mr = rect_make(x0 + pad, iy, xm_w, xm_h);
                    if (el->meta.media_is_video && el->video_started) {
                        Str mu = str_from_cstr(el->meta.media_url);
                        if (chan_inline_video(&ui, mr, ctrl_h, &el->vp, mu, STR_EMPTY,
                                              "Loading X video…", "Failed to play X video",
                                              ctx->out_scroll_consumed, ctx->out_opened_ctx, 0, 0)) {
                            if (el->vp.video.id != 0) {
                                os_video_close(el->vp.video);
                                el->vp.video.id = 0;
                            }
                            el->video_started = 0;
                            tab->layout_gen++;
                            if (ctx->out_needs_redraw) *ctx->out_needs_redraw = 1;
                        }
                    } else {
                        const char *img_u = (el->meta.media_is_video && el->meta.thumb_url[0])
                                                ? el->meta.thumb_url : el->meta.media_url;
                        u64 img_h = (el->meta.media_is_video && el->meta.thumb_url[0])
                                        ? el->thumb_hash : el->media_hash;
                        ChanImageView iv = chan_image_request(img_h, img_u, xm_w, xm_h, 0,
                                                              ctx->now_sec, ctx->out_needs_redraw);
                        if (iv.ready && iv.pixels) {
                            draw_image_scaled(c, iv.pixels, iv.w, iv.h, mr);
                        } else {
                            draw_rect_fill(c, mr, th->input_bg);
                            Str ph = iv.failed ? STR("Image unavailable") : STR("Loading\xe2\x80\xa6");
                            canvas_push_clip(c, mr);
                            draw_text(c, OS_FONT_REGULAR, f12, mr.x + (mr.w - os_text_width(OS_FONT_REGULAR, f12, ph)) / 2, mr.y + (mr.h - fm12.line_height) / 2, ph, th->muted_text);
                            canvas_pop_clip(c);
                        }
                        draw_rect_outline(c, mr, th->bar_border, 1);

                        if (el->meta.media_is_video) {
                            i32 pw = ui_sc(z, kEmbedXPw, EMBED_X_PW_MIN);
                            i32 ph = ui_sc(z, kEmbedXPh, EMBED_X_PH_MIN);
                            Rect pr = rect_make(mr.x + (mr.w - pw) / 2, mr.y + (mr.h - ph) / 2, pw, ph);
                            draw_rect_fill(c, pr, rgba(0, 0, 0, EMBED_X_PLAY_BG_A));
                            draw_rect_outline(c, pr, rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, EMBED_X_PLAY_OUTLINE_A), 1);
                            draw_text(c, OS_FONT_BOLD, f12,
                                      pr.x + (pr.w - os_text_width(OS_FONT_BOLD, f12, STR("PLAY"))) / 2,
                                      pr.y + (pr.h - fm12.line_height) / 2,
                                      STR("PLAY"), rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, RGBA_MAX));
                        }

                        if (chan_media_slot_begin(c, inp, ctx->allow_input, STR("x_media"), mr)) {
                            if (ctx->out_cursor) *ctx->out_cursor = OS_CURSOR_HAND;
                            Str mu = str_from_cstr(el->meta.media_url);
                            if (chan_ctx_menu_if_rclick(app, inp, el->meta.media_is_video ? STR_EMPTY : mu,
                                                        mu, mu, STR_EMPTY, !el->meta.media_is_video, 0,
                                                        ctx->out_opened_ctx, ctx->out_needs_redraw)) {
                            } else if (inp->btn_pressed[OS_MBTN_LEFT]) {
                                if (el->meta.media_is_video) {
                                    el->video_started = 1;
                                    el->vp.playing = 1;
                                    el->vp.loop = 1;
                                    el->vp.muted = (app->volume <= kMuteEps);
                                    el->vp.video = os_video_open(el->meta.media_url, app->volume, 1);
                                    tab->layout_gen++;
                                    if (ctx->out_needs_redraw) *ctx->out_needs_redraw = 1;
                                } else {
                                    os_open_url(el->meta.media_url);
                                }
                            }
                        }
                        chan_media_slot_end(c);
                    }
                    iy += xm_h + xm_ctrl_h + ui_sc(z, kEmbedXMediaGap, EMBED_XS_GAP_MIN);
                }

                if (el->meta_state == EMBED_META_READY) {
                    Str stats = str_fmt(&app->frame, "Replies: %lld  |  Reposts: %lld  |  Likes: %lld",
                                        el->meta.replies, el->meta.retweets, el->meta.likes);
                    draw_text(c, OS_FONT_REGULAR, f11, x0 + pad, iy, stats, th->muted_text);
                }

                draw_rect_outline(c, cr, th->inline_border, 1);
                if (close_now) {
                    app_close_embed(app, tab, el);
                    if (ctx->out_needs_redraw) *ctx->out_needs_redraw = 1;
                    continue;
                }
            }
            if (card_w > widest) widest = card_w;
            cur_y += total_h + gap_v;
        }
        if (!draw && ctx->out_media_found && ctx->find_media_inst != 0 &&
            ctx->find_media_inst == ctx->instance_id && ctx->find_embed_tok == el->tok_idx) {
            *ctx->out_media_found = 1;
            *ctx->out_media_rel_y = item_y;
            *ctx->out_media_h = i32_max(1, cur_y - item_y - gap_v);
        }
    }

    if (out_max_w) *out_max_w = widest;
    return cur_y - y0;
}

Str extract_selected_comment_text(Arena *a, const Post *p, i32 s0, i32 s1) {
    if (!p || s0 == s1) return STR_EMPTY;
    if (s0 > s1) {
        i32 t = s0;
        s0 = s1;
        s1 = t;
    }
    u8 *buf = arena_push_raw(a, u8, (isize)(s1 - s0) + SEL_EXTRACT_PAD_BYTES);
    isize out = 0;
    i32 cur = 0;
    for (isize i = 0; i < p->token_count; ++i) {
        Str t = p->tokens[i].text;
        i32 next = cur + (i32)t.len;
        if (next > s0 && cur < s1) {
            i32 o0 = i32_max(s0, cur) - cur;
            i32 o1 = i32_min(s1, next) - cur;
            mem_copy(buf + out, t.data + o0, (usize)(o1 - o0));
            out += (o1 - o0);
        }
        cur = next;
    }
    buf[out] = 0;
    return str_make(buf, out);
}
