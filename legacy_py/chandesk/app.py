"""Main GTK3 Application and Window for ChanDesk."""

from __future__ import annotations

import gc
import json
import os
from pathlib import Path
import threading
from typing import Dict, List, Optional

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Gdk, Gio, GLib, Gtk

from .api import FourChanAPI
from .media import MediaManager
from .models import Board, Post
from .smooth_scroll import ScrollConfig, detect_os_scroll_multiplier
from .themes import THEMES, ThemePalette, build_css
from .widgets.browser_tab import BrowserTab
from .widgets.hover_media_popup import HoverMediaPopup


QUICK_BOARDS_SFW = ["g", "v", "vg", "a", "tv", "mu", "lit", "sci", "his", "fit", "diy", "ck", "p", "o", "wg", "k"]
QUICK_BOARDS_ALL = QUICK_BOARDS_SFW + ["pol", "b", "r9k"]

MIN_ZOOM = 0.5
MAX_ZOOM = 2.5
ZOOM_STEP = 0.1


def _config_path() -> Path:
    xdg = os.environ.get("XDG_CONFIG_HOME", str(Path.home() / ".config"))
    p = Path(xdg) / "chandesk"
    p.mkdir(parents=True, exist_ok=True)
    return p / "config.json"


def _read_rss_mb() -> float:
    try:
        with open("/proc/self/statm", "r", encoding="utf-8") as fh:
            parts = fh.read().split()
            rss_pages = int(parts[1])
            page_size = os.sysconf("SC_PAGE_SIZE")
            return (rss_pages * page_size) / (1024 * 1024)
    except Exception:
        return 0.0


class ChanDeskWindow(Gtk.ApplicationWindow):
    """Lightweight classic 4chan desktop browser window with tabs, per-tab history, zoom, and 4chanX hover previews."""

    def __init__(self, app: Gtk.Application) -> None:
        super().__init__(application=app, title="ChanDesk")
        self.get_style_context().add_class("chan-window")

        self._config = self._load_config()
        self._theme: ThemePalette = THEMES.get(self._config.get("theme", "tomorrow"), THEMES["tomorrow"])
        self._sfw_only: bool = bool(self._config.get("sfw_only", True))
        self._zoom: float = max(MIN_ZOOM, min(MAX_ZOOM, float(self._config.get("zoom", 1.0))))
        self._volume: float = max(0.0, min(1.0, float(self._config.get("volume", 0.5))))
        self._scroll_config = ScrollConfig(
            smooth=bool(self._config.get("scroll_smooth", True)),
            override_os=bool(self._config.get("scroll_override", False)),
            override_speed=max(0.25, min(5.0, float(self._config.get("scroll_speed", 1.0)))),
            os_multiplier=detect_os_scroll_multiplier(),
        )
        self._boards: List[Board] = []
        self._boards_by_code: Dict[str, Board] = {}
        self._quick_buttons: Dict[str, Gtk.Button] = {}
        self._tab_labels: Dict[BrowserTab, Gtk.Label] = {}
        self._zoom_apply_timer: Optional[int] = None

        self._api = FourChanAPI()
        self._media = MediaManager(self._api)
        self._hover_media = HoverMediaPopup(
            media=self._media,
            volume=self._volume,
            on_volume_change=self._on_volume_changed,
        )

        # Apply classic CSS theme globally to screen
        self._css_provider = Gtk.CssProvider()
        screen = Gdk.Screen.get_default()
        if screen is not None:
            Gtk.StyleContext.add_provider_for_screen(
                screen,
                self._css_provider,
                Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION,
            )
        self._apply_css()

        self.set_default_size(
            int(self._config.get("width", 1360)),
            int(self._config.get("height", 860)),
        )

        root = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        self.add(root)

        # 1. Compact Top Navigation + Classic Board Bar
        top_bar = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=4)
        top_bar.get_style_context().add_class("chan-boardbar")

        self._back_btn = Gtk.Button(label="◀")
        self._back_btn.get_style_context().add_class("chan-btn")
        self._back_btn.set_tooltip_text("Back (Alt+Left / Mouse Back)")
        self._back_btn.set_sensitive(False)
        self._back_btn.connect("clicked", lambda *_: self.go_back())
        top_bar.pack_start(self._back_btn, False, False, 0)

        self._fwd_btn = Gtk.Button(label="▶")
        self._fwd_btn.get_style_context().add_class("chan-btn")
        self._fwd_btn.set_tooltip_text("Forward (Alt+Right / Mouse Forward)")
        self._fwd_btn.set_sensitive(False)
        self._fwd_btn.connect("clicked", lambda *_: self.go_forward())
        top_bar.pack_start(self._fwd_btn, False, False, 0)

        self._quick_box = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=1)
        top_bar.pack_start(self._quick_box, False, False, 4)

        self._boards_btn = Gtk.MenuButton(label="[Boards ▾]")
        self._boards_btn.get_style_context().add_class("chan-btn")
        self._boards_btn.set_tooltip_text("Browse all 4chan boards (middle-click opens in new tab)")
        self._boards_popover = self._build_boards_popover()
        self._boards_btn.set_popover(self._boards_popover)
        top_bar.pack_start(self._boards_btn, False, False, 2)

        # Right side controls: Theme, SFW, Zoom (- 100% +), Quick Jump
        self._theme_combo = Gtk.ComboBoxText()
        self._theme_combo.get_style_context().add_class("chan-combo")
        for key, pal in THEMES.items():
            self._theme_combo.append(key, pal.label)
        self._theme_combo.set_active_id(self._theme.key)
        self._theme_combo.set_tooltip_text("Switch classic 4chan theme")
        self._theme_combo.connect("changed", self._on_theme_changed)
        top_bar.pack_end(self._theme_combo, False, False, 2)

        self._sfw_btn = Gtk.ToggleButton(label="SFW")
        self._sfw_btn.get_style_context().add_class("chan-btn")
        self._sfw_btn.set_active(self._sfw_only)
        self._sfw_btn.set_tooltip_text("Show worksafe boards only in board bar & menu")
        self._sfw_btn.connect("toggled", self._on_sfw_toggled)
        top_bar.pack_end(self._sfw_btn, False, False, 2)

        self._scroll_btn = Gtk.MenuButton(label="Scroll ▾")
        self._scroll_btn.get_style_context().add_class("chan-btn")
        self._scroll_btn.set_tooltip_text("Smooth scrolling & scroll speed override")
        self._scroll_popover = self._build_scroll_popover()
        self._scroll_btn.set_popover(self._scroll_popover)
        top_bar.pack_end(self._scroll_btn, False, False, 2)

        zoom_box = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=1)
        zoom_out_btn = Gtk.Button(label="−")
        zoom_out_btn.get_style_context().add_class("chan-btn")
        zoom_out_btn.set_tooltip_text("Zoom out (Ctrl+- / Ctrl+Wheel)")
        zoom_out_btn.connect("clicked", lambda *_: self.adjust_zoom(-ZOOM_STEP))

        self._zoom_btn = Gtk.Button(label=f"{int(round(self._zoom * 100))}%")
        self._zoom_btn.get_style_context().add_class("chan-btn")
        self._zoom_btn.set_tooltip_text("Reset zoom to 100% (Ctrl+0)")
        self._zoom_btn.connect("clicked", lambda *_: self.set_zoom(1.0))

        zoom_in_btn = Gtk.Button(label="+")
        zoom_in_btn.get_style_context().add_class("chan-btn")
        zoom_in_btn.set_tooltip_text("Zoom in (Ctrl++ / Ctrl+Wheel)")
        zoom_in_btn.connect("clicked", lambda *_: self.adjust_zoom(ZOOM_STEP))

        zoom_box.pack_start(zoom_out_btn, False, False, 0)
        zoom_box.pack_start(self._zoom_btn, False, False, 0)
        zoom_box.pack_start(zoom_in_btn, False, False, 0)
        top_bar.pack_end(zoom_box, False, False, 2)

        self._jump_entry = Gtk.Entry()
        self._jump_entry.set_placeholder_text("/board/ or g/12345 (Ctrl+L)")
        self._jump_entry.get_style_context().add_class("chan-entry")
        self._jump_entry.set_width_chars(20)
        self._jump_entry.connect("activate", self._on_jump_activate)
        top_bar.pack_end(self._jump_entry, False, False, 4)

        root.pack_start(top_bar, False, False, 0)

        # 2. Browser-Style Tabbed Workspace (every tab has its own Back/Forward history)
        self._notebook = Gtk.Notebook()
        self._notebook.set_scrollable(True)
        self._notebook.set_show_border(False)
        self._notebook.connect("switch-page", self._on_switch_page)

        new_tab_btn = Gtk.Button(label="+")
        new_tab_btn.get_style_context().add_class("chan-new-tab")
        new_tab_btn.set_tooltip_text("New tab (Ctrl+T)")
        new_tab_btn.connect("clicked", lambda *_: self.open_new_tab_current_board())
        new_tab_btn.show()
        self._notebook.set_action_widget(new_tab_btn, Gtk.PackType.END)

        root.pack_start(self._notebook, True, True, 0)

        # 3. Compact Status Bar
        status_bar = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        status_bar.get_style_context().add_class("chan-statusbar")

        self._status_lbl = Gtk.Label(label="Ready")
        self._status_lbl.set_xalign(0.0)
        status_bar.pack_start(self._status_lbl, True, True, 0)

        self._mem_lbl = Gtk.Label(label="")
        status_bar.pack_end(self._mem_lbl, False, False, 4)

        free_btn = Gtk.Button(label="Trim RAM")
        free_btn.get_style_context().add_class("chan-board-btn")
        free_btn.set_tooltip_text("Clear thumbnail RAM cache and collapse expanded media")
        free_btn.connect("clicked", self._on_trim_ram)
        status_bar.pack_end(free_btn, False, False, 0)

        root.pack_start(status_bar, False, False, 0)

        self._rebuild_quick_board_bar()
        self.add_events(
            Gdk.EventMask.SCROLL_MASK
            | Gdk.EventMask.SMOOTH_SCROLL_MASK
            | Gdk.EventMask.BUTTON_PRESS_MASK
        )
        self.connect("key-press-event", self._on_key_press)
        self.connect("button-press-event", self._on_window_button_press)
        self.connect("scroll-event", self._on_global_scroll)
        self.connect("focus-out-event", self._on_focus_out)
        self.connect("delete-event", self._on_delete)

        self._mem_timer_id = GLib.timeout_add_seconds(4, self._update_mem_label)
        self._update_mem_label()

        # Open initial tab immediately and fetch /boards.json in background
        initial_board = str(self._config.get("board", "g"))
        self.create_tab("catalog", initial_board, switch_to=True)
        self._load_boards_async()

    # ------------------------------------------------------------------ Tabs & Navigation

    def _current_tab(self) -> Optional[BrowserTab]:
        idx = self._notebook.get_current_page()
        if idx < 0:
            return None
        page = self._notebook.get_nth_page(idx)
        return page if isinstance(page, BrowserTab) else None

    def _all_tabs(self) -> List[BrowserTab]:
        tabs: List[BrowserTab] = []
        for i in range(self._notebook.get_n_pages()):
            page = self._notebook.get_nth_page(i)
            if isinstance(page, BrowserTab):
                tabs.append(page)
        return tabs

    def create_tab(
        self,
        kind: str,
        board: str,
        thread_no: Optional[int] = None,
        title: str = "",
        scroll_to_post: Optional[int] = None,
        switch_to: bool = False,
        insert_after_current: bool = False,
    ) -> BrowserTab:
        tab = BrowserTab(
            api=self._api,
            media=self._media,
            get_theme=lambda: self._theme,
            get_zoom=lambda: self._zoom,
            get_board_info=lambda code: self._boards_by_code.get(code),
            get_volume=lambda: self._volume,
            on_volume_change=self._on_volume_changed,
            on_open_new_tab=self._on_open_new_tab,
            on_state_changed=self._on_tab_state_changed,
            on_status=self.set_status,
            on_media_hover=self._on_media_hover,
            on_media_leave=self._on_media_leave,
            on_scroll_event=self._on_global_scroll,
            get_scroll_config=lambda: self._scroll_config,
        )

        tab_header = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=4)
        tab_lbl = Gtk.Label(label=f"/{board}/")
        tab_ev = Gtk.EventBox()
        tab_ev.set_visible_window(False)
        tab_ev.add(tab_lbl)
        tab_ev.connect("button-press-event", self._on_tab_header_click, tab)

        close_btn = Gtk.Button(label="×")
        close_btn.get_style_context().add_class("chan-tab-close")
        close_btn.set_tooltip_text("Close tab (Ctrl+W / Middle-click)")
        close_btn.connect("clicked", lambda *_: self.close_tab(tab))

        tab_header.pack_start(tab_ev, False, False, 0)
        tab_header.pack_start(close_btn, False, False, 0)
        tab_header.show_all()

        self._tab_labels[tab] = tab_lbl
        tab.show()

        if insert_after_current and self._notebook.get_n_pages() > 0:
            cur_idx = self._notebook.get_current_page()
            page_idx = self._notebook.insert_page(tab, tab_header, cur_idx + 1)
        else:
            page_idx = self._notebook.append_page(tab, tab_header)
        self._notebook.set_tab_reorderable(tab, True)

        if kind == "thread" and thread_no is not None:
            tab.navigate_thread(board, thread_no, title=title, scroll_to_post=scroll_to_post)
        else:
            tab.navigate_catalog(board)

        if switch_to:
            self._notebook.set_current_page(page_idx)
            self._sync_chrome_to_tab(tab)
        return tab

    def _on_open_new_tab(
        self,
        kind: str,
        board: str,
        thread_no: Optional[int],
        title: str,
        scroll_to_post: Optional[int],
    ) -> None:
        self.create_tab(
            kind=kind,
            board=board,
            thread_no=thread_no,
            title=title,
            scroll_to_post=scroll_to_post,
            switch_to=False,
            insert_after_current=True,
        )

    def open_new_tab_current_board(self) -> None:
        cur = self._current_tab()
        board = cur.current_board if cur is not None else str(self._config.get("board", "g"))
        self.create_tab("catalog", board, switch_to=True, insert_after_current=False)

    def close_tab(self, tab: BrowserTab) -> None:
        self._hover_media.hide()
        if self._notebook.get_n_pages() <= 1:
            # Keep at least one tab open; reset it to catalog of its board
            tab.navigate_catalog(tab.current_board)
            return
        self._tab_labels.pop(tab, None)
        tab.cleanup()
        page_num = self._notebook.page_num(tab)
        if page_num >= 0:
            self._notebook.remove_page(page_num)
        tab.destroy()
        gc.collect()
        self._update_mem_label()
        cur = self._current_tab()
        if cur is not None:
            self._sync_chrome_to_tab(cur)

    def _on_tab_header_click(self, _widget, event: Gdk.EventButton, tab: BrowserTab) -> bool:
        if event.button == 2:
            self.close_tab(tab)
            return True
        return False

    def _on_switch_page(self, _notebook, page: Gtk.Widget, _page_num: int) -> None:
        self._hover_media.hide()
        if isinstance(page, BrowserTab):
            self._sync_chrome_to_tab(page)

    def _on_tab_state_changed(self, tab: BrowserTab) -> None:
        lbl = self._tab_labels.get(tab)
        entry = tab.current_entry
        if lbl is not None and entry is not None:
            lbl.set_text(entry.short_label())
            lbl.set_tooltip_text(entry.tooltip())
        if tab is self._current_tab():
            self._sync_chrome_to_tab(tab)

    def _sync_chrome_to_tab(self, tab: BrowserTab) -> None:
        self._back_btn.set_sensitive(tab.can_go_back)
        self._fwd_btn.set_sensitive(tab.can_go_forward)
        entry = tab.current_entry
        if entry is not None:
            self._highlight_active_board(entry.board)
            self._config["board"] = entry.board
            if entry.kind == "catalog":
                self.set_title(f"ChanDesk — /{entry.board}/")
            else:
                sub = f" — {entry.title}" if entry.title else ""
                self.set_title(f"ChanDesk — /{entry.board}/ #{entry.thread_no}{sub}")

    def open_board(self, board_code: str, new_tab: bool = False) -> None:
        code = board_code.strip().strip("/").lower()
        if not code:
            return
        if new_tab:
            self.create_tab("catalog", code, switch_to=False, insert_after_current=True)
            return
        tab = self._current_tab()
        if tab is None:
            self.create_tab("catalog", code, switch_to=True)
        else:
            tab.navigate_catalog(code)

    def open_thread(
        self,
        board: str,
        thread_no: int,
        title: str = "",
        new_tab: bool = False,
        scroll_to_post: Optional[int] = None,
    ) -> None:
        if new_tab:
            self.create_tab(
                "thread",
                board,
                thread_no=thread_no,
                title=title,
                scroll_to_post=scroll_to_post,
                switch_to=False,
                insert_after_current=True,
            )
            return
        tab = self._current_tab()
        if tab is None:
            self.create_tab("thread", board, thread_no=thread_no, title=title, scroll_to_post=scroll_to_post, switch_to=True)
        else:
            tab.navigate_thread(board, thread_no, title=title, scroll_to_post=scroll_to_post)

    def go_back(self) -> None:
        tab = self._current_tab()
        if tab is not None:
            tab.go_back()

    def go_forward(self) -> None:
        tab = self._current_tab()
        if tab is not None:
            tab.go_forward()

    # ------------------------------------------------------------------ Boards Bar & Popover

    def _build_boards_popover(self) -> Gtk.Popover:
        pop = Gtk.Popover()
        pop.get_style_context().add_class("chan-popover")
        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=4)
        box.set_margin_top(6)
        box.set_margin_bottom(6)
        box.set_margin_start(6)
        box.set_margin_end(6)
        box.set_size_request(280, 380)

        self._board_search = Gtk.Entry()
        self._board_search.set_placeholder_text("Search boards…")
        self._board_search.get_style_context().add_class("chan-entry")
        self._board_search.connect("changed", lambda *_: self._populate_boards_list())
        box.pack_start(self._board_search, False, False, 0)

        sc = Gtk.ScrolledWindow()
        sc.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC)
        self._board_listbox = Gtk.ListBox()
        self._board_listbox.set_selection_mode(Gtk.SelectionMode.NONE)
        sc.add(self._board_listbox)
        box.pack_start(sc, True, True, 0)

        box.show_all()
        pop.add(box)
        return pop

    def _build_scroll_popover(self) -> Gtk.Popover:
        pop = Gtk.Popover()
        pop.get_style_context().add_class("chan-popover")
        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
        box.set_margin_top(10)
        box.set_margin_bottom(10)
        box.set_margin_start(12)
        box.set_margin_end(12)
        box.set_size_request(260, -1)

        title = Gtk.Label(label="Scrolling")
        title.get_style_context().add_class("chan-board-title")
        title.set_xalign(0.0)
        box.pack_start(title, False, False, 0)

        smooth_chk = Gtk.CheckButton(label="Smooth scrolling")
        smooth_chk.set_active(self._scroll_config.smooth)
        smooth_chk.connect("toggled", self._on_smooth_scroll_toggled)
        box.pack_start(smooth_chk, False, False, 0)

        self._scroll_override_chk = Gtk.CheckButton(label="Override OS scroll speed")
        self._scroll_override_chk.set_active(self._scroll_config.override_os)
        self._scroll_override_chk.connect("toggled", self._on_scroll_override_toggled)
        box.pack_start(self._scroll_override_chk, False, False, 0)

        speed_row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=6)
        speed_lbl = Gtk.Label(label="Speed:")
        speed_lbl.get_style_context().add_class("chan-chrome-meta")
        speed_row.pack_start(speed_lbl, False, False, 0)

        self._scroll_val_lbl = Gtk.Label(label="")
        self._scroll_val_lbl.get_style_context().add_class("chan-chrome-meta")
        speed_row.pack_end(self._scroll_val_lbl, False, False, 0)
        box.pack_start(speed_row, False, False, 0)

        self._scroll_scale = Gtk.Scale.new_with_range(Gtk.Orientation.HORIZONTAL, 0.25, 4.0, 0.05)
        self._scroll_scale.set_draw_value(False)
        self._scroll_scale.set_value(self._scroll_config.override_speed)
        self._scroll_scale.add_mark(1.0, Gtk.PositionType.BOTTOM, None)
        self._scroll_scale_handler = self._scroll_scale.connect("value-changed", self._on_scroll_speed_changed)
        box.pack_start(self._scroll_scale, False, False, 0)

        reset_btn = Gtk.Button(label="Use OS Default")
        reset_btn.get_style_context().add_class("chan-btn")
        reset_btn.connect("clicked", self._on_scroll_reset_os)
        box.pack_start(reset_btn, False, False, 2)

        self._sync_scroll_popover_labels()
        box.show_all()
        pop.add(box)
        return pop

    def _sync_scroll_popover_labels(self) -> None:
        cfg = self._scroll_config
        if cfg.override_os:
            self._scroll_val_lbl.set_text(f"{cfg.override_speed:.2f}× (Custom)")
        else:
            self._scroll_val_lbl.set_text(f"{cfg.os_multiplier:.2f}× (OS)")

    def _on_smooth_scroll_toggled(self, chk: Gtk.CheckButton) -> None:
        self._scroll_config.smooth = chk.get_active()
        self._config["scroll_smooth"] = self._scroll_config.smooth

    def _on_scroll_override_toggled(self, chk: Gtk.CheckButton) -> None:
        self._scroll_config.override_os = chk.get_active()
        self._config["scroll_override"] = self._scroll_config.override_os
        self._sync_scroll_popover_labels()

    def _on_scroll_speed_changed(self, scale: Gtk.Scale) -> None:
        val = round(scale.get_value(), 2)
        self._scroll_config.override_speed = val
        self._config["scroll_speed"] = val
        if not self._scroll_config.override_os:
            self._scroll_config.override_os = True
            self._config["scroll_override"] = True
            self._scroll_override_chk.set_active(True)
        self._sync_scroll_popover_labels()

    def _on_scroll_reset_os(self, *_args) -> None:
        self._scroll_config.override_os = False
        self._scroll_config.override_speed = 1.0
        self._config["scroll_override"] = False
        self._config["scroll_speed"] = 1.0
        self._scroll_override_chk.set_active(False)
        self._scroll_scale.handler_block(self._scroll_scale_handler)
        self._scroll_scale.set_value(1.0)
        self._scroll_scale.handler_unblock(self._scroll_scale_handler)
        self._sync_scroll_popover_labels()

    def _rebuild_quick_board_bar(self) -> None:
        for child in self._quick_box.get_children():
            self._quick_box.remove(child)
            child.destroy()
        self._quick_buttons.clear()

        codes = QUICK_BOARDS_SFW if self._sfw_only else QUICK_BOARDS_ALL
        lb = Gtk.Label(label="[")
        lb.get_style_context().add_class("chan-chrome-meta")
        self._quick_box.pack_start(lb, False, False, 0)

        for i, code in enumerate(codes):
            if i > 0:
                sep = Gtk.Label(label="/")
                sep.get_style_context().add_class("chan-chrome-meta")
                self._quick_box.pack_start(sep, False, False, 0)
            btn = Gtk.Button(label=code)
            btn.get_style_context().add_class("chan-board-btn")
            info = self._boards_by_code.get(code)
            btn.set_tooltip_text(f"/{code}/ - {info.title} (middle-click: new tab)" if info else f"/{code}/")
            btn.connect("clicked", lambda _b, c=code: self.open_board(c, new_tab=False))
            btn.connect("button-press-event", self._on_board_btn_press, code)
            self._quick_box.pack_start(btn, False, False, 0)
            self._quick_buttons[code] = btn

        rb = Gtk.Label(label="]")
        rb.get_style_context().add_class("chan-chrome-meta")
        self._quick_box.pack_start(rb, False, False, 0)
        self._quick_box.show_all()
        cur = self._current_tab()
        if cur is not None:
            self._highlight_active_board(cur.current_board)

    def _on_board_btn_press(self, _btn, event: Gdk.EventButton, code: str) -> bool:
        if event.button == 2:
            self.open_board(code, new_tab=True)
            return True
        return False

    def _populate_boards_list(self) -> None:
        for child in self._board_listbox.get_children():
            self._board_listbox.remove(child)
            child.destroy()

        q = self._board_search.get_text().strip().lower()
        for b in self._boards:
            if self._sfw_only and not b.ws_board:
                continue
            if q and q not in b.code.lower() and q not in b.title.lower():
                continue
            tag = "" if b.ws_board else " [NSFW]"
            btn = Gtk.Button(label=f"/{b.code}/ — {b.title}{tag}")
            btn.get_style_context().add_class("chan-board-btn")
            btn.set_halign(Gtk.Align.FILL)
            lbl = btn.get_child()
            if isinstance(lbl, Gtk.Label):
                lbl.set_xalign(0.0)
            btn.connect("clicked", self._on_board_popover_pick, b.code)
            btn.connect("button-press-event", self._on_board_popover_press, b.code)
            row = Gtk.ListBoxRow()
            row.add(btn)
            self._board_listbox.add(row)

        self._board_listbox.show_all()

    def _on_board_popover_pick(self, _btn, code: str) -> None:
        self._boards_popover.popdown()
        self.open_board(code, new_tab=False)

    def _on_board_popover_press(self, _btn, event: Gdk.EventButton, code: str) -> bool:
        if event.button == 2:
            self._boards_popover.popdown()
            self.open_board(code, new_tab=True)
            return True
        return False

    def _load_boards_async(self) -> None:
        def worker() -> None:
            try:
                boards = self._api.fetch_boards()
            except Exception:
                boards = []
            GLib.idle_add(self._on_boards_loaded, boards)

        threading.Thread(target=worker, daemon=True).start()

    def _on_boards_loaded(self, boards: List[Board]) -> bool:
        self._boards = boards
        self._boards_by_code = {b.code: b for b in boards}
        self._rebuild_quick_board_bar()
        self._populate_boards_list()
        for tab in self._all_tabs():
            tab.update_board_metadata()
        return False

    def _highlight_active_board(self, board_code: str) -> None:
        for code, btn in self._quick_buttons.items():
            ctx = btn.get_style_context()
            if code == board_code:
                ctx.add_class("chan-board-btn-active")
            else:
                ctx.remove_class("chan-board-btn-active")

    # ------------------------------------------------------------------ Zoom & Hover Media

    def adjust_zoom(self, delta: float) -> None:
        self.set_zoom(round(self._zoom + delta, 2))

    def set_zoom(self, zoom: float) -> None:
        clamped = round(max(MIN_ZOOM, min(MAX_ZOOM, float(zoom))), 2)
        if abs(clamped - self._zoom) < 1e-4:
            return
        self._zoom = clamped
        self._config["zoom"] = clamped
        self._zoom_btn.set_label(f"{int(round(clamped * 100))}%")
        self._apply_css()
        self.set_status(f"Zoom: {int(round(clamped * 100))}%")

        # Debounce heavy thumbnail/grid relayout slightly during rapid wheel zooming
        if self._zoom_apply_timer is not None:
            GLib.source_remove(self._zoom_apply_timer)
        self._zoom_apply_timer = GLib.timeout_add(90, self._apply_zoom_to_tabs)

    def _apply_zoom_to_tabs(self) -> bool:
        self._zoom_apply_timer = None
        for tab in self._all_tabs():
            tab.apply_zoom(self._zoom)
        return False

    def _on_media_hover(self, post: Post, x_root: float, y_root: float) -> None:
        self._hover_media.show_for_post(post, x_root, y_root)

    def _on_media_leave(self) -> None:
        self._hover_media.hide()

    def _on_volume_changed(self, volume: float) -> None:
        self._volume = max(0.0, min(1.0, float(volume)))
        self._config["volume"] = self._volume
        self._hover_media.set_volume(self._volume)

    def _on_global_scroll(self, _widget: Gtk.Widget, event: Gdk.EventScroll) -> bool:
        # 1. Ctrl + Mouse Wheel => Zoom
        if event.state & Gdk.ModifierType.CONTROL_MASK:
            step = 0.0
            if event.direction == Gdk.ScrollDirection.UP:
                step = ZOOM_STEP
            elif event.direction == Gdk.ScrollDirection.DOWN:
                step = -ZOOM_STEP
            elif event.direction == Gdk.ScrollDirection.SMOOTH:
                ok, _dx, dy = event.get_scroll_deltas()
                if ok and abs(dy) > 0.001:
                    step = -dy * ZOOM_STEP
            if abs(step) > 1e-5:
                self.adjust_zoom(step)
            return True

        # 2. Mouse Wheel over hovered playing video with audio => Volume
        if self._hover_media.handle_scroll_for_volume(event):
            return True

        return False

    def _on_window_button_press(self, _win, event: Gdk.EventButton) -> bool:
        # Mouse Back (button 8) and Forward (button 9)
        if event.button == 8:
            self.go_back()
            return True
        if event.button == 9:
            self.go_forward()
            return True
        return False

    def _on_focus_out(self, *_args) -> bool:
        self._hover_media.hide()
        return False

    # ------------------------------------------------------------------ Jump, Theme, Keys

    def _on_jump_activate(self, entry: Gtk.Entry) -> None:
        raw = entry.get_text().strip().strip("/")
        entry.set_text("")
        if not raw:
            return
        raw = raw.replace("https://boards.4chan.org/", "").replace("https://boards.4channel.org/", "")
        raw = raw.replace("http://boards.4chan.org/", "").replace("http://boards.4channel.org/", "")
        parts = [p for p in raw.split("/") if p]
        if len(parts) == 1:
            self.open_board(parts[0])
        elif len(parts) >= 2:
            board = parts[0].lower()
            num_part = parts[-1].split("#")[0]
            if num_part.isdigit():
                self.open_thread(board, int(num_part))
            else:
                self.open_board(board)

    def _apply_css(self) -> None:
        css = build_css(self._theme, zoom=self._zoom).encode("utf-8")
        self._css_provider.load_from_data(css)

    def _on_theme_changed(self, combo: Gtk.ComboBoxText) -> None:
        key = combo.get_active_id()
        if key and key in THEMES:
            self._theme = THEMES[key]
            self._config["theme"] = key
            self._apply_css()
            for tab in self._all_tabs():
                tab.apply_theme(self._theme)

    def _on_sfw_toggled(self, btn: Gtk.ToggleButton) -> None:
        self._sfw_only = btn.get_active()
        self._config["sfw_only"] = self._sfw_only
        self._rebuild_quick_board_bar()
        self._populate_boards_list()

    def _on_trim_ram(self, *_args) -> None:
        self._hover_media.hide()
        for tab in self._all_tabs():
            tab.collapse_all_media()
        self._media.clear_ram_cache()
        gc.collect()
        self._update_mem_label()
        self.set_status("Collapsed expanded media and cleared thumbnail RAM cache")

    def _on_key_press(self, _win, event: Gdk.EventKey) -> bool:
        ctrl = bool(event.state & Gdk.ModifierType.CONTROL_MASK)
        alt = bool(event.state & Gdk.ModifierType.MOD1_MASK)
        shift = bool(event.state & Gdk.ModifierType.SHIFT_MASK)
        kv = event.keyval

        if kv == Gdk.KEY_Escape:
            self._hover_media.hide()
            return False

        # PageUp / PageDown / Home / End navigation
        if not ctrl and not alt:
            focus_w = self.get_focus()
            in_editable = isinstance(focus_w, Gtk.Editable)
            if kv in (Gdk.KEY_Page_Down, Gdk.KEY_KP_Page_Down):
                self._hover_media.hide()
                tab = self._current_tab()
                if tab is not None:
                    tab.scroll_page(1)
                return True
            if kv in (Gdk.KEY_Page_Up, Gdk.KEY_KP_Page_Up):
                self._hover_media.hide()
                tab = self._current_tab()
                if tab is not None:
                    tab.scroll_page(-1)
                return True
            if not in_editable and kv in (Gdk.KEY_Home, Gdk.KEY_KP_Home):
                self._hover_media.hide()
                tab = self._current_tab()
                if tab is not None:
                    tab.scroll_to_top()
                return True
            if not in_editable and kv in (Gdk.KEY_End, Gdk.KEY_KP_End):
                self._hover_media.hide()
                tab = self._current_tab()
                if tab is not None:
                    tab.scroll_to_bottom()
                return True

        # History Back / Forward
        if kv == Gdk.KEY_Back or (alt and kv == Gdk.KEY_Left):
            self.go_back()
            return True
        if kv == Gdk.KEY_Forward or (alt and kv == Gdk.KEY_Right):
            self.go_forward()
            return True

        # Refresh
        if kv == Gdk.KEY_F5 or (ctrl and kv in (Gdk.KEY_r, Gdk.KEY_R)):
            tab = self._current_tab()
            if tab is not None:
                tab.refresh(force=False)
            return True

        # Search
        if ctrl and kv in (Gdk.KEY_f, Gdk.KEY_F):
            tab = self._current_tab()
            if tab is not None:
                tab.focus_search()
            return True

        # Quick jump
        if ctrl and kv in (Gdk.KEY_l, Gdk.KEY_L):
            self._jump_entry.grab_focus()
            return True

        # Tabs: Ctrl+T new tab, Ctrl+W close tab, Ctrl+Tab cycle tabs
        if ctrl and kv in (Gdk.KEY_t, Gdk.KEY_T):
            self.open_new_tab_current_board()
            return True
        if ctrl and kv in (Gdk.KEY_w, Gdk.KEY_W):
            tab = self._current_tab()
            if tab is not None:
                self.close_tab(tab)
            return True
        if ctrl and kv in (Gdk.KEY_Tab, Gdk.KEY_ISO_Left_Tab):
            n = self._notebook.get_n_pages()
            if n > 1:
                cur = self._notebook.get_current_page()
                nxt = (cur - 1) % n if (shift or kv == Gdk.KEY_ISO_Left_Tab) else (cur + 1) % n
                self._notebook.set_current_page(nxt)
            return True

        # Zoom shortcuts: Ctrl+= / Ctrl++ / Ctrl+- / Ctrl+0
        if ctrl and kv in (Gdk.KEY_plus, Gdk.KEY_equal, Gdk.KEY_KP_Add):
            self.adjust_zoom(ZOOM_STEP)
            return True
        if ctrl and kv in (Gdk.KEY_minus, Gdk.KEY_underscore, Gdk.KEY_KP_Subtract):
            self.adjust_zoom(-ZOOM_STEP)
            return True
        if ctrl and kv in (Gdk.KEY_0, Gdk.KEY_KP_0):
            self.set_zoom(1.0)
            return True

        return False

    def set_status(self, msg: str) -> None:
        self._status_lbl.set_text(msg)

    def _update_mem_label(self) -> bool:
        mb = _read_rss_mb()
        if mb > 0:
            self._mem_lbl.set_text(f"RAM: {mb:.1f} MB")
        return True

    def _load_config(self) -> dict:
        try:
            p = _config_path()
            if p.exists():
                return json.loads(p.read_text(encoding="utf-8"))
        except Exception:
            pass
        return {}

    def _save_config(self) -> None:
        try:
            w, h = self.get_size()
            self._config["width"] = w
            self._config["height"] = h
            self._config["zoom"] = self._zoom
            self._config["volume"] = self._volume
            self._config["scroll_smooth"] = self._scroll_config.smooth
            self._config["scroll_override"] = self._scroll_config.override_os
            self._config["scroll_speed"] = self._scroll_config.override_speed
            _config_path().write_text(json.dumps(self._config, indent=2), encoding="utf-8")
        except Exception:
            pass

    def _on_delete(self, *_args) -> bool:
        self._save_config()
        if self._zoom_apply_timer is not None:
            GLib.source_remove(self._zoom_apply_timer)
            self._zoom_apply_timer = None
        if self._mem_timer_id is not None:
            GLib.source_remove(self._mem_timer_id)
            self._mem_timer_id = None
        self._hover_media.destroy()
        for tab in self._all_tabs():
            tab.cleanup()
        self._tab_labels.clear()
        self._media.shutdown()
        return False


class ChanDeskApp(Gtk.Application):
    def __init__(self) -> None:
        super().__init__(
            application_id="org.chandesk.Client",
            flags=Gio.ApplicationFlags.FLAGS_NONE,
        )
        self._win: Optional[ChanDeskWindow] = None

    def do_activate(self) -> None:
        if self._win is None:
            self._win = ChanDeskWindow(self)
            self._win.show_all()
        self._win.present()


def main(argv: Optional[List[str]] = None) -> int:
    app = ChanDeskApp()
    return app.run(argv)
