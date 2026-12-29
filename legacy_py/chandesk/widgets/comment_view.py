"""Rich classic 4chan comment and backlink text views with hoverable quotes, spoilers, inline indicators, and links."""

from __future__ import annotations

from dataclasses import dataclass
import html
import re
from typing import Callable, Dict, Iterable, List, Optional, Set
import webbrowser

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Gdk, Gtk, Pango

from ..parser import Token, parse_comment
from ..themes import ThemePalette

_FOURCHAN_THREAD_URL_RE = re.compile(
    r"^https?://boards\.(?:4chan|4channel)\.org/([a-z0-9]+)/thread/(\d+)(?:/[^#]*)?(?:#p(\d+))?",
    re.IGNORECASE,
)
_FOURCHAN_BOARD_URL_RE = re.compile(
    r"^https?://boards\.(?:4chan|4channel)\.org/([a-z0-9]+)/(?:catalog)?/?$",
    re.IGNORECASE,
)


def render_comment_pango_markup(
    com_html: str,
    op_no: int,
    theme: ThemePalette,
    origin_no: Optional[int] = None,
) -> str:
    """Render 4chan HTML comment to Pango markup for synchronous, layout-stable hovercard labels."""
    tokens = parse_comment(com_html)
    out: List[str] = []
    for tok in tokens:
        text = tok.text
        if tok.kind == "quotelink" and tok.target_no == op_no:
            text = f"{text} (OP)"
        esc = html.escape(text)
        if tok.kind == "newline":
            out.append("\n")
        elif tok.kind == "quote":
            out.append(f'<span foreground="{theme.greentext}">{esc}</span>')
        elif tok.kind == "quotelink":
            if origin_no is not None and tok.target_no == origin_no:
                out.append(f'<span foreground="{theme.quotelink}" underline="double"><b>{esc}</b></span>')
            else:
                out.append(f'<span foreground="{theme.quotelink}" underline="single">{esc}</span>')
        elif tok.kind == "crosslink":
            out.append(f'<span foreground="{theme.quotelink}" underline="single">{esc}</span>')
        elif tok.kind == "deadlink":
            out.append(f'<span foreground="{theme.deadlink}" strikethrough="true">{esc}</span>')
        elif tok.kind == "url":
            out.append(f'<span foreground="{theme.link}" underline="single">{esc}</span>')
        elif tok.kind == "code":
            out.append(
                f'<span font_family="monospace" background="{theme.code_bg}" foreground="{theme.code_fg}">{esc}</span>'
            )
        elif tok.kind == "bold":
            out.append(f"<b>{esc}</b>")
        elif tok.kind == "spoiler":
            out.append(f'<span background="{theme.spoiler_bg}" foreground="{theme.spoiler_bg}">{esc}</span>')
        else:
            out.append(esc)
    return "".join(out)


def render_backlinks_pango_markup(
    backlinks: Iterable[int],
    theme: ThemePalette,
    origin_no: Optional[int] = None,
) -> str:
    """Render header backlinks to Pango markup, underlining ONLY the origin post link when specified."""
    parts: List[str] = []
    for no in backlinks:
        txt = html.escape(f">>{no}")
        if origin_no is not None and no == origin_no:
            parts.append(f'<span foreground="{theme.quotelink}" underline="single">{txt}</span>')
        else:
            parts.append(f'<span foreground="{theme.quotelink}">{txt}</span>')
    return " ".join(parts)


@dataclass(slots=True)
class _Span:
    start: int
    end: int
    kind: str  # 'quotelink', 'crosslink', 'url', 'spoiler'
    target_no: Optional[int] = None
    target_board: Optional[str] = None
    target_thread: Optional[int] = None
    url: Optional[str] = None
    spoiler_id: Optional[int] = None


class CommentView(Gtk.TextView):
    """Read-only selectable Gtk.TextView supporting greentext, quotelinks, spoilers, code, and URLs."""

    def __init__(
        self,
        com_html: str,
        op_no: int,
        theme: ThemePalette,
        post_no: Optional[int] = None,
        origin_no: Optional[int] = None,
        on_quote_hover: Optional[Callable[[Optional[int], Optional[int], float, float], None]] = None,
        on_quote_click: Optional[Callable[[int, bool, bool], None]] = None,
        on_crosslink_click: Optional[Callable[[str, Optional[int], Optional[int], bool], None]] = None,
        interactive: bool = True,
    ) -> None:
        super().__init__()
        self._op_no = op_no
        self._post_no = post_no
        self._origin_no = origin_no
        self._theme = theme
        self._on_quote_hover = on_quote_hover
        self._on_quote_click = on_quote_click
        self._on_crosslink_click = on_crosslink_click
        self._interactive = interactive

        self.set_editable(False)
        self.set_cursor_visible(False)
        self.set_wrap_mode(Gtk.WrapMode.WORD_CHAR)
        self.set_left_margin(2)
        self.set_right_margin(2)
        self.set_top_margin(2)
        self.set_bottom_margin(2)
        self.set_hexpand(True)
        if not interactive:
            self.set_can_focus(False)
        self.get_style_context().add_class("chan-comment-tv")

        self._spans: List[_Span] = []
        self._spoiler_tags: Dict[int, Gtk.TextTag] = {}
        self._pinned_spoilers: Set[int] = set()
        self._inlined_nos: Set[int] = set()
        self._hovered_spoiler_id: Optional[int] = None
        self._hovered_quote_no: Optional[int] = None
        self._is_hand_cursor = False
        self._cached_nat_width: Optional[int] = None

        self._buf = self.get_buffer()
        self._setup_tags(theme)
        self._populate(parse_comment(com_html))
        self.connect("style-updated", self._on_style_updated)

        if interactive:
            self.add_events(
                Gdk.EventMask.POINTER_MOTION_MASK
                | Gdk.EventMask.ENTER_NOTIFY_MASK
                | Gdk.EventMask.LEAVE_NOTIFY_MASK
                | Gdk.EventMask.BUTTON_PRESS_MASK
                | Gdk.EventMask.BUTTON_RELEASE_MASK
            )
            self.connect("enter-notify-event", self._on_motion)
            self.connect("motion-notify-event", self._on_motion)
            self.connect("leave-notify-event", self._on_leave)
            self.connect("button-press-event", self._on_button_press)
            self.connect("button-release-event", self._on_button_release)

    def _setup_tags(self, theme: ThemePalette) -> None:
        buf = self._buf
        self._tag_quote = buf.create_tag("quote", foreground=theme.greentext)
        self._tag_quotelink = buf.create_tag(
            "quotelink",
            foreground=theme.quotelink,
            underline=Pango.Underline.SINGLE,
        )
        self._tag_quotelink_origin = buf.create_tag(
            "quotelink_origin",
            foreground=theme.quotelink,
            underline=Pango.Underline.DOUBLE,
            weight=Pango.Weight.BOLD,
        )
        self._tag_quotelink_inlined = buf.create_tag(
            "quotelink_inlined",
            style=Pango.Style.ITALIC,
        )
        self._tag_crosslink = buf.create_tag(
            "crosslink",
            foreground=theme.quotelink,
            underline=Pango.Underline.SINGLE,
        )
        self._tag_deadlink = buf.create_tag(
            "deadlink",
            foreground=theme.deadlink,
            strikethrough=True,
        )
        self._tag_url = buf.create_tag(
            "url",
            foreground=theme.link,
            underline=Pango.Underline.SINGLE,
        )
        self._tag_code = buf.create_tag(
            "code",
            family="monospace",
            background=theme.code_bg,
            foreground=theme.code_fg,
        )
        self._tag_bold = buf.create_tag("bold", weight=Pango.Weight.BOLD)

    def _on_style_updated(self, *_args) -> None:
        self._cached_nat_width = None

    def _measure_natural_width(self) -> int:
        if self._cached_nat_width is not None:
            return self._cached_nat_width
        start, end = self._buf.get_bounds()
        text = self._buf.get_text(start, end, False)
        if not text:
            self._cached_nat_width = 80
            return 80
        layout = self.create_pango_layout("")
        max_w = 0
        for line in text.splitlines():
            if not line:
                continue
            sample = line[:420]
            layout.set_text(sample, -1)
            lw, _lh = layout.get_pixel_size()
            if lw > max_w:
                max_w = lw
        nat = max(120, min(3200, max_w + 28))
        self._cached_nat_width = nat
        return nat

    def do_get_preferred_width(self) -> tuple[int, int]:
        min_w, nat_w = Gtk.TextView.do_get_preferred_width(self)
        measured = self._measure_natural_width()
        return (min(min_w, 80), max(nat_w, measured))

    def set_inlined_nos(self, nos: Set[int]) -> None:
        self._inlined_nos = set(nos)
        buf = self._buf
        start, end = buf.get_bounds()
        buf.remove_tag(self._tag_quotelink_inlined, start, end)
        for sp in self._spans:
            if sp.kind == "quotelink" and sp.target_no in self._inlined_nos:
                buf.apply_tag(
                    self._tag_quotelink_inlined,
                    buf.get_iter_at_offset(sp.start),
                    buf.get_iter_at_offset(sp.end),
                )

    def apply_theme(self, theme: ThemePalette) -> None:
        self._theme = theme
        self._tag_quote.set_property("foreground", theme.greentext)
        self._tag_quotelink.set_property("foreground", theme.quotelink)
        self._tag_quotelink_origin.set_property("foreground", theme.quotelink)
        self._tag_crosslink.set_property("foreground", theme.quotelink)
        self._tag_deadlink.set_property("foreground", theme.deadlink)
        self._tag_url.set_property("foreground", theme.link)
        self._tag_code.set_property("background", theme.code_bg)
        self._tag_code.set_property("foreground", theme.code_fg)
        for sid, tag in self._spoiler_tags.items():
            tag.set_property("background", theme.spoiler_bg)
            revealed = sid in self._pinned_spoilers or sid == self._hovered_spoiler_id
            tag.set_property("foreground", theme.spoiler_fg_revealed if revealed else theme.spoiler_bg)

    def _get_spoiler_tag(self, spoiler_id: int) -> Gtk.TextTag:
        tag = self._spoiler_tags.get(spoiler_id)
        if tag is None:
            tag = self._buf.create_tag(
                f"spoiler_{spoiler_id}",
                background=self._theme.spoiler_bg,
                foreground=self._theme.spoiler_bg,
            )
            self._spoiler_tags[spoiler_id] = tag
        return tag

    def _populate(self, tokens: List[Token]) -> None:
        buf = self._buf
        for tok in tokens:
            start_offset = buf.get_char_count()
            text = tok.text
            if tok.kind == "quotelink" and tok.target_no == self._op_no:
                text = f"{text} (OP)"
            end_iter = buf.get_end_iter()
            buf.insert(end_iter, text)
            end_offset = buf.get_char_count()

            s_iter = buf.get_iter_at_offset(start_offset)
            e_iter = buf.get_iter_at_offset(end_offset)

            if tok.kind == "quote":
                buf.apply_tag(self._tag_quote, s_iter, e_iter)
            elif tok.kind == "quotelink":
                if self._origin_no is not None and tok.target_no == self._origin_no:
                    buf.apply_tag(self._tag_quotelink_origin, s_iter, e_iter)
                else:
                    buf.apply_tag(self._tag_quotelink, s_iter, e_iter)
                self._spans.append(_Span(start_offset, end_offset, "quotelink", target_no=tok.target_no))
            elif tok.kind == "crosslink":
                buf.apply_tag(self._tag_crosslink, s_iter, e_iter)
                self._spans.append(
                    _Span(
                        start_offset,
                        end_offset,
                        "crosslink",
                        target_no=tok.target_no,
                        target_board=tok.target_board,
                        target_thread=tok.target_thread,
                    )
                )
            elif tok.kind == "deadlink":
                buf.apply_tag(self._tag_deadlink, s_iter, e_iter)
            elif tok.kind == "url":
                buf.apply_tag(self._tag_url, s_iter, e_iter)
                self._spans.append(_Span(start_offset, end_offset, "url", url=tok.url))
            elif tok.kind == "code":
                buf.apply_tag(self._tag_code, s_iter, e_iter)
            elif tok.kind == "bold":
                buf.apply_tag(self._tag_bold, s_iter, e_iter)
            elif tok.kind == "spoiler" and tok.spoiler_id is not None:
                stag = self._get_spoiler_tag(tok.spoiler_id)
                buf.apply_tag(stag, s_iter, e_iter)
                self._spans.append(_Span(start_offset, end_offset, "spoiler", spoiler_id=tok.spoiler_id))

            if tok.spoiler_id is not None and tok.kind != "spoiler":
                stag = self._get_spoiler_tag(tok.spoiler_id)
                buf.apply_tag(stag, s_iter, e_iter)
                self._spans.append(_Span(start_offset, end_offset, "spoiler", spoiler_id=tok.spoiler_id))

    def _event_to_buffer_coords(self, event) -> tuple[int, int]:
        win_type = Gtk.TextWindowType.WIDGET
        text_win = self.get_window(Gtk.TextWindowType.TEXT)
        if text_win is not None and getattr(event, "window", None) == text_win:
            win_type = Gtk.TextWindowType.TEXT
        return self.window_to_buffer_coords(win_type, int(event.x), int(event.y))

    def _span_at(self, x: float, y: float, event=None) -> Optional[_Span]:
        if not self._spans:
            return None
        if event is not None:
            bx, by = self._event_to_buffer_coords(event)
        else:
            bx, by = self.window_to_buffer_coords(Gtk.TextWindowType.WIDGET, int(x), int(y))
        found, it = self.get_iter_at_location(bx, by)
        if not found:
            # Tolerate 2px edge around glyphs / underlines
            for dy in (-2, 2):
                found, it = self.get_iter_at_location(bx, by + dy)
                if found:
                    break
        if not found:
            return None
        offset = it.get_offset()
        spoiler_hit: Optional[_Span] = None
        for sp in self._spans:
            if sp.start <= offset < sp.end:
                if sp.kind != "spoiler":
                    return sp
                spoiler_hit = sp
        return spoiler_hit

    def _set_cursor(self, hand: bool) -> None:
        if hand == self._is_hand_cursor:
            return
        win = self.get_window(Gtk.TextWindowType.TEXT)
        if win is None:
            return
        cursor = Gdk.Cursor.new_from_name(win.get_display(), "pointer" if hand else "text")
        win.set_cursor(cursor)
        self._is_hand_cursor = hand

    def _update_spoiler_hover(self, spoiler_id: Optional[int]) -> None:
        if spoiler_id == self._hovered_spoiler_id:
            return
        prev = self._hovered_spoiler_id
        self._hovered_spoiler_id = spoiler_id
        if prev is not None and prev not in self._pinned_spoilers:
            tag = self._spoiler_tags.get(prev)
            if tag is not None:
                tag.set_property("foreground", self._theme.spoiler_bg)
        if spoiler_id is not None:
            tag = self._spoiler_tags.get(spoiler_id)
            if tag is not None:
                tag.set_property("foreground", self._theme.spoiler_fg_revealed)

    def _on_motion(self, _widget, event) -> bool:
        sp = self._span_at(event.x, event.y, event=event)
        if sp is not None and sp.kind in ("quotelink", "crosslink", "url"):
            self._set_cursor(True)
        else:
            self._set_cursor(False)

        spoiler_id = sp.spoiler_id if (sp is not None and sp.kind == "spoiler") else None
        self._update_spoiler_hover(spoiler_id)

        quote_no = sp.target_no if (sp is not None and sp.kind == "quotelink") else None
        if quote_no != self._hovered_quote_no:
            self._hovered_quote_no = quote_no
            if self._on_quote_hover is not None:
                self._on_quote_hover(quote_no, self._post_no, event.x_root, event.y_root)
        elif quote_no is not None and self._on_quote_hover is not None:
            self._on_quote_hover(quote_no, self._post_no, event.x_root, event.y_root)
        return False

    def _on_leave(self, _widget, event) -> bool:
        if getattr(event, "detail", None) == Gdk.NotifyType.INFERIOR:
            return False
        self._set_cursor(False)
        self._update_spoiler_hover(None)
        if self._hovered_quote_no is not None:
            self._hovered_quote_no = None
            if self._on_quote_hover is not None:
                self._on_quote_hover(None, None, 0, 0)
        return False

    def _on_button_press(self, _widget, event: Gdk.EventButton) -> bool:
        if event.button in (8, 9):
            top = self.get_toplevel()
            if event.button == 8 and hasattr(top, "go_back"):
                top.go_back()
                return True
            if event.button == 9 and hasattr(top, "go_forward"):
                top.go_forward()
                return True
        if event.button != 2:
            return False
        sp = self._span_at(event.x, event.y, event=event)
        if sp is None:
            return False
        return self._activate_span(sp, new_tab=True, jump_only=False)

    def _on_button_release(self, _widget, event: Gdk.EventButton) -> bool:
        if event.button != 1:
            return False
        if self._buf.get_has_selection():
            return False
        sp = self._span_at(event.x, event.y, event=event)
        if sp is None:
            return False
        jump_only = bool(event.state & (Gdk.ModifierType.SHIFT_MASK | Gdk.ModifierType.CONTROL_MASK))
        return self._activate_span(sp, new_tab=False, jump_only=jump_only)

    def _activate_span(self, sp: _Span, new_tab: bool, jump_only: bool) -> bool:
        if sp.kind == "quotelink" and sp.target_no is not None:
            if self._on_quote_hover is not None:
                self._on_quote_hover(None, None, 0, 0)
            if self._on_quote_click is not None:
                self._on_quote_click(sp.target_no, new_tab, jump_only)
            return True
        if sp.kind == "crosslink" and sp.target_board is not None:
            if self._on_crosslink_click is not None:
                self._on_crosslink_click(sp.target_board, sp.target_thread, sp.target_no, new_tab)
            return True
        if sp.kind == "url" and sp.url:
            m_th = _FOURCHAN_THREAD_URL_RE.match(sp.url)
            if m_th and self._on_crosslink_click is not None:
                board = m_th.group(1).lower()
                thread_no = int(m_th.group(2))
                post_no = int(m_th.group(3)) if m_th.group(3) else None
                self._on_crosslink_click(board, thread_no, post_no, new_tab)
                return True
            m_bd = _FOURCHAN_BOARD_URL_RE.match(sp.url)
            if m_bd and self._on_crosslink_click is not None:
                self._on_crosslink_click(m_bd.group(1).lower(), None, None, new_tab)
                return True
            webbrowser.open(sp.url)
            return True
        if not new_tab and sp.kind == "spoiler" and sp.spoiler_id is not None:
            sid = sp.spoiler_id
            if sid in self._pinned_spoilers:
                self._pinned_spoilers.remove(sid)
            else:
                self._pinned_spoilers.add(sid)
            tag = self._spoiler_tags.get(sid)
            if tag is not None:
                revealed = sid in self._pinned_spoilers or sid == self._hovered_spoiler_id
                tag.set_property("foreground", self._theme.spoiler_fg_revealed if revealed else self._theme.spoiler_bg)
            return True
        return False


class BacklinksView(Gtk.TextView):
    """Compact Gtk.TextView displaying clickable & hoverable header backlinks (>>12345 >>12346).

    Matches classic 4chanX: backlinks have no underline by default; hovered or inlined
    links are underlined/styled for clear feedback.
    """

    def __init__(
        self,
        theme: ThemePalette,
        post_no: Optional[int] = None,
        on_quote_hover: Optional[Callable[[Optional[int], Optional[int], float, float], None]] = None,
        on_quote_click: Optional[Callable[[int, bool, bool], None]] = None,
        interactive: bool = True,
    ) -> None:
        super().__init__()
        self._theme = theme
        self._post_no = post_no
        self._on_quote_hover = on_quote_hover
        self._on_quote_click = on_quote_click
        self._spans: List[tuple[int, int, int]] = []  # (start, end, post_no)
        self._inlined_nos: Set[int] = set()
        self._hovered_no: Optional[int] = None
        self._is_hand = False
        self._cached_nat_width: Optional[int] = None
        self._cached_line_height: Optional[int] = None

        self.set_editable(False)
        self.set_cursor_visible(False)
        self.set_wrap_mode(Gtk.WrapMode.WORD)
        self.set_hexpand(True)
        self.set_valign(Gtk.Align.FILL)
        self.set_left_margin(2)
        self.set_right_margin(2)
        self.set_top_margin(1)
        self.set_bottom_margin(1)
        if not interactive:
            self.set_can_focus(False)
        self.get_style_context().add_class("chan-backlinks-tv")

        self._buf = self.get_buffer()
        self._tag = self._buf.create_tag(
            "backlink",
            foreground=theme.quotelink,
            underline=Pango.Underline.NONE,
        )
        self._tag_hover = self._buf.create_tag(
            "backlink_hover",
            underline=Pango.Underline.SINGLE,
        )
        self._tag_inlined = self._buf.create_tag(
            "backlink_inlined",
            underline=Pango.Underline.SINGLE,
            style=Pango.Style.ITALIC,
        )
        self.connect("style-updated", self._on_style_updated)

        if interactive:
            self.add_events(
                Gdk.EventMask.POINTER_MOTION_MASK
                | Gdk.EventMask.ENTER_NOTIFY_MASK
                | Gdk.EventMask.LEAVE_NOTIFY_MASK
                | Gdk.EventMask.BUTTON_PRESS_MASK
                | Gdk.EventMask.BUTTON_RELEASE_MASK
            )
            self.connect("enter-notify-event", self._on_motion)
            self.connect("motion-notify-event", self._on_motion)
            self.connect("leave-notify-event", self._on_leave)
            self.connect("button-press-event", self._on_button_press)
            self.connect("button-release-event", self._on_button_release)

    def _on_style_updated(self, *_args) -> None:
        self._cached_nat_width = None
        self._cached_line_height = None

    def _measure_metrics(self) -> tuple[int, int]:
        if self._cached_nat_width is None or self._cached_line_height is None:
            start, end = self._buf.get_bounds()
            text = self._buf.get_text(start, end, False)
            if text:
                layout = self.create_pango_layout(text[:260])
                lw, lh = layout.get_pixel_size()
                self._cached_nat_width = max(60, min(900, lw + 16))
                self._cached_line_height = max(16, lh + 4)
            else:
                self._cached_nat_width = 1
                self._cached_line_height = 1
        return self._cached_nat_width, self._cached_line_height

    def do_get_preferred_width(self) -> tuple[int, int]:
        min_w, nat_w = Gtk.TextView.do_get_preferred_width(self)
        measured_w, _ = self._measure_metrics()
        return (min(min_w, 60), max(nat_w, measured_w))

    def do_get_preferred_height(self) -> tuple[int, int]:
        min_h, nat_h = Gtk.TextView.do_get_preferred_height(self)
        _, line_h = self._measure_metrics()
        if self._spans:
            return (max(min_h, line_h), max(nat_h, line_h))
        return (min_h, nat_h)

    def apply_theme(self, theme: ThemePalette) -> None:
        self._theme = theme
        self._tag.set_property("foreground", theme.quotelink)

    def set_inlined_nos(self, nos: Set[int]) -> None:
        self._inlined_nos = set(nos)
        self._refresh_span_tags()

    def _refresh_span_tags(self) -> None:
        buf = self._buf
        start, end = buf.get_bounds()
        buf.remove_tag(self._tag_hover, start, end)
        buf.remove_tag(self._tag_inlined, start, end)
        for s, e, no in self._spans:
            s_it = buf.get_iter_at_offset(s)
            e_it = buf.get_iter_at_offset(e)
            if no in self._inlined_nos:
                buf.apply_tag(self._tag_inlined, s_it, e_it)
            elif no == self._hovered_no:
                buf.apply_tag(self._tag_hover, s_it, e_it)

    def set_backlinks(self, post_nos: List[int]) -> None:
        self._cached_nat_width = None
        self._cached_line_height = None
        self._buf.set_text("")
        self._spans.clear()
        if not post_nos:
            self.set_no_show_all(True)
            self.hide()
            return
        self.set_no_show_all(False)
        for idx, no in enumerate(post_nos):
            if idx > 0:
                self._buf.insert(self._buf.get_end_iter(), " ")
            start = self._buf.get_char_count()
            self._buf.insert(self._buf.get_end_iter(), f">>{no}")
            end = self._buf.get_char_count()
            self._buf.apply_tag(
                self._tag,
                self._buf.get_iter_at_offset(start),
                self._buf.get_iter_at_offset(end),
            )
            self._spans.append((start, end, no))
        self._refresh_span_tags()
        self.show()

    def _event_to_buffer_coords(self, event) -> tuple[int, int]:
        win_type = Gtk.TextWindowType.WIDGET
        text_win = self.get_window(Gtk.TextWindowType.TEXT)
        if text_win is not None and getattr(event, "window", None) == text_win:
            win_type = Gtk.TextWindowType.TEXT
        return self.window_to_buffer_coords(win_type, int(event.x), int(event.y))

    def _no_at(self, x: float, y: float, event=None) -> Optional[int]:
        if not self._spans:
            return None
        if event is not None:
            bx, by = self._event_to_buffer_coords(event)
        else:
            bx, by = self.window_to_buffer_coords(Gtk.TextWindowType.WIDGET, int(x), int(y))
        found, it = self.get_iter_at_location(bx, by)
        if not found:
            for dy in (-2, 2):
                found, it = self.get_iter_at_location(bx, by + dy)
                if found:
                    break
        if not found:
            return None
        off = it.get_offset()
        for s, e, no in self._spans:
            if s <= off < e:
                return no
        return None

    def _set_cursor(self, hand: bool) -> None:
        if hand == self._is_hand:
            return
        win = self.get_window(Gtk.TextWindowType.TEXT)
        if win is None:
            return
        win.set_cursor(Gdk.Cursor.new_from_name(win.get_display(), "pointer" if hand else "default"))
        self._is_hand = hand

    def _on_motion(self, _widget, event) -> bool:
        no = self._no_at(event.x, event.y, event=event)
        self._set_cursor(no is not None)
        if no != self._hovered_no:
            self._hovered_no = no
            self._refresh_span_tags()
            if self._on_quote_hover is not None:
                self._on_quote_hover(no, self._post_no, event.x_root, event.y_root)
        elif no is not None and self._on_quote_hover is not None:
            self._on_quote_hover(no, self._post_no, event.x_root, event.y_root)
        return False

    def _on_leave(self, _widget, event) -> bool:
        if getattr(event, "detail", None) == Gdk.NotifyType.INFERIOR:
            return False
        self._set_cursor(False)
        if self._hovered_no is not None:
            self._hovered_no = None
            self._refresh_span_tags()
            if self._on_quote_hover is not None:
                self._on_quote_hover(None, None, 0, 0)
        return False

    def _on_button_press(self, _widget, event: Gdk.EventButton) -> bool:
        if event.button in (8, 9):
            top = self.get_toplevel()
            if event.button == 8 and hasattr(top, "go_back"):
                top.go_back()
                return True
            if event.button == 9 and hasattr(top, "go_forward"):
                top.go_forward()
                return True
        if event.button != 2:
            return False
        no = self._no_at(event.x, event.y, event=event)
        if no is not None:
            if self._on_quote_hover is not None:
                self._on_quote_hover(None, None, 0, 0)
            if self._on_quote_click is not None:
                self._on_quote_click(no, True, False)
            return True
        return False

    def _on_button_release(self, _widget, event: Gdk.EventButton) -> bool:
        if event.button != 1 or self._buf.get_has_selection():
            return False
        no = self._no_at(event.x, event.y, event=event)
        if no is not None:
            if self._on_quote_hover is not None:
                self._on_quote_hover(None, None, 0, 0)
            if self._on_quote_click is not None:
                jump_only = bool(event.state & (Gdk.ModifierType.SHIFT_MASK | Gdk.ModifierType.CONTROL_MASK))
                self._on_quote_click(no, False, jump_only)
            return True
        return False
