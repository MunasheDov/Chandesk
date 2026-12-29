"""Lightweight 4chan JSON API client with rate limiting, conditional caching, and bounded disk cache."""

from __future__ import annotations

from collections import OrderedDict
import hashlib
import json
import os
from pathlib import Path
import threading
import time
from typing import Dict, List, Optional, Tuple
import urllib.error
import urllib.request

from .models import Board, Post, ThreadData
from .parser import build_backlinks


API_BASE = "https://a.4cdn.org"
USER_AGENT = "ChanDesk/1.0 (Linux; GTK3)"


class FourChanAPI:
    """Thread-safe, rate-limited 4chan read-only API and media cache client."""

    def __init__(
        self,
        cache_dir: Optional[Path] = None,
        min_api_interval: float = 1.02,
        max_disk_cache_bytes: int = 160 * 1024 * 1024,
        max_mem_threads: int = 24,
    ) -> None:
        if cache_dir is None:
            xdg_cache = os.environ.get("XDG_CACHE_HOME", str(Path.home() / ".cache"))
            cache_dir = Path(xdg_cache) / "chandesk"
        self.cache_dir = Path(cache_dir)
        self.thumb_dir = self.cache_dir / "thumbs"
        self.media_dir = self.cache_dir / "media"
        self.thumb_dir.mkdir(parents=True, exist_ok=True)
        self.media_dir.mkdir(parents=True, exist_ok=True)

        self._min_api_interval = min_api_interval
        self._max_disk_cache_bytes = max_disk_cache_bytes
        self._max_mem_threads = max_mem_threads

        self._api_lock = threading.Lock()
        self._last_api_ts = 0.0

        self._cache_lock = threading.Lock()
        self._boards_cache: Optional[Tuple[float, List[Board]]] = None
        self._catalog_cache: OrderedDict[str, Tuple[float, List[Post]]] = OrderedDict()
        self._thread_cache: OrderedDict[Tuple[str, int], ThreadData] = OrderedDict()
        self._last_modified: Dict[str, str] = {}

        # Deduplicate concurrent downloads for the same URL
        self._inflight_lock = threading.Lock()
        self._inflight_events: Dict[str, threading.Event] = {}

        # Prune oversized disk cache in background once at startup
        threading.Thread(target=self.prune_disk_cache, daemon=True).start()

    def _wait_rate_limit(self) -> None:
        now = time.monotonic()
        elapsed = now - self._last_api_ts
        if elapsed < self._min_api_interval:
            time.sleep(self._min_api_interval - elapsed)
        self._last_api_ts = time.monotonic()

    def _get_json(self, path: str, use_ims: bool = False) -> Tuple[Optional[dict | list], bool, Optional[str]]:
        """Fetch JSON from a.4cdn.org. Returns (data_or_None_if_304, modified, last_modified)."""
        url = f"{API_BASE}{path}"
        headers = {"User-Agent": USER_AGENT, "Accept-Encoding": "identity"}
        if use_ims:
            with self._cache_lock:
                ims = self._last_modified.get(url)
            if ims:
                headers["If-Modified-Since"] = ims

        with self._api_lock:
            self._wait_rate_limit()
            req = urllib.request.Request(url, headers=headers)
            try:
                with urllib.request.urlopen(req, timeout=15) as resp:
                    raw = resp.read()
                    lm = resp.headers.get("Last-Modified")
                    if lm:
                        with self._cache_lock:
                            self._last_modified[url] = lm
                    return json.loads(raw.decode("utf-8")), True, lm
            except urllib.error.HTTPError as e:
                if e.code == 304:
                    return None, False, None
                raise

    def fetch_boards(self, force: bool = False) -> List[Board]:
        with self._cache_lock:
            if not force and self._boards_cache is not None:
                ts, boards = self._boards_cache
                if time.monotonic() - ts < 3600:
                    return boards

        data, _, _ = self._get_json("/boards.json")
        boards = [Board.from_api(b) for b in data.get("boards", [])]
        boards.sort(key=lambda b: b.code)
        with self._cache_lock:
            self._boards_cache = (time.monotonic(), boards)
        return boards

    def fetch_catalog(self, board: str, force: bool = False) -> List[Post]:
        with self._cache_lock:
            cached = self._catalog_cache.get(board)
            if not force and cached is not None:
                ts, threads = cached
                if time.monotonic() - ts < 60:
                    self._catalog_cache.move_to_end(board)
                    return threads

        pages_data, _, _ = self._get_json(f"/{board}/catalog.json")
        threads: List[Post] = []
        bump_idx = 0
        for page_obj in pages_data:
            page_num = int(page_obj.get("page", 1))
            for item in page_obj.get("threads", []):
                threads.append(Post.from_api(board, item, page=page_num, bump_index=bump_idx))
                bump_idx += 1

        with self._cache_lock:
            self._catalog_cache[board] = (time.monotonic(), threads)
            self._catalog_cache.move_to_end(board)
            while len(self._catalog_cache) > 8:
                self._catalog_cache.popitem(last=False)
        return threads

    def fetch_thread(
        self,
        board: str,
        thread_no: int,
        force: bool = False,
        prefer_cache: bool = False,
    ) -> Tuple[ThreadData, bool]:
        key = (board, thread_no)
        with self._cache_lock:
            cached = self._thread_cache.get(key)
            if prefer_cache and not force and cached is not None:
                self._thread_cache.move_to_end(key)
                return cached, False

        data, modified, lm = self._get_json(f"/{board}/thread/{thread_no}.json", use_ims=(cached is not None and not force))
        if not modified and cached is not None:
            return cached, False

        posts = [Post.from_api(board, p) for p in data.get("posts", [])]
        by_no = {p.no: p for p in posts}
        backlinks = build_backlinks(posts)
        thread = ThreadData(
            board=board,
            op_no=thread_no,
            posts=posts,
            by_no=by_no,
            backlinks=backlinks,
            last_modified=lm,
        )
        with self._cache_lock:
            self._thread_cache[key] = thread
            self._thread_cache.move_to_end(key)
            while len(self._thread_cache) > self._max_mem_threads:
                self._thread_cache.popitem(last=False)
        return thread, True

    def get_media_cache_path(self, url: str, category: str = "thumb") -> Path:
        digest = hashlib.sha1(url.encode("utf-8")).hexdigest()
        ext = os.path.splitext(url.split("?")[0])[1].lower()
        if not ext or len(ext) > 6:
            ext = ".bin"
        folder = self.thumb_dir if category == "thumb" else self.media_dir
        return folder / f"{digest}{ext}"

    def download_media(
        self,
        url: str,
        category: str = "thumb",
        cancel_event: Optional[threading.Event] = None,
    ) -> Optional[Path]:
        """Download thumbnail or full media to disk cache (deduplicated & atomic)."""
        target = self.get_media_cache_path(url, category)
        if target.exists() and target.stat().st_size > 0:
            try:
                os.utime(target, None)
            except OSError:
                pass
            return target

        if cancel_event is not None and cancel_event.is_set():
            return None

        # Deduplicate concurrent fetches of the same URL
        with self._inflight_lock:
            ev = self._inflight_events.get(url)
            if ev is not None:
                wait_ev = ev
                owner = False
            else:
                wait_ev = threading.Event()
                self._inflight_events[url] = wait_ev
                owner = True

        if not owner:
            wait_ev.wait(timeout=30)
            if target.exists() and target.stat().st_size > 0:
                return target
            return None

        part = target.with_suffix(target.suffix + f".{threading.get_ident()}.part")
        try:
            if cancel_event is not None and cancel_event.is_set():
                return None
            req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
            with urllib.request.urlopen(req, timeout=20) as resp:
                with open(part, "wb") as fh:
                    while True:
                        if cancel_event is not None and cancel_event.is_set():
                            return None
                        chunk = resp.read(65536)
                        if not chunk:
                            break
                        fh.write(chunk)
            os.replace(part, target)
            return target
        except Exception:
            try:
                if part.exists():
                    part.unlink()
            except OSError:
                pass
            raise
        finally:
            with self._inflight_lock:
                self._inflight_events.pop(url, None)
                wait_ev.set()

    def prune_disk_cache(self) -> None:
        """Keep disk cache under max_disk_cache_bytes by evicting oldest-accessed files."""
        try:
            entries: List[Tuple[float, int, Path]] = []
            total = 0
            for folder in (self.thumb_dir, self.media_dir):
                if not folder.exists():
                    continue
                for p in folder.iterdir():
                    if not p.is_file() or p.suffix == ".part":
                        continue
                    try:
                        st = p.stat()
                    except OSError:
                        continue
                    total += st.st_size
                    entries.append((st.st_mtime, st.st_size, p))

            if total <= self._max_disk_cache_bytes:
                return
            entries.sort(key=lambda x: x[0])
            target_size = int(self._max_disk_cache_bytes * 0.75)
            for _, sz, p in entries:
                if total <= target_size:
                    break
                try:
                    p.unlink()
                    total -= sz
                except OSError:
                    pass
        except Exception:
            pass
