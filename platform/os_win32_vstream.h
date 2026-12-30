#pragma once

#include "base/base_http_retry.h"
#include "base/base_mp4.h"

/*
 * Windows Progressive HTTP Video Stream Buffer & Persistent Disk Cache Helper.
 * Pure C11, 100% CRT-free, zero app-domain types.
 * Included directly from platform/os_win32_video.h before os_win32_webm.h.
 */

enum {
    WIN_VSTREAM_INIT_CAP     = 65536,
    WIN_VSTREAM_PREALLOC_MAX = 8 * 1024 * 1024,
    WIN_VSTREAM_TAIL_MAX     = 4 * 1024 * 1024,
    WIN_VSTREAM_TAIL_MAX_REQ = 3,
    WIN_VSTREAM_HDR_BYTES    = 12,
};

typedef struct {
    volatile LONG      ref_count;
    CRITICAL_SECTION   mu;
    CONDITION_VARIABLE cv;
    u8                *data;
    isize              len;
    isize              cap;
    u8                *tail_data;
    i64                tail_off;
    isize              tail_len;
    i64                tail_req_off;
    b32                tail_inflight;
    i32                tail_fetches;
    i64                content_len;
    b32                eof;
    b32                failed;
    b32                cancelled;
    b32                woke_first;
    b32                saved_cache;
    i32                http_status;
    i32                retry_after_sec;
    char               url[WIN_VIDEO_URL_CAP];
    char               cache_path[PATH_CAP];
} WinVidStream;

static WinVidStream *win_vstream_create(const char *url, const char *cache_path) {
    WinVidStream *st = (WinVidStream *)os_mem_calloc(1, sizeof(WinVidStream));
    if (!st) return 0;
    InitializeCriticalSection(&st->mu);
    InitializeConditionVariable(&st->cv);
    st->ref_count = 1;
    st->content_len = -1;
    if (url) cstr_copy_cstr(st->url, (isize)sizeof(st->url), url);
    if (cache_path) cstr_copy_cstr(st->cache_path, (isize)sizeof(st->cache_path), cache_path);
    return st;
}

static void win_vstream_ref(WinVidStream *st) {
    if (st) InterlockedIncrement(&st->ref_count);
}

static void win_vstream_unref(WinVidStream *st) {
    if (st && InterlockedDecrement(&st->ref_count) == 0) {
        os_mem_free(st->data);
        os_mem_free(st->tail_data);
        DeleteCriticalSection(&st->mu);
        os_mem_free(st);
    }
}

static DWORD WINAPI win_vstream_tail_thread(LPVOID arg) {
    WinVidStream *st = (WinVidStream *)arg;
    EnterCriticalSection(&st->mu);
    i64 off = st->tail_req_off;
    i64 end = st->content_len - 1;
    b32 dead = st->cancelled || st->failed || st->eof;
    LeaveCriticalSection(&st->mu);
    u8 *tbuf = 0;
    isize tlen = 0;
    if (!dead && off > 0 && end >= off && (end - off + 1) <= WIN_VSTREAM_TAIL_MAX) {
        i32 status = 0;
        if (!win32_http_get_range(st->url, off, end, WIN_VSTREAM_TAIL_MAX, &tbuf, &tlen, &status)) {
            os_mem_free(tbuf);
            tbuf = 0;
            tlen = 0;
        }
    }
    u8 *old_tail = 0;
    EnterCriticalSection(&st->mu);
    st->tail_inflight = 0;
    if (!st->cancelled && tbuf && tlen > 0) {
        old_tail = st->tail_data;
        st->tail_data = tbuf;
        st->tail_off = off;
        st->tail_len = tlen;
        tbuf = 0;
    }
    WakeAllConditionVariable(&st->cv);
    LeaveCriticalSection(&st->mu);
    os_mem_free(old_tail);
    os_mem_free(tbuf);
    os_wake_event_loop();
    os_scratch_release();
    win_vstream_unref(st);
    return 0;
}

static void win_vstream_maybe_fetch_tail_locked(WinVidStream *st, i64 off) {
    if (st->tail_inflight || st->tail_fetches >= WIN_VSTREAM_TAIL_MAX_REQ ||
        st->cancelled || st->failed || st->eof || st->content_len <= 0) return;
    if (st->tail_data && off >= st->tail_off && off < st->tail_off + (i64)st->tail_len) return;
    i64 tail_sz = st->content_len - off;
    if (off <= (i64)st->len || tail_sz <= 0 || tail_sz > WIN_VSTREAM_TAIL_MAX) return;
    st->tail_inflight = 1;
    st->tail_fetches++;
    st->tail_req_off = off;
    win_vstream_ref(st);
    HANDLE th = CreateThread(0, 0, win_vstream_tail_thread, st, 0, 0);
    if (th) CloseHandle(th);
    else {
        st->tail_inflight = 0;
        win_vstream_unref(st);
    }
}

static void win_vstream_cancel(WinVidStream *st) {
    if (!st) return;
    EnterCriticalSection(&st->mu);
    st->cancelled = 1;
    WakeAllConditionVariable(&st->cv);
    LeaveCriticalSection(&st->mu);
}

static u64 win_vstream_ram_bytes(WinVidStream *st) {
    if (!st) return 0;
    EnterCriticalSection(&st->mu);
    u64 cap = (u64)st->cap;
    LeaveCriticalSection(&st->mu);
    return cap;
}

static b32 win_vstream_on_chunk(const u8 *chunk, isize len, isize content_length, void *ctx) {
    WinVidStream *st = (WinVidStream *)ctx;
    b32 wake = 0;
    EnterCriticalSection(&st->mu);
    if (st->cancelled) {
        LeaveCriticalSection(&st->mu);
        return 0;
    }
    if (content_length > 0 && st->content_len <= 0) {
        st->content_len = (i64)content_length;
        if (st->cap == 0) {
            isize pre = isize_min(content_length, WIN_VSTREAM_PREALLOC_MAX);
            if (pre >= WIN_VSTREAM_INIT_CAP) {
                u8 *nb = (u8 *)os_mem_alloc((usize)pre);
                if (nb) {
                    st->data = nb;
                    st->cap = pre;
                }
            }
        }
    }
    if (chunk && len > 0) {
        isize limit = MB(WIN_VIDEO_MAX_MB);
        if (st->len >= limit || len > limit - st->len) {
            st->failed = 1;
            WakeAllConditionVariable(&st->cv);
            LeaveCriticalSection(&st->mu);
            return 0;
        }
        isize need = st->len + len;
        if (need > st->cap) {
            isize ncap = st->cap > 0 ? st->cap * 2 : WIN_VSTREAM_INIT_CAP;
            while (ncap < need && ncap < limit) ncap *= 2;
            if (ncap > limit) ncap = limit;
            u8 *nb = (u8 *)os_mem_realloc(st->data, (usize)ncap);
            if (!nb) {
                st->failed = 1;
                WakeAllConditionVariable(&st->cv);
                LeaveCriticalSection(&st->mu);
                return 0;
            }
            st->data = nb;
            st->cap = ncap;
        }
        mem_copy(st->data + st->len, chunk, (usize)len);
        st->len += len;
        if (st->tail_fetches == 0 && st->content_len > 0) {
            i64 moov_off = 0;
            if (base_mp4_tail_moov_offset(st->data, st->len, st->content_len, WIN_VSTREAM_TAIL_MAX, &moov_off)) {
                win_vstream_maybe_fetch_tail_locked(st, moov_off);
            }
        }
        if (!st->woke_first) {
            st->woke_first = 1;
            wake = 1;
        }
        WakeAllConditionVariable(&st->cv);
    }
    LeaveCriticalSection(&st->mu);
    if (wake) os_wake_event_loop();
    return 1;
}

static void win_vstream_get_status(WinVidStream *st, i32 *out_status, i32 *out_retry_after) {
    if (out_status) *out_status = 0;
    if (out_retry_after) *out_retry_after = 0;
    if (!st) return;
    EnterCriticalSection(&st->mu);
    if (out_status) *out_status = st->http_status;
    if (out_retry_after) *out_retry_after = st->retry_after_sec;
    LeaveCriticalSection(&st->mu);
}

static b32 win_vstream_saved_cache(WinVidStream *st) {
    if (!st) return 0;
    EnterCriticalSection(&st->mu);
    b32 saved = st->saved_cache;
    LeaveCriticalSection(&st->mu);
    return saved;
}

static DWORD WINAPI win_vstream_dl_thread(LPVOID arg) {
    WinVidStream *st = (WinVidStream *)arg;
    i32 status = 0;
    char err[ERR_CAP];
    b32 ok = os_http_get_stream(st->url, MB(WIN_VIDEO_MAX_MB),
                                win_vstream_on_chunk, st, &status, err);

    b32 save_cache = 0;
    u8 *save_data = 0;
    isize save_len = 0;
    EnterCriticalSection(&st->mu);
    st->http_status = status;
    st->retry_after_sec = os_http_parse_retry_after_err(err);
    b32 good = (ok && status == HTTP_OK && !st->cancelled && !st->failed && st->len > 0) ? 1 : 0;
    if (good) {
        if (st->content_len <= 0) st->content_len = (i64)st->len;
        if (st->cache_path[0] != 0) {
            save_cache = 1;
            save_data = st->data;
            save_len = st->len;
        }
    }
    LeaveCriticalSection(&st->mu);

    b32 wrote = 0;
    if (save_cache) {
        wrote = os_fs_write_file_atomic(st->cache_path, save_data, save_len);
    }

    EnterCriticalSection(&st->mu);
    if (good && !st->cancelled && !st->failed) {
        st->saved_cache = wrote;
        st->eof = 1;
    } else {
        st->failed = 1;
        st->eof = 1;
    }
    WakeAllConditionVariable(&st->cv);
    LeaveCriticalSection(&st->mu);
    os_wake_event_loop();
    os_scratch_release();
    win_vstream_unref(st);
    return 0;
}

static b32 win_vstream_start_download(WinVidStream *st) {
    if (!st) return 0;
    win_vstream_ref(st);
    HANDLE th = CreateThread(0, 0, win_vstream_dl_thread, st, 0, 0);
    if (!th) {
        EnterCriticalSection(&st->mu);
        st->failed = 1;
        st->eof = 1;
        WakeAllConditionVariable(&st->cv);
        LeaveCriticalSection(&st->mu);
        win_vstream_unref(st);
        return 0;
    }
    CloseHandle(th);
    return 1;
}

static b32 win_vstream_wait_length(WinVidStream *st, i64 *out_len) {
    if (!st || !out_len) return 0;
    EnterCriticalSection(&st->mu);
    while (!st->cancelled && !st->failed && !st->eof && st->content_len <= 0) {
        SleepConditionVariableCS(&st->cv, &st->mu, INFINITE);
    }
    b32 ok = (!st->cancelled && !st->failed && (st->content_len > 0 || st->len > 0)) ? 1 : 0;
    *out_len = st->content_len > 0 ? st->content_len : (i64)st->len;
    LeaveCriticalSection(&st->mu);
    return ok;
}

static i64 win_vstream_read_at(WinVidStream *st, i64 *pos_io, void *buf, usize len) {
    if (!st || !pos_io || !buf) return -1;
    if (len == 0) return 0;
    EnterCriticalSection(&st->mu);
    for (;;) {
        if (st->cancelled || st->failed) break;
        if (st->content_len > 0 && *pos_io >= st->content_len) break;
        if (*pos_io < (i64)st->len) break;
        if (st->tail_data && *pos_io >= st->tail_off && *pos_io < st->tail_off + (i64)st->tail_len) break;
        if (st->eof) break;
        SleepConditionVariableCS(&st->cv, &st->mu, INFINITE);
    }
    if (st->cancelled || st->failed) {
        LeaveCriticalSection(&st->mu);
        return -1;
    }
    b32 at_end = (st->content_len > 0 && *pos_io >= st->content_len) ? 1 : 0;
    b32 in_tail = (!at_end && st->tail_data && *pos_io >= st->tail_off &&
                   *pos_io < st->tail_off + (i64)st->tail_len);
    if (*pos_io < 0 || at_end || (!in_tail && *pos_io >= (i64)st->len)) {
        LeaveCriticalSection(&st->mu);
        return 0;
    }
    const u8 *src = in_tail ? (st->tail_data + (isize)(*pos_io - st->tail_off))
                            : (st->data + (isize)(*pos_io));
    isize avail = in_tail ? (st->tail_len - (isize)(*pos_io - st->tail_off))
                          : (st->len - (isize)(*pos_io));
    usize take = (len < (usize)avail) ? len : (usize)avail;
    mem_copy(buf, src, take);
    *pos_io += (i64)take;
    LeaveCriticalSection(&st->mu);
    return (i64)take;
}

static i32 win_vstream_seek(WinVidStream *st, i64 *pos_io, i64 offset, i32 whence) {
    if (!st || !pos_io) return -1;
    EnterCriticalSection(&st->mu);
    i64 target = *pos_io;
    if (whence == 0) {
        target = offset;
    } else if (whence == 1) {
        target = *pos_io + offset;
    } else {
        while (!st->cancelled && !st->failed && !st->eof && st->content_len <= 0) {
            SleepConditionVariableCS(&st->cv, &st->mu, INFINITE);
        }
        if (st->cancelled || st->failed) {
            LeaveCriticalSection(&st->mu);
            return -1;
        }
        i64 end_pos = (st->content_len > 0) ? st->content_len : (i64)st->len;
        target = end_pos + offset;
    }
    b32 ok = 0;
    if (!st->cancelled && !st->failed && target >= 0) {
        if ((!st->eof || target <= (i64)st->len) &&
            (st->content_len <= 0 || target <= st->content_len)) {
            *pos_io = target;
            win_vstream_maybe_fetch_tail_locked(st, target);
            ok = 1;
        }
    }
    LeaveCriticalSection(&st->mu);
    return ok ? 0 : -1;
}

static b32 win_vstream_wait_header(WinVidStream *st, i32 min_bytes, u8 *out_hdr, i32 *out_got) {
    if (out_got) *out_got = 0;
    if (!st) return 0;
    EnterCriticalSection(&st->mu);
    while (!st->cancelled && !st->failed && !st->eof && st->len < min_bytes) {
        SleepConditionVariableCS(&st->cv, &st->mu, INFINITE);
    }
    b32 ok = (!st->cancelled && !st->failed && st->len > 0) ? 1 : 0;
    if (ok && out_hdr && min_bytes > 0) {
        i32 n = (st->len < min_bytes) ? (i32)st->len : min_bytes;
        mem_copy(out_hdr, st->data, (usize)n);
        if (out_got) *out_got = n;
    }
    LeaveCriticalSection(&st->mu);
    return ok;
}

static b32 win_vstream_wait_eof(WinVidStream *st) {
    if (!st) return 0;
    EnterCriticalSection(&st->mu);
    while (!st->cancelled && !st->failed && !st->eof) {
        SleepConditionVariableCS(&st->cv, &st->mu, INFINITE);
    }
    b32 ok = (!st->cancelled && !st->failed && st->eof && st->len > 0) ? 1 : 0;
    LeaveCriticalSection(&st->mu);
    return ok;
}

static b32 win32_file_exists_nonempty_w(const wchar_t *wpath) {
    if (!wpath || !wpath[0]) return 0;
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(wpath, GetFileExInfoStandard, &fad)) return 0;
    if (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return 0;
    return (fad.nFileSizeHigh > 0 || fad.nFileSizeLow > 0) ? 1 : 0;
}

static b32 win32_url_is_cached_in_dir(const char *cdir, const char *url) {
    if (!cdir || !cdir[0] || !url || !url[0]) return 0;
    ArenaTemp sc = scratch_begin(0, 0);
    char *u8p = arena_push(sc.arena, char, PATH_CAP);
    wchar_t *wp = arena_push(sc.arena, wchar_t, WIN32_PATH_CAP);
    b32 ok = 0;
    if (base_url_cache_path(cdir, url, u8p, PATH_CAP)) {
        win32_utf8_to_wide(u8p, cstr_len(u8p), wp, WIN32_PATH_CAP);
        ok = win32_file_exists_nonempty_w(wp);
    }
    scratch_end(sc);
    return ok;
}
