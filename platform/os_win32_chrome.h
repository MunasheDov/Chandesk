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

enum {
    WIN32_TOP_RESIZE_MIN  = 4,
    WIN32_TOP_RESIZE_MAX  = 6,
    WIN32_CORNER_RESIZE_W = 12,
    WIN32_MIN_TRACK_W     = 480,
    WIN32_MIN_TRACK_H     = 320,
    WIN32_WM_TOGGLE_FS    = WM_APP + 1,
    WIN32_IDC_SCROLL_NS   = 32653,
    WIN32_IDC_SCROLL_UP   = 32655,
    WIN32_IDC_SCROLL_DN   = 32656,
};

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
    SetWindowPos(hwnd, 0, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

static void win32_calc_frame_size(i32 *out_w, i32 *out_h) {
    RECT adj = { 0, 0, 0, 0 };
    AdjustWindowRect(&adj, WS_OVERLAPPEDWINDOW, FALSE);
    if (out_w) *out_w = (i32)(adj.right - adj.left);
    if (out_h) *out_h = g_win.custom_chrome ? (i32)adj.bottom : (i32)(adj.bottom - adj.top);
}

static b32 win32_handle_nccalcsize(HWND hwnd, WPARAM wp, LPARAM lp, LRESULT *out_res) {
    if (!g_win.custom_chrome || g_win.fullscreen || wp != TRUE) return 0;
    NCCALCSIZE_PARAMS *ncp = (NCCALCSIZE_PARAMS *)lp;
    RECT orig = ncp->rgrc[0];
    LRESULT def_rc = DefWindowProcW(hwnd, WM_NCCALCSIZE, wp, lp);
    if (def_rc != 0) {
        *out_res = def_rc;
        return 1;
    }
    if (IsZoomed(hwnd)) {
        i32 fy = (i32)GetSystemMetrics(SM_CYFRAME) + (i32)GetSystemMetrics(SM_CXPADDEDBORDER);
        ncp->rgrc[0].top = orig.top + fy;
    } else {
        ncp->rgrc[0].top = orig.top;
    }
    *out_res = 0;
    return 1;
}

static b32 win32_handle_nchittest(HWND hwnd, WPARAM wp, LPARAM lp, LRESULT *out_res) {
    if (!g_win.custom_chrome || g_win.fullscreen) return 0;
    LRESULT hit = DefWindowProcW(hwnd, WM_NCHITTEST, wp, lp);
    if (hit != HTCLIENT) {
        *out_res = hit;
        return 1;
    }
    POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
    ScreenToClient(hwnd, &pt);

    if (!IsZoomed(hwnd)) {
        i32 top_b = (i32)GetSystemMetrics(SM_CYFRAME) + (i32)GetSystemMetrics(SM_CXPADDEDBORDER);
        top_b = i32_clamp(WIN32_TOP_RESIZE_MIN, top_b, WIN32_TOP_RESIZE_MAX);
        if (pt.y >= 0 && pt.y < top_b) {
            if (pt.x < WIN32_CORNER_RESIZE_W) {
                *out_res = HTTOPLEFT;
            } else if (pt.x >= g_win.fb_w - WIN32_CORNER_RESIZE_W) {
                *out_res = HTTOPRIGHT;
            } else {
                *out_res = HTTOP;
            }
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
