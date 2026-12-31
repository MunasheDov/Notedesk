# Plugins, Live Data Layers & Agent IPC

Back to [Documentation Index](help://index)

NoteDesk is extensible at three layers without recompiling the binary: live-reloading configuration data, sandboxed plugins, and local Agent IPC.

## Hybrid Plugin Runtime

- **Fuel-Metered WebAssembly (`.wasm`)**: Portable plugins run inside a bounded, fuel-metered WASM sandbox so runaway scripts cannot freeze the editor.
- **Isolated Guest C-FFI**: Native guest plugins communicate across an isolated boundary with structured error capture and automatic quarantine on faults.
- **Menu & Command Binding**: Plugins can expose custom menu entries via `menus.ini` and execute transformations against the active buffer.

## Live-Reloading Data Layers

All files in your NoteDesk config directory reload automatically when saved:

- **`config.ini`**: Core preferences and `[keybindings]` overrides (see [Settings Reference](help://settings)).
- **`themes/*.ini`**: Custom color palettes edited live in **Theme Studio** (`View > Theme Studio…`).
- **`langs/*.ini`**: Custom keyword, comment, and heading rules for additional languages.
- **`menus.ini`**: Hide built-in menu entries or append custom command and plugin items.
- **`tweaks.ini`**: Fine-tune layout spacing, font sizes, and animation timing.

## Local Agent IPC (`agent.sock` & `--ctl`)

- When **Agent interface (IPC)** is enabled in Settings, external tools and AI agents can inspect open tabs, read/write text ranges, create author-tagged margin annotations, and manage checkpoints via `notedesk --ctl`.
- Step through agent margin hints with `Alt+]` / `Alt+[` or clear them with `Alt+Escape`.

See also: [Settings Reference](help://settings) | [Plan 9 Features](help://plan9)
