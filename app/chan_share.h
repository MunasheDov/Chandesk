#pragma once

/* One slot per accepted caller. The leader stays registered across queue
 * removal, transport and deferred retries. All transitions hold g_pool_mu. */
enum { CHAN_HTTP_RES_CAP = 64 };

typedef struct {
    u64 id;
    ChanHttpKind kind;
    i32 tab_index;
} ChanSubscriber;

typedef struct {
    ChanSubscriber sub;
    u64 leader;
    i64 thread_no;
    char board[CHAN_BOARD_CAP];
    char url[URL_CAP];
    char ims[LM_CAP];
} ChanRead;

typedef struct {
    ChanRead slots[CHAN_HTTP_RES_CAP];
    i32 reserved; /* Includes detached subscribers until publication. */
} ChanReads;

typedef struct {
    ChanSubscriber subs[CHAN_HTTP_RES_CAP];
    i32 count;
    b32 foreground_thread;
} ChanDelivery;

static ChanHttpKind chan_read_kind(ChanHttpKind kind) {
    if (kind == CHAN_HTTP_PREFETCH_THREAD) return CHAN_HTTP_THREAD;
    if (kind == CHAN_HTTP_PREFETCH_CATALOG) return CHAN_HTTP_CATALOG;
    return kind;
}

/* A full job queue can still admit a follower. Never truncate a key. */
static u64 chan_read_join(ChanReads *reads, i32 ready, b32 can_queue, ChanSubscriber sub,
                          const char *url, const char *ims, const char *board, i64 thread_no) {
    if (ready + reads->reserved >= CHAN_HTTP_RES_CAP || !url || !url[0]) return 0;
    if (!board) board = "";
    if (!ims) ims = "";
    if (cstr_len(url) >= URL_CAP || cstr_len(ims) >= LM_CAP || cstr_len(board) >= CHAN_BOARD_CAP) return 0;

    ChanRead *slot = 0;
    u64 leader = 0;
    for (i32 i = 0; i < CHAN_HTTP_RES_CAP; i++) {
        ChanRead *r = &reads->slots[i];
        if (!r->leader) {
            if (!slot) slot = r;
        } else if (r->leader == r->sub.id && chan_read_kind(r->sub.kind) == chan_read_kind(sub.kind) &&
                   r->thread_no == thread_no && cstr_eq(r->board, board) &&
                   cstr_eq(r->url, url) && cstr_eq(r->ims, ims)) {
            leader = r->leader;
        }
    }
    if (!slot || (!leader && !can_queue)) return 0;
    if (!leader) {
        leader = sub.id;
        slot->thread_no = thread_no;
        cstr_copy_cstr(slot->url, URL_CAP, url);
        cstr_copy_cstr(slot->board, CHAN_BOARD_CAP, board);
        cstr_copy_cstr(slot->ims, LM_CAP, ims);
    }
    slot->sub = sub;
    slot->leader = leader;
    reads->reserved++;
    return leader;
}

static void chan_read_detach(ChanReads *reads, u64 leader, ChanDelivery *delivery) {
    delivery->count = 0;
    delivery->foreground_thread = 0;
    for (i32 i = 0; i < CHAN_HTTP_RES_CAP; i++) {
        ChanRead *r = &reads->slots[i];
        if (r->leader != leader) continue;
        delivery->subs[delivery->count++] = r->sub;
        if (r->sub.kind == CHAN_HTTP_THREAD) delivery->foreground_thread = 1;
        r->leader = 0;
    }
}

typedef void ChanReadParser(ChanHttpKind, const char *, i64, const u8 *, isize, ChanHttpResult *);

static void chan_read_result(ChanHttpResult *out, const ChanHttpResult *wire, const ChanDelivery *delivery,
                             i32 index, const u8 *body, isize len, ChanReadParser *parse) {
    /* The template only contains transport metadata, never a parsed arena. */
    *out = *wire;
    ChanSubscriber sub = delivery->subs[index];
    out->req_id = sub.id;
    out->kind = sub.kind;
    out->tab_index = sub.tab_index;
    if (wire->status_code != HTTP_OK || !body || len <= 0) return;
    parse(sub.kind, wire->board, wire->thread_no, body, len, out);
    if (index || !out->parsed_ok) return;
    ChanHttpKind kind = chan_read_kind(sub.kind);
    if (kind == CHAN_HTTP_CATALOG) {
        chan_prefetch_catalog_thumbs(&out->catalog, CHAN_DEFAULT_THUMB_MAX, CHAN_DEFAULT_PREFETCH_N);
    } else if (kind == CHAN_HTTP_THREAD) {
        i32 n = delivery->foreground_thread ? CHAN_THREAD_THUMB_PREFETCH_N : CHAN_HOVER_THUMB_PREFETCH_N;
        chan_prefetch_thread_thumbs(&out->thread, CHAN_DEFAULT_OP_THUMB_MAX, CHAN_DEFAULT_REPLY_THUMB_MAX, n);
    }
}
