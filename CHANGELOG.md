# Changelog

## 0.1.4
- Fixed Windows custom window chrome corruption when minimizing a maximized window and bringing it back up (handled `WM_NCCALCSIZE` for both `wParam == TRUE` and `FALSE`, prevented `IsZoomed` clamping while iconic/offscreen, switched monitor lookup to `MonitorFromRect`, respected `IsIconic` in `WM_NCACTIVATE`, and re-synced DWM frame + client rect + repaint on unminimize).
- Opening a new NoteDesk instance while another instance is already running now opens directly to a fresh scratch file (or just the CLI/"Open With" files) via a kernel-released presence lock, inheriting settings and saving scratches to Recent without overwriting the primary instance's `[session]` tabs.

## 0.1.3
- Added Side-by-Side Split and Unified Inline Diff/Compare as first-class tabs (`Ctrl+Shift+D`, `F7`/`Shift+F7`, `--diff <fileA> <fileB>`, and `DIFF_*` agent commands), powered by a Patience + Myers engine with similarity-guided hunk pairing, intra-line word/character emphasis, syntax highlighting under diff tints, collapsible unchanged context folds, live auto-rediff, scrollbar overview minimap ticks, and undoable Left↔Right hunk merging (`»`/`«`).
- Eliminated startup gray-frame flashes and restored ~11–15 ms time-to-usage on maximized windows by deferring window reveal until Frame 1 is painted (`_NET_WORKAREA` / Win32 work-area pre-sizing), deferring heavy XIM/XRandR/Fontconfig probes past the first visible frame, coalescing X11 `ConfigureNotify` bursts, and removing Frame-1 cursor probes.
- Accelerated giant-file editing and syntax highlighting (SIMD SSE2 line/break scanning, chunked large piece inserts, async off-thread undo disk flushes, smart multi-line syntax checkpoints, and 64-bit LZ match extension), cutting `sqlite3.c` (9 MB / 257k lines) full indexing by ~36× and mid-file typing by ~14×.
- Fixed Markdown WYSIWYG and CSV/TSV table overlay, inlay, find-highlight, and bullet-point alignment across headings, nested lists, task items, blockquotes, inline code pills, GFM tables, and fenced code blocks.
- Upgraded annotations/inlays with optional `author=` name tags, progressive hover-reveal `×` dismiss, and right-click context menu actions (`Copy`, `Remove`, `Remove by Author`, `Clear All`).
- Fixed dirty tab close ("Discard Changes" confirmation no longer self-dismisses on the click frame), added undo/redo-to-clean dirty detection (`saved_cursor` + content hash), redesigned Recent Files into a clean column-aligned table, and fixed maximized-window typing/rendering stalls on Win64 and Linux X11.
- Added Windows console-subsystem CLI wrappers (`notedesk.com` and `notedesk-ctl.exe`) for seamless PowerShell/CMD `--ctl` piping, plus Agent protocol upgrades: tab/app `CHECKPOINT`/`RESTORE`, non-focus-stealing `WITH_TAB`/`tab=<idx>`, `SELECT_LINES`/`SELECT_POS`, `GET_IDLE` (`idle_ms`, `edit_idle_ms`), `gen=<N>` in `GET_STATE`/`GET_TABS`, consistent path quoting, and raw `'...'`/`r"..."` path literals.

## 0.1.2
- Added ChanDesk-style middle-mouse autoscroll with hold-to-drag and click-to-lock modes, deadzone + linear/quadratic speed curve, click-cancel swallowing, `Esc` cancel, scroll cursors, and premultiplied anti-aliased anchor icon.
- Deflate-compressed the embedded CJK fallback font (`DroidSansFallbackFull.ttf.z`), shrinking Linux and Win64 release binaries from ~4.8 MB to ~2.85 MB while preserving lazy zero-startup-cost decoding.
- Upgraded the self-updater with `.ndpatch` binary delta patching and automatic verified full-binary fallback, 2-attempt boot healthcheck with crash-loop rollback & quarantine, deferred background auto-check, monotonic sequence/expiry anti-replay policy, fallback manifest URL, optional Ed25519 signature verification, and immediate check when clicking the status-bar version pill or Check for Updates.
- Added a dedicated `Help` dropdown menu (`Alt+H`), upgraded the `F1` Help Card, added an offline-ready scrollable Changelog modal, fixed topbar dropdown hover glitches and zero-gap flush attachment, and wired all remaining UI tooltips, tips, and status hints live to the keybinding registry.
- Unified popup/modal headers with full-bleed window-chrome bars and flush top-right buttons, matched the Keybindings scrollbar (`16dp` flush right-edge) to the main editor, and eliminated modal scroll lag via O(1) partially-indexed line caching, VSync-locked popover wheel scroll, modal scroll fast-paint, and SSE2 alpha blending.

## 0.1.1
- First-class Windows IMM32/TSF and Linux XIM IME support: inline preedit composition with active-clause underlines, cursor-anchored candidate/emoji popups (`CFS_EXCLUDE` + `IMR_QUERYCHARPOSITION`), and clean click-to-commit across the editor, text boxes, and table cells.
- Embedded CJK fallback font (`DroidSansFallbackFull.ttf`) bundled directly inside the `notedesk` / `notedesk.exe` binaries with lazy zero-startup-cost loading.
- Fixed Win64 borderless custom window chrome white outlines on left, bottom, and right edges, added Win11 DWM dark-mode/border theme sync, and eliminated black resize flashes via live resize repainting and pixel preservation on both Windows and Linux.
- Added classic `File`, `Edit`, `View`, and `Tools` dropdown menu bar (default ON, with responsive auto-folding when skinny, `Alt+F`/`E`/`V`/`T` & `F10` hotkeys, hover-to-switch, and full Windows keyboard navigation) plus a Settings toggle to expand the flat toolbar.
- Fixed horizontal scrolling when Word Wrap is off with Wide Margins enabled, prevented horizontal scroll snap-back when selecting across shorter/empty lines, eliminated vertical scrollbar sawtooth/lag jitter, and added OS-detected scroll speed with custom override & reset.
- Plain release binary names (`notedesk` and `notedesk.exe`) and full Windows 10/11 application manifest (Common Controls v6, PerMonitorV2 DPI, UTF-8 activeCodePage, SegmentHeap, LongPathAware).
- Rewrote Windows Agent IPC server to overlapped multi-instance named pipes (`\\.\pipe\notedesk_agent`) with dedicated event-driven worker thread, instant `CancelIoEx` teardown on Settings toggle, concurrent `--ctl` retry handling, and redirected-stdout safety for PowerShell pipes.
- Upgraded disk undo/redo persistence (`.ndundo`) to v2 varint + delta-encoded + LZ-compressed + 64-bit checksummed binary format supporting up to 1,000,000 entries / 256 MB per file with backward-compatible v1 loading.

## 0.1.0
- Initial release of NoteDesk for Linux x64 and Windows x64.
- Multi-tab editor with draggable tabs, tab hover previews, reopen closed tab (`Ctrl+Shift+T`), session restore, auto-saved scratch files, and Recent Files menu with hover previews.
- Large-file support with instant start/end navigation, virtual scrolling, external file change detection (`Ctrl+R` reload / clean auto-reload), and binary-safe viewing.
- Persistent per-file Undo/Redo history across restarts.
- Four themes (`Slate Dark`, `Paper Light`, `Midnight`, `High Contrast`) with live hover preview, syntax highlighting and auto-detection for 26 languages (including Odin, TOML, Markdown, CSV, and TSV), and per-file language/view preferences.
- Markdown WYSIWYG mode (`Ctrl+Shift+M`) with scaled headings, inline formatting, task checkboxes, fenced code blocks with `Copy`, inline GFM pipe tables (sortable, in-cell editable), and centered local images with hover details tooltips.
- CSV & TSV WYSIWYG spreadsheet grid mode with sticky header toggle, auto-sized and resizable columns, numeric-aware sorting, row/column editing, TSV clipboard copy/paste, and rainbow-colored raw text mode.
- Editing tools: Find & Replace (`Ctrl+F`/`Ctrl+H`) with Case-Sensitive (`Aa`) and Whole-Word (`W`) toggles, Go To Line (`Ctrl+G`), bracket match highlighting, smart selection wrapping, auto-indent, block indent, move/duplicate/comment/sort lines, trim whitespace, case conversion, line ending conversion (`LF`/`CRLF`/`CR`), show whitespace, selection word/char count, and `F5` date/time insert.
- `Ctrl+Click` file and URL links with hover details tooltips and OS default app fallback, plus OS drag-and-drop in and out.
- Editable Keybindings GUI with live conflict highlighting, `Ctrl+P` Command Palette, `F1` Keyboard Shortcuts sheet, Wide-Monitor reading margins, Distraction-Free Mode (`F11`/`Alt+Enter`), HiDPI scaling, live-reloading `config.ini`, Linux & Windows "Open With" registration (`--register`/`--unregister`), built-in `notedesk --ctl` CLI + Agent IPC with Tufte right-margin inlays, and self-updater.
