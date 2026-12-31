# Document Modes

Back to [Documentation Index](help://index)

NoteDesk adapts its chrome, views, and menus to the active tab's **Document Mode** using progressive disclosure. Simple scratch notes stay uncluttered, while specialized tools appear automatically when you need them.

## Available Modes

| Mode | Typical Files | Default View & Capabilities |
| --- | --- | --- |
| **Plain** | `.txt`, `.log`, Scratch tabs | Fast raw text editor with minimal chrome |
| **Code** | `.c`, `.h`, `.py`, `.rs`, `.go`, `.js`, `.json`, `.toml`, `.ini`, etc. | Syntax highlighting, auto-indent, line comments, JSON Tree View, Hex View |
| **Document** | `.rtf`, `.docx`, `.odt`, `.doc`, `.epub` | Word Processing Mode, Page Layout, ruler, Reveal Codes, Document Outline, rich exports |
| **Markdown** | `.md`, `.markdown`, `help://` docs | Hybrid Markdown WYSIWYG, inline tables, checkboxes, images, internal `#heading` anchors |
| **HTML** | `.html`, `.htm`, `.xhtml` | Raw HTML highlighting or live HTML WYSIWYG preview |
| **Spreadsheet** | `.csv`, `.tsv`, `.xlsx`, `.ods` | Interactive Table Grid, sticky header row, column sorting, formatting, multi-sheet tabs |
| **Database** | `.sqlite`, `.db`, `.sqlite3` | Structured SQLite table browser and inspection view |

## Switching Modes

- **Automatic Detection**: Opening a file or changing its syntax language automatically derives the matching Document Mode.
- **Manual Override**: Click the **Mode pill** in the status bar or run **Select Document Mode…** from `View` or the Command Palette (`Ctrl+P`).
- **Progressive Menus**: Mode-specific items (such as `Export PDF/DOCX/ODT`, `HTML WYSIWYG`, `Page Layout`, and `Toggle Line Comment`) automatically scope to relevant modes while `Edit > Settings…` and Command Palette (`Ctrl+P`) remain accessible everywhere.

See also: [Supported Formats](help://formats) | [Keyboard Shortcuts](help://shortcuts)
