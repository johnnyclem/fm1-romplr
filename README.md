# FM-1 ROMPLR + Neon-Link

A GPL-3.0-only custom firmware for the M-VAVE FM-1. The first release combines a sample-based ROMpler instrument with native Ableton Link synchronization over the FM-1's built-in 2.4 GHz Wi-Fi.

> **Status: architecture and implementation scaffold.** This repository currently contains the project specification and module contracts. It is not yet a flashable firmware build. Hardware bring-up, pinned platform integration, audio engine implementation, and installer validation remain ahead.

## Goals
- Make the FM-1 a standalone, playable ROMpler rather than a Link-only utility.
- Provide Ableton Link tempo, beat phase, peer discovery, and transport synchronization.
- Keep real-time audio and clock handling independent from Wi-Fi, UI, storage, and file transfer.
- Preserve USB MIDI and BLE MIDI as independent I/O paths where supported.
- Keep the firmware reproducible, GPL-3.0-only, and recoverable to stock firmware.

## Platform
Built on [fm1-base](https://github.com/charlesvestal/fm1-base) and [felucca-bsp](https://github.com/charlesvestal/felucca-bsp), with the platform's own Wi-Fi and BLE stacks. The optional Ableton Link component requires the own Wi-Fi stack and makes the distributed firmware GPL-3.0-only.

The platform is beta. Pin an exact upstream commit before integrating or publishing a binary; do not build production releases against an unpinned moving branch. The stock FM-1 has no microSD slot and only 1 MiB of SPI flash, so the sample-library/storage target is an explicit product decision; the experimental microSD hardware mod is not assumed.

## Documentation
- [Architecture](docs/ARCHITECTURE.md)
- [ROMPLR product specification](docs/ROMPLR_SPEC.md)
- [Neon-Link timing and transport](docs/NEON_LINK.md)
- [FM-1 platform integration](docs/PLATFORM_INTEGRATION.md)
- [Build, test, and release plan](docs/BUILD_AND_RELEASE.md)
- [Architecture decisions](docs/decisions/)

## Repository layout
~~~text
include/
  neonlink/       Public timing/transport contract
  romplr/         Public instrument-engine contract
docs/
  decisions/      Accepted architecture decisions
~~~

## License
The firmware is distributed under **GNU GPL version 3.0 only**. See [LICENSE](LICENSE). Third-party components retain their own licenses; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Safety and recovery
Do not flash an experimental image until the exact FM-1 hardware/flash variant and recovery path are confirmed. Keep a known-good stock firmware image and tested recovery method available. Never overwrite the bootloader as part of the normal application update flow.
