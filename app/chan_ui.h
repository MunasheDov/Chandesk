#pragma once

/*
 * ChanDesk Application State & Public Core API (Pure C11, Zero OS Headers, Zero JSON).
 * Built on reusable base/base_ui.h primitives.
 */

#include "base/base_ui.h"
#include "app/chan_widget_reg.h"
#include "base/base_updater.h"
#include "app/chan_parse.h"
#include "app/chan_version.h"
#include "gen/tweaks.h"
#define CHAN_SCROLL_BLIT_TYPES_ONLY
#include "app/chan_scroll_blit.h"
#undef CHAN_SCROLL_BLIT_TYPES_ONLY

/* ---- Constants ---- */

#define CHAN_DEFAULT_QUICK_BOARDS "g v vg a tv mu lit sci his fit diy ck p o wg k pol b r9k"
#define CHAN_DEFAULT_FONT_FAMILY  "Arimo"

enum {
    CHAN_DEFAULT_FONT_SIZE = 13,
    CHAN_FONT_SIZE_MIN     = 9,
    CHAN_FONT_SIZE_MAX     = 24,
    MAX_FONT_FAMILIES      = 512,
};

static const char *const kQuickBoardsNSFW[] = {
    "pol", "b", "r9k", "gif", "h", "s", "hc", "hm", "e", "u", "d", "y", "t", "hr", "aco", "r", "s4s", "bant", "soc"
};

enum {
    MAX_TABS            = 16,
    MAX_CLOSED_TABS     = 16,
    MAX_HIDDEN_THREADS  = 128,
    MAX_READ_THREADS    = 256,
    MAX_HISTORY         = 64,
    MAX_CATALOG_CACHE   = 6,
    MAX_EXPANDED_MEDIA  = 32,
    MAX_EMBEDDED_LINKS  = 32,
    MAX_YT_META_CACHE   = 32,
    MAX_INLINED_REPLIES = 128,
    MAX_PINNED_SPOILERS = 128,
    MAX_INLINE_ANCESTORS = 8,
    BOARD_CODE_CAP      = 16,
    QUICK_BOARDS_CAP    = 256,
    EMBED_ITEM_ID_CAP   = 64,
    EMBED_ERR_CAP       = 96,
    TAB_ERR_CAP         = 128,
    CTX_FILENAME_CAP    = 160,
    STATUS_MSG_CAP      = 192,
    TOOLTIP_TEXT_CAP    = 64,
    EMBED_URL_CAP       = 512,
};

typedef i32 ActivePopover;
enum {
    POP_NONE = 0,
    POP_BOARDS,
    POP_SETTINGS,
    POP_THEME,
    POP_SORT,
    POP_CONTEXT,
    POP_UPDATER,
};

typedef i32 FocusedInput;
enum {
    FOCUS_NONE = 0,
    FOCUS_JUMP,
    FOCUS_FILTER,
    FOCUS_BOARD_SEARCH,
    FOCUS_UPDATER_URL,
    FOCUS_QUICK_BOARDS,
    FOCUS_FONT_SEARCH,
    FOCUS_QR_NAME,
    FOCUS_QR_OPTIONS,
    FOCUS_QR_SUBJECT,
    FOCUS_QR_COMMENT,
    FOCUS_QR_FILENAME,
    FOCUS_QR_CAPTCHA,
};

static inline b32 focus_is_qr(FocusedInput f) {
    return f >= FOCUS_QR_NAME && f <= FOCUS_QR_CAPTCHA;
}

typedef u8 SettingsSubMenu;
enum {
    SETTINGS_SUB_NONE        = 0,
    SETTINGS_SUB_THEME       = 1,
    SETTINGS_SUB_SORT        = 2,
    SETTINGS_SUB_FONT        = 3,
    SETTINGS_SUB_FONT_RENDER = 4,
};

/* ---- Unified Video Playback & Interactive Thread State ---- */

typedef u8 VideoScrubState;
enum {
    VSCRUB_IDLE     = 0,
    VSCRUB_DRAGGING = 1,
    VSCRUB_GRACE    = 2,
};

typedef u8 EmbedMetaState;
enum {
    EMBED_META_IDLE    = 0,
    EMBED_META_LOADING = 1,
    EMBED_META_READY   = 2,
    EMBED_META_FAILED  = 3,
};

typedef u8 TabFetchState;
enum {
    TAB_FETCH_IDLE     = 0,
    TAB_FETCH_DEFERRED = 1,
    TAB_FETCH_LOADING  = 2,
};

typedef u8 TextSelState;
enum {
    SEL_IDLE     = 0,
    SEL_DRAGGING = 1,
    SEL_ACTIVE   = 2,
};

typedef u8 TextSelGran;
enum {
    SEL_GRAN_CHAR = 0,
    SEL_GRAN_WORD = 1,
    SEL_GRAN_LINE = 2,
};

typedef u8 TabDragState;
enum {
    TAB_DRAG_IDLE    = 0,
    TAB_DRAG_PRESSED = 1,
    TAB_DRAG_ACTIVE  = 2,
};

typedef u8 PreviewKind;
enum {
    PREVIEW_NONE        = 0,
    PREVIEW_THEME       = 1,
    PREVIEW_SORT        = 2,
    PREVIEW_FONT        = 3,
    PREVIEW_FONT_RENDER = 4,
};

typedef u8 ConfigSaveState;
enum {
    CFG_SAVE_CLEAN     = 0,
    CFG_SAVE_DEBOUNCED = 1,
    CFG_SAVE_IMMEDIATE = 2,
};

typedef u8 HoverPrefetchState;
enum {
    HOVER_PREF_IDLE  = 0,
    HOVER_PREF_ARMED = 1,
    HOVER_PREF_FIRED = 2,
};

typedef u8 FindAction;
enum {
    FIND_ACT_NONE   = 0,
    FIND_ACT_QUERY  = 1,
    FIND_ACT_NEXT   = 2,
    FIND_ACT_PREV   = 3,
    FIND_ACT_REVEAL = 4,
};

typedef u8 AutoScrollMode;
enum {
    AUTOSCROLL_IDLE    = 0,
    AUTOSCROLL_PRESSED = 1,
    AUTOSCROLL_LOCKED  = 2,
};

typedef struct {
    AutoScrollMode mode;
    i32            anchor_x;
    i32            anchor_y;
    b32            dragged;
    u64            tab_id;
    i32            history_idx;
} AutoScrollState;

typedef struct {
    OS_VideoHandle  video;
    b32             playing;
    b32             loop;
    b32             muted;
    b32             gallery_mode;
    b32             gallery_eos;
    VideoScrubState scrub_state;
    f64             scrub_val_sec;
    f64             seek_grace_until;
    f64             last_seek_t;
} VideoPlayerState;

typedef u8 GalleryFitMode;
enum {
    GAL_FIT_BOTH     = 0,
    GAL_FIT_WIDTH    = 1,
    GAL_FIT_ORIGINAL = 2,
    GAL_FIT_COUNT    = 3,
};

static const char *const kGalleryFitKeys[GAL_FIT_COUNT] = {
    "fit",
    "width",
    "original",
};

static const char *const kGalleryFitLabels[GAL_FIT_COUNT] = {
    "Fit",
    "Fit W",
    "1:1",
};

typedef struct {
    b32              open;
    u64              owner_tab_id;
    i64              cur_post_no;
    i32              last_dir;
    b32              slideshow;
    f64              slide_started_t;
    b32              vid_opened;
    b32              vid_blocked_429;
    i64              vid_post_no;
    VideoPlayerState vp;
    ScrollState      thumb_scroll;
    b32              need_center_thumb;
    f32              pan_x;
    f32              pan_y;
    b32              panning;
    b32              pan_dragged;
    i32              pan_start_x;
    i32              pan_start_y;
    f32              pan_origin_x;
    f32              pan_origin_y;
    f64              vol_hud_until;
    u64              preloaded_hash;
} GalleryState;

typedef struct {
    b32              used;
    u64              instance_id;
    i64              post_no;
    b32              is_video;
    b32              is_gif;
    VideoPlayerState vp;
} ExpandedMedia;

typedef struct {
    b32 used;
    u64 parent_id;
    i64 target_no;
    u64 child_id;
    i32 depth;
} InlinedReply;

typedef struct {
    i64 post_no;
    i32 spoiler_id;
} PinnedSpoiler;

typedef struct {
    b32              used;
    u64              tab_id;
    u64              instance_id;
    i32              tok_idx;
    EmbedKind        kind;
    char             url[EMBED_URL_CAP];
    char             item_id[EMBED_ITEM_ID_CAP];
    u64              media_hash;
    u64              thumb_hash;

    u64              meta_req_id;
    EmbedMetaState   meta_state;
    char             meta_err[EMBED_ERR_CAP];
    EmbedMeta        meta;

    b32              video_started;
    VideoPlayerState vp;
} EmbeddedLink;

typedef i32 CtxMenuKind;
enum {
    CTX_KIND_MEDIA     = 0,
    CTX_KIND_THREAD    = 1,
    CTX_KIND_LINK      = 2,
    CTX_KIND_ADDR      = 3,
    CTX_KIND_SELECTION = 4,
};

typedef struct {
    i32         x, y;
    CtxMenuKind kind;
    char        copy_img_url[EMBED_URL_CAP];
    char        link_url[EMBED_URL_CAP];
    char        save_url[EMBED_URL_CAP];
    char        filename[CTX_FILENAME_CAP];
    b32         can_copy_image;
    b32         is_gif;
    b32         can_open_new_tab;
    b32         is_post_link;
    char        thread_board[BOARD_CODE_CAP];
    i64         thread_no;
    i64         post_no;
} MediaContextMenu;

typedef struct {
    char board[BOARD_CODE_CAP];
    i64  thread_no;
} HiddenThread;

typedef struct {
    char board[BOARD_CODE_CAP];
    i64  thread_no;
    i64  last_read_post_no;
} ThreadReadMark;

typedef struct {
    b32          used;
    u64          tab_id;
    HistoryEntry history[MAX_HISTORY];
    i32          history_len;
    i32          history_idx;

    ScrollState  scroll;
    CatalogSort  sort_mode;
    TextBox      filter_box;
    b32          has_filter_saved_scroll;
    f32          filter_saved_scroll_y;
    i32          find_match_idx;
    i32          find_match_count;
    FindAction   pending_find_action;

    ThreadData    thread;
    b32           has_thread;
    TabFetchState fetch_state;
    u64           pending_req_id;
    char         error_msg[TAB_ERR_CAP];

    i32         *post_heights;
    i32         *post_widths;
    isize        post_heights_cap;
    i32          cached_layout_w;
    i32          cached_zoom_pct;
    u64          layout_gen;
    u64          classic_cache_sig;

    i64          highlighted_post_no;
    i64          pending_scroll_post;
    u64          pending_scroll_media_inst;
    i32          pending_scroll_embed_tok;
    f32          pending_restore_scroll;
    b32          has_pending_restore_scroll;

    f64          next_auto_refresh_t;
    i32          read_post_count;
    b32          is_dead;
    b32          images_expanded;
    b32          prefetch_images;

    ExpandedMedia expanded[MAX_EXPANDED_MEDIA];
    i32           expanded_count;
    InlinedReply  inlines[MAX_INLINED_REPLIES];
    i32           inline_count;
    PinnedSpoiler spoilers[MAX_PINNED_SPOILERS];
    i32           spoiler_count;
    u64           next_instance_id;
} BrowserTab;

typedef struct {
    HistoryEntry history[MAX_HISTORY];
    i32          history_len;
    i32          history_idx;
    CatalogSort  sort_mode;
    i32          orig_index;
} ClosedTab;

typedef struct {
    b32  active;
    i32  anchor_x, anchor_y;
    b32  place_below;
    char text[TOOLTIP_TEXT_CAP];
} HoverTooltipState;

typedef struct {
    b32  active;
    char target_board[BOARD_CODE_CAP];
    i64  target_thread;
    i64  target_no;
    i64  origin_no;
    i32  anchor_x, anchor_y;
} HoverQuoteState;

typedef enum {
    PREF_SLOT_EMPTY = 0,
    PREF_SLOT_READY,
    PREF_SLOT_FAILED,
} PrefThreadSlotState;

enum { MAX_PREF_THREADS = 4 };

typedef struct {
    PrefThreadSlotState state;
    char                board[BOARD_CODE_CAP];
    i64                 thread_no;
    f64                 fetched_at;
    i32                 status_code;
    ThreadData          thread;
} PrefThreadSlot;

typedef struct {
    b32            active;
    u64            media_hash;
    char           url[EMBED_URL_CAP];
    i32            nat_w, nat_h;
    b32            is_video;
    b32            is_gif;
    i32            anchor_x, anchor_y;
    b32            place_right;
    OS_VideoHandle video;
    b32            has_audio;
    f64            hud_until;
    f64            started_at;
    b32            vid_open_pending;
    b32            failed;
    i32            fail_http_status;
    i32            fail_retry_after;
    b32            vid_ready;
    i32            vid_w, vid_h;
    f64            vid_pos;
} HoverMediaState;

enum {
    MAX_FAILED_VID_CACHE   = 8,
    CDN_RETRY_MIN_SEC      = 15,
    CDN_RETRY_DEF_SEC      = 60,
    CDN_RETRY_MAX_SEC      = 3600,
    VID_FAIL_COOLDOWN_SEC  = 30,
};

typedef struct {
    b32            used;
    char           video_id[EMBED_ITEM_ID_CAP];
    EmbedMetaState state;
    u64            req_id;
    char           title[CHAN_EMBED_TITLE_CAP];
    char           author[CHAN_EMBED_AUTHOR_CAP];
} YtMetaCacheSlot;

typedef struct {
    b32  active;
    f64  started_at;
    b32  meta_rejected;
    char video_id[EMBED_ITEM_ID_CAP];
    u64  thumb_hash;
    char thumb_url[EMBED_URL_CAP];
    i32  anchor_x, anchor_y;
} HoverYtState;

typedef struct {
    TextSelState state;
    TextSelGran  granularity;
    u64          instance_id;
    i64          post_no;
    i32          start_idx;
    i32          end_idx;
    i32          anchor_lo;
    i32          anchor_hi;
    i32          click_count;
    i32          last_click_x;
    i32          last_click_y;
    f64          last_click_t;
} TextSelection;

typedef struct RamTreemapState RamTreemapState;
typedef struct QuickReplyState QuickReplyState;

typedef struct {
    Arena         frame;

    ThemeId           theme_id;
    b32               frame_theme_synced;
    ThemeId           last_frame_theme_id;
    char              font_family[OS_FONT_NAME_CAP];
    i32               font_size;
    OS_FontRenderMode font_render_mode;
    b32           sfw_only;
    f32           zoom;
    f32           volume;
    b32           scroll_smooth;
    b32           scroll_override;
    f32           scroll_speed;
    f32           os_scroll_mult;
    b32           show_video_type;
    BoardDisplayMode board_view_mode;
    GalleryFitMode   gallery_fit_mode;
    b32              gallery_hide_thumbs;
    char          initial_board[BOARD_CODE_CAP];
    char          quick_boards[QUICK_BOARDS_CAP];
    OS_WindowPlacement saved_win;

    Arena         boards_arena;
    Board        *boards;
    isize         board_count;
    u64           boards_req_id;

    CatalogData   catalogs[MAX_CATALOG_CACHE];
    i32           catalog_count;

    BrowserTab    tabs[MAX_TABS];
    i32           tab_count;
    i32           active_tab;
    ClosedTab     closed_tabs[MAX_CLOSED_TABS];
    i32           closed_tab_count;
    HiddenThread  hidden_threads[MAX_HIDDEN_THREADS];
    i32           hidden_thread_count;
    i32           dragging_tab_idx;
    i32           drag_tab_start_x;
    TabDragState  tab_drag_state;
    i32           drag_tab_target_idx;
    u64           next_tab_id;
    EmbeddedLink  embeds[MAX_EMBEDDED_LINKS];
    i32           embed_count;

    TextBox       jump_box;
    TextBox       board_search_box;
    TextBox       updater_url_box;
    TextBox       quick_boards_box;
    TextBox       font_search_box;
    ScrollState   board_pop_scroll;
    ScrollState   font_pop_scroll;
    ScrollState   updater_pop_scroll;
    b32           updater_source_open;
    Arena         font_list_arena;
    OS_FontFamily *font_families;
    isize         font_family_count;
    b32           font_families_loaded;
    char          update_url[URL_CAP];
    UpdaterInfo   updater;
    ActivePopover   popover;
    SettingsSubMenu settings_sub_open;
    FocusedInput    focus;
    b32             find_open;
    f32             find_anim;
    b32             dragging_scroll_slider;
    PreviewKind       preview_kind;
    ThemeId           preview_orig_theme;
    CatalogSort       preview_orig_sort;
    char              preview_orig_font[OS_FONT_NAME_CAP];
    OS_FontRenderMode preview_orig_font_render;
    char          status_msg[STATUS_MSG_CAP];
    f64           last_rss_check_t;
    f64           rss_mb;
    f64           last_frame_ms;
    b32           ram_treemap_open;
    RamTreemapState *ram_treemap;
    b32           qr_open;
    QuickReplyState *qr;
    char          pass_cookie[CHAN_POST_PASS_CAP];

    HoverQuoteState   hover_quote;
    HoverMediaState   hover_media;
    HoverYtState      hover_yt;
    YtMetaCacheSlot   yt_meta_cache[MAX_YT_META_CACHE];
    i32               yt_meta_next;
    HoverTooltipState hover_tooltip;
    TextSelection     selection;
    u64               copied_code_inst;
    i32               copied_code_block_id;
    f64               copied_code_until;
    MediaContextMenu  ctx_menu;
    AutoScrollState   autoscroll;
    GalleryState      gallery;
    ImgScaleCache     img_scale_cache;
    ScrollBlitCache   scroll_blit;

    ConfigSaveState    config_save_state;
    f64                config_save_at;
    f64                last_time_sec;
    b32                prev_frame_animating;
    ChanTweaks         tw;
    i64                config_mtime_sec;
    f64                last_cfg_poll_t;

    /* Deferred startup maintenance & polite rate-limited hover-intent prefetch */
    b32                prune_done;
    f64                prune_at_sec;
    f64                mem_trim_at_sec;
    b32                boards_refresh_pending;
    f64                boards_refresh_at_sec;
    f64                last_api_req_t;
    char               page_cat_pending_board[BOARD_CODE_CAP];

    char               hover_pref_board[BOARD_CODE_CAP];
    i64                hover_pref_thread;
    f64                hover_pref_since;
    HoverPrefetchState hover_pref_state;
    PrefThreadSlot     pref_threads[MAX_PREF_THREADS];
    i32                pref_thread_next;

    ThreadReadMark read_marks[MAX_READ_THREADS];
    i32            read_mark_count;

    u64            failed_vid_hash[MAX_FAILED_VID_CACHE];
    f64            failed_vid_until[MAX_FAILED_VID_CACHE];
    i32            failed_vid_next;
    f64            cdn_rate_limit_until;
} AppState;

static inline b32 app_vid_in_fail_cooldown(const AppState *app, u64 media_hash, f64 now_sec) {
    if (!app || media_hash == 0) return 0;
    for (i32 i = 0; i < MAX_FAILED_VID_CACHE; ++i) {
        if (app->failed_vid_hash[i] == media_hash && now_sec < app->failed_vid_until[i]) {
            return 1;
        }
    }
    return 0;
}

static inline void app_record_vid_failure(AppState *app, u64 media_hash, i32 http_status,
                                          i32 retry_after_sec, f64 now_sec) {
    if (!app) return;
    if (http_status == HTTP_TOO_MANY_REQUESTS) {
        i32 wait_s = (retry_after_sec > 0) ? retry_after_sec : CDN_RETRY_DEF_SEC;
        wait_s = i32_clamp(CDN_RETRY_MIN_SEC, wait_s, CDN_RETRY_MAX_SEC);
        f64 until = now_sec + (f64)wait_s;
        if (until > app->cdn_rate_limit_until) app->cdn_rate_limit_until = until;
        return;
    }
    if (media_hash == 0) return;
    for (i32 i = 0; i < MAX_FAILED_VID_CACHE; ++i) {
        if (app->failed_vid_hash[i] == media_hash) {
            app->failed_vid_until[i] = now_sec + (f64)VID_FAIL_COOLDOWN_SEC;
            return;
        }
    }
    i32 slot = app->failed_vid_next % MAX_FAILED_VID_CACHE;
    app->failed_vid_next++;
    app->failed_vid_hash[slot] = media_hash;
    app->failed_vid_until[slot] = now_sec + (f64)VID_FAIL_COOLDOWN_SEC;
}

/* ---- Inline Helpers on AppState / BrowserTab ---- */

static inline const ThemePalette *app_theme(const AppState *app) {
    return &kThemes[i32_clamp(0, (i32)app->theme_id, THEME_COUNT - 1)];
}

static inline void app_sync_frame_theme(AppState *app, const ThemePalette *th) {
    enum {
        CHAN_FRAME_LUMA_R   = 299,
        CHAN_FRAME_LUMA_G   = 587,
        CHAN_FRAME_LUMA_B   = 114,
        CHAN_FRAME_DARK_CUT = 128000,
        CHAN_FRAME_R_SHIFT  = 16,
        CHAN_FRAME_G_SHIFT  = 8,
    };
    if (!app || !th) return;
    if (app->frame_theme_synced && app->last_frame_theme_id == app->theme_id) return;
    app->frame_theme_synced = 1;
    app->last_frame_theme_id = app->theme_id;
    i32 luma = (i32)th->bar_bg.r * CHAN_FRAME_LUMA_R +
               (i32)th->bar_bg.g * CHAN_FRAME_LUMA_G +
               (i32)th->bar_bg.b * CHAN_FRAME_LUMA_B;
    b32 is_dark = (luma < CHAN_FRAME_DARK_CUT) ? 1 : 0;
    u32 border_rgb = ((u32)th->bar_border.r << CHAN_FRAME_R_SHIFT) |
                     ((u32)th->bar_border.g << CHAN_FRAME_G_SHIFT) |
                     (u32)th->bar_border.b;
    u32 bg_rgb = ((u32)th->page_bg.r << CHAN_FRAME_R_SHIFT) |
                 ((u32)th->page_bg.g << CHAN_FRAME_G_SHIFT) |
                 (u32)th->page_bg.b;
    os_window_set_frame_theme(is_dark, border_rgb);
    os_window_set_bg_color(bg_rgb);
}

static inline f32 app_font_scale(const AppState *app) {
    i32 sz = (app && app->font_size > 0)
                 ? i32_clamp(CHAN_FONT_SIZE_MIN, app->font_size, CHAN_FONT_SIZE_MAX)
                 : CHAN_DEFAULT_FONT_SIZE;
    return (f32)sz / (f32)CHAN_DEFAULT_FONT_SIZE;
}

static inline f32 app_effective_scroll_mult(const AppState *app) {
    return app->scroll_override ? f32_clamp(app->tw.scroll_speed_min, app->scroll_speed, app->tw.scroll_speed_max)
                                : f32_clamp(app->tw.scroll_speed_min, app->os_scroll_mult, app->tw.scroll_speed_max);
}

static inline BrowserTab *app_cur_tab(AppState *app) {
    return (app->active_tab >= 0 && app->active_tab < app->tab_count) ? &app->tabs[app->active_tab] : 0;
}

static inline HistoryEntry *tab_cur_entry(BrowserTab *tab) {
    return (tab && tab->history_idx >= 0 && tab->history_idx < tab->history_len) ? &tab->history[tab->history_idx] : 0;
}

static inline const HistoryEntry *tab_cur_entry_c(const BrowserTab *tab) {
    return (tab && tab->history_idx >= 0 && tab->history_idx < tab->history_len) ? &tab->history[tab->history_idx] : 0;
}

static inline b32 tab_can_back(const BrowserTab *tab) { return tab && tab->history_idx > 0; }
static inline b32 tab_can_fwd(const BrowserTab *tab)  { return tab && tab->history_idx >= 0 && tab->history_idx < tab->history_len - 1; }
static inline b32 tab_can_save_scroll(const BrowserTab *tab) {
    return tab && tab->fetch_state != TAB_FETCH_DEFERRED && !tab->has_pending_restore_scroll;
}
static inline b32 tab_needs_bg_hydrate(const BrowserTab *tab) {
    if (!tab || tab->is_dead || tab->fetch_state != TAB_FETCH_DEFERRED) return 0;
    const HistoryEntry *e = tab_cur_entry_c(tab);
    return e && e->kind == VIEW_THREAD && e->thread_no > 0;
}
static inline b32 tab_can_auto_refresh(const BrowserTab *tab) {
    if (!tab || tab->is_dead || tab->fetch_state != TAB_FETCH_IDLE) return 0;
    if (!tab->has_thread && tab->next_auto_refresh_t <= 0.0) return 0;
    const HistoryEntry *e = tab_cur_entry_c(tab);
    return e && e->kind == VIEW_THREAD;
}
static inline i32 tab_unread_count(const BrowserTab *tab) {
    if (!tab || !tab->has_thread) return 0;
    const HistoryEntry *e = tab_cur_entry_c(tab);
    if (!e || e->kind != VIEW_THREAD) return 0;
    i32 total = (i32)tab->thread.post_count;
    return (total > tab->read_post_count) ? (total - tab->read_post_count) : 0;
}
enum {
    AUTO_REFRESH_FALLBACK_SEC = 30,
};
static inline f64 tab_auto_refresh_interval(const AppState *app, i32 tab_idx) {
    (void)tab_idx;
    return app ? app->tw.auto_refresh_sec : (f64)AUTO_REFRESH_FALLBACK_SEC;
}

static inline CatalogData *app_find_catalog(AppState *app, const char *board) {
    Str b = str_from_cstr(board);
    for (i32 i = 0; i < app->catalog_count; ++i) {
        if (str_eq_nocase(str_from_cstr(app->catalogs[i].board), b)) return &app->catalogs[i];
    }
    return 0;
}

static inline CatalogData *app_alloc_catalog_slot(AppState *app, const char *board) {
    CatalogData *slot = app_find_catalog(app, board);
    if (slot) {
        arena_destroy(&slot->arena);
        mem_zero(slot, sizeof(*slot));
    } else if (app->catalog_count < MAX_CATALOG_CACHE) {
        slot = &app->catalogs[app->catalog_count++];
        mem_zero(slot, sizeof(*slot));
    } else {
        slot = &app->catalogs[0];
        for (i32 i = 1; i < MAX_CATALOG_CACHE; ++i) {
            if (app->catalogs[i].fetched_at < slot->fetched_at) slot = &app->catalogs[i];
        }
        arena_destroy(&slot->arena);
        mem_zero(slot, sizeof(*slot));
    }
    cstr_copy(slot->board, (isize)sizeof(slot->board), str_from_cstr(board));
    return slot;
}

static inline const Board *app_find_board(const AppState *app, const char *code) {
    Str c = str_from_cstr(code);
    for (isize i = 0; i < app->board_count; ++i) {
        if (str_eq_nocase(app->boards[i].code, c)) return &app->boards[i];
    }
    return 0;
}

static const f64 HOVER_COLD_DEBOUNCE_SEC = 0.085;
YtMetaCacheSlot *chan_yt_meta_ensure(AppState *app, const char *video_id);

/* ---- Public Core Lifecycle API ---- */

void app_init(AppState *app);
void app_shutdown(AppState *app);
void app_save_config(const AppState *app);
b32  app_poll_http(AppState *app, f64 now_sec);
void app_tick_auto_refresh(AppState *app, f64 now_sec);
void app_tick_background_tasks(AppState *app, f64 now_sec);
b32  app_update_and_render(AppState *app, const OS_Input *inp, SwCanvas *canvas, f64 now_sec);
void tab_navigate_catalog(AppState *app, i32 tab_idx, const char *board, b32 force_refresh);
void tab_navigate_thread(AppState *app, i32 tab_idx, const char *board, i64 thread_no, Str title, i64 scroll_to_post);
void app_go_back(AppState *app);
void tab_toggle_inline(AppState *app, BrowserTab *tab, u64 parent_id, i64 target_no, i32 parent_depth);
void draw_quote_hovercard(AppState *app, BrowserTab *tab, SwCanvas *c, Rect viewport, const OS_Input *inp, f64 now_sec, b32 *out_needs_redraw);
Str  format_time_delta(Arena *a, i64 now_unix, i64 post_unix);
f64  app_ram_treemap_next_refresh_sec(const AppState *app);
f64  app_gallery_next_timer_sec(const AppState *app);
f64  app_qr_next_timer_sec(const AppState *app);
