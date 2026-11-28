# Verified external integration leads (2026-11-26)

1. `ioma8/mpc-sample-sdk`: explicitly documents MPC Sample firmware **1.3.0.12** with Rust `cdylib` and `LD_PRELOAD`; inspect exact SDK version/source and hooking guarantees before implementation. https://github.com/ioma8/mpc-sample-sdk
2. `ioma8/mpc-minimod`: example Rust implementation, SD-based deployment and real MPC Sample input/audio integrations; read actual installation and rollback instructions. https://github.com/ioma8/mpc-minimod
3. Akai's `inmusic-software/mpc-plugin-builder-sdk`: supports official plugin development with MPC Sample firmware **1.4.0+**, but a plugin path does not by itself guarantee interactive standalone instrument/pad browser or native sequencer edits. https://github.com/inmusic-software/mpc-plugin-builder-sdk
4. Community listings warn 1.4.x may break earlier mods. Use 1.3.0.12-specific SDK only after exact firmware confirmation. https://samplemods.com/releases/

Research is reference material, not a verified target binary or permission to modify firmware.
