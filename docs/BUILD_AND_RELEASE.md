# Build, test, and release plan

## Current status
The repository is an architecture/specification scaffold. No buildable firmware source or flashable image is claimed yet.

## Milestone 0 — upstream baseline
- [ ] Pin fm1-base and felucca-bsp revisions.
- [ ] Build the unmodified fm1-base template.
- [ ] Build the upstream Link example with own Wi-Fi and own BLE stacks.
- [ ] Run host simulator and browser emulator tests.
- [ ] Flash on physical FM-1 and verify Wi-Fi peer discovery.
- [ ] Record hardware revision, flash chip, firmware identity, and recovery path.
- [ ] Decide stock-hardware embedded sample pack versus experimental microSD-mod target; measure available flash after platform features.

Exit: repeatable baseline build and successful recovery.

## Milestone 1 — instrument shell
- [ ] Create ROMPLR app using the exact upstream app template.
- [ ] Bring up display, controls, audio output, and USB MIDI.
- [ ] Add one built-in test patch.
- [ ] Add bounded note event queue and voice diagnostics.
- [ ] Verify note-on/off and stable audio without Link.

Exit: standalone playable test instrument.

## Milestone 2 — sample engine
- [ ] Define runtime sample container and patch manifest.
- [ ] Add offline asset conversion and validation tools.
- [ ] Implement sample voice playback and bounded voice stealing.
- [ ] Implement patch loading outside render.
- [ ] Measure CPU, RAM, flash, and audio headroom on device.

Exit: reliable patch playback with measured resource budget.

## Milestone 3 — Neon-Link
- [ ] Wrap platform Link API behind firmware-owned adapter.
- [ ] Add session state and tempo/beat phase display.
- [ ] Feed one timing service for sequencer and MIDI clock.
- [ ] Add local-clock fallback and Wi-Fi-loss behavior.
- [ ] Verify sync against Ableton Live/Note and a second Link peer.
- [ ] Stress test Link while playing maximum supported voices.

Exit: stable synchronized performance with no audio underruns.

## Milestone 4 — release hardening
- [ ] Verify USB MIDI, BLE MIDI, Wi-Fi, and audio coexistence.
- [ ] Run long-duration soak tests.
- [ ] Test power cycling, bad patch data, missing samples, and queue overflow.
- [ ] Verify stock recovery and rollback.
- [ ] Audit GPL and all asset licenses.
- [ ] Publish build provenance, checksums, and installation instructions.

Exit: tagged, reproducible, recoverable GPL-3.0-only release.

## Required measurements
Track audio render worst-case/average duration, render deadline misses, free RAM and peak pool use, sample cache usage, active voices and voice steals, event queue high-water marks and overflow count, Link state age/reconnect count/timing discontinuities, and BLE MIDI stability during Link traffic.

## Release policy
Never publish a binary without source revision, dependency pins, build configuration, checksums, license notices, asset manifest, and tested recovery instructions.
