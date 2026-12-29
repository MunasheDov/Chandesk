#pragma once

/*
 * Linux X11 Multi-Format Clipboard & INCR Selection Transfer (Pure C11).
 * Included directly from platform/os_linux_x11.c after g_win and g_x11 definitions.
 */

static void x11_clipboard_free_owned(void) {
    os_mem_free(g_win.clip_owned);
    g_win.clip_owned = 0;
    g_win.clip_owned_len = 0;
    for (i32 i = 0; i < CLIP_FMT_COUNT; ++i) {
        os_mem_free(g_win.clip[i].data);
        g_win.clip[i].data = 0;
        g_win.clip[i].len = 0;
    }
    g_win.clip_mode = X11_CLIP_NONE;
}

static void x11_clipboard_clear_pending(void) {
    pthread_mutex_lock(&g_clip_mu);
    for (i32 i = 0; i < CLIP_FMT_COUNT; ++i) {
        os_mem_free(g_pending_clip.clip[i].data);
        g_pending_clip.clip[i].data = 0;
        g_pending_clip.clip[i].len = 0;
    }
    g_pending_clip.has_media = 0;
    pthread_mutex_unlock(&g_clip_mu);
}

static void x11_clipboard_apply_pending(void) {
    pthread_mutex_lock(&g_clip_mu);
    b32 has = g_pending_clip.has_media;
    ClipBlob next[CLIP_FMT_COUNT] = {0};
    g_pending_clip.has_media = 0;
    for (i32 i = 0; i < CLIP_FMT_COUNT; ++i) {
        next[i] = g_pending_clip.clip[i];
        g_pending_clip.clip[i].data = 0;
        g_pending_clip.clip[i].len = 0;
    }
    pthread_mutex_unlock(&g_clip_mu);

    if (!has) return;
    x11_clipboard_free_owned();
    for (i32 i = 0; i < CLIP_FMT_COUNT; ++i) g_win.clip[i] = next[i];
    g_win.clip_mode = X11_CLIP_MEDIA;
    g_win.clip_time = g_win.last_event_time ? g_win.last_event_time : CurrentTime;
    if (g_win.dpy && g_win.win) {
        g_x11.set_selection_owner(g_win.dpy, g_win.atom_clipboard, g_win.win, CurrentTime);
        g_x11.flush(g_win.dpy);
    }
}

static void clip_assign_or_free(ClipBlob *dst, u8 *buf, isize len) {
    if (buf && len > 0 && !dst->data) {
        dst->data = buf;
        dst->len = len;
    } else {
        os_mem_free(buf);
    }
}

void os_clipboard_set_media(u8 *png, isize png_len, u8 *bmp, isize bmp_len,
                            u8 *orig, isize orig_len, OS_MediaMime orig_mime) {
    ClipBlob blobs[CLIP_FMT_COUNT] = {0};
    clip_assign_or_free(&blobs[CLIP_PNG], png, png_len);
    clip_assign_or_free(&blobs[CLIP_BMP], bmp, bmp_len);

    if (orig_mime == OS_MIME_GIF)       clip_assign_or_free(&blobs[CLIP_GIF],  orig, orig_len);
    else if (orig_mime == OS_MIME_JPEG) clip_assign_or_free(&blobs[CLIP_JPEG], orig, orig_len);
    else if (orig_mime == OS_MIME_PNG)  clip_assign_or_free(&blobs[CLIP_PNG],  orig, orig_len);
    else if (orig_mime == OS_MIME_BMP)  clip_assign_or_free(&blobs[CLIP_BMP],  orig, orig_len);
    else                                os_mem_free(orig);

    pthread_mutex_lock(&g_clip_mu);
    b32 any = 0;
    for (i32 i = 0; i < CLIP_FMT_COUNT; ++i) {
        os_mem_free(g_pending_clip.clip[i].data);
        g_pending_clip.clip[i] = blobs[i];
        if (blobs[i].data && blobs[i].len > 0) any = 1;
    }
    g_pending_clip.has_media = any;
    pthread_mutex_unlock(&g_clip_mu);
    os_wake_event_loop();
}

void os_clipboard_set(Str text) {
    x11_clipboard_clear_pending();
    x11_clipboard_free_owned();
    if (text.len > 0 && text.data) {
        g_win.clip_owned = (char *)os_mem_alloc((usize)text.len + 1u);
        if (g_win.clip_owned) {
            mem_copy(g_win.clip_owned, text.data, (usize)text.len);
            g_win.clip_owned[text.len] = 0;
            g_win.clip_owned_len = text.len;
            g_win.clip_mode = X11_CLIP_TEXT;
            g_win.clip_time = g_win.last_event_time ? g_win.last_event_time : CurrentTime;
        }
    }
    if (g_win.dpy && g_win.win) {
        g_x11.set_selection_owner(g_win.dpy, g_win.atom_clipboard, g_win.win, CurrentTime);
        g_x11.flush(g_win.dpy);
    }
}

Str os_clipboard_get(Arena *scratch) {
    if (!g_win.dpy || !g_win.win || !scratch) return STR_EMPTY;
    if (g_win.clip_mode == X11_CLIP_TEXT && g_win.clip_owned && g_win.clip_owned_len > 0) {
        return str_clone(scratch, str_make(g_win.clip_owned, g_win.clip_owned_len));
    }
    g_x11.convert_selection(g_win.dpy, g_win.atom_clipboard, g_win.atom_utf8,
                            g_win.atom_prop, g_win.win, CurrentTime);
    g_x11.flush(g_win.dpy);
    f64 deadline = os_now_sec() + X11_CLIP_GET_TIMEOUT_SEC;
    struct timespec sleep_ts = { 0, X11_CLIP_GET_SLEEP_NS };
    while (os_now_sec() < deadline) {
        while (g_x11.pending(g_win.dpy) > 0) {
            XEvent ev;
            g_x11.next_event(g_win.dpy, &ev);
            if (ev.type == SelectionNotify) {
                if (ev.xselection.property == None) return STR_EMPTY;
                Atom actual_type = None;
                int actual_fmt = 0;
                unsigned long nitems = 0;
                unsigned long bytes_after = 0;
                unsigned char *prop = 0;
                if (g_x11.get_window_property(g_win.dpy, g_win.win, g_win.atom_prop,
                                              0, X11_CLIP_GET_LEN, True, AnyPropertyType,
                                              &actual_type, &actual_fmt, &nitems,
                                              &bytes_after, &prop) == Success && prop) {
                    Str out = str_clone(scratch, str_make(prop, (isize)nitems));
                    g_x11.xfree(prop);
                    return out;
                }
                return STR_EMPTY;
            }
        }
        nanosleep(&sleep_ts, 0);
    }
    return STR_EMPTY;
}

static void x11_incr_reset(void) {
    os_mem_free(g_win.incr_data);
    g_win.incr_data = 0;
    g_win.incr_state = X11_INCR_IDLE;
    g_win.incr_requestor = 0;
    g_win.incr_property = None;
    g_win.incr_target = None;
    g_win.incr_len = 0;
    g_win.incr_offset = 0;
    g_win.incr_chunk_size = 0;
    g_win.incr_last_sec = 0.0;
}

static void x11_incr_on_property_delete(const XPropertyEvent *pe) {
    if (g_win.incr_state != X11_INCR_SENDING || pe->window != g_win.incr_requestor ||
        pe->atom != g_win.incr_property || pe->state != PropertyDelete) {
        return;
    }
    isize rem = g_win.incr_len - g_win.incr_offset;
    if (rem > 0) {
        isize n = isize_min(rem, g_win.incr_chunk_size);
        const unsigned char *chunk = (const unsigned char *)(g_win.incr_data + g_win.incr_offset);
        g_x11.change_property(g_win.dpy, g_win.incr_requestor, g_win.incr_property, g_win.incr_target,
                              X11_PROP_FMT_8, PropModeReplace, chunk, (int)n);
        g_win.incr_offset += n;
        g_win.incr_last_sec = os_now_sec();
    } else {
        g_x11.change_property(g_win.dpy, g_win.incr_requestor, g_win.incr_property, g_win.incr_target,
                              X11_PROP_FMT_8, PropModeReplace, (const unsigned char *)"", 0);
        x11_incr_reset();
    }
    g_x11.flush(g_win.dpy);
}

static void x11_incr_tick_timeout(void) {
    if (g_win.incr_state == X11_INCR_SENDING &&
        (os_now_sec() - g_win.incr_last_sec) >= X11_CLIP_INCR_TIMEOUT_SEC) {
        x11_incr_reset();
    }
}

static void x11_handle_selection_request(const XSelectionRequestEvent *req) {
    XSelectionEvent resp = {0};
    resp.type = SelectionNotify;
    resp.display = req->display;
    resp.requestor = req->requestor;
    resp.selection = req->selection;
    resp.target = req->target;
    resp.time = req->time;
    resp.property = None;
    Atom prop = (req->property != None) ? req->property : req->target;

    typedef struct {
        Atom    atom;
        ClipFmt fmt;
    } ClipAtomMap;

    const ClipAtomMap kClipMap[] = {
        { g_win.atom_image_gif,   CLIP_GIF  },
        { g_win.atom_image_png,   CLIP_PNG  },
        { g_win.atom_image_bmp,   CLIP_BMP  },
        { g_win.atom_image_xbmp,  CLIP_BMP  },
        { g_win.atom_image_msbmp, CLIP_BMP  },
        { g_win.atom_image_jpeg,  CLIP_JPEG },
        { g_win.atom_image_jpg,   CLIP_JPEG },
    };

    if (req->target == g_win.atom_targets) {
        Atom targets[X11_CLIP_TARGETS_CAP];
        int nt = 0;
        targets[nt++] = g_win.atom_targets;
        if (g_win.atom_timestamp != None) targets[nt++] = g_win.atom_timestamp;
        if (g_win.clip_mode == X11_CLIP_MEDIA) {
            for (isize i = 0; i < countof(kClipMap); ++i) {
                const ClipBlob *cb = &g_win.clip[kClipMap[i].fmt];
                if (cb->data && cb->len > 0) targets[nt++] = kClipMap[i].atom;
            }
        } else if (g_win.clip_mode == X11_CLIP_TEXT && g_win.clip_owned) {
            targets[nt++] = g_win.atom_utf8;
            targets[nt++] = XA_STRING;
            if (g_win.atom_text_plain_utf8 != None) targets[nt++] = g_win.atom_text_plain_utf8;
        }
        g_x11.change_property(g_win.dpy, req->requestor, prop, XA_ATOM, X11_PROP_FMT_32,
                              PropModeReplace, (const unsigned char *)targets, nt);
        resp.property = prop;
    } else if (req->target == g_win.atom_timestamp && g_win.atom_timestamp != None) {
        unsigned long ts = (unsigned long)g_win.clip_time;
        g_x11.change_property(g_win.dpy, req->requestor, prop, XA_INTEGER, X11_PROP_FMT_32,
                              PropModeReplace, (const unsigned char *)&ts, 1);
        resp.property = prop;
    } else if (g_win.clip_mode == X11_CLIP_TEXT && g_win.clip_owned &&
               (req->target == g_win.atom_utf8 || req->target == XA_STRING ||
                req->target == g_win.atom_text_plain_utf8)) {
        g_x11.change_property(g_win.dpy, req->requestor, prop, req->target, X11_PROP_FMT_8,
                              PropModeReplace, (const unsigned char *)g_win.clip_owned,
                              (int)isize_min(g_win.clip_owned_len, X11_CLIP_MAX_TEXT));
        resp.property = prop;
    } else if (g_win.clip_mode == X11_CLIP_MEDIA) {
        const u8 *src = 0;
        isize slen = 0;
        for (isize i = 0; i < countof(kClipMap); ++i) {
            if (req->target == kClipMap[i].atom) {
                const ClipBlob *cb = &g_win.clip[kClipMap[i].fmt];
                if (cb->data && cb->len > 0) {
                    src = cb->data;
                    slen = cb->len;
                }
                break;
            }
        }
        if (src && slen > 0) {
            isize max_req = X11_CLIP_DEFAULT_MAX_REQ;
            if (g_x11.extended_max_request_size) {
                isize ex = (isize)g_x11.extended_max_request_size(g_win.dpy);
                if (ex > 0) max_req = ex * X11_DWORD_BYTES;
            } else if (g_x11.max_request_size) {
                isize mr = (isize)g_x11.max_request_size(g_win.dpy);
                if (mr > 0) max_req = mr * X11_DWORD_BYTES;
            }
            /* Single-shot up to 15 MB so VBoxClient clipboard bridges always succeed */
            isize single_limit = isize_max(X11_CLIP_DEFAULT_MAX_REQ, isize_min(max_req - X11_CLIP_REQ_MARGIN, X11_CLIP_SINGLE_MAX));
            if (slen <= single_limit) {
                g_x11.change_property(g_win.dpy, req->requestor, prop, req->target, X11_PROP_FMT_8,
                                      PropModeReplace, (const unsigned char *)src, (int)slen);
                resp.property = prop;
            } else if (g_win.atom_incr != None) {
                x11_incr_reset();
                g_win.incr_data = (u8 *)os_mem_alloc((usize)slen);
                if (g_win.incr_data) {
                    mem_copy(g_win.incr_data, src, (usize)slen);
                    g_win.incr_len = slen;
                    g_win.incr_offset = 0;
                    g_win.incr_chunk_size = isize_min(single_limit, X11_CLIP_INCR_CHUNK);
                    g_win.incr_requestor = req->requestor;
                    g_win.incr_property = prop;
                    g_win.incr_target = req->target;
                    g_win.incr_last_sec = os_now_sec();
                    g_win.incr_state = X11_INCR_SENDING;
                    if (req->requestor != g_win.win) {
                        g_x11.select_input(g_win.dpy, req->requestor, PropertyChangeMask | StructureNotifyMask);
                    }
                    unsigned long sz32 = (unsigned long)slen;
                    g_x11.change_property(g_win.dpy, req->requestor, prop, g_win.atom_incr, X11_PROP_FMT_32,
                                          PropModeReplace, (const unsigned char *)&sz32, 1);
                    resp.property = prop;
                }
            }
        }
    }

    g_x11.send_event(g_win.dpy, req->requestor, False, 0, (XEvent *)&resp);
    g_x11.flush(g_win.dpy);
}
