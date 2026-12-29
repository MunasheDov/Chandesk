/*
 * Core Module: Navigation, Tab Lifecycle, Pre-Parsed Boundary HTTP Polling.
 * Pure C11, zero JSON, zero libc, zero OS headers.
 */

#include "base/base_prof.h"
#include "app/chan_internal.h"

enum {
    NAV_FILENAME_MAX    = 120,
    NAV_TITLE_CAP       = 192,
    NAV_THUMB_MIN_PX    = 72,
    NAV_INSTANCE_BASE   = 1000,
    NAV_BOARD_CAP       = 16,
    NAV_FRAME_ARENA_KB  = 256,
    NAV_BOARDS_ARENA_KB = 32,
    NAV_SEC_PER_MIN     = 60,
    NAV_SEC_PER_2MIN    = 120,
    NAV_SEC_PER_HOUR    = 3600,
    NAV_SEC_PER_2HOUR   = 7200,
    NAV_SEC_PER_DAY     = 86400,
    NAV_SEC_PER_2DAY    = 172800,
    NAV_DAYS_PER_MONTH  = 30,
    NAV_DAYS_PER_2MONTH = 60,
    NAV_DAYS_PER_YEAR   = 365,
    NAV_DAYS_PER_2YEAR  = 730,
    NAV_PREF_IMG_W      = 1920,
    NAV_PREF_IMG_H      = 1080,
    NAV_PREF_IMG_MAX    = 64,
};

static const f32 NAV_PCT_SCALE   = 100.0f;
static const f32 NAV_EPS_TINY    = 0.001f;
static const f64 NAV_BOARDS_CACHED_DEFER_SEC = 1.2;
static const f64 NAV_BOARDS_MIN_INTERVAL_SEC = 1.1;
static void app_schedule_page_catalog(AppState *app, const char *board);

void app_set_status(AppState *app, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    cstr_vfmt(app->status_msg, (isize)sizeof(app->status_msg), fmt, ap);
    va_end(ap);
}

void app_schedule_mem_trim(AppState *app, f64 delay_sec) {
    if (!app) return;
    f64 now = os_now_sec();
    if (app->last_time_sec > now) now = app->last_time_sec;
    f64 target = now + delay_sec;
    if (app->mem_trim_at_sec <= 0.0 || target < app->mem_trim_at_sec) {
        app->mem_trim_at_sec = target;
    }
}

void app_evict_unused_catalogs(AppState *app, f64 now_sec, f64 max_age_sec) {
    if (!app || app->catalog_count <= 0) return;
    i32 keep = 0;
    for (i32 i = 0; i < app->catalog_count; ++i) {
        CatalogData *cat = &app->catalogs[i];
        b32 in_use = 0;
        for (i32 t = 0; t < app->tab_count; ++t) {
            const HistoryEntry *e = tab_cur_entry_c(&app->tabs[t]);
            if (e && str_eq_nocase(str_from_cstr(e->board), str_from_cstr(cat->board))) {
                in_use = 1;
                break;
            }
        }
        b32 expired = (max_age_sec <= 0.0) ||
                      (cat->fetched_at > 0.0 && (now_sec - cat->fetched_at) >= max_age_sec);
        if (!in_use && expired) {
            arena_destroy(&cat->arena);
            mem_zero(cat, sizeof(*cat));
            continue;
        }
        if (keep != i) app->catalogs[keep] = *cat;
        keep++;
    }
    for (i32 i = keep; i < app->catalog_count; ++i) {
        mem_zero(&app->catalogs[i], sizeof(app->catalogs[i]));
    }
    app->catalog_count = keep;
}

void hover_media_stop(AppState *app) {
    b32 was_active = app->hover_media.active || app->hover_media.video.id != 0;
    if (app->hover_media.video.id != 0) {
        os_video_close(app->hover_media.video);
        app->hover_media.video.id = 0;
    }
    app->hover_media.active = 0;
    app->hover_media.media_hash = 0;
    app->hover_media.url[0] = 0;
    app->hover_media.has_audio = 0;
    app->hover_media.started_at = 0.0;
    app->hover_media.vid_ready = 0;
    app->hover_media.vid_w = 0;
    app->hover_media.vid_h = 0;
    app->hover_media.vid_pos = 0.0;
    if (was_active) app_schedule_mem_trim(app, app->tw.mem_trim_delay_sec);
}

void app_close_embed(AppState *app, BrowserTab *tab, EmbeddedLink *el) {
    if (!el || !el->used) return;
    u64 owner_tab_id = el->tab_id;
    if (el->vp.video.id != 0) os_video_close(el->vp.video);
    mem_zero(el, sizeof(*el));
    if (app && app->embed_count > 0) app->embed_count--;
    if (tab && tab->tab_id == owner_tab_id) tab->layout_gen++;
    else if (app && owner_tab_id != 0) {
        for (i32 i = 0; i < app->tab_count; ++i) {
            if (app->tabs[i].tab_id == owner_tab_id) {
                app->tabs[i].layout_gen++;
                break;
            }
        }
    } else if (tab) tab->layout_gen++;
}

void tab_collapse_all_embeds(AppState *app, BrowserTab *tab) {
    if (!app || !tab) return;
    for (i32 i = 0; app->embed_count > 0 && i < MAX_EMBEDDED_LINKS; ++i) {
        EmbeddedLink *el = &app->embeds[i];
        if (el->used && el->tab_id == tab->tab_id) {
            if (el->vp.video.id != 0) os_video_close(el->vp.video);
            mem_zero(el, sizeof(*el));
            if (app->embed_count > 0) app->embed_count--;
        }
    }
    tab->layout_gen++;
}

void tab_collapse_all_media(AppState *app, BrowserTab *tab) {
    if (!tab) return;
    for (i32 i = 0; tab->expanded_count > 0 && i < MAX_EXPANDED_MEDIA; ++i) {
        if (tab->expanded[i].used) {
            if (tab->expanded[i].vp.video.id != 0) os_video_close(tab->expanded[i].vp.video);
            mem_zero(&tab->expanded[i], sizeof(tab->expanded[i]));
        }
    }
    tab->expanded_count = 0;
    tab->images_expanded = 0;
    tab_collapse_all_embeds(app, tab);
    tab->layout_gen++;
    app_schedule_mem_trim(app, app->tw.mem_trim_delay_sec);
}

void app_close_popover(AppState *app, BrowserTab *tab, b32 commit) {
    if (!commit) {
        if (app->preview_kind == PREVIEW_THEME) app->theme_id = app->preview_orig_theme;
        else if (app->preview_kind == PREVIEW_SORT && tab) tab->sort_mode = app->preview_orig_sort;
        else if (app->preview_kind == PREVIEW_FONT) app_apply_font_family_live(app, app->preview_orig_font);
        else if (app->preview_kind == PREVIEW_FONT_RENDER) app_apply_font_render_live(app, app->preview_orig_font_render);
    }
    app->preview_kind = PREVIEW_NONE;
    app->popover = POP_NONE;
    app->settings_sub_open = SETTINGS_SUB_NONE;
    if (app->focus == FOCUS_BOARD_SEARCH || app->focus == FOCUS_UPDATER_URL ||
        app->focus == FOCUS_QUICK_BOARDS || app->focus == FOCUS_FONT_SEARCH) app->focus = FOCUS_NONE;
}

void app_toggle_popover(AppState *app, BrowserTab *tab, ActivePopover target) {
    if (app->popover == target) {
        app_close_popover(app, tab, 0);
        return;
    }
    app_close_popover(app, tab, 0);
    app->popover = target;
    if (target == POP_THEME) {
        app->preview_orig_theme = app->theme_id;
        app->preview_kind = PREVIEW_THEME;
    } else if (target == POP_SORT && tab) {
        app->preview_orig_sort = tab->sort_mode;
        app->preview_kind = PREVIEW_SORT;
    } else if (target == POP_BOARDS) {
        app->focus = FOCUS_BOARD_SEARCH;
        textbox_clear(&app->board_search_box);
        mem_zero(&app->board_pop_scroll, sizeof(app->board_pop_scroll));
        if (app->board_count == 0 && app->boards_req_id == 0) {
            app->boards_refresh_pending = 1;
            app->boards_refresh_at_sec = 0.0;
        }
    }
}

static void tab_apply_pending_scroll(BrowserTab *tab) {
    if (!tab || !tab->has_pending_restore_scroll) return;
    tab->scroll.cur_y = tab->pending_restore_scroll;
    tab->scroll.target_y = tab->pending_restore_scroll;
    tab->has_pending_restore_scroll = 0;
}

b32 chan_ctx_menu_if_rclick(AppState *app, const OS_Input *inp, Str copy_img_url, Str link_url,
                            Str save_url, Str filename, b32 can_copy_image, b32 is_gif,
                            b32 *out_opened_ctx, b32 *out_needs_redraw) {
    if (!inp->btn_pressed[OS_MBTN_RIGHT] || link_url.len <= 0) return 0;
    app_open_media_context_menu(app, inp->mouse_x, inp->mouse_y,
                                copy_img_url, link_url, save_url, filename,
                                can_copy_image, is_gif);
    if (out_opened_ctx) *out_opened_ctx = 1;
    if (out_needs_redraw) *out_needs_redraw = 1;
    return 1;
}

void app_open_media_context_menu(AppState *app, i32 x, i32 y, Str copy_img_url, Str link_url,
                                 Str save_url, Str filename, b32 can_copy_image, b32 is_gif) {
    app_close_popover(app, app_cur_tab(app), 0);
    hover_media_stop(app);
    app->hover_quote.active = 0;
    mem_zero(&app->ctx_menu, sizeof(app->ctx_menu));
    app->ctx_menu.x = x;
    app->ctx_menu.y = y;
    app->ctx_menu.kind = CTX_KIND_MEDIA;
    cstr_copy(app->ctx_menu.copy_img_url, (isize)sizeof(app->ctx_menu.copy_img_url),
              copy_img_url.len > 0 ? copy_img_url : link_url);
    cstr_copy(app->ctx_menu.link_url, (isize)sizeof(app->ctx_menu.link_url), link_url);
    cstr_copy(app->ctx_menu.save_url, (isize)sizeof(app->ctx_menu.save_url),
              save_url.len > 0 ? save_url : link_url);
    if (filename.len > 0) {
        cstr_copy(app->ctx_menu.filename, (isize)sizeof(app->ctx_menu.filename), filename);
    } else {
        Str su = save_url.len > 0 ? save_url : link_url;
        isize pe = su.len;
        for (isize i = 0; i < su.len; ++i) {
            if (su.data[i] == '?' || su.data[i] == '#') {
                pe = i;
                break;
            }
        }
        isize ls = 0;
        for (isize i = 0; i < pe; ++i) {
            if (su.data[i] == '/') ls = i + 1;
        }
        Str base = str_slice(su, ls, pe);
        if (base.len > 0 && base.len <= NAV_FILENAME_MAX) {
            cstr_copy(app->ctx_menu.filename, (isize)sizeof(app->ctx_menu.filename), base);
        } else {
            cstr_copy(app->ctx_menu.filename, (isize)sizeof(app->ctx_menu.filename), STR("chandesk_media.bin"));
        }
    }
    app->ctx_menu.can_copy_image = can_copy_image;
    app->ctx_menu.is_gif = is_gif;
    app->popover = POP_CONTEXT;
}

void app_open_thread_context_menu(AppState *app, i32 x, i32 y, const char *board, i64 thread_no,
                                  Str copy_img_url, Str save_url, Str filename,
                                  b32 can_copy_image, b32 is_gif) {
    app_close_popover(app, app_cur_tab(app), 0);
    hover_media_stop(app);
    app->hover_quote.active = 0;
    mem_zero(&app->ctx_menu, sizeof(app->ctx_menu));
    app->ctx_menu.x = x;
    app->ctx_menu.y = y;
    app->ctx_menu.kind = CTX_KIND_THREAD;
    if (board) cstr_copy_cstr(app->ctx_menu.thread_board, (isize)sizeof(app->ctx_menu.thread_board), board);
    app->ctx_menu.thread_no = thread_no;
    cstr_fmt(app->ctx_menu.link_url, (isize)sizeof(app->ctx_menu.link_url),
             "https://boards.4chan.org/%s/thread/%lld", board ? board : "", thread_no);
    if (copy_img_url.len > 0) {
        cstr_copy(app->ctx_menu.copy_img_url, (isize)sizeof(app->ctx_menu.copy_img_url), copy_img_url);
    }
    if (save_url.len > 0) {
        cstr_copy(app->ctx_menu.save_url, (isize)sizeof(app->ctx_menu.save_url), save_url);
    }
    if (filename.len > 0) {
        cstr_copy(app->ctx_menu.filename, (isize)sizeof(app->ctx_menu.filename), filename);
    }
    app->ctx_menu.can_copy_image = can_copy_image;
    app->ctx_menu.is_gif = is_gif;
    app->popover = POP_CONTEXT;
}

void app_open_link_context_menu(AppState *app, i32 x, i32 y, Str link_url, const char *board,
                                i64 thread_no, i64 post_no, b32 can_open_new_tab, b32 is_post_link) {
    if (link_url.len <= 0) return;
    app_close_popover(app, app_cur_tab(app), 0);
    hover_media_stop(app);
    app->hover_quote.active = 0;
    mem_zero(&app->ctx_menu, sizeof(app->ctx_menu));
    app->ctx_menu.x = x;
    app->ctx_menu.y = y;
    app->ctx_menu.kind = CTX_KIND_LINK;
    cstr_copy(app->ctx_menu.link_url, (isize)sizeof(app->ctx_menu.link_url), link_url);
    if (board && board[0]) cstr_copy_cstr(app->ctx_menu.thread_board, (isize)sizeof(app->ctx_menu.thread_board), board);
    app->ctx_menu.thread_no = thread_no;
    app->ctx_menu.post_no = post_no;
    app->ctx_menu.can_open_new_tab = can_open_new_tab;
    app->ctx_menu.is_post_link = is_post_link;
    app->popover = POP_CONTEXT;
}

void app_open_addr_context_menu(AppState *app, i32 x, i32 y) {
    app_close_popover(app, app_cur_tab(app), 0);
    hover_media_stop(app);
    app->hover_quote.active = 0;
    mem_zero(&app->ctx_menu, sizeof(app->ctx_menu));
    app->ctx_menu.x = x;
    app->ctx_menu.y = y;
    app->ctx_menu.kind = CTX_KIND_ADDR;
    app->popover = POP_CONTEXT;
}

b32 chan_post_link_ctx_if_rclick(AppState *app, const BrowserTab *tab, const OS_Input *inp,
                                 i64 post_no, b32 can_new_tab, b32 *out_opened_ctx, b32 *out_needs_redraw) {
    if (!inp->btn_pressed[OS_MBTN_RIGHT] || !tab || !tab->has_thread || post_no <= 0) return 0;
    char url[EMBED_URL_CAP];
    cstr_fmt(url, (isize)sizeof(url), "https://boards.4chan.org/%s/thread/%lld#p%lld",
             tab->thread.board, tab->thread.op_no, post_no);
    app_open_link_context_menu(app, inp->mouse_x, inp->mouse_y, str_from_cstr(url),
                               tab->thread.board, tab->thread.op_no, post_no, can_new_tab, 1);
    if (out_opened_ctx) *out_opened_ctx = 1;
    if (out_needs_redraw) *out_needs_redraw = 1;
    return 1;
}

b32 chan_tok_link_ctx_if_rclick(AppState *app, const OS_Input *inp, const CommentToken *tok,
                                b32 *out_opened_ctx, b32 *out_needs_redraw) {
    if (!inp->btn_pressed[OS_MBTN_RIGHT] || !tok) return 0;
    if (tok->kind == TOK_CROSSLINK && tok->target_board.len > 0) {
        char bc[NAV_BOARD_CAP];
        cstr_copy(bc, (isize)sizeof(bc), tok->target_board);
        char url[EMBED_URL_CAP];
        if (tok->target_thread > 0 && tok->target_no > 0 && tok->target_no != tok->target_thread) {
            cstr_fmt(url, (isize)sizeof(url), "https://boards.4chan.org/%s/thread/%lld#p%lld",
                     bc, tok->target_thread, tok->target_no);
        } else if (tok->target_thread > 0) {
            cstr_fmt(url, (isize)sizeof(url), "https://boards.4chan.org/%s/thread/%lld", bc, tok->target_thread);
        } else {
            cstr_fmt(url, (isize)sizeof(url), "https://boards.4chan.org/%s/catalog", bc);
        }
        app_open_link_context_menu(app, inp->mouse_x, inp->mouse_y, str_from_cstr(url),
                                   bc, tok->target_thread, tok->target_no, 1, tok->target_no > 0);
    } else if (tok->kind == TOK_URL && tok->url.len > 0) {
        Str cb = STR_EMPTY;
        i64 cth = 0;
        i64 cpo = 0;
        b32 is_4c = parse_4chan_ref(tok->url, 0, &cb, &cth, &cpo) && cb.len > 0;
        char bc[NAV_BOARD_CAP] = {0};
        if (is_4c) cstr_copy(bc, (isize)sizeof(bc), cb);
        app_open_link_context_menu(app, inp->mouse_x, inp->mouse_y, tok->url, bc, cth, cpo, is_4c, 0);
    } else {
        return 0;
    }
    if (out_opened_ctx) *out_opened_ctx = 1;
    if (out_needs_redraw) *out_needs_redraw = 1;
    return 1;
}

void tab_clear_thread_state(AppState *app, BrowserTab *tab) {
    tab_collapse_all_media(app, tab);
    mem_zero(tab->inlines, sizeof(tab->inlines));
    tab->inline_count = 0;
    tab->spoiler_count = 0;
    tab->highlighted_post_no = 0;
    tab->pending_scroll_media_inst = 0;
    tab->pending_scroll_embed_tok = IDX_NONE;
    tab->error_msg[0] = 0;
    tab->next_auto_refresh_t = 0.0;
    tab->read_post_count = 0;
    tab->is_dead = 0;
    tab->images_expanded = 0;
    tab->prefetch_images = 0;
    tab->has_filter_saved_scroll = 0;
    tab->filter_saved_scroll_y = 0.0f;
    tab->find_match_idx = 0;
    tab->find_match_count = 0;
    tab->pending_find_action = FIND_ACT_NONE;
    if (tab->has_thread) {
        arena_destroy(&tab->thread.arena);
        mem_zero(&tab->thread, sizeof(tab->thread));
        tab->has_thread = 0;
    }
    tab->layout_gen++;
}

void tab_destroy(AppState *app, BrowserTab *tab) {
    tab_clear_thread_state(app, tab);
    os_mem_free(tab->post_heights);
    os_mem_free(tab->post_widths);
    tab->post_heights = 0;
    tab->post_widths = 0;
    tab->post_heights_cap = 0;
    mem_zero(tab, sizeof(*tab));
}

void app_format_entry_url(const HistoryEntry *e, char *dst, isize cap) {
    if (!dst || cap <= 0) return;
    dst[0] = 0;
    if (!e || !e->board[0]) return;
    if (e->kind == VIEW_THREAD && e->thread_no > 0) {
        cstr_fmt(dst, cap, "https://boards.4chan.org/%s/thread/%lld", e->board, e->thread_no);
    } else {
        cstr_fmt(dst, cap, "https://boards.4chan.org/%s/catalog", e->board);
    }
}

void app_sync_address_bar(AppState *app) {
    if (!app) return;
    const BrowserTab *tab = app_cur_tab(app);
    const HistoryEntry *e = tab_cur_entry_c(tab);
    char url[EMBED_URL_CAP];
    app_format_entry_url(e, url, (isize)sizeof(url));
    if (e && e->kind == VIEW_CATALOG && tab) {
        Str fq = str_trim(textbox_str(&tab->filter_box));
        if (fq.len > 0) cstr_fmt(url, (isize)sizeof(url), "https://boards.4chan.org/%s/catalog#s=%.*s", e->board, (i32)fq.len, fq.cdata);
    }
    textbox_set(&app->jump_box, str_from_cstr(url));
    app->jump_box.cursor = 0;
    app->jump_box.scroll_x = 0;
}

void app_sync_window_title(AppState *app) {
    const BrowserTab *tab = app_cur_tab(app);
    const HistoryEntry *e = tab_cur_entry_c(tab);
    if (app->focus != FOCUS_JUMP) app_sync_address_bar(app);
    if (!e) {
        os_set_window_title("ChanDesk");
        return;
    }
    char title[NAV_TITLE_CAP];
    if (e->kind == VIEW_CATALOG) {
        cstr_fmt(title, (isize)sizeof(title), "ChanDesk — /%s/", e->board);
    } else if (e->title[0]) {
        cstr_fmt(title, (isize)sizeof(title), "ChanDesk — /%s/ #%lld — %s", e->board, e->thread_no, e->title);
    } else {
        cstr_fmt(title, (isize)sizeof(title), "ChanDesk — /%s/ #%lld", e->board, e->thread_no);
    }
    os_set_window_title(title);
}

void tab_fetch_current(AppState *app, i32 tab_idx, b32 force) {
    if (tab_idx < 0 || tab_idx >= app->tab_count) return;
    BrowserTab *tab = &app->tabs[tab_idx];
    HistoryEntry *e = tab_cur_entry(tab);
    if (!e) return;
    tab->fetch_state = TAB_FETCH_IDLE;

    char url[URL_CAP];
    if (e->kind == VIEW_CATALOG) {
        CatalogData *cached = app_find_catalog(app, e->board);
        if (!force && cached && cached->thread_count > 0 && cached->fetched_at > 0.0 &&
            (os_now_sec() - cached->fetched_at) < app->tw.catalog_ttl_sec) {
            tab->fetch_state = TAB_FETCH_IDLE;
            tab_apply_pending_scroll(tab);
            chan_prefetch_catalog_thumbs(cached, i32_max(NAV_THUMB_MIN_PX, (i32)(app->tw.catalog_thumb_max * app->zoom)), app->tw.catalog_prefetch_n);
            app_set_status(app, "/%s/ (%lld threads, cached)", e->board, (i64)cached->thread_count);
            return;
        }
        /* Stale-while-revalidate: populate from disk cache immediately so Frame 0 has zero blank wait! */
        CatalogData *cat_for_ims = cached;
        if (!cached || cached->thread_count == 0) {
            CatalogData disk_cat = {0};
            char disk_lm[LM_CAP] = {0};
            PROF_BEGIN("load_cached_catalog");
            b32 got_disk = chan_load_cached_catalog(e->board, &disk_cat, disk_lm);
            PROF_END();
            if (got_disk) {
                CatalogData *slot = app_alloc_catalog_slot(app, e->board);
                *slot = disk_cat;
                cat_for_ims = slot;
                tab_apply_pending_scroll(tab);
                PROF_BEGIN("prefetch_cached_thumbs");
                chan_prefetch_catalog_thumbs(slot, i32_max(NAV_THUMB_MIN_PX, (i32)(app->tw.catalog_thumb_max * app->zoom)), app->tw.catalog_prefetch_n);
                PROF_END();
            }
        }
        const char *ims = (!force && cat_for_ims && cat_for_ims->last_modified[0])
                              ? cat_for_ims->last_modified
                              : 0;
        cstr_fmt(url, (isize)sizeof(url), "https://a.4cdn.org/%s/catalog.json", e->board);
        u64 req_id = chan_http_fetch_async(CHAN_HTTP_CATALOG, url, ims, e->board, 0, tab_idx);
        if (req_id != 0) {
            tab->fetch_state = TAB_FETCH_LOADING;
            tab->error_msg[0] = 0;
            tab->pending_req_id = req_id;
            app->last_api_req_t = os_now_sec();
            if (tab_idx == app->active_tab) app_set_status(app, "Loading /%s/ catalog…", e->board);
        }
    } else {
        app_schedule_page_catalog(app, e->board);
        if (!tab->has_thread) {
            f64 now_s = os_now_sec();
            if (app->last_time_sec > now_s) now_s = app->last_time_sec;
            for (i32 pi = 0; pi < MAX_PREF_THREADS; ++pi) {
                PrefThreadSlot *ps = &app->pref_threads[pi];
                if (ps->state == PREF_SLOT_READY && ps->thread_no == e->thread_no &&
                    ps->thread.post_count > 0 &&
                    (now_s - ps->fetched_at) < app->tw.pref_thread_ttl_sec &&
                    str_eq_nocase(str_from_cstr(ps->board), str_from_cstr(e->board))) {
                    if (tab->has_thread) arena_destroy(&tab->thread.arena);
                    tab->thread = ps->thread;
                    mem_zero(ps, sizeof(*ps));
                    tab->has_thread = 1;
                    tab->fetch_state = TAB_FETCH_IDLE;
                    tab->error_msg[0] = 0;
                    app_apply_thread_read_mark(app, tab, e->board, e->thread_no);
                    tab->is_dead = (tab->thread.post_count > 0 && tab->thread.posts[0].archived) ? 1 : 0;
                    tab->next_auto_refresh_t = tab->is_dead ? 0.0 : (now_s + tab_auto_refresh_interval(app, tab_idx));
                    tab->layout_gen++;
                    if (tab->thread.post_count > 0 && tab->thread.posts[0].sub.len > 0) {
                        cstr_copy(e->title, (isize)sizeof(e->title), tab->thread.posts[0].sub);
                        if (tab_idx == app->active_tab) app_sync_window_title(app);
                    }
                    chan_prefetch_thread_thumbs(&tab->thread,
                                                i32_max(NAV_THUMB_MIN_PX, (i32)(app->tw.post_op_thumb_max * app->zoom)),
                                                i32_max(NAV_THUMB_MIN_PX, (i32)(app->tw.post_thumb_max * app->zoom)),
                                                CHAN_THREAD_THUMB_PREFETCH_N);
                    app_set_status(app, "Loaded /%s/ #%lld (%lld posts, prefetched)",
                                   e->board, e->thread_no, (i64)tab->thread.post_count);
                    return;
                }
            }
        }
        cstr_fmt(url, (isize)sizeof(url), "https://a.4cdn.org/%s/thread/%lld.json", e->board, e->thread_no);
        const char *ims = (!force && tab->has_thread && tab->thread.op_no == e->thread_no && tab->thread.last_modified[0])
                              ? tab->thread.last_modified
                              : 0;
        u64 req_id = chan_http_fetch_async(CHAN_HTTP_THREAD, url, ims, e->board, e->thread_no, tab_idx);
        if (req_id != 0) {
            tab->fetch_state = TAB_FETCH_LOADING;
            tab->error_msg[0] = 0;
            tab->pending_req_id = req_id;
            app->last_api_req_t = os_now_sec();
            if (tab_idx == app->active_tab) app_set_status(app, "Loading /%s/ #%lld…", e->board, e->thread_no);
        }
    }
}

static void tab_push_history(AppState *app, i32 tab_idx, HistoryEntry entry, b32 force_fetch) {
    if (tab_idx < 0 || tab_idx >= app->tab_count) return;
    BrowserTab *tab = &app->tabs[tab_idx];
    HistoryEntry *cur = tab_cur_entry(tab);
    if (cur && tab_can_save_scroll(tab)) cur->scroll_y = tab->scroll.cur_y;
    if (tab->history_idx + 1 < tab->history_len) {
        tab->history_len = tab->history_idx + 1;
    }
    if (tab->history_len >= MAX_HISTORY) {
        mem_move(&tab->history[0], &tab->history[1], sizeof(HistoryEntry) * (MAX_HISTORY - 1));
        tab->history_len = MAX_HISTORY - 1;
    }
    tab->history[tab->history_len] = entry;
    tab->history_idx = tab->history_len;
    tab->history_len++;

    tab_clear_thread_state(app, tab);
    textbox_clear(&tab->filter_box);
    mem_zero(&tab->scroll, sizeof(tab->scroll));
    tab->pending_scroll_post = entry.scroll_to_post;
    tab->has_pending_restore_scroll = 0;
    tab->fetch_state = TAB_FETCH_IDLE;
    hover_media_stop(app);
    app->hover_quote.active = 0;
    chan_image_bump_view_gen();
    tab_fetch_current(app, tab_idx, force_fetch);
    if (tab_idx == app->active_tab) app_sync_window_title(app);
    app_mark_session_dirty(app, 0.5);
}

void tab_navigate_catalog(AppState *app, i32 tab_idx, const char *board, b32 force) {
    if (tab_idx < 0 || tab_idx >= app->tab_count) return;
    BrowserTab *tab = &app->tabs[tab_idx];
    HistoryEntry *cur = tab_cur_entry(tab);
    if (cur && cur->kind == VIEW_CATALOG && str_eq_nocase(str_from_cstr(cur->board), str_from_cstr(board))) {
        tab_fetch_current(app, tab_idx, force);
        return;
    }
    HistoryEntry e = {0};
    e.kind = VIEW_CATALOG;
    cstr_fmt(e.board, (isize)sizeof(e.board), "%s", board);
    tab_push_history(app, tab_idx, e, force);
}

void tab_navigate_thread(AppState *app, i32 tab_idx, const char *board, i64 thread_no,
                         Str title, i64 scroll_to_post) {
    if (tab_idx < 0 || tab_idx >= app->tab_count || thread_no <= 0) return;
    BrowserTab *tab = &app->tabs[tab_idx];
    HistoryEntry *cur = tab_cur_entry(tab);
    if (cur && cur->kind == VIEW_THREAD && cur->thread_no == thread_no &&
        str_eq_nocase(str_from_cstr(cur->board), str_from_cstr(board))) {
        if (scroll_to_post > 0) tab->pending_scroll_post = scroll_to_post;
        return;
    }
    HistoryEntry e = {0};
    e.kind = VIEW_THREAD;
    cstr_fmt(e.board, (isize)sizeof(e.board), "%s", board);
    e.thread_no = thread_no;
    e.scroll_to_post = scroll_to_post;
    if (title.len > 0) cstr_copy(e.title, (isize)sizeof(e.title), title);
    else cstr_fmt(e.title, (isize)sizeof(e.title), "#%lld", thread_no);
    tab_push_history(app, tab_idx, e, 1);
}

#include "app/chan_nav_tabs.h"

void app_history_step(AppState *app, i32 delta) {
    BrowserTab *tab = app_cur_tab(app);
    if (!tab) return;
    i32 next_idx = tab->history_idx + delta;
    if (next_idx < 0 || next_idx >= tab->history_len) return;
    HistoryEntry *cur = tab_cur_entry(tab);
    if (cur && tab_can_save_scroll(tab)) cur->scroll_y = tab->scroll.cur_y;
    tab->history_idx = next_idx;
    tab_clear_thread_state(app, tab);
    textbox_clear(&tab->filter_box);
    HistoryEntry *dst = tab_cur_entry(tab);
    mem_zero(&tab->scroll, sizeof(tab->scroll));
    tab->pending_restore_scroll = dst ? dst->scroll_y : 0.0f;
    tab->has_pending_restore_scroll = 1;
    hover_media_stop(app);
    app->hover_quote.active = 0;
    tab_fetch_current(app, app->active_tab, 0);
    app_sync_window_title(app);
    app_mark_session_dirty(app, 0.5);
}

void app_go_back(AppState *app) { app_history_step(app, -1); }
void app_go_forward(AppState *app) { app_history_step(app, +1); }

void app_set_zoom(AppState *app, f32 z) {
    f32 clamped = f32_clamp(app->tw.zoom_min, f32_floor(z * NAV_PCT_SCALE + 0.5f) / NAV_PCT_SCALE, app->tw.zoom_max);
    if (f32_abs(clamped - app->zoom) < NAV_EPS_TINY) return;
    f32 ratio = (app->zoom > NAV_EPS_TINY) ? (clamped / app->zoom) : 1.0f;
    app->zoom = clamped;
    app_mark_session_dirty(app, 0.5);
    app->hover_quote.active = 0;
    for (i32 i = 0; i < app->tab_count; ++i) {
        app->tabs[i].scroll.cur_y    *= ratio;
        app->tabs[i].scroll.target_y *= ratio;
        app->tabs[i].layout_gen++;
    }
    app_set_status(app, "Zoom: %d%%", (i32)(clamped * NAV_PCT_SCALE + 0.5f));
}

void app_set_volume(AppState *app, f32 vol) {
    app->volume = f32_clamp(0.0f, f32_floor(vol * NAV_PCT_SCALE + 0.5f) / NAV_PCT_SCALE, 1.0f);
    app_mark_session_dirty(app, 0.5);
    b32 is_muted = (app->volume <= NAV_EPS_TINY);
    if (app->hover_media.video.id != 0) {
        os_video_set_volume(app->hover_media.video, app->volume, is_muted);
    }
    for (i32 t = 0; t < app->tab_count; ++t) {
        for (i32 i = 0; i < MAX_EXPANDED_MEDIA; ++i) {
            ExpandedMedia *em = &app->tabs[t].expanded[i];
            if (em->used && em->vp.video.id != 0) {
                em->vp.muted = is_muted;
                os_video_set_volume(em->vp.video, app->volume, em->vp.muted || em->vp.scrub_state == VSCRUB_DRAGGING);
            }
        }
    }
    for (i32 i = 0; i < MAX_EMBEDDED_LINKS; ++i) {
        EmbeddedLink *el = &app->embeds[i];
        if (el->used && el->vp.video.id != 0) {
            el->vp.muted = is_muted;
            os_video_set_volume(el->vp.video, app->volume, el->vp.muted || el->vp.scrub_state == VSCRUB_DRAGGING);
        }
    }
}

void app_init(AppState *app) {
    mem_zero(app, sizeof(*app));
    app->dragging_tab_idx = IDX_NONE;
    app->drag_tab_target_idx = IDX_NONE;
    app->frame = arena_create(KB(NAV_FRAME_ARENA_KB));
    PROF_BEGIN("app_load_config");
    b32 restored = app_load_config(app);
    PROF_END();
    (void)os_font_set_family(app->font_family);
    cstr_copy_cstr(app->updater.current_version, (isize)sizeof(app->updater.current_version), CHAN_VERSION_STR);
    cstr_copy_cstr(app->updater_url_box.buf, (isize)sizeof(app->updater_url_box.buf), app->update_url);
    app->updater_url_box.len = cstr_len(app->updater_url_box.buf);
    app->updater_url_box.cursor = app->updater_url_box.len;
    app->rss_mb = os_rss_mb();
    app->last_rss_check_t = os_now_sec();
    app->last_time_sec = os_now_sec();

    /* Hydrate boards list immediately from disk cache so Frame 0 has full board titles */
    PROF_BEGIN("load_cached_boards");
    Arena bc_arena = arena_create(KB(NAV_BOARDS_ARENA_KB));
    Board *bc_boards = 0;
    i64 boards_age = 0;
    isize bc_count = chan_load_cached_boards(&bc_arena, &bc_boards, &boards_age);
    PROF_END();
    if (bc_count > 0) {
        app->boards_arena = bc_arena;
        app->boards = bc_boards;
        app->board_count = bc_count;
    } else {
        arena_destroy(&bc_arena);
    }

    app->prune_at_sec = app->last_time_sec + app->tw.cache_prune_delay_sec;
    app->prune_done = 0;

    if (bc_count > 0 && boards_age >= 0 && (f64)boards_age < app->tw.boards_ttl_sec) {
        /* 24-hour TTL hit: skip startup boards.json request completely */
    } else if (bc_count > 0) {
        app->boards_refresh_pending = 1;
        app->boards_refresh_at_sec = app->last_time_sec + NAV_BOARDS_CACHED_DEFER_SEC;
    } else {
        app->boards_refresh_pending = 1;
        app->boards_refresh_at_sec = app->last_time_sec + app->tw.boards_defer_sec;
    }

    if (restored && app->tab_count > 0) {
        tab_fetch_current(app, app->active_tab, 0);
        app_sync_window_title(app);
    } else {
        app_create_tab(app, VIEW_CATALOG, app->initial_board, 0, STR_EMPTY, 0, 1, 0);
    }
}

void app_shutdown(AppState *app) {
    app_save_config(app);
    hover_media_stop(app);
    for (i32 i = 0; i < app->tab_count; ++i) tab_destroy(app, &app->tabs[i]);
    for (i32 i = 0; i < app->catalog_count; ++i) arena_destroy(&app->catalogs[i].arena);
    for (i32 i = 0; i < MAX_PREF_THREADS; ++i) arena_destroy(&app->pref_threads[i].thread.arena);
    arena_destroy(&app->font_list_arena);
    arena_destroy(&app->boards_arena);
    arena_destroy(&app->frame);
    img_scale_cache_shutdown(&app->img_scale_cache);
    ram_treemap_shutdown(app);
}

static BrowserTab *app_find_tab_by_req(AppState *app, u64 req_id, i32 fallback_idx, i32 *out_idx) {
    for (i32 i = 0; i < app->tab_count; ++i) {
        if (app->tabs[i].used && app->tabs[i].pending_req_id == req_id) {
            if (out_idx) *out_idx = i;
            return &app->tabs[i];
        }
    }
    if (fallback_idx >= 0 && fallback_idx < app->tab_count && app->tabs[fallback_idx].used) {
        if (out_idx) *out_idx = fallback_idx;
        return &app->tabs[fallback_idx];
    }
    if (out_idx) *out_idx = -1;
    return 0;
}

static BrowserTab *app_find_tab_by_id(AppState *app, u64 tab_id) {
    for (i32 i = 0; i < app->tab_count; ++i) {
        if (app->tabs[i].used && app->tabs[i].tab_id == tab_id) return &app->tabs[i];
    }
    return 0;
}

b32 app_poll_http(AppState *app, f64 now_sec) {
    b32 any = 0;
    ArenaTemp scratch = scratch_begin(0, 0);
    ChanHttpResult *res = arena_new(scratch.arena, ChanHttpResult);
    while (res && chan_http_poll_result(res)) {
        any = 1;
        if (res->kind == CHAN_HTTP_BOARDS) {
            if (res->req_id == app->boards_req_id) app->boards_req_id = 0;
            if (res->status_code == HTTP_OK && res->parsed_ok) {
                arena_destroy(&app->boards_arena);
                app->boards_arena = res->boards_arena;
                app->boards       = res->boards;
                app->board_count  = res->board_count;
                mem_zero(&res->boards_arena, sizeof(res->boards_arena));
                res->boards       = 0;
                res->board_count  = 0;
            }
        } else if (res->kind == CHAN_HTTP_CATALOG) {
            i32 matched_idx = -1;
            BrowserTab *tab = app_find_tab_by_req(app, res->req_id, res->tab_index, &matched_idx);
            if (res->not_modified) {
                CatalogData *slot = app_find_catalog(app, res->board);
                if (slot) {
                    slot->fetched_at = now_sec;
                    app_set_status(app, "/%s/ (%lld threads, up to date)", slot->board, (i64)slot->thread_count);
                }
                tab_apply_pending_scroll(tab);
            } else if (res->status_code == HTTP_OK && res->parsed_ok) {
                CatalogData *slot = app_alloc_catalog_slot(app, res->board);
                *slot = res->catalog;
                mem_zero(&res->catalog, sizeof(res->catalog));
                slot->fetched_at = now_sec;
                app_set_status(app, "Loaded /%s/ (%lld threads)", slot->board, (i64)slot->thread_count);
                tab_apply_pending_scroll(tab);
            } else if (tab && tab->pending_req_id == res->req_id) {
                if (res->status_code == HTTP_OK && !res->parsed_ok) {
                    cstr_fmt(tab->error_msg, (isize)sizeof(tab->error_msg), "Failed to parse /%s/ catalog", res->board);
                } else {
                    cstr_fmt(tab->error_msg, (isize)sizeof(tab->error_msg), "Catalog error: %.105s", res->error);
                }
                app_set_status(app, "/%s/: %s", res->board, tab->error_msg);
            }
            if (tab && tab->pending_req_id == res->req_id) tab->fetch_state = TAB_FETCH_IDLE;
        } else if (res->kind == CHAN_HTTP_PREFETCH_CATALOG) {
            if (res->not_modified) {
                CatalogData *slot = app_find_catalog(app, res->board);
                if (slot) slot->fetched_at = now_sec;
            } else if (res->status_code == HTTP_OK && res->parsed_ok) {
                CatalogData *slot = app_alloc_catalog_slot(app, res->board);
                *slot = res->catalog;
                mem_zero(&res->catalog, sizeof(res->catalog));
                slot->fetched_at = now_sec;
            }
        } else if (res->kind == CHAN_HTTP_PREFETCH_THREAD) {
            app_store_pref_thread_result(app, res, now_sec);
        } else if (res->kind == CHAN_HTTP_THREAD) {
            i32 matched_idx = -1;
            BrowserTab *tab = app_find_tab_by_req(app, res->req_id, res->tab_index, &matched_idx);
            if (tab && tab->pending_req_id == res->req_id) {
                tab->fetch_state = TAB_FETCH_IDLE;
                if (res->not_modified) {
                    tab->next_auto_refresh_t = tab->is_dead ? 0.0 : (now_sec + tab_auto_refresh_interval(app, matched_idx));
                    if (matched_idx == app->active_tab) {
                        app_set_status(app, "/%s/ #%lld: No new replies", res->board, res->thread_no);
                    }
                } else if (res->status_code == HTTP_OK && res->parsed_ok) {
                    i32 prev_count = tab->has_thread ? (i32)tab->thread.post_count : 0;
                    i32 new_count = (i32)res->thread.post_count;
                    if (prev_count > 0 && tab->read_post_count > new_count) {
                        tab->read_post_count = new_count;
                    }
                    if (prev_count > 0 && tab->read_post_count > 0 && tab->read_post_count < new_count) {
                        res->thread.unread_from_idx = tab->read_post_count;
                    }
                    if (tab->has_thread) arena_destroy(&tab->thread.arena);
                    tab->thread = res->thread;
                    mem_zero(&res->thread, sizeof(res->thread));
                    cstr_fmt(tab->thread.last_modified, (isize)sizeof(tab->thread.last_modified), "%s", res->last_modified);
                    tab->has_thread = 1;
                    if (prev_count == 0) {
                        app_apply_thread_read_mark(app, tab, res->board, res->thread_no);
                    }
                    tab->layout_gen++;

                    tab->is_dead = (tab->thread.post_count > 0 && tab->thread.posts[0].archived) ? 1 : 0;
                    tab->next_auto_refresh_t = tab->is_dead ? 0.0 : (now_sec + tab_auto_refresh_interval(app, matched_idx));

                    HistoryEntry *e = tab_cur_entry(tab);
                    if (e) {
                        if (tab->thread.post_count > 0 && tab->thread.posts[0].sub.len > 0) {
                            cstr_copy(e->title, (isize)sizeof(e->title), tab->thread.posts[0].sub);
                            if (matched_idx == app->active_tab) app_sync_window_title(app);
                        }
                    }
                    if (prev_count > 0 && tab->thread.post_count > prev_count) {
                        i32 added = (i32)(tab->thread.post_count - prev_count);
                        app_set_status(app, "/%s/ #%lld: +%lld new replies",
                                       res->board, res->thread_no, (i64)added);
                    } else if (matched_idx == app->active_tab || prev_count == 0) {
                        app_set_status(app, "Loaded /%s/ #%lld (%lld posts)",
                                       res->board, res->thread_no, (i64)tab->thread.post_count);
                    }
                    tab_apply_pending_scroll(tab);
                    if (tab->prefetch_images) {
                        chan_prefetch_thread_images(&tab->thread, NAV_PREF_IMG_W, NAV_PREF_IMG_H, NAV_PREF_IMG_MAX);
                    }
                    if (tab->images_expanded) tab_expand_all_images(app, tab);
                } else if (res->status_code == HTTP_OK && !res->parsed_ok) {
                    if (!tab->is_dead) {
                        tab->next_auto_refresh_t = now_sec + tab_auto_refresh_interval(app, matched_idx);
                    }
                    cstr_copy(tab->error_msg, (isize)sizeof(tab->error_msg), STR("Failed to parse thread data"));
                    app_set_status(app, "/%s/ #%lld: %s", res->board, res->thread_no, tab->error_msg);
                } else {
                    if (res->status_code == HTTP_NOT_FOUND) {
                        cstr_copy(tab->error_msg, (isize)sizeof(tab->error_msg), STR("404 — Thread pruned / archived"));
                        tab->is_dead = 1;
                        tab->next_auto_refresh_t = 0.0;
                    } else {
                        if (!tab->is_dead) {
                            tab->next_auto_refresh_t = now_sec + tab_auto_refresh_interval(app, matched_idx);
                        }
                        cstr_fmt(tab->error_msg, (isize)sizeof(tab->error_msg), "Error: %.115s", res->error);
                    }
                    app_set_status(app, "/%s/ #%lld: %s", res->board, res->thread_no, tab->error_msg);
                }
            }
        } else if (res->kind == CHAN_HTTP_EMBED_YOUTUBE || res->kind == CHAN_HTTP_EMBED_X) {
            (void)chan_yt_meta_on_http_result(app, res);
            for (i32 ei = 0; ei < MAX_EMBEDDED_LINKS; ++ei) {
                EmbeddedLink *el = &app->embeds[ei];
                if (!el->used || el->meta_req_id != res->req_id) continue;
                if (res->status_code == HTTP_OK && res->parsed_ok) {
                    char prev_thumb[sizeof(el->meta.thumb_url)];
                    cstr_fmt(prev_thumb, (isize)sizeof(prev_thumb), "%s", el->meta.thumb_url);
                    char prev_media[sizeof(el->meta.media_url)];
                    cstr_fmt(prev_media, (isize)sizeof(prev_media), "%s", el->meta.media_url);
                    i32 prev_w = el->meta.media_w;
                    i32 prev_h = el->meta.media_h;
                    b32 prev_is_video = el->meta.media_is_video;
                    b32 prev_is_gif = el->meta.media_is_gif;

                    el->meta = res->embed_meta;
                    if (!el->meta.thumb_url[0] && prev_thumb[0]) {
                        cstr_fmt(el->meta.thumb_url, (isize)sizeof(el->meta.thumb_url), "%s", prev_thumb);
                    }
                    if (!el->meta.media_url[0] && prev_media[0]) {
                        cstr_fmt(el->meta.media_url, (isize)sizeof(el->meta.media_url), "%s", prev_media);
                        el->meta.media_is_video = prev_is_video;
                        el->meta.media_is_gif = prev_is_gif;
                    }
                    if (el->meta.media_w <= 0 || el->meta.media_h <= 0) {
                        el->meta.media_w = prev_w;
                        el->meta.media_h = prev_h;
                    }
                    if (el->meta.thumb_url[0]) {
                        el->thumb_hash = hash64_str(str_from_cstr(el->meta.thumb_url));
                    }
                    if (el->meta.media_url[0]) {
                        el->media_hash = hash64_str(str_from_cstr(el->meta.media_url));
                    }
                    el->meta_state = EMBED_META_READY;
                    if (el->kind == EMBED_YOUTUBE) {
                        chan_yt_meta_cache_store(app, el->item_id, el->meta.title, el->meta.author);
                    }
                } else {
                    el->meta_state = EMBED_META_FAILED;
                    cstr_fmt(el->meta_err, (isize)sizeof(el->meta_err), "%.95s",
                             res->error[0] ? res->error : "Embed unavailable");
                }
                BrowserTab *tab = app_find_tab_by_id(app, el->tab_id);
                if (tab) {
                    tab->layout_gen++;
                }
                break;
            }
        }
        chan_http_result_free(res);
    }
    scratch_end(scratch);
    return any;
}

void app_note_hover_prefetch(AppState *app, const char *board, i64 thread_no, f64 now_sec) {
    if (!app || !board || !board[0]) return;
    if (app->hover_pref_state != HOVER_PREF_IDLE && app->hover_pref_thread == thread_no &&
        str_eq_nocase(str_from_cstr(app->hover_pref_board), str_from_cstr(board))) {
        return;
    }
    cstr_copy_cstr(app->hover_pref_board, (isize)sizeof(app->hover_pref_board), board);
    app->hover_pref_thread = thread_no;
    app->hover_pref_since = now_sec;
    app->hover_pref_state = HOVER_PREF_ARMED;
}

void app_tick_background_tasks(AppState *app, f64 now_sec) {
    if (!app) return;
    (void)app_reload_config_if_changed(app, now_sec);
    if (!app->prune_done && app->prune_at_sec > 0.0 && now_sec >= app->prune_at_sec) {
        app->prune_done = 1;
        chan_schedule_cache_prune();
    }
    if (app->mem_trim_at_sec > 0.0 && now_sec >= app->mem_trim_at_sec) {
        app->mem_trim_at_sec = 0.0;
        chan_image_evict_idle(now_sec, app->tw.idle_media_evict_sec, app->tw.idle_thumb_evict_sec);
        app_evict_unused_catalogs(app, now_sec, app->tw.unused_cat_evict_sec);
        os_mem_trim();
        app->rss_mb = os_rss_mb();
    }
    if (app->boards_refresh_pending && now_sec >= app->boards_refresh_at_sec &&
        (now_sec - app->last_api_req_t) >= NAV_BOARDS_MIN_INTERVAL_SEC) {
        app->boards_refresh_pending = 0;
        app->boards_req_id = chan_http_fetch_async(CHAN_HTTP_BOARDS, "https://a.4cdn.org/boards.json", 0, "", 0, IDX_NONE);
        app->last_api_req_t = now_sec;
    }
    app_tick_page_catalog(app, now_sec);
    if (app->hover_pref_state == HOVER_PREF_ARMED &&
        (now_sec - app->hover_pref_since) >= app->tw.hover_prefetch_sec &&
        (now_sec - app->last_api_req_t) >= app->tw.api_min_interval_sec) {
        app->hover_pref_state = HOVER_PREF_FIRED;
        char url[URL_CAP];
        if (app->hover_pref_thread > 0) {
            if (!app_has_cached_pref_thread(app, app->hover_pref_board, app->hover_pref_thread, now_sec)) {
                cstr_fmt(url, (isize)sizeof(url), "https://a.4cdn.org/%s/thread/%lld.json",
                         app->hover_pref_board, app->hover_pref_thread);
                (void)chan_http_fetch_async(CHAN_HTTP_PREFETCH_THREAD, url, 0,
                                            app->hover_pref_board, app->hover_pref_thread, IDX_NONE);
                app->last_api_req_t = now_sec;
            }
        } else {
            CatalogData *cached = app_find_catalog(app, app->hover_pref_board);
            b32 fresh = (cached && cached->thread_count > 0 && cached->fetched_at > 0.0 &&
                         (now_sec - cached->fetched_at) < app->tw.catalog_ttl_sec);
            if (!fresh) {
                cstr_fmt(url, (isize)sizeof(url), "https://a.4cdn.org/%s/catalog.json", app->hover_pref_board);
                (void)chan_http_fetch_async(CHAN_HTTP_PREFETCH_CATALOG, url, 0, app->hover_pref_board, 0, IDX_NONE);
                app->last_api_req_t = now_sec;
            }
        }
    }
}
