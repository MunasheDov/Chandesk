"""Independent browser-style tab container with per-tab Back/Forward history stack."""

from __future__ import annotations

from dataclasses import dataclass
import gc
from typing import Callable, List, Optional

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Gdk, Gtk

from ..api import FourChanAPI
from ..media import MediaManager
from ..models import Board, Post
from ..smooth_scroll import ScrollConfig
from ..themes import ThemePalette
from .catalog_view import CatalogView
from .thread_view import ThreadView


@dataclass
class HistoryEntry:
    kind: str  # "catalog" or "thread"
    board: str
    thread_no: Optional[int] = None
    title: str = ""
    scroll_y: float = 0.0
    scroll_to_post: Optional[int] = None

    def short_label(self) -> str:
        if self.kind == "catalog":
            return f"/{self.board}/ Catalog"
        sub = self.title.strip() if self.title else f"#{self.thread_no}"
        if len(sub) > 24:
            sub = sub[:23] + "…"
        return f"/{self.board}/ {sub}"

    def tooltip(self) -> str:
        if self.kind == "catalog":
            return f"/{self.board}/ Catalog"
        return f"/{self.board}/ #{self.thread_no} — {self.title}" if self.title else f"/{self.board}/ #{self.thread_no}"


class BrowserTab(Gtk.Box):
    """A single tab hosting either a CatalogView or ThreadView with independent Back/Forward history."""

    def __init__(
        self,
        api: FourChanAPI,
        media: MediaManager,
        get_theme: Callable[[], ThemePalette],
        get_zoom: Callable[[], float],
        get_board_info: Callable[[str], Optional[Board]],
        get_volume: Callable[[], float],
        on_volume_change: Callable[[float], None],
        on_open_new_tab: Callable[[str, str, Optional[int], str, Optional[int]], None],
        on_state_changed: Callable[["BrowserTab"], None],
        on_status: Callable[[str], None],
        on_media_hover: Callable[[Post, float, float], None],
        on_media_leave: Callable[[], None],
        on_scroll_event: Callable[[Gtk.Widget, Gdk.EventScroll], bool],
        get_scroll_config: Callable[[], ScrollConfig],
    ) -> None:
        super().__init__(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        self.get_style_context().add_class("chan-page")

        self._api = api
        self._media = media
        self._get_theme = get_theme
        self._get_zoom = get_zoom
        self._get_board_info = get_board_info
        self._get_volume = get_volume
        self._on_volume_change = on_volume_change
        self._on_open_new_tab = on_open_new_tab
        self._on_state_changed = on_state_changed
        self._on_status = on_status
        self._on_media_hover = on_media_hover
        self._on_media_leave = on_media_leave
        self._on_scroll_event = on_scroll_event
        self._get_scroll_config = get_scroll_config

        self._history: List[HistoryEntry] = []
        self._index: int = -1
        self._view: Optional[Gtk.Widget] = None
        self._cleaned_up = False

        self.connect("destroy", lambda *_: self.cleanup())

    @property
    def current_entry(self) -> Optional[HistoryEntry]:
        if 0 <= self._index < len(self._history):
            return self._history[self._index]
        return None

    @property
    def current_board(self) -> str:
        e = self.current_entry
        return e.board if e is not None else "g"

    @property
    def can_go_back(self) -> bool:
        return self._index > 0

    @property
    def can_go_forward(self) -> bool:
        return 0 <= self._index < len(self._history) - 1

    def navigate_catalog(self, board: str, force: bool = False) -> None:
        code = board.strip().strip("/").lower()
        if not code:
            return
        cur = self.current_entry
        if cur is not None and cur.kind == "catalog" and cur.board == code:
            if isinstance(self._view, CatalogView):
                self._view.load_board(code, self._get_board_info(code), force=force)
            self._on_state_changed(self)
            return
        self._push_entry(HistoryEntry(kind="catalog", board=code))
        self._mount_current(prefer_cache=not force, force=force, restore_scroll=False)

    def navigate_thread(
        self,
        board: str,
        thread_no: int,
        title: str = "",
        scroll_to_post: Optional[int] = None,
    ) -> None:
        code = board.strip().strip("/").lower()
        if not code:
            return
        cur = self.current_entry
        if cur is not None and cur.kind == "thread" and cur.board == code and cur.thread_no == thread_no:
            if isinstance(self._view, ThreadView) and scroll_to_post is not None:
                self._view.scroll_to_post(scroll_to_post)
            self._on_state_changed(self)
            return
        self._push_entry(
            HistoryEntry(
                kind="thread",
                board=code,
                thread_no=thread_no,
                title=title or f"#{thread_no}",
                scroll_to_post=scroll_to_post,
            )
        )
        self._mount_current(prefer_cache=False, restore_scroll=False)

    def go_back(self) -> bool:
        if not self.can_go_back:
            return False
        self._save_current_scroll()
        self._on_media_leave()
        self._index -= 1
        self._mount_current(prefer_cache=True, restore_scroll=True)
        return True

    def go_forward(self) -> bool:
        if not self.can_go_forward:
            return False
        self._save_current_scroll()
        self._on_media_leave()
        self._index += 1
        self._mount_current(prefer_cache=True, restore_scroll=True)
        return True

    def refresh(self, force: bool = False) -> None:
        if isinstance(self._view, CatalogView):
            code = self._view.current_board
            self._view.load_board(code, self._get_board_info(code), force=True)
        elif isinstance(self._view, ThreadView):
            self._view.refresh(force=force, prefer_cache=False)

    def update_board_metadata(self) -> None:
        """Refresh catalog title label once /boards.json finishes loading."""
        cur = self.current_entry
        if cur is not None and cur.kind == "catalog" and isinstance(self._view, CatalogView):
            info = self._get_board_info(cur.board)
            if info is not None:
                self._view._board = info
                self._view._board_lbl.set_text(f"/{info.code}/ - {info.title}")

    def focus_search(self) -> None:
        if isinstance(self._view, (CatalogView, ThreadView)):
            self._view.focus_search()

    def apply_theme(self, theme: ThemePalette) -> None:
        if isinstance(self._view, ThreadView):
            self._view.apply_theme(theme)

    def apply_zoom(self, zoom: float) -> None:
        if isinstance(self._view, (CatalogView, ThreadView)):
            self._view.apply_zoom(zoom)

    def collapse_all_media(self) -> None:
        if isinstance(self._view, ThreadView):
            self._view.collapse_all_media()

    def scroll_page(self, direction: int) -> None:
        if isinstance(self._view, (CatalogView, ThreadView)):
            self._view.scroll_page(direction)

    def scroll_to_top(self) -> None:
        if isinstance(self._view, (CatalogView, ThreadView)):
            self._view.scroll_to_top()

    def scroll_to_bottom(self) -> None:
        if isinstance(self._view, (CatalogView, ThreadView)):
            self._view.scroll_to_bottom()

    def _save_current_scroll(self) -> None:
        cur = self.current_entry
        if cur is None:
            return
        if isinstance(self._view, (CatalogView, ThreadView)):
            cur.scroll_y = self._view.get_scroll_y()

    def _push_entry(self, entry: HistoryEntry) -> None:
        self._save_current_scroll()
        self._on_media_leave()
        if self._index < len(self._history) - 1:
            self._history = self._history[: self._index + 1]
        self._history.append(entry)
        self._index = len(self._history) - 1

    def _destroy_current_view(self) -> None:
        if self._view is not None:
            old = self._view
            self._view = None
            if isinstance(old, (CatalogView, ThreadView)):
                old.cleanup()
            self.remove(old)
            old.destroy()
            gc.collect()

    def _mount_current(self, prefer_cache: bool, restore_scroll: bool, force: bool = False) -> None:
        if self._cleaned_up:
            return
        entry = self.current_entry
        if entry is None:
            return

        self._destroy_current_view()

        if entry.kind == "catalog":
            cv = CatalogView(
                api=self._api,
                media=self._media,
                on_open_thread=self._handle_catalog_open_thread,
                on_status=self._on_status,
                zoom=self._get_zoom(),
                on_media_hover=self._on_media_hover,
                on_media_leave=self._on_media_leave,
                on_scroll_event=self._on_scroll_event,
                get_scroll_config=self._get_scroll_config,
            )
            self._view = cv
            self.pack_start(cv, True, True, 0)
            cv.show_all()
            cv.load_board(
                entry.board,
                self._get_board_info(entry.board),
                force=force,
                restore_scroll_y=entry.scroll_y if restore_scroll else None,
            )
        else:
            assert entry.thread_no is not None

            def on_title_update(sub: str) -> None:
                if sub and entry.title != sub:
                    entry.title = sub
                    self._on_state_changed(self)

            tv = ThreadView(
                board=entry.board,
                thread_no=entry.thread_no,
                api=self._api,
                media=self._media,
                theme=self._get_theme(),
                on_crosslink_click=self._handle_crosslink_click,
                on_status=self._on_status,
                on_title_update=on_title_update,
                on_media_hover=self._on_media_hover,
                on_media_leave=self._on_media_leave,
                on_scroll_event=self._on_scroll_event,
                get_volume=self._get_volume,
                on_volume_change=self._on_volume_change,
                get_scroll_config=self._get_scroll_config,
                zoom=self._get_zoom(),
                prefer_cache=prefer_cache,
                restore_scroll_y=entry.scroll_y if restore_scroll else None,
                initial_scroll_post=None if restore_scroll else entry.scroll_to_post,
            )
            self._view = tv
            self.pack_start(tv, True, True, 0)
            tv.show_all()

        self._on_state_changed(self)

    def _handle_catalog_open_thread(self, board: str, thread_no: int, title: str, new_tab: bool) -> None:
        if new_tab:
            self._on_open_new_tab("thread", board, thread_no, title, None)
        else:
            self.navigate_thread(board, thread_no, title=title)

    def _handle_crosslink_click(
        self,
        board: str,
        thread_no: Optional[int],
        post_no: Optional[int],
        new_tab: bool,
    ) -> None:
        if new_tab:
            if thread_no is not None:
                self._on_open_new_tab("thread", board, thread_no, f"#{thread_no}", post_no)
            else:
                self._on_open_new_tab("catalog", board, None, "", None)
            return

        if thread_no is not None:
            self.navigate_thread(board, thread_no, title=f"#{thread_no}", scroll_to_post=post_no)
        else:
            self.navigate_catalog(board)

    def cleanup(self) -> None:
        if self._cleaned_up:
            return
        self._cleaned_up = True
        self._destroy_current_view()
