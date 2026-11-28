"""Read the RmPLR patch bank that already lives next to this firmware tree."""
from __future__ import annotations

import sys
import pathlib

from catalog import category_of, family_of, role_of

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
from rompler_core import parse_patch  # noqa: E402


def load_patches(root: pathlib.Path | None = None):
    root = pathlib.Path(root) if root else ROOT
    bank = root / 'library' / 'bank.txt'
    ids = [line.strip() for line in bank.read_text().splitlines()
           if line.strip() and not line.startswith('#')]
    patches = []
    for patch_id in ids:
        text = (root / 'assets' / 'patches' / patch_id / 'patch.txt').read_text()
        patch = parse_patch(patch_id, text)
        patches.append({
            'id': patch.id,
            'name': patch.name,
            'oneshot': patch.oneshot,
            'attack': patch.attack,
            'decay': patch.decay,
            'sustain': patch.sustain,
            'release': patch.release,
            'level': patch.level,
            'zones': [
                {'root': z.root, 'low': z.low, 'high': z.high, 'path': z.path, 'gain': z.gain}
                for z in patch.zones
            ],
            'role': role_of(patch.id),
            'family': family_of(patch.id),
            'category': category_of(patch.id),
        })
    return patches


if __name__ == '__main__':
    found = load_patches()
    print(f'{len(found)} patches')
