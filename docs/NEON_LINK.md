# Neon-Link timing and transport

## Purpose
Provide a stable musical timeline to ROMPLR and other scheduled subsystems. The FM-1 implementation uses the optional Ableton Link component in fm1-base rather than reimplementing Link discovery or session timing.

## Adapter boundary
The platform Link implementation is wrapped behind a firmware-owned adapter. The rest of the instrument must not depend directly on platform Link headers or types.

Conceptual interface:
- initialize / shutdown;
- enable / disable session;
- read session state (connected peers, tempo, beat phase, quantum, transport state if exposed);
- request shared-session tempo changes;
- request start/stop if supported by the selected Link API;
- publish a compact, monotonic clock snapshot to the timing service.

The current upstream platform exposes the Link surface through plat.h: plat_link_on, plat_link_enable, plat_link_peers, plat_link_mpb, plat_link_beat_at, plat_link_time_at, plat_link_phase, plat_link_playing, plat_link_set_tempo, plat_link_set_playing, plat_link_now, and plat_link_t24. Bind the adapter to the exact signatures in the pinned revision; do not duplicate Link discovery or session math.

## Timing model
- Link session time is the shared reference.
- Convert Link beat phase and tempo into a monotonically increasing musical position.
- Convert musical position to audio sample-frame deadlines using measured output sample rate.
- Use fixed-point or integer arithmetic in the render-facing timing path.
- Smooth or slew tempo changes; never jump the render cursor backward.
- Keep local monotonic time separate from wall-clock time.
- Define Link quantum and bar/beat display semantics in one place.

## Transport semantics
Link peer synchronization and transport are related but distinct. Verify exact start/stop support in the pinned C port before exposing transport controls. If the API exposes only tempo and beat phase, provide tempo/phase sync in MVP and keep transport control unsupported until verified.

## MIDI clock
Generate MIDI clock from the same timing service used by the sequencer. Do not run an independent 24-PPQN timer that can drift against Link.
- 24 MIDI clock pulses per quarter note.
- Start/Continue/Stop are emitted only when transport semantics are supported and enabled.
- USB and BLE output queues are bounded.
- MIDI clock output must not block the audio callback.

## Local fallback
When Link is disabled or lost, continue using the internal tempo clock. Define a user-selectable policy:
- **Hold:** retain last known tempo and continue local phase.
- **Local:** switch to configured local BPM.
- **Stop:** stop sequenced playback at a safe musical boundary.

The default for the first hardware test should be Hold, avoiding abrupt tempo changes on transient Wi-Fi loss.

## Network constraints
The fm1-base own Wi-Fi stack supports the UDP/IGMP facilities required by Link discovery, but does not provide general TCP/DNS. Do not design a Wi-Fi-hosted web configuration UI around this stack. Use on-device controls, USB configuration, or a separately specified UDP protocol.

## Diagnostics
Expose Link enabled state, peer count, current BPM, beat phase, last state update age, reconnect count, and timing discontinuity count. Diagnostics are observational and must not add work to the audio callback.
