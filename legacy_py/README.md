# ChanDesk

A lightweight, native **GTK 3 + GStreamer** desktop client for browsing 4chan on Linux — built for classic 4chan aesthetics, 4chanX-style hover media previews, browser-style tabbed history, and low RAM usage with zero Electron/Chromium/WebKit bloat.

## Features
- **Classic 4chan Aesthetic (Tomorrow / Yotsuba / Yotsuba B):** Borderless native-style catalog grid, classic thread layout, greentext, subjects, tripcodes, capcodes, deterministic poster ID badges, and live theme switching.
- **4chanX-Style Hover Media Previews:**
  - Hover any thumbnail in the catalog or a thread to preview the full image, animated GIF, or auto-playing looping WebM/MP4 beside the cursor (mouse-pass-through, never steals focus or flickers).
  - **Scroll-wheel volume control:** While hovering a playing video that has an audio track, scrolling the mouse wheel adjusts volume (with an on-screen volume HUD) without scrolling the page. Videos without audio let the page scroll normally.
  - Leaving the thumbnail immediately stops GStreamer and frees the media from RAM.
- **Dynamic Zoom (`Ctrl + Mouse Wheel`):**
  - Smoothly scales catalog thumbnails, grid density, thread thumbnails, and text from `50%` to `250%`.
  - Controlled via `Ctrl + Mouse Wheel`, `Ctrl + +` / `Ctrl + -` / `Ctrl + 0`, or the top-bar `- 100% +` controls (persisted across sessions).
- **Browser-Style Tabs & Per-Tab History:**
  - Left-clicking a thread, board, or cross-thread link (`>>>/g/12345`) navigates the current tab and records history.
  - Middle-clicking any thread, board, quotelink, or 4chan URL opens it in a new background tab.
  - Every tab maintains its own Back/Forward history stack (preserving scroll position), accessible via `◀` / `▶`, `Alt + Left` / `Alt + Right`, or **Mouse Back/Forward buttons (buttons 8 & 9)**.
- **Rich Thread View:**
  - Floating `>>12345` quote hover previews and clickable backlinks.
  - Click thumbnails to expand images/GIFs inline or play WebM/MP4 videos inline with Play/Pause, Seek bar, scroll-wheel volume, Mute, Loop, and Collapse controls.
  - Hover/click-to-reveal spoilers, code blocks, in-thread filter (`Ctrl + F`), and incremental Refresh / 30s Auto-Refresh (`If-Modified-Since`).
- **Low RAM & Bounded Caches:** Bounded thumbnail RAM LRU cache, bounded disk cache (`~/.cache/chandesk`, auto-pruned), and live RAM meter + **Trim RAM** button.

## Requirements
System packages only (no pip installs, no Electron):
- Python 3.10+
- GTK 3 (`python3-gi`, `gir1.2-gtk-3.0`)
- GStreamer 1.0 + GTK sink (`gir1.2-gstreamer-1.0`, `gstreamer1.0-gtk3`, `gstreamer1.0-plugins-good`, `gstreamer1.0-plugins-bad`)

## Run
```bash
./chandesk.py
```

## Shortcuts
- `Ctrl + Mouse Wheel` / `Ctrl + +` / `Ctrl + -` / `Ctrl + 0`: Zoom in / out / reset
- `Mouse Wheel` (over hovered or inline video with audio): Adjust video volume
- `Mouse Back / Forward` (buttons 8 & 9) or `Alt + Left / Right`: Tab Back / Forward
- `Middle-click` on thread / board / link: Open in new tab
- `Middle-click` on tab header or `Ctrl + W`: Close tab
- `Ctrl + T`: New tab
- `Ctrl + Tab` / `Ctrl + Shift + Tab`: Next / previous tab
- `Ctrl + F`: Filter catalog or current thread
- `Ctrl + L`: Focus quick board/thread jump (`/g/` or `g/123456`)
- `F5` / `Ctrl + R`: Refresh active view
- `Esc`: Dismiss hover preview

## Tests
```bash
python3 -m unittest discover -s tests -v
```
