#pragma once

/*
 * ChanDesk Application State & Public Core API (Pure C11, Zero OS Headers, Zero JSON).
 * Built on reusable base/base_ui.h primitives.
 */

#include "base/base_ui.h"
#include "base/base_updater.h"
#include "app/chan_parse.h"
#include "app/chan_version.h"
#include "gen/tweaks.h"

/* ---- Constants ---- */

static const char *const kQuickBoardsSFW[] = {
    "g", "v", "vg", "a", "tv", "mu", "lit", "sci", "his", "fit", "diy", "ck", "p", "o", "wg", "k"
};
static const char *const kQuickBoardsNSFW[] = { "pol", "b", "r9k" };

enum {
    MAX_TABS            = 16,
    MAX_CLOSED_TABS     = 16,
    MAX_HIDDEN_THREADS  = 128,
    MAX_HISTORY         = 64,
    MAX_CATALOG_CACHE   = 6,
    MAX_EXPANDED_MEDIA  = 32,
    MAX_EMBEDDED_LINKS  = 32,
    MAX_INLINED_REPLIES = 128,
    MAX_PINNED_SPOILERS = 128,
    MAX_INLINE_ANCESTORS = 8,
    BOARD_CODE_CAP      = 16,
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
};

/* ---- Unified Video Playback & Interactive Thread State ---- */

typedef struct {
    OS_VideoHandle video;
    b32            playing;
    b32            loop;
    b32            muted;
    b32            scrubbing;
    f64            scrub_val_sec;
    f64            seek_grace_until;
    f64            last_seek_t;
} VideoPlayerState;

typedef struct {
    b32              used;
    u64              instance_id;
    i64              post_no;
    b32              is_video;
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
    b32              meta_loading;
    b32              meta_ready;
    b32              meta_failed;
    char             meta_err[EMBED_ERR_CAP];
    EmbedMeta        meta;

    b32              video_started;
    VideoPlayerState vp;
} EmbeddedLink;

typedef struct {
    i32  x, y;
    char copy_img_url[EMBED_URL_CAP];
    char link_url[EMBED_URL_CAP];
    char save_url[EMBED_URL_CAP];
    char filename[CTX_FILENAME_CAP];
    b32  can_copy_image;
    b32  is_gif;
    b32  is_thread_ctx;
    char thread_board[BOARD_CODE_CAP];
    i64  thread_no;
} MediaContextMenu;

typedef struct {
    char board[BOARD_CODE_CAP];
    i64  thread_no;
} HiddenThread;

typedef struct {
    b32          used;
    u64          tab_id;
    HistoryEntry history[MAX_HISTORY];
    i32          history_len;
    i32          history_idx;

    ScrollState  scroll;
    CatalogSort  sort_mode;
    TextBox      filter_box;

    ThreadData   thread;
    b32          has_thread;
    b32          loading;
    b32          needs_fetch;
    u64          pending_req_id;
    char         error_msg[TAB_ERR_CAP];

    i32         *post_heights;
    isize        post_heights_cap;
    i32          cached_layout_w;
    i32          cached_zoom_pct;
    u64          layout_gen;

    i64          highlighted_post_no;
    i64          pending_scroll_post;
    f32          pending_restore_scroll;
    b32          has_pending_restore_scroll;

    b32          auto_refresh;
    f64          next_auto_refresh_t;
    i32          unread_count;
    b32          is_dead;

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
    char text[TOOLTIP_TEXT_CAP];
} HoverTooltipState;

typedef struct {
    b32 active;
    i64 target_no;
    i64 origin_no;
    i32 anchor_x, anchor_y;
} HoverQuoteState;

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
} HoverMediaState;

typedef struct {
    b32 active;
    b32 dragging;
    u64 instance_id;
    i64 post_no;
    i32 start_idx;
    i32 end_idx;
} TextSelection;

typedef struct {
    Arena         frame;

    ThemeId       theme_id;
    b32           sfw_only;
    f32           zoom;
    f32           volume;
    b32           scroll_smooth;
    b32           scroll_override;
    f32           scroll_speed;
    f32           os_scroll_mult;
    b32           show_video_type;
    char          initial_board[BOARD_CODE_CAP];
    i32           saved_win_w;
    i32           saved_win_h;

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
    b32           drag_tab_active;
    i32           drag_tab_target_idx;
    u64           next_tab_id;
    EmbeddedLink  embeds[MAX_EMBEDDED_LINKS];
    i32           embed_count;

    TextBox       jump_box;
    TextBox       board_search_box;
    TextBox       updater_url_box;
    ScrollState   board_pop_scroll;
    char          update_url[URL_CAP];
    UpdaterInfo   updater;
    ActivePopover popover;
    FocusedInput  focus;
    b32           dragging_scroll_slider;
    b32           has_preview_theme;
    ThemeId       preview_orig_theme;
    b32           has_preview_sort;
    CatalogSort   preview_orig_sort;
    char          status_msg[STATUS_MSG_CAP];
    f64           last_rss_check_t;
    f64           rss_mb;
    f64           last_frame_ms;

    HoverQuoteState   hover_quote;
    HoverMediaState   hover_media;
    HoverTooltipState hover_tooltip;
    TextSelection     selection;
    MediaContextMenu  ctx_menu;

    b32           config_dirty;
    f64           config_save_at;
    f64           last_time_sec;
    ChanTweaks    tw;
    i64           config_mtime_sec;
    f64           last_cfg_poll_t;

    /* Deferred startup maintenance & polite rate-limited hover-intent prefetch */
    b32           prune_done;
    f64           prune_at_sec;
    f64           mem_trim_at_sec;
    b32           boards_refresh_pending;
    f64           boards_refresh_at_sec;
    f64           last_api_req_t;

    char          hover_pref_board[BOARD_CODE_CAP];
    i64           hover_pref_thread;
    f64           hover_pref_since;
    b32           hover_pref_fired;
    ThreadData    pref_threads[2];
    f64           pref_threads_at[2];
    i32           pref_thread_next;
} AppState;

/* ---- Inline Helpers on AppState / BrowserTab ---- */

static inline const ThemePalette *app_theme(const AppState *app) {
    return &kThemes[i32_clamp(0, (i32)app->theme_id, THEME_COUNT - 1)];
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

/* ---- Public Core Lifecycle API ---- */

void app_init(AppState *app);
void app_shutdown(AppState *app);
void app_save_config(const AppState *app);
void app_tick_background_tasks(AppState *app, f64 now_sec);
b32  app_update_and_render(AppState *app, const OS_Input *inp, SwCanvas *canvas, f64 now_sec);
void tab_navigate_catalog(AppState *app, i32 tab_idx, const char *board, b32 force_refresh);
void tab_navigate_thread(AppState *app, i32 tab_idx, const char *board, i64 thread_no, Str title, i64 scroll_to_post);
void app_go_back(AppState *app);
void tab_toggle_inline(AppState *app, BrowserTab *tab, u64 parent_id, i64 target_no, i32 parent_depth);
void draw_quote_hovercard(AppState *app, BrowserTab *tab, SwCanvas *c, const OS_Input *inp, f64 now_sec, b32 *out_needs_redraw);
Str  format_time_delta(Arena *a, i64 now_unix, i64 post_unix);
