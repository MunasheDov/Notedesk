#!/usr/bin/env bash
# Launch NoteDesk 32-bit DOS (bin/notedesk-dos.exe) inside dosbox-automation (GUI or --headless).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
RETRO="${NOTEDESK_RETRO_DIR:-$HOME/.local/opt/notedesk-retro}"
DB_DIR="$RETRO/dosbox-automation/dosbox-automation-0.86.0-linux-x86_64-compat"
DB_BIN="$DB_DIR/dosbox-automation"
STAGE="$ROOT/build/dos_run"

HEADLESS=0
PORT="${DOSBOX_PORT:-8386}"
REBUILD=0
OPEN_FILE=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        --headless) HEADLESS=1; shift ;;
        --rebuild)  REBUILD=1; shift ;;
        --port)     PORT="$2"; shift 2 ;;
        --port=*)   PORT="${1#*=}"; shift ;;
        -h|--help)
            echo "Usage: $0 [--headless] [--rebuild] [--port N] [file_to_open]"
            exit 0
            ;;
        *) OPEN_FILE="$1"; shift ;;
    esac
done

if [[ ! -x "$DB_BIN" ]]; then
    echo "Error: dosbox-automation not found at $DB_BIN" >&2
    exit 1
fi

if [[ "$REBUILD" == "1" || ! -f "$ROOT/bin/notedesk-dos.exe" ]]; then
    (cd "$ROOT" && ./nob --no-lint dos)
fi

mkdir -p "$STAGE/assets/fonts"
cp -f "$ROOT/bin/notedesk-dos.exe" "$STAGE/NOTEDESK.EXE"
if [[ -f "$RETRO/CWSDPMI.EXE" ]]; then
    cp -f "$RETRO/CWSDPMI.EXE" "$STAGE/CWSDPMI.EXE"
fi
[[ -f "$ROOT/assets/fonts/Arimo-Regular.ttf" ]] && cp -f "$ROOT/assets/fonts/Arimo-Regular.ttf" "$STAGE/assets/fonts/ARIMO.TTF"
[[ -f "$ROOT/assets/fonts/Arimo-Bold.ttf" ]] && cp -f "$ROOT/assets/fonts/Arimo-Bold.ttf" "$STAGE/assets/fonts/ARIMOB.TTF"
[[ -f "$ROOT/assets/fonts/JetBrainsMono-Regular.ttf" ]] && cp -f "$ROOT/assets/fonts/JetBrainsMono-Regular.ttf" "$STAGE/assets/fonts/JBMONO.TTF"

if [[ ! -f "$STAGE/HELLO.C" ]]; then
    cat > "$STAGE/HELLO.C" << 'CEOF'
#include <stdio.h>

int main(void) {
    printf("Hello from NoteDesk on 32-bit MS-DOS!\n");
    return 0;
}
CEOF
fi

if [[ ! -f "$STAGE/DEMO.MD" ]]; then
    cat > "$STAGE/DEMO.MD" << 'MDEOF'
# NoteDesk on MS-DOS

Running the full **pure C11** editor in **1024x768 VESA True Color**!

- Pure-C TrueType font rasterizer
- Syntax highlighting & code folding
- Markdown WYSIWYG, Spreadsheets, 3D & Unity Inspector

```c
int answer(void) { return 42; }
```
MDEOF
fi

DOS_ARG="HELLO.C"
if [[ -n "$OPEN_FILE" ]]; then
    if [[ -f "$OPEN_FILE" ]]; then
        BN="$(basename "$OPEN_FILE")"
        cp -f "$OPEN_FILE" "$STAGE/$BN"
        DOS_ARG="$BN"
    else
        DOS_ARG="$OPEN_FILE"
    fi
fi

cat > "$STAGE/notedesk_dosbox.conf" << EOF
[sdl]
output = texture
windowresolution = 1024x768

[dosbox]
machine = svga_s3
memsize = 64

[cpu]
core = auto
cputype = pentium_mmx
cycles = max

[webserver]
webserver_enabled = true
webserver_port = $PORT
webserver_token_file = true

[autoexec]
mount c "$STAGE"
c:
NOTEDESK.EXE --defaults $DOS_ARG
EOF

if [[ "$HEADLESS" == "1" ]]; then
    export SDL_VIDEODRIVER=dummy
    export SDL_AUDIODRIVER=dummy
fi

echo "[NoteDesk DOS] Launching dosbox-automation (port=$PORT, headless=$HEADLESS, file=$DOS_ARG)"
echo "[NoteDesk DOS] Remote control: DOSBOX_PORT=$PORT $DB_DIR/dosboxctl status"
exec "$DB_BIN" -conf "$STAGE/notedesk_dosbox.conf" -noprimaryconf -nolocalconf
