# Address Bar, Clickable Links, and Shell Pipes

Back to [Help Index](help://index)

Inspired by classic text-first editors, NoteDesk lets you open paths, jump to headings, follow links, and filter text with command-line tools right from your document.

## Address Bar and History

- Press **`Ctrl+L`** (or click the address bar) to edit the current file path or address directly.
- Type a file path, `path:line:col`, a `help://` topic, a `settings:` link, or `|command`, then press `Enter`.
- Move backward and forward in a tab with **`Alt+Left`** and **`Alt+Right`** (or mouse Back and Forward buttons).

## Clickable Links and References

Hold `Ctrl` and click (or middle-click) text in any file to open it:

- **`file:line:col`** and relative file paths open directly in NoteDesk at that exact line and column.
- **`#heading-name`** jumps to the matching heading in Markdown, Org, AsciiDoc, or LaTeX files.
- **`help://topic`** opens built-in help pages, and **`settings:`** links jump straight to Settings.
- **Web links and other file types** open in your system's default app.

## Filtering Text Through a Command (`|command`)

- Select the text you want to transform (or leave nothing selected to transform the whole file).
- Choose **`Tools > Pipe Selection…`**, or press `Ctrl+L` and type `|command` (for example `|sort -u` or `|jq .`).
- NoteDesk sends the text to the command and replaces it with the output in one undo step, so `Ctrl+Z` restores your original text cleanly.

See also: [Keyboard Shortcuts](help://shortcuts) | [Document Modes](help://modes)
