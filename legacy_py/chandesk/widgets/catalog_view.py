"""Classic 4chan board Catalog view (borderless Tomorrow/4chanX look) with zoom, hover media preview, search, and sort."""

from __future__ import annotations

import html
import threading
from typing import Callable, List, Optional

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
gi.require_version("GdkPixbuf", "2.0")
from gi.repository import Gdk, GdkPixbuf, GLib, Gtk, Pango

from ..api import FourChanAPI
from ..media import MediaManager
from ..models import Board, Post
from ..parser import strip_html_excerpt
from ..smooth_scroll import ScrollConfig, SmoothScroller


SORT_OPTIONS = [
    ("bump", "Bump order"),
    ("last_reply", "Last reply"),
    ("replies", "Reply count"),
    ("images", "Image count"),
    ("creation", "Creation date"),
]


def _catalog_teaser_text(com_html: str, max_chars: int = 340) -> str:
    """Flatten line breaks to spaces like native 4chan catalog so teaser lines pack densely."""
    text = strip_html_excerpt(com_html, max_chars=max_chars + 40)
    if not text:
        return ""
    flat = " ".join(text.split())
    if len(flat) > max_chars:
        return flat[: max_chars - 1].rstrip() + "…"
    return flat


class CatalogCard(Gtk.EventBox):
    """Borderless classic 4chan catalog item matching the native 4chan catalog grid."""

    def __init__(
        self,
        post: Post,
        media: MediaManager,
        cancel_event: threading.Event,
        zoom: float,
        on_open_thread: Callable[[str, int, str, bool], None],
        on_media_hover: Optional[Callable[[Post, float, float], None]] = None,
        on_media_leave: Optional[Callable[[], None]] = None,
    ) -> None:
        super().__init__()
        self.post = post
        self._on_open_thread = on_open_thread
        self._on_media_hover = on_media_hover
        self._on_media_leave = on_media_leave

        z = max(0.5, min(2.5, float(zoom)))
        card_w = max(110, int(195 * z))
        thumb_max = max(80, int(185 * z))
        card_h = max(180, int(336 * z))

        self.set_valign(Gtk.Align.START)
        self.set_halign(Gtk.Align.CENTER)
        self.set_hexpand(False)
        self.set_size_request(card_w, card_h)

        card = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=max(2, int(4 * z)))
        card.get_style_context().add_class("chan-catalog-card")
        card.set_valign(Gtk.Align.START)
        card.set_halign(Gtk.Align.CENTER)
        card.set_hexpand(False)

        # Thumbnail aligned to top of cell, preserving natural aspect ratio
        est_h = 0
        if post.has_media:
            overlay = Gtk.Overlay()
            overlay.set_halign(Gtk.Align.CENTER)
            overlay.set_valign(Gtk.Align.START)

            self._img = Gtk.Image()
            self._img.set_halign(Gtk.Align.CENTER)
            self._img.set_valign(Gtk.Align.START)
            self._img.get_style_context().add_class("chan-catalog-thumb")

            # Reserve scaled dimensions to avoid layout jitter while loading
            nat_w = post.tn_w or post.w or thumb_max
            nat_h = post.tn_h or post.h or int(thumb_max * 0.75)
            scale = min(1.0, thumb_max / max(1, nat_w), thumb_max / max(1, nat_h))
            est_w = max(40, int(nat_w * scale))
            est_h = max(40, int(nat_h * scale))
            self._img.set_size_request(est_w, est_h)

            overlay.add(self._img)

            # Media type badge (top-left)
            if post.is_video or post.is_gif:
                badge_lbl = Gtk.Label(label=post.ext.lstrip(".").upper())
                badge_lbl.get_style_context().add_class("chan-badge-video")
                badge_lbl.set_halign(Gtk.Align.START)
                badge_lbl.set_valign(Gtk.Align.START)
                badge_lbl.set_margin_top(3)
                badge_lbl.set_margin_start(3)
                overlay.add_overlay(badge_lbl)

            # Sticky / Closed corner icons (top-right, like classic 4chan catalog)
            if post.sticky or post.closed:
                flags_box = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=2)
                flags_box.set_halign(Gtk.Align.END)
                flags_box.set_valign(Gtk.Align.START)
                flags_box.set_margin_top(3)
                flags_box.set_margin_end(3)
                if post.sticky:
                    pin = Gtk.Label(label="📌")
                    pin.get_style_context().add_class("chan-badge-pin")
                    flags_box.pack_start(pin, False, False, 0)
                if post.closed:
                    lock = Gtk.Label(label="🔒")
                    lock.get_style_context().add_class("chan-badge-pin")
                    flags_box.pack_start(lock, False, False, 0)
                overlay.add_overlay(flags_box)

            thumb_eb = Gtk.EventBox()
            thumb_eb.set_visible_window(False)
            thumb_eb.set_halign(Gtk.Align.CENTER)
            thumb_eb.set_valign(Gtk.Align.START)
            thumb_eb.add_events(
                Gdk.EventMask.ENTER_NOTIFY_MASK
                | Gdk.EventMask.LEAVE_NOTIFY_MASK
                | Gdk.EventMask.POINTER_MOTION_MASK
            )
            thumb_eb.add(overlay)
            thumb_eb.connect("enter-notify-event", self._on_thumb_enter)
            thumb_eb.connect("motion-notify-event", self._on_thumb_motion)
            thumb_eb.connect("leave-notify-event", self._on_thumb_leave)
            card.pack_start(thumb_eb, False, False, 0)

            if post.thumb_url:
                media.load_thumbnail(
                    post.thumb_url,
                    thumb_max,
                    thumb_max,
                    self._on_thumb_loaded,
                    cancel_event=cancel_event,
                )
        else:
            self._img = None

        # Stats line directly beneath thumbnail: R: 288 / I: 47
        stats_lbl = Gtk.Label(label=f"R: {post.replies} / I: {post.images}")
        stats_lbl.get_style_context().add_class("chan-catalog-stats")
        stats_lbl.set_halign(Gtk.Align.CENTER)
        card.pack_start(stats_lbl, False, False, 0)

        # Inline bold Subject + dense centered teaser text (matching native 4chan catalog)
        excerpt = _catalog_teaser_text(post.com, max_chars=360)
        parts: List[str] = []
        if post.sub:
            sub_esc = html.escape(post.sub)
            parts.append(f"<b>{sub_esc}:</b>" if excerpt else f"<b>{sub_esc}</b>")
        if excerpt:
            parts.append(html.escape(excerpt))

        if parts:
            avail_text_h = max(48.0, card_h - est_h - 30.0 * z)
            max_lines = max(4, min(14, int(avail_text_h / (16.5 * z))))
            teaser_lbl = Gtk.Label()
            teaser_lbl.set_markup(" ".join(parts))
            teaser_lbl.get_style_context().add_class("chan-catalog-teaser")
            teaser_lbl.set_line_wrap(True)
            teaser_lbl.set_line_wrap_mode(Pango.WrapMode.WORD_CHAR)
            teaser_lbl.set_lines(max_lines)
            teaser_lbl.set_ellipsize(Pango.EllipsizeMode.END)
            teaser_lbl.set_justify(Gtk.Justification.CENTER)
            teaser_lbl.set_halign(Gtk.Align.CENTER)
            teaser_lbl.set_valign(Gtk.Align.START)
            teaser_lbl.set_hexpand(False)
            teaser_lbl.set_width_chars(24)
            teaser_lbl.set_max_width_chars(24)
            card.pack_start(teaser_lbl, False, False, 0)

        self.add(card)
        self.connect("button-press-event", self._on_click)
        self.connect("realize", self._on_realize)

    @staticmethod
    def _on_realize(widget: Gtk.Widget) -> None:
        win = widget.get_window()
        if win is not None:
            win.set_cursor(Gdk.Cursor.new_from_name(win.get_display(), "pointer"))

    def _on_thumb_loaded(self, pixbuf: Optional[GdkPixbuf.Pixbuf]) -> None:
        if pixbuf is not None and self._img is not None:
            self._img.set_size_request(-1, -1)
            self._img.set_from_pixbuf(pixbuf)

    def _on_thumb_enter(self, _w, event: Gdk.EventCrossing) -> bool:
        if self._on_media_hover is not None and self.post.has_media:
            self._on_media_hover(self.post, event.x_root, event.y_root)
        return False

    def _on_thumb_motion(self, _w, event: Gdk.EventMotion) -> bool:
        if self._on_media_hover is not None and self.post.has_media:
            self._on_media_hover(self.post, event.x_root, event.y_root)
        return False

    def _on_thumb_leave(self, _w, event: Gdk.EventCrossing) -> bool:
        if event.detail == Gdk.NotifyType.INFERIOR:
            return False
        if self._on_media_leave is not None:
            self._on_media_leave()
        return False

    def _on_click(self, _widget, event: Gdk.EventButton) -> bool:
        if event.button in (8, 9):
            top = self.get_toplevel()
            if event.button == 8 and hasattr(top, "go_back"):
                top.go_back()
                return True
            if event.button == 9 and hasattr(top, "go_forward"):
                top.go_forward()
                return True
        if event.button in (1, 2):
            if self._on_media_leave is not None:
                self._on_media_leave()
            title = self.post.sub or strip_html_excerpt(self.post.com, max_chars=36) or f"#{self.post.no}"
            new_tab = event.button == 2
            self._on_open_thread(self.post.board, self.post.no, title, new_tab)
            return True
        return False


class CatalogView(Gtk.Box):
    """Board catalog grid with instant filter, sort, zoom scaling, hover media preview, and chunked rendering."""

    def __init__(
        self,
        api: FourChanAPI,
        media: MediaManager,
        on_open_thread: Callable[[str, int, str, bool], None],
        on_status: Callable[[str], None],
        zoom: float = 1.0,
        on_media_hover: Optional[Callable[[Post, float, float], None]] = None,
        on_media_leave: Optional[Callable[[], None]] = None,
        on_scroll_event: Optional[Callable[[Gtk.Widget, Gdk.EventScroll], bool]] = None,
        get_scroll_config: Optional[Callable[[], ScrollConfig]] = None,
    ) -> None:
        super().__init__(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        self.get_style_context().add_class("chan-page")

        self._api = api
        self._media = media
        self._on_open_thread = on_open_thread
        self._on_status = on_status
        self._zoom = max(0.5, min(2.5, float(zoom)))
        self._on_media_hover = on_media_hover
        self._on_media_leave = on_media_leave
        self._on_scroll_event = on_scroll_event
        self._get_scroll_config = get_scroll_config or (lambda: ScrollConfig())

        self._board: Optional[Board] = None
        self._board_code: str = "g"
        self._all_threads: List[Post] = []
        self._cancel_event: threading.Event = threading.Event()
        self._render_gen = 0
        self._idle_render_id: Optional[int] = None
        self._pending_scroll_y: Optional[float] = None

        # Compact single-row catalog toolbar (content-first, no bulky banner)
        toolbar = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=6)
        toolbar.get_style_context().add_class("chan-toolbar")

        self._board_lbl = Gtk.Label(label="/g/")
        self._board_lbl.get_style_context().add_class("chan-board-title")
        toolbar.pack_start(self._board_lbl, False, False, 4)

        self._search_entry = Gtk.Entry()
        self._search_entry.set_placeholder_text("Filter catalog… (Ctrl+F)")
        self._search_entry.get_style_context().add_class("chan-entry")
        self._search_entry.set_width_chars(24)
        self._search_entry.connect("changed", self._on_filter_changed)
        toolbar.pack_start(self._search_entry, False, False, 0)

        sort_lbl = Gtk.Label(label="Sort:")
        sort_lbl.get_style_context().add_class("chan-chrome-meta")
        toolbar.pack_start(sort_lbl, False, False, 2)

        self._sort_combo = Gtk.ComboBoxText()
        self._sort_combo.get_style_context().add_class("chan-combo")
        for key, label in SORT_OPTIONS:
            self._sort_combo.append(key, label)
        self._sort_combo.set_active_id("bump")
        self._sort_combo.connect("changed", self._on_sort_changed)
        toolbar.pack_start(self._sort_combo, False, False, 0)

        self._refresh_btn = Gtk.Button(label="Refresh")
        self._refresh_btn.get_style_context().add_class("chan-btn")
        self._refresh_btn.connect("clicked", lambda *_: self.load_board(self._board_code, self._board, force=True))
        toolbar.pack_start(self._refresh_btn, False, False, 0)

        self._count_lbl = Gtk.Label(label="")
        self._count_lbl.get_style_context().add_class("chan-chrome-meta")
        toolbar.pack_end(self._count_lbl, False, False, 4)

        self.pack_start(toolbar, False, False, 0)

        # Scrolled catalog grid
        self._scrolled = Gtk.ScrolledWindow()
        self._scrolled.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC)
        self._scrolled.get_style_context().add_class("chan-scroll")
        self._scrolled.connect("scroll-event", self._handle_scroll)
        self._scroller = SmoothScroller(
            self._scrolled,
            get_config=self._get_scroll_config,
            on_before_scroll=self._on_media_leave,
        )

        self._flow = Gtk.FlowBox()
        self._flow.set_valign(Gtk.Align.START)
        self._flow.set_halign(Gtk.Align.FILL)
        self._flow.set_selection_mode(Gtk.SelectionMode.NONE)
        self._flow.set_homogeneous(True)
        self._flow.set_max_children_per_line(14)
        self._flow.set_min_children_per_line(2)
        self._flow.set_can_focus(False)
        self._apply_flow_spacing()

        self._scrolled.add(self._flow)
        self.pack_start(self._scrolled, True, True, 0)

    def _apply_flow_spacing(self) -> None:
        z = self._zoom
        self._flow.set_column_spacing(max(8, int(24 * z)))
        self._flow.set_row_spacing(max(10, int(18 * z)))
        margin = max(8, int(18 * z))
        self._flow.set_margin_top(margin)
        self._flow.set_margin_bottom(margin)
        self._flow.set_margin_start(margin)
        self._flow.set_margin_end(margin)

    def _handle_scroll(self, widget: Gtk.Widget, event: Gdk.EventScroll) -> bool:
        if self._on_scroll_event is not None and self._on_scroll_event(widget, event):
            return True
        if self._scroller.handle_scroll_event(event):
            return True
        if self._on_media_leave is not None:
            self._on_media_leave()
        return False

    def scroll_page(self, direction: int) -> None:
        self._scroller.scroll_page(direction)

    def scroll_to_top(self) -> None:
        self._scroller.scroll_to_top()

    def scroll_to_bottom(self) -> None:
        self._scroller.scroll_to_bottom()

    @property
    def current_board(self) -> str:
        return self._board_code

    def focus_search(self) -> None:
        self._search_entry.grab_focus()

    def get_scroll_y(self) -> float:
        vadj = self._scrolled.get_vadjustment()
        return float(vadj.get_value()) if vadj is not None else 0.0

    def set_scroll_y(self, y: float) -> None:
        self._pending_scroll_y = max(0.0, float(y))
        vadj = self._scrolled.get_vadjustment()
        if vadj is not None:
            vadj.set_value(self._pending_scroll_y)

    def apply_zoom(self, zoom: float) -> None:
        new_z = max(0.5, min(2.5, float(zoom)))
        if abs(new_z - self._zoom) < 1e-4:
            return
        scroll_y = self.get_scroll_y()
        self._zoom = new_z
        self._apply_flow_spacing()
        if self._all_threads:
            self._pending_scroll_y = scroll_y
            self._render_grid(preserve_scroll=True)

    def load_board(
        self,
        board_code: str,
        board_info: Optional[Board] = None,
        force: bool = False,
        restore_scroll_y: Optional[float] = None,
    ) -> None:
        self._cancel_pending()
        self._board_code = board_code
        self._board = board_info
        self._pending_scroll_y = restore_scroll_y
        self._cancel_event = threading.Event()
        cancel_ev = self._cancel_event

        if board_info is not None:
            self._board_lbl.set_text(f"/{board_info.code}/ - {board_info.title}")
        else:
            self._board_lbl.set_text(f"/{board_code}/")

        self._count_lbl.set_text("Loading…")
        self._on_status(f"Loading /{board_code}/ catalog…")
        self._refresh_btn.set_sensitive(False)

        def worker() -> None:
            try:
                threads = self._api.fetch_catalog(board_code, force=force)
                err = None
            except Exception as e:
                threads = []
                err = str(e)
            if not cancel_ev.is_set():
                GLib.idle_add(self._on_catalog_loaded, board_code, threads, err, cancel_ev)

        threading.Thread(target=worker, daemon=True).start()

    def _on_catalog_loaded(
        self,
        board_code: str,
        threads: List[Post],
        err: Optional[str],
        cancel_ev: threading.Event,
    ) -> bool:
        if cancel_ev.is_set():
            return False
        self._refresh_btn.set_sensitive(True)
        if err:
            self._count_lbl.set_text("Error")
            self._on_status(f"Failed to load /{board_code}/: {err}")
            return False

        self._all_threads = threads
        self._render_grid(preserve_scroll=(self._pending_scroll_y is not None))
        self._on_status(f"Loaded /{board_code}/ ({len(threads)} threads)")
        return False

    def _on_filter_changed(self, *_args) -> None:
        self._pending_scroll_y = None
        self._render_grid(preserve_scroll=False)

    def _on_sort_changed(self, *_args) -> None:
        self._pending_scroll_y = None
        self._render_grid(preserve_scroll=False)

    def _filtered_sorted_threads(self) -> List[Post]:
        q = self._search_entry.get_text().strip().lower()
        items = self._all_threads
        if q:
            items = [
                p
                for p in items
                if q in p.sub.lower() or q in p.com.lower() or q in str(p.no)
            ]
        sort_key = self._sort_combo.get_active_id() or "bump"
        if sort_key == "bump":
            return sorted(items, key=lambda p: p.bump_index)
        if sort_key == "last_reply":
            return sorted(items, key=lambda p: p.last_modified, reverse=True)
        if sort_key == "replies":
            return sorted(items, key=lambda p: p.replies, reverse=True)
        if sort_key == "images":
            return sorted(items, key=lambda p: p.images, reverse=True)
        if sort_key == "creation":
            return sorted(items, key=lambda p: p.time, reverse=True)
        return list(items)

    def _render_grid(self, preserve_scroll: bool = False) -> None:
        self._stop_idle_render()
        self._render_gen += 1
        gen = self._render_gen

        for child in self._flow.get_children():
            self._flow.remove(child)
            child.destroy()

        threads = self._filtered_sorted_threads()
        total = len(self._all_threads)
        shown = len(threads)
        self._count_lbl.set_text(f"{shown} / {total} threads" if shown != total else f"{total} threads")

        if not preserve_scroll:
            vadj = self._scrolled.get_vadjustment()
            if vadj is not None:
                vadj.set_value(0)

        cancel_ev = self._cancel_event
        idx = 0
        batch_size = 28

        def insert_batch() -> bool:
            nonlocal idx
            if gen != self._render_gen or cancel_ev.is_set():
                self._idle_render_id = None
                return False
            end = min(len(threads), idx + batch_size)
            for i in range(idx, end):
                card = CatalogCard(
                    post=threads[i],
                    media=self._media,
                    cancel_event=cancel_ev,
                    zoom=self._zoom,
                    on_open_thread=self._on_open_thread,
                    on_media_hover=self._on_media_hover,
                    on_media_leave=self._on_media_leave,
                )
                child = Gtk.FlowBoxChild()
                child.set_can_focus(False)
                child.add(card)
                child.show_all()
                self._flow.add(child)
            idx = end
            if idx >= len(threads):
                self._idle_render_id = None
                if self._pending_scroll_y is not None:
                    target_y = self._pending_scroll_y
                    self._pending_scroll_y = None
                    GLib.idle_add(self._apply_scroll_after_layout, target_y)
                return False
            return True

        if insert_batch():
            self._idle_render_id = GLib.idle_add(insert_batch)

    def _apply_scroll_after_layout(self, y: float) -> bool:
        vadj = self._scrolled.get_vadjustment()
        if vadj is not None:
            vadj.set_value(min(y, max(0.0, vadj.get_upper() - vadj.get_page_size())))
        return False

    def _stop_idle_render(self) -> None:
        if self._idle_render_id is not None:
            GLib.source_remove(self._idle_render_id)
            self._idle_render_id = None

    def _cancel_pending(self) -> None:
        self._stop_idle_render()
        self._cancel_event.set()

    def cleanup(self) -> None:
        self._scroller.stop()
        self._cancel_pending()
