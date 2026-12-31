/*
 * Core Module: Pure INI Config & Session Persistence (~/.config/chandesk/config.ini).
 * Pure C11, zero JSON, zero libc, zero OS headers.
 */

#include "app/chan_internal.h"

typedef struct {
    Arena *a;
    u8    *data;
    isize  len;
    isize  cap;
} IniOut;

enum {
    INI_GROW_MIN      = 4096,
    INI_FMT_TMP_CAP   = 512,
    INI_SAVE_ARENA_KB = 64,
    INI_TWEAKS_BUF    = 8192,
    INI_HIST_KEEP     = 16,
    INI_INST_ID_BASE  = 1000,
    INI_WIN_MIN_W     = 320,
    INI_WIN_MAX_W     = 7680,
    INI_WIN_MIN_H     = 240,
    INI_WIN_MAX_H     = 4320,
    INI_WIN_MIN_POS   = -16384,
    INI_WIN_MAX_POS   = 16384,
    INI_WIN_POS_BOTH  = 3,
    INI_SETTINGS_HDR_LEN = 11,
    INI_QUICK_BOARDS_HDR_LEN = 13,
    INI_FONT_HDR_LEN     = 5,
    INI_HIDDEN_HDR_LEN   = 10,
    INI_READ_HDR_LEN     = 8,
    INI_FONT_ARENA_KB    = 64,
};

static i64 g_last_saved_cfg_mtime = 0;

static void ini_grow(IniOut *io, isize need) {
    if (io->len + need <= io->cap) return;
    isize ncap = isize_max(INI_GROW_MIN, io->cap * 2);
    while (ncap < io->len + need) ncap *= 2;
    u8 *nd = arena_push_raw(io->a, u8, ncap);
    if (io->len > 0) mem_copy(nd, io->data, (usize)io->len);
    io->data = nd;
    io->cap  = ncap;
}

static void ini_raw(IniOut *io, const char *s, isize n) {
    if (n <= 0) return;
    ini_grow(io, n + 1);
    mem_copy(io->data + io->len, s, (usize)n);
    io->len += n;
    io->data[io->len] = 0;
}

static void ini_fmt(IniOut *io, const char *fmt, ...) BASE_PRINTF(2, 3);
static void ini_fmt(IniOut *io, const char *fmt, ...) {
    char tmp[INI_FMT_TMP_CAP];
    va_list ap;
    va_start(ap, fmt);
    isize n = cstr_vfmt(tmp, (isize)sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n > 0) ini_raw(io, tmp, isize_min(n, (isize)sizeof(tmp) - 1));
}

static void ini_sanitized_cstr(IniOut *io, const char *s) {
    if (!s) return;
    for (const char *p = s; *p; ++p) {
        char ch = (*p == '\r' || *p == '\n') ? ' ' : *p;
        ini_raw(io, &ch, 1);
    }
}

void app_mark_session_dirty(AppState *app, f64 delay_sec) {
    if (!app) return;
    if (delay_sec <= 0.0) {
        app->config_save_state = CFG_SAVE_IMMEDIATE;
        app->config_save_at = 0.0;
    } else {
        f64 when = os_now_sec() + delay_sec;
        if (app->config_save_state != CFG_SAVE_IMMEDIATE &&
            (app->config_save_state == CFG_SAVE_CLEAN || when < app->config_save_at)) {
            app->config_save_state = CFG_SAVE_DEBOUNCED;
            app->config_save_at = when;
        }
    }
}

static void ini_finalize_tab(AppState *app, BrowserTab *tmp_tab, i32 parsed_hidx, b32 *restored_tabs) {
    if (tmp_tab->history_len > 0 && app->tab_count < MAX_TABS) {
        tmp_tab->used = 1;
        tmp_tab->tab_id = ++app->next_tab_id;
        tmp_tab->next_instance_id = INI_INST_ID_BASE;
        tmp_tab->history_idx = i32_clamp(
            0, (parsed_hidx >= 0 ? parsed_hidx : tmp_tab->history_len - 1),
            tmp_tab->history_len - 1);
        HistoryEntry *ce = &tmp_tab->history[tmp_tab->history_idx];
        tmp_tab->pending_restore_scroll = f32_max(0.0f, ce->scroll_y);
        tmp_tab->has_pending_restore_scroll = (ce->scroll_y > 0.0f);
        tmp_tab->fetch_state = TAB_FETCH_DEFERRED;
        app->tabs[app->tab_count++] = *tmp_tab;
        *restored_tabs = 1;
    }
}

typedef i32 IniSectionKind;
enum {
    INI_SEC_NONE = 0,
    INI_SEC_SETTINGS,
    INI_SEC_TAB,
    INI_SEC_TWEAKS,
    INI_SEC_HIDDEN,
    INI_SEC_READ,
};

static void ini_apply_setting_kv(AppState *app, Str key, Str val, i32 *out_active_tab, u32 *win_pos_mask) {
    i64 iv = 0;
    f32 fv = 0.0f;
    if (str_eq_nocase(key, STR("theme"))) {
        for (i32 i = 0; i < THEME_COUNT; ++i) {
            if (str_eq_nocase(val, str_from_cstr(kThemes[i].key))) {
                app->theme_id = kThemes[i].id;
                break;
            }
        }
    } else if (str_eq_nocase(key, STR("font"))) {
        Str v = str_trim(val);
        if (v.len > 0) {
            cstr_copy(app->font_family, (isize)sizeof(app->font_family), v);
        }
    } else if (str_eq_nocase(key, STR("font_size")) && str_parse_i64(val, &iv)) {
        app->font_size = i32_clamp(CHAN_FONT_SIZE_MIN, (i32)iv, CHAN_FONT_SIZE_MAX);
    } else if (str_eq_nocase(key, STR("font_render"))) {
        for (i32 i = 0; i < OS_FONT_RENDER_COUNT; ++i) {
            if (str_eq_nocase(val, str_from_cstr(kFontRenderKeys[i]))) {
                app->font_render_mode = (OS_FontRenderMode)i;
                break;
            }
        }
    } else if (str_eq_nocase(key, STR("board"))) {
        if (str_is_board_code(val)) {
            cstr_copy(app->initial_board, (isize)sizeof(app->initial_board), val);
        }
    } else if (str_eq_nocase(key, STR("quick_boards"))) {
        cstr_copy(app->quick_boards, (isize)sizeof(app->quick_boards), str_trim(val));
        textbox_set(&app->quick_boards_box, str_from_cstr(app->quick_boards));
    } else if (str_eq_nocase(key, STR("sfw_only")) && str_parse_i64(val, &iv)) {
        app->sfw_only = (iv != 0);
    } else if (str_eq_nocase(key, STR("zoom")) && str_parse_f32(val, &fv)) {
        app->zoom = f32_clamp(app->tw.zoom_min, fv, app->tw.zoom_max);
    } else if (str_eq_nocase(key, STR("volume")) && str_parse_f32(val, &fv)) {
        app->volume = f32_clamp(0.0f, fv, 1.0f);
    } else if (str_eq_nocase(key, STR("scroll_smooth")) && str_parse_i64(val, &iv)) {
        app->scroll_smooth = (iv != 0);
    } else if (str_eq_nocase(key, STR("scroll_override")) && str_parse_i64(val, &iv)) {
        app->scroll_override = (iv != 0);
    } else if (str_eq_nocase(key, STR("scroll_speed")) && str_parse_f32(val, &fv)) {
        app->scroll_speed = f32_clamp(app->tw.scroll_speed_min, fv, app->tw.scroll_speed_max);
    } else if (str_eq_nocase(key, STR("show_video_type")) && str_parse_i64(val, &iv)) {
        app->show_video_type = (iv != 0);
    } else if (str_eq_nocase(key, STR("board_view"))) {
        for (i32 i = 0; i < BOARD_DISP_COUNT; ++i) {
            if (str_eq_nocase(val, str_from_cstr(kBoardDisplayKeys[i]))) {
                app->board_view_mode = (BoardDisplayMode)i;
                break;
            }
        }
    } else if (str_eq_nocase(key, STR("gallery_fit"))) {
        for (i32 i = 0; i < GAL_FIT_COUNT; ++i) {
            if (str_eq_nocase(val, str_from_cstr(kGalleryFitKeys[i]))) {
                app->gallery_fit_mode = (GalleryFitMode)i;
                break;
            }
        }
    } else if (str_eq_nocase(key, STR("gallery_hide_thumbs")) && str_parse_i64(val, &iv)) {
        app->gallery_hide_thumbs = (iv != 0);
    } else if (str_eq_nocase(key, STR("pass_cookie"))) {
        cstr_copy(app->pass_cookie, (isize)sizeof(app->pass_cookie), str_trim(val));
    } else if (out_active_tab && str_eq_nocase(key, STR("width")) && str_parse_i64(val, &iv)) {
        app->saved_win.w = i32_clamp(INI_WIN_MIN_W, (i32)iv, INI_WIN_MAX_W);
    } else if (out_active_tab && str_eq_nocase(key, STR("height")) && str_parse_i64(val, &iv)) {
        app->saved_win.h = i32_clamp(INI_WIN_MIN_H, (i32)iv, INI_WIN_MAX_H);
    } else if (out_active_tab && str_eq_nocase(key, STR("win_x")) && str_parse_i64(val, &iv)) {
        app->saved_win.x = i32_clamp(INI_WIN_MIN_POS, (i32)iv, INI_WIN_MAX_POS);
        if (win_pos_mask) *win_pos_mask |= 1u;
    } else if (out_active_tab && str_eq_nocase(key, STR("win_y")) && str_parse_i64(val, &iv)) {
        app->saved_win.y = i32_clamp(INI_WIN_MIN_POS, (i32)iv, INI_WIN_MAX_POS);
        if (win_pos_mask) *win_pos_mask |= 2u;
    } else if (out_active_tab && str_eq_nocase(key, STR("maximized")) && str_parse_i64(val, &iv)) {
        app->saved_win.maximized = (iv != 0);
    } else if (str_eq_nocase(key, STR("update_url"))) {
        Str v = str_trim(val);
        if (v.len > 0) {
            cstr_copy(app->update_url, (isize)sizeof(app->update_url), v);
            cstr_copy(app->updater_url_box.buf, (isize)sizeof(app->updater_url_box.buf), v);
            app->updater_url_box.len = cstr_len(app->updater_url_box.buf);
            app->updater_url_box.cursor = app->updater_url_box.len;
        }
    } else if (out_active_tab && str_eq_nocase(key, STR("active_tab")) && str_parse_i64(val, &iv)) {
        *out_active_tab = (i32)iv;
    }
}

b32 app_load_config(AppState *app) {
    app->tw              = chan_tweaks_defaults();
    app->theme_id        = THEME_TOMORROW;
    cstr_copy_cstr(app->font_family, (isize)sizeof(app->font_family), CHAN_DEFAULT_FONT_FAMILY);
    app->font_size       = CHAN_DEFAULT_FONT_SIZE;
    app->font_render_mode = OS_FONT_RENDER_AUTO;
    app->sfw_only        = 1;
    app->zoom            = 1.0f;
    app->volume          = 0.5f;
    app->scroll_smooth   = 1;
    app->scroll_override = 0;
    app->scroll_speed    = 1.0f;
    app->os_scroll_mult  = os_detect_scroll_multiplier();
    app->show_video_type = 0;
    app->board_view_mode = BOARD_DISP_CATALOG;
    app->gallery_fit_mode = GAL_FIT_BOTH;
    app->gallery_hide_thumbs = 0;
    app->saved_win       = (OS_WindowPlacement){ 0, 0, app->tw.default_win_w, app->tw.default_win_h, 0, 0 };
    cstr_copy_cstr(app->update_url, (isize)sizeof(app->update_url), CHAN_DEFAULT_UPDATE_URL);
    app->next_tab_id     = 1;
    cstr_copy(app->initial_board, (isize)sizeof(app->initial_board), STR("g"));
    cstr_copy_cstr(app->quick_boards, (isize)sizeof(app->quick_boards), CHAN_DEFAULT_QUICK_BOARDS);
    textbox_set(&app->quick_boards_box, str_from_cstr(app->quick_boards));

    b32 restored_tabs = 0;
    i32 saved_active_tab = 0;
    u32 win_pos_mask = 0;

    ArenaTemp scratch = scratch_begin(0, 0);
    Str raw = chan_read_config_file(scratch.arena);
    app->config_mtime_sec = chan_config_mtime_sec();
    if (raw.len > 0) {
        IniSectionKind sec = INI_SEC_NONE;
        BrowserTab *tmp_tab = arena_new(scratch.arena, BrowserTab);
        i32 parsed_hidx = IDX_NONE;

        Str rem = raw;
        while (rem.len > 0) {
            Cut lc = str_cut(rem, '\n');
            Str line = str_trim(lc.head);
            rem = lc.ok ? lc.tail : STR_EMPTY;
            if (line.len == 0 || line.data[0] == '#' || line.data[0] == ';') continue;

            if (line.data[0] == '[' && line.data[line.len - 1] == ']') {
                if (sec == INI_SEC_TAB) {
                    ini_finalize_tab(app, tmp_tab, parsed_hidx, &restored_tabs);
                    mem_zero(tmp_tab, sizeof(*tmp_tab));
                    parsed_hidx = IDX_NONE;
                }
                Str name = str_trim(str_slice(line, 1, line.len - 1));
                if (str_eq_nocase(name, STR("settings"))) {
                    sec = INI_SEC_SETTINGS;
                } else if (str_eq_nocase(name, STR("tweaks"))) {
                    sec = INI_SEC_TWEAKS;
                } else if (str_eq_nocase(name, STR("hidden"))) {
                    sec = INI_SEC_HIDDEN;
                } else if (str_eq_nocase(name, STR("read"))) {
                    sec = INI_SEC_READ;
                } else if (str_starts_with_nocase(name, STR("tab."))) {
                    sec = INI_SEC_TAB;
                    mem_zero(tmp_tab, sizeof(*tmp_tab));
                    tmp_tab->used = 1;
                    tmp_tab->next_instance_id = INI_INST_ID_BASE;
                    parsed_hidx = IDX_NONE;
                } else {
                    sec = INI_SEC_NONE;
                }
                continue;
            }

            Cut kv = str_cut(line, '=');
            if (!kv.ok) continue;
            Str key = str_trim(kv.head);
            Str val = (sec == INI_SEC_TAB && key.len >= 2 && (key.data[0] == 'h' || key.data[0] == 'H'))
                          ? kv.tail
                          : str_trim(kv.tail);

            if (sec == INI_SEC_SETTINGS) {
                ini_apply_setting_kv(app, key, val, &saved_active_tab, &win_pos_mask);
            } else if (sec == INI_SEC_TWEAKS) {
                (void)chan_tweaks_apply_kv(&app->tw, key, val);
            } else if (sec == INI_SEC_HIDDEN) {
                if (key.len >= 2 && (key.data[0] == 'h' || key.data[0] == 'H') &&
                    ascii_is_digit(key.data[1]) && app->hidden_thread_count < MAX_HIDDEN_THREADS) {
                    Cut hc = str_cut(val, '|');
                    if (!hc.ok) continue;
                    Str hb = str_trim(hc.head);
                    i64 htno = 0;
                    if (str_is_board_code(hb) && str_parse_i64(str_trim(hc.tail), &htno) && htno > 0) {
                        HiddenThread *ht = &app->hidden_threads[app->hidden_thread_count++];
                        cstr_copy(ht->board, (isize)sizeof(ht->board), hb);
                        ht->thread_no = htno;
                    }
                }
            } else if (sec == INI_SEC_READ) {
                if (key.len >= 2 && (key.data[0] == 'r' || key.data[0] == 'R') &&
                    ascii_is_digit(key.data[1]) && app->read_mark_count < MAX_READ_THREADS) {
                    Cut rc1 = str_cut(val, '|');
                    if (!rc1.ok) continue;
                    Cut rc2 = str_cut(rc1.tail, '|');
                    if (!rc2.ok) continue;
                    Str rb = str_trim(rc1.head);
                    i64 rtno = 0;
                    i64 rpost = 0;
                    if (str_is_board_code(rb) &&
                        str_parse_i64(str_trim(rc2.head), &rtno) && rtno > 0 &&
                        str_parse_i64(str_trim(rc2.tail), &rpost) && rpost > 0) {
                        ThreadReadMark *rm = &app->read_marks[app->read_mark_count++];
                        cstr_copy(rm->board, (isize)sizeof(rm->board), rb);
                        rm->thread_no = rtno;
                        rm->last_read_post_no = rpost;
                    }
                }
            } else if (sec == INI_SEC_TAB) {
                i64 iv = 0;
                if (str_eq_nocase(key, STR("sort_mode")) && str_parse_i64(val, &iv)) {
                    tmp_tab->sort_mode = (CatalogSort)i32_clamp(0, (i32)iv, SORT_COUNT - 1);
                } else if (str_eq_nocase(key, STR("history_idx")) && str_parse_i64(val, &iv)) {
                    parsed_hidx = (i32)iv;
                } else if (key.len >= 2 && (key.data[0] == 'h' || key.data[0] == 'H') &&
                           ascii_is_digit(key.data[1])) {
                    /* Format: h<K>=kind|board|thread_no|scroll_y|title (4 cuts so title can hold '|') */
                    Cut c1 = str_cut(val, '|');
                    if (!c1.ok) continue;
                    Cut c2 = str_cut(c1.tail, '|');
                    if (!c2.ok) continue;
                    Cut c3 = str_cut(c2.tail, '|');
                    if (!c3.ok) continue;
                    Cut c4 = str_cut(c3.tail, '|');
                    if (!c4.ok) continue;

                    HistoryEntry he = {0};
                    Str s_kind   = str_trim(c1.head);
                    Str s_board  = str_trim(c2.head);
                    Str s_thread = str_trim(c3.head);
                    Str s_scroll = str_trim(c4.head);
                    Str s_title  = c4.tail;
                    while (s_title.len > 0 && s_title.data[s_title.len - 1] == '\r') s_title.len--;

                    he.kind = str_eq_nocase(s_kind, STR("thread")) ? VIEW_THREAD : VIEW_CATALOG;
                    if (str_is_board_code(s_board)) {
                        cstr_copy(he.board, (isize)sizeof(he.board), s_board);
                    }
                    str_parse_i64(s_thread, &he.thread_no);
                    f32 sy = 0.0f;
                    if (str_parse_f32(s_scroll, &sy)) he.scroll_y = f32_max(0.0f, sy);
                    cstr_copy(he.title, (isize)sizeof(he.title), s_title);

                    b32 valid_he = (he.board[0] != 0) && (he.kind == VIEW_CATALOG || he.thread_no > 0);
                    if (valid_he && tmp_tab->history_len < MAX_HISTORY) {
                        tmp_tab->history[tmp_tab->history_len++] = he;
                    }
                }
            }
        }

        if (sec == INI_SEC_TAB) {
            ini_finalize_tab(app, tmp_tab, parsed_hidx, &restored_tabs);
        }
    } else {
        app->zoom = f32_clamp(app->tw.zoom_min, os_detect_dpi_scale(), app->tw.zoom_max);
    }
    scratch_end(scratch);

    if (win_pos_mask == (u32)INI_WIN_POS_BOTH) app->saved_win.has_pos = 1;
    if (restored_tabs && app->tab_count > 0) {
        app->active_tab = i32_clamp(0, saved_active_tab, app->tab_count - 1);
    }
    return restored_tabs;
}

b32 app_reload_config_if_changed(AppState *app, f64 now_sec) {
    if (!app) return 0;
    if (app->last_cfg_poll_t > 0.0 && (now_sec - app->last_cfg_poll_t) < app->tw.config_reload_sec) {
        return 0;
    }
    app->last_cfg_poll_t = now_sec;
    i64 mt = chan_config_mtime_sec();
    if (mt <= 0 || mt == app->config_mtime_sec || mt == g_last_saved_cfg_mtime) {
        return 0;
    }
    app->config_mtime_sec = mt;

    ArenaTemp tmp = arena_temp_begin(&app->frame);
    Str raw = chan_read_config_file(&app->frame);
    if (raw.len <= 0) {
        arena_temp_end(tmp);
        return 0;
    }
    app->tw = chan_tweaks_defaults();
    IniSectionKind sec = INI_SEC_NONE;
    Str rem = raw;
    while (rem.len > 0) {
        Cut lc = str_cut(rem, '\n');
        Str line = str_trim(lc.head);
        rem = lc.ok ? lc.tail : STR_EMPTY;
        if (line.len == 0 || line.data[0] == '#' || line.data[0] == ';') continue;
        if (line.data[0] == '[' && line.data[line.len - 1] == ']') {
            Str name = str_trim(str_slice(line, 1, line.len - 1));
            if (str_eq_nocase(name, STR("settings"))) sec = INI_SEC_SETTINGS;
            else if (str_eq_nocase(name, STR("tweaks"))) sec = INI_SEC_TWEAKS;
            else sec = INI_SEC_NONE;
            continue;
        }
        Cut kv = str_cut(line, '=');
        if (!kv.ok) continue;
        Str key = str_trim(kv.head);
        Str val = str_trim(kv.tail);
        if (sec == INI_SEC_SETTINGS) ini_apply_setting_kv(app, key, val, 0, 0);
        else if (sec == INI_SEC_TWEAKS) (void)chan_tweaks_apply_kv(&app->tw, key, val);
    }
    arena_temp_end(tmp);
    (void)os_font_set_family(app->font_family);
    os_font_set_render_mode(app->font_render_mode);
    for (i32 i = 0; i < app->tab_count; ++i) app->tabs[i].layout_gen++;
    app_set_status(app, "Reloaded config.ini");
    return 1;
}

void app_ensure_font_families(AppState *app) {
    if (!app || app->font_families_loaded) return;
    app->font_families_loaded = 1;
    if (!app->font_list_arena.base) {
        app->font_list_arena = arena_create(KB(INI_FONT_ARENA_KB));
    }
    OS_FontFamily *buf = arena_push(&app->font_list_arena, OS_FontFamily, MAX_FONT_FAMILIES);
    if (!buf) return;
    isize n = os_font_list_families(buf, MAX_FONT_FAMILIES);
    app->font_families = buf;
    app->font_family_count = n;
}

void app_apply_font_family_live(AppState *app, const char *family_name) {
    if (!app) return;
    const char *target = (family_name && family_name[0]) ? family_name : CHAN_DEFAULT_FONT_FAMILY;
    if (cstr_eq(app->font_family, target)) return;
    if (!os_font_set_family(target)) return;
    cstr_copy_cstr(app->font_family, (isize)sizeof(app->font_family), target);
    app->hover_quote.active = 0;
    for (i32 i = 0; i < app->tab_count; ++i) app->tabs[i].layout_gen++;
}

void app_set_font_family(AppState *app, const char *family_name) {
    if (!app) return;
    const char *target = (family_name && family_name[0]) ? family_name : CHAN_DEFAULT_FONT_FAMILY;
    b32 changed = !cstr_eq(app->font_family, target);
    if (changed) {
        if (!os_font_set_family(target)) return;
        cstr_copy_cstr(app->font_family, (isize)sizeof(app->font_family), target);
        app->hover_quote.active = 0;
        for (i32 i = 0; i < app->tab_count; ++i) app->tabs[i].layout_gen++;
    }
    app->config_save_state = CFG_SAVE_IMMEDIATE;
    app_set_status(app, "Font: %s", app->font_family);
}

void app_set_font_size(AppState *app, i32 px) {
    if (!app) return;
    i32 clamped = i32_clamp(CHAN_FONT_SIZE_MIN, px, CHAN_FONT_SIZE_MAX);
    if (clamped == app->font_size) return;
    app->font_size = clamped;
    app->config_save_state = CFG_SAVE_IMMEDIATE;
    app->hover_quote.active = 0;
    for (i32 i = 0; i < app->tab_count; ++i) app->tabs[i].layout_gen++;
    app_set_status(app, "Font size: %dpx", clamped);
}

void app_apply_font_render_live(AppState *app, OS_FontRenderMode mode) {
    if (!app || mode >= OS_FONT_RENDER_COUNT) return;
    if (app->font_render_mode == mode) return;
    app->font_render_mode = mode;
    os_font_set_render_mode(mode);
    app->hover_quote.active = 0;
    for (i32 i = 0; i < app->tab_count; ++i) app->tabs[i].layout_gen++;
}

void app_set_font_render_mode(AppState *app, OS_FontRenderMode mode) {
    if (!app || mode >= OS_FONT_RENDER_COUNT) return;
    app->font_render_mode = mode;
    os_font_set_render_mode(mode);
    app->hover_quote.active = 0;
    for (i32 i = 0; i < app->tab_count; ++i) app->tabs[i].layout_gen++;
    app->config_save_state = CFG_SAVE_IMMEDIATE;
    if (mode == OS_FONT_RENDER_AUTO) {
        OS_FontRenderMode eff = os_font_effective_render_mode();
        const char *eff_lbl = (eff < OS_FONT_RENDER_COUNT) ? kFontRenderLabels[eff] : "Grayscale";
        app_set_status(app, "Font rendering: Auto (%s)", eff_lbl);
    } else {
        app_set_status(app, "Font rendering: %s", kFontRenderLabels[mode]);
    }
}

void app_save_config(const AppState *app) {
    Arena tmp = arena_create(KB(INI_SAVE_ARENA_KB));
    IniOut io = { &tmp, 0, 0, 0 };

    const BrowserTab *ct = (app->active_tab >= 0 && app->active_tab < app->tab_count) ? &app->tabs[app->active_tab] : 0;
    const HistoryEntry *ce = tab_cur_entry_c(ct);
    const char *board = (ce && ce->board[0]) ? ce->board : app->initial_board;

    ini_raw(&io, "[settings]\n", INI_SETTINGS_HDR_LEN);
    ini_fmt(&io, "theme=%s\n", app_theme(app)->key);
    ini_raw(&io, "font=", INI_FONT_HDR_LEN);
    ini_sanitized_cstr(&io, app->font_family[0] ? app->font_family : CHAN_DEFAULT_FONT_FAMILY);
    ini_raw(&io, "\n", 1);
    ini_fmt(&io, "font_size=%d\n", app->font_size > 0 ? app->font_size : CHAN_DEFAULT_FONT_SIZE);
    ini_fmt(&io, "font_render=%s\n",
            kFontRenderKeys[app->font_render_mode < OS_FONT_RENDER_COUNT ? app->font_render_mode : OS_FONT_RENDER_AUTO]);
    ini_fmt(&io, "board=%s\n", board);
    ini_raw(&io, "quick_boards=", INI_QUICK_BOARDS_HDR_LEN);
    ini_sanitized_cstr(&io, app->quick_boards);
    ini_raw(&io, "\n", 1);
    ini_fmt(&io, "sfw_only=%d\n", app->sfw_only ? 1 : 0);
    ini_fmt(&io, "zoom=%.2f\n", (f64)app->zoom);
    ini_fmt(&io, "volume=%.2f\n", (f64)app->volume);
    ini_fmt(&io, "scroll_smooth=%d\n", app->scroll_smooth ? 1 : 0);
    ini_fmt(&io, "scroll_override=%d\n", app->scroll_override ? 1 : 0);
    ini_fmt(&io, "scroll_speed=%.2f\n", (f64)app->scroll_speed);
    ini_fmt(&io, "show_video_type=%d\n", app->show_video_type ? 1 : 0);
    ini_fmt(&io, "board_view=%s\n", kBoardDisplayKeys[i32_clamp(0, (i32)app->board_view_mode, BOARD_DISP_COUNT - 1)]);
    ini_fmt(&io, "gallery_fit=%s\n", kGalleryFitKeys[i32_clamp(0, (i32)app->gallery_fit_mode, GAL_FIT_COUNT - 1)]);
    ini_fmt(&io, "gallery_hide_thumbs=%d\n", app->gallery_hide_thumbs ? 1 : 0);
    if (app->pass_cookie[0]) {
        ini_fmt(&io, "pass_cookie=%s\n", app->pass_cookie);
    }
    ini_fmt(&io, "width=%d\n", app->saved_win.w);
    ini_fmt(&io, "height=%d\n", app->saved_win.h);
    if (app->saved_win.has_pos) {
        ini_fmt(&io, "win_x=%d\n", app->saved_win.x);
        ini_fmt(&io, "win_y=%d\n", app->saved_win.y);
    }
    ini_fmt(&io, "maximized=%d\n", app->saved_win.maximized ? 1 : 0);
    if (app->update_url[0] && !cstr_eq(app->update_url, CHAN_DEFAULT_UPDATE_URL)) {
        ini_fmt(&io, "update_url=%s\n", app->update_url);
    }
    ini_fmt(&io, "active_tab=%d\n", i32_clamp(0, app->active_tab, i32_max(0, app->tab_count - 1)));

    if (app->hidden_thread_count > 0) {
        ini_raw(&io, "\n[hidden]\n", INI_HIDDEN_HDR_LEN);
        for (i32 i = 0; i < app->hidden_thread_count; ++i) {
            const HiddenThread *ht = &app->hidden_threads[i];
            if (ht->board[0] && ht->thread_no > 0) {
                ini_fmt(&io, "h%d=%s|%lld\n", i, ht->board, ht->thread_no);
            }
        }
    }

    if (app->read_mark_count > 0) {
        ini_raw(&io, "\n[read]\n", INI_READ_HDR_LEN);
        for (i32 i = 0; i < app->read_mark_count; ++i) {
            const ThreadReadMark *rm = &app->read_marks[i];
            if (rm->board[0] && rm->thread_no > 0 && rm->last_read_post_no > 0) {
                ini_fmt(&io, "r%d=%s|%lld|%lld\n", i, rm->board, rm->thread_no, rm->last_read_post_no);
            }
        }
    }

    for (i32 ti = 0; ti < app->tab_count; ++ti) {
        const BrowserTab *t = &app->tabs[ti];
        if (!t->used || t->history_len <= 0) continue;

        /* Keep up to INI_HIST_KEEP recent history entries centered around history_idx */
        i32 start_h = i32_max(0, t->history_len - INI_HIST_KEEP);
        if (t->history_idx < start_h) start_h = i32_max(0, t->history_idx);
        i32 end_h = i32_min(t->history_len, start_h + INI_HIST_KEEP);
        i32 out_hidx = i32_clamp(0, t->history_idx - start_h, i32_max(0, end_h - start_h - 1));

        ini_fmt(&io, "\n[tab.%d]\n", ti);
        ini_fmt(&io, "sort_mode=%d\n", (i32)t->sort_mode);
        ini_fmt(&io, "history_idx=%d\n", out_hidx);

        for (i32 hi = start_h; hi < end_h; ++hi) {
            const HistoryEntry *he = &t->history[hi];
            f32 sy = he->scroll_y;
            if (hi == t->history_idx) {
                if (tab_can_save_scroll(t)) {
                    sy = f32_max(0.0f, t->scroll.target_y);
                } else {
                    sy = f32_max(0.0f, t->pending_restore_scroll);
                }
            }
            ini_fmt(&io, "h%d=%s|%s|%lld|%.1f|",
                    hi - start_h,
                    he->kind == VIEW_THREAD ? "thread" : "catalog",
                    he->board,
                    he->thread_no,
                    (f64)sy);
            ini_sanitized_cstr(&io, he->title);
            ini_raw(&io, "\n", 1);
        }
    }

    char *tw_buf = (char *)arena_push_raw(&tmp, u8, INI_TWEAKS_BUF);
    StrBuf tw_sb = sb_from_buf(tw_buf, INI_TWEAKS_BUF);
    chan_tweaks_write_ini(&tw_sb, &app->tw);
    if (tw_sb.len > 0) ini_raw(&io, tw_buf, tw_sb.len);

    if (io.len > 0) {
        chan_write_config_file(str_make(io.data, io.len));
        g_last_saved_cfg_mtime = chan_config_mtime_sec();
    }
    arena_destroy(&tmp);
}
