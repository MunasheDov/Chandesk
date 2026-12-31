#pragma once

/*
 * platform/os_linux_chrome.h — Linux X11 Client-Side Decorations (_MOTIF_WM_HINTS + _NET_WM_MOVERESIZE).
 * Included by platform/os_linux_x11.c so each file stays cleanly under 1,000 LOC.
 */

enum {
    X11_RESIZE_EDGE       = 5,
    X11_RESIZE_CORNER     = 12,
    X11_MR_TOPLEFT        = 0,
    X11_MR_TOP            = 1,
    X11_MR_TOPRIGHT       = 2,
    X11_MR_RIGHT          = 3,
    X11_MR_BOTTOMRIGHT    = 4,
    X11_MR_BOTTOM         = 5,
    X11_MR_BOTTOMLEFT     = 6,
    X11_MR_LEFT           = 7,
    X11_MOVERESIZE_MOVE   = 8,
    X11_MWM_HINTS_LEN     = 5,
    X11_MWM_HINTS_DECOR   = 2,
    X11_DBLCLK_MS         = 400,
    X11_DBLCLK_DIST       = 6,
    X11_MR_IDX_DIR        = 2,
    X11_MR_IDX_BTN        = 3,
    X11_MR_IDX_SRC        = 4,
};

static void x11_apply_motif_borderless(void) {
    if (!g_win.dpy || !g_win.win || g_win.atom_motif_wm_hints == None) return;
    unsigned long hints[X11_MWM_HINTS_LEN] = { X11_MWM_HINTS_DECOR, 0, 0, 0, 0 };
    g_x11.change_property(g_win.dpy, g_win.win, g_win.atom_motif_wm_hints,
                          g_win.atom_motif_wm_hints, X11_PROP_FMT_32,
                          PropModeReplace, (const unsigned char *)hints, X11_MWM_HINTS_LEN);
}

static i32 x11_hit_resize_edge(i32 x, i32 y) {
    if (!g_win.custom_chrome || g_win.maximized || g_win.fullscreen) return IDX_NONE;
    if (g_win.fb_w <= 0 || g_win.fb_h <= 0) return IDX_NONE;
    b32 left   = (x >= 0 && x < X11_RESIZE_EDGE);
    b32 right  = (x < g_win.fb_w && x >= g_win.fb_w - X11_RESIZE_EDGE);
    b32 top    = (y >= 0 && y < X11_RESIZE_EDGE);
    b32 bottom = (y < g_win.fb_h && y >= g_win.fb_h - X11_RESIZE_EDGE);
    if (!left && !right && !top && !bottom) return IDX_NONE;

    b32 c_left   = (x < X11_RESIZE_CORNER);
    b32 c_right  = (x >= g_win.fb_w - X11_RESIZE_CORNER);
    b32 c_top    = (y < X11_RESIZE_CORNER);
    b32 c_bottom = (y >= g_win.fb_h - X11_RESIZE_CORNER);
    if ((top && c_left) || (left && c_top)) return X11_MR_TOPLEFT;
    if ((top && c_right) || (right && c_top)) return X11_MR_TOPRIGHT;
    if ((bottom && c_right) || (right && c_bottom)) return X11_MR_BOTTOMRIGHT;
    if ((bottom && c_left) || (left && c_bottom)) return X11_MR_BOTTOMLEFT;
    if (top) return X11_MR_TOP;
    if (right) return X11_MR_RIGHT;
    if (bottom) return X11_MR_BOTTOM;
    return X11_MR_LEFT;
}

static void x11_chrome_update_cursor(i32 x, i32 y) {
    static const unsigned int kResizeShapes[X11_RESIZE_DIR_COUNT] = {
        XC_top_left_corner, XC_top_side, XC_top_right_corner, XC_right_side,
        XC_bottom_right_corner, XC_bottom_side, XC_bottom_left_corner, XC_left_side,
    };
    if (!g_win.dpy || !g_win.win) return;
    i32 dir = x11_hit_resize_edge(x, y);
    if (dir == g_win.resize_cursor_dir) return;
    g_win.resize_cursor_dir = dir;
    if (dir >= 0 && dir < X11_RESIZE_DIR_COUNT) {
        if (!g_win.resize_cursors[dir]) {
            g_win.resize_cursors[dir] = g_x11.create_font_cursor(g_win.dpy, kResizeShapes[dir]);
        }
        g_x11.define_cursor(g_win.dpy, g_win.win, g_win.resize_cursors[dir]);
    } else {
        if (!g_win.cursors[g_win.cur_cursor]) {
            g_win.cursors[g_win.cur_cursor] = g_x11.create_font_cursor(g_win.dpy, x11_cursor_shape(g_win.cur_cursor));
        }
        g_x11.define_cursor(g_win.dpy, g_win.win, g_win.cursors[g_win.cur_cursor]);
    }
}

static void x11_send_moveresize(int x_root, int y_root, long dir) {
    if (!g_win.dpy || !g_win.win || g_win.atom_net_wm_moveresize == None) return;
    if (g_x11.ungrab_pointer) g_x11.ungrab_pointer(g_win.dpy, CurrentTime);
    XEvent ev = {0};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = g_win.win;
    ev.xclient.message_type = g_win.atom_net_wm_moveresize;
    ev.xclient.format = X11_PROP_FMT_32;
    ev.xclient.data.l[0] = (long)x_root;
    ev.xclient.data.l[1] = (long)y_root;
    ev.xclient.data.l[X11_MR_IDX_DIR] = dir;
    ev.xclient.data.l[X11_MR_IDX_BTN] = Button1;
    ev.xclient.data.l[X11_MR_IDX_SRC] = X11_EWMH_SRC_APP;
    g_x11.send_event(g_win.dpy, RootWindow(g_win.dpy, g_win.screen), False,
                     SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    g_x11.flush(g_win.dpy);
}

static b32 x11_chrome_handle_button_press(const XButtonEvent *bev) {
    if (!g_win.custom_chrome || g_win.fullscreen || bev->button != Button1) return 0;
    i32 dir = x11_hit_resize_edge(bev->x, bev->y);
    if (dir >= 0) {
        x11_send_moveresize(bev->x_root, bev->y_root, (long)dir);
        return 1;
    }
    if (g_win.cap_w > 0 && g_win.cap_h > 0 &&
        bev->x >= g_win.cap_x && bev->x < g_win.cap_x + g_win.cap_w &&
        bev->y >= g_win.cap_y && bev->y < g_win.cap_y + g_win.cap_h) {
        Time dt = (bev->time >= g_win.last_cap_click_time) ? (bev->time - g_win.last_cap_click_time) : (X11_DBLCLK_MS + 1);
        b32 is_dbl = (g_win.last_cap_click_time != 0 && dt <= X11_DBLCLK_MS &&
                      i32_abs(bev->x - g_win.last_cap_click_x) <= X11_DBLCLK_DIST &&
                      i32_abs(bev->y - g_win.last_cap_click_y) <= X11_DBLCLK_DIST);
        if (is_dbl) {
            g_win.last_cap_click_time = 0;
            os_window_toggle_maximize();
        } else {
            g_win.last_cap_click_time = bev->time;
            g_win.last_cap_click_x = bev->x;
            g_win.last_cap_click_y = bev->y;
            x11_send_moveresize(bev->x_root, bev->y_root, X11_MOVERESIZE_MOVE);
        }
        return 1;
    }
    return 0;
}

void os_window_set_custom_chrome(b32 enabled) {
    g_want_custom_chrome = enabled ? 1 : 0;
}

b32 os_window_has_custom_chrome(void) {
    return (g_win.dpy ? g_win.custom_chrome : g_want_custom_chrome) ? 1 : 0;
}

void os_window_set_caption_rect(i32 x, i32 y, i32 w, i32 h) {
    g_win.cap_x = x;
    g_win.cap_y = y;
    g_win.cap_w = i32_max(0, w);
    g_win.cap_h = i32_max(0, h);
}

static const u32 X11_XRGB_ALPHA_MASK = 0xFF000000u;
static const u32 X11_XRGB_RGB_MASK   = 0x00FFFFFFu;
static u32       g_x11_bg_fill_xrgb  = 0;

void os_window_set_frame_theme(b32 is_dark, u32 border_rgb) {
    (void)is_dark;
    (void)border_rgb;
}

void os_window_set_bg_color(u32 bg_rgb) {
    g_x11_bg_fill_xrgb = X11_XRGB_ALPHA_MASK | (bg_rgb & X11_XRGB_RGB_MASK);
    if (g_win.dpy && g_win.win && g_x11.change_window_attributes) {
        XSetWindowAttributes swa = {0};
        swa.background_pixel = (unsigned long)(g_x11_bg_fill_xrgb & X11_XRGB_RGB_MASK);
        g_x11.change_window_attributes(g_win.dpy, g_win.win, CWBackPixel, &swa);
    }
}

static unsigned long x11_window_bg_pixel(void) {
    if (g_x11_bg_fill_xrgb) return (unsigned long)(g_x11_bg_fill_xrgb & X11_XRGB_RGB_MASK);
    return (unsigned long)X11_WIN_BG_COLOR;
}

static void x11_apply_window_bg(void) {
    if (g_win.dpy && g_win.win && g_x11.change_window_attributes) {
        XSetWindowAttributes swa = {0};
        swa.background_pixel = x11_window_bg_pixel();
        swa.bit_gravity = NorthWestGravity;
        g_x11.change_window_attributes(g_win.dpy, g_win.win, CWBackPixel | CWBitGravity, &swa);
    }
}

void os_window_minimize(void) {
    if (!g_win.dpy || !g_win.win || !g_x11.iconify_window) return;
    g_x11.iconify_window(g_win.dpy, g_win.win, g_win.screen);
    g_x11.flush(g_win.dpy);
}

void os_window_toggle_maximize(void) {
    if (!g_win.dpy || !g_win.win) return;
    if (g_win.fullscreen) {
        os_window_toggle_fullscreen();
        return;
    }
    if (g_win.atom_net_wm_state == None ||
        g_win.atom_net_wm_max_h == None || g_win.atom_net_wm_max_v == None) {
        return;
    }
    x11_capture_normal_geom();
    XEvent ev = {0};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = g_win.win;
    ev.xclient.message_type = g_win.atom_net_wm_state;
    ev.xclient.format = X11_PROP_FMT_32;
    ev.xclient.data.l[0] = X11_EWMH_STATE_TOGGLE;
    ev.xclient.data.l[1] = (long)g_win.atom_net_wm_max_h;
    ev.xclient.data.l[2] = (long)g_win.atom_net_wm_max_v;
    ev.xclient.data.l[X11_EWMH_IDX_SRC] = X11_EWMH_SRC_APP;
    g_x11.send_event(g_win.dpy, RootWindow(g_win.dpy, g_win.screen), False,
                     SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    g_x11.flush(g_win.dpy);
}

b32 os_window_is_maximized(void) {
    return (g_win.maximized && !g_win.fullscreen) ? 1 : 0;
}
