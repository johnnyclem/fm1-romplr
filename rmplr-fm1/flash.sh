#!/bin/sh
# Write build/rmplr.fwsc to the FM-1 that answers on USB-MIDI.
# Re-execs with sudo. Does not write until you type FLASH.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
PKG="$ROOT/build/rmplr.fwsc"
BASE="$ROOT/third_party/fm1-base"
PY="$BASE/.venv/bin/python"
INSTALL="$BASE/tools/fm1_install.py"
EXPECTED="FM-1_7000"

midi_ready() {
  "$PY" -c "import mido, rtmidi" >/dev/null 2>&1
}

install_midi() {
  uv_bin=""
  if command -v uv >/dev/null 2>&1; then
    uv_bin=$(command -v uv)
  elif [ -x "$HOME/.local/bin/uv" ]; then
    uv_bin="$HOME/.local/bin/uv"
  fi
  if [ -z "$uv_bin" ]; then
    echo "uv is not on PATH, and the venv has no MIDI libraries." >&2
    exit 2
  fi
  echo "Installing mido and python-rtmidi into the fm1-base venv."
  (cd "$BASE" && "$uv_bin" sync --frozen --group device) \
    || (cd "$BASE" && "$uv_bin" pip install --python "$PY" "mido==1.3.3" "python-rtmidi==1.5.8")
  midi_ready
}

if [ "${1:-}" = "--prepare-midi" ]; then
  install_midi
  exit 0
fi

if [ ! -f "$PKG" ]; then
  echo "missing package: $PKG" >&2
  echo "Build it first. This script does not build." >&2
  exit 2
fi
if [ ! -x "$PY" ] || [ ! -f "$INSTALL" ]; then
  echo "missing fm1-base installer under $BASE" >&2
  exit 2
fi
if [ $# -gt 0 ]; then
  if [ "$1" != "--port" ] || [ $# -ne 2 ] || [ -z "$2" ]; then
    echo "usage: ./flash.sh [--port NAME]" >&2
    exit 2
  fi
fi

if [ "$(id -u)" -ne 0 ]; then
  if ! midi_ready; then
    install_midi
  fi
  echo "Administrator permission is required to write the FM-1."
  exec sudo -E -- "$0" "$@"
fi

if ! midi_ready; then
  if [ -n "${SUDO_USER:-}" ]; then
    sudo -u "$SUDO_USER" -H -- "$0" --prepare-midi
  fi
  if ! midi_ready; then
    echo "The installer needs mido and python-rtmidi in $BASE/.venv." >&2
    exit 2
  fi
fi

product=$("$PY" -c '
import pathlib, sys
raw = pathlib.Path(sys.argv[1]).read_bytes()
chars = []
for i in range(20):
    m = raw[i * 0x30 + 0x2F]
    if m == 0x7D:
        break
    chars.append(chr((m - i - 1) & 0xFF))
print("".join(chars))
' "$PKG")

if [ "$product" != "$EXPECTED" ]; then
  echo "refusing: $PKG identity is $product, expected $EXPECTED" >&2
  exit 2
fi

bytes=$(wc -c < "$PKG" | tr -d " ")
echo "package: $PKG"
echo "identity: $product"
echo "size: $bytes bytes"
echo "This replaces the firmware on the FM-1 that answers over USB."
echo "Recovery is the Felucca web installer back to M-VAVE V15/V16, or FM-1-transporter if the bootloader dies."
echo "Type FLASH to read the connected unit and start the installer."
if [ ! -t 0 ]; then
  echo "refusing: run ./flash.sh from a terminal" >&2
  exit 1
fi
printf "> "
read -r answer
if [ "$answer" != "FLASH" ]; then
  echo "cancelled"
  exit 1
fi

explain_missing_midi() {
  usb=$(ioreg -p IOUSB -l -w 0 | awk -F '"' '/"USB Product Name"/ { print $4 }' | awk 'NF && !seen[$0]++')
  uboot=$(printf '%s\n' "$usb" | awk '/UBOOT/')
  fm1=$(printf '%s\n' "$usb" | awk '/FM-1|Felucca|Melodee|Tonitor/')
  if [ -n "$uboot" ]; then
    echo "USB sees: $uboot" >&2
    echo "That is the chip's mask-ROM update mode, not a MIDI device. This installer cannot write it." >&2
    echo "Nothing was written. If macOS asks to initialize a disk, choose Ignore." >&2
    echo "Restoring from this mode is felucca-bsp tools/fm1_rescue.py, and that tool accepts only" >&2
    echo "M-VAVE V15 or V16. It will not install rmplr.fwsc. After stock MIDI is back, run ./flash.sh." >&2
    return
  fi
  if [ -n "$fm1" ]; then
    echo "USB sees: $fm1" >&2
    echo "macOS did not publish a MIDI port for it, so the installer has nothing to talk to." >&2
    echo "Nothing was written." >&2
    return
  fi
  echo "No FM-1 is on USB. The MIDI ports above are other gear." >&2
}

USB_BIN="$ROOT/build/usbmidi"
USB_SRC="$ROOT/host/usbmidi.c"
mkdir -p "$ROOT/build"
if [ -f "$USB_SRC" ]; then
  clang -framework IOKit -framework CoreFoundation -O2 -o "$USB_BIN" "$USB_SRC"
fi

echo
echo "Connected unit:"
mode=""
# USB before CoreMIDI. Listing MIDI ports makes MIDIServer claim Melodee's MIDI
# interface and publish nothing, and then the direct open cannot have it.
if [ -x "$USB_BIN" ] && "$PY" "$ROOT/host/usb_install.py" --info "$@"; then
  mode=usb
  echo "macOS published no MIDI port. Using the USB MIDI interface directly."
elif "$PY" "$INSTALL" --info "$@"; then
  mode=midi
else
  echo "No install was started." >&2
  explain_missing_midi
  exit 1
fi

echo
echo "The installer asks once more before it writes. Leave the cable in until it says the FM-1 is back."
if [ "$mode" = usb ]; then
  exec "$PY" "$ROOT/host/usb_install.py" "$PKG" "$@"
fi
exec "$PY" "$INSTALL" "$PKG" "$@"
