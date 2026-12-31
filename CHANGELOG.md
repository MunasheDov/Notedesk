# Changelog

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
