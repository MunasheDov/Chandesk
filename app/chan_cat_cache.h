/*
 * Direct-mapped 64-entry cache for wrapped catalog card text & stats (Pure C11).
 * Zero OS headers, zero JSON, zero libc.
 */

#ifndef CHAN_CAT_CACHE_H
#define CHAN_CAT_CACHE_H

enum {
    CAT_CACHE_CAP       = 64,
    CAT_CACHE_MASK      = CAT_CACHE_CAP - 1,
    CAT_CACHE_MAX_LINES = 8,
    CAT_CACHE_TEXT_CAP  = 256,
    CAT_CACHE_STATS_CAP = 32,
    CAT_CACHE_WRAP_PAD  = 6,
    CAT_CACHE_HASH_MIX  = 11400714819323198485ULL,
    CAT_CACHE_HASH_SHIFT = 32
};

typedef struct CatCardLine {
    i16 off;
    i16 len;
    i16 bold_split;
    i16 exact_w;
} CatCardLine;

typedef struct CatCardLayout {
    i64 post_no;
    i32 card_w;
    i32 teaser_px;
    i32 stats_px;
    i32 replies;
    i32 images;
    i32 max_lines;
    u32 font_sig;

    char stats_buf[CAT_CACHE_STATS_CAP];
    i32  stats_len;
    i32  stats_w;

    char text_buf[CAT_CACHE_TEXT_CAP];
    i32  text_len;

    i32         line_count;
    CatCardLine lines[CAT_CACHE_MAX_LINES];
    b32         valid;
} CatCardLayout;

static CatCardLayout g_cat_card_cache[CAT_CACHE_CAP];

static inline u32 cat_cache_font_sig(const AppState *app) {
    return (u32)hash64_str(str_from_cstr(app->font_family));
}

static inline usize cat_cache_slot(u64 post_no) {
    u64 h = post_no * CAT_CACHE_HASH_MIX;
    h ^= (h >> CAT_CACHE_HASH_SHIFT);
    return (usize)(h & (u64)CAT_CACHE_MASK);
}

static inline i32 cat_cache_copy_bytes(char *dst, i32 dst_cap, i32 pos, Str src) {
    i32 avail = dst_cap - 1 - pos;
    if (avail <= 0 || src.len <= 0) return pos;
    i32 n = (src.len < (isize)avail) ? (i32)src.len : avail;
    mem_copy(dst + pos, src.data, (usize)n);
    return pos + n;
}

static const CatCardLayout *cat_card_layout_get(const AppState *app, const Post *p,
                                                i32 card_w, i32 stats_px, i32 teaser_px,
                                                i32 max_lines) {
    u32 font_sig = cat_cache_font_sig(app);
    i32 lim_lines = i32_clamp(1, max_lines, CAT_CACHE_MAX_LINES);
    CatCardLayout *e = &g_cat_card_cache[cat_cache_slot((u64)p->no)];

    if (e->valid &&
        e->post_no == p->no &&
        e->card_w == card_w &&
        e->teaser_px == teaser_px &&
        e->stats_px == stats_px &&
        e->replies == p->replies &&
        e->images == p->images &&
        e->max_lines == lim_lines &&
        e->font_sig == font_sig) {
        return e;
    }

    e->post_no   = p->no;
    e->card_w    = card_w;
    e->teaser_px = teaser_px;
    e->stats_px  = stats_px;
    e->replies   = p->replies;
    e->images    = p->images;
    e->max_lines = lim_lines;
    e->font_sig  = font_sig;

    Str st_s = str_fmt((Arena *)&app->frame, "R: %d / I: %d", p->replies, p->images);
    e->stats_len = cat_cache_copy_bytes(e->stats_buf, CAT_CACHE_STATS_CAP, 0, st_s);
    e->stats_buf[e->stats_len] = '\0';
    e->stats_w = os_text_width(OS_FONT_BOLD, stats_px,
                               str_make(e->stats_buf, (isize)e->stats_len));

    i32 tpos_dst = 0;
    isize sub_bold_end = 0;
    if (p->sub.len > 0) {
        tpos_dst = cat_cache_copy_bytes(e->text_buf, CAT_CACHE_TEXT_CAP, tpos_dst, p->sub);
        if (p->teaser.len > 0) {
            Str sep = STR(": ");
            tpos_dst = cat_cache_copy_bytes(e->text_buf, CAT_CACHE_TEXT_CAP, tpos_dst, sep);
            sub_bold_end = (isize)p->sub.len + 1;
            if (sub_bold_end > (isize)tpos_dst) sub_bold_end = (isize)tpos_dst;
            tpos_dst = cat_cache_copy_bytes(e->text_buf, CAT_CACHE_TEXT_CAP, tpos_dst, p->teaser);
        } else {
            sub_bold_end = (isize)tpos_dst;
        }
    } else if (p->teaser.len > 0) {
        tpos_dst = cat_cache_copy_bytes(e->text_buf, CAT_CACHE_TEXT_CAP, tpos_dst, p->teaser);
    }
    e->text_len = tpos_dst;
    e->text_buf[e->text_len] = '\0';

    Str full_t = str_make(e->text_buf, (isize)e->text_len);
    i32 wrap_w = card_w - CAT_CACHE_WRAP_PAD;
    i32 lc = 0;
    isize tpos = 0;
    while (lc < lim_lines && tpos < full_t.len) {
        i32 line_w = 0;
        isize lend = wrap_next_line(full_t, tpos, OS_FONT_REGULAR, teaser_px,
                                    wrap_w, sub_bold_end, &line_w);
        if (lend <= tpos) break;

        isize raw_start = tpos;
        isize raw_end = lend;
        isize trim_start = raw_start;
        isize trim_end = raw_end;
        while (trim_start < trim_end && full_t.data[trim_start] == ' ') trim_start++;
        while (trim_end > trim_start && full_t.data[trim_end - 1] == ' ') trim_end--;

        isize trim_len = trim_end - trim_start;
        isize b_split = isize_clamp(0, sub_bold_end - trim_start, trim_len);
        i32 exact_w = line_w;
        if (trim_start != raw_start) {
            Str line_s = str_slice(full_t, trim_start, trim_end);
            exact_w = 0;
            if (b_split > 0) {
                exact_w += os_text_width(OS_FONT_BOLD, teaser_px, str_slice(line_s, 0, b_split));
            }
            if (b_split < line_s.len) {
                exact_w += os_text_width(OS_FONT_REGULAR, teaser_px,
                                         str_slice(line_s, b_split, line_s.len));
            }
        }

        e->lines[lc].off        = (i16)trim_start;
        e->lines[lc].len        = (i16)trim_len;
        e->lines[lc].bold_split = (i16)b_split;
        e->lines[lc].exact_w    = (i16)exact_w;
        lc++;

        tpos = lend;
        while (tpos < full_t.len && full_t.data[tpos] == ' ') tpos++;
    }
    e->line_count = lc;
    e->valid = 1;
    return e;
}

#endif /* CHAN_CAT_CACHE_H */
