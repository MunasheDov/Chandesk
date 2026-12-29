"""Unit and integration tests for ChanDesk core modules and GTK3 CSS."""

from __future__ import annotations

from pathlib import Path
import tempfile
import unittest

import gi

gi.require_version("Gtk", "3.0")
from gi.repository import Gtk

from chandesk.api import FourChanAPI
from chandesk.models import Post
from chandesk.parser import build_backlinks, extract_quoted_post_nos, parse_comment, strip_html_excerpt
from chandesk.themes import THEMES, build_css, poster_id_colors


class TestParser(unittest.TestCase):
    def test_parse_comment_tokens(self) -> None:
        html_com = (
            '<a href="#p100" class="quotelink">&gt;&gt;100</a><br>'
            '<span class="quote">&gt;be me</span><br>'
            'Check https://example.com/foo.bar, and <s>secret text</s><br>'
            '<span class="deadlink">&gt;&gt;999</span> '
            '<a href="/v/thread/555#p556" class="quotelink">&gt;&gt;&gt;/v/556</a> '
            '<pre class="prettyprint">int x = 1;</pre>'
        )
        tokens = parse_comment(html_com)
        kinds = [t.kind for t in tokens]
        self.assertIn("quotelink", kinds)
        self.assertIn("quote", kinds)
        self.assertIn("url", kinds)
        self.assertIn("spoiler", kinds)
        self.assertIn("deadlink", kinds)
        self.assertIn("crosslink", kinds)
        self.assertIn("code", kinds)

        q = next(t for t in tokens if t.kind == "quotelink")
        self.assertEqual(q.target_no, 100)

        url = next(t for t in tokens if t.kind == "url")
        self.assertEqual(url.url, "https://example.com/foo.bar")

        cross = next(t for t in tokens if t.kind == "crosslink")
        self.assertEqual(cross.target_board, "v")
        self.assertEqual(cross.target_thread, 555)
        self.assertEqual(cross.target_no, 556)

    def test_backlinks_and_excerpt(self) -> None:
        p1 = Post(board="g", no=100, resto=0, time=1, now="01/01/26", com="OP post<br>line 2")
        p2 = Post(
            board="g",
            no=101,
            resto=100,
            time=2,
            now="01/01/26",
            com='<a href="#p100" class="quotelink">&gt;&gt;100</a> hello',
        )
        p3 = Post(
            board="g",
            no=102,
            resto=100,
            time=3,
            now="01/01/26",
            com='<a href="#p100" class="quotelink">&gt;&gt;100</a> <a href="#p101" class="quotelink">&gt;&gt;101</a>',
        )
        self.assertEqual(extract_quoted_post_nos(p3.com), [100, 101])
        bl = build_backlinks([p1, p2, p3])
        self.assertEqual(bl[100], [101, 102])
        self.assertEqual(bl[101], [102])
        self.assertEqual(strip_html_excerpt(p1.com), "OP post\nline 2")


class TestThemes(unittest.TestCase):
    def test_all_themes_valid_gtk_css(self) -> None:
        for key, pal in THEMES.items():
            for zoom in (0.7, 1.0, 1.5, 2.0):
                css = build_css(pal, zoom=zoom)
                provider = Gtk.CssProvider()
                errors = []
                provider.connect("parsing-error", lambda _p, _sec, err: errors.append(err.message))
                provider.load_from_data(css.encode("utf-8"))
                self.assertEqual(errors, [], f"CSS errors in theme {key} @ {zoom}: {errors}")

    def test_poster_id_colors(self) -> None:
        bg, fg = poster_id_colors("AbCd1234")
        self.assertTrue(bg.startswith("#") and len(bg) == 7)
        self.assertIn(fg, ("#000000", "#FFFFFF"))


class TestHistoryEntry(unittest.TestCase):
    def test_history_entry_labels(self) -> None:
        from chandesk.widgets.browser_tab import HistoryEntry

        cat = HistoryEntry(kind="catalog", board="g")
        self.assertEqual(cat.short_label(), "/g/ Catalog")
        th = HistoryEntry(kind="thread", board="g", thread_no=12345, title="A very long thread subject title for testing truncation")
        self.assertTrue(th.short_label().startswith("/g/ "))
        self.assertTrue(th.short_label().endswith("…"))


class TestDiskCachePruning(unittest.TestCase):
    def test_prune_cache(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            api = FourChanAPI(cache_dir=Path(td), max_disk_cache_bytes=1024)
            for i in range(6):
                f = api.thumb_dir / f"f{i}.jpg"
                f.write_bytes(b"x" * 300)
            api.prune_disk_cache()
            remaining = sum(p.stat().st_size for p in api.thumb_dir.iterdir())
            self.assertLessEqual(remaining, 1024)


class TestHoverAndScroll(unittest.TestCase):
    def test_backlinks_markup_underlines_only_origin(self) -> None:
        from chandesk.widgets.comment_view import render_backlinks_pango_markup

        pal = THEMES["tomorrow"]
        markup = render_backlinks_pango_markup([101, 102, 103], pal, origin_no=102)
        self.assertIn('underline="single">&gt;&gt;102</span>', markup)
        self.assertNotIn('underline="single">&gt;&gt;101</span>', markup)
        self.assertNotIn('underline="single">&gt;&gt;103</span>', markup)

    def test_comment_markup_renders_origin_and_greentext(self) -> None:
        from chandesk.widgets.comment_view import render_comment_pango_markup

        pal = THEMES["tomorrow"]
        com = '<a href="#p100" class="quotelink">&gt;&gt;100</a><br><span class="quote">&gt;greentext</span>'
        markup = render_comment_pango_markup(com, op_no=100, theme=pal, origin_no=100)
        self.assertIn("&gt;&gt;100 (OP)", markup)
        self.assertIn('underline="double"', markup)
        self.assertIn(pal.greentext, markup)

    def test_scroll_config_override(self) -> None:
        from chandesk.smooth_scroll import ScrollConfig

        cfg = ScrollConfig(smooth=True, override_os=False, override_speed=2.5, os_multiplier=1.2)
        self.assertAlmostEqual(cfg.effective_multiplier, 1.2)
        cfg.override_os = True
        self.assertAlmostEqual(cfg.effective_multiplier, 2.5)


if __name__ == "__main__":
    unittest.main()
