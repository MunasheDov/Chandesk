#pragma once

/*
 * Win32 WM_DROPFILES Drag-and-Drop Receiver (CRT-free Pure C11).
 * Included by platform/os_win32_window.c.
 */

#include <shellapi.h>

static struct {
    b32  has_drop;
    i32  drop_x;
    i32  drop_y;
    char drop_path[PATH_CAP];
} g_win_drop;

static void win32_drop_init(HWND hwnd) {
    mem_zero(&g_win_drop, sizeof(g_win_drop));
    if (hwnd) DragAcceptFiles(hwnd, TRUE);
}

static void win32_handle_dropfiles(HDROP hdrop) {
    if (!hdrop) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wpath = arena_push(scratch.arena, wchar_t, PATH_CAP);
    if (wpath && DragQueryFileW(hdrop, 0, wpath, (UINT)PATH_CAP) > 0) {
        POINT pt = {0};
        DragQueryPoint(hdrop, &pt);
        win32_wide_to_utf8(wpath, -1, g_win_drop.drop_path, (int)sizeof(g_win_drop.drop_path));
        if (g_win_drop.drop_path[0]) {
            g_win_drop.has_drop = 1;
            g_win_drop.drop_x = (i32)pt.x;
            g_win_drop.drop_y = (i32)pt.y;
        }
    }
    scratch_end(scratch);
    DragFinish(hdrop);
}

b32 os_window_take_drop(char *out_path, isize out_cap, i32 *out_x, i32 *out_y) {
    if (!g_win_drop.has_drop) return 0;
    g_win_drop.has_drop = 0;
    if (out_path && out_cap > 0) {
        cstr_copy_cstr(out_path, out_cap, g_win_drop.drop_path);
    }
    if (out_x) *out_x = g_win_drop.drop_x;
    if (out_y) *out_y = g_win_drop.drop_y;
    g_win_drop.drop_path[0] = 0;
    return 1;
}

b32 os_window_is_drop_hovering(i32 *out_x, i32 *out_y) {
    if (out_x) *out_x = 0;
    if (out_y) *out_y = 0;
    return 0;
}
