#!/usr/bin/env bash
# Launch NoteDesk Win32 x86 (bin/notedesk32.exe, Win95/98/XP/ReactOS) inside ReactOS LiveCD via QEMU.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
RETRO="${NOTEDESK_RETRO_DIR:-$HOME/.local/opt/notedesk-retro}"
QEMU_APPRUN="$RETRO/qemu-appdir/AppRun"
ROS_ISO="${REACTOS_ISO:-$RETRO/reactos/ReactOS-LiveCD.iso}"
DRIVE_DIR="$ROOT/build/reactos_drive"
MON_SOCK="$ROOT/build/reactos_mon.sock"

HEADLESS=0
REBUILD=0
RAM_MB="${REACTOS_RAM_MB:-512}"

while [[ $# -gt 0 ]]; do
    case "$1" in
        --headless) HEADLESS=1; shift ;;
        --rebuild)  REBUILD=1; shift ;;
        --ram)      RAM_MB="$2"; shift 2 ;;
        --sock)     MON_SOCK="$2"; shift 2 ;;
        -h|--help)
            echo "Usage: $0 [--headless] [--rebuild] [--ram MB] [--sock PATH]"
            echo "Inside ReactOS LiveCD, open My Computer -> C: (or Run -> C:\\NOTEDESK32.EXE)"
            exit 0
            ;;
        *) shift ;;
    esac
done

QEMU_CMD=()
if [[ -x "$QEMU_APPRUN" ]]; then
    QEMU_CMD=("$QEMU_APPRUN" "qemu-system-i386")
elif command -v qemu-system-i386 >/dev/null 2>&1; then
    QEMU_CMD=("qemu-system-i386")
else
    echo "Error: qemu-system-i386 not found (checked $QEMU_APPRUN and PATH)" >&2
    exit 1
fi

if [[ ! -f "$ROS_ISO" ]]; then
    echo "Error: ReactOS LiveCD ISO not found at $ROS_ISO" >&2
    exit 1
fi

if [[ "$REBUILD" == "1" || ! -f "$ROOT/bin/notedesk32.exe" ]]; then
    (cd "$ROOT" && ./nob --no-lint win32)
fi

rm -rf "$DRIVE_DIR"
mkdir -p "$DRIVE_DIR/assets/fonts"
cp -f "$ROOT/bin/notedesk32.exe" "$DRIVE_DIR/NOTEDESK32.EXE"
[[ -f "$ROOT/assets/fonts/Arimo-Regular.ttf" ]] && cp -f "$ROOT/assets/fonts/Arimo-Regular.ttf" "$DRIVE_DIR/assets/fonts/"
[[ -f "$ROOT/assets/fonts/Arimo-Bold.ttf" ]] && cp -f "$ROOT/assets/fonts/Arimo-Bold.ttf" "$DRIVE_DIR/assets/fonts/"
[[ -f "$ROOT/assets/fonts/JetBrainsMono-Regular.ttf" ]] && cp -f "$ROOT/assets/fonts/JetBrainsMono-Regular.ttf" "$DRIVE_DIR/assets/fonts/"

cat > "$DRIVE_DIR/HELLO.C" << 'CEOF'
#include <stdio.h>

int main(void) {
    printf("Hello from NoteDesk Win32 x86 on ReactOS!\n");
    return 0;
}
CEOF

cat > "$DRIVE_DIR/DEMO.MD" << 'MDEOF'
# NoteDesk Win32 (Win95 / 98 / XP / ReactOS)

- CRT-free x86-32 PE32 binary (`Subsystem 4.0`, zero `msvcrt.dll`, zero `unicows.dll`)
- Pure-C PNG fallback when WIC is absent
MDEOF

rm -f "$MON_SOCK"
DISP_ARGS=(-display gtk,show-cursor=on)
if [[ "$HEADLESS" == "1" ]]; then
    DISP_ARGS=(-display none)
fi

KVM_ARGS=()
if [[ -w /dev/kvm ]]; then
    KVM_ARGS=(-enable-kvm)
fi

echo "[NoteDesk ReactOS] Booting ReactOS 0.4.15 LiveCD (${RAM_MB}M RAM, headless=$HEADLESS)"
echo "[NoteDesk ReactOS] NoteDesk is mounted on drive C: as C:\\NOTEDESK32.EXE (LiveCD is X:)"
echo "[NoteDesk ReactOS] QEMU monitor socket: $MON_SOCK"

exec "${QEMU_CMD[@]}" \
    -m "$RAM_MB" \
    "${KVM_ARGS[@]}" \
    -vga std \
    -rtc base=localtime \
    -cdrom "$ROS_ISO" \
    -drive "file=fat:ro:$DRIVE_DIR,format=raw,media=disk,if=ide,index=0,snapshot=on" \
    -boot d \
    -usb -device usb-tablet \
    -monitor "unix:$MON_SOCK,server,nowait" \
    -name "NoteDesk - ReactOS (Win32 x86)" \
    "${DISP_ARGS[@]}"
