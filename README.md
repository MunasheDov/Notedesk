# NoteDesk

A lightweight text editor for Linux and Windows.

![Markdown WYSIWYG](docs/screenshots/markdown_wysiwyg.png)

![Side-by-Side Diff Tab](docs/screenshots/diff_split.png)

![CSV Table View](docs/screenshots/csv_table.png)

![Odin Syntax Highlighting](docs/screenshots/code_odin.png)

![Light Theme and Margin Annotations](docs/screenshots/toml_light_inlays.png)

## Features

- Multi-tab editing with draggable tabs, tab hover previews, reopen closed tab (`Ctrl+Shift+T`), and optional session restore
- Auto-saved scratch notes with tabular Recent Files list (`Name`, `Location`, `Lines`, `Modified`) and hover previews
- Side-by-side and unified Diff/Compare tabs (`Ctrl+Shift+D`, `F7`/`Shift+F7`, `--diff A B`) with Patience+Myers diffing, intra-line highlights, collapsible unchanged regions, overview minimap, and one-click undoable hunk merging
- Handles very large files and binary files without locking up (mmap piece table, SIMD line indexing, incremental syntax cache)
- Persistent per-file undo and redo history across restarts with exact clean-state detection
- External file change detection (auto-reloads unmodified files, prompts to reload modified ones with `Ctrl+R`)
- Four themes (Dark, Light, Midnight, High Contrast) with live hover preview and HiDPI scaling
- Wide-monitor reading margins and fullscreen distraction-free mode (`F11` / `Alt+Enter`)
- Syntax highlighting and language detection for 26 languages including C, C++, Odin, Rust, Go, Python, JavaScript/TypeScript, TOML, JSON, SQL, Markdown, CSV, and TSV
- Markdown live-preview mode (`Ctrl+Shift+M`) with headings, inline formatting, task checkboxes, code blocks with Copy, inline sortable/editable tables, and centered local images with hover details
- CSV and TSV table view (`Ctrl+Shift+M`) with sticky header toggle, resizable columns, numeric-aware sorting, in-cell editing, spreadsheet copy/paste, and color-coded columns in raw text mode
- Find and Replace (`Ctrl+F` / `Ctrl+H`) with case-sensitive and whole-word matching, Go To Line (`Ctrl+G`), bracket match highlighting, smart selection wrapping, auto-indent, block indent, move/duplicate/comment/sort lines, trim whitespace, case conversion, line ending conversion (`LF`/`CRLF`/`CR`), show whitespace, and selection word/character counts
- `Ctrl+Click` file and URL links with hover details (opens unsupported files in the OS default app) and drag-and-drop in and out of the window
- CJK font fallback, IME input, and CJK-aware word wrapping
- Command palette (`Ctrl+P`), editable keybindings with conflict detection, `F1` shortcut sheet, live-reloading `config.ini`, OS "Open With" registration (`--register` / `--unregister`), CLI/agent control (`--ctl`, `--agent`, author-tagged margin annotations, checkpoints, `GET_IDLE`), and built-in updater
