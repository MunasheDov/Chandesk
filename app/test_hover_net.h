#pragma once

/* Mock-only hover dwell, metadata sharing, queue rejection and revalidation. */
static void test_hover_net(void) {
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    g_mock_config_len = 0;
    app_init(app);
    BrowserTab *tab = &app->tabs[0];
    Rect vp = rect_make(0, 0, 800, 600);
    u32 *fb = (u32 *)os_mem_calloc((usize)vp.w * (usize)vp.h, sizeof(u32));
    SwCanvas cv = {0};
    canvas_init(&cv, fb, vp.w, vp.h);
    OS_Input inp = {0};
    inp.win_w = vp.w;
    inp.win_h = vp.h;
    app->last_time_sec = 10.0;
    b32 redraw = 0;
    Post img = {0};
    img.has_tim = 1;
    img.tim = 123;
    img.ext = STR(".jpg");
    img.media_url = STR("https://i.4cdn.org/g/123.jpg");
    img.media_hash = hash64_str(img.media_url);
    hover_media_trigger(app, &img, &inp);
    draw_hover_media_overlay(app, &cv, 10.04, &redraw);
    CHECK(redraw && !app->hover_media.failed);
    u32 pixel = 0xff123456;
    g_mock_img_override_non_thumb = 1;
    g_mock_img_override = (ChanImageView){ .ready = 1, .pixels = &pixel, .w = 1, .h = 1 };
    redraw = 0;
    draw_hover_media_overlay(app, &cv, 10.05, &redraw);
    CHECK(!redraw);
    g_mock_img_override_non_thumb = 0;
    g_mock_img_override = (ChanImageView){0};
    hover_media_stop(app);

    i32 before = g_mock_fetch_calls;
    Str yt = STR("https://youtu.be/dQw4w9WgXcQ");
    chan_hover_yt_maybe_set(app, STR("https://youtu.be/abcdefghijk"), &inp, 0);
    draw_hover_yt_overlay(app, &cv, vp, 10.06, &redraw);
    CHECK(redraw && g_mock_fetch_calls == before);
    app->last_time_sec = 10.07;
    chan_hover_yt_maybe_set(app, yt, &inp, 0);
    draw_hover_yt_overlay(app, &cv, vp, 10.12, &redraw);
    CHECK(g_mock_fetch_calls == before);
    draw_hover_yt_overlay(app, &cv, vp, 10.18, &redraw);
    CHECK(g_mock_fetch_calls == before + 1 && g_mock_last_fetch_kind == CHAN_HTTP_EMBED_YOUTUBE);
    tab_toggle_embed(app, tab, 0, 1, 1, yt);
    tab_toggle_embed(app, tab, 0, 1, 2, yt);
    CHECK(g_mock_fetch_calls == before + 1);
    mem_zero(&g_mock_poll_res, sizeof(g_mock_poll_res));
    g_mock_poll_res.kind = CHAN_HTTP_EMBED_YOUTUBE;
    g_mock_poll_res.req_id = app->yt_meta_cache[0].req_id;
    g_mock_poll_res.parsed_ok = 1;
    g_mock_poll_res.status_code = HTTP_OK;
    cstr_copy(g_mock_poll_res.embed_meta.title, CHAN_EMBED_TITLE_CAP, STR("Test title"));
    g_mock_has_poll_res = 1;
    CHECK(app_poll_http(app, 10.2));
    CHECK(app->embeds[0].meta_state == EMBED_META_READY && app->embeds[1].meta_state == EMBED_META_READY);
    tab_toggle_embed(app, tab, 0, 1, 3, yt);
    CHECK(g_mock_fetch_calls == before + 1 && cstr_eq(app->embeds[2].meta.title, "Test title"));

    /* Mock returns ++g_mock_fetch_calls: force zero to simulate a full queue. */
    before = g_mock_fetch_calls;
    g_mock_fetch_calls = -1;
    tab_toggle_embed(app, tab, 0, 1, 4, STR("https://youtu.be/abcdefghijk"));
    CHECK(app->embeds[3].meta_state == EMBED_META_FAILED && !app->embeds[3].meta_req_id);
    g_mock_fetch_calls = -1;
    tab_navigate_catalog(app, 0, "g", 1);
    CHECK(tab->fetch_state == TAB_FETCH_IDLE && !tab->pending_req_id && tab->error_msg[0]);
    g_mock_fetch_calls = before;

    CatalogData *cat = app_alloc_catalog_slot(app, "g");
    cat->thread_count = 1;
    cstr_copy(cat->last_modified, LM_CAP, STR("catalog-date"));
    tab_fetch_current(app, 0, 1);
    CHECK(cstr_eq(g_mock_last_ims, "catalog-date"));
    app->boards_refresh_pending = 0;
    app->last_api_req_t = 0;
    app_note_hover_prefetch(app, "g", 0, 20.0);
    app_tick_background_tasks(app, 30.0);
    CHECK(g_mock_last_fetch_kind == CHAN_HTTP_PREFETCH_CATALOG && cstr_eq(g_mock_last_ims, "catalog-date"));
    mem_zero(&g_mock_poll_res, sizeof(g_mock_poll_res));
    g_mock_poll_res.kind = CHAN_HTTP_PREFETCH_THREAD;
    g_mock_poll_res.thread_no = 123;
    cstr_copy(g_mock_poll_res.board, (isize)sizeof(g_mock_poll_res.board), STR("g"));
    g_mock_poll_res.status_code = HTTP_OK;
    g_mock_poll_res.parsed_ok = 1;
    g_mock_poll_res.thread.post_count = 1;
    cstr_copy(g_mock_poll_res.last_modified, LM_CAP, STR("thread-date"));
    g_mock_has_poll_res = 1;
    CHECK(app_poll_http(app, 35.0));
    app->tw.pref_thread_ttl_sec = 1;
    app_note_hover_prefetch(app, "g", 123, 40.0);
    app_tick_background_tasks(app, 50.0);
    CHECK(g_mock_last_fetch_kind == CHAN_HTTP_PREFETCH_THREAD && cstr_eq(g_mock_last_ims, "thread-date"));
    g_mock_poll_res.status_code = HTTP_NOT_MODIFIED;
    g_mock_poll_res.not_modified = 1;
    g_mock_poll_res.parsed_ok = 0;
    g_mock_poll_res.thread.post_count = 0;
    g_mock_has_poll_res = 1;
    CHECK(app_poll_http(app, 51.0));
    CHECK(app->pref_threads[0].fetched_at == 51.0 && app->pref_threads[0].thread.post_count == 1);

    /* Uncached .4cdn.org video must not open during active CDN 429 cooldown; cached video must open. */
    Post vid = {0};
    vid.no = 456;
    vid.has_tim = 1;
    vid.tim = 456;
    vid.ext = STR(".webm");
    vid.media_url = STR("https://i.4cdn.org/g/456.webm");
    vid.media_hash = hash64_str(vid.media_url);
    app->last_time_sec = 60.0;
    app->cdn_rate_limit_until = 120.0;
    u32 opens_before = g_mock_vid_open_count;
    i32 exp_before = tab->expanded_count;
    g_mock_vid_is_cached = 0;
    tab_expand_instance_media(app, tab, 1, &vid);
    CHECK(g_mock_vid_open_count == opens_before && tab->expanded_count == exp_before);
    g_mock_vid_is_cached = 1;
    tab_expand_instance_media(app, tab, 2, &vid);
    CHECK(g_mock_vid_open_count == opens_before + 1 && tab->expanded_count == exp_before + 1);

    app_shutdown(app);
    os_mem_free(fb);
    os_mem_free(app);
}
