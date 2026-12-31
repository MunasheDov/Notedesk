# Plan 9 & Acme-Inspired Features

Back to [Documentation Index](help://index)

NoteDesk brings classic Plan 9 / Acme text-centric workflows into a modern native editor: every path, reference, URI, and shell filter is directly actionable from text.

## Hybrid Address Bar & Tab History

- Press **`Ctrl+L`** (or click the Address Bar) to edit the current file path or URI directly.
- Enter any local path, `path:line:col`, `help://<topic>`, or `|<shell command>` and press `Enter`.
- Navigate backward and forward per tab with **`Alt+Left`** and **`Alt+Right`** (or mouse Back / Forward buttons). History persists across files and `help://` pages.

## Plumber Routing

- Clicking (or `Ctrl+Click` / middle-clicking) structured text routes through NoteDesk's built-in **Plumber**:
  - **`file:line:col`** and relative file paths open directly in NoteDesk at the exact line and column.
  - **`#heading-slug`** jumps to the matching Markdown, Org, AsciiDoc, or LaTeX heading.
  - **`help://<topic>`** opens built-in MSDN-style documentation tabs.
  - **Web URLs & unsupported binaries** open safely in your OS default application.

## Shell Pipe (`|command`)

- Select any region of text (or leave no selection to operate on the entire document), then choose **`Tools > Pipe Selection…`** or focus the Address Bar (`Ctrl+L`) and type `|<command>` (for example `|sort -u` or `|jq .`).
- NoteDesk pipes the selected bytes into the command's standard input and replaces the range with its standard output as a single undoable edit (`Ctrl+Z` reverts cleanly).

See also: [Keyboard Shortcuts](help://shortcuts) | [Document Modes](help://modes)
