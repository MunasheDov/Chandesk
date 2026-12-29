#pragma once

/*
 * Disk Cache Helpers for ChanDesk (included ONLY by app/chan_jobs.c).
 *   - Config INI I/O (~/.config/chandesk/config.ini)
 *   - Stale-while-revalidate API cache (~/.cache/chandesk/api/boards.json, cat_<board>.json)
 *   - Content-addressed media cache (~/.cache/chandesk/thumbs/, media/) + LRU pruning
 */

static char g_thumbs_dir[PATH_CAP];
static char g_media_dir[PATH_CAP];
static char g_api_dir[PATH_CAP];
static char g_downloads_dir[PATH_CAP];
static b32  g_dirs_inited = 0;

/* ---- Config File I/O ---- */

static void chan_config_path(char *out, isize cap) {
    char dir[PATH_CAP];
    dir[0] = 0;
    os_get_app_dir(OS_DIR_CONFIG, "chandesk", dir, (isize)sizeof(dir));
    if (dir[0]) {
        os_fs_mkdir_p(dir);
        cstr_fmt(out, cap, "%s/config.ini", dir);
    } else {
        cstr_copy_cstr(out, cap, "config.ini");
    }
}

Str chan_read_config_file(Arena *scratch) {
    if (!scratch) return STR_EMPTY;
    char path[CHAN_CACHE_PATH_CAP];
    chan_config_path(path, (isize)sizeof(path));

    u8 *data = 0;
    isize len = 0;
    if (!os_fs_read_file(path, KB(CHAN_CONFIG_MAX_KB), &data, &len) || !data || len <= 0) {
        os_mem_free(data);
        return STR_EMPTY;
    }

    u8 *buf = arena_push_raw(scratch, u8, len + 1);
    mem_copy(buf, data, (usize)len);
    buf[len] = 0;
    os_mem_free(data);
    return str_make(buf, len);
}

void chan_write_config_file(Str contents) {
    char path[CHAN_CACHE_PATH_CAP];
    chan_config_path(path, (isize)sizeof(path));
    os_fs_write_file_atomic(path, contents.data, contents.len);
}

i64 chan_config_mtime_sec(void) {
    char path[CHAN_CACHE_PATH_CAP];
    chan_config_path(path, (isize)sizeof(path));
    return os_fs_mtime_sec(path);
}

/* ---- Cache Directory Initialization ---- */

static void chan_init_cache_dirs(void) {
    if (g_dirs_inited) return;
    g_dirs_inited = 1;
    char cache_base[PATH_CAP];
    cache_base[0] = 0;
    os_get_app_dir(OS_DIR_CACHE, "chandesk", cache_base, (isize)sizeof(cache_base));
    if (cache_base[0]) {
        cstr_fmt(g_thumbs_dir, (isize)sizeof(g_thumbs_dir), "%s/thumbs", cache_base);
        cstr_fmt(g_media_dir, (isize)sizeof(g_media_dir), "%s/media", cache_base);
        cstr_fmt(g_api_dir, (isize)sizeof(g_api_dir), "%s/api", cache_base);
    } else {
        cstr_copy_cstr(g_thumbs_dir, (isize)sizeof(g_thumbs_dir), "cache_thumbs");
        cstr_copy_cstr(g_media_dir, (isize)sizeof(g_media_dir), "cache_media");
        cstr_copy_cstr(g_api_dir, (isize)sizeof(g_api_dir), "cache_api");
    }
    os_fs_mkdir_p(g_thumbs_dir);
    os_fs_mkdir_p(g_media_dir);
    os_fs_mkdir_p(g_api_dir);

    g_downloads_dir[0] = 0;
    os_get_app_dir(OS_DIR_DOWNLOADS, "chandesk", g_downloads_dir, (isize)sizeof(g_downloads_dir));
    if (!g_downloads_dir[0]) {
        cstr_copy_cstr(g_downloads_dir, (isize)sizeof(g_downloads_dir), ".");
    }
}

/* ---- Stale-While-Revalidate API Disk Cache (boards.json & cat_<board>.json) ---- */

static void chan_api_boards_path(char *out, isize cap) {
    chan_init_cache_dirs();
    cstr_fmt(out, cap, "%s/boards.json", g_api_dir);
}

static void chan_api_board_file(const char *board, const char *ext, char *out, isize cap) {
    chan_init_cache_dirs();
    char safe[CHAN_CACHE_BOARD_CAP];
    isize w = 0;
    for (const char *p = board ? board : ""; *p && w + 1 < (isize)sizeof(safe); ++p) {
        if (ascii_is_alnum((u8)*p)) safe[w++] = (char)ascii_lower((u8)*p);
    }
    safe[w] = 0;
    cstr_fmt(out, cap, "%s/cat_%s.%s", g_api_dir, safe[0] ? safe : "g", ext);
}

static void chan_api_catalog_path(const char *board, char *out, isize cap) {
    chan_api_board_file(board, "json", out, cap);
}

static void chan_api_catalog_lm_path(const char *board, char *out, isize cap) {
    chan_api_board_file(board, "lm", out, cap);
}

static void chan_api_cache_save_boards(const u8 *body, isize len) {
    if (!body || len <= 0) return;
    char path[CHAN_CACHE_PATH_CAP];
    chan_api_boards_path(path, (isize)sizeof(path));
    os_fs_write_file_atomic(path, body, len);
}

static void chan_api_cache_save_catalog(const char *board, const u8 *body, isize len, const char *last_modified) {
    if (!board || !board[0] || !body || len <= 0) return;
    char path[CHAN_CACHE_PATH_CAP];
    chan_api_catalog_path(board, path, (isize)sizeof(path));
    os_fs_write_file_atomic(path, body, len);
    if (last_modified && last_modified[0]) {
        char lm_path[CHAN_CACHE_PATH_CAP];
        chan_api_catalog_lm_path(board, lm_path, (isize)sizeof(lm_path));
        os_fs_write_file_atomic(lm_path, (const u8 *)last_modified, cstr_len(last_modified));
    }
}

isize chan_load_cached_boards(Arena *a, Board **out_boards, i64 *out_age_sec) {
    if (out_age_sec) *out_age_sec = (i64)CHAN_UNKNOWN_AGE_SEC;
    if (!a || !out_boards) return 0;
    *out_boards = 0;
    char path[CHAN_CACHE_PATH_CAP];
    chan_api_boards_path(path, (isize)sizeof(path));
    u8 *body = 0;
    isize len = 0;
    if (!os_fs_read_file(path, MB(CHAN_BOARDS_MAX_MB), &body, &len) || !body || len <= 0) {
        os_mem_free(body);
        return 0;
    }
    if (out_age_sec) {
        i64 mt = os_fs_mtime_sec(path);
        i64 now_u = os_unix_time_sec();
        *out_age_sec = (mt > 0 && now_u >= mt) ? (now_u - mt) : (i64)CHAN_UNKNOWN_AGE_SEC;
    }
    isize n = boundary_parse_boards_json(a, str_make(body, len), out_boards);
    os_mem_free(body);
    return n;
}

b32 chan_load_cached_catalog(const char *board, CatalogData *out_cat, char out_lm[LM_CAP]) {
    enum { kBoardsMaxMb = 4, kCatMaxMb = 8, kCatArenaKb = 256 };
    (void)kBoardsMaxMb;
    if (out_lm) out_lm[0] = 0;
    if (!board || !board[0] || !out_cat) return 0;
    char path[CHAN_CACHE_PATH_CAP];
    chan_api_catalog_path(board, path, (isize)sizeof(path));
    u8 *body = 0;
    isize len = 0;
    if (!os_fs_read_file(path, MB(kCatMaxMb), &body, &len) || !body || len <= 0) {
        os_mem_free(body);
        return 0;
    }
    out_cat->arena = arena_create(KB(kCatArenaKb));
    b32 ok = boundary_parse_catalog_json(out_cat, str_from_cstr(board), str_make(body, len));
    os_mem_free(body);
    if (!ok) {
        arena_destroy(&out_cat->arena);
        CatalogData z = {0};
        *out_cat = z;
        return 0;
    }
    char lm_buf[LM_CAP] = {0};
    char lm_path[CHAN_CACHE_PATH_CAP];
    chan_api_catalog_lm_path(board, lm_path, (isize)sizeof(lm_path));
    u8 *lm_data = 0;
    isize lm_len = 0;
    if (os_fs_read_file(lm_path, CHAN_LM_FILE_MAX_BYTES, &lm_data, &lm_len) && lm_data && lm_len > 0) {
        Str trimmed = str_trim(str_make(lm_data, lm_len));
        cstr_copy(lm_buf, (isize)sizeof(lm_buf), trimmed);
    }
    os_mem_free(lm_data);
    if (out_lm) cstr_copy_cstr(out_lm, LM_CAP, lm_buf);
    cstr_copy_cstr(out_cat->last_modified, (isize)sizeof(out_cat->last_modified), lm_buf);
    out_cat->fetched_at = 0.0; /* Mark stale so background network refresh updates it cleanly */
    return 1;
}

/* ---- Media Disk Cache & LRU Pruning ---- */

static void chan_media_cache_path(const char *url, b32 is_thumb, char *out, isize cap) {
    const char *dir = is_thumb ? g_thumbs_dir : g_media_dir;
    isize ulen = cstr_len(url);
    u64 h1 = hash64_bytes_seed(url, ulen, kFnvSeed1);
    u64 h2 = hash64_bytes_seed(url, ulen, kFnvSeed2);

    char ext[CHAN_EXT_BUF_CAP] = ".bin";
    const char *q = cstr_find_char(url, '?');
    const char *frag = cstr_find_char(url, '#');
    const char *path_end = url + ulen;
    if (q && q < path_end) path_end = q;
    if (frag && frag < path_end) path_end = frag;

    const char *dot = 0;
    const char *sl = 0;
    for (const char *p = url; p < path_end; ++p) {
        if (*p == '/') sl = p;
        else if (*p == '.') dot = p;
    }
    if (dot && (!sl || dot > sl)) {
        isize elen = (isize)(path_end - dot);
        if (elen >= 2 && elen <= CHAN_EXT_MAX_LEN) {
            b32 ok = 1;
            for (isize i = 1; i < elen; ++i) {
                if (!ascii_is_alnum((u8)dot[i])) {
                    ok = 0;
                    break;
                }
            }
            if (ok) {
                mem_copy(ext, dot, (usize)elen);
                ext[elen] = 0;
            }
        }
    }
    cstr_fmt(out, cap, "%s/%016llx%016llx%s", dir, h1, h2, ext);
}

static void chan_sort_dir_entries_by_mtime(OS_DirEntry *entries, isize count) {
    isize gap = 1;
    while (gap < count / CHAN_SHELL_GAP_FACTOR) gap = gap * CHAN_SHELL_GAP_FACTOR + 1;
    while (gap >= 1) {
        for (isize i = gap; i < count; ++i) {
            OS_DirEntry key = entries[i];
            isize j = i;
            while (j >= gap && entries[j - gap].mtime_sec > key.mtime_sec) {
                entries[j] = entries[j - gap];
                j -= gap;
            }
            entries[j] = key;
        }
        gap /= CHAN_SHELL_GAP_FACTOR;
    }
}

static void chan_media_cache_prune_dir(const char *dir, u64 max_bytes, isize max_entries) {
    if (!dir || !dir[0]) return;
    OS_DirEntry *entries = (OS_DirEntry *)os_mem_alloc((usize)max_entries * sizeof(OS_DirEntry));
    if (!entries) return;

    isize raw_count = os_fs_list_dir(dir, entries, max_entries);
    isize nfiles = 0;
    u64 total = 0;
    for (isize i = 0; i < raw_count; ++i) {
        if (entries[i].is_dir || entries[i].name[0] == 0 || entries[i].name[0] == '.' || entries[i].size < 0) continue;
        total += (u64)entries[i].size;
        if (nfiles != i) entries[nfiles] = entries[i];
        nfiles++;
    }

    if (total > max_bytes && nfiles > 0) {
        chan_sort_dir_entries_by_mtime(entries, nfiles);
        for (isize i = 0; i < nfiles && total > max_bytes; ++i) {
            char full[CHAN_PRUNE_PATH_CAP];
            cstr_fmt(full, (isize)sizeof(full), "%s/%s", dir, entries[i].name);
            if (os_fs_remove(full)) {
                u64 sz = (u64)entries[i].size;
                total = (total > sz) ? (total - sz) : 0;
            }
        }
    }
    os_mem_free(entries);
}

static b32 chan_media_read_disk_cache(const char *url, b32 is_thumb, u8 **out_bytes, isize *out_len) {
    enum { kThumbMaxMb = 4, kMediaMaxMb = 256 };
    char cpath[CHAN_CACHE_PATH_CAP];
    chan_media_cache_path(url, is_thumb, cpath, (isize)sizeof(cpath));
    isize max_sz = is_thumb ? MB(kThumbMaxMb) : MB(kMediaMaxMb);
    u8 *cached = 0;
    isize clen = 0;
    PROF_BEGIN("img_disk_read");
    b32 hit = os_fs_read_file(cpath, max_sz, &cached, &clen) && cached && clen > 0;
    PROF_END();
    if (hit) {
        os_fs_touch(cpath);
        if (out_bytes) {
            *out_bytes = cached;
            if (out_len) *out_len = clen;
        } else {
            os_mem_free(cached);
        }
        return 1;
    }
    os_mem_free(cached);
    return 0;
}

static void chan_media_write_disk_cache(const char *url, b32 is_thumb, const u8 *body, isize len) {
    if (!url || !url[0] || !body || len <= 0) return;
    char cpath[CHAN_CACHE_PATH_CAP];
    chan_media_cache_path(url, is_thumb, cpath, (isize)sizeof(cpath));
    PROF_BEGIN("img_disk_write");
    os_fs_write_file_atomic(cpath, body, len);
    PROF_END();
}

static b32 chan_media_download_to_cache(const char *url, b32 is_thumb, char *out_path, isize out_cap,
                                        u8 **out_bytes, isize *out_len) {
    enum { kThumbMaxMb = 4, kMediaMaxMb = 256 };
    chan_media_cache_path(url, is_thumb, out_path, out_cap);
    if (chan_media_read_disk_cache(url, is_thumb, out_bytes, out_len)) {
        return 1;
    }
    isize max_sz = is_thumb ? MB(kThumbMaxMb) : MB(kMediaMaxMb);

    u8 *body = 0;
    isize len = 0;
    i32 status = 0;
    char lm[LM_CAP] = {0};
    char err[ERR_CAP] = {0};
    PROF_BEGIN("img_net_get");
    b32 net_ok = os_http_get_sync(url, 0, max_sz, &body, &len, &status, lm, err);
    PROF_END();
    if (!net_ok || status != HTTP_OK || !body || len <= 0) {
        os_mem_free(body);
        return 0;
    }

    PROF_BEGIN("img_disk_write");
    os_fs_write_file_atomic(out_path, body, len);
    PROF_END();

    if (out_bytes) {
        *out_bytes = body;
        if (out_len) *out_len = len;
    } else {
        os_mem_free(body);
    }
    return 1;
}

static void chan_sanitize_filename(const char *in, char *out, isize cap) {
    if (!out || cap <= 0) return;
    const char *base = in ? in : "";
    for (const char *p = base; *p; ++p) {
        if (*p == '/' || *p == '\\') base = p + 1;
    }
    while (*base == '.' || *base == ' ') base++;

    isize w = 0;
    for (const char *p = base; *p && w + 1 < cap; ++p) {
        u8 c = (u8)*p;
        if (c < ASCII_SPACE || c == '<' || c == '>' || c == ':' || c == '"' ||
            c == '/' || c == '\\' || c == '|' || c == '?' || c == '*') {
            out[w++] = '_';
        } else {
            out[w++] = (char)c;
        }
    }
    while (w > 0 && (out[w - 1] == ' ' || out[w - 1] == '.')) w--;
    out[w] = 0;
    if (w == 0) {
        cstr_copy_cstr(out, cap, "chandesk_media.bin");
        return;
    }
    isize stem_len = 0;
    while (stem_len < w && out[stem_len] != '.') stem_len++;
    Str stem = str_make((const u8 *)out, stem_len);
    b32 is_reserved = str_eq_nocase(stem, STR("CON")) || str_eq_nocase(stem, STR("PRN")) ||
                      str_eq_nocase(stem, STR("AUX")) || str_eq_nocase(stem, STR("NUL"));
    if (!is_reserved && stem_len == CHAN_RESV_WIN_LEN && stem.data[CHAN_RESV_PFX_LEN] >= '1' && stem.data[CHAN_RESV_PFX_LEN] <= '9') {
        Str pfx = str_slice(stem, 0, CHAN_RESV_PFX_LEN);
        is_reserved = str_eq_nocase(pfx, STR("COM")) || str_eq_nocase(pfx, STR("LPT"));
    }
    if (is_reserved && w + 2 <= cap) {
        mem_move(out + 1, out, (usize)(w + 1));
        out[0] = '_';
    }
}

static char g_last_save_dir[CHAN_DOWNLOAD_PATH_CAP];

static void chan_remember_save_dir(const char *path) {
    if (!path || !path[0]) return;
    const char *s1 = cstr_find_last_char(path, '/');
    const char *s2 = cstr_find_last_char(path, '\\');
    const char *sep = (s1 && (!s2 || s1 > s2)) ? s1 : s2;
    if (!sep) return;
    isize dlen = (isize)(sep - path);
    if (dlen == 0) dlen = 1;
    else if (dlen == 2 && path[1] == ':') dlen = CHAN_RESV_WIN_LEN - 1;
    if (dlen > 0 && dlen < (isize)sizeof(g_last_save_dir)) {
        mem_copy(g_last_save_dir, path, (usize)dlen);
        g_last_save_dir[dlen] = 0;
    }
}

static const char *chan_path_basename(const char *path) {
    if (!path || !path[0]) return "file";
    const char *s1 = cstr_find_last_char(path, '/');
    const char *s2 = cstr_find_last_char(path, '\\');
    const char *sep = (s1 && (!s2 || s1 > s2)) ? s1 : s2;
    return (sep && sep[1]) ? (sep + 1) : path;
}

static void chan_save_media_with_dialog(const char *url, const char *save_name, OS_Mutex dir_mu,
                                        char *out_status, isize status_cap) {
    char safe_name[CHAN_SAVE_NAME_CAP];
    chan_sanitize_filename(save_name, safe_name, (isize)sizeof(safe_name));

    char init_dir[CHAN_DOWNLOAD_PATH_CAP];
    os_mutex_lock(dir_mu);
    cstr_copy_cstr(init_dir, (isize)sizeof(init_dir), g_last_save_dir[0] ? g_last_save_dir : g_downloads_dir);
    os_mutex_unlock(dir_mu);
    if (!init_dir[0]) cstr_copy_cstr(init_dir, (isize)sizeof(init_dir), g_downloads_dir);
    if (init_dir[0]) os_fs_mkdir_p(init_dir);

    char dst[CHAN_DOWNLOAD_PATH_CAP];
    if (!os_dialog_save_file("Save Media", init_dir, safe_name, dst, (isize)sizeof(dst))) {
        if (out_status && status_cap > 0) cstr_copy_cstr(out_status, status_cap, "Save cancelled");
        return;
    }

    os_mutex_lock(dir_mu);
    chan_remember_save_dir(dst);
    os_mutex_unlock(dir_mu);

    char cpath[CHAN_CACHE_PATH_CAP];
    u8 *bytes = 0;
    isize blen = 0;
    b32 ok = 0;
    if (chan_media_download_to_cache(url, 0, cpath, (isize)sizeof(cpath), &bytes, &blen) &&
        bytes && blen > 0) {
        ok = os_fs_write_file_atomic(dst, bytes, blen);
    }
    os_mem_free(bytes);

    if (out_status && status_cap > 0) {
        const char *bn = chan_path_basename(dst);
        cstr_fmt(out_status, status_cap, ok ? "Saved %s" : "Failed to save %s", bn);
    }
}

static const char *chan_copy_media_to_clipboard(const char *url) {
    static const u8 kPngMagic0 = 0x89u;
    static const u8 kJpegMagic0 = 0xFFu;
    static const u8 kJpegMagic1 = 0xD8u;
    char cpath[CHAN_CACHE_PATH_CAP];
    u8 *raw = 0;
    isize rlen = 0;
    if (!chan_media_download_to_cache(url, 0, cpath, (isize)sizeof(cpath), &raw, &rlen) ||
        !raw || rlen < CHAN_CLIP_MIN_BYTES) {
        os_mem_free(raw);
        return "Failed to download image for clipboard";
    }
    u8 *png_b = 0;
    isize png_l = 0;
    u8 *bmp_b = 0;
    isize bmp_l = 0;
    u8 *orig_b = 0;
    isize orig_l = 0;
    OS_MediaMime orig_mime = OS_MIME_NONE;
    const char *msg = "Copied image to clipboard";

    OS_DecodedImage dec = {0};
    b32 decoded = os_decode_image(raw, rlen, 0, 0, &dec) && dec.pixels && dec.w > 0 && dec.h > 0;
    if (decoded) base_encode_bmp_bgra(dec.pixels, dec.w, dec.h, &bmp_b, &bmp_l);

    if (raw[0] == kPngMagic0 && raw[1] == 'P' && raw[2] == 'N' && raw[CHAN_PNG_SIG_LEN - 1] == 'G') {
        png_b = raw;
        png_l = rlen;
        raw = 0;
    } else {
        if (decoded) os_encode_png(dec.pixels, dec.w, dec.h, &png_b, &png_l);
        if (mem_eq(raw, "GIF8", CHAN_GIF_SIG_LEN)) {
            orig_b = raw;
            orig_l = rlen;
            orig_mime = OS_MIME_GIF;
            raw = 0;
            msg = "Copied GIF to clipboard";
        } else if (raw[0] == kJpegMagic0 && raw[1] == kJpegMagic1) {
            orig_b = raw;
            orig_l = rlen;
            orig_mime = OS_MIME_JPEG;
            raw = 0;
        }
    }
    os_decoded_image_free(&dec);
    os_mem_free(raw);

    if ((png_b && png_l > 0) || (bmp_b && bmp_l > 0) || (orig_b && orig_l > 0)) {
        os_clipboard_set_media(png_b, png_l, bmp_b, bmp_l, orig_b, orig_l, orig_mime);
        return msg;
    }
    os_mem_free(png_b);
    os_mem_free(bmp_b);
    os_mem_free(orig_b);
    return "Failed to copy image to clipboard";
}

static void chan_parse_http_body(ChanHttpKind kind, const char *board, i64 thread_no,
                                 const u8 *body, isize len, ChanHttpResult *res) {
    enum { kSmallArenaKb = 32, kMainArenaKb = 256 };
    Str payload = str_make(body, len);
    switch (kind) {
        case CHAN_HTTP_BOARDS: {
            PROF_BEGIN("json_parse_boards");
            res->boards_arena = arena_create(KB(kSmallArenaKb));
            res->board_count = boundary_parse_boards_json(&res->boards_arena, payload, &res->boards);
            PROF_END();
            res->parsed_ok = (res->board_count > 0);
            if (res->parsed_ok) {
                chan_api_cache_save_boards(body, len);
            } else {
                arena_destroy(&res->boards_arena);
                res->boards = 0;
                res->board_count = 0;
            }
        } break;
        case CHAN_HTTP_CATALOG:
        case CHAN_HTTP_PREFETCH_CATALOG: {
            PROF_BEGIN("json_parse_catalog");
            res->catalog.arena = arena_create(KB(kMainArenaKb));
            res->parsed_ok = boundary_parse_catalog_json(&res->catalog, str_from_cstr(board), payload);
            PROF_END();
            if (res->parsed_ok) {
                res->catalog.fetched_at = os_now_sec();
                cstr_copy_cstr(res->catalog.last_modified, (isize)sizeof(res->catalog.last_modified),
                               res->last_modified);
                chan_api_cache_save_catalog(board, body, len, res->last_modified);
            } else {
                arena_destroy(&res->catalog.arena);
                CatalogData zcat = {0};
                res->catalog = zcat;
            }
        } break;
        case CHAN_HTTP_THREAD:
        case CHAN_HTTP_PREFETCH_THREAD: {
            PROF_BEGIN("json_parse_thread");
            res->thread.arena = arena_create(KB(kMainArenaKb));
            res->parsed_ok = boundary_parse_thread_json(&res->thread, str_from_cstr(board),
                                                        thread_no, payload);
            PROF_END();
            if (!res->parsed_ok) {
                arena_destroy(&res->thread.arena);
                ThreadData ztd = {0};
                res->thread = ztd;
            }
        } break;
        case CHAN_HTTP_EMBED_YOUTUBE: {
            Arena tmp = arena_create(KB(kSmallArenaKb));
            res->parsed_ok = boundary_parse_youtube_oembed_json(&tmp, payload, &res->embed_meta);
            arena_destroy(&tmp);
        } break;
        case CHAN_HTTP_EMBED_X: {
            Arena tmp = arena_create(KB(kSmallArenaKb));
            res->parsed_ok = boundary_parse_fxtwitter_json(&tmp, payload, &res->embed_meta);
            arena_destroy(&tmp);
        } break;
        default: break;
    }
}
