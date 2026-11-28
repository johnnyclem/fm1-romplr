# RmPLR FM-1 architecture

Standalone RmPLR is the instrument. Extended Library mode is the optional
connected catalog. The FM-1 plays a compact bank. A Mac holds the original
1,718 patches and 2,048 WAVs.

## What runs now

The firmware sources compile as a host program: four instruments, category
random, Sets with lock and reroll, the 27-key map, a bounded MIDI recorder,
a four-track MIDI looper, and a per-part arp. Audio is rendered in blocks.
The host writes a WAV and a Standard MIDI File. It does not open USB and it
does not flash.

The device image is `build/rmplr.fwsc`, identity `FM-1_7000`. It is an
fm1-base app on felucca-bsp (MPL-2.0). Ableton Link is off. The compact
bank is XIP `.rodata`, not a RAM copy. The package on disk is this
four-part build. The unit that answered `FM-1_7000` is still running the
earlier image. This tree does not flash. It does not vendor the Felucca
application.

## Modes

Standalone uses only patches in the loaded RMB1 bank. Random, favorites, and
Sets cannot select anything else.

Extended mode adds the host id list. A patch that is not in the bank is
browsable and is logged as MIDI, and the local sampler stays silent for it.
The host is expected to play the full-quality WAV. The screen shows `HOST`.

## Modules

| Path | Role |
| --- | --- |
| `firmware/platform` | Audio-block contract and the FM-1 glue |
| `firmware/engine` | Bank image, 8 voices, pitch, envelope |
| `firmware/library` | Category, role, family, Set generation |
| `firmware/performance` | Keys, MIDI log, four-part looper, arp, note FX, dispatch |
| `firmware/ui` | Home, arp, sequencer, record |
| `librarian` | Read the existing bank and pack RMB1 |
| `simulator/run.sh` | Host session |

Role and family follow `rmplr/core/src/catalog.rs`. A shared family name is
not a claim of a shared key.

## Sets and polyphony

A Set still has synth, bass, chord, and lead. Those four roles are the four
instruments and the four sequence tracks. FX, SEL, ENV, and LFO select a
part. The keys play that part. Each part keeps its own patch, envelope,
tune, level, pan, mute, solo, arp, and MIDI loop. Changing the selected
part does not stop the others.

HOME opens the instrument browser. A second HOME press toggles library and
patch detail. ARP, SEQ, and REC open those pages directly. PLAY starts and
stops one shared loop. REC arms the selected part. The first pass locks the
length at 1, 2, 4, 8, or 16 bars, default four, at one tempo. Later passes
overdub. Undo restores the previous pass. Clearing a track asks once, then
erases it. The arp writes the notes it generates into that part's loop.

A held key sustains. The patch `ONESHOT` flag is stored and does not by
itself stop the note at the end of the file. A loop record can force a
one-shot, which plays through and ignores note-off, or a gated pass, which
plays once and releases. Anything else loops. The loop is the audible note after a short attack, through the end of the
ring. The attack plays once. The repeat is at the end of that note. A
half-second cut, and a few-dozen-millisecond grain, are both too early.
`FORCE_LOOP` is used even if the weak flag is set. A missing loop repeats
the audible body. Note-off runs the release.
Loop points sit in an optional `LOOP` trailer after the PCM. The 232-byte
patch record is unchanged.

## Bank

`librarian/build_compact_bank.py` resamples into mono 16-bit 22,050 Hz PCM
and keeps each note until it has fallen to about 2% of its peak. The default
cap is 384 KiB of PCM. The AlmostThere synth, bass, chord, and guitar are
packed first, at that audible length. A `LOOP` trailer after the PCM proposes
a sustain loop for every packed patch. Original files are not modified.
The 496 KiB figure quoted for other FM-1 sampler firmwares is their reported
sample area, not a measurement of this board.
