#!/bin/sh
# Play the compact bank through the host build of the firmware.
set -eu
cd "$(dirname "$0")/.."
make build/rmplr-fm1-host
if [ ! -f build/fm1/bank.rmb1 ]; then
  python3 librarian/build_compact_bank.py
fi
exec ./build/rmplr-fm1-host build/fm1/bank.rmb1 build/fm1/session.wav ../library/bank.txt
