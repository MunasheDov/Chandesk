#pragma once

/*
 * Internal header included by app/chan_nav.c:
 * Tab management, drag-reordering, and hidden-thread helpers.
 * Pure C11, zero JSON, zero libc, zero OS headers.
 */

OS_VideoHandle hover_media_take_video(AppState *app, u64 media_hash) {
    OS_VideoHandle out = {0};
    if (app && app->hover_media.active && app->hover_media.is_video &&
        app->hover_media.video.id != 0 && app->hover_media.media_hash == media_hash) {
        out = app->hover_media.video;
        app->hover_media.video.id = 0;
    }
    return out;
}

void hover_media_trigger(AppState *app, const Post *p, const OS_Input *inp) {
    if (!app || !p || !post_has_media(p)) return;
    app->hover_yt.active = 0;
    HoverMediaState *hm = &app->hover_media;
    if (!hm->active || hm->media_hash != p->media_hash) {
        hover_media_stop(app);
        hm->active = 1;
        hm->media_hash = p->media_hash;
        cstr_copy(hm->url, (isize)sizeof(hm->url), p->media_url);
        hm->nat_w = i32_max(1, p->w);
        hm->nat_h = i32_max(1, p->h);
        hm->is_video = post_is_video(p);
        hm->is_gif = post_is_gif(p);
        hm->place_right = (inp->mouse_x < inp->win_w / 2);
        f64 now_s = (app->last_time_sec > 0.0) ? app->last_time_sec : os_now_sec();
        hm->started_at = now_s;
        hm->vid_open_pending = 0;
        hm->failed = 0;
        hm->fail_http_status = 0;
        hm->fail_retry_after = 0;
        hm->vid_ready = 0;
        hm->vid_w = 0;
        hm->vid_h = 0;
        hm->vid_pos = 0.0;
        if (hm->is_video && hm->url[0]) {
            f64 cdn_until = app_cdn_rate_limit_until(app);
            if (os_video_is_cached(hm->url)) {
                PROF_BEGIN("os_video_open");
                hm->video = os_video_open(hm->url, app->volume, 1);
                PROF_END();
            } else if (cdn_until > now_s) {
                hm->failed = 1;
                hm->fail_http_status = HTTP_TOO_MANY_REQUESTS;
                hm->fail_retry_after = (i32)(cdn_until - now_s);
            } else if (app_vid_in_fail_cooldown(app, hm->media_hash, now_s)) {
                hm->failed = 1;
            } else {
                hm->vid_open_pending = 1;
            }
        }
    }
    hm->anchor_x = inp->mouse_x;
    hm->anchor_y = inp->mouse_y;
}

static void app_schedule_page_catalog(AppState *app, const char *board) {
    if (!app || !board || !board[0]) return;
    CatalogData *cat = app_find_catalog(app, board);
    if (!cat || cat->thread_count == 0) {
        CatalogData disk_cat = {0};
        char disk_lm[LM_CAP] = {0};
        if (chan_load_cached_catalog(board, &disk_cat, disk_lm)) {
            CatalogData *slot = app_alloc_catalog_slot(app, board);
            *slot = disk_cat;
            if (disk_lm[0]) cstr_copy_cstr(slot->last_modified, (isize)sizeof(slot->last_modified), disk_lm);
            cat = slot;
        }
    }
    f64 now_s = (app->last_time_sec > 0.0) ? app->last_time_sec : os_now_sec();
    b32 fresh = (cat && cat->thread_count > 0 && cat->fetched_at > 0.0 &&
                 (now_s - cat->fetched_at) < app->tw.catalog_ttl_sec);
    if (!fresh) {
        cstr_copy_cstr(app->page_cat_pending_board, (isize)sizeof(app->page_cat_pending_board), board);
    }
}

static void app_tick_page_catalog(AppState *app, f64 now_sec) {
    if (!app || !app->page_cat_pending_board[0]) return;
    if (app->last_api_req_t > 0.0 && (now_sec - app->last_api_req_t) < app->tw.api_min_interval_sec) return;
    char b[BOARD_CODE_CAP];
    cstr_copy_cstr(b, (isize)sizeof(b), app->page_cat_pending_board);
    app->page_cat_pending_board[0] = 0;
    CatalogData *cat = app_find_catalog(app, b);
    b32 fresh = (cat && cat->thread_count > 0 && cat->fetched_at > 0.0 &&
                 (now_sec - cat->fetched_at) < app->tw.catalog_ttl_sec);
    if (fresh) return;
    char url[URL_CAP];
    cstr_fmt(url, (isize)sizeof(url), "https://a.4cdn.org/%s/catalog.json", b);
    const char *ims = (cat && cat->last_modified[0]) ? cat->last_modified : 0;
    if (chan_http_fetch_async(CHAN_HTTP_PREFETCH_CATALOG, url, ims, b, 0, IDX_NONE)) {
        app->last_api_req_t = now_sec;
    }
}

Str format_time_delta(Arena *a, i64 now_unix, i64 post_unix) {
    i64 d = now_unix - post_unix;
    if (d <= 0) return STR("just now");
    if (d == 1) return STR("1 second ago");
    if (d < NAV_SEC_PER_MIN) return str_fmt(a, "%lld seconds ago", d);
    if (d < NAV_SEC_PER_2MIN) return STR("1 minute ago");
    if (d < NAV_SEC_PER_HOUR) return str_fmt(a, "%lld minutes ago", d / NAV_SEC_PER_MIN);
    if (d < NAV_SEC_PER_2HOUR) return STR("1 hour ago");
    if (d < NAV_SEC_PER_DAY) return str_fmt(a, "%lld hours ago", d / NAV_SEC_PER_HOUR);
    if (d < NAV_SEC_PER_2DAY) return STR("yesterday");
    if (d < NAV_DAYS_PER_MONTH * NAV_SEC_PER_DAY) return str_fmt(a, "%lld days ago", d / NAV_SEC_PER_DAY);
    if (d < NAV_DAYS_PER_2MONTH * NAV_SEC_PER_DAY) return STR("1 month ago");
    if (d < NAV_DAYS_PER_YEAR * NAV_SEC_PER_DAY) return str_fmt(a, "%lld months ago", d / (NAV_DAYS_PER_MONTH * NAV_SEC_PER_DAY));
    if (d < NAV_DAYS_PER_2YEAR * NAV_SEC_PER_DAY) return STR("1 year ago");
    return str_fmt(a, "%lld years ago", d / (NAV_DAYS_PER_YEAR * NAV_SEC_PER_DAY));
}

void app_clear_hover_prefetch(AppState *app) {
    if (!app) return;
    app->hover_pref_state = HOVER_PREF_IDLE;
    app->hover_pref_board[0] = 0;
    app->hover_pref_thread = 0;
}

static i32 app_pref_thread_index(const AppState *app, const char *board, i64 thread_no) {
    Str b = str_from_cstr(board);
    for (i32 i = 0; i < MAX_PREF_THREADS; ++i) {
        const PrefThreadSlot *s = &app->pref_threads[i];
        if (s->state != PREF_SLOT_EMPTY && s->thread_no == thread_no &&
            str_eq_nocase(str_from_cstr(s->board), b)) return i;
    }
    return IDX_NONE;
}

static void app_store_pref_thread_result(AppState *app, ChanHttpResult *res, f64 now_sec) {
    if (!app || !res || !res->board[0] || res->thread_no <= 0) return;
    i32 slot_i = app_pref_thread_index(app, res->board, res->thread_no);
    if (res->not_modified) {
        if (slot_i >= 0 && app->pref_threads[slot_i].state == PREF_SLOT_READY) {
            app->pref_threads[slot_i].fetched_at = now_sec;
        }
        return;
    }
    if (slot_i < 0) {
        slot_i = app->pref_thread_next % MAX_PREF_THREADS;
        app->pref_thread_next = (slot_i + 1) % MAX_PREF_THREADS;
    }
    PrefThreadSlot *s = &app->pref_threads[slot_i];
    arena_destroy(&s->thread.arena);
    mem_zero(s, sizeof(*s));
    cstr_copy_cstr(s->board, (isize)sizeof(s->board), res->board);
    s->thread_no = res->thread_no;
    s->fetched_at = now_sec;
    s->status_code = res->status_code;
    if (res->status_code == HTTP_OK && res->parsed_ok) {
        s->state = PREF_SLOT_READY;
        s->thread = res->thread;
        cstr_copy_cstr(s->thread.last_modified, (isize)sizeof(s->thread.last_modified), res->last_modified);
        mem_zero(&res->thread, sizeof(res->thread));
    } else {
        s->state = PREF_SLOT_FAILED;
    }
}

b32 app_is_thread_hidden(const AppState *app, const char *board, i64 thread_no) {
    if (!app || !board || !board[0] || thread_no <= 0) return 0;
    Str b = str_from_cstr(board);
    for (i32 i = 0; i < app->hidden_thread_count; ++i) {
        const HiddenThread *ht = &app->hidden_threads[i];
        if (ht->thread_no == thread_no && str_eq_nocase(str_from_cstr(ht->board), b)) {
            return 1;
        }
    }
    return 0;
}

void app_hide_thread(AppState *app, const char *board, i64 thread_no) {
    if (!app || !board || !board[0] || thread_no <= 0) return;
    if (app_is_thread_hidden(app, board, thread_no)) return;
    if (app->hidden_thread_count >= MAX_HIDDEN_THREADS) {
        mem_move(&app->hidden_threads[0], &app->hidden_threads[1],
                 sizeof(HiddenThread) * (usize)(MAX_HIDDEN_THREADS - 1));
        app->hidden_thread_count = MAX_HIDDEN_THREADS - 1;
    }
    HiddenThread *ht = &app->hidden_threads[app->hidden_thread_count++];
    cstr_copy_cstr(ht->board, (isize)sizeof(ht->board), board);
    ht->thread_no = thread_no;
    app_set_status(app, "Hidden thread /%s/%lld", board, thread_no);
    app_mark_session_dirty(app, 0.5);
}

void app_unhide_all_threads(AppState *app, const char *board_opt) {
    if (!app) return;
    if (!board_opt || !board_opt[0]) {
        app->hidden_thread_count = 0;
        app_mark_session_dirty(app, 0.5);
        return;
    }
    Str b = str_from_cstr(board_opt);
    i32 keep = 0;
    for (i32 i = 0; i < app->hidden_thread_count; ++i) {
        if (!str_eq_nocase(str_from_cstr(app->hidden_threads[i].board), b)) {
            if (keep != i) app->hidden_threads[keep] = app->hidden_threads[i];
            keep++;
        }
    }
    app->hidden_thread_count = keep;
    app_mark_session_dirty(app, 0.5);
}

i32 app_count_hidden_on_board(const AppState *app, const char *board) {
    if (!app || !board || !board[0]) return 0;
    Str b = str_from_cstr(board);
    i32 count = 0;
    for (i32 i = 0; i < app->hidden_thread_count; ++i) {
        if (str_eq_nocase(str_from_cstr(app->hidden_threads[i].board), b)) {
            count++;
        }
    }
    return count;
}

static const f64 NAV_READ_MARK_SAVE_SEC = 1.5;

i64 app_find_thread_read_mark(const AppState *app, const char *board, i64 thread_no) {
    if (!app || !board || !board[0] || thread_no <= 0) return 0;
    Str b = str_from_cstr(board);
    for (i32 i = 0; i < app->read_mark_count; ++i) {
        if (app->read_marks[i].thread_no == thread_no &&
            str_eq_nocase(str_from_cstr(app->read_marks[i].board), b)) {
            return app->read_marks[i].last_read_post_no;
        }
    }
    return 0;
}

void app_note_thread_read_post(AppState *app, const char *board, i64 thread_no, i64 post_no) {
    if (!app || !board || !board[0] || thread_no <= 0 || post_no <= 0) return;
    Str b = str_from_cstr(board);
    for (i32 i = 0; i < app->read_mark_count; ++i) {
        if (app->read_marks[i].thread_no == thread_no &&
            str_eq_nocase(str_from_cstr(app->read_marks[i].board), b)) {
            if (post_no <= app->read_marks[i].last_read_post_no) return;
            ThreadReadMark m = app->read_marks[i];
            m.last_read_post_no = post_no;
            if (i + 1 < app->read_mark_count) {
                mem_move(&app->read_marks[i], &app->read_marks[i + 1],
                         sizeof(ThreadReadMark) * (usize)(app->read_mark_count - 1 - i));
                app->read_marks[app->read_mark_count - 1] = m;
            } else {
                app->read_marks[i] = m;
            }
            app_mark_session_dirty(app, NAV_READ_MARK_SAVE_SEC);
            return;
        }
    }
    if (app->read_mark_count >= MAX_READ_THREADS) {
        mem_move(&app->read_marks[0], &app->read_marks[1],
                 sizeof(ThreadReadMark) * (usize)(MAX_READ_THREADS - 1));
        app->read_mark_count = MAX_READ_THREADS - 1;
    }
    ThreadReadMark *dst = &app->read_marks[app->read_mark_count++];
    mem_zero(dst, sizeof(*dst));
    cstr_copy(dst->board, (isize)sizeof(dst->board), b);
    dst->thread_no = thread_no;
    dst->last_read_post_no = post_no;
    app_mark_session_dirty(app, NAV_READ_MARK_SAVE_SEC);
}

void app_apply_thread_read_mark(AppState *app, BrowserTab *tab, const char *board, i64 thread_no) {
    if (!app || !tab || !tab->has_thread || tab->thread.post_count <= 0) return;
    i32 total = (i32)tab->thread.post_count;
    i64 mark_no = app_find_thread_read_mark(app, board, thread_no);
    if (mark_no <= 0) {
        tab->read_post_count = total;
        return;
    }
    i32 read_idx = 0;
    while (read_idx < total && tab->thread.posts[read_idx].no <= mark_no) {
        read_idx++;
    }
    tab->read_post_count = read_idx;
    if (read_idx > 0 && read_idx < total) {
        tab->thread.unread_from_idx = read_idx;
        if (tab->pending_scroll_post <= 0) {
            tab->pending_scroll_post = tab->thread.posts[read_idx].no;
            tab->has_pending_restore_scroll = 0;
        }
    } else if (read_idx >= total && total > 1 && tab->pending_scroll_post <= 0 && !tab->has_pending_restore_scroll) {
        tab->pending_scroll_post = tab->thread.posts[total - 1].no;
    }
}

void app_reorder_tab(AppState *app, i32 from_idx, i32 to_idx) {
    if (!app || app->tab_count <= 1) return;
    if (from_idx < 0 || from_idx >= app->tab_count) return;
    to_idx = i32_clamp(0, to_idx, app->tab_count - 1);
    if (from_idx == to_idx) return;

    ArenaTemp scratch = scratch_begin(0, 0);
    BrowserTab *tmp = arena_push_raw(scratch.arena, BrowserTab, 1);
    *tmp = app->tabs[from_idx];
    if (from_idx < to_idx) {
        mem_move(&app->tabs[from_idx], &app->tabs[from_idx + 1],
                 sizeof(BrowserTab) * (usize)(to_idx - from_idx));
    } else {
        mem_move(&app->tabs[to_idx + 1], &app->tabs[to_idx],
                 sizeof(BrowserTab) * (usize)(from_idx - to_idx));
    }
    app->tabs[to_idx] = *tmp;
    scratch_end(scratch);

    if (app->active_tab == from_idx) {
        app->active_tab = to_idx;
    } else if (from_idx < to_idx && app->active_tab > from_idx && app->active_tab <= to_idx) {
        app->active_tab--;
    } else if (from_idx > to_idx && app->active_tab >= to_idx && app->active_tab < from_idx) {
        app->active_tab++;
    }
    app_mark_session_dirty(app, 0.5);
}

i32 app_create_tab(AppState *app, ViewKind kind, const char *board, i64 thread_no,
                   Str title, i64 scroll_to_post, b32 switch_to, b32 after_current) {
    if (app->tab_count >= MAX_TABS) {
        app_set_status(app, "Maximum %d tabs open", (i32)MAX_TABS);
        return app->active_tab;
    }
    i32 insert_idx = app->tab_count;
    if (after_current && app->tab_count > 0) {
        insert_idx = i32_clamp(0, app->active_tab + 1, app->tab_count);
    }
    if (insert_idx < app->tab_count) {
        mem_move(&app->tabs[insert_idx + 1], &app->tabs[insert_idx],
                 sizeof(BrowserTab) * (usize)(app->tab_count - insert_idx));
        if (app->active_tab >= insert_idx) app->active_tab++;
    }
    app->tab_count++;
    BrowserTab *tab = &app->tabs[insert_idx];
    mem_zero(tab, sizeof(*tab));
    tab->used = 1;
    tab->tab_id = ++app->next_tab_id;
    tab->history_idx = -1;
    tab->next_instance_id = NAV_INSTANCE_BASE;

    if (switch_to) app->active_tab = insert_idx;

    if (kind == VIEW_THREAD && thread_no > 0) {
        tab_navigate_thread(app, insert_idx, board, thread_no, title, scroll_to_post);
    } else {
        tab_navigate_catalog(app, insert_idx, board, 0);
    }
    app_mark_session_dirty(app, 0.5);
    return insert_idx;
}

void tab_expand_all_images(AppState *app, BrowserTab *tab) {
    if (!app || !tab || !tab->has_thread) return;
    for (isize i = 0; i < tab->thread.post_count; ++i) {
        const Post *p = &tab->thread.posts[i];
        if (post_has_media(p) && !post_is_video(p)) {
            tab_expand_instance_media(app, tab, (u64)(i + 1), p);
        }
    }
}

b32 app_is_board_nsfw(const AppState *app, Str code) {
    if (app) {
        for (isize i = 0; i < app->board_count; ++i) {
            if (str_eq_nocase(app->boards[i].code, code)) return !app->boards[i].ws_board;
        }
    }
    for (isize i = 0; i < (isize)countof(kQuickBoardsNSFW); ++i) {
        if (str_eq_nocase(code, str_from_cstr(kQuickBoardsNSFW[i]))) return 1;
    }
    return 0;
}

void app_switch_tab(AppState *app, i32 idx) {
    if (idx < 0 || idx >= app->tab_count || idx == app->active_tab) return;
    BrowserTab *prev = app_cur_tab(app);
    if (prev) {
        HistoryEntry *pe = tab_cur_entry(prev);
        if (pe && tab_can_save_scroll(prev)) pe->scroll_y = prev->scroll.cur_y;
    }
    app->active_tab = idx;
    gallery_close(app);
    hover_media_stop(app);
    app->hover_quote.active = 0;
    chan_image_bump_view_gen();
    BrowserTab *nt = app_cur_tab(app);
    app->find_open = (nt && nt->filter_box.len > 0) ? 1 : 0;
    if (app->focus == FOCUS_FILTER && !app->find_open) app->focus = FOCUS_NONE;
    if (nt) {
        if (nt->fetch_state == TAB_FETCH_DEFERRED) {
            tab_fetch_current(app, app->active_tab, 0);
        } else if (tab_can_auto_refresh(nt)) {
            f64 now_s = (app->last_time_sec > 0.0) ? app->last_time_sec : os_now_sec();
            f64 max_due = now_s + app->tw.auto_refresh_sec;
            if (nt->next_auto_refresh_t <= 0.0 || nt->next_auto_refresh_t > max_due) {
                nt->next_auto_refresh_t = max_due;
            }
        }
    }
    app_sync_window_title(app);
    app_mark_session_dirty(app, 0.5);
}

static void app_push_closed_tab(AppState *app, i32 idx) {
    if (idx < 0 || idx >= app->tab_count) return;
    BrowserTab *tab = &app->tabs[idx];
    if (tab->history_len <= 0 || tab->history_idx < 0 || tab->history_idx >= tab->history_len) return;

    if (app->closed_tab_count >= MAX_CLOSED_TABS) {
        mem_move(&app->closed_tabs[0], &app->closed_tabs[1],
                 sizeof(ClosedTab) * (usize)(MAX_CLOSED_TABS - 1));
        app->closed_tab_count = MAX_CLOSED_TABS - 1;
    }
    ClosedTab *ct = &app->closed_tabs[app->closed_tab_count++];
    mem_zero(ct, sizeof(*ct));
    ct->history_len = i32_min(tab->history_len, MAX_HISTORY);
    ct->history_idx = i32_clamp(0, tab->history_idx, ct->history_len - 1);
    ct->sort_mode   = tab->sort_mode;
    ct->orig_index  = idx;
    mem_copy(ct->history, tab->history, sizeof(HistoryEntry) * (usize)ct->history_len);
    if (tab_can_save_scroll(tab)) {
        ct->history[ct->history_idx].scroll_y = tab->scroll.cur_y;
    }
}

void app_close_tab(AppState *app, i32 idx) {
    if (idx < 0 || idx >= app->tab_count) return;
    gallery_close(app);
    hover_media_stop(app);
    app->hover_quote.active = 0;
    if (app->tab_count <= 1) {
        const HistoryEntry *e = tab_cur_entry_c(&app->tabs[0]);
        if (app->tabs[0].history_len > 1 || (e && e->kind == VIEW_THREAD)) {
            app_push_closed_tab(app, 0);
        }
        char b[NAV_BOARD_CAP];
        cstr_fmt(b, (isize)sizeof(b), "%s", (e && e->board[0]) ? e->board : "g");
        tab_navigate_catalog(app, 0, b, 0);
        app_mark_session_dirty(app, 0.5);
        return;
    }
    app_push_closed_tab(app, idx);
    tab_destroy(app, &app->tabs[idx]);
    if (idx + 1 < app->tab_count) {
        mem_move(&app->tabs[idx], &app->tabs[idx + 1], sizeof(BrowserTab) * (usize)(app->tab_count - idx - 1));
    }
    app->tab_count--;
    if (app->active_tab >= app->tab_count) app->active_tab = app->tab_count - 1;
    else if (app->active_tab > idx) app->active_tab--;
    BrowserTab *nt = app_cur_tab(app);
    if (nt && nt->fetch_state == TAB_FETCH_DEFERRED) {
        tab_fetch_current(app, app->active_tab, 0);
    }
    app_sync_window_title(app);
    app_mark_session_dirty(app, 0.5);
}

void app_tick_auto_refresh(AppState *app, f64 now_sec) {
    if (!app) return;
    if (app->last_api_req_t > 0.0 && (now_sec - app->last_api_req_t) < app->tw.api_min_interval_sec) {
        return;
    }
    if (chan_net_stats().api_until > now_sec) return;
    i32 due_idx = IDX_NONE;
    b32 due_is_hydrate = 0;
    f64 best_due = 0.0;
    for (i32 i = 0; i < app->tab_count; ++i) {
        BrowserTab *t = &app->tabs[i];
        if (tab_needs_bg_hydrate(t)) {
            if (due_idx < 0 || !due_is_hydrate) {
                due_idx = i;
                due_is_hydrate = 1;
                best_due = 0.0;
            }
            continue;
        }
        if (!tab_can_auto_refresh(t)) continue;
        if (t->next_auto_refresh_t <= 0.0) {
            t->next_auto_refresh_t = now_sec + tab_auto_refresh_interval(app, i);
            continue;
        }
        if (now_sec >= t->next_auto_refresh_t) {
            if (i == app->active_tab) {
                due_idx = i;
                break;
            }
            if (!due_is_hydrate && (due_idx < 0 || t->next_auto_refresh_t < best_due)) {
                due_idx = i;
                best_due = t->next_auto_refresh_t;
            }
        }
    }
    if (due_idx >= 0) {
        BrowserTab *dt = &app->tabs[due_idx];
        dt->next_auto_refresh_t = now_sec + tab_auto_refresh_interval(app, due_idx);
        tab_fetch_current(app, due_idx, 0);
        app->last_api_req_t = now_sec;
    }
}

b32 app_reopen_closed_tab(AppState *app) {
    if (app->closed_tab_count <= 0) {
        app_set_status(app, "No closed tabs to reopen");
        return 0;
    }
    if (app->tab_count >= MAX_TABS) {
        app_set_status(app, "Maximum %d tabs open", (i32)MAX_TABS);
        return 0;
    }

    BrowserTab *prev = app_cur_tab(app);
    if (prev) {
        HistoryEntry *pe = tab_cur_entry(prev);
        if (pe && tab_can_save_scroll(prev)) {
            pe->scroll_y = prev->scroll.cur_y;
        }
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    ClosedTab *ct = arena_push_raw(scratch.arena, ClosedTab, 1);
    *ct = app->closed_tabs[--app->closed_tab_count];
    i32 insert_idx = i32_clamp(0, ct->orig_index, app->tab_count);
    if (insert_idx < app->tab_count) {
        mem_move(&app->tabs[insert_idx + 1], &app->tabs[insert_idx],
                 sizeof(BrowserTab) * (usize)(app->tab_count - insert_idx));
    }
    app->tab_count++;

    BrowserTab *tab = &app->tabs[insert_idx];
    mem_zero(tab, sizeof(*tab));
    tab->used             = 1;
    tab->tab_id           = ++app->next_tab_id;
    tab->history_len      = i32_clamp(1, ct->history_len, MAX_HISTORY);
    tab->history_idx      = i32_clamp(0, ct->history_idx, tab->history_len - 1);
    tab->sort_mode        = ct->sort_mode;
    tab->next_instance_id = NAV_INSTANCE_BASE;
    mem_copy(tab->history, ct->history, sizeof(HistoryEntry) * (usize)tab->history_len);
    scratch_end(scratch);

    HistoryEntry *cur = tab_cur_entry(tab);
    tab->pending_restore_scroll     = cur ? cur->scroll_y : 0.0f;
    tab->has_pending_restore_scroll = 1;

    app->active_tab = insert_idx;
    gallery_close(app);
    hover_media_stop(app);
    app->hover_quote.active = 0;
    chan_image_bump_view_gen();
    tab_fetch_current(app, insert_idx, 0);
    app_sync_window_title(app);
    app_mark_session_dirty(app, 0.5);
    return 1;
}

static void app_apply_catalog_search(AppState *app, Str search) {
    BrowserTab *tab = app_cur_tab(app);
    if (!tab) return;
    if (search.len > 0) {
        char qbuf[BASE_TEXTBOX_CAP];
        isize qlen = chan_decode_search_query(qbuf, (isize)sizeof(qbuf), search);
        Str decoded = str_trim(str_make(qbuf, qlen));
        if (decoded.len > 0) {
            textbox_set(&tab->filter_box, decoded);
            app->find_open = 1;
            tab->scroll.cur_y = 0.0f;
            tab->scroll.target_y = 0.0f;
            tab->layout_gen++;
            return;
        }
    }
    textbox_clear(&tab->filter_box);
    tab->find_match_idx = 0;
    tab->find_match_count = 0;
    tab->pending_find_action = FIND_ACT_NONE;
    app->find_open = 0;
    tab->layout_gen++;
}

void app_handle_jump_submit(AppState *app) {
    Str raw = str_trim(textbox_str(&app->jump_box));
    if (raw.len == 0) {
        app->focus = FOCUS_NONE;
        app_sync_address_bar(app);
        return;
    }

    Str board = STR_EMPTY;
    Str search = STR_EMPTY;
    i64 tno = 0;
    i64 pno = 0;
    if (!parse_4chan_ref_ex(raw, 1, &board, &tno, &pno, &search) || board.len == 0) {
        app_set_status(app, "Invalid 4chan URL or board: %.*s", (i32)raw.len, raw.cdata);
        textbox_select_all(&app->jump_box);
        return;
    }

    char board_c[NAV_BOARD_CAP];
    cstr_copy(board_c, (isize)sizeof(board_c), board);
    char search_c[BASE_TEXTBOX_CAP];
    search_c[0] = 0;
    if (search.len > 0) cstr_copy(search_c, (isize)sizeof(search_c), search);
    app->focus = FOCUS_NONE;
    if (tno > 0) {
        tab_navigate_thread(app, app->active_tab, board_c, tno, STR_EMPTY, pno);
    } else {
        tab_navigate_catalog(app, app->active_tab, board_c, 0);
        app_apply_catalog_search(app, str_from_cstr(search_c));
    }
    app_sync_address_bar(app);
}

static void app_tick_hover_prefetch(AppState *app, f64 now_sec) {
    if (app->hover_pref_state == HOVER_PREF_ARMED &&
        (now_sec - app->hover_pref_since) >= app->tw.hover_prefetch_sec &&
        (now_sec - app->last_api_req_t) >= app->tw.api_min_interval_sec) {
        app->hover_pref_state = HOVER_PREF_FIRED;
        char url[URL_CAP];
        if (app->hover_pref_thread > 0) {
            i32 idx = app_pref_thread_index(app, app->hover_pref_board, app->hover_pref_thread);
            const PrefThreadSlot *ps = idx >= 0 ? &app->pref_threads[idx] : 0;
            if (ps && (ps->status_code == HTTP_NOT_FOUND || now_sec - ps->fetched_at < app->tw.pref_thread_ttl_sec)) return;
            const char *ims = (ps && ps->state == PREF_SLOT_READY && ps->thread.last_modified[0])
                                  ? ps->thread.last_modified : 0;
            cstr_fmt(url, (isize)sizeof(url), "https://a.4cdn.org/%s/thread/%lld.json",
                     app->hover_pref_board, app->hover_pref_thread);
            if (chan_http_fetch_async(CHAN_HTTP_PREFETCH_THREAD, url, ims,
                                      app->hover_pref_board, app->hover_pref_thread, IDX_NONE)) {
                app->last_api_req_t = now_sec;
            }
        } else {
            CatalogData *cached = app_find_catalog(app, app->hover_pref_board);
            b32 fresh = (cached && cached->thread_count > 0 && cached->fetched_at > 0.0 &&
                         (now_sec - cached->fetched_at) < app->tw.catalog_ttl_sec);
            if (!fresh) {
                cstr_fmt(url, (isize)sizeof(url), "https://a.4cdn.org/%s/catalog.json", app->hover_pref_board);
                const char *ims = (cached && cached->thread_count && cached->last_modified[0]) ? cached->last_modified : 0;
                if (chan_http_fetch_async(CHAN_HTTP_PREFETCH_CATALOG, url, ims, app->hover_pref_board, 0, IDX_NONE)) {
                    app->last_api_req_t = now_sec;
                }
            }
        }
    }
}
