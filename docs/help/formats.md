# Supported Formats

Back to [Documentation Index](help://index)

NoteDesk includes a built-in format codec registry and custom view drivers with zero external runtime dependencies.

## Text & Source Code

- **30 Built-in Languages**: Plain Text, C, C++, Python, Rust, JavaScript/TypeScript, Shell, Go, Java, C#, SQL, HTML, CSS, JSON, Assembly, Lua, Zig, Haskell, Lisp, Diff, INI, Markdown, Odin, TOML, CSV, TSV, Org, AsciiDoc, reStructuredText, and LaTeX.
- **Custom Grammars**: Drop `.ini` grammar files into the `langs/` config directory for live-reloading syntax highlighting.
- **Large & Binary Files**: Memory-mapped piece table handles multi-gigabyte files without loading them into RAM; toggle **Hex View** for binary inspection.

## Rich Documents & Spreadsheets

| Format | Read | Write / Export | View Mode |
| --- | --- | --- | --- |
| Markdown (`.md`) | Yes | Yes | Markdown WYSIWYG / Raw |
| HTML (`.html`, `.htm`) | Yes | Export HTML | HTML WYSIWYG / Raw |
| Rich Text (`.rtf`) | Yes | Yes / Export RTF | Word Processing Mode |
| Word (`.docx`) | Yes | Yes / Export DOCX | Word Processing Mode |
| OpenDocument (`.odt`) | Yes | Yes / Export ODT | Word Processing Mode |
| Legacy Word (`.doc`) | Yes | Export | Word Processing Mode |
| E-Book (`.epub`) | Yes | Export | Word Processing Mode |
| PDF (`.pdf`) | — | Export PDF | Print / Page Layout |
| Tables (`.csv`, `.tsv`) | Yes | Yes | Table Grid / Raw |
| Workbooks (`.xlsx`, `.ods`) | Yes | Multi-sheet | Table Grid (Sheet Tabs) |
| Structured Data (`.json`) | Yes | Yes | JSON Tree View / Raw |

## Diff & Comparison

- Open side-by-side or unified diffs via `Ctrl+Shift+D`, `Tools > Compare Files…`, or `--diff A B`.
- Navigate changes with `F7` / `Shift+F7` and merge individual hunks with full undo support.

See also: [Document Modes](help://modes) | [Settings Reference](help://settings)
