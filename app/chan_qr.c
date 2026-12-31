/*
 * Core Module: 4chan X-Style Floating Quick Reply & Manual CAPTCHA Panel (Pure C11).
 *
 * - Floating draggable composer supporting both Thread Replies and New Threads.
 * - Uses NoteDesk-grade multiline TextArea (word-wrap, visual Up/Down, multi-click, Undo/Redo).
 * - File attachments via native Open File dialog and OS drag-and-drop (images & videos).
 * - Clicking post IDs (No. 123456) opens Quick Reply and appends >>123456 quotes.
 * - Manual in-UI 4chan slider CAPTCHA (composited BG + FG layers + interactive slider).
 * - Zero libc/POSIX/OS headers, Win64 -Wstack-usage=4096 safe.
 */

#include "app/chan_qr.h"

enum {
    QR_PANEL_MIN_W      = 270,
    QR_PANEL_EDGE_PAD   = 10,
    QR_HDR_MIN_H        = 22,
    QR_ROW_MIN_H        = 20,
    QR_COMMENT_MIN_H    = 84,
    QR_DROP_MIN_H       = 40,
    QR_CAP_IMG_MIN_H    = 52,
    QR_SLIDER_MIN_H     = 14,
    QR_FOOT_MIN_H       = 22,
    QR_PAD_MIN          = 6,
    QR_GAP_MIN          = 4,
    QR_BTN_MIN_W        = 54,
    QR_XBTN_MIN_W       = 20,
    QR_THUMB_MIN_SZ     = 28,
    QR_SHADOW_ALPHA     = 70,
    QR_SHADOW_OFF       = 3,
    QR_MAX_COMMENT_LEN  = 2000,
    QR_BYTES_PER_KB     = 1024,
    QR_CAP_BG_FILL_HEX  = 0xEEEEEE,
    QR_CAP_EMPTY_HEX    = 0x16181C,
    QR_DROP_BG_ALPHA    = 36,
    QR_PWD_LEN          = 8,
    QR_PWD_NIB_BITS     = 4,
    QR_PWD_NIB_MASK     = 0xFu,
    QR_ALPHA_ROUND      = 127u,
    QR_FOCUS_ORDER_CAP  = 6,
    QR_WRAP_INSET_PX    = 20,
    QR_PANEL_MIN_H      = 200,
    QR_TEXT_MIN_PAD     = 4,
    QR_BTN_TEXT_PAD     = 14,
    QR_SUB_TEXT_PAD     = 16,
    QR_ICON_EXTRA_W     = 4,
    QR_KB_ROUND_HALF    = 512,
    QR_STATUS_MIN_W     = 8,
    QR_CAP_GAPS         = 3,
    QR_TTL_WARN_SEC     = 15,
};
static const u32 QR_ALPHA_OPAQUE    = 0xFF000000u;
static const u32 QR_RGB_MASK        = 0x00FFFFFFu;
static const f64 QR_CEIL_BIAS       = 0.99;
static const f64 QR_DEFAULT_TTL_SEC = 120.0;
static const f64 QR_BYTES_PER_MB    = 1024.0 * 1024.0;

static const f32 QR_PANEL_W_DP      = 356.0f;
static const f32 QR_HDR_H_DP        = 26.0f;
static const f32 QR_ROW_H_DP        = 24.0f;
static const f32 QR_COMMENT_H_DP    = 112.0f;
static const f32 QR_DROP_H_DP       = 46.0f;
static const f32 QR_CAP_IMG_H_DP    = 72.0f;
static const f32 QR_SLIDER_H_DP     = 16.0f;
static const f32 QR_FOOT_H_DP       = 26.0f;
static const f32 QR_PAD_DP          = 8.0f;
static const f32 QR_GAP_DP          = 5.0f;
static const f32 QR_BTN_W_DP        = 72.0f;
static const f32 QR_XBTN_W_DP       = 22.0f;
static const f32 QR_SPOILER_W_DP    = 76.0f;
static const f32 QR_HALF_BIAS       = 0.5f;

struct QuickReplyState {
    b32             has_pos;
    i32             x;
    i32             y;
    b32             dragging;
    i32             drag_off_x;
    i32             drag_off_y;

    char            board[BOARD_CODE_CAP];
    i64             thread_no;

    TextBox         name_box;
    TextBox         options_box;
    TextBox         subject_box;
    TextArea        comment_area;
    TextBox         fname_box;
    TextBox         captcha_box;

    b32             has_file;
    char            file_path[PATH_CAP];
    i64             file_size;
    b32             file_is_video;
    b32             spoiler;
    OS_DecodedImage preview;

    b32             cap_loading;
    b32             cap_ready;
    b32             cap_noop;
    u64             cap_req_id;
    char            challenge[CHAN_CAPTCHA_CHAL_CAP];
    f64             cap_expires_at;
    f64             cap_cd_until;
    OS_DecodedImage cap_img;
    OS_DecodedImage cap_bg;
    f32             slider_val;
    b32             slider_dragging;
    u32            *comp_pixels;
    i32             comp_w;
    i32             comp_h;
    i32             comp_dx;

    b32             submitting;
    u64             post_req_id;
    char            status_msg[CHAN_POST_ERR_CAP];
    b32             status_is_err;
    b32             just_focused;
    b32             warn_dismissed;
    char            pwd[CHAN_POST_PWD_CAP];
};

static QuickReplyState *qr_ensure(AppState *app) {
    if (!app) return 0;
    if (!app->qr) {
        app->qr = (QuickReplyState *)os_mem_calloc(1, sizeof(QuickReplyState));
        if (app->qr) {
            app->qr->comment_area.preferred_x = IDX_NONE;
            app->qr->comp_dx = IDX_NONE;
            u64 s = os_now_ns() ^ (u64)(uptr)app;
            static const char kHex[] = "0123456789abcdef";
            for (i32 i = 0; i < QR_PWD_LEN; ++i) {
                app->qr->pwd[i] = kHex[(s >> (i * QR_PWD_NIB_BITS)) & QR_PWD_NIB_MASK];
            }
            app->qr->pwd[QR_PWD_LEN] = 0;
        }
    }
    return app->qr;
}

static void qr_clear_file(QuickReplyState *qr) {
    if (!qr) return;
    os_decoded_image_free(&qr->preview);
    qr->has_file = 0;
    qr->file_path[0] = 0;
    qr->file_size = 0;
    qr->file_is_video = 0;
    qr->spoiler = 0;
    textbox_clear(&qr->fname_box);
}

static void qr_clear_captcha(QuickReplyState *qr) {
    if (!qr) return;
    os_decoded_image_free(&qr->cap_img);
    os_decoded_image_free(&qr->cap_bg);
    os_mem_free(qr->comp_pixels);
    qr->comp_pixels = 0;
    qr->comp_w = 0;
    qr->comp_h = 0;
    qr->comp_dx = IDX_NONE;
    qr->cap_loading = 0;
    qr->cap_ready = 0;
    qr->cap_noop = 0;
    qr->cap_req_id = 0;
    qr->challenge[0] = 0;
    qr->cap_expires_at = 0.0;
    qr->slider_val = 0.0f;
    qr->slider_dragging = 0;
    textbox_clear(&qr->captcha_box);
}

void qr_shutdown(AppState *app) {
    if (!app) return;
    app->qr_open = 0;
    if (app->qr) {
        qr_clear_file(app->qr);
        qr_clear_captcha(app->qr);
        textarea_free(&app->qr->comment_area);
        os_mem_free(app->qr);
        app->qr = 0;
    }
}

static void qr_sync_target(QuickReplyState *qr, const HistoryEntry *cur_entry) {
    if (!qr || !cur_entry || !cur_entry->board[0]) return;
    i64 tgt_th = (cur_entry->kind == VIEW_THREAD) ? cur_entry->thread_no : 0;
    b32 changed = (!str_eq_nocase(str_from_cstr(qr->board), str_from_cstr(cur_entry->board)) ||
                   qr->thread_no != tgt_th);
    if (changed) {
        cstr_copy_cstr(qr->board, (isize)sizeof(qr->board), cur_entry->board);
        qr->thread_no = tgt_th;
        qr_clear_captcha(qr);
        qr->status_msg[0] = 0;
        qr->status_is_err = 0;
    }
}

void qr_open_for_tab(AppState *app, BrowserTab *tab, const HistoryEntry *cur_entry, b32 focus_comment) {
    if (!app || !cur_entry || !cur_entry->board[0]) return;
    (void)tab;
    QuickReplyState *qr = qr_ensure(app);
    if (!qr) return;
    qr_sync_target(qr, cur_entry);
    b32 was_open = app->qr_open;
    app->qr_open = 1;
    if (!was_open) qr->warn_dismissed = 0;
    if (focus_comment && qr->warn_dismissed) {
        app->focus = FOCUS_QR_COMMENT;
        qr->just_focused = 1;
    }
}

void qr_dismiss_warning(AppState *app) {
    if (!app || !app->qr) return;
    app->qr->warn_dismissed = 1;
    if (app->qr_open) {
        app->focus = FOCUS_QR_COMMENT;
        app->qr->just_focused = 1;
    }
}

void qr_close(AppState *app) {
    if (!app) return;
    app->qr_open = 0;
    if (focus_is_qr(app->focus)) app->focus = FOCUS_NONE;
    if (app->qr) {
        app->qr->dragging = 0;
        app->qr->slider_dragging = 0;
        app->qr->comment_area.dragging = 0;
    }
}

void qr_toggle(AppState *app, BrowserTab *tab, const HistoryEntry *cur_entry) {
    if (!app) return;
    if (app->qr_open) {
        qr_close(app);
        return;
    }
    qr_open_for_tab(app, tab, cur_entry, 1);
}

void qr_quote_post(AppState *app, BrowserTab *tab, i64 post_no, f64 now_sec) {
    if (!app || !tab || post_no <= 0) return;
    const HistoryEntry *ce = tab_cur_entry_c(tab);
    if (!ce || ce->kind != VIEW_THREAD) return;
    qr_open_for_tab(app, tab, ce, 1);
    if (app->qr) {
        textarea_insert_quote(&app->qr->comment_area, post_no, now_sec);
    }
}

static void qr_set_status(QuickReplyState *qr, b32 is_err, const char *fmt, ...) BASE_PRINTF(3, 4);
static void qr_set_status(QuickReplyState *qr, b32 is_err, const char *fmt, ...) {
    if (!qr) return;
    va_list ap;
    va_start(ap, fmt);
    cstr_vfmt(qr->status_msg, (isize)sizeof(qr->status_msg), fmt, ap);
    va_end(ap);
    qr->status_is_err = is_err ? 1 : 0;
}

#include "app/chan_qr_warn.h"

static void qr_request_captcha(AppState *app, QuickReplyState *qr, f64 now_sec) {
    if (!app || !qr || !qr->board[0]) return;
    if (qr->cap_loading) return;
    if (qr->cap_cd_until > now_sec) {
        i32 rem = (i32)(qr->cap_cd_until - now_sec + QR_CEIL_BIAS);
        qr_set_status(qr, 1, "Wait %ds before requesting CAPTCHA", rem);
        return;
    }
    qr_clear_captcha(qr);
    qr->cap_loading = 1;
    qr->cap_req_id = chan_qr_fetch_captcha_async(qr->board, qr->thread_no, app->pass_cookie);
    if (!qr->cap_req_id) {
        qr->cap_loading = 0;
        qr_set_status(qr, 1, "Could not queue CAPTCHA request");
    } else {
        qr_set_status(qr, 0, "Loading CAPTCHA…");
    }
}

static void qr_submit_post(AppState *app, QuickReplyState *qr, f64 now_sec) {
    if (!app || !qr || qr->submitting || !qr->board[0]) return;
    Str com = str_trim(textarea_str(&qr->comment_area));
    if (com.len == 0 && !qr->has_file) {
        qr_set_status(qr, 1, "Enter a comment or attach a file");
        return;
    }
    if (qr->thread_no == 0 && !qr->has_file) {
        qr_set_status(qr, 1, "New threads require an image or video");
        return;
    }
    if (qr->cap_ready && !qr->cap_noop && qr->cap_expires_at > 0.0 && now_sec >= qr->cap_expires_at) {
        qr_clear_captcha(qr);
        qr_set_status(qr, 1, "CAPTCHA expired — click Get to reload");
        return;
    }
    if (!qr->cap_noop && !app->pass_cookie[0]) {
        if (!qr->cap_ready || !qr->challenge[0]) {
            qr_set_status(qr, 1, "Load and solve the CAPTCHA first");
            return;
        }
        if (str_trim(textbox_str(&qr->captcha_box)).len == 0) {
            qr_set_status(qr, 1, "Type the CAPTCHA text first");
            app->focus = FOCUS_QR_CAPTCHA;
            return;
        }
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    ChanPostForm *form = arena_new(scratch.arena, ChanPostForm);
    cstr_copy_cstr(form->board, (isize)sizeof(form->board), qr->board);
    form->resto = qr->thread_no;
    cstr_copy(form->name, (isize)sizeof(form->name), textbox_str(&qr->name_box));
    cstr_copy(form->options, (isize)sizeof(form->options), textbox_str(&qr->options_box));
    cstr_copy(form->subject, (isize)sizeof(form->subject), textbox_str(&qr->subject_box));
    cstr_copy(form->comment, (isize)sizeof(form->comment), textarea_str(&qr->comment_area));
    if (qr->has_file) {
        cstr_copy_cstr(form->file_path, (isize)sizeof(form->file_path), qr->file_path);
        Str custom_fn = str_trim(textbox_str(&qr->fname_box));
        cstr_copy(form->file_name, (isize)sizeof(form->file_name), custom_fn);
        form->spoiler = qr->spoiler;
    }
    cstr_copy_cstr(form->captcha_challenge, (isize)sizeof(form->captcha_challenge), qr->challenge);
    cstr_copy(form->captcha_response, (isize)sizeof(form->captcha_response), str_trim(textbox_str(&qr->captcha_box)));
    cstr_copy_cstr(form->pass_cookie, (isize)sizeof(form->pass_cookie), app->pass_cookie);
    cstr_copy_cstr(form->pwd, (isize)sizeof(form->pwd), qr->pwd);

    qr->post_req_id = chan_qr_submit_post_async(form);
    scratch_end(scratch);
    if (qr->post_req_id) {
        qr->submitting = 1;
        qr_set_status(qr, 0, "Submitting post…");
    } else {
        qr_set_status(qr, 1, "Queue busy — try again");
    }
}

static void qr_rebuild_captcha_composite(QuickReplyState *qr) {
    if (!qr || !qr->cap_img.pixels || qr->cap_img.w <= 0 || qr->cap_img.h <= 0) return;
    i32 iw = qr->cap_img.w;
    i32 ih = qr->cap_img.h;
    i32 max_dx = (qr->cap_bg.pixels && qr->cap_bg.w > iw) ? (qr->cap_bg.w - iw) : 0;
    i32 dx = (max_dx > 0) ? i32_clamp(0, (i32)(qr->slider_val * (f32)max_dx + QR_HALF_BIAS), max_dx) : 0;
    if (qr->comp_pixels && qr->comp_w == iw && qr->comp_h == ih && qr->comp_dx == dx) return;

    usize need = (usize)iw * (usize)ih * sizeof(u32);
    if (!qr->comp_pixels || qr->comp_w != iw || qr->comp_h != ih) {
        os_mem_free(qr->comp_pixels);
        qr->comp_pixels = (u32 *)os_mem_alloc(need);
        if (!qr->comp_pixels) return;
        qr->comp_w = iw;
        qr->comp_h = ih;
    }
    qr->comp_dx = dx;

    u32 base_bg = QR_ALPHA_OPAQUE | (u32)QR_CAP_BG_FILL_HEX;
    b32 has_bg = (qr->cap_bg.pixels && qr->cap_bg.w >= iw && qr->cap_bg.h > 0);
    for (i32 y = 0; y < ih; ++y) {
        const u32 *fg_row = qr->cap_img.pixels + (usize)y * (usize)iw;
        const u32 *bg_row = (has_bg && y < qr->cap_bg.h)
                                ? (qr->cap_bg.pixels + (usize)y * (usize)qr->cap_bg.w + (usize)dx)
                                : 0;
        u32 *dst_row = qr->comp_pixels + (usize)y * (usize)iw;
        for (i32 x = 0; x < iw; ++x) {
            u32 fg = fg_row[x];
            u32 bg = bg_row ? bg_row[x] : base_bg;
            u32 a = (fg >> 24) & BYTE_MASK;
            if (a == RGBA_MAX) {
                dst_row[x] = fg;
            } else if (a == 0) {
                dst_row[x] = QR_ALPHA_OPAQUE | (bg & QR_RGB_MASK);
            } else {
                u32 ia = RGBA_MAX - a;
                u32 fr = (fg >> 16) & BYTE_MASK;
                u32 fg_c = (fg >> 8) & BYTE_MASK;
                u32 fb = fg & BYTE_MASK;
                u32 br = (bg >> 16) & BYTE_MASK;
                u32 bg_c = (bg >> 8) & BYTE_MASK;
                u32 bb = bg & BYTE_MASK;
                u32 r = (fr * a + br * ia + QR_ALPHA_ROUND) / RGBA_MAX;
                u32 g = (fg_c * a + bg_c * ia + QR_ALPHA_ROUND) / RGBA_MAX;
                u32 b = (fb * a + bb * ia + QR_ALPHA_ROUND) / RGBA_MAX;
                dst_row[x] = QR_ALPHA_OPAQUE | (r << 16) | (g << 8) | b;
            }
        }
    }
}

b32 qr_poll_events(AppState *app, BrowserTab *tab, const HistoryEntry *cur_entry, f64 now_sec) {
    if (!app) return 0;
    b32 any = 0;

    /* 1. Handle OS file drag-and-drop onto window or Quick Reply drop area */
    char drop_path[PATH_CAP];
    i32 drop_x = 0;
    i32 drop_y = 0;
    if (os_window_take_drop(drop_path, (isize)sizeof(drop_path), &drop_x, &drop_y) && drop_path[0]) {
        (void)drop_x;
        (void)drop_y;
        if (cur_entry && cur_entry->board[0]) {
            qr_open_for_tab(app, tab, cur_entry, 0);
            if (app->qr) {
                qr_set_status(app->qr, 0, "Loading dropped file…");
                (void)chan_qr_load_file_async(drop_path);
                any = 1;
            }
        }
    }

    /* 2. Poll completed async Quick Reply worker events */
    ArenaTemp scratch = scratch_begin(0, 0);
    ChanQrEvent *ev = arena_new(scratch.arena, ChanQrEvent);
    while (ev && chan_qr_poll_event(ev)) {
        any = 1;
        QuickReplyState *qr = qr_ensure(app);
        if (!qr) {
            chan_qr_event_free(ev);
            continue;
        }
        if (ev->kind == CHAN_QR_EV_FILE) {
            if (ev->ok) {
                qr_clear_file(qr);
                qr->has_file = 1;
                cstr_copy_cstr(qr->file_path, (isize)sizeof(qr->file_path), ev->file_path);
                qr->file_size = ev->file_size;
                qr->file_is_video = ev->is_video;
                qr->preview = ev->preview;
                mem_zero(&ev->preview, sizeof(ev->preview));
                textbox_set(&qr->fname_box, str_from_cstr(ev->file_name));
                qr_set_status(qr, 0, "Attached %s", ev->file_name);
            } else {
                qr_set_status(qr, 1, "%s", ev->error[0] ? ev->error : "Failed to attach file");
            }
        } else if (ev->kind == CHAN_QR_EV_CAPTCHA) {
            if (ev->req_id == qr->cap_req_id || qr->cap_req_id == 0) {
                qr->cap_loading = 0;
                if (ev->cd_sec > 0) {
                    qr->cap_cd_until = now_sec + (f64)ev->cd_sec;
                }
                if (ev->ok && ev->challenge[0]) {
                    qr_clear_captcha(qr);
                    cstr_copy_cstr(qr->challenge, (isize)sizeof(qr->challenge), ev->challenge);
                    qr->cap_ready = 1;
                    qr->cap_noop = ev->noop;
                    qr->cap_expires_at = (ev->ttl_sec > 0) ? (now_sec + (f64)ev->ttl_sec) : (now_sec + QR_DEFAULT_TTL_SEC);
                    qr->cap_img = ev->cap_img;
                    qr->cap_bg = ev->cap_bg;
                    mem_zero(&ev->cap_img, sizeof(ev->cap_img));
                    mem_zero(&ev->cap_bg, sizeof(ev->cap_bg));
                    qr->slider_val = 0.0f;
                    qr->comp_dx = IDX_NONE;
                    qr_rebuild_captcha_composite(qr);
                    if (ev->noop) {
                        qr_set_status(qr, 0, "4chan Pass active — ready to post");
                    } else {
                        qr_set_status(qr, 0, "Align slider & type CAPTCHA");
                        app->focus = FOCUS_QR_CAPTCHA;
                        qr->just_focused = 1;
                    }
                } else if (ev->cd_sec > 0) {
                    qr_set_status(qr, 1, "CAPTCHA cooldown: wait %ds", ev->cd_sec);
                } else {
                    qr_set_status(qr, 1, "%s", ev->error[0] ? ev->error : "CAPTCHA load failed");
                }
            }
        } else if (ev->kind == CHAN_QR_EV_POST_DONE) {
            if (ev->req_id == qr->post_req_id || qr->post_req_id == 0) {
                qr->submitting = 0;
                qr->post_req_id = 0;
                qr_clear_captcha(qr);
                if (ev->ok) {
                    textarea_clear(&qr->comment_area);
                    textbox_clear(&qr->subject_box);
                    qr_clear_file(qr);
                    if (ev->post_no > 0) {
                        qr_set_status(qr, 0, "Posted >>%lld!", ev->post_no);
                        app_set_status(app, "Posted >>%lld to /%s/", ev->post_no, ev->board);
                    } else {
                        qr_set_status(qr, 0, "Post successful!");
                        app_set_status(app, "Post successful on /%s/", ev->board);
                    }
                    if (tab && cur_entry && cur_entry->kind == VIEW_THREAD &&
                        cur_entry->thread_no == qr->thread_no && qr->thread_no > 0) {
                        if (ev->post_no > 0) tab->pending_scroll_post = ev->post_no;
                        tab_fetch_current(app, app->active_tab, 1);
                    } else if (qr->thread_no == 0 && ev->thread_no > 0 && ev->board[0]) {
                        tab_navigate_thread(app, app->active_tab, ev->board, ev->thread_no, STR_EMPTY, ev->post_no);
                        qr->thread_no = ev->thread_no;
                    }
                } else {
                    qr_set_status(qr, 1, "%s", ev->error[0] ? ev->error : "Post failed");
                }
            }
        }
        chan_qr_event_free(ev);
    }
    scratch_end(scratch);
    return any;
}

f64 app_qr_next_timer_sec(const AppState *app) {
    if (!app || !app->qr_open || !app->qr) return 0.0;
    const QuickReplyState *qr = app->qr;
    f64 now = app->last_time_sec;
    if ((qr->cap_ready && qr->cap_expires_at > now) || qr->cap_cd_until > now) {
        return now + 1.0;
    }
    return 0.0;
}

static void qr_cycle_focus(AppState *app, const QuickReplyState *qr, b32 backwards) {
    FocusedInput order[QR_FOCUS_ORDER_CAP];
    i32 n = 0;
    order[n++] = FOCUS_QR_NAME;
    order[n++] = FOCUS_QR_OPTIONS;
    if (qr->thread_no == 0) order[n++] = FOCUS_QR_SUBJECT;
    order[n++] = FOCUS_QR_COMMENT;
    if (qr->has_file) order[n++] = FOCUS_QR_FILENAME;
    order[n++] = FOCUS_QR_CAPTCHA;

    i32 cur = 0;
    for (i32 i = 0; i < n; ++i) {
        if (order[i] == app->focus) {
            cur = i;
            break;
        }
    }
    i32 next = (cur + (backwards ? (n - 1) : 1)) % n;
    app->focus = order[next];
}

b32 qr_handle_input(AppState *app, BrowserTab *tab, const OS_Input *inp, f64 now_sec, b32 *out_needs_redraw) {
    (void)tab;
    if (!app || !app->qr_open || !app->qr || !focus_is_qr(app->focus) || !inp) return 0;
    QuickReplyState *qr = app->qr;

    /* Handle Tab / Shift+Tab focus cycling before textbox input */
    for (isize i = 0; i < inp->key_count; ++i) {
        if (inp->keys[i].key == OS_KEY_TAB && !(inp->keys[i].mods & (OS_MOD_CTRL | OS_MOD_ALT))) {
            qr_cycle_focus(app, qr, (inp->keys[i].mods & OS_MOD_SHIFT) != 0);
            if (out_needs_redraw) *out_needs_redraw = 1;
            return 1;
        }
    }

    b32 submit = 0;
    b32 changed = 0;
    if (app->focus == FOCUS_QR_NAME) {
        changed = textbox_handle_input(&qr->name_box, inp, &app->frame, &submit);
    } else if (app->focus == FOCUS_QR_OPTIONS) {
        changed = textbox_handle_input(&qr->options_box, inp, &app->frame, &submit);
    } else if (app->focus == FOCUS_QR_SUBJECT) {
        changed = textbox_handle_input(&qr->subject_box, inp, &app->frame, &submit);
    } else if (app->focus == FOCUS_QR_FILENAME) {
        changed = textbox_handle_input(&qr->fname_box, inp, &app->frame, &submit);
    } else if (app->focus == FOCUS_QR_CAPTCHA) {
        changed = textbox_handle_input(&qr->captcha_box, inp, &app->frame, &submit);
    } else if (app->focus == FOCUS_QR_COMMENT) {
        f32 z = app->zoom;
        i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
        i32 pw = ui_sc(z, QR_PANEL_W_DP, QR_PANEL_MIN_W);
        i32 wrap_w = i32_max(BASE_TA_MIN_WRAP_W, pw - ui_sc(z, QR_PAD_DP, QR_PAD_MIN) * 2 - QR_WRAP_INSET_PX);
        changed = textarea_handle_input(&qr->comment_area, inp, &app->frame, f12, wrap_w, now_sec, &submit);
    }
    if (submit) {
        qr_submit_post(app, qr, now_sec);
        changed = 1;
    }
    if ((changed || inp->key_count > 0 || inp->text_len > 0) && out_needs_redraw) {
        *out_needs_redraw = 1;
    }
    return 1;
}

static i32 qr_calc_panel_h(const AppState *app, const QuickReplyState *qr, f32 z) {
    i32 pad = ui_sc(z, QR_PAD_DP, QR_PAD_MIN);
    i32 gap = ui_sc(z, QR_GAP_DP, QR_GAP_MIN);
    i32 hdr_h = ui_sc(z, QR_HDR_H_DP, QR_HDR_MIN_H);
    i32 row_h = ui_sc(z, QR_ROW_H_DP, QR_ROW_MIN_H);
    i32 com_h = ui_sc(z, QR_COMMENT_H_DP, QR_COMMENT_MIN_H);
    i32 drop_h = ui_sc(z, QR_DROP_H_DP, QR_DROP_MIN_H);
    i32 cap_h = ui_sc(z, QR_CAP_IMG_H_DP, QR_CAP_IMG_MIN_H);
    i32 sld_h = ui_sc(z, QR_SLIDER_H_DP, QR_SLIDER_MIN_H);
    i32 foot_h = ui_sc(z, QR_FOOT_H_DP, QR_FOOT_MIN_H);
    (void)app;

    i32 h = hdr_h + pad * 2 + 2;
    h += row_h + gap;                                  /* Name + Options */
    if (qr->thread_no == 0) h += row_h + gap;          /* Subject (new thread) */
    h += com_h + gap;                                  /* Multiline comment */
    h += drop_h + gap;                                 /* Attach / drop zone */
    if (qr->has_file) h += row_h + gap;                /* Custom filename + Spoiler */
    h += cap_h + gap + sld_h + gap + row_h + gap;      /* CAPTCHA preview + slider + input */
    h += foot_h;                                       /* Status + Submit */
    return h;
}

Rect qr_panel_rect(const AppState *app, i32 win_w, i32 win_h, i32 top_y, i32 status_h) {
    Rect empty = {0};
    if (!app || !app->qr_open || !app->qr) return empty;
    const QuickReplyState *qr = app->qr;
    f32 z = app->zoom;
    i32 pw = i32_min(ui_sc(z, QR_PANEL_W_DP, QR_PANEL_MIN_W), i32_max(QR_PANEL_MIN_W, win_w - QR_PANEL_EDGE_PAD * 2));
    i32 max_h = i32_max(QR_PANEL_MIN_H, win_h - top_y - status_h - QR_PANEL_EDGE_PAD * 2);
    i32 ph = i32_min(qr_calc_panel_h(app, qr, z), max_h);

    i32 x = qr->has_pos ? qr->x : (win_w - pw - QR_PANEL_EDGE_PAD * 2);
    i32 y = qr->has_pos ? qr->y : (win_h - status_h - ph - QR_PANEL_EDGE_PAD);
    Rect bounds = rect_make(0, top_y, win_w, i32_max(1, win_h - top_y - status_h));
    return rect_clamp_in(rect_make(x, y, pw, ph), bounds, QR_PANEL_EDGE_PAD);
}

static void qr_draw_captcha_section(ChanUi *ui, QuickReplyState *qr, UiFrame *qf, Rect *body,
                                    i32 f11, i32 f12, i32 gap, i32 row_h, ChromeAnchors *ca) {
    AppState *app = ui->app;
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);

    i32 cap_h = ui_sc(z, QR_CAP_IMG_H_DP, QR_CAP_IMG_MIN_H);
    i32 sld_h = ui_sc(z, QR_SLIDER_H_DP, QR_SLIDER_MIN_H);
    Rect cap_r = rect_cut_top(body, cap_h);
    (void)rect_cut_top(body, gap);
    Rect sld_r = rect_cut_top(body, sld_h);
    (void)rect_cut_top(body, gap);
    Rect inp_row = rect_cut_top(body, row_h);
    (void)rect_cut_top(body, gap);

    /* 1. CAPTCHA preview canvas */
    b32 cap_hot = chan_qr_captcha_begin(c, inp, qf->allow_input, cap_r);
    draw_rect_fill(c, cap_r, rgb_hex(QR_CAP_EMPTY_HEX));
    b32 expired = (qr->cap_ready && !qr->cap_noop && qr->cap_expires_at > 0.0 && ui->now_sec >= qr->cap_expires_at);
    if (expired) {
        qr_clear_captcha(qr);
        qr_set_status(qr, 1, "CAPTCHA expired — click Get to reload");
    }

    if (qr->cap_ready && !qr->cap_noop && qr->cap_img.pixels && qr->cap_img.w > 0 && qr->cap_img.h > 0) {
        qr_rebuild_captcha_composite(qr);
        if (qr->comp_pixels) {
            Rect inner = rect_pad(cap_r, 1);
            f32 sc = f32_min((f32)inner.w / (f32)qr->comp_w, (f32)inner.h / (f32)qr->comp_h);
            i32 dw = i32_max(1, (i32)((f32)qr->comp_w * sc + QR_HALF_BIAS));
            i32 dh = i32_max(1, (i32)((f32)qr->comp_h * sc + QR_HALF_BIAS));
            Rect dst = rect_make(inner.x + (inner.w - dw) / 2, inner.y + (inner.h - dh) / 2, dw, dh);
            draw_image_scaled_uncached(c, qr->comp_pixels, qr->comp_w, qr->comp_h, dst);
        }
    } else {
        Str msg = STR("Click 'Get' to load 4chan CAPTCHA");
        if (qr->cap_loading) msg = STR("Loading CAPTCHA…");
        else if (qr->cap_noop || app->pass_cookie[0]) msg = STR("4chan Pass active (no CAPTCHA needed)");
        else if (qr->cap_cd_until > ui->now_sec) {
            i32 rem = (i32)(qr->cap_cd_until - ui->now_sec + QR_CEIL_BIAS);
            msg = str_fmt(&app->frame, "CAPTCHA cooldown — wait %ds", rem);
        }
        i32 tw = os_text_width(OS_FONT_REGULAR, f11, msg);
        canvas_push_clip(c, rect_pad(cap_r, 2));
        draw_text(c, OS_FONT_REGULAR, f11, cap_r.x + i32_max(QR_TEXT_MIN_PAD, (cap_r.w - tw) / 2),
                  cap_r.y + (cap_r.h - fm11.line_height) / 2, msg, th->muted_text);
        canvas_pop_clip(c);
    }
    draw_rect_outline(c, cap_r, cap_hot ? th->quotelink : th->input_border, 1);
    if (cap_hot) {
        *qf->cursor = OS_CURSOR_HAND;
        if (inp->btn_pressed[OS_MBTN_LEFT] && !qr->cap_loading) {
            qr_request_captcha(app, qr, ui->now_sec);
            *ui->f.needs_redraw = 1;
        }
    }
    chan_qr_captcha_end(c);

    /* 2. Manual alignment slider */
    b32 has_bg_slide = (qr->cap_ready && !qr->cap_noop && qr->cap_bg.pixels && qr->cap_bg.w > qr->cap_img.w);
    if (has_bg_slide) {
        f32 new_val = qr->slider_val;
        if (ui_slider(qf, sld_r, qr->slider_val, 0.0f, 1.0f, &qr->slider_dragging, &new_val)) {
            qr->slider_val = f32_clamp(0.0f, new_val, 1.0f);
            qr_rebuild_captcha_composite(qr);
            *ui->f.needs_redraw = 1;
        }
    } else {
        Str hint = STR("Slider aligns CAPTCHA background once loaded");
        canvas_push_clip(c, sld_r);
        draw_text(c, OS_FONT_REGULAR, f11, sld_r.x, sld_r.y + (sld_r.h - fm11.line_height) / 2, hint, th->muted_text);
        canvas_pop_clip(c);
    }

    /* 3. Answer textbox + Get/Reload button + TTL readout */
    Str btn_lbl = qr->cap_ready ? STR("Reload") : STR("Get");
    i32 ttl_rem = (qr->cap_ready && !qr->cap_noop && qr->cap_expires_at > ui->now_sec)
                      ? (i32)(qr->cap_expires_at - ui->now_sec)
                      : 0;
    if (ttl_rem > 0) {
        btn_lbl = str_fmt(&app->frame, "%ds", ttl_rem);
    }
    i32 get_w = i32_max(ui_sc(z, QR_BTN_W_DP, QR_BTN_MIN_W), os_text_width(OS_FONT_REGULAR, f12, btn_lbl) + QR_BTN_TEXT_PAD);
    Rect get_r = rect_cut_right(&inp_row, get_w);
    (void)rect_cut_right(&inp_row, gap);
    b32 can_get = (!qr->cap_loading && qr->cap_cd_until <= ui->now_sec);
    if (ui_button(qf, get_r, btn_lbl, f12, can_get, 0, 0, 0).clicked) {
        qr_request_captcha(app, qr, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }
    if (ui_textbox(qf, inp_row, &qr->captcha_box, STR("Type CAPTCHA…"), app->focus == FOCUS_QR_CAPTCHA)) {
        ca->textbox_clicked = 1;
        app->focus = FOCUS_QR_CAPTCHA;
        *ui->f.needs_redraw = 1;
    }
}

void draw_qr_panel(ChanUi *ui, BrowserTab *tab, const HistoryEntry *cur_entry, ChromeAnchors *ca) {
    AppState *app = ui->app;
    if (!app->qr_open || !app->qr) return;
    QuickReplyState *qr = app->qr;
    qr_sync_target(qr, cur_entry);
    if (qr->just_focused) {
        ca->textbox_clicked = 1;
        qr->just_focused = 0;
    }
    SwCanvas *c = ui->f.c;
    const OS_Input *inp = ui->f.inp;
    const ThemePalette *th = ui->th;
    f32 z = ui->f.scale;

    i32 f11 = ui_font_px(z, app->tw.font_ui_xs);
    i32 f12 = ui_font_px(z, app->tw.font_ui_sm);
    OS_FontMetrics fm11 = os_font_metrics(OS_FONT_REGULAR, f11);
    OS_FontMetrics fm12 = os_font_metrics(OS_FONT_BOLD, f12);

    Rect panel = qr_panel_rect(app, c->w, c->h, ca->content_y, ca->status_h);
    ca->qr_rect = panel;

    /* Handle active titlebar dragging */
    if (qr->dragging) {
        if (inp->btn_down[OS_MBTN_LEFT]) {
            qr->has_pos = 1;
            qr->x = inp->mouse_x - qr->drag_off_x;
            qr->y = inp->mouse_y - qr->drag_off_y;
            panel = qr_panel_rect(app, c->w, c->h, ca->content_y, ca->status_h);
            ca->qr_rect = panel;
            *ui->f.needs_redraw = 1;
        } else {
            qr->dragging = 0;
        }
    }

    UiFrame qf = ui->f;
    qf.allow_input = (app->popover == POP_NONE && !ca->autoscroll_swallow);

    chan_surface_begin(c, CHAN_WT_QR_PANEL, STR("quick_reply"), panel, UI_WF_NONE);
    draw_rect_fill(c, rect_make(panel.x + QR_SHADOW_OFF, panel.y + QR_SHADOW_OFF, panel.w, panel.h),
                   rgba(0, 0, 0, QR_SHADOW_ALPHA));
    draw_rect_fill(c, panel, th->bar_bg);
    draw_rect_outline(c, panel, th->preview_border, 1);

    Rect inner = rect_pad(panel, 1);
    i32 pad = ui_sc(z, QR_PAD_DP, QR_PAD_MIN);
    i32 gap = ui_sc(z, QR_GAP_DP, QR_GAP_MIN);
    i32 hdr_h = ui_sc(z, QR_HDR_H_DP, QR_HDR_MIN_H);
    i32 row_h = ui_sc(z, QR_ROW_H_DP, QR_ROW_MIN_H);
    i32 xbtn_w = ui_sc(z, QR_XBTN_W_DP, QR_XBTN_MIN_W);

    /* ---- Draggable Header Bar ---- */
    Rect hdr = rect_cut_top(&inner, hdr_h);
    draw_rect_fill(c, hdr, th->tab_bg);
    draw_rect_fill(c, rect_get_bottom(hdr, 1), th->bar_border);
    Rect hdr_row = rect_make(hdr.x, hdr.y, hdr.w, hdr.h - 1);
    Rect close_r = rect_cut_right(&hdr_row, xbtn_w + QR_ICON_EXTRA_W);
    Rect close_btn = rect_pad(close_r, 2);
    if (ui_icon_button(&qf, close_btn, DRAW_ICON_CLOSE, 1, 0, 0, 0).clicked) {
        qr_close(app);
        *ui->f.needs_redraw = 1;
        chan_surface_end(c);
        return;
    }
    i32 web_w = os_text_width(OS_FONT_REGULAR, f11, STR("Browser")) + QR_BTN_TEXT_PAD;
    Rect web_r = rect_pad(rect_cut_right(&hdr_row, web_w), 2);
    if (ui_button(&qf, web_r, STR("Browser"), f11, qr->board[0] != 0, 0, 0, 0).clicked) {
        qr_open_in_browser(qr);
        *ui->f.needs_redraw = 1;
    }

    b32 drag_hot = chan_qr_drag_begin(c, inp, qf.allow_input, hdr_row);
    if (drag_hot) {
        *qf.cursor = OS_CURSOR_HAND;
        if (inp->btn_pressed[OS_MBTN_LEFT]) {
            qr->dragging = 1;
            qr->has_pos = 1;
            qr->x = panel.x;
            qr->y = panel.y;
            qr->drag_off_x = inp->mouse_x - panel.x;
            qr->drag_off_y = inp->mouse_y - panel.y;
        }
    }
    Str title = (qr->thread_no > 0)
                    ? str_fmt(&app->frame, "Reply to /%s/ #%lld", qr->board, qr->thread_no)
                    : str_fmt(&app->frame, "New Thread on /%s/", qr->board);
    canvas_push_clip(c, rect_pad_xy(hdr_row, pad, 0));
    draw_text(c, OS_FONT_BOLD, f12, hdr_row.x + pad, hdr_row.y + (hdr_row.h - fm12.line_height) / 2, title, th->text);
    canvas_pop_clip(c);
    chan_qr_drag_end(c);

    /* ---- Body Fields (or "Not Working" Warning Overlay) ---- */
    Rect body = rect_pad(inner, pad);
    if (!qr->warn_dismissed) {
        qr_draw_warning_overlay(ui, qr, &qf, body, f11, f12, gap, row_h);
        chan_surface_end(c);
        (void)tab;
        (void)cur_entry;
        return;
    }

    /* Name & Options */
    Rect row1 = rect_cut_top(&body, row_h);
    (void)rect_cut_top(&body, gap);
    i32 half_w = (row1.w - gap) / 2;
    Rect name_r = rect_cut_left(&row1, half_w);
    (void)rect_cut_left(&row1, gap);
    if (ui_textbox(&qf, name_r, &qr->name_box, STR("Name"), app->focus == FOCUS_QR_NAME)) {
        ca->textbox_clicked = 1;
        app->focus = FOCUS_QR_NAME;
        *ui->f.needs_redraw = 1;
    }
    if (ui_textbox(&qf, row1, &qr->options_box, STR("Options (sage)"), app->focus == FOCUS_QR_OPTIONS)) {
        ca->textbox_clicked = 1;
        app->focus = FOCUS_QR_OPTIONS;
        *ui->f.needs_redraw = 1;
    }

    /* Subject (New Thread only) */
    if (qr->thread_no == 0) {
        Rect sub_r = rect_cut_top(&body, row_h);
        (void)rect_cut_top(&body, gap);
        if (ui_textbox(&qf, sub_r, &qr->subject_box, STR("Subject"), app->focus == FOCUS_QR_SUBJECT)) {
            ca->textbox_clicked = 1;
            app->focus = FOCUS_QR_SUBJECT;
            *ui->f.needs_redraw = 1;
        }
    }

    /* Footer + CAPTCHA + File area reserve from bottom so Comment stretches naturally */
    i32 foot_h = ui_sc(z, QR_FOOT_H_DP, QR_FOOT_MIN_H);
    i32 cap_total_h = ui_sc(z, QR_CAP_IMG_H_DP, QR_CAP_IMG_MIN_H) +
                      ui_sc(z, QR_SLIDER_H_DP, QR_SLIDER_MIN_H) + row_h + gap * QR_CAP_GAPS;
    i32 drop_h = ui_sc(z, QR_DROP_H_DP, QR_DROP_MIN_H);
    i32 file_extra = qr->has_file ? (row_h + gap) : 0;
    i32 below_h = drop_h + gap + file_extra + cap_total_h + foot_h;
    i32 com_avail = body.h - below_h - gap;
    i32 com_h = i32_min(ui_sc(z, QR_COMMENT_H_DP, QR_COMMENT_MIN_H), i32_max(row_h, com_avail));
    if (com_avail > com_h) com_h = com_avail;
    Rect com_r = rect_cut_top(&body, com_h);
    (void)rect_cut_top(&body, gap);

    if (ui_textarea(&qf, &app->frame, com_r, &qr->comment_area, f12,
                    STR("Comment (Ctrl+Enter to post)…"), app->focus == FOCUS_QR_COMMENT,
                    th->greentext, th->quotelink, ui->now_sec, &ca->scroll_consumed)) {
        ca->textbox_clicked = 1;
        app->focus = FOCUS_QR_COMMENT;
        *ui->f.needs_redraw = 1;
    }

    /* ---- File Attachment / Drag-and-Drop Slot ---- */
    Rect drop_row = rect_cut_top(&body, drop_h);
    (void)rect_cut_top(&body, gap);
    b32 drop_hover_os = os_window_is_drop_hovering(0, 0);
    Rect clear_r = {0};
    if (qr->has_file) {
        clear_r = rect_cut_right(&drop_row, xbtn_w + QR_ICON_EXTRA_W);
        (void)rect_cut_right(&drop_row, gap);
        if (ui_icon_button(&qf, rect_center_y(clear_r, i32_min(clear_r.h, row_h)),
                           DRAW_ICON_CLOSE, 1, 0, 0, 0).clicked) {
            qr_clear_file(qr);
            *ui->f.needs_redraw = 1;
        }
    }

    b32 dz_hot = chan_qr_dropzone_begin(c, inp, qf.allow_input, drop_row);
    Color dz_bg = drop_hover_os ? th->reply_hl_bg : (dz_hot ? th->card_hover_bg : th->input_bg);
    draw_rect_fill(c, drop_row, dz_bg);
    draw_rect_outline(c, drop_row, (drop_hover_os || dz_hot) ? th->quotelink : th->input_border, 1);

    Rect dz_in = rect_pad_xy(drop_row, pad, QR_TEXT_MIN_PAD);
    if (qr->has_file) {
        i32 th_sz = i32_clamp(QR_THUMB_MIN_SZ, dz_in.h, dz_in.h);
        Rect thumb_r = rect_cut_left(&dz_in, th_sz);
        (void)rect_cut_left(&dz_in, pad);
        if (qr->preview.pixels && qr->preview.w > 0 && qr->preview.h > 0) {
            f32 sc = f32_min((f32)thumb_r.w / (f32)qr->preview.w, (f32)thumb_r.h / (f32)qr->preview.h);
            i32 dw = i32_max(1, (i32)((f32)qr->preview.w * sc + QR_HALF_BIAS));
            i32 dh = i32_max(1, (i32)((f32)qr->preview.h * sc + QR_HALF_BIAS));
            draw_image_scaled(c, qr->preview.pixels, qr->preview.w, qr->preview.h,
                              rect_make(thumb_r.x + (thumb_r.w - dw) / 2, thumb_r.y + (thumb_r.h - dh) / 2, dw, dh));
        } else {
            draw_rect_fill(c, thumb_r, th->bar_bg);
            Str tag = qr->file_is_video ? STR("VID") : STR("IMG");
            i32 tw = os_text_width(OS_FONT_BOLD, f11, tag);
            draw_text(c, OS_FONT_BOLD, f11, thumb_r.x + (thumb_r.w - tw) / 2,
                      thumb_r.y + (thumb_r.h - fm11.line_height) / 2, tag, th->quotelink);
        }
        draw_rect_outline(c, thumb_r, th->bar_border, 1);
        Str sz_s = (qr->file_size >= (i64)QR_BYTES_PER_KB * QR_BYTES_PER_KB)
                       ? str_fmt(&app->frame, "%.2f MB — click to change", (f64)qr->file_size / QR_BYTES_PER_MB)
                       : str_fmt(&app->frame, "%lld KB — click to change", (qr->file_size + QR_KB_ROUND_HALF) / QR_BYTES_PER_KB);
        canvas_push_clip(c, dz_in);
        draw_text(c, OS_FONT_REGULAR, f11, dz_in.x, dz_in.y + (dz_in.h - fm11.line_height) / 2, sz_s, th->text);
        canvas_pop_clip(c);
    } else {
        Str dz_lbl = drop_hover_os ? STR("Drop image or video here!") : STR("Attach image / video (click or drag & drop)");
        i32 tw = os_text_width(OS_FONT_REGULAR, f11, dz_lbl);
        canvas_push_clip(c, dz_in);
        draw_text(c, OS_FONT_REGULAR, f11, dz_in.x + i32_max(0, (dz_in.w - tw) / 2),
                  dz_in.y + (dz_in.h - fm11.line_height) / 2, dz_lbl, drop_hover_os ? th->quotelink : th->muted_text);
        canvas_pop_clip(c);
    }
    if (dz_hot) {
        *qf.cursor = OS_CURSOR_HAND;
        if (inp->btn_pressed[OS_MBTN_LEFT]) {
            (void)chan_qr_pick_file_async();
            *ui->f.needs_redraw = 1;
        }
    }
    chan_qr_dropzone_end(c);

    /* Custom filename + Spoiler checkbox when file attached */
    if (qr->has_file) {
        Rect fn_row = rect_cut_top(&body, row_h);
        (void)rect_cut_top(&body, gap);
        Rect sp_r = rect_cut_right(&fn_row, ui_sc(z, QR_SPOILER_W_DP, QR_BTN_MIN_W));
        (void)rect_cut_right(&fn_row, gap);
        if (ui_checkbox(&qf, sp_r, STR("Spoiler"), f11, qr->spoiler)) {
            qr->spoiler = !qr->spoiler;
            *ui->f.needs_redraw = 1;
        }
        if (ui_textbox(&qf, fn_row, &qr->fname_box, STR("Filename"), app->focus == FOCUS_QR_FILENAME)) {
            ca->textbox_clicked = 1;
            app->focus = FOCUS_QR_FILENAME;
            *ui->f.needs_redraw = 1;
        }
    }

    /* ---- Manual 4chan CAPTCHA Section ---- */
    qr_draw_captcha_section(ui, qr, &qf, &body, f11, f12, gap, row_h, ca);

    /* ---- Footer: Status, Char Counter, Submit ---- */
    Rect foot = rect_cut_top(&body, foot_h);
    Str sub_lbl = qr->submitting ? STR("Posting…") : (qr->thread_no > 0 ? STR("Post") : STR("New Thread"));
    i32 sub_w = i32_max(ui_sc(z, QR_BTN_W_DP, QR_BTN_MIN_W), os_text_width(OS_FONT_BOLD, f12, sub_lbl) + QR_SUB_TEXT_PAD);
    Rect sub_r = rect_cut_right(&foot, sub_w);
    (void)rect_cut_right(&foot, gap);
    if (ui_button(&qf, sub_r, sub_lbl, f12, !qr->submitting, 0, 1, 0).clicked) {
        qr_submit_post(app, qr, ui->now_sec);
        *ui->f.needs_redraw = 1;
    }

    Str cnt_s = str_fmt(&app->frame, "%lld/%d", (i64)qr->comment_area.len, (i32)QR_MAX_COMMENT_LEN);
    i32 cnt_w = os_text_width(OS_FONT_REGULAR, f11, cnt_s);
    Rect cnt_r = rect_cut_right(&foot, cnt_w);
    Color cnt_col = (qr->comment_area.len > QR_MAX_COMMENT_LEN) ? th->capcode : th->muted_text;
    draw_text(c, OS_FONT_REGULAR, f11, cnt_r.x, cnt_r.y + (cnt_r.h - fm11.line_height) / 2, cnt_s, cnt_col);
    (void)rect_cut_right(&foot, gap);

    if (foot.w > QR_STATUS_MIN_W && qr->status_msg[0]) {
        canvas_push_clip(c, foot);
        Color scol = qr->status_is_err ? th->capcode : th->greentext;
        draw_text(c, OS_FONT_REGULAR, f11, foot.x, foot.y + (foot.h - fm11.line_height) / 2,
                  str_from_cstr(qr->status_msg), scol);
        canvas_pop_clip(c);
    }

    chan_surface_end(c);
    (void)tab;
    (void)cur_entry;
}
