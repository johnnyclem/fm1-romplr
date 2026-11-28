"""Describe how a compact bank would be installed. This program does not flash.

Writing an FM-1 image is a replacement of the running firmware. It needs a
confirmed USB identity, a flash-chip JEDEC id, a backup, and a tested recovery
path. None of that is done here.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

REFUSAL = """Refusing to write firmware or a sample bank to a device.
No FM-1 was identified, and this tool has no installer.
Read docs/FLASH_LAYOUT.md before any .fwsc is built or sent.
"""


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description='FM-1 bank install checklist')
    parser.add_argument('--bank', type=Path,
                        default=Path(__file__).resolve().parents[1] / 'build' / 'fm1' / 'bank.rmb1')
    parser.add_argument('--flash', action='store_true', help='refused')
    parser.add_argument('--install', action='store_true', help='refused')
    args = parser.parse_args(argv)
    if args.flash or args.install:
        print(REFUSAL, file=sys.stderr)
        return 2
    print(f'bank: {args.bank}')
    print(f'present: {args.bank.is_file()}')
    print('flashed: false')
    print('Next, on a machine with the JieLi toolchain, build a .fwsc from a')
    print('Felucca tree that links this engine. Identify the connected FM-1,')
    print('back up its flash, and confirm the JEDEC id before any installer runs.')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
