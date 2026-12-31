# Changelog

## v0.1.15 (2026-12-31)
- Fixed Windows custom window chrome displaying white borders along the left, bottom, and right edges (ported NoteDesk's full-client `WM_NCCALCSIZE`, `WM_NCACTIVATE` suppression, DPI-aware 4-edge/corner `WM_NCHITTEST`, DWM dark/border/caption theme syncing, resize background fill preservation, Per-Monitor V2 DPI awareness, and maximize/minimize/restore frame re-sync).

## v0.1.14 (2026-12-30)
- Added 4chan X-style Gallery Mode for threads (`G` shortcut, top-bar icon button, and media context menu), including a collapsible thumbnail strip, fit modes (`F`), keyboard navigation (`Left`/`Right`/`J`/`K`, `Space` play/pause, `M` mute, `H` strip toggle, `S` save, `Esc` close), and inline video playback.
- Added a Quick Reply composer panel (`Q` shortcut, top-bar button, and clicking `No.` post IDs to quote) with NoteDesk-ported multiline text editing and file attachment support; displays a warning overlay noting native posting/CAPTCHA is unavailable at this time (Cloudflare blocks `sys.4chan.org`) with a one-click Open in Browser fallback.

## v0.1.13 (2026-12-29)
- Fixed image hover previews flickering under RAM cache pressure by tracking active-frame media and protecting currently displayed hover previews and thumbnails from background thumbnail/prefetch eviction and idle trimming.
- Refreshed image LRU timestamps upon decode completion and avoided waking the UI loop for offscreen background prefetch completions.

## v0.1.12 (2026-12-29)
- Added a centralized network scheduler and HTTP gate across API, CDN, thumbnail batch, media, video, embed, and updater transfers with per-origin concurrency caps, request pacing, shared `429`/`503` cooldowns, and full `Retry-After` parsing (seconds and HTTP-date).
- Deduplicated concurrent identical API and prefetch requests, isolated failed image retry backoff from the pixel cache LRU to prevent retry loops, and prioritized visible/urgent media loads over background prefetches.
- Streamed MP4 videos progressively on Windows through a custom Media Foundation byte stream backed by the shared HTTP gate and disk cache, with automatic HTTP Range tail-`moov` fetching for non-faststart MP4s.
- Added a live network activity and cooldown readout to the status bar, raised the auto-refresh minimum to 10s, reduced initial catalog thumbnail prefetching, and fixed overdraw/ghost-tile rendering in the RAM treemap.

## v0.1.11 (2026-12-29)
- Streamed hover and inline videos progressively on both Linux (GStreamer `appsrc`) and Windows (progressive WebM + Media Foundation) so playback starts on the initial chunks instead of waiting for full downloads.
- Shared watched videos with the persistent media disk cache for instant replays and Save/Copy reuse, and added immediate mid-flight download cancellation when leaving a hover preview.
- Pre-warmed video decoders off the UI thread and reused warm HTTP/2 connections to cut cold video hover latency roughly in half.
- Added a brief grace delay before showing the hover loading badge so fast video and image loads pop straight in without a tooltip flash.

## v0.1.10 (2026-12-29)
- Fixed a dirty-buffer issue where hover image and video previews (or other overlays) overlapping the top chrome could leave stale pixels behind, while keeping full vertical height for hover previews.
- Added bidirectional, scroll-aware thumbnail lookahead prefetching with priority queuing across catalog, classic, and thread views so thumbnails load ahead of scrolling.

## v0.1.9 (2026-12-29)
- Added hover previews with thumbnail, title, and channel name for YouTube links.
- Added syntax highlighting, line numbers, and a Copy button to code blocks.
- Made scrolling smoother across catalog, classic, and thread views, including scrollbar dragging and expanded images.
- Aligned the font size and zoom controls in the settings menu with the other controls.

## v0.1.8 (2026-12-29)
- Gave quote hover cards a solid 1px black outline and removed their drop shadow.

## v0.1.7 (2026-12-29)
- Added a classic board view alongside the catalog grid, with sort and view controls in the top bar.
- Added font family, font size, and text rendering settings, with Arimo as the default font.
- Added subpixel text rendering with automatic screen detection and kerning.
- Made zooming and scrolling faster and kept your place while zooming.
- Highlighted Ctrl+F matches inside posts and added catalog search support in the address bar.
- Added a changelog to the updater popover.
- Added a clickable memory breakdown panel to the status bar.
- Fixed quote hover card placement.

## v0.1.6 (2026-12-29)
- Added post, file, IP, and page counts to the top bar in threads.
- Added buttons to expand all images or preload thread media.
- Changed window control buttons to square shapes.
- Reduced scroll movement when expanding an image in a thread.

## v0.1.5 (2026-12-29)
- Shortened the top bar and moved settings under a gear button.
- Added a find bar for threads and catalogs (Ctrl+F).
- Raised the size limit for embedded videos.

## v0.1.4 (2026-12-29)
- Background tabs now refresh on their own timer.
- Highlighted available updates in green on the status bar.

## v0.1.3 (2026-12-29)
- Fixed memory leaks during long browsing sessions.

## v0.1.2 (2026-12-29)
- Fixed loading of large JPEG images on Windows and Linux.

## v0.1.1 (2026-12-28)
- Added middle-click autoscroll.
- Added hover cards for cross-thread quote links.
- Fixed text selection and copying in posts.

## v0.1.0 (2026-12-28)
- First release of ChanDesk for Linux and Windows.
- Includes catalog grid, thread view, tabs, media hover previews, and built-in updates.
