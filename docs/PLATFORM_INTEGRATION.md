# FM-1 platform integration

## Selected base
Use [fm1-base](https://github.com/charlesvestal/fm1-base) on [felucca-bsp](https://github.com/charlesvestal/felucca-bsp). Build with the platform's own Wi-Fi and BLE stacks when enabling Link. Do not link vendor Wi-Fi/BLE libraries into this GPL firmware without a separate license review.

## Configuration requirements
The eventual fm1.toml must explicitly declare:
- firmware identity and version;
- GPL-3.0-only license (exact key spelling must be confirmed against pinned upstream);
- own Wi-Fi stack;
- own BLE stack if BLE MIDI is included;
- Ableton Link enabled;
- only the display, audio, storage, and USB features needed by the selected FM-1 hardware revision.

Do not commit a guessed fm1.toml. Generate it from the pinned upstream template and validate it with the upstream build tool.

## Upstream pinning
1. Clone fm1-base recursively.
2. Record exact fm1-base commit and felucca-bsp submodule commit.
3. Inspect current examples/link and template application.
4. Confirm actual platform APIs, app lifecycle, Link functions, storage APIs, and update identity rules.
5. Build and flash the unmodified Link example to establish a hardware baseline.
6. Only then wire ROMPLR modules into the platform.

## App lifecycle
Respect the platform's app lifecycle: initialization, UI/frame callback, bounded audio render callback, and periodic tick callback. Exact callback signatures and audio block configuration are inherited from the pinned upstream revision and must be verified during integration.

## Wi-Fi and BLE
The own stack combination is selected because the FM-1 has constrained memory and the vendor radio libraries are not suitable for a combined GPL Link firmware. Hardware validation is still required for simultaneous Wi-Fi, BLE MIDI, and sustained audio.

## Sample storage
Do not enable the optional SD build feature for the stock FM-1. The stock unit has no microSD slot. The community microSD board is experimental; only limited card mounting/reading has been demonstrated, while writes and sample streaming remain unvalidated. Keep the first firmware target compatible with stock hardware and use a measured embedded sample pack unless the user explicitly chooses the modded hardware path.

## Recovery
- Treat application firmware and bootloader as separate update domains.
- Do not include bootloader replacement in normal ROMPLR releases.
- Keep a known-good stock firmware file and recovery instructions.
- Validate installation and rollback on the exact flash variant before broad release.
- Label experimental builds clearly and record identity/version.
