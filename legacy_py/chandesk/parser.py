"""Parser for 4chan HTML post comments into structured render tokens."""

from __future__ import annotations

from dataclasses import dataclass
import html
from html.parser import HTMLParser
import re
from typing import Dict, Iterable, List, Optional, Set


URL_RE = re.compile(r"(https?://[^\s<>\"']+)")
QUOTELINK_RE = re.compile(r"^>>(\d+)$")
CROSSLINK_RE = re.compile(r"^>>>/([a-z0-9]+)/(\d*)$", re.IGNORECASE)
HREF_POST_RE = re.compile(r"#p(\d+)$")
HREF_CROSS_RE = re.compile(r"^/([a-z0-9]+)/thread/(\d+)(?:#p(\d+))?", re.IGNORECASE)
HREF_BOARD_RE = re.compile(r"^/([a-z0-9]+)/$", re.IGNORECASE)
STRIP_TAGS_RE = re.compile(r"<[^>]+>")


@dataclass(slots=True)
class Token:
    kind: str  # 'text', 'quote', 'quotelink', 'crosslink', 'deadlink', 'spoiler', 'code', 'url', 'bold', 'newline'
    text: str
    target_no: Optional[int] = None
    target_board: Optional[str] = None
    target_thread: Optional[int] = None
    url: Optional[str] = None
    spoiler_id: Optional[int] = None


class _CommentHTMLParser(HTMLParser):
    def __init__(self) -> None:
        super().__init__(convert_charrefs=True)
        self.tokens: List[Token] = []
        self._stack: List[tuple[str, dict]] = []
        self._spoiler_counter = 0
        self._active_spoiler_id: Optional[int] = None

    def handle_starttag(self, tag: str, attrs: list[tuple[str, Optional[str]]]) -> None:
        attr_map = {k: (v or "") for k, v in attrs}
        if tag == "br":
            self.tokens.append(Token("newline", "\n"))
            return
        if tag == "wbr":
            return
        if tag == "s":
            self._spoiler_counter += 1
            self._active_spoiler_id = self._spoiler_counter
        self._stack.append((tag, attr_map))

    def handle_endtag(self, tag: str) -> None:
        for i in range(len(self._stack) - 1, -1, -1):
            if self._stack[i][0] == tag:
                self._stack.pop(i)
                break
        if tag == "s":
            self._active_spoiler_id = None

    def handle_data(self, data: str) -> None:
        if not data:
            return

        # Determine active formatting context from stack (innermost wins for links)
        in_quote = False
        in_deadlink = False
        in_spoiler = False
        in_code = False
        in_bold = False
        link_attrs: Optional[dict] = None

        for tag, attrs in self._stack:
            cls = attrs.get("class", "")
            classes = cls.split()
            if tag == "a":
                link_attrs = attrs
            elif tag == "span":
                if "quote" in classes:
                    in_quote = True
                if "deadlink" in classes:
                    in_deadlink = True
            elif tag == "s":
                in_spoiler = True
            elif tag in ("pre", "code"):
                in_code = True
            elif tag in ("b", "strong"):
                in_bold = True

        if link_attrs is not None:
            href = link_attrs.get("href", "")
            cls = link_attrs.get("class", "")
            if "quotelink" in cls or QUOTELINK_RE.match(data.strip()):
                m_post = HREF_POST_RE.search(href)
                m_cross = HREF_CROSS_RE.match(href)
                m_board = HREF_BOARD_RE.match(href)
                m_txt_q = QUOTELINK_RE.match(data.strip())
                m_txt_c = CROSSLINK_RE.match(data.strip())

                if m_cross:
                    board = m_cross.group(1)
                    thread_no = int(m_cross.group(2))
                    post_no = int(m_cross.group(3)) if m_cross.group(3) else thread_no
                    self.tokens.append(
                        Token(
                            "crosslink",
                            data,
                            target_no=post_no,
                            target_board=board,
                            target_thread=thread_no,
                            spoiler_id=self._active_spoiler_id if in_spoiler else None,
                        )
                    )
                    return
                if m_board or (m_txt_c and not m_txt_c.group(2)):
                    board = m_board.group(1) if m_board else m_txt_c.group(1)
                    self.tokens.append(
                        Token(
                            "crosslink",
                            data,
                            target_board=board,
                            spoiler_id=self._active_spoiler_id if in_spoiler else None,
                        )
                    )
                    return
                if m_post or m_txt_q:
                    target_no = int(m_post.group(1)) if m_post else int(m_txt_q.group(1))
                    self.tokens.append(
                        Token(
                            "quotelink",
                            data,
                            target_no=target_no,
                            spoiler_id=self._active_spoiler_id if in_spoiler else None,
                        )
                    )
                    return
            if href.startswith(("http://", "https://")):
                self.tokens.append(Token("url", data, url=href))
                return

        if in_deadlink:
            self.tokens.append(Token("deadlink", data))
            return

        if in_code:
            self.tokens.append(Token("code", data))
            return

        if in_spoiler:
            self.tokens.append(Token("spoiler", data, spoiler_id=self._active_spoiler_id))
            return

        base_kind = "quote" if in_quote else ("bold" if in_bold else "text")
        self._emit_with_urls(data, base_kind)

    def _emit_with_urls(self, text: str, base_kind: str) -> None:
        pos = 0
        for m in URL_RE.finditer(text):
            if m.start() > pos:
                self.tokens.append(Token(base_kind, text[pos : m.start()]))
            url_str = m.group(1)
            # Strip trailing punctuation commonly not part of URLs
            stripped = url_str.rstrip(".,;:!?)]")
            trailing = url_str[len(stripped) :]
            if stripped:
                self.tokens.append(Token("url", stripped, url=stripped))
            if trailing:
                self.tokens.append(Token(base_kind, trailing))
            pos = m.end()
        if pos < len(text):
            self.tokens.append(Token(base_kind, text[pos:]))


def parse_comment(com_html: str) -> List[Token]:
    """Parse 4chan HTML comment into render tokens."""
    if not com_html:
        return []
    # Strip <wbr> word-break hints before parsing so long URLs stay contiguous
    cleaned = com_html.replace("<wbr>", "").replace("<wbr/>", "").replace("<wbr />", "")
    parser = _CommentHTMLParser()
    parser.feed(cleaned)
    parser.close()
    return parser.tokens


def extract_quoted_post_nos(com_html: str) -> List[int]:
    """Extract unique in-thread quoted post numbers from raw 4chan comment HTML."""
    if not com_html or "quotelink" not in com_html:
        return []
    tokens = parse_comment(com_html)
    seen: Set[int] = set()
    result: List[int] = []
    for tok in tokens:
        if tok.kind == "quotelink" and tok.target_no is not None and tok.target_no not in seen:
            seen.add(tok.target_no)
            result.append(tok.target_no)
    return result


def build_backlinks(posts: Iterable) -> Dict[int, List[int]]:
    """Build mapping target_post_no -> [quoting_post_no, ...] for posts in a thread."""
    valid_nos = {p.no for p in posts}
    backlinks: Dict[int, List[int]] = {}
    for p in posts:
        for target in extract_quoted_post_nos(p.com):
            if target in valid_nos and target != p.no:
                lst = backlinks.setdefault(target, [])
                if p.no not in lst:
                    lst.append(p.no)
    return backlinks


def strip_html_excerpt(com_html: str, max_chars: int = 180) -> str:
    """Convert raw 4chan HTML comment to a clean plain-text excerpt for catalog cards."""
    if not com_html:
        return ""
    text = com_html.replace("<br>", "\n").replace("<br/>", "\n").replace("<br />", "\n")
    text = STRIP_TAGS_RE.sub("", text)
    text = html.unescape(text)
    lines = [line.strip() for line in text.splitlines() if line.strip()]
    joined = "\n".join(lines)
    if len(joined) > max_chars:
        return joined[: max_chars - 1].rstrip() + "…"
    return joined
