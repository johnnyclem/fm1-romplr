# System architecture

## Product shape
The first release is one integrated firmware image:
- **ROMPLR instrument:** patch selection, sample voice playback, part/mix control, and local state.
- **Neon-Link synchronization:** Wi-Fi peer discovery and shared Link timeline.
- **MIDI integration:** USB and BLE MIDI where enabled by the platform; MIDI clock generated from the shared timeline.
- **FM-1 platform:** display, controls, audio output, storage, radio, and update plumbing supplied by fm1-base / felucca-bsp.

This is a replacement firmware image, not an add-on that runs beside stock firmware. Keep the stock recovery image and known-good updater path available.

## Dependency direction
~~~text
FM-1 controls / display ───────> ROMPLR UI
                                  │ commands
                                  ▼
Link Wi-Fi ──> Link adapter ──> Transport / musical clock
                                  │
                                  ├──> Sequencer scheduler
                                  ├──> MIDI clock + transport output
                                  └──> ROMPLR event scheduler
                                             │
                                             ▼
                                      Sample voice engine
                                             │
                                             ▼
                                        Audio render

Storage / preset loading ──> immutable patch data ──> voice engine
USB MIDI / BLE MIDI ────────> MIDI router ──────────> event scheduler
~~~

## Hard real-time boundary
The audio render path must not call Wi-Fi, BLE, USB host, filesystem, or display APIs; allocate or free memory; wait on a mutex or blocking queue; parse files or decompress assets; or log synchronously.

All sample data and render-critical patch metadata must be resident and validated before a patch becomes active. Background work prepares a patch, then publishes an immutable prepared object at a safe audio boundary.

## Clock ownership
The Link adapter is the source of shared musical time when Link is enabled and joined. It does not directly render audio. It publishes a compact clock snapshot to the timing layer. The timing layer translates that snapshot into deterministic sample-frame deadlines and scheduled events.

The audio engine consumes frame-indexed events. It must not poll Link or infer beat position from UI frame timing. When Link is unavailable, the same timing interface supports an internal tempo clock. Switching clock source must be explicit and must not reset voices unexpectedly.

## Execution model
Use the platform's documented execution model rather than assuming fixed core ownership:
- platform main loop: app/UI work and platform polling;
- audio interrupt: bounded render callback;
- optional second-core worker: only when the pinned platform configuration supports it and measurements justify it.

Network polling remains outside the audio interrupt. The audio callback receives only precomputed state and bounded event data.

## Ownership
- UI owns user intent, not audio-thread state.
- Storage owns serialized patch/project data.
- Patch loader validates and stages assets.
- Voice engine owns active voice state.
- Timing layer owns musical timeline and event queue.
- Link adapter owns platform Link session and peer lifecycle.
- MIDI router owns input/output routing and clock emission.

Cross-boundary messages are fixed-size, bounded, and non-blocking. Queue overflow is observable and handled deterministically.

## Failure behavior
| Failure | Required behavior |
|---|---|
| Wi-Fi disconnect | Continue from last valid tempo or switch to internal clock; never stall audio |
| Link peer disappears | Keep local playback stable; expose disconnected state |
| MIDI queue full | Drop according to documented priority policy; increment diagnostic counter |
| Patch/sample load failure | Keep previous patch active; report error |
| Storage unavailable | Boot into safe built-in patch or diagnostic mode |
| Update interrupted | Rely on platform recovery/update mechanism; do not modify bootloader in normal app update |

## Sample storage boundary
The stock FM-1 has no microSD slot and has 1 MiB of SPI NOR flash shared by boot, application, settings, and user data. Keep sample access behind a storage abstraction. The default stock-hardware path must use a deliberately small, measured built-in sample pack; it must not assume the full external ROMPLR library fits. A microSD backend is a separate hardware variant and remains experimental until card read/write, sample streaming, and long-duration operation are validated.

## Memory policy
The FM-1 is constrained. Avoid large dynamic allocations and full-bank loading. Use bounded voice counts, streaming only if storage latency has been measured, and explicit budgets for sample cache, voices, event queues, UI, and radio.

No numeric voice/polyphony promise is made until the audio engine and memory map are measured on hardware.
