#pragma once

/*
 * Internal contracts shared across app/chan_*.c translation units (Pure C11).
 * Zero OS headers, zero JSON.
 */

#include "app/chan_ui.h"
#include "app/chan_jobs.h"

static inline f64 app_cdn_rate_limit_until(const AppState *app) {
    f64 net_until = chan_net_stats().cdn_until;
    f64 ui_until = app ? app->cdn_rate_limit_until : 0.0;
    return net_until > ui_until ? net_until : ui_until;
}

typedef struct {
    AppState           *app;
    UiFrame             f;
    const ThemePalette *th;
    f64                 now_sec;
    b32                 has_dirty_strip;
    Rect                dirty_strip;
} ChanUi;

typedef struct {
    Rect theme_btn;
    Rect settings_btn;
    Rect boards_btn;
    Rect sort_btn;
    Rect view_btn;
    Rect home_btn;
    Rect find_rect;
    Rect ram_tm_rect;
    Rect qr_rect;
    b32  clicked_chrome_toggle;
    b32  textbox_clicked;
    b32  hit_find_overlay;
    b32  hit_ram_treemap;
    b32  hit_qr;
    b32  hit_quote;
    b32  hit_media;
    b32  hit_yt;
    b32  hit_tooltip;
    b32  opened_ctx;
    b32  selection_touched;
    b32  scroll_consumed;
    b32  autoscroll_swallow;
    i32  key_scroll_dir;
    i32  top_h;
    i32  tabs_h;
    i32  tool_h;
    i32  status_h;
    i32  content_y;
    i32  content_h;
} ChromeAnchors;

typedef struct {
    CommentRun   *runs;
    isize         run_count;
    CodeBlockBox *code_boxes;
    isize         code_box_count;
    i32           natural_w;
    i32           total_h;
} CommentLayout;

typedef struct {
    Str  *lines;
    isize count;
    i32   max_w;
} WrappedTextLines;

typedef struct {
    AppState       *app;
    BrowserTab     *tab;
    i32             tab_idx;
    SwCanvas       *canvas;
    const OS_Input *inp;
    f64             now_sec;
    b32             allow_input;
    b32             is_preview;
    b32             is_inline;
    i64             origin_no;
    u64             instance_id;
    i32             inline_depth;
    i64             ancestors[MAX_INLINE_ANCESTORS];
    i32             ancestor_count;
    OS_Cursor      *out_cursor;
    b32            *out_needs_redraw;
    b32            *out_hit_quote;
    b32            *out_hit_media;
    b32            *out_hit_yt;
    b32            *out_hit_tooltip;
    b32            *out_scroll_consumed;
    b32            *out_opened_ctx;
    b32            *out_selection_touched;
    i64             jump_to_post;
    i64             open_new_tab_post;
    b32             has_crosslink;
    char            cross_board[BOARD_CODE_CAP];
    i64             cross_thread;
    i64             cross_post;
    b32             cross_new_tab;
    b32             close_this_inline;
    u64             find_media_inst;
    i32             find_embed_tok;
    b32            *out_media_found;
    i32            *out_media_rel_y;
    i32            *out_media_h;
    Str             find_query;
    i32             find_post_match_cnt;
    i32             find_local_active;
    i32             find_local_target;
    b32            *out_find_found;
    i32            *out_find_rel_y;
    i32            *out_find_h;
} PostRenderCtx;

typedef struct {
    i32 w;
    i32 h;
} PostGeom;

/* ---- app/chan_config.c ---- */
void app_mark_session_dirty(AppState *app, f64 delay_sec);
b32  app_load_config(AppState *app);
b32  app_reload_config_if_changed(AppState *app, f64 now_sec);
void app_ensure_font_families(AppState *app);
void app_apply_font_family_live(AppState *app, const char *family_name);
void app_set_font_family(AppState *app, const char *family_name);
void app_set_font_size(AppState *app, i32 px);
void app_apply_font_render_live(AppState *app, OS_FontRenderMode mode);
void app_set_font_render_mode(AppState *app, OS_FontRenderMode mode);

/* ---- app/chan_nav.c ---- */
void app_set_status(AppState *app, const char *fmt, ...) BASE_PRINTF(2, 3);
void           hover_media_stop(AppState *app);
OS_VideoHandle hover_media_take_video(AppState *app, u64 media_hash);
void app_close_embed(AppState *app, BrowserTab *tab, EmbeddedLink *el);
void tab_collapse_all_embeds(AppState *app, BrowserTab *tab);
void tab_collapse_all_media(AppState *app, BrowserTab *tab);
void tab_expand_all_images(AppState *app, BrowserTab *tab);
b32  app_is_board_nsfw(const AppState *app, Str code);
void app_close_popover(AppState *app, BrowserTab *tab, b32 commit);
void app_toggle_popover(AppState *app, BrowserTab *tab, ActivePopover target);
void app_open_media_context_menu(AppState *app, i32 x, i32 y, Str copy_img_url, Str link_url,
                                 Str save_url, Str filename, b32 can_copy_image, b32 is_gif);
void app_open_thread_context_menu(AppState *app, i32 x, i32 y, const char *board, i64 thread_no,
                                  Str copy_img_url, Str save_url, Str filename,
                                  b32 can_copy_image, b32 is_gif);
void app_open_link_context_menu(AppState *app, i32 x, i32 y, Str link_url, const char *board,
                                i64 thread_no, i64 post_no, b32 can_open_new_tab, b32 is_post_link);
void app_open_addr_context_menu(AppState *app, i32 x, i32 y);
b32  chan_post_link_ctx_if_rclick(AppState *app, const BrowserTab *tab, const OS_Input *inp,
                                  i64 post_no, b32 can_new_tab, b32 *out_opened_ctx, b32 *out_needs_redraw);
b32  chan_tok_link_ctx_if_rclick(AppState *app, const OS_Input *inp, const CommentToken *tok,
                                 b32 *out_opened_ctx, b32 *out_needs_redraw);
void app_format_entry_url(const HistoryEntry *e, char *dst, isize cap);
void app_sync_address_bar(AppState *app);
b32  app_is_thread_hidden(const AppState *app, const char *board, i64 thread_no);
void app_hide_thread(AppState *app, const char *board, i64 thread_no);
void app_unhide_all_threads(AppState *app, const char *board_opt);
i32  app_count_hidden_on_board(const AppState *app, const char *board);
i64  app_find_thread_read_mark(const AppState *app, const char *board, i64 thread_no);
void app_note_thread_read_post(AppState *app, const char *board, i64 thread_no, i64 post_no);
void app_apply_thread_read_mark(AppState *app, BrowserTab *tab, const char *board, i64 thread_no);
void app_reorder_tab(AppState *app, i32 from_idx, i32 to_idx);
b32  chan_ctx_menu_if_rclick(AppState *app, const OS_Input *inp, Str copy_img_url, Str link_url,
                             Str save_url, Str filename, b32 can_copy_image, b32 is_gif,
                             b32 *out_opened_ctx, b32 *out_needs_redraw);
void tab_clear_thread_state(AppState *app, BrowserTab *tab);
void tab_destroy(AppState *app, BrowserTab *tab);
void app_sync_window_title(AppState *app);
void tab_fetch_current(AppState *app, i32 tab_idx, b32 force);
void tab_navigate_catalog(AppState *app, i32 tab_idx, const char *board, b32 force);
i32  app_create_tab(AppState *app, ViewKind kind, const char *board, i64 thread_no,
                    Str title, i64 scroll_to_post, b32 switch_to, b32 after_current);
void app_switch_tab(AppState *app, i32 idx);
void app_close_tab(AppState *app, i32 idx);
b32  app_reopen_closed_tab(AppState *app);
void app_history_step(AppState *app, i32 delta);
void app_go_forward(AppState *app);
void app_set_zoom(AppState *app, f32 z);
void app_set_volume(AppState *app, f32 vol);
b32  app_poll_http(AppState *app, f64 now_sec);
void app_handle_jump_submit(AppState *app);
void app_note_hover_prefetch(AppState *app, const char *board, i64 thread_no, f64 now_sec);
void app_clear_hover_prefetch(AppState *app);
void app_tick_background_tasks(AppState *app, f64 now_sec);
void app_schedule_mem_trim(AppState *app, f64 delay_sec);
void app_evict_unused_catalogs(AppState *app, f64 now_sec, f64 max_age_sec);

/* ---- app/chan_widgets.c ---- */
b32              chan_tick_autoscroll(AppState *app, const BrowserTab *tab, const OS_Input *inp, b32 *out_needs_redraw);
void             chan_handle_scroll(ChanUi *ui, ScrollState *sc, Rect viewport, f32 max_scroll,
                                    i32 key_scroll_dir, b32 scroll_consumed, b32 on_wheel_clear_hovers);
void             chan_maybe_start_autoscroll(ChanUi *ui, const BrowserTab *tab, Rect viewport, f32 max_scroll);
void             draw_autoscroll_anchor(ChanUi *ui, Rect viewport);
void             app_open_selection_context_menu(AppState *app, i32 x, i32 y);
b32              chan_build_search_url(Str query, char *out, isize out_cap);
void             chan_exec_selection_ctx(AppState *app, const BrowserTab *tab, b32 is_search);
void             chan_selection_press(AppState *app, const Post *p, u64 instance_id,
                                      i32 hit_idx, i32 mx, i32 my, u32 mods, f64 now_sec);
void             chan_selection_drag(AppState *app, const Post *p, i32 hit_idx, b32 btn_down);
const ThreadData *chan_find_cross_thread_data(const AppState *app, const char *board,
                                              i64 thread_no, f64 now_sec, i32 *out_failed_status);
void             chan_hover_quote_set(AppState *app, Str board_opt, i64 thread_no, i64 target_no,
                                      i64 origin_no, const OS_Input *inp, f64 now_sec, b32 *out_hit_quote);
const Post      *chan_resolve_hover_quote(AppState *app, const BrowserTab *tab, f64 now_sec, Str *out_fallback_msg);
b32              chan_inline_video(ChanUi *ui, Rect vid_r, i32 ctrl_h, VideoPlayerState *vp,
                                   Str link_url, Str filename, const char *loading_lbl, const char *failed_lbl,
                                   b32 *out_scroll_consumed, b32 *out_opened_ctx,
                                   i32 *out_vid_w, i32 *out_vid_h);
void             hover_media_trigger(AppState *app, const Post *p, const OS_Input *inp);
isize            wrap_next_line(Str text, isize start, OS_FontStyle st, i32 px, i32 max_w,
                                isize bold_end, i32 *out_w);
WrappedTextLines wrap_plain_text_lines(Arena *a, Str text, OS_FontStyle st, i32 px, i32 max_w, isize max_lines);

/* ---- app/chan_comment_embed.c ---- */
OS_FontStyle        comment_token_font_style(const CommentToken *tok, const BrowserTab *tab,
                                             u64 instance_id, b32 is_preview);
i32                 comment_token_font(TokenKind kind, i32 text_px, OS_FontStyle *out_style);
CommentLayout       layout_comment_tokens(Arena *a, const AppState *app, const Post *p, i32 max_w, i32 font_px,
                                          const BrowserTab *tab, u64 instance_id, b32 is_preview);
b32                 tab_is_spoiler_pinned(const BrowserTab *tab, i64 post_no, i32 spoiler_id);
void                tab_toggle_spoiler(BrowserTab *tab, i64 post_no, i32 spoiler_id);
b32                 tab_is_inlined(const BrowserTab *tab, u64 parent_id, i64 target_no);
void                tab_remove_inline_subtree(AppState *app, BrowserTab *tab, u64 child_id);
ExpandedMedia      *tab_find_expanded(BrowserTab *tab, u64 instance_id);
void                tab_collapse_instance_media(BrowserTab *tab, u64 instance_id);
void                tab_expand_instance_media(AppState *app, BrowserTab *tab, u64 instance_id, const Post *p);
EmbeddedLink       *app_find_embed(AppState *app, u64 tab_id, u64 instance_id, i32 tok_idx);
const EmbeddedLink *app_find_embed_c(const AppState *app, u64 tab_id, u64 instance_id, i32 tok_idx);
void                tab_toggle_embed(AppState *app, BrowserTab *tab, i32 tab_idx, u64 instance_id,
                                     i32 tok_idx, Str url);
i32                 render_or_measure_embeds(PostRenderCtx *ctx, i32 x0, i32 y0, i32 max_w, b32 draw, i32 *out_max_w);
Str                 extract_selected_comment_text(Arena *a, const Post *p, i32 s0, i32 s1);

/* ---- app/chan_post.c ---- */
PostGeom render_or_measure_post(PostRenderCtx *ctx, const Post *p, i32 origin_x, i32 origin_y,
                                i32 max_card_w, b32 draw);
void     draw_hover_media_overlay(AppState *app, SwCanvas *c, f64 now_sec, b32 *out_needs_redraw);
void     chan_hover_yt_maybe_set(AppState *app, Str url, const OS_Input *inp, b32 *out_hit_yt);
void     chan_yt_meta_cache_store(AppState *app, const char *video_id, const char *title, const char *author);
b32      chan_yt_meta_on_http_result(AppState *app, const ChanHttpResult *res);
void     draw_hover_yt_overlay(AppState *app, SwCanvas *c, Rect viewport, f64 now_sec, b32 *out_needs_redraw);

/* ---- app/chan_views.c ---- */
void draw_top_bar(ChanUi *ui, BrowserTab *tab, const HistoryEntry *cur_entry, ChromeAnchors *ca);
void draw_tab_bar(ChanUi *ui, const HistoryEntry *cur_entry, ChromeAnchors *ca);
void draw_catalog_view(ChanUi *ui, BrowserTab *tab, const HistoryEntry *cur_entry, ChromeAnchors *ca,
                       Rect viewport, Rect sbar_rect);
void draw_thread_view(ChanUi *ui, BrowserTab *tab, const HistoryEntry *cur_entry, ChromeAnchors *ca,
                      Rect viewport, Rect sbar_rect);
void draw_find_overlay(ChanUi *ui, BrowserTab *tab, const HistoryEntry *cur_entry, ChromeAnchors *ca,
                       Rect viewport);
void draw_status_bar(ChanUi *ui, ChromeAnchors *ca);
void ram_treemap_shutdown(AppState *app);
void qr_shutdown(AppState *app);
void qr_quote_post(AppState *app, BrowserTab *tab, i64 post_no, f64 now_sec);

/* ---- Shared Post, Comment & Embed Layout Constants ---- */
enum {
    COMMENT_MIN_WRAP_W       = 80,
    COMMENT_MIN_FONT_PX      = 9,
    COMMENT_TAB_SPACES       = 4,
    COMMENT_ASCII_FIRST      = 32,
    COMMENT_ASCII_END        = 128,
    COMMENT_EMBED_GAP_DIV    = 3,
    COMMENT_INLINE_MAX_DEPTH = 6,
    SEL_EXTRACT_PAD_BYTES    = 64,

    EMBED_ITEM_ID_BUF        = 64,
    EMBED_YT_API_URL_CAP     = 320,
    EMBED_X_API_URL_CAP      = 256,
    EMBED_YT_DEF_W           = 480,
    EMBED_YT_DEF_H           = 360,
    EMBED_X_DEF_W            = 480,
    EMBED_X_DEF_H            = 270,
    EMBED_X_MAX_LINES        = 16,
    EMBED_VID_DEF_W          = 640,
    EMBED_VID_DEF_H          = 360,
    EMBED_IMG_MIN_W          = 64,
    EMBED_IMG_MIN_H          = 48,
    EMBED_IMG_MIN_MAX_W      = 180,
    EMBED_VID_MIN_W          = 260,
    EMBED_VID_MIN_H          = 160,
    EMBED_CARD_MIN_INNER_W   = 120,
    EMBED_X_MIN_W            = 140,
    EMBED_X_MIN_H            = 90,
    EMBED_YT_RATIO_NUM       = 9,
    EMBED_YT_RATIO_DEN       = 16,
    EMBED_YT_TRI_MIN_H       = 8,
    EMBED_YT_TRI_MIN_W       = 7,
    EMBED_YT_TRI_NUM         = 4,
    EMBED_YT_TRI_DEN         = 5,
    EMBED_YT_BG_HEX          = 0x101214,
    EMBED_YT_PLAY_R          = 230,
    EMBED_YT_PLAY_G          = 33,
    EMBED_YT_PLAY_B          = 23,
    EMBED_YT_PLAY_A_HOT      = 245,
    EMBED_YT_IDLE_RGB        = 20,
    EMBED_YT_IDLE_A          = 205,
    EMBED_YT_OUTLINE_A       = 160,
    EMBED_X_PLAY_BG_A        = 195,
    EMBED_X_PLAY_OUTLINE_A   = 190,
    EMBED_PAD_MIN            = 6,
    EMBED_GAP_V_MIN          = 5,
    EMBED_CTRL_H_MIN         = 16,
    EMBED_ACTION_GAP_MIN     = 4,
    EMBED_IMG_MAX_W_MIN      = 360,
    EMBED_IMG_MAX_H_MIN      = 280,
    EMBED_IMG_DEF_W_MIN      = 180,
    EMBED_IMG_DEF_H_MIN      = 110,
    EMBED_VID_MAX_H_MIN      = 260,
    EMBED_YT_CARD_W_MIN      = 240,
    EMBED_X_CARD_W_MIN       = 260,
    EMBED_X_MAX_MH_MIN       = 200,
    EMBED_YT_PW_MIN          = 36,
    EMBED_YT_PH_MIN          = 24,
    EMBED_X_PW_MIN           = 32,
    EMBED_X_PH_MIN           = 22,
    EMBED_SM_GAP_MIN         = 3,
    EMBED_XS_GAP_MIN         = 4,

    POST_THUMB_MIN_MAX       = 64,
    POST_THUMB_PREVIEW_CAP   = 135,
    POST_THUMB_ASPECT_NUM    = 3,
    POST_THUMB_ASPECT_DEN    = 4,
    POST_THUMB_MIN_DIM       = 36,
    POST_OP_THUMB_DEF        = 240,
    POST_THUMB_DEF           = 125,
    POST_VID_DEF_W           = 640,
    POST_VID_DEF_H           = 360,
    POST_VID_MIN_W           = 260,
    POST_VID_MIN_H           = 160,
    POST_IMG_MIN_DIM         = 64,
    POST_HIT_INF_DIST        = 100000000,
    POST_HIT_DY_WEIGHT       = 1024,
    POST_URL_SHORT_CAP       = 384,
    POST_FNAME_CAP           = 160,
    POST_FILE_GAP            = 6,
    POST_FILE_SAVE_GAP       = 4,
    POST_ID_PAD_X            = 4,
    POST_HDR_MAX_SEGS        = 16,
    POST_HDR_ID_EXTRA_W      = 8,
    POST_TEXT_PX_MIN         = 9,
    POST_TEXT_PX_MAX         = 44,
    POST_FILE_PX_MIN         = 8,
    POST_FILE_PX_MAX         = 38,
    POST_BL_PX_MIN           = 8,
    POST_BL_PX_MAX           = 38,
    POST_PAD_V_MIN           = 4,
    POST_PAD_H_MIN           = 7,
    POST_BQ_L_PREV_MIN       = 14,
    POST_BQ_L_MIN            = 18,
    POST_BQ_R_PREV_MIN       = 12,
    POST_BQ_R_MIN            = 14,
    POST_BQ_TOP_MIN          = 5,
    POST_BQ_BOT_MIN          = 4,
    POST_MEDIA_L_MIN         = 8,
    POST_MEDIA_GAP_MIN       = 12,
    POST_INNER_MIN_W         = 200,
    POST_CLOSE_PAD_MIN       = 14,
    POST_CLOSE_XW_MIN        = 12,
    POST_HDR_LINE0_MIN       = 120,
    POST_HDR_SEG_GAP_MIN     = 3,
    POST_FNAME_MAX_LEN       = 36,
    POST_FNAME_KEEP_DEF      = 26,
    POST_FNAME_WRAP_MIN      = 12,
    POST_FNAME_MIN_W         = 64,
    POST_FNAME_KEEP_START    = 24,
    POST_FNAME_KEEP_END      = 6,
    POST_EXP_MIN_W           = 280,
    POST_EXP_MAX_W_MIN       = 480,
    POST_EXP_VID_H_MIN       = 320,
    POST_EXP_IMG_H_MIN       = 420,
    POST_CTRL_H_MIN          = 16,
    POST_SIDE_COM_MIN_W      = 140,
    POST_BODY_MEDIA_PAD_R    = 8,
    POST_BODY_MEDIA_PAD_V    = 12,
    POST_BODY_STACK_PAD      = 6,
    POST_DELETED_COM_W       = 120,
    POST_EMBED_AVAIL_MIN_W   = 220,
    POST_EMBED_PAD_R         = 6,
    POST_INLINE_INDENT_MIN   = 10,
    POST_INLINE_CHILD_MIN_W  = 240,
    POST_INLINE_GAP          = 6,
    POST_CARD_MIN_W          = 260,
    POST_THUMB_PAD_Y         = 6,
    POST_THUMB_OUTLINE_A     = 120,
    POST_BADGE_BG_A          = 190,
    POST_COM_BOUNDS_PAD_X    = 4,
    POST_COM_BOUNDS_MIN_W    = 100,
    POST_COM_BOUNDS_PAD_H    = 4,
    POST_EXP_MSG_PAD_MIN     = 6,

    HOVER_MIN_W              = 300,
    HOVER_OFFSET_X_MIN       = 22,
    HOVER_OFFSET_Y_MIN       = 60,
    HOVER_FLIP_MARGIN_MIN    = 200,
    HOVER_MIN_H              = 40,
    HOVER_NF_PAD_W_MIN       = 12,
    HOVER_NF_PAD_H_MIN       = 10,
    HOVER_NF_TEXT_X_MIN      = 6,

    HOVER_MEDIA_GAP          = 20,
    HOVER_MEDIA_PAD_X        = 8,
    HOVER_MEDIA_MIN_W        = 220,
    HOVER_MEDIA_MIN_H        = 200,
    HOVER_MEDIA_PAD_V        = 16,
    HOVER_MEDIA_DISP_MIN     = 32,
    HOVER_MEDIA_CLAMP_X      = 6,
    HOVER_MEDIA_CLAMP_Y      = 8,
    HOVER_MEDIA_SHADOW_OFF   = 2,
    HOVER_MEDIA_SHADOW_A     = 60,
    HOVER_MEDIA_BG_HEX       = 0x0D0E10,
    HOVER_MEDIA_FG_HEX       = 0xE2E5E3,
    HOVER_MEDIA_LOAD_PAD_W   = 12,
    HOVER_MEDIA_LOAD_PAD_H   = 8,
    HOVER_MEDIA_TEXT_X_MIN   = 6,
    HOVER_MEDIA_HUD_BG_A     = 200,
    HOVER_MEDIA_HUD_PAD_MIN  = 4,
};

static const f32 kMuteEps               = 0.001f;
static const f32 kEmbedActionGap        = 8.0f;
static const f32 kEmbedPad              = 10.0f;
static const f32 kEmbedGapV             = 8.0f;
static const f32 kEmbedCtrlH            = 23.0f;
static const f32 kEmbedImgMaxW          = 760.0f;
static const f32 kEmbedImgMaxH          = 560.0f;
static const f32 kEmbedImgDefW          = 320.0f;
static const f32 kEmbedImgDefH          = 180.0f;
static const f32 kEmbedVidMaxH          = 480.0f;
static const f32 kEmbedYtCardW          = 460.0f;
static const f32 kEmbedYtPw             = 62.0f;
static const f32 kEmbedYtPh             = 40.0f;
static const f32 kEmbedXCardW           = 540.0f;
static const f32 kEmbedXHdrGap          = 6.0f;
static const f32 kEmbedXBodyGap         = 4.0f;
static const f32 kEmbedXMaxMh           = 380.0f;
static const f32 kEmbedXMediaGap        = 8.0f;
static const f32 kEmbedXPw              = 54.0f;
static const f32 kEmbedXPh              = 36.0f;

static const f32 kPostPrevZoomCap       = 1.15f;
static const f32 kPostCloseXw           = 18.0f;
static const f32 kPostCloseXOff         = 4.0f;
static const f32 kPostTextPx            = 13.3f;
static const f32 kPostFilePx            = 11.8f;
static const f32 kPostBlPx              = 12.2f;
static const f32 kPostPadV              = 5.5f;
static const f32 kPostPadH              = 10.0f;
static const f32 kPostBqLPrev           = 22.0f;
static const f32 kPostBqL               = 32.0f;
static const f32 kPostBqRPrev           = 18.0f;
static const f32 kPostBqR               = 26.0f;
static const f32 kPostBqTop             = 8.0f;
static const f32 kPostBqBot             = 5.5f;
static const f32 kPostMediaL            = 14.0f;
static const f32 kPostMediaGap          = 18.0f;
static const f32 kPostClosePadW         = 22.0f;
static const f32 kPostHdrSegGap         = 6.0f;
static const f32 kPostBlLeadGap         = 4.0f;
static const f32 kPostExpMaxW           = 960.0f;
static const f32 kPostExpVidH           = 580.0f;
static const f32 kPostExpImgH           = 820.0f;
static const f32 kPostCtrlH             = 28.0f;
static const f32 kPostInlineIndent      = 14.0f;
static const f32 kPostBadgePadX         = 4.0f;
static const f32 kPostBadgeOff          = 3.0f;
static const f32 kPostBadgePadH         = 3.0f;
static const f32 kPostExpMsgPad         = 12.0f;
static const f32 kHoverQuoteMaxW        = 880.0f;
static const f32 kHoverQuoteZoomCap     = 1.35f;
static const f32 kHoverOffsetX          = 45.0f;
static const f32 kHoverOffsetY          = 120.0f;
static const f32 kHoverFlipMargin       = 400.0f;
static const f32 kHoverNfPadW           = 24.0f;
static const f32 kHoverNfPadH           = 18.0f;
static const f32 kHoverNfTextX          = 12.0f;
static const f64 kHoverMediaHudSec      = 1.1;
static const f32 kHoverMediaLoadPadW    = 20.0f;
static const f32 kHoverMediaLoadPadH    = 12.0f;
static const f32 kHoverMediaTextX       = 10.0f;
static const f32 kHoverMediaVolPct      = 100.0f;
static const f32 kHoverMediaHudPad      = 8.0f;

/* ---- app/chan_popovers.c ---- */
void draw_popovers(ChanUi *ui, BrowserTab *tab, ChromeAnchors *ca);
void draw_hover_tooltip(ChanUi *ui);

static inline void chan_set_tooltip_below(ChanUi *ui, ChromeAnchors *ca, Rect r, Str tip) {
    AppState *app = ui->app;
    if (app->popover != POP_NONE || !tip.len) return;
    app->hover_tooltip.active = 1;
    app->hover_tooltip.anchor_x = r.x + r.w / 2;
    app->hover_tooltip.anchor_y = r.y + r.h;
    app->hover_tooltip.place_below = 1;
    cstr_copy(app->hover_tooltip.text, (isize)sizeof(app->hover_tooltip.text), tip);
    ca->hit_tooltip = 1;
}

static inline b32 app_cdn_video_blocked(AppState *app, const char *url) {
    enum { kSecPerMin = 60 };
    if (!url || !url[0] || os_video_is_cached(url) || !str_contains_nocase(str_from_cstr(url), STR(".4cdn.org"))) {
        return 0;
    }
    f64 now_s = app->last_time_sec > 0.0 ? app->last_time_sec : os_now_sec();
    f64 cdn_until = app_cdn_rate_limit_until(app);
    if (cdn_until <= now_s) return 0;
    i32 rem = (i32)(cdn_until - now_s);
    app_set_status(app, "CDN rate limited (HTTP 429) — cached media still works (retry in %dm %ds)",
                   rem / kSecPerMin, rem % kSecPerMin);
    return 1;
}
