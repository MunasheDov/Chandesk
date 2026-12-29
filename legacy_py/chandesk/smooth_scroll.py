"""Smooth vsync-aligned scrolling for Gtk.ScrolledWindow with OS scroll-speed detection and in-app override."""

from __future__ import annotations

from dataclasses import dataclass
import math
from pathlib import Path
import re
from typing import Callable, Optional

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Gdk, Gtk


def detect_os_scroll_multiplier() -> float:
    """Detect OS/desktop mouse-wheel scroll speed multiplier where exposed on Linux.

    On X11/Wayland, libinput and display-server scroll scaling already scale smooth
    GdkEventScroll deltas; KDE/Qt desktop settings (kcminputrc / kdeglobals) expose
    WheelScrollLines (default 3) and ScrollFactor (default 1.0) which GTK doesn't
    read automatically. Reading them ensures ChanDesk respects user OS preferences.
    """
    factor = 1.0
    try:
        kcm = Path.home() / ".config" / "kcminputrc"
        if kcm.exists():
            txt = kcm.read_text(encoding="utf-8", errors="ignore")
            m = re.search(r"^\s*ScrollFactor\s*=\s*([0-9.]+)", txt, re.MULTILINE)
            if m:
                val = float(m.group(1))
                if 0.1 <= val <= 20.0:
                    factor *= val
    except Exception:
        pass

    try:
        kde = Path.home() / ".config" / "kdeglobals"
        if kde.exists():
            txt = kde.read_text(encoding="utf-8", errors="ignore")
            m = re.search(r"^\s*WheelScrollLines\s*=\s*(\d+)", txt, re.MULTILINE)
            if m:
                lines = int(m.group(1))
                if 1 <= lines <= 30:
                    factor *= lines / 3.0
    except Exception:
        pass

    return max(0.25, min(6.0, factor))


@dataclass
class ScrollConfig:
    """Shared scroll settings for all views."""

    smooth: bool = True
    override_os: bool = False
    override_speed: float = 1.0
    os_multiplier: float = 1.0

    @property
    def effective_multiplier(self) -> float:
        if self.override_os:
            return max(0.25, min(5.0, float(self.override_speed)))
        return max(0.25, min(5.0, float(self.os_multiplier)))


class SmoothScroller:
    """Attaches smooth frame-clock scrolling to a Gtk.ScrolledWindow's vertical adjustment."""

    # Time constant (seconds) for exponential easing: responsive yet silky smooth
    _TAU_WHEEL = 0.068
    _TAU_KEY = 0.085

    def __init__(
        self,
        scrolled: Gtk.ScrolledWindow,
        get_config: Callable[[], ScrollConfig],
        on_before_scroll: Optional[Callable[[], None]] = None,
    ) -> None:
        self._scrolled = scrolled
        self._get_config = get_config
        self._on_before_scroll = on_before_scroll

        self._target_y: float = 0.0
        self._animating: bool = False
        self._tick_id: Optional[int] = None
        self._last_frame_us: int = 0
        self._tau: float = self._TAU_WHEEL

        scrolled.add_events(Gdk.EventMask.SCROLL_MASK | Gdk.EventMask.SMOOTH_SCROLL_MASK)
        # Cancel smooth animation if user clicks/drags the scrollbar manually
        vbar = scrolled.get_vscrollbar()
        if vbar is not None:
            vbar.connect("button-press-event", self._on_scrollbar_press)
        scrolled.connect("destroy", lambda *_: self.stop())

    def _vadj(self) -> Optional[Gtk.Adjustment]:
        return self._scrolled.get_vadjustment()

    def _max_y(self, vadj: Gtk.Adjustment) -> float:
        return max(0.0, float(vadj.get_upper() - vadj.get_page_size()))

    def _on_scrollbar_press(self, *_args) -> bool:
        self.stop()
        return False

    def stop(self) -> None:
        if self._tick_id is not None:
            try:
                self._scrolled.remove_tick_callback(self._tick_id)
            except Exception:
                pass
            self._tick_id = None
        self._animating = False
        self._last_frame_us = 0

    def handle_scroll_event(self, event: Gdk.EventScroll) -> bool:
        """Process a Gdk.EventScroll with smooth animation and OS/override speed scaling.

        Returns True when the event was handled.
        """
        # Let horizontal-only scrolls pass through
        dy = 0.0
        is_fine_touchpad = False
        if event.direction == Gdk.ScrollDirection.UP:
            dy = -1.0
        elif event.direction == Gdk.ScrollDirection.DOWN:
            dy = 1.0
        elif event.direction == Gdk.ScrollDirection.SMOOTH:
            ok, dx, sdy = event.get_scroll_deltas()
            if not ok:
                return False
            if abs(sdy) < 1e-5:
                # Stop event or pure horizontal scroll
                return abs(dx) < 1e-5
            dy = float(sdy)
            # Touchpads emit very small continuous deltas (e.g. 0.02 - 0.35)
            is_fine_touchpad = abs(dy) < 0.45
        else:
            return False

        vadj = self._vadj()
        if vadj is None:
            return False

        if self._on_before_scroll is not None:
            self._on_before_scroll()

        cfg = self._get_config()
        # Base step mirrors GTK's native ScrolledWindow step_increment (~page_size^(2/3))
        step = float(vadj.get_step_increment())
        if step <= 1.0:
            page = max(200.0, float(vadj.get_page_size()))
            step = max(48.0, page ** (2.0 / 3.0))

        delta_px = dy * step * cfg.effective_multiplier

        if not cfg.smooth or is_fine_touchpad:
            self.stop()
            new_y = max(0.0, min(self._max_y(vadj), float(vadj.get_value()) + delta_px))
            vadj.set_value(new_y)
            return True

        self._add_delta(delta_px, tau=self._TAU_WHEEL)
        return True

    def scroll_page(self, direction: int) -> None:
        """Scroll by ~85% of viewport height (direction: -1 for PageUp, +1 for PageDown)."""
        vadj = self._vadj()
        if vadj is None:
            return
        if self._on_before_scroll is not None:
            self._on_before_scroll()
        page = max(120.0, float(vadj.get_page_size()))
        delta_px = float(direction) * page * 0.85
        cfg = self._get_config()
        if not cfg.smooth:
            self.stop()
            vadj.set_value(max(0.0, min(self._max_y(vadj), float(vadj.get_value()) + delta_px)))
            return
        self._add_delta(delta_px, tau=self._TAU_KEY)

    def scroll_to_top(self) -> None:
        self.scroll_to(0.0)

    def scroll_to_bottom(self) -> None:
        vadj = self._vadj()
        if vadj is None:
            return
        self.scroll_to(self._max_y(vadj))

    def scroll_to(self, target_y: float, instant: bool = False) -> None:
        vadj = self._vadj()
        if vadj is None:
            return
        if self._on_before_scroll is not None:
            self._on_before_scroll()
        clamped = max(0.0, min(self._max_y(vadj), float(target_y)))
        cfg = self._get_config()
        if instant or not cfg.smooth:
            self.stop()
            vadj.set_value(clamped)
            return
        self._target_y = clamped
        self._tau = self._TAU_KEY
        self._ensure_tick()

    def _add_delta(self, delta_px: float, tau: float) -> None:
        vadj = self._vadj()
        if vadj is None:
            return
        cur = float(vadj.get_value())
        base = self._target_y if self._animating else cur
        # If direction reversed mid-flight, start fresh from current visual position
        if self._animating and ((self._target_y - cur) * delta_px < 0):
            base = cur
        self._target_y = max(0.0, min(self._max_y(vadj), base + delta_px))
        self._tau = tau
        self._ensure_tick()

    def _ensure_tick(self) -> None:
        if not self._animating:
            self._animating = True
            self._last_frame_us = 0
            if self._tick_id is None:
                self._tick_id = self._scrolled.add_tick_callback(self._on_tick)

    def _on_tick(self, _widget: Gtk.Widget, frame_clock: Gdk.FrameClock) -> bool:
        if not self._animating:
            self._tick_id = None
            return False

        vadj = self._vadj()
        if vadj is None:
            self._animating = False
            self._tick_id = None
            return False

        now_us = frame_clock.get_frame_time()
        if self._last_frame_us == 0:
            dt = 1.0 / 60.0
        else:
            dt = max(0.001, min(0.05, (now_us - self._last_frame_us) / 1_000_000.0))
        self._last_frame_us = now_us

        max_y = self._max_y(vadj)
        self._target_y = max(0.0, min(max_y, self._target_y))
        cur = float(vadj.get_value())
        diff = self._target_y - cur

        if abs(diff) < 0.6:
            vadj.set_value(self._target_y)
            self._animating = False
            self._tick_id = None
            return False

        alpha = 1.0 - math.exp(-dt / self._tau)
        nxt = cur + diff * alpha
        vadj.set_value(max(0.0, min(max_y, nxt)))
        return True
