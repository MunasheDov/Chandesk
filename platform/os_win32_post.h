#pragma once

/*
 * Win32 Synchronous HTTP POST, Custom-Header GET & Open-File Dialog (CRT-free Pure C11).
 * Included at the bottom of platform/os_win32_net.c.
 */

enum {
    WINHTTP_HDR_WIDE_CAP = 1024,
    WINHTTP_CT_BUF_CAP   = 256,
};

static void winhttp_add_extra_headers(HINTERNET req, const char *extra_headers) {
    if (!req || !extra_headers || !extra_headers[0]) return;
    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *whdr = arena_push(scratch.arena, wchar_t, WINHTTP_HDR_WIDE_CAP);
    if (whdr) {
        win32_utf8_to_wide(extra_headers, cstr_len(extra_headers), whdr, WINHTTP_HDR_WIDE_CAP);
        WinHttpAddRequestHeaders(req, whdr, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
    }
    scratch_end(scratch);
}

static b32 winhttp_sync_req_ex(const char *url, b32 is_post, const char *content_type,
                               const char *extra_headers, const u8 *post_body, isize post_len,
                               isize max_bytes, u8 **out_body, isize *out_len,
                               i32 *out_status, char out_err[ERR_CAP]) {
    if (out_body) *out_body = 0;
    if (out_len) *out_len = 0;
    if (out_status) *out_status = 0;
    if (out_err) out_err[0] = 0;
    if (!url || !url[0] || !str_url_is_http(url) || !out_body || !out_len || !out_status) {
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "Invalid HTTP arguments");
        return 0;
    }

    OS_HttpPermit p = {0};
    if (!os_gate_begin(&p, url, out_status)) {
        if (out_err) {
            if (*out_status == OS_HTTP_DENIED) {
                cstr_copy_cstr(out_err, ERR_CAP, "Blocked after repeated errors");
            } else if (*out_status == OS_HTTP_DEFERRED) {
                cstr_copy_cstr(out_err, ERR_CAP, "Waiting on cooldown — try again shortly");
            }
        }
        return 0;
    }

    HINTERNET sess = winhttp_get_session();
    if (!sess) {
        os_gate_finish(&p, 0, 0);
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "WinHttpOpen failed");
        return 0;
    }

    HINTERNET conn = 0;
    HINTERNET req = 0;
    if (!winhttp_open_req(sess, is_post ? L"POST" : L"GET", url, &conn, &req, out_err)) {
        os_gate_finish(&p, 0, 0);
        return 0;
    }

    if (is_post && content_type && content_type[0]) {
        char ct_hdr[WINHTTP_CT_BUF_CAP];
        cstr_fmt(ct_hdr, (isize)sizeof(ct_hdr), "Content-Type: %s\r\n", content_type);
        winhttp_add_extra_headers(req, ct_hdr);
    }
    winhttp_add_extra_headers(req, extra_headers);

    LPVOID send_ptr = (is_post && post_body && post_len > 0) ? (LPVOID)post_body : WINHTTP_NO_REQUEST_DATA;
    DWORD send_len = (is_post && post_body && post_len > 0) ? (DWORD)post_len : 0;

    b32 ok = 0;
    if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, send_ptr, send_len, send_len, 0) &&
        WinHttpReceiveResponse(req, 0)) {
        winhttp_headers(req, &p, out_status);
        u8 *buf = 0;
        isize len = 0;
        isize cap = 0;
        b32 fail = 0;
        isize limit = max_bytes > 0 ? max_bytes : MB(WINHTTP_MAX_BODY_DEF_MB);
        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(req, &avail)) {
                fail = 1;
                break;
            }
            if (avail == 0) break;
            if (len >= limit || (isize)avail > limit - len) {
                fail = 1;
                break;
            }
            isize need = len + (isize)avail + 1;
            if (need > cap) {
                isize ncap = cap > 0 ? cap * 2 : WINHTTP_BUF_INIT_CAP;
                while (ncap < need && ncap < limit + 1) ncap *= 2;
                if (ncap > limit + 1) ncap = limit + 1;
                u8 *nb = (u8 *)os_mem_realloc(buf, (usize)ncap);
                if (!nb) {
                    fail = 1;
                    break;
                }
                buf = nb;
                cap = ncap;
            }
            DWORD got = 0;
            if (!WinHttpReadData(req, buf + len, avail, &got)) {
                fail = 1;
                break;
            }
            if (got == 0) break;
            len += (isize)got;
        }
        if (fail) {
            os_mem_free(buf);
            if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "HTTP response read failed");
        } else {
            if (buf) buf[len] = 0;
            *out_body = buf;
            *out_len = len;
            ok = 1;
        }
    } else if (out_err) {
        cstr_fmt(out_err, ERR_CAP, "HTTP error (%u)", (u32)GetLastError());
    }

    os_gate_finish(&p, *out_status, ok);
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    return ok;
}

b32 os_http_get_sync_hdr(const char *url, const char *extra_headers, isize max_bytes,
                         u8 **out_body, isize *out_len, i32 *out_status,
                         char out_err[ERR_CAP]) {
    return winhttp_sync_req_ex(url, 0, 0, extra_headers, 0, 0, max_bytes,
                               out_body, out_len, out_status, out_err);
}

b32 os_http_post_sync(const char *url, const char *content_type, const char *extra_headers,
                      const u8 *body, isize body_len, isize max_resp_bytes,
                      u8 **out_body, isize *out_len, i32 *out_status,
                      char out_err[ERR_CAP]) {
    return winhttp_sync_req_ex(url, 1, content_type, extra_headers, body, body_len, max_resp_bytes,
                               out_body, out_len, out_status, out_err);
}

b32 os_dialog_open_file(const char *title, const char *initial_dir,
                        char *out_path, isize out_cap) {
    if (!out_path || out_cap <= 1) return 0;
    out_path[0] = 0;

    HMODULE dll = LoadLibraryA("comdlg32.dll");
    if (!dll) return 0;
    WinGetSaveFileNameWFn get_open = (WinGetSaveFileNameWFn)(void *)GetProcAddress(dll, "GetOpenFileNameW");
    if (!get_open) {
        FreeLibrary(dll);
        return 0;
    }

    ArenaTemp scratch = scratch_begin(0, 0);
    wchar_t *wfile  = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wdir   = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    wchar_t *wtitle = arena_push(scratch.arena, wchar_t, WIN32_PATH_CAP);
    if (initial_dir && initial_dir[0]) {
        win32_utf8_to_wide(initial_dir, cstr_len(initial_dir), wdir, WIN32_PATH_CAP);
    }
    const char *t = (title && title[0]) ? title : "Attach Media";
    win32_utf8_to_wide(t, cstr_len(t), wtitle, WIN32_PATH_CAP);

    static const wchar_t kMediaFilter[] =
        L"Media Files (*.png;*.jpg;*.jpeg;*.gif;*.webp;*.webm;*.mp4)\0"
        L"*.png;*.jpg;*.jpeg;*.gif;*.webp;*.webm;*.mp4\0"
        L"All Files (*.*)\0*.*\0";
    OPENFILENAMEW ofn;
    mem_zero(&ofn, sizeof(ofn));
    ofn.lStructSize     = (DWORD)sizeof(ofn);
    ofn.lpstrFilter     = kMediaFilter;
    ofn.nFilterIndex    = 1;
    ofn.lpstrFile       = wfile;
    ofn.nMaxFile        = WIN32_PATH_CAP;
    ofn.lpstrInitialDir = wdir[0] ? wdir : 0;
    ofn.lpstrTitle      = wtitle;
    ofn.Flags           = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;

    b32 ok = 0;
    if (get_open(&ofn) && wfile[0]) {
        win32_wide_to_utf8(wfile, -1, out_path, (int)out_cap);
        ok = out_path[0] != 0;
    }
    scratch_end(scratch);
    FreeLibrary(dll);
    return ok;
}
