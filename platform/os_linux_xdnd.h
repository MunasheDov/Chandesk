#pragma once

/*
 * Linux X11 Xdnd v5 Drag-and-Drop Receiver (Pure C11, dlopen X11).
 * Included by platform/os_linux_x11.c so os_linux_x11.c stays under 1,000 LOC.
 */

enum {
    XDND_VERSION         = 5,
    XDND_URI_BUF_CAP     = 1024,
    XDND_PROP_MAX_LONGS  = 1024,
    XDND_HEX_SHIFT       = 4,
    XDND_COORD_SHIFT     = 16,
    XDND_COORD_MASK      = 0xFFFF,
    XDND_STATUS_ACCEPT   = 1,
    XDND_FILE_PFX_LEN    = 7,
    XDND_LOCALHOST_LEN   = 9,
};

static struct {
    Atom aware;
    Atom enter;
    Atom position;
    Atom status;
    Atom leave;
    Atom drop;
    Atom finished;
    Atom selection;
    Atom action_copy;
    Atom uri_list;
    Atom prop;
    Window source;
    b32    hovering;
    i32    hover_x;
    i32    hover_y;
    b32    has_drop;
    i32    drop_x;
    i32    drop_y;
    char   drop_path[PATH_CAP];
} g_xdnd;

static void x11_xdnd_init(void) {
    mem_zero(&g_xdnd, sizeof(g_xdnd));
    if (!g_win.dpy || !g_win.win) return;
    g_xdnd.aware       = g_x11.intern_atom(g_win.dpy, "XdndAware", False);
    g_xdnd.enter       = g_x11.intern_atom(g_win.dpy, "XdndEnter", False);
    g_xdnd.position    = g_x11.intern_atom(g_win.dpy, "XdndPosition", False);
    g_xdnd.status      = g_x11.intern_atom(g_win.dpy, "XdndStatus", False);
    g_xdnd.leave       = g_x11.intern_atom(g_win.dpy, "XdndLeave", False);
    g_xdnd.drop        = g_x11.intern_atom(g_win.dpy, "XdndDrop", False);
    g_xdnd.finished    = g_x11.intern_atom(g_win.dpy, "XdndFinished", False);
    g_xdnd.selection   = g_x11.intern_atom(g_win.dpy, "XdndSelection", False);
    g_xdnd.action_copy = g_x11.intern_atom(g_win.dpy, "XdndActionCopy", False);
    g_xdnd.uri_list    = g_x11.intern_atom(g_win.dpy, "text/uri-list", False);
    g_xdnd.prop        = g_x11.intern_atom(g_win.dpy, "CHANDESK_XDND_PROP", False);

    if (g_xdnd.aware != None) {
        Atom ver = (Atom)XDND_VERSION;
        g_x11.change_property(g_win.dpy, g_win.win, g_xdnd.aware, XA_ATOM, X11_PROP_FMT_32,
                              PropModeReplace, (const unsigned char *)&ver, 1);
    }
}

static const i32 XDND_HEX_ALPHA = 10;
static const i32 XDND_DATA_L3 = 3;
static const i32 XDND_DATA_L4 = 4;

static i32 xdnd_hex_val(u8 ch) {
    if (ch >= '0' && ch <= '9') return (i32)(ch - '0');
    if (ch >= 'a' && ch <= 'f') return (i32)(ch - 'a') + XDND_HEX_ALPHA;
    if (ch >= 'A' && ch <= 'F') return (i32)(ch - 'A') + XDND_HEX_ALPHA;
    return -1;
}

static b32 xdnd_decode_first_file_uri(const u8 *data, isize len, char *out, isize cap) {
    if (!data || len <= 0 || !out || cap <= 1) return 0;
    out[0] = 0;
    isize p = 0;
    while (p < len) {
        isize line_start = p;
        while (p < len && data[p] != '\n' && data[p] != '\r') p++;
        isize line_end = p;
        while (p < len && (data[p] == '\n' || data[p] == '\r')) p++;
        if (line_end <= line_start || data[line_start] == '#') continue;

        Str line = str_make((const char *)(data + line_start), line_end - line_start);
        if (!str_starts_with_nocase(line, STR("file://"))) continue;
        Str rest = str_slice(line, XDND_FILE_PFX_LEN, line.len);
        if (str_starts_with_nocase(rest, STR("localhost/"))) {
            rest = str_slice(rest, XDND_LOCALHOST_LEN, rest.len);
        }
        isize w = 0;
        for (isize i = 0; i < rest.len && w + 1 < cap; ++i) {
            if (rest.data[i] == '%' && i + 2 < rest.len) {
                i32 hi = xdnd_hex_val(rest.data[i + 1]);
                i32 lo = xdnd_hex_val(rest.data[i + 2]);
                if (hi >= 0 && lo >= 0) {
                    out[w++] = (char)((hi << XDND_HEX_SHIFT) | lo);
                    i += 2;
                    continue;
                }
            }
            out[w++] = (char)rest.data[i];
        }
        out[w] = 0;
        if (w > 0) return 1;
    }
    return 0;
}

static void x11_xdnd_send_msg(Window src, Atom msg_type, long d1, long d2, long d4) {
    if (!g_win.dpy || src == None || msg_type == None) return;
    XEvent rep;
    mem_zero(&rep, sizeof(rep));
    rep.xclient.type = ClientMessage;
    rep.xclient.display = g_win.dpy;
    rep.xclient.window = src;
    rep.xclient.message_type = msg_type;
    rep.xclient.format = X11_PROP_FMT_32;
    rep.xclient.data.l[0] = (long)g_win.win;
    rep.xclient.data.l[1] = d1;
    rep.xclient.data.l[2] = d2;
    rep.xclient.data.l[XDND_DATA_L3] = 0;
    rep.xclient.data.l[XDND_DATA_L4] = d4;
    g_x11.send_event(g_win.dpy, src, False, NoEventMask, &rep);
    g_x11.flush(g_win.dpy);
}

static void x11_xdnd_send_status(Window src, b32 accept) {
    x11_xdnd_send_msg(src, g_xdnd.status, accept ? XDND_STATUS_ACCEPT : 0, 0, accept ? (long)g_xdnd.action_copy : 0);
}

static void x11_xdnd_send_finished(Window src, b32 accepted) {
    x11_xdnd_send_msg(src, g_xdnd.finished, accepted ? 1 : 0, accepted ? (long)g_xdnd.action_copy : 0, 0);
}

static b32 x11_xdnd_handle_client_msg(const XClientMessageEvent *cm) {
    if (!cm) return 0;
    if (cm->message_type == g_xdnd.enter) {
        g_xdnd.source = (Window)cm->data.l[0];
        g_xdnd.hovering = 1;
        return 1;
    }
    if (cm->message_type == g_xdnd.position) {
        g_xdnd.source = (Window)cm->data.l[0];
        g_xdnd.hovering = 1;
        i32 rx = (i32)((u32)cm->data.l[2] >> XDND_COORD_SHIFT);
        i32 ry = (i32)((u32)cm->data.l[2] & (u32)XDND_COORD_MASK);
        if (g_x11.translate_coords && g_win.win != None) {
            int lx = 0;
            int ly = 0;
            Window child = None;
            g_x11.translate_coords(g_win.dpy, RootWindow(g_win.dpy, g_win.screen),
                                   g_win.win, (int)rx, (int)ry, &lx, &ly, &child);
            g_xdnd.hover_x = (i32)lx;
            g_xdnd.hover_y = (i32)ly;
        }
        x11_xdnd_send_status(g_xdnd.source, 1);
        return 1;
    }
    if (cm->message_type == g_xdnd.leave) {
        g_xdnd.hovering = 0;
        g_xdnd.source = None;
        return 1;
    }
    if (cm->message_type == g_xdnd.drop) {
        g_xdnd.source = (Window)cm->data.l[0];
        g_xdnd.hovering = 0;
        g_xdnd.drop_x = g_xdnd.hover_x;
        g_xdnd.drop_y = g_xdnd.hover_y;
        Time ts = (Time)cm->data.l[2];
        if (g_xdnd.selection != None && g_xdnd.uri_list != None && g_xdnd.prop != None) {
            g_x11.convert_selection(g_win.dpy, g_xdnd.selection, g_xdnd.uri_list,
                                    g_xdnd.prop, g_win.win, ts ? ts : CurrentTime);
            g_x11.flush(g_win.dpy);
        } else {
            x11_xdnd_send_finished(g_xdnd.source, 0);
        }
        return 1;
    }
    return 0;
}

static void x11_xdnd_handle_selection_notify(const XSelectionEvent *se) {
    if (!se || se->selection != g_xdnd.selection) return;
    b32 ok = 0;
    if (se->property != None) {
        Atom actual_type = None;
        int actual_fmt = 0;
        unsigned long nitems = 0;
        unsigned long bytes_after = 0;
        unsigned char *prop_data = 0;
        if (g_x11.get_window_property(g_win.dpy, g_win.win, se->property, 0, XDND_PROP_MAX_LONGS,
                                      True, AnyPropertyType, &actual_type, &actual_fmt,
                                      &nitems, &bytes_after, &prop_data) == Success && prop_data) {
            if (actual_fmt == X11_PROP_FMT_8 && nitems > 0) {
                ok = xdnd_decode_first_file_uri(prop_data, (isize)nitems,
                                                g_xdnd.drop_path, (isize)sizeof(g_xdnd.drop_path));
                if (ok) g_xdnd.has_drop = 1;
            }
            g_x11.xfree(prop_data);
        }
    }
    x11_xdnd_send_finished(g_xdnd.source, ok);
    g_xdnd.source = None;
}

b32 os_window_take_drop(char *out_path, isize out_cap, i32 *out_x, i32 *out_y) {
    if (!g_xdnd.has_drop) return 0;
    g_xdnd.has_drop = 0;
    if (out_path && out_cap > 0) {
        cstr_copy_cstr(out_path, out_cap, g_xdnd.drop_path);
    }
    if (out_x) *out_x = g_xdnd.drop_x;
    if (out_y) *out_y = g_xdnd.drop_y;
    g_xdnd.drop_path[0] = 0;
    return 1;
}

b32 os_window_is_drop_hovering(i32 *out_x, i32 *out_y) {
    if (out_x) *out_x = g_xdnd.hover_x;
    if (out_y) *out_y = g_xdnd.hover_y;
    return g_xdnd.hovering;
}
