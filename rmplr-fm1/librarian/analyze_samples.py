"""Report how a compact bank uses the FM-1 sample budget."""
from __future__ import annotations

import json
import pathlib
import sys


def report(manifest_path: pathlib.Path) -> dict:
    data = json.loads(manifest_path.read_text())
    frames = [p['frames'] for p in data['patches']]
    return {
        'patches': data['patch_count'],
        'pcm_bytes': data['pcm_bytes'],
        'budget_bytes': data['budget_bytes'],
        'sample_rate': data['sample_rate'],
        'shortest_frames': min(frames) if frames else 0,
        'longest_frames': max(frames) if frames else 0,
        'source_bank_count': data['source_bank_count'],
    }


def main(argv: list[str]) -> int:
    path = pathlib.Path(argv[1] if len(argv) > 1 else
                        pathlib.Path(__file__).resolve().parents[1] / 'build' / 'fm1' / 'manifest.json')
    if not path.is_file():
        print(f'no manifest at {path}', file=sys.stderr)
        return 1
    info = report(path)
    print(json.dumps(info, indent=2))
    return 0


if __name__ == '__main__':
    raise SystemExit(main(sys.argv))
