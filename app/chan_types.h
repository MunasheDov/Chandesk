#pragma once

/*
 * ChanDesk Flat POD Domain Element Types & Classic 4chan Theme Palettes (Pure C11).
 * Container structs (BoardSlice, PostSlice, PostIdxMap, etc.) are generated in gen/containers.h.
 */

#include "base/base_draw.h"
#include "base/base_ui.h"
#include "app/chan_syntax.h"

/* ---- Themes ---- */

typedef i32 ThemeId;
enum {
    THEME_TOMORROW  = 0,
    THEME_YOTSUBA_B = 1,
    THEME_YOTSUBA   = 2,
    THEME_COUNT     = 3,
};

typedef struct {
    ThemeId     id;
    const char *key;
    const char *label;
    Color page_bg;
    Color bar_bg;
    Color bar_border;
    Color reply_bg;
    Color reply_border;
    Color reply_hl_bg;
    Color reply_hl_border;
    Color inline_bg;
    Color inline_border;
    Color preview_border;
    Color text;
    Color muted_text;
    Color subject;
    Color name;
    Color trip;
    Color capcode;
    Color greentext;
    Color link;
    Color quotelink;
    Color deadlink;
    Color spoiler_bg;
    Color spoiler_fg;
    Color code_bg;
    Color code_fg;
    Color accent_bg;
    Color accent_fg;
    Color input_bg;
    Color input_border;
    Color tab_bg;
    Color tab_active_bg;
    Color card_hover_bg;
    Color scroll_track;
    Color scroll_thumb;
    Color scroll_thumb_hot;
    Color selection_bg;
    Color find_hl_bg;
    Color find_hl_fg;
    Color find_cur_bg;
    Color find_cur_fg;
    Color code_hdr_bg;
    Color code_border;
    Color code_gutter;
    Color syn_keyword;
    Color syn_type;
    Color syn_string;
    Color syn_number;
    Color syn_comment;
    Color syn_preproc;
    Color syn_func;
} ThemePalette;

#define HEX_C(h)  { (u8)(((h) >> 16) & 0xFFu), (u8)(((h) >> 8) & 0xFFu), (u8)((h) & 0xFFu), 255 }
#define RGBA_C(r, g, b, a) { (r), (g), (b), (a) }

static const ThemePalette kThemes[THEME_COUNT] = {
    {
        THEME_TOMORROW, "tomorrow", "Tomorrow",
        HEX_C(0x1D1F21), HEX_C(0x282A2E), HEX_C(0x373B41), HEX_C(0x282A2E),
        HEX_C(0x282A2E), HEX_C(0x2F3339), HEX_C(0x5F89AC), HEX_C(0x232529),
        HEX_C(0x3E434B), HEX_C(0x111111), HEX_C(0xC5C8C6), HEX_C(0xC5C8C6),
        HEX_C(0xB294BB), HEX_C(0xC5C8C6), HEX_C(0x8ABEB7), HEX_C(0xCC6666),
        HEX_C(0xB5BD68), HEX_C(0x81A2BE), HEX_C(0x6F9EC4), HEX_C(0x707880),
        HEX_C(0x000000), HEX_C(0xC5C8C6), HEX_C(0x202225), HEX_C(0xC5C8C6),
        HEX_C(0x373B41), HEX_C(0xC5C8C6), HEX_C(0x181A1C), HEX_C(0x4A4F57),
        HEX_C(0x222428), HEX_C(0x1D1F21), RGBA_C(255, 255, 255, 12),
        HEX_C(0x181A1C), HEX_C(0x444952), HEX_C(0x6F9EC4), RGBA_C(95, 137, 172, 110),
        HEX_C(0xD4B43C), HEX_C(0x111111), HEX_C(0xFF9632), HEX_C(0x111111),
        HEX_C(0x23262B), HEX_C(0x373B41), HEX_C(0x6C737A),
        HEX_C(0xB294BB), HEX_C(0xF0C674), HEX_C(0xB5BD68), HEX_C(0xDE935F),
        HEX_C(0x969896), HEX_C(0x8ABEB7), HEX_C(0x81A2BE),
    },
    {
        THEME_YOTSUBA_B, "yotsuba_b", "Yotsuba B",
        HEX_C(0xEEF2FF), HEX_C(0xD6DAF0), HEX_C(0xB7C5D9), HEX_C(0xD6DAF0),
        HEX_C(0xB7C5D9), HEX_C(0xD6BAD0), HEX_C(0xBA9DBF), HEX_C(0xE3E7F7),
        HEX_C(0xB7C5D9), HEX_C(0xB7C5D9), HEX_C(0x000000), HEX_C(0x4A5268),
        HEX_C(0x0F0C5D), HEX_C(0x117743), HEX_C(0x228854), HEX_C(0xFF0000),
        HEX_C(0x789922), HEX_C(0x34345C), HEX_C(0xDD0000), HEX_C(0x555555),
        HEX_C(0x000000), HEX_C(0xFFFFFF), HEX_C(0xF2F4FC), HEX_C(0x1C2029),
        HEX_C(0x9988EE), HEX_C(0x000000), HEX_C(0xFFFFFF), HEX_C(0x98A6C0),
        HEX_C(0xC8CEE8), HEX_C(0xEEF2FF), RGBA_C(15, 12, 93, 14),
        HEX_C(0xDCE0F2), HEX_C(0x9AA5C2), HEX_C(0x6C7AA0), RGBA_C(52, 52, 92, 65),
        HEX_C(0xFFF066), HEX_C(0x000000), HEX_C(0xFF9632), HEX_C(0x000000),
        HEX_C(0xE2E6F6), HEX_C(0xB7C5D9), HEX_C(0x6E7894),
        HEX_C(0x7B2CBF), HEX_C(0x9A5B00), HEX_C(0x2E7D32), HEX_C(0xC44B00),
        HEX_C(0x6E7781), HEX_C(0x006E7F), HEX_C(0x1A5296),
    },
    {
        THEME_YOTSUBA, "yotsuba", "Yotsuba",
        HEX_C(0xFFFFEE), HEX_C(0xF0E0D6), HEX_C(0xD9BFB7), HEX_C(0xF0E0D6),
        HEX_C(0xD9BFB7), HEX_C(0xF0C0B0), HEX_C(0xD99F91), HEX_C(0xF8ECE2),
        HEX_C(0xD9BFB7), HEX_C(0xD9BFB7), HEX_C(0x800000), HEX_C(0x704040),
        HEX_C(0xCC1105), HEX_C(0x117743), HEX_C(0x117743), HEX_C(0xFF0000),
        HEX_C(0x789922), HEX_C(0x0000EE), HEX_C(0xDD0000), HEX_C(0x800000),
        HEX_C(0x000000), HEX_C(0xFFFFFF), HEX_C(0xFFFBF0), HEX_C(0x3A1A14),
        HEX_C(0xEEAA88), HEX_C(0x800000), HEX_C(0xFFFFFF), HEX_C(0xAAA098),
        HEX_C(0xE8D4C8), HEX_C(0xFFFFEE), RGBA_C(128, 0, 0, 14),
        HEX_C(0xF4E6DC), HEX_C(0xC8A89E), HEX_C(0xA4786A), RGBA_C(204, 17, 5, 55),
        HEX_C(0xFFEE58), HEX_C(0x000000), HEX_C(0xFF8C24), HEX_C(0x000000),
        HEX_C(0xF5E7DC), HEX_C(0xD9BFB7), HEX_C(0x8A6A60),
        HEX_C(0x8A1C7C), HEX_C(0x945200), HEX_C(0x3B7A22), HEX_C(0xB83B00),
        HEX_C(0x84706A), HEX_C(0x1B6B6B), HEX_C(0x1E4E8C),
    },
};

#undef HEX_C
#undef RGBA_C

static inline UiStyle theme_to_ui_style(const ThemePalette *th) {
    UiStyle s = {
        .text = th->text,
        .muted = th->muted_text,
        .panel_bg = th->reply_bg,
        .panel_border = th->bar_border,
        .hover_bg = th->card_hover_bg,
        .active_bg = th->reply_hl_bg,
        .active_border = th->reply_hl_border,
        .accent_bg = th->accent_bg,
        .accent_fg = th->accent_fg,
        .highlight = th->quotelink,
        .input_bg = th->input_bg,
        .input_border = th->input_border,
        .scroll_track = th->scroll_track,
        .scroll_thumb = th->scroll_thumb,
        .scroll_thumb_hot = th->scroll_thumb_hot,
    };
    return s;
}

static inline void poster_id_colors(Str poster_id, Color *out_bg, Color *out_fg) {
    static const f32 kLumR = 0.299f;
    static const f32 kLumG = 0.587f;
    static const f32 kLumB = 0.114f;
    static const f32 kLumThreshold = 135.0f;
    u64 h = hash64_str(poster_id);
    u8 r = (u8)(h & BYTE_MASK);
    u8 g = (u8)((h >> 8) & BYTE_MASK);
    u8 b = (u8)((h >> 16) & BYTE_MASK);
    f32 lum = kLumR * (f32)r + kLumG * (f32)g + kLumB * (f32)b;
    *out_bg = rgba(r, g, b, RGBA_MAX);
    *out_fg = (lum > kLumThreshold) ? rgba(0, 0, 0, RGBA_MAX) : rgba(RGBA_MAX, RGBA_MAX, RGBA_MAX, RGBA_MAX);
}

/* ---- Domain Models ---- */

typedef struct {
    Str code;
    Str title;
    b32 ws_board;
} Board;

typedef u8 TokenKind;
enum {
    TOK_TEXT = 0,
    TOK_NEWLINE,
    TOK_QUOTE,
    TOK_QUOTELINK,
    TOK_CROSSLINK,
    TOK_DEADLINK,
    TOK_SPOILER,
    TOK_CODE,
    TOK_URL,
    TOK_BOLD,
};

enum {
    CHAN_BOARD_CAP        = 16,
    CHAN_TITLE_CAP        = 96,
    CHAN_POST_TOK_PAD     = 3,
    CHAN_EMBED_TITLE_CAP  = 256,
    CHAN_EMBED_AUTHOR_CAP = 128,
    CHAN_EMBED_HANDLE_CAP = 64,
    CHAN_EMBED_BODY_CAP   = 1024,
    CHAN_EMBED_DATE_CAP   = 64,
};

typedef struct {
    Str      text;
    SynSpan *spans;
    i32      span_count;
    SynLang  lang;
    u8       is_inline;
    u8       _pad[2];
    i32      line_count;
} CodeBlock;

typedef struct {
    i32 x, y, w, h;
    i32 hdr_h;
    i32 gutter_w;
    i32 pad_x;
    i32 code_block_id;
    i32 spoiler_id;
    i32 line_count;
} CodeBlockBox;

typedef struct {
    TokenKind kind;
    u8        _pad;
    i16       code_block_id;
    i32       code_byte_off;
    i32       spoiler_id;
    Str       text;
    i64       target_no;
    i64       target_thread;
    Str       target_board;
    Str       url;
} CommentToken;

typedef struct {
    i32       x, y, w, h;
    isize     tok_idx;
    Str       text;
    TokenKind kind;
    u8        _pad;
    i16       code_block_id;
    i32       code_byte_off;
    i32       code_line_no;
    i32       spoiler_id;
    i32       char_start;
    i32       char_end;
    b32       is_embed_btn;
} CommentRun;

typedef struct Post {
    Str board;
    i64 no;
    i64 resto;
    i64 time;
    Str now;
    Str name;
    Str trip;
    Str poster_id;
    Str capcode;
    Str country;
    Str country_name;
    Str sub;
    Str com_raw;
    Str com_plain;
    Str teaser;
    Str search_blob;

    b32 has_tim;
    i64 tim;
    Str filename;
    Str ext;
    i64 fsize;
    i32 w, h;
    i32 tn_w, tn_h;
    b32 spoiler;
    b32 filedeleted;
    b32 sticky;
    b32 closed;
    b32 archived;

    i32 replies;
    i32 images;
    i32 unique_ips;
    i32 bump_index;
    i32 page_no;
    i64 last_modified;
    i32 omitted_posts;
    i32 omitted_images;
    struct Post *last_replies;
    i32 last_reply_count;

    CommentToken *tokens;
    isize         token_count;
    CodeBlock    *code_blocks;
    isize         code_block_count;
    i64          *backlinks;
    isize         backlink_count;

    Str thumb_url;
    Str media_url;
    u64 thumb_hash;
    u64 media_hash;
    Str file_meta_str;
    Str display_fname;
} Post;

static inline b32 post_is_op(const Post *p) { return p->resto == 0; }
static inline b32 post_has_media(const Post *p) { return p->has_tim && p->ext.len > 0 && !p->filedeleted; }
static inline b32 post_is_video(const Post *p) {
    return str_eq_nocase(p->ext, STR(".webm")) || str_eq_nocase(p->ext, STR(".mp4"));
}
static inline b32 post_is_gif(const Post *p) {
    return str_eq_nocase(p->ext, STR(".gif"));
}

/* ---- Sort & Navigation ---- */

typedef i32 CatalogSort;
enum {
    SORT_BUMP = 0,
    SORT_LAST_REPLY,
    SORT_REPLIES,
    SORT_IMAGES,
    SORT_CREATION,
    SORT_PPM,
    SORT_COUNT,
};

static const char *const kSortLabels[SORT_COUNT] = {
    "Bump order",
    "Last reply",
    "Reply count",
    "Image count",
    "Creation date",
    "Posts per minute",
};

typedef i32 BoardDisplayMode;
enum {
    BOARD_DISP_CATALOG = 0,
    BOARD_DISP_CLASSIC = 1,
    BOARD_DISP_COUNT   = 2,
};

static const char *const kBoardDisplayKeys[BOARD_DISP_COUNT] = {
    "catalog",
    "classic",
};

static const char *const kBoardDisplayLabels[BOARD_DISP_COUNT] = {
    "Catalog",
    "Classic",
};

static const char *const kFontRenderKeys[OS_FONT_RENDER_COUNT] = {
    "auto",
    "rgb",
    "bgr",
    "grayscale",
};

static const char *const kFontRenderLabels[OS_FONT_RENDER_COUNT] = {
    "Auto",
    "Subpixel RGB",
    "Subpixel BGR",
    "Grayscale",
};

typedef i32 ViewKind;
enum {
    VIEW_CATALOG = 0,
    VIEW_THREAD  = 1,
};

typedef struct {
    ViewKind kind;
    char     board[CHAN_BOARD_CAP];
    i64      thread_no;
    char     title[CHAN_TITLE_CAP];
    f32      scroll_y;
    i64      scroll_to_post;
} HistoryEntry;

/* ---- External Link Embedding Kinds & Metadata ---- */

typedef u8 EmbedKind;
enum {
    EMBED_NONE    = 0,
    EMBED_IMAGE   = 1,
    EMBED_VIDEO   = 2,
    EMBED_YOUTUBE = 3,
    EMBED_X       = 4,
};

typedef struct {
    char title[CHAN_EMBED_TITLE_CAP];
    char author[CHAN_EMBED_AUTHOR_CAP];
    char handle[CHAN_EMBED_HANDLE_CAP];
    char body_text[CHAN_EMBED_BODY_CAP];
    char created_at[CHAN_EMBED_DATE_CAP];
    i64  replies;
    i64  retweets;
    i64  likes;
    char thumb_url[URL_CAP];
    char media_url[URL_CAP];
    b32  media_is_video;
    b32  media_is_gif;
    i32  media_w;
    i32  media_h;
} EmbedMeta;
