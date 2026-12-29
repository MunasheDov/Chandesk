"""Async media loader (bounded thumbnail RAM LRU) and lightweight inline GStreamer WebM/MP4 player."""

from __future__ import annotations

from collections import OrderedDict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import threading
import time
from typing import Callable, Optional, Tuple

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
gi.require_version("GdkPixbuf", "2.0")
gi.require_version("Gst", "1.0")
from gi.repository import Gdk, GdkPixbuf, GLib, Gst, Gtk

from .api import FourChanAPI


_gst_initialized = False


def ensure_gst_init() -> None:
    global _gst_initialized
    if not _gst_initialized:
        Gst.init(None)
        _gst_initialized = True


class MediaManager:
    """Loads thumbnails (with small RAM LRU), full images/GIFs, and cached video files off the UI thread."""

    def __init__(self, api: FourChanAPI, max_thumb_ram_items: int = 180) -> None:
        self.api = api
        self._max_thumb_ram_items = max_thumb_ram_items
        self._volume = 0.5
        self._thumb_lock = threading.Lock()
        self._thumb_lru: OrderedDict[Tuple[str, int, int], GdkPixbuf.Pixbuf] = OrderedDict()

        # Small bounded pools keep thread & memory overhead minimal
        self._thumb_pool = ThreadPoolExecutor(max_workers=6, thread_name_prefix="thumb")
        self._media_pool = ThreadPoolExecutor(max_workers=3, thread_name_prefix="media")

    def shutdown(self) -> None:
        self._thumb_pool.shutdown(wait=False, cancel_futures=True)
        self._media_pool.shutdown(wait=False, cancel_futures=True)
        with self._thumb_lock:
            self._thumb_lru.clear()

    def clear_ram_cache(self) -> None:
        with self._thumb_lock:
            self._thumb_lru.clear()

    def get_cached_thumbnail_sync(
        self,
        url: str,
        max_w: int,
        max_h: int,
    ) -> Optional[GdkPixbuf.Pixbuf]:
        """Return thumbnail immediately if in RAM LRU or already downloaded to disk cache."""
        key = (url, max_w, max_h)
        with self._thumb_lock:
            cached = self._thumb_lru.get(key)
            if cached is not None:
                self._thumb_lru.move_to_end(key)
                return cached
        try:
            path = self.api.get_media_cache_path(url, category="thumb")
            if path.exists() and path.stat().st_size > 0:
                pixbuf = self._decode_scaled(path, max_w, max_h)
                if pixbuf is not None:
                    with self._thumb_lock:
                        self._thumb_lru[key] = pixbuf
                        self._thumb_lru.move_to_end(key)
                        while len(self._thumb_lru) > self._max_thumb_ram_items:
                            self._thumb_lru.popitem(last=False)
                return pixbuf
        except Exception:
            pass
        return None

    def load_thumbnail(
        self,
        url: str,
        max_w: int,
        max_h: int,
        on_done: Callable[[Optional[GdkPixbuf.Pixbuf]], None],
        cancel_event: Optional[threading.Event] = None,
    ) -> None:
        key = (url, max_w, max_h)
        with self._thumb_lock:
            cached = self._thumb_lru.get(key)
            if cached is not None:
                self._thumb_lru.move_to_end(key)
                on_done(cached)
                return

        def worker() -> None:
            if cancel_event is not None and cancel_event.is_set():
                return
            pixbuf = None
            try:
                path = self.api.download_media(url, category="thumb", cancel_event=cancel_event)
                if path is None or (cancel_event is not None and cancel_event.is_set()):
                    return
                pixbuf = self._decode_scaled(path, max_w, max_h)
                if pixbuf is not None:
                    with self._thumb_lock:
                        self._thumb_lru[key] = pixbuf
                        self._thumb_lru.move_to_end(key)
                        while len(self._thumb_lru) > self._max_thumb_ram_items:
                            self._thumb_lru.popitem(last=False)
            except Exception:
                pixbuf = None

            if cancel_event is None or not cancel_event.is_set():
                GLib.idle_add(self._deliver, on_done, pixbuf, cancel_event)

        self._thumb_pool.submit(worker)

    def load_full_image(
        self,
        url: str,
        max_w: int,
        max_h: int,
        is_gif: bool,
        on_done: Callable[[Optional[object], Optional[Path], Optional[str]], None],
        cancel_event: Optional[threading.Event] = None,
    ) -> None:
        """Load full image (GdkPixbuf or GdkPixbufAnimation for GIF). Never cached in RAM."""

        def worker() -> None:
            if cancel_event is not None and cancel_event.is_set():
                return
            try:
                path = self.api.download_media(url, category="media", cancel_event=cancel_event)
                if path is None or (cancel_event is not None and cancel_event.is_set()):
                    return
                if is_gif:
                    anim = GdkPixbuf.PixbufAnimation.new_from_file(str(path))
                    if anim.is_static_image():
                        obj = self._decode_scaled(path, max_w, max_h)
                    else:
                        obj = anim
                else:
                    obj = self._decode_scaled(path, max_w, max_h)
                err = None
            except Exception as e:
                obj = None
                path = None
                err = str(e)

            if cancel_event is None or not cancel_event.is_set():
                GLib.idle_add(self._deliver_3, on_done, obj, path, err, cancel_event)

        self._media_pool.submit(worker)

    def load_video_file(
        self,
        url: str,
        on_done: Callable[[Optional[Path], Optional[str]], None],
        cancel_event: Optional[threading.Event] = None,
    ) -> None:
        """Download WebM/MP4 to disk cache for instant inline GStreamer playback & looping."""

        def worker() -> None:
            if cancel_event is not None and cancel_event.is_set():
                return
            try:
                path = self.api.download_media(url, category="media", cancel_event=cancel_event)
                err = None
            except Exception as e:
                path = None
                err = str(e)
            if cancel_event is None or not cancel_event.is_set():
                GLib.idle_add(self._deliver_2, on_done, path, err, cancel_event)

        self._media_pool.submit(worker)

    @staticmethod
    def _decode_scaled(path: Path, max_w: int, max_h: int) -> Optional[GdkPixbuf.Pixbuf]:
        info = GdkPixbuf.Pixbuf.get_file_info(str(path))
        fmt, orig_w, orig_h = info[0], info[1], info[2]
        if fmt is None or orig_w <= 0 or orig_h <= 0:
            return GdkPixbuf.Pixbuf.new_from_file(str(path))
        if orig_w <= max_w and orig_h <= max_h:
            return GdkPixbuf.Pixbuf.new_from_file(str(path))
        scale = min(max_w / orig_w, max_h / orig_h)
        target_w = max(1, int(orig_w * scale))
        target_h = max(1, int(orig_h * scale))
        return GdkPixbuf.Pixbuf.new_from_file_at_scale(str(path), target_w, target_h, True)

    @staticmethod
    def _deliver(cb, arg, cancel_event) -> bool:
        if cancel_event is None or not cancel_event.is_set():
            cb(arg)
        return False

    @staticmethod
    def _deliver_2(cb, a, b, cancel_event) -> bool:
        if cancel_event is None or not cancel_event.is_set():
            cb(a, b)
        return False

    @staticmethod
    def _deliver_3(cb, a, b, c, cancel_event) -> bool:
        if cancel_event is None or not cancel_event.is_set():
            cb(a, b, c)
        return False


class InlineVideoPlayer(Gtk.Box):
    """Lightweight inline GStreamer (playbin + gtksink) WebM/MP4 player with loop, seek, mute, collapse."""

    def __init__(
        self,
        file_path: Path,
        natural_w: int,
        natural_h: int,
        max_w: int = 760,
        max_h: int = 560,
        volume: float = 0.5,
        on_volume_change: Optional[Callable[[float], None]] = None,
        on_close: Optional[Callable[[], None]] = None,
    ) -> None:
        super().__init__(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        ensure_gst_init()

        self._on_close = on_close
        self._on_volume_change = on_volume_change
        self._volume = max(0.0, min(1.0, float(volume)))
        self._loop = True
        self._playing = False
        self._muted = self._volume <= 0.001
        self._seeking = False
        self._last_seek_monotonic = 0.0
        self._seek_grace_until = 0.0
        self._pending_seek_timer: Optional[int] = None
        self._pending_seek_val: Optional[float] = None
        self._duration_ns = 0
        self._timer_id: Optional[int] = None
        self._bus_watch_id: Optional[int] = None
        self._has_signal_watch = False
        self._pipeline: Optional[Gst.Element] = None
        self._autoplay_done = False

        # Compute display dimensions preserving aspect ratio
        w = natural_w if natural_w > 0 else 640
        h = natural_h if natural_h > 0 else 360
        scale = min(1.0, max_w / w, max_h / h)
        disp_w = max(240, int(w * scale))
        disp_h = max(160, int(h * scale))

        sink = Gst.ElementFactory.make("gtksink", None)
        playbin = Gst.ElementFactory.make("playbin", None)
        if sink is None or playbin is None:
            err_lbl = Gtk.Label(label="GStreamer gtksink/playbin unavailable.")
            self.pack_start(err_lbl, False, False, 6)
            return

        sink.set_property("force-aspect-ratio", True)
        playbin.set_property("video-sink", sink)
        playbin.set_property("uri", file_path.resolve().as_uri())
        playbin.set_property("volume", self._volume)
        playbin.set_property("mute", self._muted)
        self._pipeline = playbin

        video_widget = sink.props.widget
        video_widget.set_size_request(disp_w, disp_h)
        video_widget.set_halign(Gtk.Align.START)

        video_frame = Gtk.EventBox()
        # Capture clicks & scroll above gtksink's drawing area so clicking video ALWAYS collapses it
        video_frame.set_above_child(True)
        video_frame.add_events(
            Gdk.EventMask.BUTTON_PRESS_MASK
            | Gdk.EventMask.SCROLL_MASK
            | Gdk.EventMask.SMOOTH_SCROLL_MASK
        )
        video_frame.add(video_widget)
        video_frame.connect("button-press-event", self._on_video_click)
        video_frame.connect("scroll-event", self._on_video_scroll)
        video_frame.connect("realize", self._on_video_realize)
        self.pack_start(video_frame, False, False, 0)

        # Compact classic control bar
        ctrl = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=4)
        ctrl.get_style_context().add_class("chan-video-controls")
        ctrl.set_size_request(disp_w, -1)
        ctrl.set_halign(Gtk.Align.START)

        self._play_btn = Gtk.Button(label="⏸")
        self._play_btn.get_style_context().add_class("chan-btn")
        self._play_btn.set_tooltip_text("Play / Pause")
        self._play_btn.connect("clicked", lambda *_: self.toggle_play())
        ctrl.pack_start(self._play_btn, False, False, 0)

        self._scale = Gtk.Scale.new_with_range(Gtk.Orientation.HORIZONTAL, 0.0, 1.0, 0.01)
        self._scale.set_draw_value(False)
        self._scale.set_hexpand(True)
        self._scale.add_events(
            Gdk.EventMask.BUTTON_PRESS_MASK
            | Gdk.EventMask.BUTTON_RELEASE_MASK
            | Gdk.EventMask.POINTER_MOTION_MASK
        )
        self._scale.connect("button-press-event", self._on_scale_press)
        self._scale.connect("motion-notify-event", self._on_scale_motion)
        self._scale.connect("button-release-event", self._on_scale_release)
        self._scale_handler = self._scale.connect("change-value", self._on_seek)
        ctrl.pack_start(self._scale, True, True, 2)

        self._time_lbl = Gtk.Label(label="0:00 / 0:00")
        self._time_lbl.get_style_context().add_class("chan-chrome-meta")
        ctrl.pack_start(self._time_lbl, False, False, 4)

        self._mute_btn = Gtk.ToggleButton(label=self._vol_label())
        self._mute_btn.get_style_context().add_class("chan-btn")
        self._mute_btn.set_active(self._muted)
        self._mute_btn.set_tooltip_text("Mute / Unmute (scroll wheel on video adjusts volume)")
        self._mute_btn.connect("toggled", self._on_mute_toggled)
        ctrl.pack_start(self._mute_btn, False, False, 0)

        self._loop_btn = Gtk.ToggleButton(label="↻")
        self._loop_btn.get_style_context().add_class("chan-btn")
        self._loop_btn.set_active(True)
        self._loop_btn.set_tooltip_text("Loop video")
        self._loop_btn.connect("toggled", self._on_loop_toggled)
        ctrl.pack_start(self._loop_btn, False, False, 0)

        close_btn = Gtk.Button(label="×")
        close_btn.get_style_context().add_class("chan-btn")
        close_btn.set_tooltip_text("Collapse video")
        close_btn.connect("clicked", lambda *_: self._trigger_close())
        ctrl.pack_start(close_btn, False, False, 0)

        self.pack_start(ctrl, False, False, 0)

        bus = playbin.get_bus()
        bus.add_signal_watch()
        self._has_signal_watch = True
        self._bus_watch_id = bus.connect("message", self._on_bus_message)
        self.connect("map", self._on_map)
        self.connect("destroy", self._on_destroy)

    def _on_map(self, *_args) -> None:
        if not self._autoplay_done and self._pipeline is not None:
            self._autoplay_done = True
            self.play()

    def play(self) -> None:
        if self._pipeline is None:
            return
        self._pipeline.set_state(Gst.State.PLAYING)
        self._playing = True
        self._play_btn.set_label("⏸")
        if self._timer_id is None:
            self._timer_id = GLib.timeout_add(250, self._update_position)

    def pause(self) -> None:
        if self._pipeline is None:
            return
        self._pipeline.set_state(Gst.State.PAUSED)
        self._playing = False
        self._play_btn.set_label("▶")

    def toggle_play(self) -> None:
        if self._playing:
            self.pause()
        else:
            self.play()

    def stop(self) -> None:
        if self._pending_seek_timer is not None:
            GLib.source_remove(self._pending_seek_timer)
            self._pending_seek_timer = None
        if self._timer_id is not None:
            GLib.source_remove(self._timer_id)
            self._timer_id = None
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
        self._playing = False

    def _on_destroy(self, *_args) -> None:
        self.stop()

    @staticmethod
    def _on_video_realize(widget: Gtk.Widget) -> None:
        win = widget.get_window()
        if win is not None:
            win.set_cursor(Gdk.Cursor.new_from_name(win.get_display(), "pointer"))

    def _trigger_close(self) -> None:
        self.stop()
        if self._on_close is not None:
            self._on_close()

    def _on_video_click(self, _widget, event: Gdk.EventButton) -> bool:
        if event.button in (1, 2):
            self._trigger_close()
            return True
        return False

    def _vol_label(self) -> str:
        pct = int(round(self._volume * 100))
        if self._muted or pct == 0:
            return "🔇 0%"
        return f"🔊 {pct}%"

    def _on_video_scroll(self, _widget, event: Gdk.EventScroll) -> bool:
        if event.state & Gdk.ModifierType.CONTROL_MASK:
            return False
        if self._pipeline is None:
            return False
        try:
            n_audio = int(self._pipeline.get_property("n-audio") or 0)
        except Exception:
            n_audio = 0
        if n_audio <= 0:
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

        self._volume = round(max(0.0, min(1.0, self._volume + delta)), 2)
        self._muted = self._volume <= 0.001
        self._pipeline.set_property("volume", self._volume)
        self._pipeline.set_property("mute", self._muted)
        self._mute_btn.set_label(self._vol_label())
        if self._on_volume_change is not None:
            self._on_volume_change(self._volume)
        return True

    def _on_mute_toggled(self, btn: Gtk.ToggleButton) -> None:
        self._muted = btn.get_active()
        btn.set_label(self._vol_label())
        if self._pipeline is not None:
            self._pipeline.set_property("mute", self._muted)

    def _on_loop_toggled(self, btn: Gtk.ToggleButton) -> None:
        self._loop = btn.get_active()

    def _ensure_duration(self) -> float:
        if self._duration_ns <= 0 and self._pipeline is not None:
            ok_dur, dur = self._pipeline.query_duration(Gst.Format.TIME)
            if ok_dur and dur > 0:
                self._duration_ns = dur
                self._scale.set_range(0.0, max(0.1, dur / Gst.SECOND))
        return (self._duration_ns / Gst.SECOND) if self._duration_ns > 0 else 0.0

    def _scale_value_from_x(self, x: float) -> float:
        dur_s = self._ensure_duration()
        if dur_s <= 0.0:
            return 0.0
        rect = self._scale.get_range_rect()
        if rect.width > 4:
            frac = (float(x) - rect.x) / float(rect.width)
        else:
            alloc = self._scale.get_allocation()
            frac = float(x) / float(max(1, alloc.width))
        return max(0.0, min(dur_s, frac * dur_s))

    def _set_scale_ui(self, seconds: float) -> None:
        dur_s = self._ensure_duration()
        clamped = max(0.0, min(dur_s, seconds)) if dur_s > 0 else 0.0
        self._scale.handler_block(self._scale_handler)
        self._scale.set_value(clamped)
        self._scale.handler_unblock(self._scale_handler)
        if dur_s > 0:
            self._time_lbl.set_text(f"{self._fmt_time(clamped)} / {self._fmt_time(dur_s)}")

    def _perform_seek(self, value_sec: float, accurate: bool = True) -> None:
        if self._pipeline is None:
            return
        dur_s = self._ensure_duration()
        if self._duration_ns <= 0 or dur_s <= 0:
            return
        target_ns = max(0, min(self._duration_ns, int(value_sec * Gst.SECOND)))
        self._last_seek_monotonic = time.monotonic()
        # Short clips (<= 60s) often have very few keyframes; use ACCURATE even while dragging
        use_accurate = accurate or (dur_s <= 60.0)
        flags = Gst.SeekFlags.FLUSH | (Gst.SeekFlags.ACCURATE if use_accurate else Gst.SeekFlags.KEY_UNIT)
        ok = self._pipeline.seek_simple(Gst.Format.TIME, flags, target_ns)
        if not ok and use_accurate:
            self._pipeline.seek_simple(
                Gst.Format.TIME,
                Gst.SeekFlags.FLUSH | Gst.SeekFlags.KEY_UNIT,
                target_ns,
            )

    def _schedule_throttled_seek(self, value_sec: float) -> None:
        self._pending_seek_val = value_sec
        elapsed = time.monotonic() - self._last_seek_monotonic
        if elapsed >= 0.065:
            if self._pending_seek_timer is not None:
                GLib.source_remove(self._pending_seek_timer)
                self._pending_seek_timer = None
            self._perform_seek(value_sec, accurate=False)
            self._pending_seek_val = None
        elif self._pending_seek_timer is None:
            delay_ms = max(15, int((0.065 - elapsed) * 1000))
            self._pending_seek_timer = GLib.timeout_add(delay_ms, self._flush_pending_seek)

    def _flush_pending_seek(self) -> bool:
        self._pending_seek_timer = None
        if self._pending_seek_val is not None:
            val = self._pending_seek_val
            self._pending_seek_val = None
            self._perform_seek(val, accurate=False)
        return False

    def _on_scale_press(self, _scale: Gtk.Scale, event: Gdk.EventButton) -> bool:
        if event.button != 1:
            return False
        self._seeking = True
        val = self._scale_value_from_x(event.x)
        self._set_scale_ui(val)
        self._schedule_throttled_seek(val)
        return True

    def _on_scale_motion(self, _scale: Gtk.Scale, event: Gdk.EventMotion) -> bool:
        if not self._seeking:
            return False
        val = self._scale_value_from_x(event.x)
        self._set_scale_ui(val)
        self._schedule_throttled_seek(val)
        return True

    def _on_scale_release(self, _scale: Gtk.Scale, event: Gdk.EventButton) -> bool:
        if event.button != 1 or not self._seeking:
            return False
        val = self._scale_value_from_x(event.x)
        self._seeking = False
        if self._pending_seek_timer is not None:
            GLib.source_remove(self._pending_seek_timer)
            self._pending_seek_timer = None
        self._pending_seek_val = None
        self._set_scale_ui(val)
        self._seek_grace_until = time.monotonic() + 0.35
        self._perform_seek(val, accurate=True)
        return True

    def _on_seek(self, _scale, _scroll_type, value: float) -> bool:
        if self._seeking:
            return False
        self._set_scale_ui(value)
        self._seek_grace_until = time.monotonic() + 0.35
        self._perform_seek(value, accurate=True)
        return False

    def _on_bus_message(self, _bus, message: Gst.Message) -> None:
        if self._pipeline is None:
            return
        t = message.type
        if t == Gst.MessageType.EOS:
            if self._loop:
                self._pipeline.seek_simple(
                    Gst.Format.TIME,
                    Gst.SeekFlags.FLUSH | Gst.SeekFlags.KEY_UNIT,
                    0,
                )
            else:
                self.pause()
                self._pipeline.seek_simple(
                    Gst.Format.TIME,
                    Gst.SeekFlags.FLUSH | Gst.SeekFlags.KEY_UNIT,
                    0,
                )
        elif t == Gst.MessageType.ERROR:
            self.pause()

    def _update_position(self) -> bool:
        if self._pipeline is None:
            self._timer_id = None
            return False
        dur_s = self._ensure_duration()
        if dur_s > 0 and not self._seeking and time.monotonic() >= self._seek_grace_until:
            ok_pos, pos = self._pipeline.query_position(Gst.Format.TIME)
            cur_s = (pos / Gst.SECOND) if ok_pos and pos >= 0 else 0.0
            self._set_scale_ui(cur_s)
        return True

    @staticmethod
    def _fmt_time(seconds: float) -> str:
        s = max(0, int(seconds))
        return f"{s // 60}:{s % 60:02d}"
