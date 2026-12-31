# Changelog

## 0.1.0
- Initial release of NoteDesk (pure C11 native Linux + CRT-free Win64 desktop notepad).
- Multi-tab draggable tab strip with auto-saved scratch files and Recent Files menu.
- Memory-mapped (`mmap` / `MapViewOfFile`) piece-table editor for arbitrary-size files with instant top/bottom preload, virtual viewport scrolling & rendering, and sub-millisecond fast-paint typing.
- Persistent cache-backed delta Undo/Redo history across restarts with automatic LRU cleanup.
- Four curated themes (`Slate Dark`, `Paper Light`, `Midnight`, `High Contrast`) with syntax highlighting and automatic language detection (22 languages including Markdown with embedded syntax-highlighted fenced code blocks).
- Obsidian-style hybrid live-preview Markdown WYSIWYG (`Ctrl+Shift+M` / toolbar button) with scaled headings, inline bold/italic/strike/code, Ctrl+Click links, blockquotes, horizontal rules, clickable task checkboxes, and fenced code cards with language labels and `Copy` buttons.
- Unified single-source-of-truth command registry powering global shortcuts, `Ctrl+P` fuzzy Command Palette, `F1` Keyboard Shortcuts sheet, Tools popover, and right-click Editor & Tab context menus.
- Native OS file drag-and-drop (`Xdnd` v5 on Linux, `WM_DROPFILES` on Win64) with drop overlay, and `--prof=<path>` Spall profiler instrumentation.
- Physical-inch wide-monitor reading margins (`Off`, `Auto`, `Compact`, `Balanced`, `Wide`) and Distraction-Free Mode (`F11` / `Alt+Enter`).
- Full CJK font fallback, XIM/IME UTF-8 input, CJK word boundaries, and CJK-aware intelligent word wrap.
- Right-click Editor & Tab context menus, status-bar Indentation menu, full keyboard navigation across popovers & settings submenus, and `F1` Keyboard Shortcuts help sheet.
- Native file open/save dialogs, debounced live-preview font selector & font rendering mode selector, line numbers toggle, show whitespace toggle, line ending conversion (LF/CRLF/CR), Find & Replace, Go To Line, and a security-hardened HTTPS + SHA-256 self-updater.
