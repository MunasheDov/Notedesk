# NoteDesk

Fast, zero-dependency pure C11 native desktop notepad for Linux (X11/FreeType via `dlopen`) and Windows x64 (CRT-free Win32/DirectWrite), built on the reusable C11 Copy-Out Kit (`base/` + `platform/`).

## Features

- **Arbitrary-Size Files**: Read-only memory-mapped (`mmap` / `MapViewOfFile`) piece-table document engine with instant top & bottom preload, progressive background line indexing, virtual viewport scrolling & rendering, and streaming atomic saves.
- **Scratch File System & Recent Files**: Open a new instance or tab and start typing immediately — scratch notes auto-save to `<config>/scratches/`, appear in the **Recent** menu, and can be promoted to real files anytime via **Save As (`Ctrl+Shift+S`)**.
- **Persistent Cache-Backed Undo/Redo**: Compact edit deltas stored in `<cache>/undo/` across restarts with file-signature verification and automatic LRU cache cleanup.
- **Four Curated Themes + Syntax Highlighting & Markdown WYSIWYG**: `Slate Dark`, `Paper Light`, `Midnight`, and `High Contrast` themes with live hover/keyboard preview, ChanDesk's Power-of-Ten bounded syntax highlighter (22 languages including Markdown with syntax-highlighted fenced code blocks and heuristic auto-detection), plus Obsidian-style hybrid live-preview **Markdown WYSIWYG** (`Ctrl+Shift+M` or toolbar toggle) featuring scaled headings, inline formatting, blockquotes, horizontal rules, clickable `[ ]`/`[x]` task checkboxes, Ctrl+Click links, and fenced code cards with interactive `Copy` buttons.
- **Unified Command Registry & `Ctrl+P` Command Palette**: Single-source-of-truth command table driving global shortcuts, fuzzy `Ctrl+P` Command Palette, `F1` Keyboard Shortcuts sheet, Tools popover, and right-click Context Menus with zero drift.
- **OS File Drag-and-Drop & Spall Profiling**: Native file drag-and-drop (`Xdnd` v5 on Linux, `WM_DROPFILES` on Win64) with visual drop overlay, plus `--prof=<file.spall>` built-in Spall trace instrumentation.
- **Wide-Monitor Margins & Distraction-Free Mode**: Physical-inch reading-column centering (`Off`, `Auto`, `Compact`, `Balanced`, `Wide`) for ultrawide displays, plus chrome-free fullscreen Distraction-Free Mode (`F11` / `Alt+Enter`).
- **Sub-Millisecond Fast-Paint Typing**: Dirty-band single-line software repaint path for low-latency typing and caret blinking, paired with critically damped smooth scrolling and 0% idle CPU.
- **Full CJK Support**: Comprehensive Linux & Windows CJK font fallbacks, XIM/IME UTF-8 input, CJK-aware word boundaries, and CJK kinsoku-aware intelligent word wrap.
- **Desktop Ergonomics & Utilities**: Multi-tab draggable strip, right-click Editor & Tab context menus, status-bar Indentation menu (`Spaces`/`Tabs` & width `2`/`4`/`8`), full arrow-key/Enter keyboard navigation across popovers & submenus, `F1` Keyboard Shortcuts help sheet, native Open/Save file pickers, debounced live-preview Font Selector & Font Rendering mode selector, Line Numbers toggle, Intelligent Word Wrap toggle (`Alt+Z`), Show Whitespace toggle, Line Ending conversion (`LF`/`CRLF`/`CR`), Find & Replace (`Ctrl+F`/`Ctrl+H`), Go To Line (`Ctrl+G`), Auto-indent, `Tab`/`Shift+Tab` block indent, `Alt+Up`/`Down` move lines, `Ctrl+D` duplicate, `Ctrl+/` line comment, Trim trailing whitespace, Sort lines, Case conversion, and a security-hardened HTTPS + SHA-256 self-updater.

## Building

Bootstrap `nob` once:
```bash
cc -std=c11 -O2 -I. -o nob nob.c          # Linux
gcc -std=c11 -O2 -I. -o nob.exe nob.c     # Windows
```

Commands:
```bash
./nob                 # Codegen + lint + Linux Release (bin/notedesk)
./nob debug           # Linux Debug (ASan + UBSan)
./nob prof            # Spall-instrumented build (bin/notedesk_prof --prof=trace.spall + bin/prof_dump)
./nob test            # Unit tests + clint tests + headless G-buffer UI verifier
./nob debug test      # Full test & UI verification suite under ASan + UBSan
./nob win             # CRT-free Win64 cross-build (bin/notedesk.exe)
./nob dist            # Linux + Win64 Release bundles + SHA-256 dist/notedesk-manifest.ini
./nob kit-check win   # Verify base/ + platform/ decoupling on Linux + Win64
```
