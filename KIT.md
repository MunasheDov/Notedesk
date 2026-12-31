# C11 Copy-Out Kit Guide (`KIT.md`)

This repository contains a **zero-dependency, freestanding C11 desktop application kit** cleanly separated from `app/`. To start a new native Linux + Windows project, copy the kit directories verbatim and read this guide.

## 1. Copy-Out Checklist

Copy these paths into your new project root (zero edits required):

```text
base/           # Freestanding C11 core, OS contract, draw, UI, GIF, JSON, prof, updater, nob
platform/       # Drop-in Linux (dlopen) and Win32 (CRT-free) backends for base/base_os.h
tools/          # gen_containers.c, gen_tweaks.c, prof_dump.c, clint_cli.c, clint/
.clint.ini      # Style, boundary & repetition rules (edit roots/boundaries for your app name)
assets/fonts/   # Roboto-Regular.ttf, Roboto-Bold.ttf, JetBrainsMono-Regular.ttf
```

Verify the kit stays 100% decoupled from `app/` at any time with:

```bash
./nob kit-check
```

## 2. Module Inventory (`base/`)

| Header | Purpose |
|---|---|
| `base/base.h` | Scalar types (`i8..u64`, `f32`/`f64`, `b32`, `isize`/`usize`/`uptr`), math, `mem_*`, `Arena`, TLS scratch arena pair (`scratch_begin`/`scratch_end`), hashes, UTF-8 |
| `base/base_str.h` | `Str`, `Cut`, `StrBuf`, `cstr_*`, `str_*`, number parsing, `sb_fmt`/`cstr_fmt`/`str_fmt` |
| `base/base_os.h` | Cross-platform OS contract: threads, files/dirs, HTTP, window/input, `OS_LoopConfig`, fonts, codecs, video |
| `base/base_draw.h` | Pure-CPU XRGB 2D software canvas (`SwCanvas`, `Color`, `Rect`, clip stack, fills, blits, text) |
| `base/base_draw_icons.h` | SDF vector icon primitives (`draw_icon_aa`, `draw_icon_label`) included by `base/base_draw.h` |
| `base/base_png.h` | Freestanding 24-bit uncompressed RGB PNG encoder (stored DEFLATE + CRC32 + Adler32, zero libc) |
| `base/base_ui.h` | Immediate-mode UI primitives (`UiStyle`, `UiFrame`, `TextBox`, `ScrollState`, `ui_button`, `ui_list_row`, etc.) |
| `base/base_ui_verify.h` | Widget-tree + per-pixel G-buffer UI verifier, anti-handrolling checker, and debug PNG/tree exporter (`base/base_ui_verify_out.h`; zero overhead unless `-DBASE_UI_VERIFY=1`) |
| `base/base_gif.h` | Animated GIF87a/89a LZW decoder, downscaler, and 24-bit BMP encoder |
| `base/base_json.h` | Pull-style zero-alloc arena JSON scanner |
| `base/base_prof.h` | Spall v3 binary trace profiler (no-op unless `-DBASE_PROFILE=1`) |
| `base/base_updater.h` | Freestanding SHA-256 (FIPS 180-4), SemVer comparator, INI update manifest parser |
| `base/base_dl.h` | Declarative POSIX `dlopen` symbol-table loader |
| `base/nob.h` | Single-header C11 build library (`NOB_SELF_REBUILD`, `NobCmd`, `NobPool`, dep tracking) |

## 3. Platform Frame Loop (`OS_LoopConfig`)

Configure `OS_LoopConfig` before calling `os_loop_step()` in your main loop:

- **Desktop reactive (default):**
  `cfg.mode = OS_LOOP_REACTIVE; cfg.bg_policy = OS_BG_PAUSE_HIDDEN;`
  Uses VSync while animating and sleeps with 0 wakeups when idle or minimized.
- **VSync game / real-time sim:**
  `cfg.mode = OS_LOOP_CONTINUOUS; cfg.bg_policy = OS_BG_ALWAYS_RUN;`
  Presents every VSync tick.
- **Uncapped benchmark:**
  `cfg.mode = OS_LOOP_UNCAPPED; cfg.no_vsync = 1;`
  Runs without VSync waits.

## 4. Typesafe Containers (`containers.def`)

Define `slice`, `array`, `ring`, and `map` types in a `.def` file and generate a single header:

```bash
./build/tools/gen_containers app/containers.def gen/containers.h
```

## 5. Live-Reloading Tweaks (`tweaks.def`)

Declare tunable constants in `app/tweaks.def` and generate `gen/tweaks.h`:

```bash
./build/tools/gen_tweaks app/tweaks.def gen/tweaks.h
```

## 6. Static Analysis with `clint`

`tools/clint_cli.c` + `tools/clint/` enforce zero-libc, `< 1000` LOC per file, style rules, architectural boundaries, and token repetition detection configured in `.clint.ini`.

```bash
./build/tools/clint --no-rep                  # Fast CI/build check (no repetition scan)
./build/tools/clint                           # Full scan including exact/alpha-renamed clones
./build/tools/clint --base HEAD --strict-rep  # Strict check on changes since HEAD
```

Update `[clint] roots` and `[boundaries]` in `.clint.ini` when renaming `app/`.

## 7. Local Zero-CI Self-Updating (`base_updater.h` + `./nob dist`)

Build both platforms, copy fonts/binaries/desktop entry, compute real SHA-256 digests, and emit `dist/chandesk-manifest.ini`:

```bash
./nob dist
```

Manifest format:

```ini
version = 0.1.0
notes = Local build v0.1.0
linux_url = chandesk-linux-x64
linux_sha256 = <sha256>
linux_size = <bytes>
win_url = chandesk-win64.exe
win_sha256 = <sha256>
win_size = <bytes>
```

Point any app using `base/base_updater.h` at either an HTTP(S) URL or a local filesystem path to verify, download, stage, and atomically self-replace via `os_self_replace_and_restart()`.

## 8. Widget-Tree & G-Buffer UI Verification (`base_ui_verify.h` + `./nob verify-ui`)

Compile with `-DBASE_UI_VERIFY=1` to instrument `SwCanvas` and `base/base_ui.h` widgets with a hierarchical widget tree, per-pixel ownership/overdraw G-buffer, and strict anti-handrolling checks (no-op in normal release builds):

```bash
./nob verify-ui                                           # Full headless suite + deterministic fuzzer
./nob verify-ui -- --scenario settings --dump-tree        # Print widget tree with source file:line
./nob verify-ui -- --dump-on-fail /tmp/ui_dbg             # Dump frame/widgets/overdraw PNGs + tree.txt on fail
./nob debug verify-ui                                     # Run verifier under ASan + UBSan
```

Register app-specific reusable widgets via `ui_verify_register_origin()` and `ui_verify_register_type()` (see `app/chan_widget_reg.h`). Raw `rect_contains` mouse hit-tests or unowned pixels outside registered widgets fail with `UNOFFICIAL_WIDGET`.

## 9. Spall v3 Profiling

Compile with `-DBASE_PROFILE=1` (e.g. `./nob bench`) to emit a Spall v3 trace, then inspect it offline:

```bash
./build/tools/prof_dump trace.spall
```

## 10. Minimal `nob.c` Recipe

See [`examples/hello_kit.c`](examples/hello_kit.c) for a complete single-file starter app with both Linux `main()` and CRT-free Win32 `WinMainCRTStartup()` entrypoints. Compile it directly against only `base/` + `platform/`:

```bash
cc -std=c11 -Os -I. -I/usr/include/freetype2 \
  examples/hello_kit.c platform/os_linux_*.c \
  -ldl -lpthread -o build/tests/release/hello_kit
```
