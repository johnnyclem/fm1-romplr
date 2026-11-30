# ROMPLR product specification

## First-release intent
A standalone sample-based instrument for the M-VAVE FM-1, with Neon-Link synchronization integrated as a core timing feature. Exact sample format, voice architecture, number of parts, and polyphony are implementation decisions to validate against the FM-1 memory and audio budget.

## Existing ROMPLR work in this repository
The existing dev branch contains a separate Akai MPC Sample ROMPLR handoff and asset package. It is not FM-1 firmware and is intentionally not merged into this FM-1 branch. Its patch-bank schema and sample library may be evaluated as a possible content source, but no code or audio assets are copied until their technical compatibility and redistribution rights are confirmed.

## MVP user capabilities
1. Browse and select installed ROMPLR patches.
2. Play notes from supported FM-1 controls and MIDI inputs.
3. Receive and transmit MIDI notes through supported platform ports.
4. Set a local tempo when not following Link.
5. Join an Ableton Link session over 2.4 GHz Wi-Fi.
6. Follow shared tempo and beat phase without audible discontinuities.
7. Start/stop sequenced playback in response to Link transport where supported.
8. Save user settings and patch selection without blocking audio.

## Storage constraint
The unmodified FM-1 has no microSD slot and only 1 MiB of SPI NOR flash shared with firmware and user data. The first stock-hardware release therefore needs a small curated sample pack whose exact size is measured after the firmware, Link stack, and settings footprint are known. The 1,718-patch MPC Sample bank on the separate dev branch must not be treated as a drop-in full library for the FM-1. A microSD expansion is a future hardware-specific option; the community SD mod is experimental and sample streaming has not been validated for release.

## Instrument model
- **Patch:** playable instrument definition and references to sample data.
- **Sample region:** sample plus key/velocity range and playback parameters.
- **Part:** MIDI channel / instrument assignment and mix controls.
- **Voice:** one active note instance with bounded playback state.
- **Preset bank:** indexed collection of patches with metadata.
- **Performance state:** active patch/part selections and user mix settings.

The first implementation should favor a small, robust sample format and predictable playback over broad format compatibility. Sample assets should be converted offline into a documented runtime format.

## Audio engine requirements
- Bounded polyphony with deterministic voice stealing.
- Sample-accurate note-on/note-off scheduling at render-block boundaries.
- Pitch playback with interpolation selected by CPU budget.
- Envelope and gain stage per voice.
- Per-part gain and pan only if the hardware output path and CPU budget support them.
- No heap allocation, file I/O, or blocking synchronization in render.
- Click-free voice start/stop and patch changes.
- Diagnostic counters for voice exhaustion, underruns, queue overflow, and render overruns.

## Patch loading
1. Parse and validate metadata.
2. Check sample references, sizes, and bounds.
3. Load/cache sample data needed by the selected patch.
4. Build immutable render metadata.
5. Publish the prepared patch atomically at a safe boundary.
6. Retain the previous patch if any step fails.

## Out of scope for first milestone
- User-facing sample recording or resampling.
- Arbitrary desktop sample formats on-device.
- Cloud sample downloads.
- Multi-device sample transfer UI.
- Advanced synthesis engines or large effects chains.
- Unverified claims about polyphony or simultaneous Wi-Fi/BLE/audio performance.

## Acceptance criteria
- A built-in patch plays reliably from supported MIDI input.
- Repeated note-on/off does not leak voices or accumulate stale events.
- Patch changes do not block audio.
- The device remains playable when Wi-Fi is disabled or disconnected.
- Audio render stays within its measured budget under Link traffic.
- A release includes a sample-asset manifest and provenance for every distributed asset.
