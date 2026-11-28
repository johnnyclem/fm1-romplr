# RmPLR FM-1 handoff

**Date:** 2026-11-27
**Target:** M-VAVE FM-1, JieLi AC791N. An earlier `FM-1_7000` image was
written once. This four-part build has not been written to the unit.

## Product

A native RmPLR firmware, Standalone first.

- Browse and audition patches in the compact bank.
- Random across the playable pool, or inside the current category, with a
  short no-repeat memory. Favorites are a separate pool.
- Sets of synth / bass / chord / lead, lock, reroll. Empty roles stay empty.
- 27 keys from C3, octave shift.
- MIDI capture in a fixed 512-event buffer, including retrospective copy,
  independent of the audio callback.
- Four sounding parts. FX, SEL, ENV, and LFO select them. Each part has its
  own patch and its own MIDI loop on one shared transport.

Extended Library mode loads `library/bank.txt` (1,718 ids) on the host.
Ids without PCM are marked HOST and do not enter the sampler.

## Proven on the host

`./build.sh` from `rmplr-fm1/`:

- 209 C tests and 5 Python tests, including pitch, envelope, one-shot versus
  sustain-loop, four-part playback, the MIDI looper, arp capture, the
  audio/recorder split, Sets, and screens.
- Python tests that pack a bank under 384 KiB, keep one-shots honest, and
  check that the C role and family tokenizer matches `librarian/catalog.py`
  on all 1,718 ids.
- A session WAV and MIDI file from the AlmostThere guitar, then a Set with
  the lead locked.

That host program is not what the FM-1 boots. The boot image is
`build/rmplr.fwsc`, identity `FM-1_7000`, 616816 bytes. The rebuilt
package is in `device/build/rmplr.fwsc`. It has not been written to the
unit and it has not been soak-tested.

## Not done

- Hardware pass of the four-part looper on the FM-1.
- On-device WAV bounce. The host renders audio from the played notes.
- A second USB install. Do not run `./flash.sh` unless a reinstall is asked for.

## Licenses when the BSP is linked

This engine is original. The device image links fm1-base and felucca-bsp
(MPL-2.0). Ableton Link is off, so the image is not GPL-3.0-only. The app
licence is MIT. The JieLi SDK blobs in the package are Apache-2.0. No BSP
file was edited. Ship those notices with a device image.

Felucca's full tree was not copied here. fm1-base is the BSP, under
`third_party/fm1-base`. PIGEON is the reference for compressed sample
slots if 16-bit PCM does not fit the measured flash. The stevez0r FM-1
emulator is the place to boot a real package before a unit is written.

## Safety

Read `FLASH_LAYOUT.md` before the first device write. Identify the board,
back up, read the JEDEC id, and know the recovery path. `upload_bank.py`
refuses `--flash`.
