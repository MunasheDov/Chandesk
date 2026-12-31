#pragma once

/*
 * Linux Synchronous HTTP POST & Custom-Header GET via libcurl (Pure C11).
 * Included at the bottom of platform/os_linux_net.c.
 */

enum {
    OS_CURLOPT_POST             = 47,
    OS_CURLOPT_POSTFIELDS       = 10015,
    OS_CURLOPT_POSTFIELDSIZE    = 60,
    OS_CURL_POST_TIMEOUT_MS     = 60000L,
    OS_CURL_HDR_LINE_CAP        = 512,
    OS_CURL_CT_HDR_CAP          = 256,
};

static void *curl_append_extra_headers(void *slist, const char *extra_headers) {
    if (!extra_headers || !extra_headers[0] || !g_curl.slist_append) return slist;
    const char *p = extra_headers;
    while (*p) {
        while (*p == '\r' || *p == '\n') p++;
        if (!*p) break;
        const char *s = p;
        while (*p && *p != '\r' && *p != '\n') p++;
        isize len = (isize)(p - s);
        if (len > 0 && len < OS_CURL_HDR_LINE_CAP) {
            char line[OS_CURL_HDR_LINE_CAP];
            mem_copy(line, s, (usize)len);
            line[len] = 0;
            slist = g_curl.slist_append(slist, line);
        }
    }
    return slist;
}

static b32 linux_http_sync_req(const char *url, b32 is_post, const char *content_type,
                               const char *extra_headers, const u8 *post_body, isize post_len,
                               isize max_bytes, u8 **out_body, isize *out_len,
                               i32 *out_status, char out_err[ERR_CAP]) {
    if (out_body) *out_body = 0;
    if (out_len) *out_len = 0;
    if (out_status) *out_status = 0;
    if (out_err) out_err[0] = 0;
    if (!url || !url[0] || !str_url_is_http(url)) {
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "Invalid HTTP URL");
        return 0;
    }
    if (!curl_ensure_loaded()) {
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "libcurl.so.4 not available");
        return 0;
    }

    void *eh = g_curl.easy_init();
    if (!eh) {
        if (out_err) cstr_copy_cstr(out_err, ERR_CAP, "curl_easy_init failed");
        return 0;
    }

    CurlBuf buf = {0};
    buf.max_bytes = (max_bytes > 0) ? max_bytes : MB(OS_CURL_MAX_BODY_MB);
    CurlHdrCapture hcap = {0};
    hcap.buf = &buf;

    void *slist = 0;
    if (is_post && content_type && content_type[0] && g_curl.slist_append) {
        char ct[OS_CURL_CT_HDR_CAP];
        cstr_fmt(ct, (isize)sizeof(ct), "Content-Type: %s", content_type);
        slist = g_curl.slist_append(slist, ct);
        /* Disable Expect: 100-continue which stalls some proxies/CDNs */
        slist = g_curl.slist_append(slist, "Expect:");
    }
    slist = curl_append_extra_headers(slist, extra_headers);

    long total_ms = is_post ? OS_CURL_POST_TIMEOUT_MS : OS_CURL_TOTAL_TIMEOUT_MS;
    curl_apply_common_opts(eh, url, OS_CURL_SYNC_BUFSIZE, OS_CURL_CONN_TIMEOUT_MS, total_ms);
    g_curl.easy_setopt(eh, OS_CURLOPT_WRITEFUNCTION, curl_write_cb);
    g_curl.easy_setopt(eh, OS_CURLOPT_WRITEDATA, &buf);
    g_curl.easy_setopt(eh, OS_CURLOPT_HEADERFUNCTION, curl_header_cb);
    g_curl.easy_setopt(eh, OS_CURLOPT_HEADERDATA, &hcap);
    if (slist) g_curl.easy_setopt(eh, OS_CURLOPT_HTTPHEADER, slist);
    if (is_post) {
        g_curl.easy_setopt(eh, OS_CURLOPT_POST, 1L);
        g_curl.easy_setopt(eh, OS_CURLOPT_POSTFIELDS, post_body ? (const char *)post_body : "");
        g_curl.easy_setopt(eh, OS_CURLOPT_POSTFIELDSIZE, (long)post_len);
    }

    b32 admitted = os_gate_begin(&hcap.permit, url, out_status);
    i32 rc = admitted ? g_curl.easy_perform(eh) : 0;
    if (slist && g_curl.slist_free_all) g_curl.slist_free_all(slist);

    long http_code = 0;
    if (admitted) {
        g_curl.easy_getinfo(eh, OS_CURLINFO_RESPONSE_CODE, &http_code);
        os_gate_finish(&hcap.permit, (i32)http_code, rc == 0);
    }
    if (g_curl.easy_cleanup) g_curl.easy_cleanup(eh);

    if (!admitted) {
        if (out_err && out_status) {
            if (*out_status == OS_HTTP_DENIED) {
                cstr_copy_cstr(out_err, ERR_CAP, "Blocked after repeated errors");
            } else if (*out_status == OS_HTTP_DEFERRED) {
                cstr_copy_cstr(out_err, ERR_CAP, "Waiting on cooldown — try again shortly");
            }
        }
        return 0;
    }
    if (out_status) *out_status = (i32)http_code;
    if (rc != 0) {
        os_mem_free(buf.data);
        if (out_err) {
            const char *msg = g_curl.easy_strerror ? g_curl.easy_strerror(rc) : "curl error";
            cstr_fmt(out_err, ERR_CAP, "%s", msg ? msg : "curl error");
        }
        return 0;
    }
    if (out_body) *out_body = buf.data;
    else os_mem_free(buf.data);
    if (out_len) *out_len = buf.len;
    return 1;
}

b32 os_http_get_sync_hdr(const char *url, const char *extra_headers, isize max_bytes,
                         u8 **out_body, isize *out_len, i32 *out_status,
                         char out_err[ERR_CAP]) {
    return linux_http_sync_req(url, 0, 0, extra_headers, 0, 0, max_bytes,
                               out_body, out_len, out_status, out_err);
}

b32 os_http_post_sync(const char *url, const char *content_type, const char *extra_headers,
                      const u8 *body, isize body_len, isize max_resp_bytes,
                      u8 **out_body, isize *out_len, i32 *out_status,
                      char out_err[ERR_CAP]) {
    return linux_http_sync_req(url, 1, content_type, extra_headers, body, body_len, max_resp_bytes,
                               out_body, out_len, out_status, out_err);
}
