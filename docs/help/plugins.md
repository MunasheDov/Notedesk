# Customization, Plugins, and Automation

Back to [Help Index](help://index)

You can tailor NoteDesk to your workflow through plain settings files, safe add-on plugins, and optional local automation.

## Live Settings Files

Every file in your NoteDesk settings folder reloads as soon as you save it:

- **`config.ini`**: Your preferences and custom keyboard shortcuts (see [Settings Reference](help://settings)).
- **`themes/*.ini`**: Custom color schemes, also editable live in **Theme Studio** (`View > Theme Studio…`).
- **`langs/*.ini`**: Custom keywords, comments, and heading rules for extra languages.
- **`menus.ini`**: Hide menu entries you do not use or add your own commands and plugin actions.
- **`tweaks.ini`**: Fine-tune spacing, UI text sizes, and timing.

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
