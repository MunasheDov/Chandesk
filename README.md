# ChanDesk (Pure C11 Copy-Out Kit & Native 4chan Client)

A fast, ultra-low-RAM native desktop client for browsing 4chan on **Linux** and **Windows**, written in **pure C11** (zero C++, zero STL, libc-free core, 100% CRT-free Windows build, arena allocation, zero JSON in core, INI config) with zero Electron/Chromium/GTK bloat.

The repository is structured as a **reusable copy-out kit** (`base/` + `platform/` + `tools/`) cleanly decoupled from the ChanDesk application (`app/`), so new C11 projects can copy `base/`, `platform/`, and `tools/` verbatim with zero edits.

The previous Python/GTK3 prototype is archived untouched in [`legacy_py/`](legacy_py/).

## Launch & Build

No CMake, Ninja, Python, C++, or scripting languages are needed — just a C11 compiler (`gcc`/`clang` on Linux, `x86_64-w64-mingw32-gcc` for Windows cross-builds, or MinGW on Windows).

### Bootstrap the build tool (once)
```bash
# Linux
cc -std=c11 -O2 -I. -o nob nob.c

# Windows (MinGW)
gcc -std=c11 -O2 -I. -o nob.exe nob.c
```
`nob` automatically rebuilds itself whenever `nob.c` or `base/nob.h` changes, regenerates `gen/containers.h` from `app/containers.def`, runs the zero-baseline style/boundary linter, compiles translation units in parallel, and tracks header dependencies via `-MMD -MF` `.d` files.

### Build Commands
```bash
./nob              # Gen + Lint + Linux Release (bin/chandesk, ~187 KB, libc.so.6 only)
./nob gen          # Regenerate gen/containers.h from app/containers.def
./nob lint         # Run fused C11 style, libc/POSIX boundary & repetition checker (bin/clint)
./nob test         # Build & run headless core unit tests (bin/test_core)
./nob debug test   # Linux Debug + ASan/UBSan + run unit tests
./nob win          # CRT-free Windows x64 Release (bin/chandesk.exe, ~180 KB, zero msvcrt.dll)
./nob win-test     # CRT-free Windows x64 test binary (bin/test_core.exe, KERNEL32.dll only)
./nob dist         # Build Linux + Win64 Release, bundle fonts/desktop, emit dist/chandesk-manifest.ini
./nob kit-check    # Verify examples/hello_kit.c compiles with only base/ + platform/ (zero app/)
./nob all          # Gen + Lint + Linux Release + tests + Windows Release + win-test
./nob bench        # Linux Release with --verify-* benchmark harness
./nob clean        # Remove build/ and bin/
```

### Run
```bash
# Linux
./bin/chandesk

# Windows
bin\chandesk.exe
```

## Reusable Copy-Out Architecture (Every Source File < 1,000 LOC)

- **`base/`** — 100% freestanding pure C11 foundation (zero libc, zero app types):
  - [`base/base.h`](base/base.h) — Unified types (`i8..u64`, `f32`/`f64`, `b32`, `isize`/`usize`/`uptr`), typed scalar math, `mem_*`, `Arena` + typesafe C11 `arena_push`/`arena_new`, FNV-1a/SplitMix64 hashes, UTF-8.
  - [`base/base_str.h`](base/base_str.h) — Unified string & formatting library (`Str`, `Cut`, `StrBuf`, `cstr_*`, `str_*`, number parsers, `sb_fmt`/`cstr_fmt`/`str_fmt`).
  - [`base/base_os.h`](base/base_os.h) — Generic cross-platform OS boundary (memory, threads/mutex/cond, files/dirs, sync HTTP, window/input, clipboard, fonts, image codecs, video playback).
  - [`base/base_draw.h`](base/base_draw.h) — Pure-CPU XRGB 2D software canvas (`Color`, `Rect`, clip stack, fills/outlines, bilinear image blits, glyph text blitting).
  - [`base/base_ui.h`](base/base_ui.h) — Casey-style immediate-mode UI primitives (caller-owned POD state: `TextBox`, `ScrollState` smooth scroll + scrollbar, `ui_button`, `ui_link_text`, `ui_checkbox`, `ui_slider`, `ui_menu_list`).
  - [`base/base_gif.h`](base/base_gif.h) — Hardened animated GIF87a/89a LZW decoder, downscaler, and 24-bit BMP encoder.
  - [`base/base_json.h`](base/base_json.h) — Pull-style zero-alloc arena JSON scanner (`json_obj_begin`/`json_obj_next`/`json_arr_begin`/`json_arr_next`).
  - [`base/base_updater.h`](base/base_updater.h) — Freestanding SHA-256 (FIPS 180-4), SemVer comparator, and INI update manifest parser (supports HTTP(S) and local paths).
  - [`base/base_dl.h`](base/base_dl.h) — Declarative POSIX `dlopen` symbol-table loader.
  - [`base/nob.h`](base/nob.h) — Unified, hardened C11 build library built directly on `base.h` + `base_str.h`.
- **`platform/`** — Drop-in OS backends implementing `base/base_os.h` (zero ChanDesk code, zero `main()`):
  - **Linux (`dlopen`):** [`platform/os_linux_x11.c`](platform/os_linux_x11.c) (double-buffered MIT-SHM + Xdbe), [`platform/os_linux_font.c`](platform/os_linux_font.c) (FreeType2 + Fontconfig), [`platform/os_linux_net.c`](platform/os_linux_net.c) (`libcurl.so.4`), [`platform/os_linux_media.c`](platform/os_linux_media.c) (`libturbojpeg.so.0` → `libjpeg.so.8`, `libpng16.so.16`, `libwebp.so.7` → `libwebp.so.6`, GStreamer 1.0), [`platform/os_linux_sys.c`](platform/os_linux_sys.c).
  - **Windows (100% CRT-free, zero `msvcrt.dll`):** [`platform/os_win32_window.c`](platform/os_win32_window.c), [`platform/os_win32_font.c`](platform/os_win32_font.c), [`platform/os_win32_net.c`](platform/os_win32_net.c) (WinHTTP + Win32 fs/threads), [`platform/os_win32_media.c`](platform/os_win32_media.c) (WIC + Media Foundation + `waveOut`).
- **`tools/`** — Reusable native C11 dev tools:
  - [`tools/gen_containers.c`](tools/gen_containers.c) — Zero-dependency typesafe container codegen (`slice`, `array`, `ring`, `map`) reading a declarative `.def` table (e.g. [`app/containers.def`](app/containers.def) → [`gen/containers.h`](gen/containers.h)).
  - [`tools/clint/`](tools/clint/clint.h) & [`tools/clint_cli.c`](tools/clint_cli.c) — Reusable freestanding C11 static analysis library + agent-first CLI (`bin/clint`, formerly `style_check`) configured via [`.clint.ini`](.clint.ini): fused single-pass style checks (`type`, `long`, `comma`, `multi`, `lines`, `magic`), configurable libc/POSIX & include boundary detection with exclusion lists, and clustered exact/alpha-renamed token repetition detection (`--strict-rep`, `--base REV`, `--format compact|line|tsv`, unit tests in [`tools/test_clint.c`](tools/test_clint.c)).
- **Kit Docs & Starter:** [`KIT.md`](KIT.md) (copy-out guide for new C11 projects) and [`examples/hello_kit.c`](examples/hello_kit.c) (standalone starter verified by `./nob kit-check`).
- **`app/`** — ChanDesk application code only:
  - [`app/containers.def`](app/containers.def), [`app/chan_types.h`](app/chan_types.h), [`app/chan_jobs.h`](app/chan_jobs.h), [`app/chan_parse.h`](app/chan_parse.h), [`app/chan_api.h`](app/chan_api.h), [`app/chan_ui.h`](app/chan_ui.h), [`app/chan_internal.h`](app/chan_internal.h), [`app/chan_bench.h`](app/chan_bench.h)
  - [`app/chan_config.c`](app/chan_config.c), [`app/chan_nav.c`](app/chan_nav.c), [`app/chan_widgets.c`](app/chan_widgets.c), [`app/chan_comment_embed.c`](app/chan_comment_embed.c), [`app/chan_post.c`](app/chan_post.c), [`app/chan_views.c`](app/chan_views.c), [`app/chan_popovers.c`](app/chan_popovers.c), [`app/chan_jobs.c`](app/chan_jobs.c) (shared Linux+Win32 worker pool, disk cache, image LRU, JSON boundary), [`app/chan_main.c`](app/chan_main.c), [`app/test_core.c`](app/test_core.c).

## Keyboard & Mouse Shortcuts

| Action | Shortcut |
|---|---|
| Scale / Zoom UI | `Ctrl + Wheel`, `Ctrl + +` / `Ctrl + -` / `Ctrl + 0` |
| Back / Forward | Mouse buttons `8` / `9`, `Alt + Left` / `Alt + Right` |
| Open in new background tab | Middle-click thread, board, quotelink, or 4chan URL |
| Media context menu | Right-click any thumbnail, expanded media, or embed |
| New / Close / Reopen / Switch tab | `Ctrl + T`, `Ctrl + W` (or middle-click tab), `Ctrl + Shift + T`, `Ctrl + Tab` |
| Open Boards dropdown (`Enter` picks top) | `Ctrl + G` |
| Jump to `/board/` or `board/thread` | `Ctrl + L` |
| Filter catalog or thread | `Ctrl + F` |
| Refresh | `F5` or `Ctrl + R` |
| Page scroll / Top / Bottom | `PgUp` / `PgDn` / `Home` / `End` |
| Copy selected post text | Drag select + `Ctrl + C` |
| Reorder tabs / indicators | Drag tab horizontally (unread & dead/404 indicators) |
| Hide thread / Native Save As | Right-click thread → Hide thread; media Save As native picker |
| Built-in updater | Check/download/verify SHA-256 & self-replace via `./nob dist` manifest |
| Dismiss popovers / hovers | `Esc` |
