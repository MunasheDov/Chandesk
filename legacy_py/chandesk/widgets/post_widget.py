"""Classic 4chan PostWidget supporting OP, Reply, Inline Embedded, and Preview modes."""

from __future__ import annotations

import html
from pathlib import Path
import shutil
import threading
from typing import Callable, Dict, FrozenSet, List, Optional, Tuple
import webbrowser

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
gi.require_version("GdkPixbuf", "2.0")
from gi.repository import Gdk, GdkPixbuf, Gtk, Pango

from ..media import InlineVideoPlayer, MediaManager
from ..models import Post
from ..themes import ThemePalette, poster_id_colors
from .comment_view import (
    BacklinksView,
    CommentView,
    render_backlinks_pango_markup,
    render_comment_pango_markup,
)


class _ExactPreviewBodyBox(Gtk.Box):
    """Horizontal media + wrapping-label container with exact height-for-width (avoids GTK3 GtkBox height bloat)."""

    def __init__(self, spacing: int) -> None:
        super().__init__(orientation=Gtk.Orientation.HORIZONTAL, spacing=spacing)

    def do_get_request_mode(self) -> Gtk.SizeRequestMode:
        return Gtk.SizeRequestMode.HEIGHT_FOR_WIDTH

    def do_get_preferred_height_for_width(self, width: int) -> tuple[int, int]:
        children = [c for c in self.get_children() if c.get_visible()]
        if not children:
            return (0, 0)
        if len(children) == 1:
            return children[0].get_preferred_height_for_width(max(80, width))

        # First child is media_slot (fixed width), second is wrapping comment label
        media_w = children[0].get_preferred_width()[1]
        media_h = children[0].get_preferred_height()[1]
        spacing = self.get_spacing()
        rem_w = max(140, width - media_w - spacing)
        lbl_min_h, lbl_nat_h = children[1].get_preferred_height_for_width(rem_w)
        h = max(media_h, lbl_nat_h)
        return (max(media_h, lbl_min_h), h)

    def do_get_preferred_height(self) -> tuple[int, int]:
        _, nat_w = self.get_preferred_width()
        return self.do_get_preferred_height_for_width(nat_w)


class PostWidget(Gtk.Box):
    """Renders a single 4chan post in classic style with inline media expansion, backlinks, and quote inlining."""

    def __init__(
        self,
        post: Post,
        op_no: int,
        backlinks: List[int],
        media: MediaManager,
        theme: ThemePalette,
        cancel_event: Optional[threading.Event] = None,
        on_quote_hover: Optional[Callable[[Optional[int], Optional[int], float, float], None]] = None,
        on_quote_click: Optional[Callable[[int, bool], None]] = None,
        on_crosslink_click: Optional[Callable[[str, Optional[int], Optional[int], bool], None]] = None,
        get_post_data: Optional[Callable[[int], Tuple[Optional[Post], List[int]]]] = None,
        on_jump_to_post: Optional[Callable[[int], None]] = None,
        get_max_media_width: Optional[Callable[[], int]] = None,
        on_media_hover: Optional[Callable[[Post, float, float], None]] = None,
        on_media_leave: Optional[Callable[[], None]] = None,
        get_volume: Optional[Callable[[], float]] = None,
        on_volume_change: Optional[Callable[[float], None]] = None,
        zoom: float = 1.0,
        is_preview: bool = False,
        is_inline: bool = False,
        origin_no: Optional[int] = None,
        ancestor_nos: FrozenSet[int] = frozenset(),
        on_inline_close: Optional[Callable[[], None]] = None,
        on_preview_resized: Optional[Callable[[], None]] = None,
    ) -> None:
        super().__init__(orientation=Gtk.Orientation.VERTICAL, spacing=3)
        self.post = post
        self._op_no = op_no
        self._backlinks = list(backlinks)
        self._media = media
        self._theme = theme
        self._cancel_event = cancel_event
        self._on_quote_hover = on_quote_hover
        self._on_quote_click = on_quote_click
        self._on_crosslink_click = on_crosslink_click
        self._get_post_data = get_post_data
        self._on_jump_to_post = on_jump_to_post
        self._get_max_media_width = get_max_media_width
        self._on_media_hover = on_media_hover
        self._on_media_leave = on_media_leave
        self._get_volume = get_volume
        self._on_volume_change = on_volume_change
        self._zoom = max(0.5, min(2.5, float(zoom)))
        self._is_preview = is_preview
        self._is_inline = is_inline
        self._origin_no = origin_no
        self._ancestor_nos = ancestor_nos
        self._on_inline_close = on_inline_close
        self._on_preview_resized = on_preview_resized

        self._expanded = False
        self._loading_media = False
        self._thumb_pixbuf: Optional[GdkPixbuf.Pixbuf] = None
        self._video_player: Optional[InlineVideoPlayer] = None
        self._full_image_widget: Optional[Gtk.Widget] = None
        self._media_cancel: Optional[threading.Event] = None
        self._inlined_posts: Dict[int, PostWidget] = {}

        ctx = self.get_style_context()
        if is_preview:
            self.set_margin_top(0)
            self.set_margin_bottom(0)
            self.set_can_focus(False)
        elif is_inline:
            ctx.add_class("chan-post-inline")
            self.set_halign(Gtk.Align.START)
        elif post.is_op:
            ctx.add_class("chan-post-op")
        else:
            ctx.add_class("chan-post-reply")
            self.set_halign(Gtk.Align.START)

        # 1. File info line (OP puts file info above header; classic replies put header first, file info below)
        self._file_row: Optional[Gtk.Widget] = None
        if post.has_media:
            self._file_row = self._build_file_info_row()

        # Inline backlinks live right on the header row after No.123456 (classic 4chan / 4chanX style)
        self._backlinks_view: Optional[BacklinksView] = None
        self._preview_backlinks_lbl: Optional[Gtk.Label] = None
        if is_preview:
            if backlinks:
                bl_lbl = Gtk.Label()
                bl_lbl.set_markup(render_backlinks_pango_markup(backlinks, theme, origin_no=origin_no))
                bl_lbl.get_style_context().add_class("chan-preview-backlinks")
                bl_lbl.set_line_wrap(True)
                bl_lbl.set_line_wrap_mode(Pango.WrapMode.WORD)
                bl_lbl.set_xalign(0.0)
                bl_lbl.set_yalign(0.5)
                bl_lbl.set_can_focus(False)
                self._preview_backlinks_lbl = bl_lbl
        else:
            self._backlinks_view = BacklinksView(
                theme=theme,
                post_no=post.no,
                on_quote_hover=on_quote_hover,
                on_quote_click=self._handle_link_click,
                interactive=True,
            )
            self._backlinks_view.set_backlinks(backlinks)

        self._header_row = self._build_header_row()

        if post.is_op and not is_inline and self._file_row is not None:
            self.pack_start(self._file_row, False, False, 0)
            self.pack_start(self._header_row, False, False, 0)
        else:
            self.pack_start(self._header_row, False, False, 0)
            if self._file_row is not None:
                self.pack_start(self._file_row, False, False, 0)

        # 2. Content area: side-by-side when thumbnail is collapsed; stacked vertically when expanded
        body_spacing = max(12, int(round(18 * self._zoom)))
        if is_preview and not post.has_media:
            self._body_container = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        elif is_preview and post.has_media:
            self._body_container = _ExactPreviewBodyBox(spacing=body_spacing)
        else:
            self._body_container = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=body_spacing)
        self.pack_start(self._body_container, False, False, 0)

        self._media_slot: Optional[Gtk.Box] = None
        self._thumb_eventbox: Optional[Gtk.EventBox] = None
        self._thumb_image: Optional[Gtk.Image] = None
        self._status_lbl: Optional[Gtk.Label] = None

        if post.has_media:
            self._media_slot = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=2)
            self._media_slot.set_valign(Gtk.Align.START)
            self._media_slot.set_halign(Gtk.Align.START)
            self._build_collapsed_thumb()
            self._body_container.pack_start(self._media_slot, False, False, 0)

        self._comment_view: Optional[CommentView] = None
        self._preview_comment_lbl: Optional[Gtk.Label] = None
        if post.com:
            if is_preview:
                lbl = Gtk.Label()
                lbl.set_markup(render_comment_pango_markup(post.com, op_no, theme, origin_no=origin_no))
                lbl.get_style_context().add_class("chan-preview-comment")
                lbl.set_line_wrap(True)
                lbl.set_line_wrap_mode(Pango.WrapMode.WORD_CHAR)
                lbl.set_xalign(0.0)
                lbl.set_yalign(0.0)
                lbl.set_valign(Gtk.Align.START)
                lbl.set_hexpand(True)
                lbl.set_can_focus(False)
                self._preview_comment_lbl = lbl
                self._body_container.pack_start(lbl, True, True, 0)
            else:
                self._comment_view = CommentView(
                    com_html=post.com,
                    op_no=op_no,
                    theme=theme,
                    post_no=post.no,
                    origin_no=origin_no if is_inline else None,
                    on_quote_hover=on_quote_hover,
                    on_quote_click=self._handle_link_click,
                    on_crosslink_click=on_crosslink_click,
                    interactive=True,
                )
                self._comment_view.set_valign(Gtk.Align.START)
                self._body_container.pack_start(self._comment_view, True, True, 0)
        elif post.filedeleted:
            del_lbl = Gtk.Label(label="[File deleted]")
            del_lbl.get_style_context().add_class("chan-post-meta")
            del_lbl.set_xalign(0.0)
            self._body_container.pack_start(del_lbl, False, False, 2)

        # 3. Container for inline embedded replies (4chanX quote inlining)
        self._inline_box: Optional[Gtk.Box] = None
        if not is_preview:
            self._inline_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=4)
            self._inline_box.set_no_show_all(True)
            self._inline_box.hide()
            self.pack_start(self._inline_box, False, False, 2)

        self._apply_blockquote_margins()
        self.connect("destroy", self._on_destroy)

    def _apply_blockquote_margins(self) -> None:
        """Apply classic 4chan blockquote margins (13px 40px scaled by zoom)."""
        z = self._zoom
        top_m = max(6, int(round(11 * z)))
        bot_m = max(6, int(round(10 * z)))
        right_m = max(14, int(round(32 * z))) if not self._is_preview else max(10, int(round(18 * z)))
        left_text_m = max(16, int(round(34 * z))) if not self._is_preview else max(14, int(round(24 * z)))
        left_media_m = max(8, int(round(14 * z)))

        if self._media_slot is not None:
            self._media_slot.set_margin_start(left_media_m)
            self._media_slot.set_margin_top(max(4, int(round(6 * z))))
            self._media_slot.set_margin_bottom(max(4, int(round(6 * z))))

        comment_w = self._comment_view or self._preview_comment_lbl
        if comment_w is not None:
            comment_w.set_margin_top(top_m)
            comment_w.set_margin_bottom(bot_m)
            comment_w.set_margin_end(right_m)
            if self.post.has_media and not self._expanded:
                comment_w.set_margin_start(0)
            else:
                comment_w.set_margin_start(left_text_m)

    def _build_header_row(self) -> Gtk.Box:
        outer = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=2)
        row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=5)
        row.set_hexpand(True)
        p = self.post

        if p.sub:
            sub_lbl = Gtk.Label(label=p.sub)
            sub_lbl.get_style_context().add_class("chan-post-subject")
            sub_lbl.set_line_wrap(True)
            sub_lbl.set_xalign(0.0)
            sub_lbl.set_valign(Gtk.Align.START)
            sub_lbl.set_can_focus(False)
            row.pack_start(sub_lbl, False, False, 0)

        name_lbl = Gtk.Label(label=p.name or "Anonymous")
        name_lbl.get_style_context().add_class("chan-post-name")
        name_lbl.set_valign(Gtk.Align.START)
        name_lbl.set_can_focus(False)
        row.pack_start(name_lbl, False, False, 0)

        if p.trip:
            trip_lbl = Gtk.Label(label=p.trip)
            trip_lbl.get_style_context().add_class("chan-post-trip")
            trip_lbl.set_valign(Gtk.Align.START)
            trip_lbl.set_can_focus(False)
            row.pack_start(trip_lbl, False, False, 0)

        if p.capcode:
            cap_lbl = Gtk.Label(label=f"## {p.capcode.capitalize()}")
            cap_lbl.get_style_context().add_class("chan-post-capcode")
            cap_lbl.set_valign(Gtk.Align.START)
            cap_lbl.set_can_focus(False)
            row.pack_start(cap_lbl, False, False, 0)

        if p.poster_id:
            bg, fg = poster_id_colors(p.poster_id)
            id_lbl = Gtk.Label()
            id_lbl.set_markup(
                f'<span background="{bg}" foreground="{fg}" size="small"> {html.escape(p.poster_id)} </span>'
            )
            id_lbl.set_valign(Gtk.Align.START)
            id_lbl.set_can_focus(False)
            row.pack_start(id_lbl, False, False, 0)

        if p.country:
            flag_lbl = Gtk.Label(label=f"[{p.country}]")
            flag_lbl.get_style_context().add_class("chan-post-meta")
            if p.country_name and not self._is_preview:
                flag_lbl.set_tooltip_text(p.country_name)
            flag_lbl.set_valign(Gtk.Align.START)
            flag_lbl.set_can_focus(False)
            row.pack_start(flag_lbl, False, False, 0)

        time_lbl = Gtk.Label(label=p.now)
        time_lbl.get_style_context().add_class("chan-post-meta")
        time_lbl.set_valign(Gtk.Align.START)
        time_lbl.set_can_focus(False)
        row.pack_start(time_lbl, False, False, 0)

        if self._is_inline and self._on_jump_to_post is not None:
            no_btn = Gtk.Button(label=f"No.{p.no}")
            no_btn.get_style_context().add_class("chan-post-no-btn")
            no_btn.set_valign(Gtk.Align.START)
            no_btn.set_tooltip_text("Jump to this post in thread")
            no_btn.connect("clicked", lambda *_: self._on_jump_to_post and self._on_jump_to_post(p.no))
            no_btn.connect("realize", self._set_hand_cursor)
            row.pack_start(no_btn, False, False, 0)
        else:
            no_lbl = Gtk.Label(label=f"No.{p.no}")
            no_lbl.get_style_context().add_class("chan-post-no")
            no_lbl.set_valign(Gtk.Align.START)
            # Never selectable inside hovercards (prevents GTK auto-focusing & blue-highlighting No.123456)
            no_lbl.set_selectable(not self._is_preview)
            no_lbl.set_can_focus(False)
            row.pack_start(no_lbl, False, False, 0)

        if p.is_op:
            op_lbl = Gtk.Label(label="(OP)")
            op_lbl.get_style_context().add_class("chan-badge-op")
            op_lbl.set_valign(Gtk.Align.START)
            op_lbl.set_can_focus(False)
            row.pack_start(op_lbl, False, False, 0)
            if p.sticky:
                st = Gtk.Label(label="[Sticky]")
                st.get_style_context().add_class("chan-post-meta")
                st.set_valign(Gtk.Align.START)
                st.set_can_focus(False)
                row.pack_start(st, False, False, 0)
            if p.closed:
                cl = Gtk.Label(label="[Closed]")
                cl.get_style_context().add_class("chan-post-capcode")
                cl.set_valign(Gtk.Align.START)
                cl.set_can_focus(False)
                row.pack_start(cl, False, False, 0)
            if p.archived:
                ar = Gtk.Label(label="[Archived]")
                ar.get_style_context().add_class("chan-post-meta")
                ar.set_valign(Gtk.Align.START)
                ar.set_can_focus(False)
                row.pack_start(ar, False, False, 0)

        if self._is_preview:
            if self._preview_backlinks_lbl is not None:
                # Never put a wrapping Gtk.Label inside a horizontal Gtk.Box (causes GTK3 height bloat!)
                if len(self._backlinks) <= 3:
                    self._preview_backlinks_lbl.set_line_wrap(False)
                    row.pack_start(self._preview_backlinks_lbl, False, False, 4)
                    outer.pack_start(row, False, False, 0)
                else:
                    self._preview_backlinks_lbl.set_line_wrap(True)
                    outer.pack_start(row, False, False, 0)
                    self._preview_backlinks_lbl.set_margin_start(2)
                    outer.pack_start(self._preview_backlinks_lbl, False, False, 0)
            else:
                outer.pack_start(row, False, False, 0)
        else:
            if self._backlinks_view is not None:
                row.pack_start(self._backlinks_view, True, True, 4)
            if self._is_inline and self._on_inline_close is not None:
                close_btn = Gtk.Button(label="×")
                close_btn.get_style_context().add_class("chan-inline-close")
                close_btn.set_tooltip_text("Collapse embedded reply")
                close_btn.connect("clicked", lambda *_: self._on_inline_close and self._on_inline_close())
                row.pack_end(close_btn, False, False, 0)
            outer.pack_start(row, False, False, 0)

        return outer

    def _build_file_info_row(self) -> Gtk.Box:
        p = self.post
        row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=4)

        prefix = Gtk.Label(label="File:")
        prefix.get_style_context().add_class("chan-post-fileinfo")
        prefix.set_can_focus(False)
        row.pack_start(prefix, False, False, 0)

        fname = p.display_filename
        short_name = fname if len(fname) <= 36 else f"{fname[:28]}…{p.ext}"

        if not self._is_preview:
            link_btn = Gtk.Button(label=short_name)
            link_btn.get_style_context().add_class("chan-file-btn")
            link_btn.set_tooltip_text(f"{fname} (click to open in browser)")
            link_btn.connect("clicked", lambda *_: p.media_url and webbrowser.open(p.media_url))
            row.pack_start(link_btn, False, False, 0)
        else:
            name_lbl = Gtk.Label(label=short_name)
            name_lbl.get_style_context().add_class("chan-post-filelink")
            name_lbl.set_ellipsize(Pango.EllipsizeMode.END)
            name_lbl.set_can_focus(False)
            row.pack_start(name_lbl, False, False, 0)

        dims = f", {p.w}x{p.h}" if p.w and p.h else ""
        meta = Gtk.Label(label=f"({p.formatted_size}{dims})")
        meta.get_style_context().add_class("chan-post-fileinfo")
        meta.set_can_focus(False)
        row.pack_start(meta, False, False, 0)

        if not self._is_preview:
            save_btn = Gtk.Button(label="[Save]")
            save_btn.get_style_context().add_class("chan-file-btn")
            save_btn.set_tooltip_text("Save file to disk")
            save_btn.connect("clicked", self._on_save_clicked)
            row.pack_start(save_btn, False, False, 0)

        return row

    def _build_collapsed_thumb(self) -> None:
        if self._media_slot is None:
            return
        self._clear_media_slot()
        self._body_container.set_orientation(Gtk.Orientation.HORIZONTAL)

        p = self.post
        z = self._zoom if not self._is_preview else 1.0
        base = 240 if (p.is_op and not self._is_preview and not self._is_inline) else 125
        max_w = max(64, int(base * z))
        max_h = max(64, int(base * z))
        if self._is_preview:
            max_w = min(max_w, 125)
            max_h = min(max_h, 125)

        overlay = Gtk.Overlay()
        img = Gtk.Image()
        self._thumb_image = img

        if self._thumb_pixbuf is None and p.thumb_url:
            # Grab synchronously if already in RAM LRU or disk cache (instant hovercard thumbs!)
            cached = self._media.get_cached_thumbnail_sync(p.thumb_url, max_w, max_h)
            if cached is not None:
                self._thumb_pixbuf = cached

        if self._thumb_pixbuf is not None:
            img.set_from_pixbuf(self._thumb_pixbuf)
        else:
            est_w = min(max_w, p.tn_w or max_w)
            est_h = min(max_h, p.tn_h or 90)
            img.set_size_request(est_w, est_h)
            if p.thumb_url:
                self._media.load_thumbnail(
                    p.thumb_url,
                    max_w,
                    max_h,
                    self._on_thumb_loaded,
                    cancel_event=self._cancel_event,
                )

        overlay.add(img)

        badge_text = None
        if p.is_video:
            badge_text = p.ext.lstrip(".").upper()
        elif p.is_gif:
            badge_text = "GIF"
        elif p.spoiler:
            badge_text = "SPOILER"

        if badge_text:
            badge = Gtk.Label(label=badge_text)
            badge.get_style_context().add_class("chan-badge-video")
            badge.set_halign(Gtk.Align.START)
            badge.set_valign(Gtk.Align.START)
            badge.set_margin_top(3)
            badge.set_margin_start(3)
            overlay.add_overlay(badge)

        eb = Gtk.EventBox()
        eb.add(overlay)
        if not self._is_preview:
            eb.add_events(
                Gdk.EventMask.ENTER_NOTIFY_MASK
                | Gdk.EventMask.LEAVE_NOTIFY_MASK
                | Gdk.EventMask.POINTER_MOTION_MASK
            )
            eb.connect("button-press-event", self._on_thumb_click)
            eb.connect("enter-notify-event", self._on_thumb_enter)
            eb.connect("motion-notify-event", self._on_thumb_motion)
            eb.connect("leave-notify-event", self._on_thumb_leave)
            eb.connect("realize", self._set_hand_cursor)
        self._thumb_eventbox = eb

        self._media_slot.pack_start(eb, False, False, 0)
        self._media_slot.show_all()

    @staticmethod
    def _set_hand_cursor(widget: Gtk.Widget) -> None:
        win = widget.get_window()
        if win is not None:
            win.set_cursor(Gdk.Cursor.new_from_name(win.get_display(), "pointer"))

    def _on_thumb_loaded(self, pixbuf: Optional[GdkPixbuf.Pixbuf]) -> None:
        if pixbuf is None:
            return
        self._thumb_pixbuf = pixbuf
        if not self._expanded and self._thumb_image is not None:
            self._thumb_image.set_size_request(-1, -1)
            self._thumb_image.set_from_pixbuf(pixbuf)
            if self._is_preview and self._on_preview_resized is not None:
                self._on_preview_resized()

    # ------------------------------------------------------------------ Quote Inlining

    def _handle_link_click(self, target_no: int, new_tab: bool, jump_only: bool) -> None:
        if new_tab:
            if self._on_quote_click is not None:
                self._on_quote_click(target_no, True)
            return
        if jump_only or self._get_post_data is None:
            if self._on_jump_to_post is not None:
                self._on_jump_to_post(target_no)
            elif self._on_quote_click is not None:
                self._on_quote_click(target_no, False)
            return
        self.toggle_inline_post(target_no)

    def toggle_inline_post(self, target_no: int) -> None:
        """Embed target_no inline inside this post, or remove it if already embedded."""
        if self._inline_box is None or self._get_post_data is None:
            return

        if target_no in self._inlined_posts:
            self._remove_inline_post(target_no)
            return

        # Guard against circular nesting (e.g. clicking link back to an ancestor post)
        if target_no == self.post.no or target_no in self._ancestor_nos:
            if self._on_jump_to_post is not None:
                self._on_jump_to_post(target_no)
            return

        target_post, target_backlinks = self._get_post_data(target_no)
        if target_post is None:
            if self._on_jump_to_post is not None:
                self._on_jump_to_post(target_no)
            return

        child_pw = PostWidget(
            post=target_post,
            op_no=self._op_no,
            backlinks=target_backlinks,
            media=self._media,
            theme=self._theme,
            cancel_event=self._cancel_event,
            on_quote_hover=self._on_quote_hover,
            on_quote_click=self._on_quote_click,
            on_crosslink_click=self._on_crosslink_click,
            get_post_data=self._get_post_data,
            on_jump_to_post=self._on_jump_to_post,
            get_max_media_width=self._get_max_media_width,
            on_media_hover=self._on_media_hover,
            on_media_leave=self._on_media_leave,
            get_volume=self._get_volume,
            on_volume_change=self._on_volume_change,
            zoom=self._zoom,
            is_preview=False,
            is_inline=True,
            origin_no=self.post.no,
            ancestor_nos=self._ancestor_nos | {self.post.no},
            on_inline_close=lambda no=target_no: self._remove_inline_post(no),
        )
        self._inlined_posts[target_no] = child_pw
        self._inline_box.set_no_show_all(False)
        self._inline_box.pack_start(child_pw, False, False, 0)
        child_pw.show_all()
        if not target_backlinks:
            child_pw.update_backlinks([])
        self._inline_box.show()
        self._sync_inlined_indicators()

    def _remove_inline_post(self, target_no: int) -> None:
        child = self._inlined_posts.pop(target_no, None)
        if child is not None and self._inline_box is not None:
            child.collapse_media()
            self._inline_box.remove(child)
            child.destroy()
            if not self._inlined_posts:
                self._inline_box.set_no_show_all(True)
                self._inline_box.hide()
        self._sync_inlined_indicators()

    def _sync_inlined_indicators(self) -> None:
        active = set(self._inlined_posts.keys())
        if self._backlinks_view is not None:
            self._backlinks_view.set_inlined_nos(active)
        if self._comment_view is not None:
            self._comment_view.set_inlined_nos(active)

    # ------------------------------------------------------------------ Media Hover & Expand

    def _on_thumb_enter(self, _w, event: Gdk.EventCrossing) -> bool:
        if not self._expanded and self._on_media_hover is not None and self.post.has_media:
            self._on_media_hover(self.post, event.x_root, event.y_root)
        return False

    def _on_thumb_motion(self, _w, event: Gdk.EventMotion) -> bool:
        if not self._expanded and self._on_media_hover is not None and self.post.has_media:
            self._on_media_hover(self.post, event.x_root, event.y_root)
        return False

    def _on_thumb_leave(self, _w, event: Gdk.EventCrossing) -> bool:
        if event.detail == Gdk.NotifyType.INFERIOR:
            return False
        if self._on_media_leave is not None:
            self._on_media_leave()
        return False

    def _on_thumb_click(self, _widget, event) -> bool:
        if event.button in (1, 2) and self._on_media_leave is not None:
            self._on_media_leave()
        if event.button == 1:
            self.expand_media()
            return True
        if event.button == 2 and self.post.media_url:
            webbrowser.open(self.post.media_url)
            return True
        return False

    def expand_media(self) -> None:
        if self._is_preview or not self.post.has_media or self._expanded or self._loading_media:
            return
        url = self.post.media_url
        if not url or self._media_slot is None:
            return

        self._loading_media = True
        self._media_cancel = threading.Event()

        self._status_lbl = Gtk.Label(
            label="Loading video…" if self.post.is_video else "Loading image…"
        )
        self._status_lbl.get_style_context().add_class("chan-post-meta")
        self._status_lbl.set_xalign(0.0)
        self._media_slot.pack_start(self._status_lbl, False, False, 2)
        self._status_lbl.show()

        max_w = self._get_max_media_width() if self._get_max_media_width else 820
        max_w = max(320, min(max_w, 1280))
        max_h = 860

        if self.post.is_video:
            self._media.load_video_file(
                url,
                on_done=lambda path, err: self._on_video_ready(path, err, max_w),
                cancel_event=self._media_cancel,
            )
        else:
            self._media.load_full_image(
                url,
                max_w=max_w,
                max_h=max_h,
                is_gif=self.post.is_gif,
                on_done=self._on_full_image_ready,
                cancel_event=self._media_cancel,
            )

    def _on_full_image_ready(
        self,
        media_obj: Optional[object],
        _path: Optional[Path],
        err: Optional[str],
    ) -> None:
        self._loading_media = False
        if self._media_slot is None:
            return
        if err or media_obj is None:
            if self._status_lbl is not None:
                self._status_lbl.set_text(f"Failed to load: {err or 'decode error'}")
            return

        self._expanded = True
        self._clear_media_slot()
        self._body_container.set_orientation(Gtk.Orientation.VERTICAL)
        self._apply_blockquote_margins()

        img = Gtk.Image()
        if isinstance(media_obj, GdkPixbuf.PixbufAnimation):
            img.set_from_animation(media_obj)
        else:
            img.set_from_pixbuf(media_obj)

        eb = Gtk.EventBox()
        eb.add(img)
        eb.connect("button-press-event", self._on_expanded_image_click)
        eb.connect("realize", self._set_hand_cursor)
        self._full_image_widget = eb

        self._media_slot.pack_start(eb, False, False, 2)
        self._media_slot.show_all()

    def _on_video_ready(self, path: Optional[Path], err: Optional[str], max_w: int) -> None:
        self._loading_media = False
        if self._media_slot is None:
            return
        if err or path is None:
            if self._status_lbl is not None:
                self._status_lbl.set_text(f"Failed to load video: {err or 'download error'}")
            return

        self._expanded = True
        self._clear_media_slot()
        self._body_container.set_orientation(Gtk.Orientation.VERTICAL)
        self._apply_blockquote_margins()

        vol = self._get_volume() if self._get_volume is not None else 0.5
        player = InlineVideoPlayer(
            file_path=path,
            natural_w=self.post.w,
            natural_h=self.post.h,
            max_w=min(max_w, 900),
            max_h=600,
            volume=vol,
            on_volume_change=self._on_volume_change,
            on_close=self.collapse_media,
        )
        self._video_player = player
        self._media_slot.pack_start(player, False, False, 2)
        self._media_slot.show_all()

    def _on_expanded_image_click(self, _widget, event) -> bool:
        if event.button in (1, 2):
            self.collapse_media()
            return True
        return False

    def collapse_media(self) -> None:
        """Collapse expanded image/video back to thumbnail and immediately free full-res memory."""
        for child in self._inlined_posts.values():
            child.collapse_media()
        if self._media_cancel is not None:
            self._media_cancel.set()
            self._media_cancel = None
        self._loading_media = False
        if not self._expanded:
            if self._status_lbl is not None and self._media_slot is not None:
                self._media_slot.remove(self._status_lbl)
                self._status_lbl.destroy()
                self._status_lbl = None
            return
        self._expanded = False
        self._stop_video()
        self._full_image_widget = None
        self._build_collapsed_thumb()
        self._apply_blockquote_margins()

    def _stop_video(self) -> None:
        if self._video_player is not None:
            self._video_player.stop()
            self._video_player = None

    def _clear_media_slot(self) -> None:
        self._stop_video()
        self._thumb_image = None
        self._thumb_eventbox = None
        self._status_lbl = None
        self._full_image_widget = None
        if self._media_slot is not None:
            for child in self._media_slot.get_children():
                self._media_slot.remove(child)
                child.destroy()

    def _on_save_clicked(self, _btn) -> None:
        url = self.post.media_url
        if not url:
            return
        toplevel = self.get_toplevel()
        parent = toplevel if isinstance(toplevel, Gtk.Window) else None
        dialog = Gtk.FileChooserDialog(
            title="Save Media",
            parent=parent,
            action=Gtk.FileChooserAction.SAVE,
        )
        dialog.add_buttons(
            Gtk.STOCK_CANCEL,
            Gtk.ResponseType.CANCEL,
            Gtk.STOCK_SAVE,
            Gtk.ResponseType.OK,
        )
        dialog.set_do_overwrite_confirmation(True)
        dialog.set_current_name(self.post.display_filename or f"{self.post.tim}{self.post.ext}")
        resp = dialog.run()
        dest = dialog.get_filename() if resp == Gtk.ResponseType.OK else None
        dialog.destroy()
        if not dest:
            return

        def copy_worker() -> None:
            try:
                src = self._media.api.download_media(url, category="media")
                if src is not None:
                    shutil.copyfile(src, dest)
            except Exception:
                pass

        threading.Thread(target=copy_worker, daemon=True).start()

    def update_backlinks(self, backlinks: List[int]) -> None:
        self._backlinks = list(backlinks)
        if self._backlinks_view is not None:
            self._backlinks_view.set_backlinks(backlinks)

    def update_all_backlinks(self, backlinks_map: Dict[int, List[int]]) -> None:
        self.update_backlinks(backlinks_map.get(self.post.no, []))
        for no, child in self._inlined_posts.items():
            child.update_all_backlinks(backlinks_map)

    def set_highlighted(self, highlighted: bool) -> None:
        ctx = self.get_style_context()
        if highlighted:
            ctx.add_class("chan-post-highlight")
        else:
            ctx.remove_class("chan-post-highlight")

    def apply_theme(self, theme: ThemePalette) -> None:
        self._theme = theme
        if self._comment_view is not None:
            self._comment_view.apply_theme(theme)
        if self._backlinks_view is not None:
            self._backlinks_view.apply_theme(theme)
        for child in self._inlined_posts.values():
            child.apply_theme(theme)

    def apply_zoom(self, zoom: float) -> None:
        new_z = max(0.5, min(2.5, float(zoom)))
        if abs(new_z - self._zoom) < 1e-4:
            return
        self._zoom = new_z
        self._body_container.set_spacing(max(12, int(round(18 * new_z))))
        self._apply_blockquote_margins()
        if self._comment_view is not None:
            self._comment_view.queue_resize()
        if self._backlinks_view is not None:
            self._backlinks_view.queue_resize()
        if self.post.has_media and not self._expanded and not self._is_preview:
            self._thumb_pixbuf = None
            self._build_collapsed_thumb()
        for child in self._inlined_posts.values():
            child.apply_zoom(new_z)

    def matches_query(self, query_lower: str) -> bool:
        if not query_lower:
            return True
        p = self.post
        haystack = f"{p.no} {p.sub} {p.name} {p.trip} {p.poster_id} {p.filename} {p.com}".lower()
        return query_lower in haystack

    def _on_destroy(self, *_args) -> None:
        if self._media_cancel is not None:
            self._media_cancel.set()
        self._stop_video()
        self._inlined_posts.clear()
        self._thumb_pixbuf = None
