#pragma once

/*
 * Quick Reply, NoteDesk TextArea, Base64/Multipart Codec & 4chan Posting API Tests.
 * Included by app/test_core.c. Win64 -Wstack-usage=4096 safe (heap/arena allocations only).
 */

#include "app/chan_qr.h"

static void test_qr_codecs_and_post_api(void) {
    /* 1. Base64 decode */
    u8 *dec = 0;
    isize dec_len = 0;
    CHECK(base64_decode_alloc(STR("SGVsbG8gV29ybGQh"), &dec, &dec_len));
    CHECK(dec != 0 && dec_len == 12 && str_eq(str_make(dec, dec_len), STR("Hello World!")));
    os_mem_free(dec);
    dec = 0;

    CHECK(base64_decode_alloc(STR("  YWJj\r\nZA==  "), &dec, &dec_len));
    CHECK(dec != 0 && dec_len == 4 && str_eq(str_make(dec, dec_len), STR("abcd")));
    os_mem_free(dec);
    dec = 0;

    /* 2. CAPTCHA JSON parsing (normal + base64 PNG layers + noop + cooldown) */
    ChanCaptchaData *cd = (ChanCaptchaData *)os_mem_calloc(1, sizeof(ChanCaptchaData));
    CHECK(cd != 0);
    Str cap_json = STR(
        "{\"challenge\":\"ch_12345\",\"ttl\":120,\"cd\":15,"
        "\"img\":\"SGVsbG8=\",\"img_width\":240,\"img_height\":80,"
        "\"bg\":\"V29ybGQ=\",\"bg_width\":300}");
    CHECK(chan_parse_captcha_json(cap_json, cd));
    CHECK(str_eq(str_from_cstr(cd->challenge), STR("ch_12345")));
    CHECK(cd->ttl_sec == 120 && cd->cd_sec == 15);
    CHECK(cd->img_w == 240 && cd->img_h == 80 && cd->bg_w == 300);
    CHECK(!cd->noop);
    CHECK(cd->img_png != 0 && cd->img_png_len == 5 && str_eq(str_make(cd->img_png, cd->img_png_len), STR("Hello")));
    CHECK(cd->bg_png != 0 && cd->bg_png_len == 5 && str_eq(str_make(cd->bg_png, cd->bg_png_len), STR("World")));
    chan_captcha_data_free(cd);

    CHECK(chan_parse_captcha_json(STR("{\"challenge\":\"noop\",\"ttl\":300}"), cd));
    CHECK(cd->noop && cd->ttl_sec == 300);
    chan_captcha_data_free(cd);

    CHECK(chan_parse_captcha_json(STR("{\"error\":\"You have to wait a while before doing this again\",\"cd\":45}"), cd));
    CHECK(cd->cd_sec == 45 && str_contains_nocase(str_from_cstr(cd->error), STR("wait")));
    chan_captcha_data_free(cd);
    os_mem_free(cd);

    /* 3. Media MIME & video detection */
    CHECK(cstr_eq(chan_infer_media_mime(STR("pic.PNG")), "image/png"));
    CHECK(cstr_eq(chan_infer_media_mime(STR("photo.jpeg")), "image/jpeg"));
    CHECK(cstr_eq(chan_infer_media_mime(STR("anim.gif")), "image/gif"));
    CHECK(cstr_eq(chan_infer_media_mime(STR("img.webp")), "image/webp"));
    CHECK(cstr_eq(chan_infer_media_mime(STR("clip.webm")), "video/webm"));
    CHECK(cstr_eq(chan_infer_media_mime(STR("vid.MP4")), "video/mp4"));
    CHECK(chan_infer_media_mime(STR("notes.txt")) == 0);
    CHECK(chan_filename_is_video(STR("clip.webm")) && chan_filename_is_video(STR("vid.MP4")));
    CHECK(!chan_filename_is_video(STR("pic.png")));

    /* 4. Multipart form builder (reply + file + spoiler + captcha) */
    ChanPostForm *form = (ChanPostForm *)os_mem_calloc(1, sizeof(ChanPostForm));
    CHECK(form != 0);
    cstr_copy_cstr(form->board, (isize)sizeof(form->board), "g");
    form->resto = 987654;
    cstr_copy_cstr(form->name, (isize)sizeof(form->name), "Anon");
    cstr_copy_cstr(form->options, (isize)sizeof(form->options), "sage");
    cstr_copy_cstr(form->comment, (isize)sizeof(form->comment), ">>987654\n>hello");
    cstr_copy_cstr(form->file_name, (isize)sizeof(form->file_name), "test.webm");
    form->spoiler = 1;
    cstr_copy_cstr(form->captcha_challenge, (isize)sizeof(form->captcha_challenge), "chal_abc");
    cstr_copy_cstr(form->captcha_response, (isize)sizeof(form->captcha_response), "XYZZY");
    cstr_copy_cstr(form->pwd, (isize)sizeof(form->pwd), "1234abcd");

    HttpMultipart mp = {0};
    char ct[128] = {0};
    static const u8 kFakeWebm[] = { 0x1A, 0x45, 0xDF, 0xA3, 0x42, 0x86 };
    CHECK(chan_build_post_multipart(&mp, form, kFakeWebm, (isize)sizeof(kFakeWebm), 42u, ct, (isize)sizeof(ct)));
    Str ct_s = str_from_cstr(ct);
    Str body_s = str_make(mp.data, mp.len);
    CHECK(str_starts_with(ct_s, STR("multipart/form-data; boundary=")));
    CHECK(str_find(body_s, STR("name=\"mode\"\r\n\r\nregist")) >= 0);
    CHECK(str_find(body_s, STR("name=\"resto\"\r\n\r\n987654")) >= 0);
    CHECK(str_find(body_s, STR("name=\"email\"\r\n\r\nsage")) >= 0);
    CHECK(str_find(body_s, STR("name=\"spoiler\"\r\n\r\non")) >= 0);
    CHECK(str_find(body_s, STR("name=\"t-challenge\"\r\n\r\nchal_abc")) >= 0);
    CHECK(str_find(body_s, STR("name=\"t-response\"\r\n\r\nXYZZY")) >= 0);
    CHECK(str_find(body_s, STR("name=\"upfile\"; filename=\"test.webm\"\r\nContent-Type: video/webm")) >= 0);
    http_mp_free(&mp);

    /* New thread form includes sub and omits resto; noop omits t-challenge */
    form->resto = 0;
    cstr_copy_cstr(form->subject, (isize)sizeof(form->subject), "/c11/ Thread");
    cstr_copy_cstr(form->captcha_challenge, (isize)sizeof(form->captcha_challenge), "noop");
    CHECK(chan_build_post_multipart(&mp, form, 0, 0, 99u, ct, (isize)sizeof(ct)));
    body_s = str_make(mp.data, mp.len);
    CHECK(str_find(body_s, STR("name=\"sub\"\r\n\r\n/c11/ Thread")) >= 0);
    CHECK(str_find(body_s, STR("name=\"resto\"")) < 0);
    CHECK(str_find(body_s, STR("name=\"t-challenge\"")) < 0);
    http_mp_free(&mp);
    os_mem_free(form);

    /* 5. HTML post response parser */
    ChanPostReplyInfo rep = {0};
    CHECK(chan_parse_post_response(STR("<html><!-- thread:12345,no:67890 --><h1>Post successful!</h1></html>"), HTTP_OK, &rep));
    CHECK(rep.ok && rep.thread_no == 12345 && rep.post_no == 67890);

    CHECK(chan_parse_post_response(STR("<html><!-- thread:0,no:77777 --></html>"), HTTP_OK, &rep));
    CHECK(rep.ok && rep.thread_no == 77777 && rep.post_no == 77777);

    CHECK(!chan_parse_post_response(STR("<span id=\"errmsg\" style=\"color:red\">Error: &quot;Verification&quot; required.</span>"), HTTP_OK, &rep));
    CHECK(!rep.ok && str_contains_nocase(str_from_cstr(rep.error), STR("\"Verification\" required")));

    CHECK(!chan_parse_post_response(STR("Too Many Requests"), HTTP_TOO_MANY_REQUESTS, &rep));
    CHECK(!rep.ok && str_contains_nocase(str_from_cstr(rep.error), STR("429")));
}

static void test_notedesk_textarea(void) {
    Arena scratch = arena_create(KB(64));
    TextArea *ta = (TextArea *)os_mem_calloc(1, sizeof(TextArea));
    CHECK(ta != 0);
    ta->preferred_x = IDX_NONE;

    /* Quote insertion + newline normalization */
    CHECK(textarea_insert_quote(ta, 100, 1.0));
    CHECK(str_eq(textarea_str(ta), STR(">>100\n")));
    CHECK(textarea_insert_quote(ta, 101, 2.0));
    CHECK(str_eq(textarea_str(ta), STR(">>100\n>>101\n")));

    CHECK(textarea_insert(ta, (const u8 *)"hello\r\nworld foo bar", 20, 3.0, 0));
    CHECK(str_eq(textarea_str(ta), STR(">>100\n>>101\nhello\nworld foo bar")));

    /* Word wrap layout into multiple visual rows */
    TaVisRow *rows = arena_push_raw(&scratch, TaVisRow, 32);
    i32 nr = ta_layout_rows(textarea_str(ta), OS_FONT_REGULAR, 13, 60, rows, 32);
    CHECK(nr >= 4);

    /* Visual Up / Down movement preserves preferred_x across wrapped lines */
    OS_Input inp = {0};
    b32 submit = 0;
    inp.keys[0].key = OS_KEY_UP;
    inp.key_count = 1;
    (void)textarea_handle_input(ta, &inp, &scratch, 13, 200, 4.0, &submit);
    CHECK(!submit && ta->cursor < ta->len);

    /* Undo / Redo (Ctrl+Z / Ctrl+Y) */
    inp.keys[0].key = OS_KEY_Z;
    inp.keys[0].mods = OS_MOD_CTRL;
    inp.key_count = 1;
    CHECK(textarea_handle_input(ta, &inp, &scratch, 13, 200, 5.0, &submit));
    CHECK(str_eq(textarea_str(ta), STR(">>100\n>>101\n")));

    inp.keys[0].key = OS_KEY_Y;
    inp.keys[0].mods = OS_MOD_CTRL;
    inp.key_count = 1;
    CHECK(textarea_handle_input(ta, &inp, &scratch, 13, 200, 5.1, &submit));
    CHECK(str_eq(textarea_str(ta), STR(">>100\n>>101\nhello\nworld foo bar")));

    /* Ctrl+Enter triggers submit without inserting newline */
    isize len_before = ta->len;
    inp.keys[0].key = OS_KEY_RETURN;
    inp.keys[0].mods = OS_MOD_CTRL;
    inp.key_count = 1;
    (void)textarea_handle_input(ta, &inp, &scratch, 13, 200, 6.0, &submit);
    CHECK(submit && ta->len == len_before);

    /* Ctrl+A selects all */
    inp.keys[0].key = OS_KEY_A;
    inp.keys[0].mods = OS_MOD_CTRL;
    inp.key_count = 1;
    submit = 0;
    (void)textarea_handle_input(ta, &inp, &scratch, 13, 200, 6.5, &submit);
    isize lo = 0;
    isize hi = 0;
    CHECK(textarea_sel_range(ta, &lo, &hi) && lo == 0 && hi == ta->len);

    textarea_free(ta);
    os_mem_free(ta);
    arena_destroy(&scratch);
}

static void test_quick_reply_ui_flow(void) {
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    CHECK(app != 0);
    app_init(app);
    g_mock_qr_pick_calls = 0;
    g_mock_qr_load_calls = 0;
    g_mock_qr_captcha_calls = 0;
    g_mock_qr_post_calls = 0;
    g_mock_qr_has_ev = 0;
    g_mock_has_drop = 0;

    i32 t_idx = app_create_tab(app, VIEW_THREAD, "g", 100, STR("Test Thread"), 0, 1, 0);
    BrowserTab *tab = &app->tabs[t_idx];
    tab->thread.arena = arena_create(KB(64));
    Str tj = STR("{\"posts\":["
                 "{\"no\":100,\"resto\":0,\"time\":1000,\"now\":\"01/01\",\"sub\":\"Test\",\"com\":\"OP\"},"
                 "{\"no\":101,\"resto\":100,\"time\":1010,\"now\":\"01/01\",\"com\":\"Reply 1\"}"
                 "]}");
    CHECK(boundary_parse_thread_json(&tab->thread, STR("g"), 100, tj));
    tab->has_thread = 1;

    const i32 W = 1280;
    const i32 H = 720;
    u32 *fb = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    CHECK(fb != 0);
    SwCanvas cv = {0};
    OS_Input inp = {0};
    inp.win_w = W;
    inp.win_h = H;
    inp.focused = 1;
    inp.visible = 1;
    inp.mouse_in_window = 1;

    /* 1. Press Q to open Quick Reply (shows warning overlay by default) */
    inp.keys[0].key = OS_KEY_Q;
    inp.key_count = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.0);
    CHECK(app->qr_open == 1 && app->focus == FOCUS_NONE);

    /* 2. Press Esc to close Quick Reply, then qr_quote_post opens it & appends quotes */
    inp.keys[0].key = OS_KEY_ESCAPE;
    inp.key_count = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.1);
    CHECK(app->qr_open == 0 && app->focus == FOCUS_NONE);

    qr_quote_post(app, tab, 100, 1.2);
    qr_dismiss_warning(app);
    qr_quote_post(app, tab, 101, 1.3);
    CHECK(app->qr_open == 1 && app->focus == FOCUS_QR_COMMENT);
    inp.key_count = 0;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.4);
    CHECK(app->qr_open == 1 && app->focus == FOCUS_QR_COMMENT);

    /* 3. OS drag-and-drop triggers async file load */
    cstr_copy_cstr(g_mock_drop_path, (isize)sizeof(g_mock_drop_path), "/tmp/demo.webm");
    g_mock_has_drop = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.5);
    CHECK(g_mock_qr_load_calls == 1 && str_eq(str_from_cstr(g_mock_qr_last_file), STR("/tmp/demo.webm")));

    /* 4. Simulated FILE event attaches preview + filename */
    mem_zero(&g_mock_qr_ev, sizeof(g_mock_qr_ev));
    g_mock_qr_ev.kind = CHAN_QR_EV_FILE;
    g_mock_qr_ev.ok = 1;
    g_mock_qr_ev.file_size = 204800;
    g_mock_qr_ev.is_video = 1;
    cstr_copy_cstr(g_mock_qr_ev.file_path, (isize)sizeof(g_mock_qr_ev.file_path), "/tmp/demo.webm");
    cstr_copy_cstr(g_mock_qr_ev.file_name, (isize)sizeof(g_mock_qr_ev.file_name), "demo.webm");
    g_mock_qr_has_ev = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.6);

    /* 5. Simulated CAPTCHA event with synthetic FG + BG PNG layers */
    mem_zero(&g_mock_qr_ev, sizeof(g_mock_qr_ev));
    g_mock_qr_ev.kind = CHAN_QR_EV_CAPTCHA;
    g_mock_qr_ev.ok = 1;
    g_mock_qr_ev.ttl_sec = 120;
    cstr_copy_cstr(g_mock_qr_ev.challenge, (isize)sizeof(g_mock_qr_ev.challenge), "chal_test_1");
    g_mock_qr_ev.cap_img.w = 64;
    g_mock_qr_ev.cap_img.h = 32;
    g_mock_qr_ev.cap_img.pixels = (u32 *)os_mem_calloc(64u * 32u, sizeof(u32));
    g_mock_qr_ev.cap_bg.w = 96;
    g_mock_qr_ev.cap_bg.h = 32;
    g_mock_qr_ev.cap_bg.pixels = (u32 *)os_mem_calloc(96u * 32u, sizeof(u32));
    g_mock_qr_has_ev = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.7);
    CHECK(app->focus == FOCUS_QR_CAPTCHA);
    CHECK(app_qr_next_timer_sec(app) > 1.7);

    /* 6. Type CAPTCHA answer and press Enter to submit post */
    inp.text_utf8[0] = 'A';
    inp.text_utf8[1] = 'B';
    inp.text_utf8[2] = 'C';
    inp.text_utf8[3] = 'D';
    inp.text_len = 4;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.8);
    inp.text_len = 0;
    inp.keys[0].key = OS_KEY_RETURN;
    inp.key_count = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 1.9);
    CHECK(g_mock_qr_post_calls == 1);
    CHECK(g_mock_qr_last_form.resto == 100);
    CHECK(str_eq(str_from_cstr(g_mock_qr_last_form.board), STR("g")));
    CHECK(str_eq(str_from_cstr(g_mock_qr_last_form.captcha_challenge), STR("chal_test_1")));
    CHECK(str_eq(str_from_cstr(g_mock_qr_last_form.captcha_response), STR("ABCD")));
    CHECK(str_eq(str_from_cstr(g_mock_qr_last_form.comment), STR(">>100\n>>101\n")));
    CHECK(str_eq(str_from_cstr(g_mock_qr_last_form.file_name), STR("demo.webm")));

    /* 7. Simulated POST_DONE clears comment/file/captcha */
    inp.key_count = 0;
    mem_zero(&g_mock_qr_ev, sizeof(g_mock_qr_ev));
    g_mock_qr_ev.kind = CHAN_QR_EV_POST_DONE;
    g_mock_qr_ev.ok = 1;
    g_mock_qr_ev.req_id = 1;
    cstr_copy_cstr(g_mock_qr_ev.board, (isize)sizeof(g_mock_qr_ev.board), "g");
    g_mock_qr_ev.thread_no = 100;
    g_mock_qr_ev.post_no = 102;
    g_mock_qr_has_ev = 1;
    canvas_init(&cv, fb, W, H);
    app_update_and_render(app, &inp, &cv, 2.0);
    CHECK(str_contains_nocase(str_from_cstr(app->status_msg), STR(">>102")));

    os_mem_free(fb);
    app_shutdown(app);
    os_mem_free(app);
}

static void test_quick_reply(void) {
    test_qr_codecs_and_post_api();
    test_notedesk_textarea();
    test_quick_reply_ui_flow();
}
