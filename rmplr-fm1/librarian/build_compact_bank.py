"""Pack a small PCM bank from the full RmPLR library.

The FM-1 cannot hold the 2,048 WAVs. This writes a little-endian RMB1 image
under the planning budget (default 384 KiB of PCM) and leaves the originals
where they are. It does not talk to a device.
"""
from __future__ import annotations

import argparse
import json
import struct
import wave
import zlib
from pathlib import Path

from import_rmplr import ROOT, load_patches
from loop_points import propose

REQUIRED = (
    'synth_note_synth_almostthere',
    'synth_note_bass_almostthere',
    'chord_chord_almostthere_1',
    'acoustic_note_guitar_almostthere',
)
FAMILY_FIRST = {'almostthere', 'clouds', 'kings', 'tumblingdown'}
PATCH_BYTES = 232
HEADER_BYTES = 32
DST_RATE = 22050


def q15(value: float) -> int:
    scaled = int(round(float(value) * 32767))
    return max(-32768, min(32767, scaled))


def field(text: str, size: int) -> bytes:
    raw = text.encode('utf-8', 'replace')[: size - 1]
    return raw + bytes(size - len(raw))


def read_wav(path: Path) -> tuple[int, list[int]]:
    with path.open('rb') as handle:
        head = handle.read(40)
    if head.startswith(b'version https://git-lfs'):
        raise SystemExit(
            f'{path} is a Git LFS pointer, not a WAV. '
            'From the repo root: git lfs checkout -- assets/samples')
    with wave.open(str(path), 'rb') as handle:
        channels, width, rate, frames, _, _ = (
            handle.getnchannels(), handle.getsampwidth(), handle.getframerate(),
            handle.getnframes(), handle.getcomptype(), handle.getcompname())
        if channels != 1 or width != 2 or handle.getcomptype() != 'NONE':
            raise ValueError(f'{path} is not mono PCM16')
        raw = handle.readframes(frames)
    pcm = list(struct.unpack('<' + 'h' * (len(raw) // 2), raw))
    return rate, pcm


def resample(pcm: list[int], src_rate: int, dst_rate: int) -> list[int]:
    if src_rate == dst_rate:
        return pcm
    out_n = max(2, int(len(pcm) * dst_rate / src_rate))
    out = []
    last = len(pcm) - 1
    for i in range(out_n):
        src = i * src_rate / dst_rate
        i0 = int(src)
        if i0 >= last:
            out.append(pcm[last])
            continue
        frac = src - i0
        out.append(int(round(pcm[i0] * (1 - frac) + pcm[i0 + 1] * frac)))
    return out


def pack_patch(entry: dict, zones: list[dict]) -> bytes:
    body = struct.pack(
        '<64s32s24s32sBBBBhHHHHH',
        field(entry['id'], 64),
        field(entry['name'], 32),
        field(entry['category'], 24),
        field(entry['family'], 32),
        {'': 0, 'synth': 1, 'bass': 2, 'chord': 3, 'lead': 4}[entry['role']],
        1 if entry['oneshot'] else 0,
        len(zones),
        0,
        q15(entry['level']),
        int(round(entry['attack'] * 1000)),
        int(round(entry['decay'] * 1000)),
        q15(entry['sustain']),
        int(round(entry['release'] * 1000)),
        0,
    )
    for index in range(4):
        if index < len(zones):
            zone = zones[index]
            body += struct.pack('<BBBBhHII', zone['root'], zone['low'], zone['high'], 0,
                                q15(zone['gain']), 0, zone['offset'], zone['frames'])
        else:
            body += bytes(16)
    if len(body) != PATCH_BYTES:
        raise RuntimeError(f'patch record is {len(body)} bytes, expected {PATCH_BYTES}')
    return body


def prepare(entry: dict, root: Path, max_ms: int) -> dict | None:
    if len(entry['zones']) > 4:
        return None
    packed_zones = []
    blobs = []
    for zone in entry['zones']:
        wav_path = root / 'assets' / zone['path']
        if not wav_path.is_file():
            return None
        try:
            rate, pcm = read_wav(wav_path)
        except (wave.Error, ValueError):
            return None
        audio = resample(pcm, rate, DST_RATE)
        cap = max(2, DST_RATE * max_ms // 1000)
        if len(audio) > cap:
            audio = audio[:cap]
        # Keep the audible note. A fixed half-second cut is the early loop point.
        found = propose(entry['id'], audio, DST_RATE)
        end = int(found['end'])
        if end < 2 or end > len(audio):
            end = len(audio)
        audio = audio[:end]
        if len(audio) < 2:
            return None
        blobs.append(audio)
        packed_zones.append({
            'root': zone['root'], 'low': zone['low'], 'high': zone['high'],
            'gain': zone['gain'], 'frames': len(audio), 'audio': audio,
        })
    return {'entry': entry, 'zones': packed_zones, 'blobs': blobs}


def build(root: Path, output: Path, budget: int, max_ms: int) -> dict:
    patches = load_patches(root)
    by_id = {patch['id']: patch for patch in patches}
    missing = [patch_id for patch_id in REQUIRED if patch_id not in by_id]
    if missing:
        raise SystemExit(f'missing required patches: {missing}')
    ordered = list(REQUIRED)
    rest = [patch['id'] for patch in patches if patch['id'] not in REQUIRED]
    rest.sort(key=lambda patch_id: (
        0 if by_id[patch_id]['family'] in FAMILY_FIRST else 1,
        patch_id,
    ))
    ordered.extend(rest)

    chosen = []
    pcm: list[int] = []
    skipped = 0
    for patch_id in ordered:
        prepared = prepare(by_id[patch_id], root, max_ms)
        if prepared is None:
            if patch_id in REQUIRED:
                raise SystemExit(f'could not pack required patch {patch_id}')
            skipped += 1
            continue
        extra = sum(len(blob) for blob in prepared['blobs'])
        next_pcm_bytes = (len(pcm) + extra) * 2
        if next_pcm_bytes > budget and patch_id not in REQUIRED:
            skipped += 1
            continue
        if next_pcm_bytes > budget and patch_id in REQUIRED:
            raise SystemExit(
                f'required patch {patch_id} does not fit in {budget} PCM bytes at {max_ms} ms')
        zones = []
        for zone in prepared['zones']:
            zone['offset'] = len(pcm)
            pcm.extend(zone['audio'])
            zones.append(zone)
        chosen.append((prepared['entry'], zones))

    pcm_bytes = struct.pack('<' + 'h' * len(pcm), *pcm) if pcm else b''
    crc = zlib.crc32(pcm_bytes) & 0xffffffff
    header = struct.pack('<4sHHHHIIIII', b'RMB1', 1, DST_RATE, len(chosen), HEADER_BYTES,
                         len(pcm), crc, 1, 0, 0)
    if len(header) != HEADER_BYTES:
        raise RuntimeError('header size')
    loop_bytes = bytearray()
    loop_bytes += struct.pack('<4sHH', b'LOOP', 1, len(chosen))
    forced = 0
    for entry, zones in chosen:
        for index in range(4):
            if index < len(zones):
                found = propose(entry['id'], zones[index]['audio'])
            else:
                found = {'start': 0, 'end': 0, 'xfade': 0, 'mode': 0, 'flags': 0}
            if found['mode'] == 3:
                forced += 1
            loop_bytes += struct.pack('<IIHBB', found['start'], found['end'], found['xfade'],
                                      found['mode'], found['flags'])
    blob = header + b''.join(pack_patch(entry, zones) for entry, zones in chosen) + pcm_bytes
    blob += bytes(loop_bytes)
    output.mkdir(parents=True, exist_ok=True)
    bank_path = output / 'bank.rmb1'
    bank_path.write_bytes(blob)
    manifest = {
        'format': 'RMB1',
        'sample_rate': DST_RATE,
        'budget_bytes': budget,
        'pcm_bytes': len(pcm_bytes),
        'file_bytes': len(blob),
        'patch_count': len(chosen),
        'trimmed_ms': max_ms,
        'source_bank_count': len(patches),
        'skipped': skipped,
        'crc32': crc,
        'loop_forced': forced,
        'patches': [
            {
                'id': entry['id'],
                'name': entry['name'],
                'role': entry['role'],
                'family': entry['family'],
                'category': entry['category'],
                'frames': sum(zone['frames'] for zone in zones),
            }
            for entry, zones in chosen
        ],
    }
    (output / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    return manifest


def main() -> int:
    parser = argparse.ArgumentParser(description='Build an RMB1 compact bank')
    parser.add_argument('--library', type=Path, default=ROOT)
    parser.add_argument('--output', type=Path,
                        default=Path(__file__).resolve().parents[1] / 'build' / 'fm1')
    parser.add_argument('--budget', type=int, default=384 * 1024)
    parser.add_argument('--max-ms', type=int, default=8000)
    args = parser.parse_args()
    manifest = build(args.library, args.output, args.budget, args.max_ms)
    print(json.dumps({
        'output': str(args.output / 'bank.rmb1'),
        'patches': manifest['patch_count'],
        'pcm_bytes': manifest['pcm_bytes'],
        'file_bytes': manifest['file_bytes'],
        'source_bank_count': manifest['source_bank_count'],
    }, indent=2))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
