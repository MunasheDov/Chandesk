/*
 * Linux X11 + Double-Buffered MIT-SHM + Xdbe Window, Input & Multi-Format Clipboard (Pure C11).
 */

#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include "platform/os_linux_internal.h"
#include "base/base_prof.h"

#include <errno.h>
#include <fcntl.h>
#include <locale.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <time.h>
#include <unistd.h>

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <X11/extensions/XShm.h>
#include <X11/extensions/Xdbe.h>

#include "platform/os_linux_x11_dl.h"

typedef u32 ClipFmt;
enum {
    CLIP_PNG = 0,
    CLIP_BMP = 1,
    CLIP_GIF = 2,
    CLIP_JPEG = 3,
    CLIP_FMT_COUNT = 4,
};

typedef u8 X11ClipMode;
enum {
    X11_CLIP_NONE  = 0,
    X11_CLIP_TEXT  = 1,
    X11_CLIP_MEDIA = 2,
};

typedef u8 X11IncrState;
enum {
    X11_INCR_IDLE    = 0,
    X11_INCR_SENDING = 1,
};

typedef struct {
    u8   *data;
    isize len;
} ClipBlob;

typedef struct {
    XImage         *ximg;
    XShmSegmentInfo shm_info;
    b32             using_shm;
    b32             in_flight;
    u32            *pixels;
} X11FrameBuf;

static volatile sig_atomic_t g_sig_quit = 0;

static struct {
    Display        *dpy;
    int             screen;
    Window          win;
    GC              gc;
    XIM             xim;
    XIC             xic;
    b32             xim_tried;
    Atom            wm_delete, atom_net_wm_name, atom_net_wm_icon_name, atom_clipboard;
    Atom            atom_utf8, atom_text_plain_utf8, atom_targets, atom_timestamp, atom_incr;
    Atom            atom_image_png, atom_image_bmp, atom_image_xbmp, atom_image_msbmp;
    Atom            atom_image_gif, atom_image_jpeg, atom_image_jpg, atom_prop;
    Atom            atom_net_wm_state, atom_net_wm_state_hidden, atom_net_wm_icon;
    Atom            atom_net_wm_max_h, atom_net_wm_max_v, atom_net_wm_fs, atom_net_frame_ext;
    Atom            atom_motif_wm_hints, atom_net_wm_moveresize;

    Cursor          cursors[X11_CURSOR_COUNT];
    Cursor          resize_cursors[X11_RESIZE_DIR_COUNT];
    i32             resize_cursor_dir;
    OS_Cursor       cur_cursor;
    char            pending_title[X11_TITLE_CAP];

    b32             use_dbe;
    XdbeBackBuffer  dbe_back;
    b32             has_shm_ext;
    int             shm_completion_type;

    X11FrameBuf     fb[2];
    b32             fb1_tried;
    i32             fb_cur;
    i32             fb_last_presented;
    u32            *fb_pixels;
    i32             fb_w;
    i32             fb_h;

    int                wake_pipe[2];
    b32                running, focused, mouse_in_window, mapped, minimized, occluded, exposed;
    b32                maximized, fullscreen, custom_chrome;
    i32                cap_x, cap_y, cap_w, cap_h;
    Time               last_cap_click_time;
    i32                last_cap_click_x, last_cap_click_y;
    OS_WindowPlacement normal_geom;
    f32                refresh_hz;
    f64             last_hz_query_t;

    X11ClipMode     clip_mode;
    Time            last_event_time;
    Time            clip_time;
    char           *clip_owned;
    isize           clip_owned_len;
    ClipBlob        clip[CLIP_FMT_COUNT];

    X11IncrState    incr_state;
    Window          incr_requestor;
    Atom            incr_property;
    Atom            incr_target;
    u8             *incr_data;
    isize           incr_len;
    isize           incr_offset;
    isize           incr_chunk_size;
} g_win = {
    .wake_pipe = { -1, -1 },
    .resize_cursor_dir = IDX_NONE,
};

static OS_WindowPlacement g_init_placement = {0};
static b32                g_has_init_placement = 0;
static b32                g_want_custom_chrome = 0;

static pthread_mutex_t g_clip_mu = PTHREAD_MUTEX_INITIALIZER;
static struct {
    b32      has_media;
    ClipBlob clip[CLIP_FMT_COUNT];
} g_pending_clip;

#include "platform/os_linux_clip.h"

static void x11_handle_term_signal(int sig) {
    (void)sig;
    g_sig_quit = 1;
    if (g_win.wake_pipe[1] >= 0) {
        u8 b = 1;
        isize wr = (isize)write(g_win.wake_pipe[1], &b, 1);
        (void)wr;
    }
}

f32 os_detect_dpi_scale(void) {
    static const isize XFT_DPI_KEY_LEN = 8; /* sizeof("Xft.dpi:") - 1 */
    static const f32   XFT_DPI_MIN     = 16.0f;
    static const f32   XFT_DPI_MAX     = 1000.0f;
    static const f32   XFT_DPI_BASE    = 96.0f;
    static const f32   DPI_SCALE_MIN   = 0.5f;
    static const f32   DPI_SCALE_MAX   = 2.5f;
    static const f32   DPI_QUANT_STEP  = 10.0f;
    f32 scale = 1.0f;
    if (x11_load_symbols() && g_x11.resource_manager_string) {
        b32 own_dpy = 0;
        Display *dpy = g_win.dpy;
        if (!dpy && g_x11.open_display && g_x11.close_display) {
            dpy = g_x11.open_display(0);
            own_dpy = (dpy != 0);
        }
        if (dpy) {
            const char *rms = g_x11.resource_manager_string(dpy);
            if (rms && rms[0]) {
                Str rem = str_from_cstr(rms);
                while (rem.len > 0) {
                    Cut lc = str_cut(rem, '\n');
                    Str line = str_trim(lc.head);
                    rem = lc.ok ? lc.tail : STR_EMPTY;
                    if (str_starts_with(line, STR("Xft.dpi:"))) {
                        Str val = str_trim(str_slice(line, XFT_DPI_KEY_LEN, line.len));
                        f32 dpi = 0.0f;
                        if (str_parse_f32(val, &dpi) && dpi > XFT_DPI_MIN && dpi < XFT_DPI_MAX) {
                            scale = dpi / XFT_DPI_BASE;
                            break;
                        }
                    }
                }
            }
            if (own_dpy) g_x11.close_display(dpy);
        }
    }
    scale = f32_clamp(DPI_SCALE_MIN, scale, DPI_SCALE_MAX);
    return f32_floor(scale * DPI_QUANT_STEP + DPI_SCALE_MIN) / DPI_QUANT_STEP;
}

static void x11_fb_destroy(void) {
    b32 any_shm = 0;
    for (i32 i = 0; i < 2; ++i) {
        if (g_win.fb[i].ximg && g_win.fb[i].using_shm) any_shm = 1;
    }
    if (any_shm && g_win.dpy) g_x11.sync(g_win.dpy, False);
    for (i32 i = 0; i < 2; ++i) {
        X11FrameBuf *b = &g_win.fb[i];
        if (!b->ximg) continue;
        if (b->using_shm) {
            g_x11.shm_detach(g_win.dpy, &b->shm_info);
            b->ximg->data = 0;
            XDestroyImage(b->ximg);
            if (b->shm_info.shmaddr && b->shm_info.shmaddr != (char *)-1) {
                shmdt(b->shm_info.shmaddr);
            }
            if (b->shm_info.shmid >= 0) shmctl(b->shm_info.shmid, IPC_RMID, 0);
        } else {
            XDestroyImage(b->ximg);
        }
        X11FrameBuf z = {0};
        *b = z;
    }
    g_win.fb_cur = 0;
    g_win.fb_last_presented = 0;
    g_win.fb_pixels = 0;
    g_win.fb_w = 0;
    g_win.fb_h = 0;
    g_win.fb1_tried = 0;
}

static b32 x11_fb_alloc_one(X11FrameBuf *b, Visual *vis, unsigned int depth,
                            i32 w, i32 h, b32 try_shm) {
    X11FrameBuf z = {0};
    *b = z;
    if (try_shm) {
        b->shm_info.shmid = -1;
        XImage *img = g_x11.shm_create_image(g_win.dpy, vis, depth, ZPixmap, 0,
                                             &b->shm_info, (unsigned int)w, (unsigned int)h);
        if (img) {
            usize bytes = (usize)img->bytes_per_line * (usize)h;
            int shmid = shmget(IPC_PRIVATE, bytes, IPC_CREAT | X11_SHM_MODE);
            if (shmid >= 0) {
                char *addr = (char *)shmat(shmid, 0, 0);
                if (addr && addr != (char *)-1) {
                    b->shm_info.shmid = shmid;
                    b->shm_info.shmaddr = addr;
                    b->shm_info.readOnly = False;
                    img->data = addr;
                    if (g_x11.shm_attach(g_win.dpy, &b->shm_info)) {
                        g_x11.sync(g_win.dpy, False);
                        shmctl(shmid, IPC_RMID, 0);
                        b->shm_info.shmid = -1;
                        b->ximg = img;
                        b->pixels = (u32 *)addr;
                        b->using_shm = 1;
                        return 1;
                    }
                    shmdt(addr);
                }
                shmctl(shmid, IPC_RMID, 0);
            }
            img->data = 0;
            XDestroyImage(img);
        }
    }

    u32 *mem = (u32 *)os_mem_calloc((usize)w * (usize)h, sizeof(u32));
    if (!mem) return 0;
    XImage *img = g_x11.create_image(g_win.dpy, vis, depth, ZPixmap, 0, (char *)mem,
                                     (unsigned int)w, (unsigned int)h, X11_IMAGE_BPP, 0);
    if (!img) {
        os_mem_free(mem);
        return 0;
    }
    b->ximg = img;
    b->pixels = mem;
    b->using_shm = 0;
    return 1;
}

static void x11_fb_ensure(i32 w, i32 h) {
    w = i32_clamp(1, w, X11_FB_MAX_DIM);
    h = i32_clamp(1, h, X11_FB_MAX_DIM);
    if (g_win.fb[0].ximg && g_win.fb_w == w && g_win.fb_h == h) return;
    x11_fb_destroy();

    Visual *vis = DefaultVisual(g_win.dpy, g_win.screen);
    unsigned int depth = (unsigned int)DefaultDepth(g_win.dpy, g_win.screen);
    if (!x11_fb_alloc_one(&g_win.fb[0], vis, depth, w, h, g_win.has_shm_ext)) return;
    g_win.fb_cur = 0;
    g_win.fb_last_presented = 0;
    g_win.fb_pixels = g_win.fb[0].pixels;
    g_win.fb_w = w;
    g_win.fb_h = h;
    g_win.fb1_tried = 0;
}

u32 *os_window_pixels(i32 *out_w, i32 *out_h) {
    if (out_w) *out_w = g_win.fb_w;
    if (out_h) *out_h = g_win.fb_h;
    if (!g_win.dpy) return 0;

    if (g_win.fb[0].ximg && g_win.fb[0].in_flight && !g_win.fb[1].ximg && !g_win.fb1_tried) {
        g_win.fb1_tried = 1;
        Visual *vis = DefaultVisual(g_win.dpy, g_win.screen);
        unsigned int depth = (unsigned int)DefaultDepth(g_win.dpy, g_win.screen);
        if (x11_fb_alloc_one(&g_win.fb[1], vis, depth, g_win.fb_w, g_win.fb_h, g_win.fb[0].using_shm)) {
            g_win.fb_cur = 1;
        }
    }

    i32 idx = g_win.fb[1].ximg ? g_win.fb_cur : 0;
    X11FrameBuf *b = &g_win.fb[idx];
    if (b->using_shm && b->in_flight) {
        g_x11.sync(g_win.dpy, False);
        g_win.fb[0].in_flight = 0;
        g_win.fb[1].in_flight = 0;
    }
    g_win.fb_pixels = b->pixels;
    return b->pixels;
}

void os_window_present(void) {
    if (!g_win.dpy) return;
    i32 idx = g_win.fb[1].ximg ? g_win.fb_cur : 0;
    X11FrameBuf *b = &g_win.fb[idx];
    if (!b->ximg) return;

    Drawable target = g_win.use_dbe ? g_win.dbe_back : g_win.win;
    if (b->using_shm) {
        Bool send_ev = (g_win.shm_completion_type > 0) ? True : False;
        g_x11.shm_put_image(g_win.dpy, target, g_win.gc, b->ximg, 0, 0, 0, 0, (unsigned int)g_win.fb_w, (unsigned int)g_win.fb_h, send_ev);
        b->in_flight = 1;
    } else {
        g_x11.put_image(g_win.dpy, target, g_win.gc, b->ximg, 0, 0, 0, 0, (unsigned int)g_win.fb_w, (unsigned int)g_win.fb_h);
    }
    if (g_win.use_dbe) {
        XdbeSwapInfo si = { g_win.win, XdbeUndefined };
        g_x11.dbe_swap(g_win.dpy, &si, 1);
    }
    if (b->using_shm && g_win.shm_completion_type <= 0) {
        g_x11.sync(g_win.dpy, False);
        b->in_flight = 0;
    } else {
        g_x11.flush(g_win.dpy);
    }
    g_win.fb_last_presented = idx;
    if (g_win.fb[1].ximg) g_win.fb_cur = 1 - idx;
}

static void x11_set_wm_class(const char *title) {
    const char *src = (title && title[0]) ? title : "App";
    char inst[X11_WM_CLASS_BUF];
    char cls[X11_WM_CLASS_BUF];
    isize ni = 0;
    isize nc = 0;
    for (isize i = 0; src[i] && nc < X11_WM_CLASS_MAX; ++i) {
        u8 c = (u8)src[i];
        if (ascii_is_alnum(c) || c == '-' || c == '_') {
            inst[ni++] = (char)ascii_lower(c);
            cls[nc++] = (char)c;
        }
    }
    if (ni == 0) {
        ni = cstr_copy_cstr(inst, (isize)sizeof(inst), "app");
        nc = cstr_copy_cstr(cls, (isize)sizeof(cls), "App");
    }
    inst[ni] = 0;
    cls[nc] = 0;
    char prop[X11_WM_CLASS_PROP_CAP];
    mem_copy(prop, inst, (usize)ni + 1u);
    mem_copy(prop + ni + 1, cls, (usize)nc + 1u);
    g_x11.change_property(g_win.dpy, g_win.win, XA_WM_CLASS, XA_STRING, X11_PROP_FMT_8,
                          PropModeReplace, (const unsigned char *)prop, (int)(ni + nc + 2));
}

static void x11_ensure_xim(void) {
    if (g_win.xim_tried || !g_win.dpy || !g_win.win) return;
    g_win.xim_tried = 1;
    setlocale(LC_CTYPE, "");
    if (g_x11.open_im && g_x11.create_ic) {
        g_win.xim = g_x11.open_im(g_win.dpy, 0, 0, 0);
        if (g_win.xim) {
            g_win.xic = g_x11.create_ic(g_win.xim, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                                        XNClientWindow, g_win.win, (void *)0);
        }
    }
}

static void x11_sync_wm_state(void) {
    if (!g_win.dpy || !g_win.win) return;
    b32 hid = 0;
    b32 maxd = 0;
    b32 fs = 0;
    x11_query_wm_state(g_win.dpy, g_win.win, g_win.atom_net_wm_state,
                       g_win.atom_net_wm_state_hidden, g_win.atom_net_wm_max_h,
                       g_win.atom_net_wm_max_v, g_win.atom_net_wm_fs,
                       &hid, &maxd, &fs);
    if ((g_win.minimized && !hid) || g_win.maximized != maxd || g_win.fullscreen != fs) {
        g_win.exposed = 1;
    }
    g_win.minimized = hid;
    g_win.maximized = maxd;
    g_win.fullscreen = fs;
}

static void x11_capture_normal_geom(void) {
    if (!g_win.dpy || !g_win.win || !g_win.mapped ||
        g_win.maximized || g_win.fullscreen || g_win.minimized ||
        g_win.fb_w <= 0 || g_win.fb_h <= 0) {
        return;
    }
    i32 nx = g_win.normal_geom.x;
    i32 ny = g_win.normal_geom.y;
    b32 got_pos = g_win.normal_geom.has_pos;
    if (g_x11.translate_coords) {
        int rx = 0;
        int ry = 0;
        Window child = None;
        if (g_x11.translate_coords(g_win.dpy, g_win.win, RootWindow(g_win.dpy, g_win.screen),
                                   0, 0, &rx, &ry, &child)) {
            i32 fl = 0;
            i32 ft = 0;
            x11_query_frame_extents(g_win.dpy, g_win.win, g_win.atom_net_frame_ext, &fl, &ft);
            nx = (i32)rx - fl;
            ny = (i32)ry - ft;
            got_pos = 1;
        }
    }
    if (nx != g_win.normal_geom.x || ny != g_win.normal_geom.y ||
        g_win.fb_w != g_win.normal_geom.w || g_win.fb_h != g_win.normal_geom.h ||
        got_pos != g_win.normal_geom.has_pos) {
        g_win.normal_geom.x = nx;
        g_win.normal_geom.y = ny;
        g_win.normal_geom.w = g_win.fb_w;
        g_win.normal_geom.h = g_win.fb_h;
        g_win.normal_geom.has_pos = got_pos;
        g_win.exposed = 1;
    }
}

void os_window_set_initial_placement(const OS_WindowPlacement *placement) {
    if (placement) {
        g_init_placement = *placement;
        g_has_init_placement = 1;
    } else {
        mem_zero(&g_init_placement, sizeof(g_init_placement));
        g_has_init_placement = 0;
    }
}

b32 os_window_get_placement(OS_WindowPlacement *out) {
    if (!out || !g_win.dpy || !g_win.win) return 0;
    x11_sync_wm_state();
    x11_capture_normal_geom();
    *out = g_win.normal_geom;
    out->maximized = g_win.maximized ? 1 : 0;
    return (out->w > 0 && out->h > 0) ? 1 : 0;
}

void os_window_toggle_fullscreen(void) {
    if (!g_win.dpy || !g_win.win ||
        g_win.atom_net_wm_state == None || g_win.atom_net_wm_fs == None) {
        return;
    }
    x11_capture_normal_geom();
    XEvent ev = {0};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = g_win.win;
    ev.xclient.message_type = g_win.atom_net_wm_state;
    ev.xclient.format = X11_PROP_FMT_32;
    ev.xclient.data.l[0] = X11_EWMH_STATE_TOGGLE;
    ev.xclient.data.l[1] = (long)g_win.atom_net_wm_fs;
    ev.xclient.data.l[2] = 0;
    ev.xclient.data.l[X11_EWMH_IDX_SRC] = X11_EWMH_SRC_APP;
    g_x11.send_event(g_win.dpy, RootWindow(g_win.dpy, g_win.screen), False,
                     SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    g_x11.flush(g_win.dpy);
}

b32 os_window_is_fullscreen(void) {
    return g_win.fullscreen ? 1 : 0;
}

#include "platform/os_linux_chrome.h"

b32 os_window_init(i32 w, i32 h, const char *title) {
    PROF_BEGIN("x11_dlopen_dpy");
    b32 syms_ok = x11_load_symbols();
    if (syms_ok) {
        g_sig_quit = 0;
        g_win.dpy = g_x11.open_display(0);
    }
    PROF_END();
    if (!syms_ok || !g_win.dpy) return 0;
    g_win.screen = DefaultScreen(g_win.dpy);
    Window root = RootWindow(g_win.dpy, g_win.screen);

    i32 req_w = i32_max(X11_WIN_MIN_W, w);
    i32 req_h = i32_max(X11_WIN_MIN_H, h);
    b32 use_pos = (g_has_init_placement && g_init_placement.has_pos) ? 1 : 0;
    i32 req_x = use_pos ? g_init_placement.x : 0;
    i32 req_y = use_pos ? g_init_placement.y : 0;
    b32 want_max = (g_has_init_placement && g_init_placement.maximized) ? 1 : 0;

    PROF_BEGIN("x11_create_atoms");
    g_win.win = g_x11.create_simple_window(g_win.dpy, root, (int)req_x, (int)req_y,
                                           (unsigned int)req_w, (unsigned int)req_h, 0, 0, X11_WIN_BG_COLOR);
    if (g_x11.change_window_attributes) {
        XSetWindowAttributes swa = {0};
        swa.background_pixmap = None;
        swa.bit_gravity = NorthWestGravity;
        g_x11.change_window_attributes(g_win.dpy, g_win.win, CWBackPixmap | CWBitGravity, &swa);
    }
    long mask = ExposureMask | StructureNotifyMask | VisibilityChangeMask | PropertyChangeMask |
                KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask |
                PointerMotionMask | EnterWindowMask | LeaveWindowMask | FocusChangeMask;
    g_x11.select_input(g_win.dpy, g_win.win, mask);

    static char *const kAtomNames[X11_ATOM_COUNT] = {
        "WM_DELETE_WINDOW", "_NET_WM_NAME", "_NET_WM_ICON_NAME", "CLIPBOARD", "UTF8_STRING",
        "text/plain;charset=utf-8", "TARGETS", "TIMESTAMP", "INCR", "image/png", "image/bmp",
        "image/x-bmp", "image/x-MS-bmp", "image/gif", "image/jpeg", "image/jpg", "OS_CLIP_PROP",
        "_NET_WM_STATE", "_NET_WM_STATE_HIDDEN", "_NET_WM_ICON",
        "_NET_WM_STATE_MAXIMIZED_HORZ", "_NET_WM_STATE_MAXIMIZED_VERT",
        "_NET_WM_STATE_FULLSCREEN", "_NET_FRAME_EXTENTS",
        "_MOTIF_WM_HINTS", "_NET_WM_MOVERESIZE",
    };
    Atom atoms[X11_ATOM_COUNT] = {0};
    if (g_x11.intern_atoms) {
        g_x11.intern_atoms(g_win.dpy, (char **)kAtomNames, X11_ATOM_COUNT, False, atoms);
    } else {
        for (int i = 0; i < X11_ATOM_COUNT; ++i) {
            atoms[i] = g_x11.intern_atom(g_win.dpy, kAtomNames[i], False);
        }
    }
    g_win.wm_delete                = atoms[X11_ATOM_WM_DELETE];
    g_win.atom_net_wm_name         = atoms[X11_ATOM_NET_WM_NAME];
    g_win.atom_net_wm_icon_name    = atoms[X11_ATOM_NET_WM_ICON_NAME];
    g_win.atom_clipboard           = atoms[X11_ATOM_CLIPBOARD];
    g_win.atom_utf8                = atoms[X11_ATOM_UTF8];
    g_win.atom_text_plain_utf8     = atoms[X11_ATOM_TEXT_PLAIN_UTF8];
    g_win.atom_targets             = atoms[X11_ATOM_TARGETS];
    g_win.atom_timestamp           = atoms[X11_ATOM_TIMESTAMP];
    g_win.atom_incr                = atoms[X11_ATOM_INCR];
    g_win.atom_image_png           = atoms[X11_ATOM_IMAGE_PNG];
    g_win.atom_image_bmp           = atoms[X11_ATOM_IMAGE_BMP];
    g_win.atom_image_xbmp          = atoms[X11_ATOM_IMAGE_XBMP];
    g_win.atom_image_msbmp         = atoms[X11_ATOM_IMAGE_MSBMP];
    g_win.atom_image_gif           = atoms[X11_ATOM_IMAGE_GIF];
    g_win.atom_image_jpeg          = atoms[X11_ATOM_IMAGE_JPEG];
    g_win.atom_image_jpg           = atoms[X11_ATOM_IMAGE_JPG];
    g_win.atom_prop                = atoms[X11_ATOM_PROP];
    g_win.atom_net_wm_state        = atoms[X11_ATOM_NET_WM_STATE];
    g_win.atom_net_wm_state_hidden = atoms[X11_ATOM_NET_WM_STATE_HID];
    g_win.atom_net_wm_icon         = atoms[X11_ATOM_NET_WM_ICON];
    g_win.atom_net_wm_max_h        = atoms[X11_ATOM_NET_WM_MAX_H];
    g_win.atom_net_wm_max_v        = atoms[X11_ATOM_NET_WM_MAX_V];
    g_win.atom_net_wm_fs           = atoms[X11_ATOM_NET_WM_FS];
    g_win.atom_net_frame_ext       = atoms[X11_ATOM_NET_FRAME_EXT];
    g_win.atom_motif_wm_hints      = atoms[X11_ATOM_MOTIF_WM_HINTS];
    g_win.atom_net_wm_moveresize   = atoms[X11_ATOM_NET_WM_MOVERESIZE];
    g_x11.set_wm_protocols(g_win.dpy, g_win.win, &g_win.wm_delete, 1);

    x11_set_wm_class(title);
    XGCValues gcv = {0};
    gcv.graphics_exposures = False;
    g_win.gc = g_x11.create_gc(g_win.dpy, g_win.win, GCGraphicsExposures, &gcv);
    g_win.has_shm_ext = (g_x11.has_shm && g_x11.shm_query(g_win.dpy)) ? 1 : 0;
    g_win.shm_completion_type = 0;
    if (g_win.has_shm_ext && g_x11.shm_get_event_base) {
        int ev_base = g_x11.shm_get_event_base(g_win.dpy);
        if (ev_base > 0) g_win.shm_completion_type = ev_base + ShmCompletion;
    }
    g_win.use_dbe = 0;
    g_win.dbe_back = 0;
    if (g_x11.has_dbe) {
        int maj = 0;
        int minv = 0;
        if (g_x11.dbe_query(g_win.dpy, &maj, &minv)) {
            XdbeBackBuffer bb = g_x11.dbe_alloc(g_win.dpy, g_win.win, XdbeUndefined);
            if (bb) {
                g_win.dbe_back = bb;
                g_win.use_dbe = 1;
            }
        }
    }
    g_win.cur_cursor = OS_CURSOR_ARROW;
    PROF_END();
    if (pipe(g_win.wake_pipe) == 0) {
        fcntl(g_win.wake_pipe[0], F_SETFL, O_NONBLOCK);
        fcntl(g_win.wake_pipe[1], F_SETFL, O_NONBLOCK);
    } else {
        g_win.wake_pipe[0] = -1;
        g_win.wake_pipe[1] = -1;
    }
    signal(SIGINT, x11_handle_term_signal);
    signal(SIGTERM, x11_handle_term_signal);
    os_set_window_title(g_win.pending_title[0] ? g_win.pending_title : (title ? title : "App"));
    g_win.normal_geom = (OS_WindowPlacement){ req_x, req_y, req_w, req_h, use_pos, want_max };
    g_win.maximized = want_max;
    g_win.fullscreen = 0;
    g_win.custom_chrome = g_want_custom_chrome ? 1 : 0;
    g_win.resize_cursor_dir = IDX_NONE;
    if (g_win.custom_chrome) x11_apply_motif_borderless();
    if (use_pos && g_x11.set_wm_normal_hints) {
        XSizeHints hints = {0};
        hints.flags = USPosition | PPosition | USSize | PSize | PWinGravity;
        hints.x = (int)req_x;
        hints.y = (int)req_y;
        hints.width = (int)req_w;
        hints.height = (int)req_h;
        hints.win_gravity = NorthWestGravity;
        g_x11.set_wm_normal_hints(g_win.dpy, g_win.win, &hints);
    }
    if (want_max && g_win.atom_net_wm_state != None &&
        g_win.atom_net_wm_max_h != None && g_win.atom_net_wm_max_v != None) {
        Atom init_states[2] = { g_win.atom_net_wm_max_h, g_win.atom_net_wm_max_v };
        g_x11.change_property(g_win.dpy, g_win.win, g_win.atom_net_wm_state, XA_ATOM, X11_PROP_FMT_32,
                              PropModeReplace, (const unsigned char *)init_states, 2);
    }
    g_x11.map_window(g_win.dpy, g_win.win);
    if (use_pos && !want_max && g_x11.move_resize_window) {
        g_x11.move_resize_window(g_win.dpy, g_win.win, (int)req_x, (int)req_y,
                                 (unsigned int)req_w, (unsigned int)req_h);
    }
    g_x11.flush(g_win.dpy);
    g_win.running = 1;
    g_win.focused = 1;
    g_win.mouse_in_window = 1;
    g_win.mapped = 1;
    g_win.minimized = 0;
    g_win.occluded = 0;
    g_win.exposed = 1;
    g_win.refresh_hz = 0.0f;
    g_win.last_hz_query_t = 0.0;
    PROF_BEGIN("x11_fb_shm_alloc");
    x11_fb_ensure(w, h);
    PROF_END();
    return 1;
}

void os_window_shutdown(void) {
    x11_fb_destroy();
    if (g_win.dpy) {
        if (g_win.xic && g_x11.destroy_ic) g_x11.destroy_ic(g_win.xic);
        if (g_win.xim && g_x11.close_im) g_x11.close_im(g_win.xim);
        g_win.xic = 0;
        g_win.xim = 0;
        for (i32 i = 0; i < X11_CURSOR_COUNT; ++i) {
            if (g_win.cursors[i]) g_x11.free_cursor(g_win.dpy, g_win.cursors[i]);
            g_win.cursors[i] = 0;
        }
        for (i32 i = 0; i < X11_RESIZE_DIR_COUNT; ++i) {
            if (g_win.resize_cursors[i]) g_x11.free_cursor(g_win.dpy, g_win.resize_cursors[i]);
            g_win.resize_cursors[i] = 0;
        }
        if (g_win.use_dbe && g_win.dbe_back && g_x11.dbe_dealloc) {
            g_x11.dbe_dealloc(g_win.dpy, g_win.dbe_back);
        }
        g_win.dbe_back = 0;
        g_win.use_dbe = 0;
        if (g_win.gc) g_x11.free_gc(g_win.dpy, g_win.gc);
        if (g_win.win) g_x11.destroy_window(g_win.dpy, g_win.win);
        g_x11.close_display(g_win.dpy);
        g_win.gc = 0;
        g_win.win = 0;
        g_win.dpy = 0;
    }
    for (i32 i = 0; i < 2; ++i) {
        if (g_win.wake_pipe[i] >= 0) close(g_win.wake_pipe[i]);
        g_win.wake_pipe[i] = -1;
    }
    x11_clipboard_free_owned();
    os_mem_free(g_win.incr_data);
    g_win.incr_data = 0;
    g_win.incr_state = X11_INCR_IDLE;
    x11_clipboard_clear_pending();
    g_win.running = 0;
}

b32 os_window_should_close(void) {
    return (!g_win.running || g_sig_quit) ? 1 : 0;
}

void os_window_request_quit(void) {
    g_win.running = 0;
    os_wake_event_loop();
}

void os_wake_event_loop(void) {
    if (g_win.wake_pipe[1] >= 0) {
        u8 b = 1;
        isize r = (isize)write(g_win.wake_pipe[1], &b, 1);
        (void)r;
    }
}

void os_set_window_title(const char *title) {
    if (!title) return;
    isize tlen = cstr_copy(g_win.pending_title, (isize)sizeof(g_win.pending_title),
                           str_from_cstr(title));
    if (!g_win.dpy || !g_win.win) return;

    if (g_win.atom_net_wm_name != None && g_win.atom_utf8 != None) {
        g_x11.change_property(g_win.dpy, g_win.win, g_win.atom_net_wm_name, g_win.atom_utf8, X11_PROP_FMT_8,
                              PropModeReplace, (const unsigned char *)g_win.pending_title, (int)tlen);
    }
    if (g_win.atom_net_wm_icon_name != None && g_win.atom_utf8 != None) {
        g_x11.change_property(g_win.dpy, g_win.win, g_win.atom_net_wm_icon_name, g_win.atom_utf8, X11_PROP_FMT_8,
                              PropModeReplace, (const unsigned char *)g_win.pending_title, (int)tlen);
    }

    char ascii[X11_TITLE_CAP];
    isize alen = 0;
    const u8 *p = (const u8 *)g_win.pending_title;
    const u8 *end = p + tlen;
    while (p < end && alen + 1 < (isize)sizeof(ascii)) {
        u32 cp = utf8_next(&p, end);
        if (cp >= ASCII_SPACE && cp < ASCII_DEL) ascii[alen++] = (char)cp;
        else if (cp == X11_CP_EM_DASH || cp == X11_CP_EN_DASH) ascii[alen++] = '-';
        else if (cp == X11_CP_LSQUOTE || cp == X11_CP_RSQUOTE) ascii[alen++] = '\'';
        else if (cp == X11_CP_LDQUOTE || cp == X11_CP_RDQUOTE) ascii[alen++] = '"';
        else if (cp == '\t' || cp == '\n' || cp == '\r') ascii[alen++] = ' ';
        else if (cp == X11_CP_ELLIPSIS && alen + X11_ELLIPSIS_LEN < (isize)sizeof(ascii)) {
            ascii[alen++] = '.';
            ascii[alen++] = '.';
            ascii[alen++] = '.';
        }
    }
    ascii[alen] = 0;
    g_x11.store_name(g_win.dpy, g_win.win, alen > 0 ? ascii : "App");
    g_x11.flush(g_win.dpy);
}

void os_set_window_icon(const OS_IconImage *icons, isize count) {
    if (!g_win.dpy || !g_win.win || g_win.atom_net_wm_icon == None || !icons || count <= 0) return;
    usize total = 0u;
    for (isize i = 0; i < count; ++i) {
        if (!icons[i].argb || icons[i].w <= 0 || icons[i].h <= 0) continue;
        total += 2u + (usize)icons[i].w * (usize)icons[i].h;
    }
    if (total == 0u) return;
    unsigned long *prop = (unsigned long *)os_mem_alloc(total * sizeof(unsigned long));
    if (!prop) return;
    usize pos = 0u;
    for (isize i = 0; i < count; ++i) {
        if (!icons[i].argb || icons[i].w <= 0 || icons[i].h <= 0) continue;
        usize npix = (usize)icons[i].w * (usize)icons[i].h;
        prop[pos++] = (unsigned long)(u32)icons[i].w;
        prop[pos++] = (unsigned long)(u32)icons[i].h;
        for (usize p = 0; p < npix; ++p) prop[pos++] = (unsigned long)icons[i].argb[p];
    }
    g_x11.change_property(g_win.dpy, g_win.win, g_win.atom_net_wm_icon, XA_CARDINAL, X11_PROP_FMT_32,
                          PropModeReplace, (const unsigned char *)prop, (int)pos);
    g_x11.flush(g_win.dpy);
    os_mem_free(prop);
}

void os_set_cursor(OS_Cursor cursor) {
    if (!g_win.dpy || !g_win.win || cursor > OS_CURSOR_IBEAM || cursor == g_win.cur_cursor) return;
    if (!g_win.cursors[cursor]) {
        unsigned int shape = (cursor == OS_CURSOR_HAND) ? XC_hand2 : ((cursor == OS_CURSOR_IBEAM) ? XC_xterm : XC_left_ptr);
        g_win.cursors[cursor] = g_x11.create_font_cursor(g_win.dpy, shape);
    }
    g_win.cur_cursor = cursor;
    if (g_win.resize_cursor_dir < 0) {
        g_x11.define_cursor(g_win.dpy, g_win.win, g_win.cursors[cursor]);
    }
}

void os_window_wait_event(i32 timeout_ms) {
    if (!g_win.dpy || timeout_ms == 0) return;
    if (g_x11.pending(g_win.dpy) == 0) {
        struct pollfd fds[2];
        fds[0].fd = g_x11.connection_number(g_win.dpy);
        fds[0].events = POLLIN;
        fds[0].revents = 0;
        fds[1].fd = g_win.wake_pipe[0];
        fds[1].events = POLLIN;
        fds[1].revents = 0;
        int nfds = (g_win.wake_pipe[0] >= 0) ? 2 : 1;
        poll(fds, (nfds_t)nfds, timeout_ms < 0 ? -1 : (int)timeout_ms);
    }
}

f32 os_window_refresh_hz(void) {
    return (g_win.refresh_hz > 1.0f) ? g_win.refresh_hz : X11_DEFAULT_REFRESH_HZ;
}

b32 os_window_wait_vsync(void) {
    return 0;
}

void os_window_poll(OS_Input *inp) {
    if (!inp) return;
    mem_zero(inp->btn_pressed, sizeof(inp->btn_pressed));
    mem_zero(inp->btn_released, sizeof(inp->btn_released));
    inp->scroll_x = 0.0f;
    inp->scroll_y = 0.0f;
    inp->scroll_is_smooth = 0;
    inp->key_count = 0;
    inp->text_len = 0;
    inp->exposed = 0;

    if (g_win.wake_pipe[0] >= 0) {
        u8 drain[X11_WAKE_DRAIN_CAP];
        while (read(g_win.wake_pipe[0], drain, sizeof(drain)) > 0) {
        }
    }
    if (!g_win.dpy) return;

    x11_clipboard_apply_pending();

    while (g_x11.pending(g_win.dpy) > 0) {
        XEvent ev;
        g_x11.next_event(g_win.dpy, &ev);
        if (g_win.xim && g_x11.filter_event && g_x11.filter_event(&ev, None)) continue;

        if (g_win.shm_completion_type > 0 && ev.type == g_win.shm_completion_type) {
            XShmCompletionEvent *sev = (XShmCompletionEvent *)&ev;
            for (i32 i = 0; i < 2; ++i) {
                if (g_win.fb[i].using_shm && g_win.fb[i].shm_info.shmseg == sev->shmseg) {
                    g_win.fb[i].in_flight = 0;
                }
            }
            continue;
        }

        switch (ev.type) {
            case ClientMessage:
                if ((Atom)ev.xclient.data.l[0] == g_win.wm_delete) g_win.running = 0;
                break;
            case Expose:
                if (ev.xexpose.count == 0) g_win.exposed = 1;
                break;
            case MapNotify:
                g_win.mapped = 1;
                g_win.minimized = 0;
                g_win.occluded = 0;
                g_win.exposed = 1;
                break;
            case UnmapNotify:
                g_win.mapped = 0;
                g_win.minimized = 1;
                break;
            case VisibilityNotify:
                g_win.occluded = (ev.xvisibility.state == VisibilityFullyObscured) ? 1 : 0;
                if (!g_win.occluded) g_win.exposed = 1;
                break;
            case ConfigureNotify:
                if (ev.xconfigure.width != g_win.fb_w || ev.xconfigure.height != g_win.fb_h) {
                    x11_fb_ensure(ev.xconfigure.width, ev.xconfigure.height);
                    g_win.exposed = 1;
                }
                x11_sync_wm_state();
                x11_capture_normal_geom();
                if (os_now_sec() - g_win.last_hz_query_t >= 0.5) {
                    g_win.refresh_hz = x11_query_refresh_hz(g_win.dpy, RootWindow(g_win.dpy, g_win.screen), g_win.win, g_win.fb_w, g_win.fb_h);
                    g_win.last_hz_query_t = os_now_sec();
                }
                break;
            case MotionNotify:
                if (!ev.xmotion.send_event && ev.xmotion.time != CurrentTime) {
                    g_win.last_event_time = ev.xmotion.time;
                }
                inp->mouse_x = ev.xmotion.x;
                inp->mouse_y = ev.xmotion.y;
                inp->mods = x11_mods(ev.xmotion.state);
                g_win.mouse_in_window = 1;
                if (g_win.custom_chrome) x11_chrome_update_cursor(ev.xmotion.x, ev.xmotion.y);
                break;
            case EnterNotify:
                inp->mouse_x = ev.xcrossing.x;
                inp->mouse_y = ev.xcrossing.y;
                g_win.mouse_in_window = 1;
                break;
            case LeaveNotify:
                g_win.mouse_in_window = 0;
                break;
            case FocusIn:
                g_win.focused = 1;
                break;
            case FocusOut:
                g_win.focused = 0;
                break;
            case ButtonPress: {
                if (!ev.xbutton.send_event && ev.xbutton.time != CurrentTime) {
                    g_win.last_event_time = ev.xbutton.time;
                }
                inp->mouse_x = ev.xbutton.x;
                inp->mouse_y = ev.xbutton.y;
                inp->mods = x11_mods(ev.xbutton.state);
                if (x11_chrome_handle_button_press(&ev.xbutton)) break;
                unsigned int b = ev.xbutton.button;
                i32 mb = x11_map_button(b);
                if (mb >= 0) {
                    inp->btn_down[mb] = 1;
                    inp->btn_pressed[mb] = 1;
                } else if (b == X11_BTN_SCROLL_UP) {
                    inp->scroll_y -= 1.0f;
                } else if (b == X11_BTN_SCROLL_DOWN) {
                    inp->scroll_y += 1.0f;
                } else if (b == X11_BTN_SCROLL_LEFT) {
                    inp->scroll_x -= 1.0f;
                } else if (b == X11_BTN_SCROLL_RIGHT) {
                    inp->scroll_x += 1.0f;
                }
                break;
            }
            case ButtonRelease: {
                if (!ev.xbutton.send_event && ev.xbutton.time != CurrentTime) {
                    g_win.last_event_time = ev.xbutton.time;
                }
                inp->mouse_x = ev.xbutton.x;
                inp->mouse_y = ev.xbutton.y;
                inp->mods = x11_mods(ev.xbutton.state);
                i32 mb = x11_map_button(ev.xbutton.button);
                if (mb >= 0) {
                    inp->btn_down[mb] = 0;
                    inp->btn_released[mb] = 1;
                }
                break;
            }
            case KeyPress: {
                if (!ev.xkey.send_event && ev.xkey.time != CurrentTime) {
                    g_win.last_event_time = ev.xkey.time;
                }
                u32 mods = x11_mods(ev.xkey.state);
                inp->mods = mods;
                KeySym ks = g_x11.lookup_keysym(&ev.xkey, 0);
                OS_Key k = x11_translate_key(ks);
                if (k != OS_KEY_NONE && inp->key_count < countof(inp->keys)) {
                    inp->keys[inp->key_count++] = (OS_KeyEvent){ k, mods };
                }
                if (!(mods & (OS_MOD_CTRL | OS_MOD_ALT))) {
                    x11_ensure_xim();
                    char buf[X11_KEY_BUF_CAP];
                    int n = 0;
                    if (g_win.xic && g_x11.utf8_lookup_string) {
                        Status st = 0;
                        KeySym dummy = 0;
                        n = g_x11.utf8_lookup_string(g_win.xic, &ev.xkey, buf,
                                                     (int)sizeof(buf), &dummy, &st);
                    } else {
                        n = g_x11.lookup_string(&ev.xkey, buf, (int)sizeof(buf), 0, 0);
                    }
                    if (n > 0 && (u8)buf[0] >= ASCII_SPACE && buf[0] != ASCII_DEL &&
                        inp->text_len + n <= (isize)sizeof(inp->text_utf8)) {
                        mem_copy(inp->text_utf8 + inp->text_len, buf, (usize)n);
                        inp->text_len += n;
                    }
                }
                break;
            }
            case SelectionClear:
                if (ev.xselectionclear.selection == g_win.atom_clipboard) {
                    x11_clipboard_free_owned();
                }
                break;
            case SelectionRequest:
                x11_handle_selection_request(&ev.xselectionrequest);
                break;
            case PropertyNotify:
                if (ev.xproperty.window == g_win.win && ev.xproperty.atom == g_win.atom_net_wm_state) {
                    x11_sync_wm_state();
                }
                if (g_win.incr_state == X11_INCR_SENDING && ev.xproperty.window == g_win.incr_requestor &&
                    ev.xproperty.atom == g_win.incr_property &&
                    ev.xproperty.state == PropertyDelete) {
                    isize rem = g_win.incr_len - g_win.incr_offset;
                    if (rem > 0) {
                        isize n = isize_min(rem, g_win.incr_chunk_size);
                        const unsigned char *chunk = (const unsigned char *)(g_win.incr_data + g_win.incr_offset);
                        g_x11.change_property(g_win.dpy, g_win.incr_requestor, g_win.incr_property, g_win.incr_target, X11_PROP_FMT_8, PropModeReplace, chunk, (int)n);
                        g_win.incr_offset += n;
                    } else {
                        g_x11.change_property(g_win.dpy, g_win.incr_requestor, g_win.incr_property, g_win.incr_target, X11_PROP_FMT_8, PropModeReplace, (const unsigned char *)"", 0);
                        os_mem_free(g_win.incr_data);
                        g_win.incr_data = 0;
                        g_win.incr_state = X11_INCR_IDLE;
                    }
                    g_x11.flush(g_win.dpy);
                }
                break;
            default:
                break;
        }
    }

    inp->win_w = g_win.fb_w;
    inp->win_h = g_win.fb_h;
    inp->focused = g_win.focused;
    inp->mouse_in_window = g_win.mouse_in_window;
    inp->minimized = g_win.minimized;
    inp->visible = (g_win.mapped && !g_win.minimized && !g_win.occluded) ? 1 : 0;
    inp->exposed = g_win.exposed;
    inp->refresh_hz = os_window_refresh_hz();
    g_win.exposed = 0;
}
