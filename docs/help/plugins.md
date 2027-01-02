# Customization, Plugins, and Automation

Back to [Help Index](help://index)

You can tailor NoteDesk to your workflow through plain settings files, safe add-on plugins, and optional local automation.

## Live Settings Files

Every file in your NoteDesk settings folder reloads as soon as you save it:

- **`config.ini`**: Your preferences and custom keyboard shortcuts (see [Settings Reference](help://settings)).
- **`tasks.ini`**: Per-filetype run commands (`Ctrl+F5` / `Shift+F5`) and external formatters (`Shift+Alt+F`). Open anytime via **`Tools > Configure File Tasks…`**.
- **`themes/*.ini`**: Custom color schemes, also editable live in **Theme Studio** (`View > Theme Studio…`).
- **`langs/*.ini`**: Custom keywords, comments, and heading rules for extra languages.
- **`menus.ini`**: Hide menu entries you do not use or add your own commands and plugin actions.
- **`tweaks.ini`**: Fine-tune spacing, UI text sizes, and timing.

## File Tasks (`Ctrl+F5` / `Shift+F5`)

Press **`Ctrl+F5`** or **`Shift+F5`** (or **`Tools > Run File Task`**) to compile/run a command for the current file's extension. (`Shift+F5` is provided as a conflict-free alias for Linux desktops such as XFCE/KDE where the window manager grabs `Ctrl+F5` for workspace switching; you can also right-click **`Tools > Run File Task`** to assign any shortcut.)

- **Built-in defaults**: `.c`, `.cpp`/`.cc`/`.cxx`, `.rs` compile to a temporary executable and run automatically (cleaning up afterward), and `.py`, `.sh`, `.js`/`.mjs`, `.go` run directly out of the box. Unsaved changes in existing files are saved before running.
- **Configure custom tasks**: Choose **`Tools > Configure File Tasks…`** (or run `Configure File Tasks…` in `Ctrl+P`) to create and open `tasks.ini` in your settings folder. Save the file to apply changes immediately.
- **Section format**: Add `[<ext>]` (or `[default]` as a fallback) with `cmd = ...`, optional `error_format = $file:$line:$col: $sev: $msg`, and optional `timeout_ms = 10000`.
- **Template variables**: `$filepath`, `$file`, `$filedir`, `$filestem`, `$fileext`, `$line`, `$col`, `$sel`.
- **Diagnostics & Per-Tab Output Console**: Whenever a task prints stdout/stderr or exits non-zero, NoteDesk opens the resizable **Output Console** (`Ctrl+Shift+U` / `Tools > Output Console`) at the bottom without stealing editor focus. Each tab keeps its own lazy output channel with smart auto-follow (jumping to a header via `Ctrl+Click` keeps the active output visible), a header channel switcher + **Pin** button, full editing with ANSI color support, an **Append** toggle (defaults to undoable replace), per-tab pop-out (`output://task/<uid>`), and two-step `Esc` (first returns focus to editor, second hides the drawer). Compiler errors attach per-tab directly to source lines (`Alt+]` / `Alt+[` to jump).
- **External formatters**: Add `[format.<ext>]` with `cmd = ...` (stdin -> stdout) to override `Shift+Alt+F` for that filetype.

## Plugins

- **Safe Plugins**: Add-on plugins run with strict limits so a buggy or slow plugin cannot hang the editor. If a plugin fails repeatedly, NoteDesk disables it and records the error.
- **Custom Actions**: Plugins can add entries to menus through `menus.ini` and transform text in the current tab.
- **Troubleshooting**: Open [Settings Diagnostics](settings:diagnostics) anytime to check your settings folder and review plugin or task errors.

## External Automation

- When [External automation](settings:Editor#agent_ipc) is turned on in Settings, local tools and coding assistants can inspect open tabs, edit text, leave margin notes, and manage checkpoints through `notedesk --ctl`.
- Step through margin notes with `Alt+]` and `Alt+[`, or clear them with `Alt+Escape`.

## Related Settings

- [Theme](settings:Appearance#theme)
- [External automation](settings:Editor#agent_ipc)
- [Diagnostics](settings:diagnostics)

See also: [Settings Reference](help://settings) | [Address Bar & Shell Tools](help://plan9)
