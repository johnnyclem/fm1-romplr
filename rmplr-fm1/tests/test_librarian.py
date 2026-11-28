import pathlib
import subprocess
import sys
import unittest

HERE = pathlib.Path(__file__).resolve().parent
FM1 = HERE.parent
sys.path.insert(0, str(FM1 / 'librarian'))

import math
import struct

from catalog import family_of, role_of  # noqa: E402
from build_compact_bank import REQUIRED, build  # noqa: E402
from loop_points import FLAG_WEAK, MODE_FORCE_LOOP, propose  # noqa: E402
import upload_bank  # noqa: E402

ROOT = FM1.parent
BANK = ROOT / 'library' / 'bank.txt'


def _assert_sustain_loops(test, image, manifest):
    """Held notes loop through the audible note, not a half-second slice."""
    count = manifest['patch_count']
    pcm_frames = struct.unpack_from('<I', image, 12)[0]
    patch_bytes = count * 232
    loop_off = 32 + patch_bytes + pcm_frames * 2
    test.assertEqual(image[loop_off:loop_off + 4], b'LOOP')
    version, loops = struct.unpack_from('<HH', image, loop_off + 4)
    test.assertEqual(version, 1)
    test.assertEqual(loops, count)
    body = loop_off + 8
    for index, patch in enumerate(manifest['patches']):
        start, end, _fade, mode, _flags = struct.unpack_from('<IIHBB', image, body + index * 4 * 12)
        span = end - start
        test.assertEqual(mode, MODE_FORCE_LOOP, patch['id'])
        test.assertGreaterEqual(span, 8, patch['id'])
        test.assertLessEqual(end, patch['frames'], patch['id'])
        # A half-second clip must repeat a long body, not a few-dozen-ms grain.
        if patch['frames'] >= 8000:
            test.assertGreaterEqual(span, 22050 * 200 // 1000, patch['id'])
            test.assertGreaterEqual(end, patch['frames'] * 6 // 10, patch['id'])
            test.assertGreaterEqual(start, 22050 * 20 // 1000, patch['id'])


def _hold(pcm, loop, frames):
    """Render the engine's sustain wrap: attack once, then the body loop."""
    count = len(pcm)
    start = loop['start']
    end = loop['end']
    fade = loop['xfade']
    restart = start + fade if end > start + fade else start
    span = end - restart
    out = []
    pos = 0.0
    for _ in range(frames):
        index = int(pos)
        frac = pos - index

        def at(i):
            if span > 0 and i >= end:
                i = restart + (i - end) % span
            if i < 0 or i >= count:
                return 0
            return pcm[i]

        if fade > 0 and end > fade and index + fade >= end and index < end:
            into = index - (end - fade)
            mix = min(1.0, max(0.0, (into + frac) / fade))
            tail = at(index) * (1 - frac) + at(index + 1) * frac
            head = at(start + into) * (1 - frac) + at(start + into + 1) * frac
            raw = tail * (1 - mix) + head * mix
        else:
            raw = at(index) * (1 - frac) + at(index + 1) * frac
        out.append(raw)
        pos += 1.0
        if span > 0 and pos >= end:
            pos = restart + (pos - end) % span
    return out[-2000:]


class LibrarianTests(unittest.TestCase):
    def test_known_almostthere_roles(self):
        self.assertEqual(role_of('acoustic_note_guitar_almostthere'), 'lead')
        self.assertEqual(family_of('acoustic_note_guitar_almostthere'), 'almostthere')
        self.assertEqual(role_of('synth_note_bass_almostthere'), 'bass')
        self.assertEqual(role_of('chord_chord_almostthere_1'), 'chord')
        self.assertEqual(role_of('vocal_vox_almostthere'), '')
        self.assertEqual(family_of('vocal_vox_almostthere'), 'almostthere')

    def test_upload_refuses_to_flash(self):
        self.assertEqual(upload_bank.main(['--flash']), 2)
        self.assertEqual(upload_bank.main(['--install']), 2)

    def test_compact_bank_fits_and_keeps_the_set(self):
        manifest = build(ROOT, FM1 / 'build' / 'fm1', 384 * 1024, 8000)
        self.assertLessEqual(manifest['pcm_bytes'], 384 * 1024)
        self.assertGreaterEqual(manifest['patch_count'], 4)
        self.assertEqual(manifest['source_bank_count'], 1718)
        frames = {item['id']: item['frames'] for item in manifest['patches']}
        for patch_id in REQUIRED:
            self.assertIn(patch_id, frames)
        # The repeat sits at the end of the ringing note, past the old half-second cut.
        self.assertGreater(frames['chord_chord_almostthere_1'], 22050 * 2)
        self.assertGreater(frames['acoustic_note_guitar_almostthere'], 22050)
        self.assertGreater(frames['synth_note_bass_almostthere'], 22050)
        self.assertGreater(frames['synth_note_synth_almostthere'], 22050 * 8 // 10)
        image = (FM1 / 'build' / 'fm1' / 'bank.rmb1').read_bytes()
        self.assertTrue(image.startswith(b'RMB1'))
        self.assertIn(b'LOOP', image)
        self.assertGreaterEqual(manifest['loop_forced'], manifest['patch_count'])
        _assert_sustain_loops(self, image, manifest)

    def test_loop_proposer_sustains_the_body(self):
        sine = [int(16000 * math.sin(2 * math.pi * i / 40)) for i in range(800)]
        tonal = propose('synth_note_pad_test', sine)
        self.assertEqual(tonal['mode'], MODE_FORCE_LOOP)
        self.assertFalse(tonal['flags'] & FLAG_WEAK)
        self.assertGreater(tonal['start'], 16)
        self.assertGreater(tonal['end'], tonal['start'] + 32)
        self.assertLessEqual(tonal['end'], len(sine))
        held = _hold(sine, tonal, 6000)
        held_rms = math.sqrt(sum(sample * sample for sample in held) / len(held))
        self.assertGreater(held_rms, 8000)
        chord = propose('chord_chord_test', sine)
        self.assertEqual(chord['mode'], MODE_FORCE_LOOP)
        self.assertGreater(chord['end'], chord['start'] + 32)
        noise = [((i * 17) % 2000) - 1000 for i in range(800)]
        grain = propose('synth_note_noise_test', noise)
        self.assertEqual(grain['mode'], MODE_FORCE_LOOP)
        self.assertGreater(grain['end'], grain['start'] + 8)
        self.assertLessEqual(grain['end'], len(noise))

    def test_decaying_pluck_does_not_retrigger(self):
        pcm = []
        for i in range(4000):
            env = math.exp(-i / 900.0)
            if i > 2800:
                env *= max(0.0, 1.0 - (i - 2800) / 500.0)
            sample = int(14000 * env * math.sin(2 * math.pi * i / 80))
            if i < 30:
                sample = 30000
            pcm.append(sample)
        found = propose('acoustic_note_guitar_pluck', pcm)
        self.assertEqual(found['mode'], MODE_FORCE_LOOP)
        self.assertGreater(found['start'], 40)
        span = found['end'] - found['start']
        self.assertGreater(span, 400)
        self.assertLess(found['start'], 800)
        late = _hold(pcm, found, 8000)
        peak = max(abs(sample) for sample in late)
        self.assertLess(peak, 20000)
        rms = math.sqrt(sum(sample * sample for sample in late) / len(late))
        self.assertGreater(rms, 1500)

    def test_c_tokenizer_matches_python(self):
        binary = FM1 / 'build' / 'rmplr-roles'
        if not binary.is_file():
            self.skipTest('run make so build/rmplr-roles exists')
        ids = [line.strip() for line in BANK.read_text().splitlines()
               if line.strip() and not line.startswith('#')]
        proc = subprocess.run([str(binary)], input=''.join(i + '\n' for i in ids),
                              text=True, capture_output=True, check=True)
        got = {}
        for line in proc.stdout.splitlines():
            patch_id, role, family = line.split('\t')
            got[patch_id] = ('' if role == '-' else role, '' if family == '-' else family)
        self.assertEqual(set(got), set(ids))
        for patch_id in ids:
            self.assertEqual(got[patch_id], (role_of(patch_id), family_of(patch_id)), patch_id)


if __name__ == '__main__':
    unittest.main()
