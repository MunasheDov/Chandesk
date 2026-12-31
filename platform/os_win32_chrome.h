#pragma once

/*
 * platform/os_win32_chrome.h — Native Win32 Borderless Custom Chrome (DWM + WM_NCCALCSIZE).
 * Included by platform/os_win32_window.c so each file stays cleanly under 1,000 LOC.
 * Preserves Aero Snap, DWM drop shadow, native edge resizing, Win+Arrow snap, system menu,
 * and exact maximized work-area Fitts's Law (y=0 reaches tabs and close button cleanly).
 */

#ifndef SM_CXPADDEDBORDER
#define SM_CXPADDEDBORDER 92
#endif
#ifndef WM_DWMCOMPOSITIONCHANGED
#define WM_DWMCOMPOSITIONCHANGED 0x031E
#endif
#ifndef WM_THEMECHANGED
#define WM_THEMECHANGED 0x031A
#endif
#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

enum {
    WIN32_DPI_BASE_INT        = 96,
    WIN32_EDGE_RESIZE_MIN     = 4,
    WIN32_EDGE_RESIZE_W       = 6,
    WIN32_CORNER_RESIZE_W     = 12,
    WIN32_EDGE_L              = 1,
    WIN32_EDGE_R              = 2,
    WIN32_EDGE_T              = 4,
    WIN32_EDGE_B              = 8,
    WIN32_EDGE_LUT_LEN        = 16,
    WIN32_AUTOHIDE_EDGE_PX    = 2,
    WIN32_ICONIC_COORD_MIN    = -30000,
    WIN32_DWMWA_DARK_OLD      = 19,
    WIN32_DWMWA_DARK_MODE     = 20,
    WIN32_DWMWA_BORDER_COLOR  = 34,
    WIN32_DWMWA_CAPTION_COLOR = 35,
    WIN32_RGB_MASK            = 0xFFu,
    WIN32_RGB_SHIFT_G         = 8,
    WIN32_RGB_SHIFT_R         = 16,
    WIN32_CAP_DARK_RGB        = 0x1E1E24u,
    WIN32_CAP_LIGHT_RGB       = 0xF3F3F3u,
    WIN32_MIN_TRACK_W         = 480,
    WIN32_MIN_TRACK_H         = 320,
    WIN32_WM_TOGGLE_FS        = WM_APP + 1,
    WIN32_IDC_SCROLL_NS       = 32653,
    WIN32_IDC_SCROLL_UP       = 32655,
    WIN32_IDC_SCROLL_DN       = 32656,
};

static const u32 WIN32_BORDER_NONE      = 0xFFFFFFFFu;
static const u32 WIN32_DWMWA_COLOR_NONE = 0xFFFFFFFEu;
static const u32 WIN32_BG_FILL_DEFAULT  = 0xFF1D1F21u;
static const u32 WIN32_XRGB_ALPHA_MASK  = 0xFF000000u;
static const u32 WIN32_XRGB_RGB_MASK    = 0x00FFFFFFu;

static struct {
    b32 is_dark;
    u32 border_rgb;
    b32 has_theme;
} g_win_frame = {0};

#define WIN32_DPI_CTX_PMV2 ((HANDLE)(isize)-4)

static void win32_enable_dpi_awareness(void) {
    HMODULE u32_mod = GetModuleHandleA("user32.dll");
    if (!u32_mod) return;
    typedef BOOL (WINAPI *SetDpiCtxFn)(HANDLE);
    SetDpiCtxFn ctx_fn = (SetDpiCtxFn)(void *)GetProcAddress(u32_mod, "SetProcessDpiAwarenessContext");
    if (ctx_fn && ctx_fn(WIN32_DPI_CTX_PMV2)) return;
    typedef BOOL (WINAPI *SetDpiFn)(void);
    SetDpiFn fn = (SetDpiFn)(void *)GetProcAddress(u32_mod, "SetProcessDPIAware");
    if (fn) fn();
}

static void win32_init_cursors(void) {
    g_win.cursors[OS_CURSOR_ARROW]       = LoadCursorA(0, IDC_ARROW);
    g_win.cursors[OS_CURSOR_HAND]        = LoadCursorA(0, IDC_HAND);
    g_win.cursors[OS_CURSOR_IBEAM]       = LoadCursorA(0, IDC_IBEAM);
    HCURSOR fallback_ns                  = LoadCursorA(0, IDC_SIZENS);
    g_win.cursors[OS_CURSOR_NS]          = LoadCursorA(0, MAKEINTRESOURCEA(WIN32_IDC_SCROLL_NS));
    g_win.cursors[OS_CURSOR_SCROLL_UP]   = LoadCursorA(0, MAKEINTRESOURCEA(WIN32_IDC_SCROLL_UP));
    g_win.cursors[OS_CURSOR_SCROLL_DOWN] = LoadCursorA(0, MAKEINTRESOURCEA(WIN32_IDC_SCROLL_DN));
    if (!g_win.cursors[OS_CURSOR_NS])          g_win.cursors[OS_CURSOR_NS]          = fallback_ns;
    if (!g_win.cursors[OS_CURSOR_SCROLL_UP])   g_win.cursors[OS_CURSOR_SCROLL_UP]   = fallback_ns;
    if (!g_win.cursors[OS_CURSOR_SCROLL_DOWN]) g_win.cursors[OS_CURSOR_SCROLL_DOWN] = fallback_ns;
}

typedef struct {
    int cxLeftWidth;
    int cxRightWidth;
    int cyTopHeight;
    int cyBottomHeight;
} WinDwmMargins;

typedef HRESULT (WINAPI *WinDwmExtendFrameFn)(HWND, const WinDwmMargins *);
typedef HRESULT (WINAPI *WinDwmSetAttrFn)(HWND, DWORD, const void *, DWORD);

static UINT win32_window_dpi(HWND hwnd) {
    HMODULE u32 = GetModuleHandleA("user32.dll");
    if (u32 && hwnd) {
        typedef UINT (WINAPI *GetDpiForWindowFn)(HWND);
        GetDpiForWindowFn wfn = (GetDpiForWindowFn)(void *)GetProcAddress(u32, "GetDpiForWindow");
        if (wfn) {
            UINT dpi = wfn(hwnd);
            if (dpi > 0) return dpi;
        }
    }
    return (UINT)WIN32_DPI_BASE_INT;
}

static i32 win32_system_metric_dpi(HWND hwnd, int idx) {
    HMODULE u32 = GetModuleHandleA("user32.dll");
    if (u32 && hwnd) {
        typedef int (WINAPI *GetSysMetricsForDpiFn)(int, UINT);
        GetSysMetricsForDpiFn fn = (GetSysMetricsForDpiFn)(void *)GetProcAddress(u32, "GetSystemMetricsForDpi");
        if (fn) {
            return (i32)fn(idx, win32_window_dpi(hwnd));
        }
    }
    return (i32)GetSystemMetrics(idx);
}

static i32 win32_scale_dpi(HWND hwnd, i32 px) {
    UINT dpi = win32_window_dpi(hwnd);
    return (i32)(((i64)px * (i64)dpi + (i64)(WIN32_DPI_BASE_INT / 2)) / (i64)WIN32_DPI_BASE_INT);
}

f32 os_detect_dpi_scale(void) {
    UINT dpi = 0;
    HMODULE u32 = GetModuleHandleA("user32.dll");
    if (u32 && g_win.hwnd) {
        typedef UINT (WINAPI *GetDpiForWindowFn)(HWND);
        GetDpiForWindowFn wfn = (GetDpiForWindowFn)(void *)GetProcAddress(u32, "GetDpiForWindow");
        if (wfn) dpi = wfn(g_win.hwnd);
    }
    if (dpi == 0 && u32) {
        typedef UINT (WINAPI *GetDpiForSystemFn)(void);
        GetDpiForSystemFn fn = (GetDpiForSystemFn)(void *)GetProcAddress(u32, "GetDpiForSystem");
        if (fn) dpi = fn();
    }
    if (dpi == 0) {
        HDC dc = GetDC(0);
        if (dc) {
            int lpx = GetDeviceCaps(dc, LOGPIXELSX);
            if (lpx > 0) dpi = (UINT)lpx;
            ReleaseDC(0, dc);
        }
    }
    if (dpi == 0) return 1.0f;
    f32 s = f32_clamp(WIN32_DPI_SCALE_MIN, (f32)dpi / WIN32_DPI_BASE, WIN32_DPI_SCALE_MAX);
    return f32_floor(s * WIN32_DPI_STEP + WIN32_DPI_ROUND_HALF) / WIN32_DPI_STEP;
}

static void win32_dwm_ensure_loaded(void) {
    if (!g_win.dwm_dll) {
        g_win.dwm_dll = LoadLibraryA("dwmapi.dll");
    }
    if (g_win.dwm_dll) {
        if (!g_win.dwm_flush) {
            g_win.dwm_flush = (HRESULT (WINAPI *)(void))(void *)GetProcAddress(g_win.dwm_dll, "DwmFlush");
        }
        if (!g_win.dwm_extend_frame_raw) {
            g_win.dwm_extend_frame_raw = (void *)GetProcAddress(
                g_win.dwm_dll, "DwmExtendFrameIntoClientArea");
        }
        if (!g_win.dwm_set_attr_raw) {
            g_win.dwm_set_attr_raw = (void *)GetProcAddress(
                g_win.dwm_dll, "DwmSetWindowAttribute");
        }
    }
}

static COLORREF win32_rgb_to_colorref(u32 rgb) {
    u32 r = (rgb >> WIN32_RGB_SHIFT_R) & WIN32_RGB_MASK;
    u32 g = (rgb >> WIN32_RGB_SHIFT_G) & WIN32_RGB_MASK;
    u32 b = rgb & WIN32_RGB_MASK;
    return (COLORREF)(r | (g << WIN32_RGB_SHIFT_G) | (b << WIN32_RGB_SHIFT_R));
}

static void win32_apply_frame_theme(HWND hwnd) {
    if (!hwnd || !g_win_frame.has_theme) return;
    win32_dwm_ensure_loaded();
    if (!g_win.dwm_set_attr_raw) return;
    WinDwmSetAttrFn fn = (WinDwmSetAttrFn)g_win.dwm_set_attr_raw;
    BOOL dark = g_win_frame.is_dark ? TRUE : FALSE;
    if (FAILED(fn(hwnd, (DWORD)WIN32_DWMWA_DARK_MODE, &dark, (DWORD)sizeof(dark)))) {
        fn(hwnd, (DWORD)WIN32_DWMWA_DARK_OLD, &dark, (DWORD)sizeof(dark));
    }
    COLORREF bcol = (g_win_frame.border_rgb == WIN32_BORDER_NONE)
        ? (COLORREF)WIN32_DWMWA_COLOR_NONE
        : win32_rgb_to_colorref(g_win_frame.border_rgb);
    fn(hwnd, (DWORD)WIN32_DWMWA_BORDER_COLOR, &bcol, (DWORD)sizeof(bcol));
    u32 cap_rgb = (g_win_frame.border_rgb != WIN32_BORDER_NONE)
        ? g_win_frame.border_rgb
        : (g_win_frame.is_dark ? (u32)WIN32_CAP_DARK_RGB : (u32)WIN32_CAP_LIGHT_RGB);
    COLORREF ccol = win32_rgb_to_colorref(cap_rgb);
    fn(hwnd, (DWORD)WIN32_DWMWA_CAPTION_COLOR, &ccol, (DWORD)sizeof(ccol));
}

void os_window_set_frame_theme(b32 is_dark, u32 border_rgb) {
    g_win_frame.is_dark = is_dark ? 1 : 0;
    g_win_frame.border_rgb = border_rgb;
    g_win_frame.has_theme = 1;
    if (g_win.hwnd) {
        win32_apply_frame_theme(g_win.hwnd);
    }
}

void os_window_set_bg_color(u32 bg_rgb) {
    g_win.bg_fill_xrgb = WIN32_XRGB_ALPHA_MASK | (bg_rgb & WIN32_XRGB_RGB_MASK);
}

static void win32_fb_fill_and_preserve(u32 *dst, i32 w, i32 h, const u32 *old_px, i32 old_w, i32 old_h) {
    u32 fill = g_win.bg_fill_xrgb ? g_win.bg_fill_xrgb : WIN32_BG_FILL_DEFAULT;
    usize total = (usize)w * (usize)h;
    for (usize i = 0; i < total; ++i) {
        dst[i] = fill;
    }
    if (old_px && old_w > 0 && old_h > 0) {
        i32 cw = i32_min(old_w, w);
        i32 ch = i32_min(old_h, h);
        usize row_bytes = (usize)cw * sizeof(u32);
        for (i32 y = 0; y < ch; ++y) {
            mem_copy(dst + (usize)y * (usize)w, old_px + (usize)y * (usize)old_w, row_bytes);
        }
    }
}

static void win32_apply_custom_frame(HWND hwnd) {
    if (!hwnd || !g_win.custom_chrome || g_win.fullscreen) return;
    win32_dwm_ensure_loaded();
    if (g_win.dwm_extend_frame_raw) {
        WinDwmExtendFrameFn fn = (WinDwmExtendFrameFn)g_win.dwm_extend_frame_raw;
        WinDwmMargins m = { 0, 0, 1, 0 };
        fn(hwnd, &m);
    }
    win32_apply_frame_theme(hwnd);
    SetWindowPos(hwnd, 0, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

static void win32_sync_custom_frame(HWND hwnd) {
    if (!hwnd || !g_win.custom_chrome || g_win.fullscreen || g_win.in_frame_sync) return;
    g_win.in_frame_sync = 1;
    win32_apply_custom_frame(hwnd);
    g_win.in_frame_sync = 0;
}

static void win32_calc_frame_size(i32 *out_w, i32 *out_h) {
    if (g_win.custom_chrome) {
        if (out_w) *out_w = 0;
        if (out_h) *out_h = 0;
        return;
    }
    RECT adj = { 0, 0, 0, 0 };
    AdjustWindowRect(&adj, WS_OVERLAPPEDWINDOW, FALSE);
    if (out_w) *out_w = (i32)(adj.right - adj.left);
    if (out_h) *out_h = (i32)(adj.bottom - adj.top);
}

static void win32_adjust_maximized_rect(HWND hwnd, RECT *r) {
    if (!r || IsIconic(hwnd) || !IsZoomed(hwnd)) return;
    if (r->right <= r->left || r->bottom <= r->top) return;
    if (r->left <= WIN32_ICONIC_COORD_MIN || r->top <= WIN32_ICONIC_COORD_MIN) return;

    HMONITOR mon = MonitorFromRect(r, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {0};
    mi.cbSize = sizeof(mi);
    if (mon && GetMonitorInfoW(mon, &mi)) {
        if (r->right <= mi.rcMonitor.left || r->left >= mi.rcMonitor.right ||
            r->bottom <= mi.rcMonitor.top || r->top >= mi.rcMonitor.bottom) {
            return;
        }
        if (r->left   < mi.rcWork.left)   r->left   = mi.rcWork.left;
        if (r->top    < mi.rcWork.top)    r->top    = mi.rcWork.top;
        if (r->right  > mi.rcWork.right)  r->right  = mi.rcWork.right;
        if (r->bottom > mi.rcWork.bottom) r->bottom = mi.rcWork.bottom;
        APPBARDATA abd = {0};
        abd.cbSize = sizeof(abd);
        if ((SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE) != 0 &&
            mi.rcWork.left == mi.rcMonitor.left && mi.rcWork.top == mi.rcMonitor.top &&
            mi.rcWork.right == mi.rcMonitor.right && mi.rcWork.bottom == mi.rcMonitor.bottom) {
            for (UINT edge = ABE_LEFT; edge <= ABE_BOTTOM; ++edge) {
                APPBARDATA ea = {0};
                ea.cbSize = sizeof(ea);
                ea.uEdge = edge;
                HWND tb = (HWND)SHAppBarMessage(ABM_GETAUTOHIDEBAR, &ea);
                if (tb && MonitorFromWindow(tb, MONITOR_DEFAULTTONEAREST) == mon) {
                    if (edge == ABE_LEFT)        r->left   += WIN32_AUTOHIDE_EDGE_PX;
                    else if (edge == ABE_TOP)    r->top    += WIN32_AUTOHIDE_EDGE_PX;
                    else if (edge == ABE_RIGHT)  r->right  -= WIN32_AUTOHIDE_EDGE_PX;
                    else if (edge == ABE_BOTTOM) r->bottom -= WIN32_AUTOHIDE_EDGE_PX;
                }
            }
        }
        return;
    }

    i32 fx = win32_system_metric_dpi(hwnd, SM_CXFRAME) +
             win32_system_metric_dpi(hwnd, SM_CXPADDEDBORDER);
    i32 fy = win32_system_metric_dpi(hwnd, SM_CYFRAME) +
             win32_system_metric_dpi(hwnd, SM_CXPADDEDBORDER);
    r->left   += fx;
    r->top    += fy;
    r->right  -= fx;
    r->bottom -= fy;
}

static b32 win32_handle_nccalcsize(HWND hwnd, WPARAM wp, LPARAM lp, LRESULT *out_res) {
    if (!g_win.custom_chrome || g_win.fullscreen) return 0;
    if (!lp) {
        *out_res = 0;
        return 1;
    }
    RECT *r = (wp == TRUE) ? &((NCCALCSIZE_PARAMS *)lp)->rgrc[0] : (RECT *)lp;
    win32_adjust_maximized_rect(hwnd, r);
    *out_res = 0;
    return 1;
}

static u32 win32_axis_edge(i32 v, i32 span, i32 band, u32 lo_bit, u32 hi_bit) {
    u32 bits = 0;
    if (v >= 0 && v < band) bits |= lo_bit;
    if (v < span && v >= span - band) bits |= hi_bit;
    return bits;
}

static b32 win32_handle_nchittest(HWND hwnd, WPARAM wp, LPARAM lp, LRESULT *out_res) {
    (void)wp;
    if (!g_win.custom_chrome || g_win.fullscreen) return 0;
    POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
    ScreenToClient(hwnd, &pt);
    RECT cr = {0};
    GetClientRect(hwnd, &cr);
    i32 cw = (i32)(cr.right - cr.left);
    i32 ch = (i32)(cr.bottom - cr.top);

    if (!IsZoomed(hwnd) && cw > 0 && ch > 0) {
        i32 edge = i32_max(WIN32_EDGE_RESIZE_MIN, win32_scale_dpi(hwnd, WIN32_EDGE_RESIZE_W));
        i32 corner = i32_max(edge, win32_scale_dpi(hwnd, WIN32_CORNER_RESIZE_W));
        u32 mask = win32_axis_edge(pt.x, cw, edge, WIN32_EDGE_L, WIN32_EDGE_R) |
                   win32_axis_edge(pt.y, ch, edge, WIN32_EDGE_T, WIN32_EDGE_B);
        if (mask) {
            if (mask & (WIN32_EDGE_T | WIN32_EDGE_B)) {
                mask |= win32_axis_edge(pt.x, cw, corner, WIN32_EDGE_L, WIN32_EDGE_R);
            }
            if (mask & (WIN32_EDGE_L | WIN32_EDGE_R)) {
                mask |= win32_axis_edge(pt.y, ch, corner, WIN32_EDGE_T, WIN32_EDGE_B);
            }
            static const LRESULT kHitLut[WIN32_EDGE_LUT_LEN] = {
                HTCLIENT, HTLEFT, HTRIGHT, HTCLIENT,
                HTTOP, HTTOPLEFT, HTTOPRIGHT, HTTOP,
                HTBOTTOM, HTBOTTOMLEFT, HTBOTTOMRIGHT, HTBOTTOM,
                HTCLIENT, HTLEFT, HTRIGHT, HTCLIENT,
            };
            *out_res = kHitLut[mask];
            return 1;
        }
    }

    if (g_win.cap_w > 0 && g_win.cap_h > 0 &&
        pt.x >= g_win.cap_x && pt.x < g_win.cap_x + g_win.cap_w &&
        pt.y >= g_win.cap_y && pt.y < g_win.cap_y + g_win.cap_h) {
        *out_res = HTCAPTION;
        return 1;
    }

    *out_res = HTCLIENT;
    return 1;
}

void os_window_set_custom_chrome(b32 enabled) {
    g_want_custom_chrome = enabled ? 1 : 0;
}

b32 os_window_has_custom_chrome(void) {
    return (g_win.hwnd ? g_win.custom_chrome : g_want_custom_chrome) ? 1 : 0;
}

void os_window_set_caption_rect(i32 x, i32 y, i32 w, i32 h) {
    g_win.cap_x = x;
    g_win.cap_y = y;
    g_win.cap_w = i32_max(0, w);
    g_win.cap_h = i32_max(0, h);
}

void os_window_set_initial_placement(const OS_WindowPlacement *placement) {
    if (placement) {
        g_init_placement = *placement;
        g_has_init_placement = 1;
    } else {
        mem_zero(&g_init_placement, sizeof(g_init_placement));
        g_has_init_placement = 0;
    }
}

b32 os_window_get_placement(OS_WindowPlacement *out) {
    if (!out || !g_win.hwnd) return 0;
    WINDOWPLACEMENT wp = {0};
    wp.length = sizeof(wp);
    if (g_win.fullscreen) {
        wp = g_win.fs_prev_placement;
    } else if (!GetWindowPlacement(g_win.hwnd, &wp)) {
        return 0;
    }
    i32 frame_w = 0;
    i32 frame_h = 0;
    win32_calc_frame_size(&frame_w, &frame_h);
    out->x = (i32)wp.rcNormalPosition.left;
    out->y = (i32)wp.rcNormalPosition.top;
    out->w = i32_max(WIN32_FB_MIN_DIM, (i32)(wp.rcNormalPosition.right - wp.rcNormalPosition.left) - frame_w);
    out->h = i32_max(WIN32_FB_MIN_DIM, (i32)(wp.rcNormalPosition.bottom - wp.rcNormalPosition.top) - frame_h);
    out->has_pos = 1;
    out->maximized = (wp.showCmd == SW_SHOWMAXIMIZED ||
                      (wp.showCmd == SW_SHOWMINIMIZED && (wp.flags & WPF_RESTORETOMAXIMIZED))) ? 1 : 0;
    return 1;
}

/* Raymond Chen's borderless fullscreen toggle (preserves normal/maximized placement & current monitor). */
static void win32_do_toggle_fullscreen(void) {
    if (!g_win.hwnd) return;
    DWORD style = (DWORD)GetWindowLongW(g_win.hwnd, GWL_STYLE);
    if (!g_win.fullscreen && (style & WS_OVERLAPPEDWINDOW)) {
        MONITORINFO mi = {0};
        mi.cbSize = sizeof(mi);
        g_win.fs_prev_placement.length = sizeof(g_win.fs_prev_placement);
        if (GetWindowPlacement(g_win.hwnd, &g_win.fs_prev_placement) &&
            GetMonitorInfoW(MonitorFromWindow(g_win.hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            g_win.fullscreen = 1;
            SetWindowLongW(g_win.hwnd, GWL_STYLE, (LONG)(style & ~(DWORD)WS_OVERLAPPEDWINDOW));
            SetWindowPos(g_win.hwnd, HWND_TOP,
                         mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
    } else if (g_win.fullscreen) {
        g_win.fullscreen = 0;
        SetWindowLongW(g_win.hwnd, GWL_STYLE, (LONG)(style | (DWORD)WS_OVERLAPPEDWINDOW));
        SetWindowPlacement(g_win.hwnd, &g_win.fs_prev_placement);
        SetWindowPos(g_win.hwnd, 0, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                     SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        if (g_win.custom_chrome) win32_apply_custom_frame(g_win.hwnd);
    }
    g_win.exposed = 1;
}

void os_window_toggle_fullscreen(void) {
    if (!g_win.hwnd) return;
    PostMessageW(g_win.hwnd, WIN32_WM_TOGGLE_FS, 0, 0);
}

b32 os_window_is_fullscreen(void) {
    return g_win.fullscreen ? 1 : 0;
}

void os_window_minimize(void) {
    if (!g_win.hwnd) return;
    if (GetCapture() == g_win.hwnd) ReleaseCapture();
    PostMessageW(g_win.hwnd, WM_SYSCOMMAND, SC_MINIMIZE, 0);
}

void os_window_toggle_maximize(void) {
    if (!g_win.hwnd) return;
    if (g_win.fullscreen) {
        os_window_toggle_fullscreen();
        return;
    }
    if (GetCapture() == g_win.hwnd) ReleaseCapture();
    PostMessageW(g_win.hwnd, WM_SYSCOMMAND, IsZoomed(g_win.hwnd) ? SC_RESTORE : SC_MAXIMIZE, 0);
    g_win.exposed = 1;
}

b32 os_window_is_maximized(void) {
    return (g_win.hwnd && !g_win.fullscreen && IsZoomed(g_win.hwnd)) ? 1 : 0;
}

b32 os_mem_info(OS_MemInfo *out) {
    if (!out) return 0;
    mem_zero(out, sizeof(*out));
    PROCESS_MEMORY_COUNTERS_EX pmc = {0};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&pmc, sizeof(pmc))) {
        u64 rss = (u64)pmc.WorkingSetSize;
        u64 priv = (u64)pmc.PrivateUsage;
        u64 priv_ws = priv < rss ? priv : rss;
        out->rss_bytes = rss;
        out->private_bytes = priv_ws;
        out->shared_bytes = rss > priv_ws ? (rss - priv_ws) : 0;
        out->has_split = 1;
        return 1;
    }
    return 0;
}

f64 os_rss_mb(void) {
    OS_MemInfo info = {0};
    if (os_mem_info(&info)) {
        return (f64)info.rss_bytes / WIN32_BYTES_PER_MB;
    }
    return 0.0;
}

u64 os_window_fb_bytes(i32 *out_buf_count, i32 *out_w, i32 *out_h) {
    i32 n = (g_win.dib && g_win.pixels && g_win.fb_w > 0 && g_win.fb_h > 0) ? 1 : 0;
    if (out_buf_count) *out_buf_count = n;
    if (out_w) *out_w = g_win.fb_w;
    if (out_h) *out_h = g_win.fb_h;
    if (n <= 0) return 0;
    return (u64)g_win.fb_w * (u64)g_win.fb_h * (u64)sizeof(u32);
}
