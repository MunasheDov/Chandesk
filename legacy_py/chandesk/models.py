"""Lightweight data models for boards, posts, and threads."""

from __future__ import annotations

from dataclasses import dataclass, field
import html
from typing import Dict, List, Optional


@dataclass(slots=True)
class Board:
    code: str
    title: str
    ws_board: bool
    meta_description: str = ""
    per_page: int = 15
    pages: int = 10
    bump_limit: int = 300
    image_limit: int = 150

    @classmethod
    def from_api(cls, data: dict) -> "Board":
        return cls(
            code=str(data.get("board", "")),
            title=html.unescape(str(data.get("title", ""))),
            ws_board=bool(data.get("ws_board", 0)),
            meta_description=html.unescape(str(data.get("meta_description", ""))),
            per_page=int(data.get("per_page", 15)),
            pages=int(data.get("pages", 10)),
            bump_limit=int(data.get("bump_limit", 300)),
            image_limit=int(data.get("image_limit", 150)),
        )


@dataclass(slots=True)
class Post:
    board: str
    no: int
    resto: int
    time: int
    now: str
    name: str = "Anonymous"
    trip: str = ""
    poster_id: str = ""
    capcode: str = ""
    country: str = ""
    country_name: str = ""
    sub: str = ""
    com: str = ""
    tim: Optional[int] = None
    filename: str = ""
    ext: str = ""
    fsize: int = 0
    w: int = 0
    h: int = 0
    tn_w: int = 0
    tn_h: int = 0
    spoiler: bool = False
    filedeleted: bool = False
    sticky: bool = False
    closed: bool = False
    archived: bool = False
    replies: int = 0
    images: int = 0
    unique_ips: int = 0
    page: int = 0
    bump_index: int = 0
    last_modified: int = 0

    @property
    def is_op(self) -> bool:
        return self.resto == 0

    @property
    def has_media(self) -> bool:
        return self.tim is not None and bool(self.ext) and not self.filedeleted

    @property
    def is_video(self) -> bool:
        return self.ext.lower() in (".webm", ".mp4")

    @property
    def is_gif(self) -> bool:
        return self.ext.lower() == ".gif"

    @property
    def thumb_url(self) -> Optional[str]:
        if not self.has_media:
            return None
        return f"https://i.4cdn.org/{self.board}/{self.tim}s.jpg"

    @property
    def media_url(self) -> Optional[str]:
        if not self.has_media:
            return None
        return f"https://i.4cdn.org/{self.board}/{self.tim}{self.ext}"

    @property
    def display_filename(self) -> str:
        if not self.filename:
            return f"{self.tim}{self.ext}" if self.tim else ""
        return f"{self.filename}{self.ext}"

    @property
    def formatted_size(self) -> str:
        size = self.fsize
        if size < 1024:
            return f"{size} B"
        if size < 1024 * 1024:
            return f"{size / 1024:.0f} KB"
        return f"{size / (1024 * 1024):.2f} MB"

    @classmethod
    def from_api(cls, board: str, data: dict, page: int = 0, bump_index: int = 0) -> "Post":
        return cls(
            board=board,
            no=int(data.get("no", 0)),
            resto=int(data.get("resto", 0)),
            time=int(data.get("time", 0)),
            now=html.unescape(str(data.get("now", ""))),
            name=html.unescape(str(data.get("name", "Anonymous"))),
            trip=html.unescape(str(data.get("trip", ""))),
            poster_id=str(data.get("id", "")),
            capcode=str(data.get("capcode", "")),
            country=str(data.get("country", "")),
            country_name=html.unescape(str(data.get("country_name", ""))),
            sub=html.unescape(str(data.get("sub", ""))),
            com=str(data.get("com", "")),
            tim=data.get("tim"),
            filename=html.unescape(str(data.get("filename", ""))),
            ext=str(data.get("ext", "")),
            fsize=int(data.get("fsize", 0)),
            w=int(data.get("w", 0)),
            h=int(data.get("h", 0)),
            tn_w=int(data.get("tn_w", 0)),
            tn_h=int(data.get("tn_h", 0)),
            spoiler=bool(data.get("spoiler", 0)),
            filedeleted=bool(data.get("filedeleted", 0)),
            sticky=bool(data.get("sticky", 0)),
            closed=bool(data.get("closed", 0)),
            archived=bool(data.get("archived", 0)),
            replies=int(data.get("replies", 0)),
            images=int(data.get("images", 0)),
            unique_ips=int(data.get("unique_ips", 0)),
            page=page,
            bump_index=bump_index,
            last_modified=int(data.get("last_modified", data.get("time", 0))),
        )


@dataclass
class ThreadData:
    board: str
    op_no: int
    posts: List[Post] = field(default_factory=list)
    by_no: Dict[int, Post] = field(default_factory=dict)
    backlinks: Dict[int, List[int]] = field(default_factory=dict)
    last_modified: Optional[str] = None

    @property
    def op(self) -> Optional[Post]:
        return self.posts[0] if self.posts else None
