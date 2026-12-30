#pragma once
#include "app/chan_share.h"

static void test_share_parse(ChanHttpKind kind, const char *board, i64 thread_no,
                             const u8 *body, isize len, ChanHttpResult *res) {
    CHECK(kind == res->kind && chan_read_kind(kind) == CHAN_HTTP_THREAD);
    res->thread.arena = arena_create(KB(256));
    res->parsed_ok = boundary_parse_thread_json(&res->thread, str_from_cstr(board), thread_no, str_make(body, len));
}

static void test_share(void) {
    static ChanReads reads;
    static ChanHttpResult wire, results[3];
    mem_zero(&reads, sizeof(reads));
    mem_zero(&wire, sizeof(wire));
    const char *url = "https://a.4cdn.org/g/thread/1.json";
    ChanSubscriber hover = {1, CHAN_HTTP_PREFETCH_THREAD, IDX_NONE};
    ChanSubscriber tab = {2, CHAN_HTTP_THREAD, 0};
    ChanSubscriber other = {3, CHAN_HTTP_THREAD, 1};
    CHECK(!chan_read_join(&reads, 0, 0, hover, url, 0, "g", 1));
    CHECK(reads.reserved == 0);
    CHECK(chan_read_join(&reads, 0, 1, hover, url, 0, "g", 1) == 1);
    CHECK(chan_read_join(&reads, 0, 1, tab, url, "", "g", 1) == 1);
    /* A popped or deferred leader remains joinable even with no queue space. */
    CHECK(!chan_read_join(&reads, 0, 0, other, url, "date", "g", 1));
    CHECK(!chan_read_join(&reads, 0, 0, other, url, 0, "v", 1));
    CHECK(!chan_read_join(&reads, 0, 0, other, url, 0, "g", 2));
    CHECK(!chan_read_join(&reads, 0, 0, other, "different", 0, "g", 1));
    CHECK(chan_read_join(&reads, 0, 0, other, url, 0, "g", 1) == 1);
    ChanDelivery batch;
    chan_read_detach(&reads, 1, &batch);
    CHECK(batch.count == 3 && batch.foreground_thread && reads.reserved == 3);
    if (batch.count != 3) return;
    CHECK(!chan_read_join(&reads, 0, 0, hover, url, 0, "g", 1));
    wire.status_code = HTTP_OK;
    wire.thread_no = 1;
    cstr_copy_cstr(wire.board, CHAN_BOARD_CAP, "g");
    const char *json = "{\"posts\":[{\"no\":1,\"resto\":0,\"com\":\"hello\"}]}";
    i32 before = g_mock_prefetch_thread_thumbs_calls;
    for (i32 i = 0; i < batch.count; i++) {
        ChanHttpResult *res = &results[i];
        chan_read_result(res, &wire, &batch, i, (const u8 *)json, cstr_len(json), test_share_parse);
        CHECK(res->parsed_ok && res->req_id == (u64)i + 1 && res->tab_index == i - 1);
        CHECK(res->kind == (i ? CHAN_HTTP_THREAD : CHAN_HTTP_PREFETCH_THREAD));
    }
    CHECK(g_mock_prefetch_thread_thumbs_calls == before + 1);
    g_mock_prefetch_thread_thumbs_calls = before;
    CHECK(results[0].thread.posts != results[1].thread.posts);
    CHECK(results[1].thread.posts != results[2].thread.posts);
    for (i32 i = 0; i < batch.count; i++) {
        CHECK(results[i].thread.posts && results[i].thread.posts[0].no == 1);
        arena_destroy(&results[i].thread.arena);
    }

    ChanSubscriber cat = {4, CHAN_HTTP_CATALOG, 0};
    ChanSubscriber pref = {5, CHAN_HTTP_PREFETCH_CATALOG, IDX_NONE};
    i32 ready = CHAN_HTTP_RES_CAP - reads.reserved - 2;
    CHECK(chan_read_join(&reads, ready, 1, cat, url, "date", "g", 0) == 4);
    CHECK(!chan_read_join(&reads, ready, 0, tab, url, "date", "g", 0));
    CHECK(chan_read_join(&reads, ready, 0, pref, url, "date", "g", 0) == 4);
    CHECK(!chan_read_join(&reads, ready, 1, cat, url, "date", "g", 0));
    CHECK(!chan_read_join(&reads, ready, 1, tab, url, 0, "g", 1));
    chan_read_detach(&reads, 4, &batch);
    CHECK(batch.count == 2 && ready + reads.reserved == CHAN_HTTP_RES_CAP);
    wire.status_code = HTTP_NOT_MODIFIED;
    wire.not_modified = 1;
    for (i32 i = 0; i < batch.count; i++) {
        chan_read_result(&results[0], &wire, &batch, i, (const u8 *)json, cstr_len(json), test_share_parse);
        CHECK(results[0].not_modified && !results[0].parsed_ok && results[0].req_id == (u64)i + 4);
    }
}
