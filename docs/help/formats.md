# Supported Formats

Back to [Help Index](help://index)

NoteDesk opens, edits, and exports everyday text, code, document, table, and database files out of the box.

## Text and Code

- **40 Built-in Languages**: Plain Text, C, C++, Python, Rust, JavaScript/TypeScript, Shell, Go, Java, C#, SQL, HTML, CSS, JSON, Assembly, Lua, Zig, Haskell, Lisp, Diff, INI, Markdown, Odin, TOML, YAML, UnityYAML, ShaderLab/HLSL/Cg/Compute, CSV, TSV, Org, AsciiDoc, reStructuredText, LaTeX, XML/SVG, Makefile, GDScript, Godot Scene, Graphviz DOT, Wavefront OBJ/MTL, and Log files.
- **Custom Languages**: Place `.ini` language files in your `langs/` settings folder to add syntax colors for other languages.
- **Large and Binary Files**: Very large files open quickly without loading everything at once. Switch to **Hex View** to inspect raw bytes.

## Documents, Tables, and Databases

| Format | Open | Save / Export | Default View |
| --- | --- | --- | --- |
| Markdown (`.md`) | Yes | Yes | Formatted preview or raw text |
| HTML (`.html`, `.htm`) | Yes | Export HTML | Formatted preview or raw source |
| Rich Text (`.rtf`) | Yes | Yes / Export RTF | Formatted document |
| Word (`.docx`) | Yes | Yes / Export DOCX | Formatted document |
| OpenDocument (`.odt`) | Yes | Yes / Export ODT | Formatted document |
| Legacy Word (`.doc`) | Yes | Export | Formatted document |
| E-Book (`.epub`) | Yes | Export | Formatted document |
| PDF (`.pdf`) | — | Export PDF | Page layout |
| Tables (`.csv`, `.tsv`) | Yes | Yes | Table grid or raw text |
| Workbooks (`.xlsx`, `.ods`) | Yes | Multi-sheet | Table grid with sheet tabs |
| Structured Data (`.json`, `.asmdef`, `.inputactions`, `.shadergraph`) | Yes | Yes | Tree view or raw text |
| Unity Assets (`.unity`, `.prefab`, `.mat`, `.asset`, `.anim`, `.controller`) | Yes | Yes | Hierarchy / Material Inspector or UnityYAML source |
| Unity Shaders & UI (`.shader`, `.hlsl`, `.cginc`, `.compute`, `.uxml`, `.uss`) | Yes | Yes | Syntax-highlighted code with folding |
| SQLite (`.sqlite`, `.db`, `.sqlite3`) | Yes | Export CSV / edit with plugin | Table browser and SQL console |

## Comparing Files

- Compare two files side by side or inline with `Ctrl+Shift+D`, `Tools > Compare Files…`, or `notedesk --diff A B`.
- Step between changes with `F7` and `Shift+F7`, and copy individual changes across with full undo.

## Related Settings

- [Highlight syntax](settings:Editor#syntax_highlight)
- [Word wrap](settings:Editor#word_wrap)
- [Format on save](settings:Editor#format_on_save)

See also: [Document Modes](help://modes) | [Settings Reference](help://settings)
