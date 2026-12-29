"""Rich classic 4chan ThreadView with quote previews, backlinks, inline media, incremental refresh, and search."""

from __future__ import annotations

import threading
from typing import Callable, Dict, List, Optional, Tuple

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Gdk, GLib, Gtk

from ..api import FourChanAPI
from ..media import MediaManager
from ..models import Post, ThreadData
from ..smooth_scroll import ScrollConfig, SmoothScroller
from ..themes import ThemePalette
from .post_widget import PostWidget
from .preview_popup import QuotePreviewPopup


class ThreadView(Gtk.Box):
    """Displays a full 4chan thread with interactive quote previews, backlinks, inline media, and auto-refresh."""

    def __init__(
        self,
        board: str,
        thread_no: int,
        api: FourChanAPI,
        media: MediaManager,
        theme: ThemePalette,
        on_crosslink_click: Callable[[str, Optional[int], Optional[int], bool], None],
        on_status: Callable[[str], None],
        on_title_update: Optional[Callable[[str], None]] = None,
        on_media_hover: Optional[Callable[[Post, float, float], None]] = None,
        on_media_leave: Optional[Callable[[], None]] = None,
        on_scroll_event: Optional[Callable[[Gtk.Widget, Gdk.EventScroll], bool]] = None,
        get_volume: Optional[Callable[[], float]] = None,
        on_volume_change: Optional[Callable[[float], None]] = None,
        get_scroll_config: Optional[Callable[[], ScrollConfig]] = None,
        zoom: float = 1.0,
        prefer_cache: bool = False,
        restore_scroll_y: Optional[float] = None,
        initial_scroll_post: Optional[int] = None,
    ) -> None:
        super().__init__(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        self.get_style_context().add_class("chan-page")

        self.board = board
        self.thread_no = thread_no
        self._api = api
        self._media = media
        self._theme = theme
        self._on_crosslink_click = on_crosslink_click
        self._on_status = on_status
        self._on_title_update = on_title_update
        self._on_media_hover = on_media_hover
        self._on_media_leave = on_media_leave
        self._on_scroll_event = on_scroll_event
        self._get_volume = get_volume
        self._on_volume_change = on_volume_change
        self._get_scroll_config = get_scroll_config or (lambda: ScrollConfig())
        self._zoom = max(0.5, min(2.5, float(zoom)))
        self._pending_scroll_y = restore_scroll_y
        self._pending_scroll_post = initial_scroll_post

        self._thread: Optional[ThreadData] = None
        self._post_widgets: Dict[int, PostWidget] = {}
        self._highlighted_no: Optional[int] = None
        self._cancel_event = threading.Event()
        self._idle_render_id: Optional[int] = None
        self._auto_refresh_id: Optional[int] = None
        self._loading = False
        self._cleaned_up = False

        self._preview_popup = QuotePreviewPopup(media=media, theme=theme, zoom=self._zoom)

        # Compact Thread Toolbar
        toolbar = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=6)
        toolbar.get_style_context().add_class("chan-toolbar")

        self._title_lbl = Gtk.Label(label=f"/{board}/ #{thread_no}")
        self._title_lbl.get_style_context().add_class("chan-board-title")
        toolbar.pack_start(self._title_lbl, False, False, 2)

        self._stats_lbl = Gtk.Label(label="Loading…")
        self._stats_lbl.get_style_context().add_class("chan-chrome-meta")
        toolbar.pack_start(self._stats_lbl, False, False, 4)

        self._refresh_btn = Gtk.Button(label="Refresh")
        self._refresh_btn.get_style_context().add_class("chan-btn")
        self._refresh_btn.set_tooltip_text("Refresh thread (F5 / Ctrl+R)")
        self._refresh_btn.connect("clicked", lambda *_: self.refresh(force=False))
        toolbar.pack_start(self._refresh_btn, False, False, 0)

        self._auto_btn = Gtk.ToggleButton(label="Auto 30s")
        self._auto_btn.get_style_context().add_class("chan-btn")
        self._auto_btn.set_tooltip_text("Auto-refresh every 30 seconds (uses If-Modified-Since)")
        self._auto_btn.connect("toggled", self._on_auto_toggled)
        toolbar.pack_start(self._auto_btn, False, False, 0)

        expand_btn = Gtk.Button(label="Expand Images")
        expand_btn.get_style_context().add_class("chan-btn")
        expand_btn.set_tooltip_text("Expand all images in this thread")
        expand_btn.connect("clicked", lambda *_: self.expand_all_images())
        toolbar.pack_start(expand_btn, False, False, 0)

        collapse_btn = Gtk.Button(label="Collapse All")
        collapse_btn.get_style_context().add_class("chan-btn")
        collapse_btn.set_tooltip_text("Collapse all expanded images and videos (frees RAM)")
        collapse_btn.connect("clicked", lambda *_: self.collapse_all_media())
        toolbar.pack_start(collapse_btn, False, False, 0)

        # Right side: in-thread search + Top/Bottom buttons
        bot_btn = Gtk.Button(label="↓")
        bot_btn.get_style_context().add_class("chan-btn")
        bot_btn.set_tooltip_text("Scroll to bottom")
        bot_btn.connect("clicked", lambda *_: self.scroll_to_bottom())
        toolbar.pack_end(bot_btn, False, False, 0)

        top_btn = Gtk.Button(label="↑")
        top_btn.get_style_context().add_class("chan-btn")
        top_btn.set_tooltip_text("Scroll to top")
        top_btn.connect("clicked", lambda *_: self.scroll_to_top())
        toolbar.pack_end(top_btn, False, False, 0)

        self._search_entry = Gtk.Entry()
        self._search_entry.set_placeholder_text("Filter posts… (Ctrl+F)")
        self._search_entry.get_style_context().add_class("chan-entry")
        self._search_entry.set_width_chars(20)
        self._search_entry.connect("changed", self._on_search_changed)
        toolbar.pack_end(self._search_entry, False, False, 2)

        self.pack_start(toolbar, False, False, 0)

        # Scrolled thread post list
        self._scrolled = Gtk.ScrolledWindow()
        self._scrolled.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC)
        self._scrolled.get_style_context().add_class("chan-scroll")
        self._scrolled.connect("scroll-event", self._on_scroll_hide_preview)
        self._scroller = SmoothScroller(
            self._scrolled,
            get_config=self._get_scroll_config,
            on_before_scroll=self._hide_all_previews,
        )

        self._posts_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=2)
        self._posts_box.set_margin_bottom(24)
        self._scrolled.add(self._posts_box)

        self.pack_start(self._scrolled, True, True, 0)
        self.connect("destroy", lambda *_: self.cleanup())

        self.refresh(force=not prefer_cache, prefer_cache=prefer_cache)

    def focus_search(self) -> None:
        self._search_entry.grab_focus()

    def get_scroll_y(self) -> float:
        vadj = self._scrolled.get_vadjustment()
        return float(vadj.get_value()) if vadj is not None else 0.0

    def apply_theme(self, theme: ThemePalette) -> None:
        self._theme = theme
        self._preview_popup.apply_theme(theme)
        for pw in self._post_widgets.values():
            pw.apply_theme(theme)

    def apply_zoom(self, zoom: float) -> None:
        new_z = max(0.5, min(2.5, float(zoom)))
        if abs(new_z - self._zoom) < 1e-4:
            return
        self._zoom = new_z
        self._preview_popup.apply_zoom(new_z)
        for pw in self._post_widgets.values():
            pw.apply_zoom(new_z)

    def refresh(self, force: bool = False, prefer_cache: bool = False) -> None:
        if self._loading or self._cleaned_up:
            return
        self._loading = True
        self._refresh_btn.set_sensitive(False)
        self._on_status(f"Refreshing /{self.board}/ #{self.thread_no}…")
        cancel_ev = self._cancel_event

        def worker() -> None:
            try:
                thread, modified = self._api.fetch_thread(
                    self.board,
                    self.thread_no,
                    force=force,
                    prefer_cache=prefer_cache,
                )
                err = None
            except Exception as e:
                thread, modified, err = None, False, str(e)
            if not cancel_ev.is_set():
                GLib.idle_add(self._on_thread_fetched, thread, modified, err)

        threading.Thread(target=worker, daemon=True).start()

    def _on_thread_fetched(
        self,
        thread: Optional[ThreadData],
        modified: bool,
        err: Optional[str],
    ) -> bool:
        if self._cleaned_up:
            return False
        self._loading = False
        self._refresh_btn.set_sensitive(True)

        if err:
            if "404" in err:
                self._stats_lbl.set_text("404 — Thread pruned / archived")
                if self._auto_btn.get_active():
                    self._auto_btn.set_active(False)
            self._on_status(f"/{self.board}/ #{self.thread_no}: {err}")
            return False

        if thread is None:
            return False

        if not modified and self._thread is not None:
            self._on_status(f"/{self.board}/ #{self.thread_no}: No new replies")
            return False

        prev_count = len(self._post_widgets)
        self._thread = thread
        op = thread.op
        if op is not None:
            replies = max(0, len(thread.posts) - 1)
            imgs = sum(1 for p in thread.posts if p.has_media)
            posters = op.unique_ips
            status_bits = [f"R: {replies}", f"I: {imgs}"]
            if posters:
                status_bits.append(f"P: {posters}")
            if op.archived:
                status_bits.append("Archived")
            elif op.closed:
                status_bits.append("Closed")
            self._stats_lbl.set_text(" · ".join(status_bits))

            if op.sub and self._on_title_update is not None:
                self._on_title_update(op.sub)

        # Find newly arrived posts
        new_posts = [p for p in thread.posts if p.no not in self._post_widgets]

        # Update backlinks on all existing posts (and any inline embedded replies)
        for no, pw in self._post_widgets.items():
            pw.update_all_backlinks(thread.backlinks)

        if prev_count > 0 and new_posts:
            sep = Gtk.Label(label=f"── {len(new_posts)} new {'reply' if len(new_posts) == 1 else 'replies'} ──")
            sep.get_style_context().add_class("chan-unread-sep")
            sep.set_xalign(0.0)
            self._posts_box.pack_start(sep, False, False, 4)
            sep.show()

        if new_posts:
            self._append_posts_chunked(new_posts)
            if prev_count > 0:
                self._on_status(f"/{self.board}/ #{self.thread_no}: +{len(new_posts)} new replies")
            else:
                self._on_status(f"Loaded /{self.board}/ #{self.thread_no} ({len(thread.posts)} posts)")
        else:
            self._on_status(f"/{self.board}/ #{self.thread_no}: Up to date")

        return False

    def _append_posts_chunked(self, posts: List[Post]) -> None:
        if self._idle_render_id is not None:
            GLib.source_remove(self._idle_render_id)
            self._idle_render_id = None

        query_lower = self._search_entry.get_text().strip().lower()
        idx = 0
        batch_size = 35

        def insert_batch() -> bool:
            nonlocal idx
            if self._cleaned_up or self._thread is None:
                self._idle_render_id = None
                return False
            end = min(len(posts), idx + batch_size)
            for i in range(idx, end):
                p = posts[i]
                if p.no in self._post_widgets:
                    continue
                pw = PostWidget(
                    post=p,
                    op_no=self.thread_no,
                    backlinks=self._thread.backlinks.get(p.no, []),
                    media=self._media,
                    theme=self._theme,
                    cancel_event=self._cancel_event,
                    on_quote_hover=self._on_quote_hover,
                    on_quote_click=self._on_quote_click,
                    on_crosslink_click=self._on_crosslink_click,
                    get_post_data=self._get_post_data,
                    on_jump_to_post=self.scroll_to_post,
                    get_max_media_width=self._get_max_media_width,
                    on_media_hover=self._on_media_hover,
                    on_media_leave=self._on_media_leave,
                    get_volume=self._get_volume,
                    on_volume_change=self._on_volume_change,
                    zoom=self._zoom,
                    is_preview=False,
                )
                self._post_widgets[p.no] = pw
                self._posts_box.pack_start(pw, False, False, 0)
                if not query_lower or pw.matches_query(query_lower):
                    pw.show_all()
                    # Re-hide empty backlinks after show_all
                    if not self._thread.backlinks.get(p.no):
                        pw.update_backlinks([])
                else:
                    pw.hide()
            idx = end
            if idx >= len(posts):
                self._idle_render_id = None
                if self._pending_scroll_post is not None:
                    target_no = self._pending_scroll_post
                    self._pending_scroll_post = None
                    self._pending_scroll_y = None
                    GLib.idle_add(self._scroll_to_post_idle, target_no)
                elif self._pending_scroll_y is not None:
                    target_y = self._pending_scroll_y
                    self._pending_scroll_y = None
                    GLib.idle_add(self._apply_scroll_after_layout, target_y)
                return False
            return True

        # Render first 35 posts immediately so thread opens instantly
        if insert_batch():
            self._idle_render_id = GLib.idle_add(insert_batch)

    def _get_max_media_width(self) -> int:
        alloc = self._scrolled.get_allocation()
        return max(360, alloc.width - 70)

    def _get_post_data(self, post_no: int) -> Tuple[Optional[Post], List[int]]:
        if self._thread is None:
            return None, []
        return self._thread.by_no.get(post_no), self._thread.backlinks.get(post_no, [])

    def _on_quote_hover(
        self,
        target_no: Optional[int],
        origin_no: Optional[int],
        x_root: float,
        y_root: float,
    ) -> None:
        if target_no is None or self._thread is None:
            self._preview_popup.hide()
            return
        post = self._thread.by_no.get(target_no)
        backlinks = self._thread.backlinks.get(target_no, [])
        self._preview_popup.show_post(
            post=post,
            target_no=target_no,
            op_no=self.thread_no,
            backlinks=backlinks,
            x_root=x_root,
            y_root=y_root,
            post_widget_factory=PostWidget,
            origin_no=origin_no,
        )

    def _on_quote_click(self, post_no: int, new_tab: bool = False) -> None:
        if new_tab:
            self._on_crosslink_click(self.board, self.thread_no, post_no, True)
            return
        self.scroll_to_post(post_no)

    def _hide_all_previews(self) -> None:
        self._preview_popup.hide()
        if self._on_media_leave is not None:
            self._on_media_leave()

    def _scroll_to_post_idle(self, post_no: int) -> bool:
        self.scroll_to_post(post_no)
        return False

    def _apply_scroll_after_layout(self, y: float) -> bool:
        self._scroller.scroll_to(y, instant=True)
        return False

    def _on_scroll_hide_preview(self, widget: Gtk.Widget, event: Gdk.EventScroll) -> bool:
        if self._on_scroll_event is not None and self._on_scroll_event(widget, event):
            return True
        if self._scroller.handle_scroll_event(event):
            return True
        self._hide_all_previews()
        return False

    def scroll_page(self, direction: int) -> None:
        self._scroller.scroll_page(direction)

    def scroll_to_post(self, post_no: int) -> None:
        self._preview_popup.hide()
        pw = self._post_widgets.get(post_no)
        if pw is None:
            self._on_status(f"Post >>{post_no} not found in this thread")
            return

        if not pw.get_visible():
            self._search_entry.set_text("")

        if self._highlighted_no is not None and self._highlighted_no in self._post_widgets:
            self._post_widgets[self._highlighted_no].set_highlighted(False)
        self._highlighted_no = post_no
        pw.set_highlighted(True)

        coords = pw.translate_coordinates(self._posts_box, 0, 0)
        if coords is not None:
            _, y = coords
            self._scroller.scroll_to(max(0, y - 24))

    def scroll_to_top(self) -> None:
        self._scroller.scroll_to_top()

    def scroll_to_bottom(self) -> None:
        self._scroller.scroll_to_bottom()

    def expand_all_images(self) -> None:
        """Expand non-video images inline (videos stay collapsed to save CPU/RAM)."""
        for pw in self._post_widgets.values():
            if pw.post.has_media and not pw.post.is_video and pw.get_visible():
                pw.expand_media()

    def collapse_all_media(self) -> None:
        for pw in self._post_widgets.values():
            pw.collapse_media()

    def _on_search_changed(self, entry: Gtk.Entry) -> None:
        q = entry.get_text().strip().lower()
        shown = 0
        for pw in self._post_widgets.values():
            if pw.matches_query(q):
                pw.show()
                shown += 1
            else:
                pw.hide()
        if q:
            self._on_status(f"Filter '{q}': {shown} / {len(self._post_widgets)} posts")
        else:
            self._on_status(f"/{self.board}/ #{self.thread_no}")

    def _on_auto_toggled(self, btn: Gtk.ToggleButton) -> None:
        if btn.get_active():
            if self._auto_refresh_id is None:
                self._auto_refresh_id = GLib.timeout_add_seconds(30, self._on_auto_tick)
            self._on_status(f"Auto-refresh enabled (30s) for /{self.board}/ #{self.thread_no}")
        else:
            if self._auto_refresh_id is not None:
                GLib.source_remove(self._auto_refresh_id)
                self._auto_refresh_id = None
            self._on_status(f"Auto-refresh disabled for /{self.board}/ #{self.thread_no}")

    def _on_auto_tick(self) -> bool:
        if self._cleaned_up or not self._auto_btn.get_active():
            self._auto_refresh_id = None
            return False
        self.refresh(force=False)
        return True

    def cleanup(self) -> None:
        if self._cleaned_up:
            return
        self._cleaned_up = True
        self._cancel_event.set()
        if self._idle_render_id is not None:
            GLib.source_remove(self._idle_render_id)
            self._idle_render_id = None
        if self._auto_refresh_id is not None:
            GLib.source_remove(self._auto_refresh_id)
            self._auto_refresh_id = None
        self._scroller.stop()
        self._preview_popup.destroy()
        for pw in self._post_widgets.values():
            pw.collapse_media()
        self._post_widgets.clear()
        self._thread = None
