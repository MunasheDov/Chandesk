# ChanDesk Agent Guide

## Validation (Always Run Before Finishing)

```bash
./nob test              # Codegen + clint + test_core + test_clint + G-buffer UI verifier
./nob debug test        # Same suite under ASan + UBSan
./nob all               # Full Linux + tests + verify-ui + CRT-free Win64 build
./nob kit-check         # Verify base/ + platform/ stay 100% decoupled from app/
```

`./nob test` automatically builds and runs `bin/ui_verify` (headless FreeType2 widget-tree & per-pixel G-buffer audit across all views, popovers, narrow 800x600, HiDPI 1.5x, and a deterministic widget-tree fuzzer).

## Widget Unification Rule (Enforced by `verify-ui`)

**Never handroll ad-hoc interactive widgets** (e.g., raw `rect_contains(r, mouse_x, mouse_y)` + `draw_rect_fill` + `draw_text`) in feature/view files.

1. **Reuse kit widgets first** from `base/base_ui.h`:
   - `ui_button`, `ui_icon_button`, `ui_icon_toggle_button`, `ui_icon_seg_button`
   - `ui_link_text`, `ui_textbox`, `ui_checkbox`, `ui_slider`, `ui_scrollbar`
   - `ui_list_row` (hoverable/selectable list rows), `ui_menu_list` (menus/popovers)
   - `ui_surface_begin` / `ui_surface_end` (non-interactive backgrounds/containers)
2. **If a genuine new domain widget is needed**, implement it as a reusable typed widget in `app/chan_widget_reg.h` or `app/chan_widgets.c`, register its `ChanWidgetType` in `chan_ui_verify_register_app()`, and call it from views.
3. **Never add generic widget-scope escape hatches.** Only `base/base_ui.h`, `app/chan_widget_reg.h`, and `app/chan_widgets.c` are official widget origins. Raw `rect_contains` mouse hit-tests outside official interactive widgets fail with `UNOFFICIAL_WIDGET`; widget scopes outside official files fail with `UNREGISTERED_WIDGET_SITE`.
4. For purely non-interactive geometric containment (e.g., viewport culling, popover hit-capture, scroll area bounds), use `ui_region_contains(r, x, y)` instead of `rect_contains`.

## Headless UI Debugging (`./nob verify-ui`)

Pass tool flags after `--`:

```bash
./nob verify-ui -- --list-scenarios
./nob verify-ui -- --scenario settings --dump-tree
./nob verify-ui -- --scenario catalog --width 800 --height 600 --dump-on-fail /tmp/ui_dbg
./nob verify-ui -- --cmds 'step 2; click-widget "gear"; step 2; dump-png /tmp/ui_dbg snap'
./nob verify-ui -- --scenario thread --fuzz 200 --seed 42
```

`--dump-on-fail <dir>` and `dump-png <dir> <prefix>` write:
- `<prefix>_frame.png` (rendered framebuffer with real bundled FreeType fonts)
- `<prefix>_widgets.png` (per-pixel widget-ID G-buffer; bright magenta = unowned/unofficial pixels)
- `<prefix>_overdraw.png` (per-pixel overdraw heatmap)
- `<prefix>_tree.txt` (indented widget tree with parent/child, layer, visible pixels, and source `file:line`)

## Core Constraints (`clint`)

- Pure C11, zero libc/POSIX in `base/` and `app/` (outside test/bench/verify allowlists in `.clint.ini`).
- Max 1000 lines per file (`clint` enforces `max_file_lines = 1000`), single statement per line, no unexplained magic numbers.
- Keep `base/` and `platform/` 100% free of `app/` or `chan_` references (`./nob kit-check`).
- Win64 builds are CRT-free with `-Wstack-usage=4096` — never put large structs/arrays on the stack.
