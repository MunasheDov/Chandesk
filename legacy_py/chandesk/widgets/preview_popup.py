"""Lightweight floating popup window for classic 4chan >>post quote hover previews."""

from __future__ import annotations

import threading
from typing import Callable, List, Optional, Tuple

import cairo
import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Gdk, Gtk

from ..media import MediaManager
from ..models import Post
from ..themes import ThemePalette


class _ExactSizeBin(Gtk.Bin):
    """Container with lockable exact width so non-resizable Gtk.Window(POPUP) sizes tightly with zero empty space."""

    def __init__(self, max_width: int = 860) -> None:
        super().__init__()
        self._max_width = max(260, int(max_width))
        self._locked_width: Optional[int] = None

    def set_max_width(self, max_width: int) -> None:
        self._max_width = max(260, int(max_width))

    def set_locked_width(self, width: Optional[int]) -> None:
        self._locked_width = max(240, int(width)) if width is not None else None
        self.queue_resize()

    def do_get_request_mode(self) -> Gtk.SizeRequestMode:
        return Gtk.SizeRequestMode.HEIGHT_FOR_WIDTH

    def do_get_preferred_width(self) -> tuple[int, int]:
        if self._locked_width is not None:
            return (self._locked_width, self._locked_width)
        child = self.get_child()
        if child is None or not child.get_visible():
            return (260, 260)
        c_min, c_nat = child.get_preferred_width()
        cap = self._max_width
        w = max(min(c_min, cap), min(c_nat, cap))
        return (min(c_min, cap), w)

    def do_get_preferred_height_for_width(self, width: int) -> tuple[int, int]:
        child = self.get_child()
        if child is None or not child.get_visible():
            return (40, 40)
        eff_w = self._locked_width if self._locked_width is not None else max(120, min(width, self._max_width))
        return child.get_preferred_height_for_width(eff_w)

    def do_get_preferred_height(self) -> tuple[int, int]:
        if self._locked_width is not None:
            return self.do_get_preferred_height_for_width(self._locked_width)
        _, nat_w = self.do_get_preferred_width()
        return self.do_get_preferred_height_for_width(nat_w)

    def do_size_allocate(self, allocation: Gdk.Rectangle) -> None:
        self.set_allocation(allocation)
        child = self.get_child()
        if child is not None and child.get_visible():
            child.size_allocate(allocation)


class QuotePreviewPopup:
    """Single reusable mouse-pass-through Gtk.WindowType.POPUP for classic >>post quote previews."""

    def __init__(self, media: MediaManager, theme: ThemePalette, zoom: float = 1.0) -> None:
        self._media = media
        self._theme = theme
        self._zoom = max(0.5, min(2.5, float(zoom)))
        self._current_key: Optional[Tuple[int, Optional[int]]] = None
        self._cancel_event: Optional[threading.Event] = None
        self._last_x: int = 0
        self._last_y: int = 0

        self._win = Gtk.Window(type=Gtk.WindowType.POPUP)
        self._win.set_decorated(False)
        self._win.set_resizable(False)
        self._win.set_skip_taskbar_hint(True)
        self._win.set_skip_pager_hint(True)
        self._win.set_type_hint(Gdk.WindowTypeHint.TOOLTIP)
        self._win.set_accept_focus(False)
        self._win.set_can_focus(False)
        self._win.get_style_context().add_class("chan-post-preview")
        self._win.connect("realize", self._apply_passthrough)
        self._win.connect("map", self._apply_passthrough)
        self._win.connect("size-allocate", self._on_size_allocate)

        self._bin = _ExactSizeBin(max_width=860)
        self._container = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
        self._container.set_margin_top(6)
        self._container.set_margin_bottom(8)
        self._container.set_margin_start(10)
        self._container.set_margin_end(10)
        self._bin.add(self._container)
        self._win.add(self._bin)

    @staticmethod
    def _apply_passthrough(win: Gtk.Window, *_args) -> None:
        gdk_win = win.get_window()
        if gdk_win is not None:
            try:
                gdk_win.input_shape_combine_region(cairo.Region(), 0, 0)
            except Exception:
                pass

    def _on_size_allocate(self, win: Gtk.Window, _alloc) -> None:
        self._apply_passthrough(win)

    def apply_theme(self, theme: ThemePalette) -> None:
        self._theme = theme

    def apply_zoom(self, zoom: float) -> None:
        self._zoom = max(0.5, min(2.5, float(zoom)))
        self.hide()

    def show_post(
        self,
        post: Optional[Post],
        target_no: int,
        op_no: int,
        backlinks: List[int],
        x_root: float,
        y_root: float,
        post_widget_factory: Callable[..., Gtk.Widget],
        origin_no: Optional[int] = None,
    ) -> None:
        key = (target_no, origin_no)
        # Keep the open hovercard rock-steady while hovering the same link (no jitter/re-layout on 1px motion)
        if self._current_key == key and self._win.get_visible():
            return

        self._last_x = int(x_root)
        self._last_y = int(y_root)

        self._clear_child()
        if self._cancel_event is not None:
            self._cancel_event.set()
        self._current_key = key
        self._cancel_event = threading.Event()
        self._bin.set_locked_width(None)

        if post is None:
            lbl = Gtk.Label(label=f">>{target_no} — Post not found in this thread")
            lbl.get_style_context().add_class("chan-post-meta")
            lbl.set_xalign(0.0)
            lbl.set_can_focus(False)
            self._container.pack_start(lbl, False, False, 4)
        else:
            pw = post_widget_factory(
                post=post,
                op_no=op_no,
                backlinks=backlinks,
                media=self._media,
                theme=self._theme,
                cancel_event=self._cancel_event,
                zoom=self._zoom,
                is_preview=True,
                origin_no=origin_no,
                on_preview_resized=self._reposition_current,
            )
            self._container.pack_start(pw, False, False, 0)

        self._bin.show_all()
        self._layout_and_position(self._last_x, self._last_y)
        self._win.show()
        self._apply_passthrough(self._win)

    def hide(self) -> None:
        if self._current_key is not None:
            self._current_key = None
            if self._cancel_event is not None:
                self._cancel_event.set()
                self._cancel_event = None
            self._bin.set_locked_width(None)
            self._win.hide()

    def destroy(self) -> None:
        self.hide()
        self._clear_child()
        self._win.destroy()

    def _clear_child(self) -> None:
        for child in self._container.get_children():
            self._container.remove(child)
            child.destroy()

    def _reposition_current(self) -> None:
        if self._current_key is not None and self._win.get_visible():
            self._layout_and_position(self._last_x, self._last_y)

    @staticmethod
    def _monitor_geo(x_root: int, y_root: int) -> tuple[int, int, int, int]:
        display = Gdk.Display.get_default()
        monitor = display.get_monitor_at_point(x_root, y_root) if display else None
        if monitor is not None:
            geo = monitor.get_workarea()
            return geo.x, geo.y, geo.width, geo.height
        return 0, 0, 1280, 760

    def _chrome_extra(self) -> tuple[int, int]:
        """Compute exact horizontal and vertical CSS border+padding on the popup window."""
        ctx = self._win.get_style_context()
        state = ctx.get_state()
        pad = ctx.get_padding(state)
        bdr = ctx.get_border(state)
        extra_w = pad.left + pad.right + bdr.left + bdr.right
        extra_h = pad.top + pad.bottom + bdr.top + bdr.bottom
        return extra_w, extra_h

    def _measure_for_cap(self, cap_w: int) -> tuple[int, int, int]:
        """Measure exact (win_w, win_h, inner_w) for a given max outer window width."""
        extra_w, extra_h = self._chrome_extra()
        inner_cap = max(240, cap_w - extra_w)
        self._bin.set_locked_width(None)
        self._bin.set_max_width(inner_cap)
        c_min, c_nat = self._container.get_preferred_width()
        inner_w = max(240, min(max(c_min, c_nat), inner_cap))
        _, inner_h = self._container.get_preferred_height_for_width(inner_w)
        win_w = inner_w + extra_w
        win_h = max(44, inner_h + extra_h)
        return int(win_w), int(win_h), int(inner_w)

    def _layout_and_position(self, x_root: int, y_root: int) -> None:
        gx, gy, gw, gh = self._monitor_geo(x_root, y_root)
        margin = 10
        max_full_w = max(320, min(int(round(900 * min(self._zoom, 1.35))), gw - margin * 2))

        w, h, inner_w = self._measure_for_cap(max_full_w)

        space_above = (y_root - gy) - margin - 16
        space_below = (gy + gh - y_root) - margin - 20

        if h <= space_above or h <= space_below:
            # Place above or below cursor (never overlaps cursor, never clipped horizontally)
            if h <= space_above and (space_above >= space_below or h > space_below):
                py = y_root - h - 16
            else:
                py = y_root + 20
            px = x_root - 24
            px = max(gx + margin, min(px, gx + gw - w - margin))
            py = max(gy + margin, min(py, gy + gh - h - margin))
        else:
            # Genuinely tall post: prefer side placement ONLY if there's comfortable width (avoid skinny columns!)
            right_avail = (gx + gw - x_root) - margin - 20
            left_avail = (x_root - gx) - margin - 20
            min_comfortable_side = min(560, int(gw * 0.48))
            best_side = max(right_avail, left_avail)

            if best_side >= min_comfortable_side:
                side_cap = min(max_full_w, best_side)
                w, h, inner_w = self._measure_for_cap(side_cap)
                if right_avail >= left_avail:
                    px = min(x_root + 20, gx + gw - w - margin)
                else:
                    px = max(gx + margin, x_root - w - 20)
            else:
                # Keep full comfortable width rather than squeezing skinny; popup is mouse-pass-through
                px = max(gx + margin, min(x_root - (w // 2), gx + gw - w - margin))

            px = max(gx + margin, min(px, gx + gw - w - margin))
            py = max(gy + margin, min(y_root - (h // 2), gy + gh - h - margin))

        # Lock exact inner width so GTK never inflates height from min_width!
        self._bin.set_locked_width(inner_w)
        self._win.resize(int(w), int(min(h, gh - margin * 2)))
        self._win.move(int(px), int(py))
