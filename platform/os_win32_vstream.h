#pragma once

/*
 * Windows Progressive HTTP Video Stream Buffer & Persistent Disk Cache Helper.
 * Pure C11, 100% CRT-free, zero app-domain types.
 * Included directly from platform/os_win32_video.h before os_win32_webm.h.
 */

enum {
    WIN_VSTREAM_INIT_CAP     = 65536,
    WIN_VSTREAM_PREALLOC_MAX = 8 * 1024 * 1024,
    WIN_VSTREAM_HDR_BYTES    = 12,
};

typedef struct {
    volatile LONG      ref_count;
    CRITICAL_SECTION   mu;
    CONDITION_VARIABLE cv;
    u8                *data;
    isize              len;
    isize              cap;
    i64                content_len;
    b32                eof;
    b32                failed;
    b32                cancelled;
    b32                woke_first;
    b32                saved_cache;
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
        DeleteCriticalSection(&st->mu);
        os_mem_free(st);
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

static DWORD WINAPI win_vstream_dl_thread(LPVOID arg) {
    WinVidStream *st = (WinVidStream *)arg;
    i32 status = 0;
    char err[ERR_CAP];
    b32 ok = os_http_get_stream(st->url, MB(WIN_VIDEO_MAX_MB),
                                win_vstream_on_chunk, st, &status, err);

    b32 save_cache = 0;
    EnterCriticalSection(&st->mu);
    if (ok && status == HTTP_OK && !st->cancelled && !st->failed && st->len > 0) {
        st->eof = 1;
        if (st->content_len <= 0) st->content_len = (i64)st->len;
        save_cache = (st->cache_path[0] != 0) ? 1 : 0;
    } else {
        st->failed = 1;
        st->eof = 1;
    }
    WakeAllConditionVariable(&st->cv);
    LeaveCriticalSection(&st->mu);

    if (save_cache) {
        if (os_fs_write_file_atomic(st->cache_path, st->data, st->len)) {
            EnterCriticalSection(&st->mu);
            st->saved_cache = 1;
            LeaveCriticalSection(&st->mu);
        }
    }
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

static i64 win_vstream_read_at(WinVidStream *st, i64 *pos_io, void *buf, usize len) {
    if (!st || !pos_io || !buf) return -1;
    if (len == 0) return 0;
    EnterCriticalSection(&st->mu);
    while (!st->cancelled && !st->failed && !st->eof && *pos_io >= st->len) {
        SleepConditionVariableCS(&st->cv, &st->mu, INFINITE);
    }
    if (st->cancelled || st->failed) {
        LeaveCriticalSection(&st->mu);
        return -1;
    }
    if (*pos_io < 0 || *pos_io >= st->len) {
        LeaveCriticalSection(&st->mu);
        return 0;
    }
    isize avail = st->len - (isize)(*pos_io);
    usize take = (len < (usize)avail) ? len : (usize)avail;
    mem_copy(buf, st->data + *pos_io, take);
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
