# RmPLR for the M-VAVE FM-1

Standalone firmware core for the FM-1. The full RmPLR library stays on the
computer. The device plays a compact bank built from it.

The host build renders audio, MIDI, and the four screens (Home, Arp,
Sequencer, Record). The installable package is `build/rmplr.fwsc` (also
`device/build/rmplr.fwsc`), identity `FM-1_7000`. `./build.sh` does not
write it to a unit.

```bash
./build.sh
```

The session writes `build/fm1/session.wav`, `session.mid`, and `session.json`.
`simulator/run.sh` plays that session again after the bank exists.

Pack a bank without the tests:

```bash
python3 librarian/build_compact_bank.py
```

`librarian/upload_bank.py --flash` is refused. To write the package,
run `./flash.sh` (it asks for an administrator password). See
`docs/FLASH_LAYOUT.md`.

The musical rules match the MPC RmPLR core in the parent directory
(`rmplr/core`). Role and family are name heuristics. They are not a claim
that a Set is in one key.
