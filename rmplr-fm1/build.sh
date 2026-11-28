#!/bin/sh
# Host build of the FM-1 RmPLR firmware core.
# Does not install firmware and does not open a USB device.
set -eu
cd "$(dirname "$0")"
make test
python3 librarian/upload_bank.py --bank build/fm1/bank.rmb1
./build/rmplr-fm1-host build/fm1/bank.rmb1 build/fm1/session.wav ../library/bank.txt
python3 librarian/analyze_samples.py build/fm1/manifest.json
