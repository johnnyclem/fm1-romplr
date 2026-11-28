# Third-party notices and provenance

This file records intended dependencies. It is not a substitute for checking the exact license files and notices at the pinned revisions used in a release.

| Component | Intended use | License / handling |
|---|---|---|
| [fm1-base](https://github.com/charlesvestal/fm1-base) | FM-1 platform, UI/audio/MIDI abstraction, own Wi-Fi/BLE stacks, optional Link | MPL-2.0 files remain MPL-2.0; firmware distribution is GPL-3.0-only when Link is enabled |
| [felucca-bsp](https://github.com/charlesvestal/felucca-bsp) | FM-1 board support and hardware layer | MPL-2.0 |
| Ableton Link C port in fm1-base | Link session, peer discovery, tempo/beat/transport | GPL-3.0-only; triggers GPL-3.0-only firmware licensing |
| ROMPLR assets | Original or properly licensed samples, multisamples, presets | Each asset must have explicit redistribution rights and provenance |

## Rules
1. Do not copy code from INTREPID or other firmware projects without confirming its license and obtaining any required permission.
2. Do not include proprietary factory sample content or factory firmware blobs in releases unless redistribution is explicitly authorized.
3. Keep third-party source notices intact.
4. Record the exact upstream commit SHA and license for every vendored dependency.
5. Run a license/provenance audit before publishing each release.
