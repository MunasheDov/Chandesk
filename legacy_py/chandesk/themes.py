"""Classic 4chan themes (Tomorrow, Yotsuba, Yotsuba B) as zoom-aware GTK3 CSS + color palettes."""

from __future__ import annotations

from dataclasses import dataclass
import hashlib
from typing import Dict


@dataclass(frozen=True)
class ThemePalette:
    key: str
    label: str
    page_bg: str
    page_top_grad: str
    bar_bg: str
    bar_border: str
    reply_bg: str
    reply_border: str
    reply_highlight_bg: str
    reply_highlight_border: str
    text: str
    muted_text: str
    subject: str
    name: str
    trip: str
    capcode: str
    greentext: str
    link: str
    quotelink: str
    deadlink: str
    spoiler_bg: str
    spoiler_fg_revealed: str
    code_bg: str
    code_fg: str
    accent_bg: str
    accent_fg: str
    input_bg: str
    input_border: str
    tab_bg: str
    tab_active_bg: str
    preview_shadow: str
    card_hover_bg: str


THEMES: Dict[str, ThemePalette] = {
    "tomorrow": ThemePalette(
        key="tomorrow",
        label="Tomorrow",
        page_bg="#1D1F21",
        page_top_grad="#24272A",
        bar_bg="#282A2E",
        bar_border="#373B41",
        reply_bg="#282A2E",
        reply_border="#282A2E",
        reply_highlight_bg="#2F3339",
        reply_highlight_border="#5F89AC",
        text="#C5C8C6",
        muted_text="#C5C8C6",
        subject="#B294BB",
        name="#C5C8C6",
        trip="#8ABEB7",
        capcode="#CC6666",
        greentext="#B5BD68",
        link="#81A2BE",
        quotelink="#6F9EC4",
        deadlink="#707880",
        spoiler_bg="#000000",
        spoiler_fg_revealed="#C5C8C6",
        code_bg="#202225",
        code_fg="#C5C8C6",
        accent_bg="#373B41",
        accent_fg="#C5C8C6",
        input_bg="#181A1C",
        input_border="#4A4F57",
        tab_bg="#222428",
        tab_active_bg="#1D1F21",
        preview_shadow="rgba(0, 0, 0, 0.72)",
        card_hover_bg="rgba(255, 255, 255, 0.04)",
    ),
    "yotsuba_b": ThemePalette(
        key="yotsuba_b",
        label="Yotsuba B",
        page_bg="#EEF2FF",
        page_top_grad="#D1D5EE",
        bar_bg="#D6DAF0",
        bar_border="#B7C5D9",
        reply_bg="#D6DAF0",
        reply_border="#B7C5D9",
        reply_highlight_bg="#D6BAD0",
        reply_highlight_border="#BA9DBF",
        text="#000000",
        muted_text="#4A5268",
        subject="#0F0C5D",
        name="#117743",
        trip="#228854",
        capcode="#FF0000",
        greentext="#789922",
        link="#34345C",
        quotelink="#DD0000",
        deadlink="#555555",
        spoiler_bg="#000000",
        spoiler_fg_revealed="#FFFFFF",
        code_bg="#E5E9F8",
        code_fg="#111111",
        accent_bg="#98E",
        accent_fg="#000000",
        input_bg="#FFFFFF",
        input_border="#98A6C0",
        tab_bg="#C8CEE8",
        tab_active_bg="#EEF2FF",
        preview_shadow="rgba(15, 12, 93, 0.25)",
        card_hover_bg="rgba(15, 12, 93, 0.05)",
    ),
    "yotsuba": ThemePalette(
        key="yotsuba",
        label="Yotsuba",
        page_bg="#FFFFEE",
        page_top_grad="#FED6AF",
        bar_bg="#F0E0D6",
        bar_border="#D9BFB7",
        reply_bg="#F0E0D6",
        reply_border="#D9BFB7",
        reply_highlight_bg="#F0C0B0",
        reply_highlight_border="#D99F91",
        text="#800000",
        muted_text="#704040",
        subject="#CC1105",
        name="#117743",
        trip="#117743",
        capcode="#FF0000",
        greentext="#789922",
        link="#0000EE",
        quotelink="#DD0000",
        deadlink="#800000",
        spoiler_bg="#000000",
        spoiler_fg_revealed="#FFFFFF",
        code_bg="#FFFDF0",
        code_fg="#400000",
        accent_bg="#EEAA88",
        accent_fg="#800000",
        input_bg="#FFFFFF",
        input_border="#AAA098",
        tab_bg="#E8D4C8",
        tab_active_bg="#FFFFEE",
        preview_shadow="rgba(128, 0, 0, 0.25)",
        card_hover_bg="rgba(128, 0, 0, 0.05)",
    ),
}


def build_css(theme: ThemePalette, zoom: float = 1.0) -> str:
    """Generate GTK3 CSS implementing classic 4chan look with dynamic content zoom."""
    z = max(0.5, min(2.5, float(zoom)))
    cat_stats_pt = 8.8 * z
    cat_teaser_pt = 9.8 * z
    post_text_pt = 10.0 * z
    post_meta_pt = 10.0 * z
    post_no_pt = 10.0 * z
    post_file_pt = 9.0 * z
    backlink_pt = 9.2 * z
    badge_pt = 8.6 * z
    reply_margin_left = int(round(26 * z))
    reply_margin_right = int(round(16 * z))
    reply_margin_v = max(2, int(round(3 * z)))
    reply_pad_top = max(4, int(round(6 * z)))
    reply_pad_h = max(6, int(round(10 * z)))
    reply_pad_bot = max(6, int(round(8 * z)))
    preview_border = "#111111" if theme.key == "tomorrow" else theme.reply_border
    inline_bg = "#232529" if theme.key == "tomorrow" else theme.page_bg
    inline_border = "#3E434B" if theme.key == "tomorrow" else theme.bar_border
    btn_border = theme.bar_border
    scale_trough = theme.input_bg
    scale_fill = theme.quotelink
    scale_knob = theme.text

    return f"""
window, .chan-window {{
    background-color: {theme.page_bg};
    color: {theme.text};
    font-family: Arial, "DejaVu Sans", Helvetica, sans-serif;
    font-size: 9.8pt;
}}

.chan-boardbar {{
    background-color: {theme.bar_bg};
    border-bottom: 1px solid {theme.bar_border};
    padding: 2px 6px;
}}

.chan-board-btn {{
    background: transparent;
    border: none;
    box-shadow: none;
    padding: 1px 4px;
    min-height: 0;
    min-width: 0;
    color: {theme.link};
    font-size: 9.2pt;
}}

.chan-board-btn:hover {{
    color: {theme.quotelink};
    text-decoration: underline;
}}

.chan-board-btn-active {{
    font-weight: bold;
    color: {theme.subject};
}}

.chan-toolbar {{
    background-color: {theme.bar_bg};
    border-bottom: 1px solid {theme.bar_border};
    padding: 3px 8px;
}}

.chan-board-title {{
    color: {theme.subject};
    font-size: 10.5pt;
    font-weight: bold;
}}

.chan-page {{
    background-color: {theme.page_bg};
    color: {theme.text};
}}

.chan-scroll, .chan-scroll viewport {{
    background-color: {theme.page_bg};
}}

/* Notebook Tabs */
notebook header {{
    background-color: {theme.bar_bg};
    border-bottom: 1px solid {theme.bar_border};
}}

notebook tab {{
    background-color: {theme.tab_bg};
    color: {theme.muted_text};
    border: 1px solid {theme.bar_border};
    border-bottom: none;
    padding: 3px 8px;
    margin: 2px 2px 0 2px;
    border-radius: 3px 3px 0 0;
}}

notebook tab:checked {{
    background-color: {theme.tab_active_bg};
    color: {theme.text};
    font-weight: bold;
}}

notebook > stack {{
    background-color: {theme.page_bg};
}}

/* Inputs & Buttons */
entry.chan-entry {{
    background-color: {theme.input_bg};
    color: {theme.text};
    border: 1px solid {theme.input_border};
    border-radius: 2px;
    padding: 2px 6px;
    min-height: 22px;
}}

button.chan-btn, combobox.chan-combo button {{
    background-color: {theme.reply_bg};
    background-image: none;
    color: {theme.text};
    border: 1px solid {btn_border};
    border-radius: 2px;
    padding: 2px 8px;
    min-height: 22px;
    min-width: 22px;
    box-shadow: none;
    text-shadow: none;
}}

button.chan-btn:hover, combobox.chan-combo button:hover {{
    background-color: {theme.reply_highlight_bg};
    border-color: {theme.reply_highlight_border};
}}

button.chan-btn:checked {{
    background-color: {theme.accent_bg};
    color: {theme.accent_fg};
    font-weight: bold;
}}

button.chan-btn:disabled {{
    opacity: 0.4;
}}

combobox.chan-combo cellview, combobox.chan-combo button label {{
    color: {theme.text};
}}

combobox.chan-combo arrow {{
    color: {theme.muted_text};
    -gtk-icon-source: -gtk-icontheme("pan-down-symbolic");
    min-height: 14px;
    min-width: 14px;
}}

/* Menus & ComboBox popups (override system light GTK themes cleanly) */
menu, .menu, .context-menu, combobox window.popup menu {{
    background-color: {theme.bar_bg};
    background-image: none;
    color: {theme.text};
    border: 1px solid {theme.bar_border};
    padding: 3px 0;
}}

menu menuitem, .menu menuitem {{
    background-color: transparent;
    background-image: none;
    color: {theme.text};
    padding: 5px 12px;
    min-height: 18px;
}}

menu menuitem label, .menu menuitem label {{
    color: {theme.text};
}}

menu menuitem:hover, .menu menuitem:hover {{
    background-color: {theme.reply_highlight_bg};
    color: {theme.text};
}}

menu menuitem:hover label, .menu menuitem:hover label {{
    color: {theme.text};
}}

menu menuitem:disabled, .menu menuitem:disabled {{
    opacity: 0.45;
}}

/* Sliders (video scrubber & scroll-speed setting) */
scale trough {{
    background-color: {scale_trough};
    border: 1px solid {theme.bar_border};
    border-radius: 3px;
    min-height: 6px;
}}

scale highlight {{
    background-color: {scale_fill};
    border-radius: 3px;
    min-height: 6px;
}}

scale slider {{
    background-color: {scale_knob};
    background-image: none;
    border: 1px solid {theme.bar_border};
    border-radius: 7px;
    min-width: 13px;
    min-height: 13px;
    margin: -4px 0;
    box-shadow: none;
}}

scale slider:hover {{
    background-color: {theme.quotelink};
}}

/* Checkbuttons inside settings popovers */
.chan-popover checkbutton {{
    color: {theme.text};
}}

.chan-popover checkbutton label {{
    color: {theme.text};
}}

.chan-chrome-meta {{
    color: {theme.muted_text};
    font-size: 9.2pt;
}}

button.chan-tab-close {{
    background: transparent;
    border: none;
    box-shadow: none;
    padding: 0 3px;
    min-height: 0;
    min-width: 0;
    color: {theme.muted_text};
    font-size: 9pt;
}}

button.chan-tab-close:hover {{
    color: {theme.quotelink};
}}

button.chan-new-tab {{
    background: transparent;
    border: none;
    box-shadow: none;
    color: {theme.text};
    font-weight: bold;
    padding: 2px 8px;
    min-height: 0;
    min-width: 0;
}}

button.chan-new-tab:hover {{
    color: {theme.quotelink};
    background-color: {theme.card_hover_bg};
}}

/* Classic Borderless Catalog Grid (matching 4chan Tomorrow / 4chanX catalog) */
.chan-catalog-card {{
    background-color: transparent;
    border: none;
    border-radius: 3px;
    padding: 2px;
}}

.chan-catalog-card:hover {{
    background-color: {theme.card_hover_bg};
}}

.chan-catalog-thumb {{
    box-shadow: 0 0 6px rgba(0, 0, 0, 0.55);
}}

.chan-catalog-stats {{
    color: {theme.text};
    font-size: {cat_stats_pt:.2f}pt;
    font-weight: bold;
}}

.chan-catalog-teaser {{
    color: {theme.text};
    font-size: {cat_teaser_pt:.2f}pt;
}}

/* Thread OP & Reply Posts */
.chan-post-op {{
    background-color: transparent;
    padding: 10px 18px 14px 18px;
    border-bottom: 1px solid {theme.bar_border};
}}

.chan-post-reply {{
    background-color: {theme.reply_bg};
    border: 1px solid {theme.reply_border};
    padding: {reply_pad_top}px {reply_pad_h}px {reply_pad_bot}px {reply_pad_h}px;
    margin: {reply_margin_v}px {reply_margin_right}px {reply_margin_v}px {reply_margin_left}px;
}}

.chan-post-highlight {{
    background-color: {theme.reply_highlight_bg};
    border: 1px solid {theme.reply_highlight_border};
}}

.chan-post-preview {{
    background-color: {theme.reply_bg};
    border: 1px solid {preview_border};
    padding: 0;
    box-shadow: 0 3px 12px {theme.preview_shadow};
}}

.chan-post-inline {{
    background-color: {inline_bg};
    border: 1px solid {inline_border};
    padding: {reply_pad_top}px {reply_pad_h}px {reply_pad_bot}px {reply_pad_h}px;
    margin: {reply_margin_v}px 4px {reply_margin_v}px {max(8, int(round(12 * z)))}px;
}}

button.chan-post-no-btn {{
    background: transparent;
    border: none;
    box-shadow: none;
    padding: 0;
    min-height: 0;
    min-width: 0;
    color: {theme.text};
    font-size: {post_no_pt:.2f}pt;
}}

button.chan-post-no-btn:hover {{
    color: {theme.quotelink};
    text-decoration: underline;
}}

button.chan-inline-close {{
    background: transparent;
    border: none;
    box-shadow: none;
    padding: 0 4px;
    min-height: 0;
    min-width: 0;
    color: {theme.muted_text};
    font-size: {post_meta_pt:.2f}pt;
}}

button.chan-inline-close:hover {{
    color: {theme.quotelink};
}}

.chan-preview-comment {{
    color: {theme.text};
    font-size: {post_text_pt:.2f}pt;
}}

.chan-preview-backlinks {{
    color: {theme.quotelink};
    font-size: {backlink_pt:.2f}pt;
}}

.chan-post-subject {{
    color: {theme.subject};
    font-weight: bold;
    font-size: {post_text_pt:.2f}pt;
}}

.chan-post-name {{
    color: {theme.name};
    font-weight: bold;
    font-size: {post_text_pt:.2f}pt;
}}

.chan-post-trip {{
    color: {theme.trip};
    font-size: {post_text_pt:.2f}pt;
}}

.chan-post-capcode {{
    color: {theme.capcode};
    font-weight: bold;
    font-size: {post_text_pt:.2f}pt;
}}

.chan-post-meta {{
    color: {theme.muted_text};
    font-size: {post_meta_pt:.2f}pt;
}}

.chan-post-no {{
    color: {theme.text};
    font-size: {post_no_pt:.2f}pt;
}}

.chan-post-fileinfo {{
    color: {theme.muted_text};
    font-size: {post_file_pt:.2f}pt;
}}

.chan-post-filelink {{
    color: {theme.link};
    font-size: {post_file_pt:.2f}pt;
}}

button.chan-file-btn {{
    background: transparent;
    border: none;
    box-shadow: none;
    padding: 0 2px;
    min-height: 0;
    min-width: 0;
    color: {theme.link};
    font-size: {post_file_pt:.2f}pt;
}}

button.chan-file-btn:hover {{
    color: {theme.quotelink};
    text-decoration: underline;
}}

.chan-comment-tv, .chan-comment-tv text {{
    background-color: transparent;
    color: {theme.text};
    font-size: {post_text_pt:.2f}pt;
}}

.chan-backlinks-tv, .chan-backlinks-tv text {{
    background-color: transparent;
    color: {theme.quotelink};
    font-size: {backlink_pt:.2f}pt;
}}

.chan-badge-op {{
    color: {theme.subject};
    font-weight: bold;
    font-size: {badge_pt:.2f}pt;
}}

.chan-badge-video {{
    background-color: rgba(0, 0, 0, 0.74);
    color: #FFFFFF;
    font-size: 7.8pt;
    font-weight: bold;
    padding: 1px 4px;
    border-radius: 2px;
}}

.chan-badge-pin {{
    background-color: rgba(0, 0, 0, 0.65);
    color: #8FD3FF;
    font-size: 8.5pt;
    padding: 1px 3px;
    border-radius: 2px;
}}

.chan-hover-media {{
    background-color: #0D0E10;
    border: 1px solid {theme.bar_border};
    box-shadow: 0 5px 20px rgba(0, 0, 0, 0.75);
}}

.chan-hover-loading {{
    background-color: rgba(24, 26, 28, 0.94);
    color: #E2E5E3;
    font-size: 9pt;
    padding: 5px 10px;
}}

.chan-hover-hud {{
    background-color: rgba(0, 0, 0, 0.78);
    color: #FFFFFF;
    font-size: 10pt;
    font-weight: bold;
    padding: 3px 8px;
    border-radius: 3px;
}}

.chan-video-controls {{
    background-color: {theme.bar_bg};
    border: 1px solid {theme.bar_border};
    padding: 2px 6px;
}}

.chan-unread-sep {{
    color: {theme.quotelink};
    font-size: {badge_pt:.2f}pt;
    font-weight: bold;
    padding: 4px 16px;
}}

.chan-statusbar {{
    background-color: {theme.bar_bg};
    border-top: 1px solid {theme.bar_border};
    padding: 2px 8px;
    font-size: 8.8pt;
    color: {theme.muted_text};
}}

.chan-popover {{
    background-color: {theme.reply_bg};
    color: {theme.text};
    border: 1px solid {theme.reply_border};
}}
"""


def poster_id_colors(poster_id: str) -> tuple[str, str]:
    """Deterministic (bg_hex, fg_hex) badge colors matching classic 4chan poster IDs."""
    digest = hashlib.md5(poster_id.encode("utf-8")).digest()
    r, g, b = digest[0], digest[1], digest[2]
    luminance = 0.299 * r + 0.587 * g + 0.114 * b
    fg = "#000000" if luminance > 135 else "#FFFFFF"
    return f"#{r:02x}{g:02x}{b:02x}", fg
