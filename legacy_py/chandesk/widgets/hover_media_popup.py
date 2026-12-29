"""4chanX-style floating hover preview for full images, animated GIFs, and auto-playing WebM/MP4 videos."""

from __future__ import annotations

from pathlib import Path
import threading
from typing import Callable, Optional

import cairo
import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
gi.require_version("GdkPixbuf", "2.0")
gi.require_version("Gst", "1.0")
from gi.repository import Gdk, GdkPixbuf, GLib, Gst, Gtk

from ..media import MediaManager, ensure_gst_init
from ..models import Post


class _ScaledGifArea(Gtk.DrawingArea):
    """Lightweight animated GIF renderer that scales frames down cleanly when oversized."""

    def __init__(self, anim: GdkPixbuf.PixbufAnimation, disp_w: int, disp_h: int) -> None:
        super().__init__()
        self._anim = anim
        self._iter = anim.get_iter(None)
        self._disp_w = max(1, disp_w)
        self._disp_h = max(1, disp_h)
        self._timer_id: Optional[int] = None
        self.set_size_request(self._disp_w, self._disp_h)
        self.connect("draw", self._on_draw)
        self.connect("destroy", self._on_destroy)
        self._schedule_next()

    def _schedule_next(self) -> None:
        if self._iter is None:
            return
        delay = self._iter.get_delay_time()
        if delay < 0:
            return
        delay = max(20, min(delay, 2000))
        self._timer_id = GLib.timeout_add(delay, self._on_tick)

    def _on_tick(self) -> bool:
        self._timer_id = None
        if self._iter is None:
            return False
        self._iter.advance(None)
        self.queue_draw()
        self._schedule_next()
        return False

    def _on_draw(self, _widget, cr) -> bool:
        if self._iter is None:
            return False
        pb = self._iter.get_pixbuf()
        if pb is None:
            return False
        w, h = pb.get_width(), pb.get_height()
        if w <= 0 or h <= 0:
            return False
        sx = self._disp_w / w
        sy = self._disp_h / h
        cr.save()
        cr.scale(sx, sy)
        Gdk.cairo_set_source_pixbuf(cr, pb, 0, 0)
        cr.paint()
        cr.restore()
        return False

    def _on_destroy(self, *_args) -> None:
        if self._timer_id is not None:
            GLib.source_remove(self._timer_id)
            self._timer_id = None
        self._iter = None
        self._anim = None


class HoverMediaPopup:
    """Single reusable 4chanX-style hover preview popup for images, GIFs, and auto-playing videos.

    - Loads full-resolution images/GIFs/WebM/MP4 on thumbnail hover.
    - Positions beside the cursor (opposite side with maximum screen space) and is mouse-pass-through
      so it never steals pointer events or flickers.
    - Plays videos immediately with looping; mouse wheel adjusts volume if the video has an audio track.
    - Immediately stops GStreamer and releases media from RAM on hide.
    """

    def __init__(
        self,
        media: MediaManager,
        volume: float = 0.5,
        on_volume_change: Optional[Callable[[float], None]] = None,
    ) -> None:
        self._media = media
        self._volume = max(0.0, min(1.0, float(volume)))
        self._on_volume_change = on_volume_change

        self._active_url: Optional[str] = None
        self._active_post: Optional[Post] = None
        self._cancel_event: Optional[threading.Event] = None
        self._pipeline: Optional[Gst.Element] = None
        self._bus_watch_id: Optional[int] = None
        self._has_signal_watch = False
        self._has_audio = False
        self._is_video_active = False

        self._hud_label: Optional[Gtk.Label] = None
        self._hud_timer_id: Optional[int] = None
        self._last_anchor_x = 0
        self._last_anchor_y = 0
        self._place_right = True
        self._cur_w = 0
        self._cur_h = 0

        self._win = Gtk.Window(type=Gtk.WindowType.POPUP)
        self._win.set_decorated(False)
        self._win.set_resizable(False)
        self._win.set_skip_taskbar_hint(True)
        self._win.set_skip_pager_hint(True)
        self._win.set_type_hint(Gdk.WindowTypeHint.TOOLTIP)
        self._win.set_accept_focus(False)
        self._win.get_style_context().add_class("chan-hover-media")
        self._win.connect("realize", self._on_win_realize)
        self._win.connect("map", self._on_win_realize)

        self._container = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        self._win.add(self._container)

    @staticmethod
    def _on_win_realize(win: Gtk.Window) -> None:
        gdk_win = win.get_window()
        if gdk_win is not None:
            try:
                gdk_win.input_shape_combine_region(cairo.Region(), 0, 0)
            except Exception:
                pass

    @property
    def volume(self) -> float:
        return self._volume

    def set_volume(self, volume: float) -> None:
        self._volume = max(0.0, min(1.0, float(volume)))
        if self._pipeline is not None:
            self._pipeline.set_property("volume", self._volume)
            self._pipeline.set_property("mute", self._volume <= 0.001)

    @property
    def is_visible(self) -> bool:
        return self._active_url is not None

    def _query_has_audio(self) -> bool:
        if self._pipeline is None:
            return False
        try:
            n_audio = int(self._pipeline.get_property("n-audio") or 0)
            if n_audio > 0:
                self._has_audio = True
        except Exception:
            pass
        return self._has_audio

    def show_for_post(self, post: Post, x_root: float, y_root: float) -> None:
        url = post.media_url
        if not url or not post.has_media:
            self.hide()
            return

        if self._active_url == url:
            self.update_position(x_root, y_root)
            return

        self.hide()
        self._active_url = url
        self._active_post = post
        self._last_anchor_x = int(x_root)
        self._last_anchor_y = int(y_root)

        cancel_ev = threading.Event()
        self._cancel_event = cancel_ev

        max_w, max_h, place_right = self._compute_bounds(int(x_root), int(y_root))
        self._place_right = place_right

        # Immediate compact loading badge
        self._show_loading_badge(post, int(x_root), int(y_root))

        if post.is_video:
            self._media.load_video_file(
                url,
                on_done=lambda path, err: self._on_video_ready(url, post, path, err, max_w, max_h, cancel_ev),
                cancel_event=cancel_ev,
            )
        else:
            self._media.load_full_image(
                url,
                max_w=max_w,
                max_h=max_h,
                is_gif=post.is_gif,
                on_done=lambda obj, path, err: self._on_image_ready(url, post, obj, path, err, max_w, max_h, cancel_ev),
                cancel_event=cancel_ev,
            )

    def update_position(self, x_root: float, y_root: float) -> None:
        if self._active_url is None:
            return
        self._last_anchor_x = int(x_root)
        self._last_anchor_y = int(y_root)
        if self._cur_w > 0 and self._cur_h > 0:
            self._position_window(self._cur_w, self._cur_h, self._last_anchor_x, self._last_anchor_y)

    def handle_scroll_for_volume(self, event: Gdk.EventScroll) -> bool:
        """If hovering a playing video that has audio, adjust volume and consume the scroll event."""
        if event.state & Gdk.ModifierType.CONTROL_MASK:
            return False
        if not self._is_video_active or self._pipeline is None:
            return False
        if not self._query_has_audio():
            return False

        delta = 0.0
        if event.direction == Gdk.ScrollDirection.UP:
            delta = 0.05
        elif event.direction == Gdk.ScrollDirection.DOWN:
            delta = -0.05
        elif event.direction == Gdk.ScrollDirection.SMOOTH:
            ok, _dx, dy = event.get_scroll_deltas()
            if ok and abs(dy) > 0.001:
                delta = -dy * 0.05

        if abs(delta) < 1e-6:
            return True

        new_vol = round(max(0.0, min(1.0, self._volume + delta)), 2)
        self._volume = new_vol
        self._pipeline.set_property("volume", self._volume)
        self._pipeline.set_property("mute", self._volume <= 0.001)
        if self._on_volume_change is not None:
            self._on_volume_change(self._volume)
        self._show_volume_hud()
        return True

    def hide(self) -> None:
        if self._cancel_event is not None:
            self._cancel_event.set()
            self._cancel_event = None
        self._active_url = None
        self._active_post = None
        self._is_video_active = False
        self._has_audio = False
        self._cur_w = 0
        self._cur_h = 0
        self._cancel_hud_timer()
        self._stop_pipeline()
        self._clear_container()
        self._win.hide()

    def destroy(self) -> None:
        self.hide()
        self._win.destroy()

    def _show_loading_badge(self, post: Post, x_root: int, y_root: int) -> None:
        self._clear_container()
        kind = "video" if post.is_video else "image"
        dims = f" · {post.w}×{post.h}" if post.w and post.h else ""
        size = f" · {post.formatted_size}" if post.fsize else ""
        lbl = Gtk.Label(label=f"Loading {kind}{dims}{size}…")
        lbl.get_style_context().add_class("chan-hover-loading")
        self._container.pack_start(lbl, False, False, 0)
        self._container.show_all()
        self._win.resize(1, 1)
        _, nat = self._win.get_preferred_size()
        self._cur_w = max(140, nat.width)
        self._cur_h = max(24, nat.height)
        self._position_window(self._cur_w, self._cur_h, x_root, y_root)
        self._win.show()

    def _on_image_ready(
        self,
        url: str,
        post: Post,
        media_obj: Optional[object],
        _path: Optional[Path],
        err: Optional[str],
        max_w: int,
        max_h: int,
        cancel_ev: threading.Event,
    ) -> None:
        if cancel_ev.is_set() or self._active_url != url:
            return
        if err or media_obj is None:
            self.hide()
            return

        self._clear_container()
        self._is_video_active = False

        if isinstance(media_obj, GdkPixbuf.PixbufAnimation):
            orig_w = media_obj.get_width() or post.w or 320
            orig_h = media_obj.get_height() or post.h or 240
            scale = min(1.0, max_w / orig_w, max_h / orig_h)
            disp_w = max(1, int(orig_w * scale))
            disp_h = max(1, int(orig_h * scale))
            if scale < 0.99:
                widget: Gtk.Widget = _ScaledGifArea(media_obj, disp_w, disp_h)
            else:
                img = Gtk.Image()
                img.set_from_animation(media_obj)
                widget = img
        else:
            pb: GdkPixbuf.Pixbuf = media_obj  # type: ignore[assignment]
            disp_w = pb.get_width()
            disp_h = pb.get_height()
            img = Gtk.Image()
            img.set_from_pixbuf(pb)
            widget = img

        self._container.pack_start(widget, False, False, 0)
        self._container.show_all()
        self._cur_w = disp_w + 2
        self._cur_h = disp_h + 2
        self._win.resize(self._cur_w, self._cur_h)
        self._position_window(self._cur_w, self._cur_h, self._last_anchor_x, self._last_anchor_y)
        self._win.show()

    def _on_video_ready(
        self,
        url: str,
        post: Post,
        path: Optional[Path],
        err: Optional[str],
        max_w: int,
        max_h: int,
        cancel_ev: threading.Event,
    ) -> None:
        if cancel_ev.is_set() or self._active_url != url:
            return
        if err or path is None:
            self.hide()
            return

        ensure_gst_init()
        sink = Gst.ElementFactory.make("gtksink", None)
        playbin = Gst.ElementFactory.make("playbin", None)
        if sink is None or playbin is None:
            self.hide()
            return

        nat_w = post.w if post.w > 0 else 640
        nat_h = post.h if post.h > 0 else 360
        scale = min(1.0, max_w / nat_w, max_h / nat_h)
        disp_w = max(160, int(nat_w * scale))
        disp_h = max(120, int(nat_h * scale))

        sink.set_property("force-aspect-ratio", True)
        playbin.set_property("video-sink", sink)
        playbin.set_property("uri", path.resolve().as_uri())
        playbin.set_property("volume", self._volume)
        playbin.set_property("mute", self._volume <= 0.001)

        self._stop_pipeline()
        self._clear_container()

        self._pipeline = playbin
        self._is_video_active = True
        self._has_audio = False

        video_widget = sink.props.widget
        video_widget.set_size_request(disp_w, disp_h)

        overlay = Gtk.Overlay()
        overlay.add(video_widget)

        hud = Gtk.Label(label="")
        hud.get_style_context().add_class("chan-hover-hud")
        hud.set_halign(Gtk.Align.END)
        hud.set_valign(Gtk.Align.START)
        hud.set_margin_top(8)
        hud.set_margin_end(8)
        hud.set_no_show_all(True)
        overlay.add_overlay(hud)
        self._hud_label = hud

        self._container.pack_start(overlay, False, False, 0)
        self._container.show_all()

        self._cur_w = disp_w + 2
        self._cur_h = disp_h + 2
        self._win.resize(self._cur_w, self._cur_h)
        self._position_window(self._cur_w, self._cur_h, self._last_anchor_x, self._last_anchor_y)
        self._win.show()

        bus = playbin.get_bus()
        bus.add_signal_watch()
        self._has_signal_watch = True
        self._bus_watch_id = bus.connect("message", self._on_bus_message)
        playbin.connect("audio-changed", self._on_audio_changed)
        playbin.set_state(Gst.State.PLAYING)

    def _on_audio_changed(self, playbin: Gst.Element) -> None:
        if playbin is not self._pipeline:
            return
        try:
            n_audio = int(playbin.get_property("n-audio") or 0)
        except Exception:
            n_audio = 0
        if n_audio > 0:
            GLib.idle_add(self._mark_has_audio, playbin)

    def _mark_has_audio(self, playbin: Gst.Element) -> bool:
        if playbin is not self._pipeline or not self._is_video_active:
            return False
        if not self._has_audio:
            self._has_audio = True
            self._show_volume_hud(brief=True)
        return False

    def _on_bus_message(self, _bus, message: Gst.Message) -> None:
        if self._pipeline is None:
            return
        t = message.type
        if t in (Gst.MessageType.STREAM_START, Gst.MessageType.ASYNC_DONE):
            if self._query_has_audio() and self._hud_label is not None and not self._hud_label.get_visible():
                self._show_volume_hud(brief=True)
        elif t == Gst.MessageType.EOS:
            self._pipeline.seek_simple(
                Gst.Format.TIME,
                Gst.SeekFlags.FLUSH | Gst.SeekFlags.KEY_UNIT,
                0,
            )

    def _show_volume_hud(self, brief: bool = False) -> None:
        if self._hud_label is None:
            return
        pct = int(round(self._volume * 100))
        icon = "🔇" if pct == 0 else ("🔉" if pct < 50 else "🔊")
        self._hud_label.set_text(f"{icon} {pct}%")
        self._hud_label.show()
        self._cancel_hud_timer()
        self._hud_timer_id = GLib.timeout_add(1100 if brief else 1300, self._hide_hud)

    def _hide_hud(self) -> bool:
        self._hud_timer_id = None
        if self._hud_label is not None:
            self._hud_label.hide()
        return False

    def _cancel_hud_timer(self) -> None:
        if self._hud_timer_id is not None:
            GLib.source_remove(self._hud_timer_id)
            self._hud_timer_id = None

    def _stop_pipeline(self) -> None:
        if self._pipeline is not None:
            bus = self._pipeline.get_bus()
            if bus is not None:
                if self._bus_watch_id is not None:
                    try:
                        bus.disconnect(self._bus_watch_id)
                    except Exception:
                        pass
                    self._bus_watch_id = None
                if self._has_signal_watch:
                    self._has_signal_watch = False
                    try:
                        bus.remove_signal_watch()
                    except Exception:
                        pass
            self._pipeline.set_state(Gst.State.NULL)
            self._pipeline = None

    def _clear_container(self) -> None:
        self._hud_label = None
        for child in self._container.get_children():
            self._container.remove(child)
            child.destroy()

    def _get_monitor_geo(self, x_root: int, y_root: int) -> tuple[int, int, int, int]:
        display = Gdk.Display.get_default()
        monitor = display.get_monitor_at_point(x_root, y_root) if display else None
        if monitor is not None:
            geo = monitor.get_workarea()
            return geo.x, geo.y, geo.width, geo.height
        return 0, 0, 1280, 760

    def _compute_bounds(self, x_root: int, y_root: int) -> tuple[int, int, bool]:
        gx, gy, gw, gh = self._get_monitor_geo(x_root, y_root)
        gap = 20
        left_avail = (x_root - gx) - gap - 8
        right_avail = (gx + gw - x_root) - gap - 8
        place_right = right_avail >= left_avail
        max_w = max(260, right_avail if place_right else left_avail)
        max_h = max(240, gh - 16)
        return max_w, max_h, place_right

    def _position_window(self, w: int, h: int, x_root: int, y_root: int) -> None:
        gx, gy, gw, gh = self._get_monitor_geo(x_root, y_root)
        gap = 20
        if self._place_right:
            px = x_root + gap
            if px + w > gx + gw - 6:
                px = max(gx + 6, gx + gw - w - 6)
        else:
            px = x_root - gap - w
            if px < gx + 6:
                px = gx + 6

        # Center vertically relative to cursor, clamped cleanly inside monitor workarea
        py = y_root - (h // 2)
        min_y = gy + 8
        max_y = gy + gh - h - 8
        py = max(min_y, min(py, max_y))
        self._win.move(int(px), int(py))
