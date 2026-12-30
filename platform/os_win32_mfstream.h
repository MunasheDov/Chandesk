#pragma once

/*
 * CRT-free COM IMFByteStream wrapper over WinVidStream for progressive MP4
 * playback in Media Foundation without bypassing OS_HttpGate or disk cache.
 * Included directly from platform/os_win32_video.h.
 */

static const GUID kIID_IUnknown_Local = {
    0x00000000, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 }
};
static const GUID kIID_IMFByteStream_Local = {
    0xad4c1b00, 0x4bf7, 0x422f, { 0x91, 0x75, 0x75, 0x66, 0x93, 0xd9, 0x13, 0x0d }
};
static const GUID kIID_IMFAttributes_Local = {
    0x2cd2d921, 0xc447, 0x44a7, { 0xa1, 0x3c, 0x4a, 0xda, 0xbf, 0xc2, 0x47, 0xe3 }
};
static const GUID kMF_BYTESTREAM_ORIGIN_NAME_Local = {
    0xfc358288, 0x3cb6, 0x460c, { 0xa4, 0x24, 0xb6, 0x68, 0x12, 0x60, 0x37, 0x5a }
};
static const GUID kMF_BYTESTREAM_CONTENT_TYPE_Local = {
    0xfc358289, 0x3cb6, 0x460c, { 0xa4, 0x24, 0xb6, 0x68, 0x12, 0x60, 0x37, 0x5a }
};

typedef struct {
    IMFByteStream     iface;
    volatile LONG     ref_count;
    CRITICAL_SECTION  pos_mu;
    WinVidStream     *st;
    IMFAttributes    *attrs;
    i64               pos;
    b32               closed;
} WinMfByteStream;

typedef struct {
    IUnknown         iface;
    volatile LONG    ref_count;
    WinMfByteStream *bs;
    IMFAsyncResult  *res;
    BYTE            *pb;
    ULONG            cb;
    ULONG            bytes_read;
} WinMfReadOp;

static HRESULT STDMETHODCALLTYPE win_mf_op_qi(IUnknown *This, REFIID riid, void **ppv) {
    if (!ppv) return E_POINTER;
    if (mem_eq(riid, &kIID_IUnknown_Local, sizeof(GUID))) {
        *ppv = This;
        IUnknown_AddRef(This);
        return S_OK;
    }
    *ppv = 0;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE win_mf_op_addref(IUnknown *This) {
    WinMfReadOp *op = (WinMfReadOp *)This;
    return (ULONG)InterlockedIncrement(&op->ref_count);
}

static ULONG STDMETHODCALLTYPE win_mf_op_release(IUnknown *This) {
    WinMfReadOp *op = (WinMfReadOp *)This;
    ULONG rem = (ULONG)InterlockedDecrement(&op->ref_count);
    if (rem == 0) os_mem_free(op);
    return rem;
}

static IUnknownVtbl kWinMfReadOpVtbl = {
    win_mf_op_qi,
    win_mf_op_addref,
    win_mf_op_release,
};

static HRESULT STDMETHODCALLTYPE win_mf_bs_qi(IMFByteStream *This, REFIID riid, void **ppv) {
    WinMfByteStream *bs = (WinMfByteStream *)This;
    if (!ppv) return E_POINTER;
    if (mem_eq(riid, &kIID_IUnknown_Local, sizeof(GUID)) ||
        mem_eq(riid, &kIID_IMFByteStream_Local, sizeof(GUID))) {
        *ppv = This;
        IMFByteStream_AddRef(This);
        return S_OK;
    }
    if (bs->attrs && mem_eq(riid, &kIID_IMFAttributes_Local, sizeof(GUID))) {
        IMFAttributes_AddRef(bs->attrs);
        *ppv = bs->attrs;
        return S_OK;
    }
    *ppv = 0;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE win_mf_bs_addref(IMFByteStream *This) {
    WinMfByteStream *bs = (WinMfByteStream *)This;
    return (ULONG)InterlockedIncrement(&bs->ref_count);
}

static ULONG STDMETHODCALLTYPE win_mf_bs_release(IMFByteStream *This) {
    WinMfByteStream *bs = (WinMfByteStream *)This;
    ULONG rem = (ULONG)InterlockedDecrement(&bs->ref_count);
    if (rem == 0) {
        if (bs->attrs) IMFAttributes_Release(bs->attrs);
        win_vstream_unref(bs->st);
        DeleteCriticalSection(&bs->pos_mu);
        os_mem_free(bs);
    }
    return rem;
}

static HRESULT STDMETHODCALLTYPE win_mf_bs_get_caps(IMFByteStream *This, DWORD *pdwCaps) {
    (void)This;
    if (!pdwCaps) return E_POINTER;
    *pdwCaps = MFBYTESTREAM_IS_READABLE | MFBYTESTREAM_IS_SEEKABLE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE win_mf_bs_get_length(IMFByteStream *This, QWORD *pqwLength) {
    WinMfByteStream *bs = (WinMfByteStream *)This;
    if (!pqwLength) return E_POINTER;
    i64 len = 0;
    if (!win_vstream_wait_length(bs->st, &len) || len <= 0) return E_FAIL;
    *pqwLength = (QWORD)len;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE win_mf_bs_set_length(IMFByteStream *This, QWORD qwLength) {
    (void)This;
    (void)qwLength;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE win_mf_bs_get_pos(IMFByteStream *This, QWORD *pqwPos) {
    WinMfByteStream *bs = (WinMfByteStream *)This;
    if (!pqwPos) return E_POINTER;
    EnterCriticalSection(&bs->pos_mu);
    *pqwPos = (QWORD)(bs->pos > 0 ? bs->pos : 0);
    LeaveCriticalSection(&bs->pos_mu);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE win_mf_bs_set_pos(IMFByteStream *This, QWORD qwPos) {
    WinMfByteStream *bs = (WinMfByteStream *)This;
    EnterCriticalSection(&bs->pos_mu);
    i32 rc = win_vstream_seek(bs->st, &bs->pos, (i64)qwPos, 0);
    LeaveCriticalSection(&bs->pos_mu);
    return rc == 0 ? S_OK : E_FAIL;
}

static HRESULT STDMETHODCALLTYPE win_mf_bs_is_eos(IMFByteStream *This, WINBOOL *pfEos) {
    WinMfByteStream *bs = (WinMfByteStream *)This;
    if (!pfEos) return E_POINTER;
    EnterCriticalSection(&bs->pos_mu);
    i64 pos = bs->pos;
    LeaveCriticalSection(&bs->pos_mu);
    EnterCriticalSection(&bs->st->mu);
    i64 end_pos = bs->st->content_len > 0 ? bs->st->content_len : (i64)bs->st->len;
    *pfEos = ((bs->st->eof || bs->st->content_len > 0) && pos >= end_pos) ? TRUE : FALSE;
    LeaveCriticalSection(&bs->st->mu);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE win_mf_bs_read(IMFByteStream *This, BYTE *pb, ULONG cb, ULONG *pcbRead) {
    WinMfByteStream *bs = (WinMfByteStream *)This;
    if (!pcbRead) return E_POINTER;
    *pcbRead = 0;
    if (!pb && cb > 0) return E_POINTER;
    if (cb == 0) return S_OK;
    EnterCriticalSection(&bs->pos_mu);
    if (bs->closed) {
        LeaveCriticalSection(&bs->pos_mu);
        return E_ABORT;
    }
    i64 got = win_vstream_read_at(bs->st, &bs->pos, pb, (usize)cb);
    LeaveCriticalSection(&bs->pos_mu);
    if (got < 0) return E_FAIL;
    *pcbRead = (ULONG)got;
    return S_OK;
}

static DWORD WINAPI win_mf_read_work(LPVOID param) {
    WinMfReadOp *op = (WinMfReadOp *)param;
    ULONG got = 0;
    HRESULT hr = win_mf_bs_read(&op->bs->iface, op->pb, op->cb, &got);
    op->bytes_read = got;
    IMFAsyncResult_SetStatus(op->res, hr);
    g_mf.mf_invoke_callback(op->res);
    IMFAsyncResult_Release(op->res);
    IMFByteStream_Release(&op->bs->iface);
    IUnknown_Release(&op->iface);
    os_scratch_release();
    return 0;
}

static HRESULT STDMETHODCALLTYPE win_mf_bs_begin_read(IMFByteStream *This, BYTE *pb, ULONG cb,
                                                      IMFAsyncCallback *pCallback, IUnknown *punkState) {
    WinMfByteStream *bs = (WinMfByteStream *)This;
    if (!pCallback || (!pb && cb > 0)) return E_POINTER;
    WinMfReadOp *op = (WinMfReadOp *)os_mem_calloc(1, sizeof(WinMfReadOp));
    if (!op) return E_OUTOFMEMORY;
    op->iface.lpVtbl = &kWinMfReadOpVtbl;
    op->ref_count = 1;
    op->bs = bs;
    op->pb = pb;
    op->cb = cb;
    HRESULT hr = g_mf.mf_create_async_result(&op->iface, pCallback, punkState, &op->res);
    if (FAILED(hr) || !op->res) {
        IUnknown_Release(&op->iface);
        return FAILED(hr) ? hr : E_FAIL;
    }
    IMFByteStream_AddRef(This);
    if (!QueueUserWorkItem(win_mf_read_work, op, WT_EXECUTEDEFAULT)) {
        IMFAsyncResult_Release(op->res);
        IMFByteStream_Release(This);
        IUnknown_Release(&op->iface);
        return E_FAIL;
    }
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE win_mf_bs_end_read(IMFByteStream *This, IMFAsyncResult *pResult, ULONG *pcbRead) {
    (void)This;
    if (!pResult || !pcbRead) return E_POINTER;
    *pcbRead = 0;
    IUnknown *unk = 0;
    HRESULT hr = IMFAsyncResult_GetStatus(pResult);
    if (SUCCEEDED(IMFAsyncResult_GetObject(pResult, &unk)) && unk) {
        WinMfReadOp *op = (WinMfReadOp *)unk;
        *pcbRead = op->bytes_read;
        IUnknown_Release(unk);
    }
    return hr;
}

static HRESULT STDMETHODCALLTYPE win_mf_bs_write(IMFByteStream *This, const BYTE *pb, ULONG cb, ULONG *pcbWritten) {
    (void)This;
    (void)pb;
    (void)cb;
    (void)pcbWritten;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE win_mf_bs_begin_write(IMFByteStream *This, const BYTE *pb, ULONG cb,
                                                       IMFAsyncCallback *pCallback, IUnknown *punkState) {
    (void)This;
    (void)pb;
    (void)cb;
    (void)pCallback;
    (void)punkState;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE win_mf_bs_end_write(IMFByteStream *This, IMFAsyncResult *pResult, ULONG *pcbWritten) {
    (void)This;
    (void)pResult;
    (void)pcbWritten;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE win_mf_bs_seek(IMFByteStream *This, MFBYTESTREAM_SEEK_ORIGIN origin,
                                                LONGLONG offset, DWORD flags, QWORD *pqwPos) {
    (void)flags;
    WinMfByteStream *bs = (WinMfByteStream *)This;
    i32 whence = (origin == msoCurrent) ? 1 : 0;
    EnterCriticalSection(&bs->pos_mu);
    i32 rc = win_vstream_seek(bs->st, &bs->pos, (i64)offset, whence);
    i64 cur = bs->pos;
    LeaveCriticalSection(&bs->pos_mu);
    if (rc != 0) return E_FAIL;
    if (pqwPos) *pqwPos = (QWORD)(cur > 0 ? cur : 0);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE win_mf_bs_flush(IMFByteStream *This) {
    (void)This;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE win_mf_bs_close(IMFByteStream *This) {
    WinMfByteStream *bs = (WinMfByteStream *)This;
    EnterCriticalSection(&bs->pos_mu);
    bs->closed = 1;
    LeaveCriticalSection(&bs->pos_mu);
    return S_OK;
}

static IMFByteStreamVtbl kWinMfByteStreamVtbl = {
    win_mf_bs_qi,
    win_mf_bs_addref,
    win_mf_bs_release,
    win_mf_bs_get_caps,
    win_mf_bs_get_length,
    win_mf_bs_set_length,
    win_mf_bs_get_pos,
    win_mf_bs_set_pos,
    win_mf_bs_is_eos,
    win_mf_bs_read,
    win_mf_bs_begin_read,
    win_mf_bs_end_read,
    win_mf_bs_write,
    win_mf_bs_begin_write,
    win_mf_bs_end_write,
    win_mf_bs_seek,
    win_mf_bs_flush,
    win_mf_bs_close,
};

static IMFByteStream *win_mf_byte_stream_create(WinVidStream *st) {
    if (!st) return 0;
    WinMfByteStream *bs = (WinMfByteStream *)os_mem_calloc(1, sizeof(WinMfByteStream));
    if (!bs) return 0;
    bs->iface.lpVtbl = &kWinMfByteStreamVtbl;
    bs->ref_count = 1;
    InitializeCriticalSection(&bs->pos_mu);
    win_vstream_ref(st);
    bs->st = st;
    if (g_mf.mf_create_attributes && SUCCEEDED(g_mf.mf_create_attributes(&bs->attrs, 2)) && bs->attrs) {
        IMFAttributes_SetString(bs->attrs, &kMF_BYTESTREAM_CONTENT_TYPE_Local, L"video/mp4");
        IMFAttributes_SetString(bs->attrs, &kMF_BYTESTREAM_ORIGIN_NAME_Local, L"video.mp4");
    }
    return &bs->iface;
}
