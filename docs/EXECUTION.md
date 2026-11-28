# RmPLR execution path

Recorded 2026-11-26. This is the reversible way into the stock MPC Sample app.
It is not an alternate operating system. The folder to boot is the strengthened
package below. The earlier 4 KiB guard that was copied to the card is not it.

## Firmware

The MPC's system information, read on this machine, shows **1.3.0**. Firmware was not upgraded. 1.4 was not installed.

The stock screen shows three version numbers. Community installs that target this device (SampQOL, the mpc-sample-sdk) treat a display of v1.3.0 as the full image **1.3.0.12**. The fourth number is not on the screen. `autorun/boot.log` on this card records that `/usr/bin/MPC Sample` matched both published digests.

Pinned SDK: `ioma8/mpc-sample-sdk` tag **v0.8.0**, commit `510e7989e6d5cf7c8ac771ee77248ac65afdee4c`. It refuses to patch any image whose instruction fingerprints do not match 1.3.0.12. `on_start` runs only after that check.

The boot script requires three published facts about `/usr/bin/MPC Sample`, and it does not treat them as interchangeable:

- Size `119243440`, from mpc-sample-sdk docs/17 for the 1.3.0.12 file.
- Full-file SHA-256 `b6584cba76e416e432ad202509099d34373dc2c3d6a8fb625f5678bf0193b508`. SampleBoot `firmware.txt` labels that digest 1.3.0.12. The device command is `sha256sum` of the whole file, which is the same method SampleBoot uses (read every byte, SHA-256).
- First-4096-byte SHA-256 `44507c7a7d3029c411b2e3780ea286ca3e08b7e3ffd7b5047d52f73bf5299d1f`, from mpc-sample-sdk v0.8.0 `build-mod.sh`. That remains the prefix check. It was not replaced by the full-file value.

This machine does not have `Update.img`, so those two published digests were not recomputed from one local binary. The script loads the library only when the on-device file matches all three. The SDK then still checks its 59 instruction fingerprints, and `on_start` runs only after that. A mismatch leaves the running app alone: no drop-in, no restart, no `LD_PRELOAD`.

`rmplr.so` is checked on the device before preload: ELF AArch64, type shared object, and no glibc symbol newer than 2.39. The build's highest symbol is `GLIBC_2.34`. The header check is two `dd | sha256sum` slices (the first 6 bytes, and the 4 bytes at offset 16), the same tools that hashed the stock executable. A first package on the card used `od` and a `?` pattern instead. Its boot log matched the firmware hashes and then logged `refuse: rmplr.so is not an AArch64 shared library`, so `LD_PRELOAD` was never set and SHIFT+PLUS did nothing. If the hooks do not write `/run/rmplr.hooks`, the script deletes the drop-in and restarts `ac50` without the library. That rollback was run here against the built `.so`: the drop-in was gone afterward, and `restart ac50` had been issued twice.

## What the mode does

`rmplr-mod` is a `cdylib` loaded into the existing `/usr/bin/MPC Sample` process.

- **Off** (power-on state): pads, encoder, buttons, and MIDI are forwarded. The audio callback returns without mixing. The stock screen is not covered.
- **On:** SHIFT+PLUS. A 46-pixel bar is drawn over the current screen. Pads 1–16 play one chromatic octave from C3. The encoder changes patch. DATA chooses a random patch. SHIFT+MINUS rerolls a name-matched Set and loads one part. External MIDI notes play the same engine and are consumed.
- **SEQ RECORD:** not wired. Passing each hit through the stock pad handler made the sample late: that handler starts the pad's sample and the sequencer before the audio block is released. Sequence playback of older events stays with the stock app.
- **Off again:** SHIFT+PLUS. Sounding voices are silenced. Events are forwarded again. The project file is not written on the way in or out.

Capture (SHIFT+SAMPLE RECORD while the mode is on) writes `RmPLR-captures/<time>/take.mid` and `take.wav` on the card. It does not open or rewrite anything under `MPC-Sample/Projects`. Insertion of those files into a stock sequence is not implemented.

The card library is the staged `patches/` and `samples/` already copied. The loader reads `/proc/mounts` and uses the mount that contains `patches/bank.txt`. It does not scan `/` or modify `/data`.

## On the card

Host tests: `cargo test -p rmplr-core` passed 14 unit tests and 2 staged-library tests. The staged test loads `acoustic_note_guitar_almostthere` from `build/sd_root` and renders a note. `sh rmplr/guard/test_guard.sh` passed, including the built `rmplr.so`.

Cross build: `build-mod.sh` produced an aarch64 ELF, `build/rmplr-pack/rmplr.so` (582,704 bytes, sha256 `82172bebd5757fd07029be3714f4f060e8612fb91d6605d7c251b8bb0d0bb81f`). Highest glibc symbol is `GLIBC_2.34`. This build voices a pad and returns; it does not call the stock pad handler. `autorun.check` is `bc6854c052a9874c8d574478242a4590eb4b90005a9a9c3b2eb2f4133d8e7584`, the hash of `autorun.json` + `autorun.sh` plus the salt, not of the `.so`. The script is the ELF-slice guard from the previous copy.

The folder copied to the card is `build/rmplr-pack/pkg/autorun/`. Only `autorun.sh`, `autorun.json`, `autorun.check`, and `rmplr.so` were replaced. `autorun/boot.log` was left in place. `MPC-Sample/Projects` was compared before and after this copy: 293 files, same path, size, and mtime fingerprint (`fbc35ffd6718564553b84dc06a31f26f149ab538ee750d486d6d647697a2b0bc`).

The script's log is `autorun/boot.log` on the card. After the hooks install, the mod appends sample-load lines, mode changes, pad events, and external MIDI notes to that file and to `/run/rmplr.log`. The audio callback does not write the log.

## Install

1. Do not copy a loose `.so` onto the card by hand. Use the `autorun` folder above.
2. With the MPC in SD Card Access, replace the card's `autorun` folder with this one. Do not touch `MPC-Sample/Projects` or the staged `patches/` and `samples/`.
3. Eject, leave SD Card Access, power on.
4. If the hash does not match, the stock app stays up and RmPLR does not appear.
5. If it does load, SHIFT+PLUS enters the mode. Play a pad. The first patch is `acoustic_note_guitar_almostthere`. SHIFT+PLUS leaves the mode. Load the same project afterward and confirm it is unchanged.

## Uninstall

Delete the `autorun` folder from the card and power-cycle. Booting without the card also leaves the stock app in memory with nothing preloaded. No internal partition is written by this package.

## Not done

- The first on-device run worked: stock boot, RmPLR mode, pad audio. SEQ RECORD did not store those hits. A later package handed each hit to the stock pad handler. After the ELF check was corrected, that path loaded, and each hit waited on the stock handler before the sample played. The package to boot voices the pad and returns. SEQ RECORD of those hits is still not implemented.
- Playback of a recorded hit uses the pad's sample. It does not replay the RmPLR pitch.
- Captured `take.mid` files are still not inserted into a project by a separate commit step.
- The live engine plays the zone that contains note 60 for the loaded patch (one sample, pitched). It does not yet switch zones per note, and it keeps at most 20 seconds of that sample.
