# Hardware and release acceptance checklist

Use this as an evidence checklist, not a list of capabilities assumed to exist.

- [ ] Exact firmware version string and hardware revision photographed/read from device
- [ ] Pinned and source-reviewed upstream SDK commit supports **that exact** version
- [ ] SD card backup, test project copy, documented offline recovery/uninstall
- [ ] Owner explicitly authorizes first on-device hook installation
- [ ] 1,718 patch IDs enumerate, searchable and auditable; 0 missing sample references
- [ ] Random all, category, Favorites, no-repeat verified by seeds/distribution/property tests
- [ ] Sets: role matching, empty role, lock/reroll, persistence, valid path and set IDs
- [ ] Pads and TRS MIDI note-on/off, velocity, sustain, octave; no stuck notes
- [ ] Audio: 16 voices minimum target validated on actual hardware; measured latency, underruns and peak memory documented
- [ ] Audio: sample boundaries, note-off/oneshot envelopes, no callback allocations/locks/file reads
- [ ] MIDI capture preserves notes, overlaps, velocities, channels, timestamps, sustained notes and tempo, tests tolerance documented
- [ ] WAV capture/renders align against source MIDI; no unexpected silence/clipping
- [ ] Stereo/mono and stock MPC sample imports verified in a throwaway project
- [ ] MIDI file import **or editable native stock sequence** demonstrated; evidence clarifies which
- [ ] Commit and cancel preserve stock project with an A/B snapshot
- [ ] Safe recovery from failed load, disk full, missing sample, unplugged MIDI, power-cycle
- [ ] Reproducible AArch64 binary build and SHA256 included
- [ ] Install/uninstall/rollback logs and owner-approved install captured

Stop and report blocker rather than bypassing an unproven gate.
