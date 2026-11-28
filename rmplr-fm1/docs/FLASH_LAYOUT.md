# Flash and install

Do not flash from this tree. `librarian/upload_bank.py --flash` exits with
an error on purpose.

## Before any image is written

1. Confirm the USB device is the M-VAVE FM-1 the owner means. A chip id is
   not that confirmation.
2. Read the flash JEDEC id from the unit. Felucca 1.8.2 and later accept
   UC25HQ80 (`0xB36014`) as well as the older part. An older installer will
   not start an update on the new part. Read the id. Do not assume it.
3. Back up projects, presets, and samples with the installer's backup, and
   keep a copy off the machine that will write the image.
4. Know the way back. Felucca's web installer can return to M-VAVE V15 or
   V16. Returning with M-VAVE's own updater can erase Felucca user data.
   If an update dies in the bootloader, recovery is FM-1-transporter
   (https://github.com/kurogedelic/FM-1-transporter), not a retry of a
   half-written bank.
5. Different firmware families do not share saved data. Treat a switch as
   destructive to the previous family's projects.

## Where the bank sits

No sector map of this chip is claimed here. The compact bank
(`build/fm1/bank.rmb1`) is linked into the application image as XIP
`.rodata` and played through `rmplr_bank_use`. It is not copied into RAM.
The 384 KiB PCM cap is a packing limit so the first bank stays in the class
of sample storage other FM-1 sampler firmwares have used (about 496 KiB).
That figure is from those firmwares, not a measurement of this board.

## Package

`build/rmplr.fwsc` is the dev package (a copy of `device/build/rmplr.fwsc`).
Identity `FM-1_7000`. Size 616816 bytes. The linked app is 485260 bytes,
inside the 581564-byte app slot. The build reported no 64-bit multiply
inlined beside a load. It was not flashed and it was not soak-tested.

The package is an fm1-base image: application, update loader, and the three
AC79 SDK blobs. The identity is not Felucca's `FM-1_918` and not the
template's `FM-1_11`. Ableton Link is off, so this image is not
GPL-3.0-only. The app licence in `fm1.toml` is MIT. felucca-bsp stays
MPL-2.0. No BSP file was edited.

`./flash.sh` from `rmplr-fm1/` is the write. It re-execs with `sudo`, checks
the package identity is `FM-1_7000`, and does not call the installer until
you type `FLASH`. The installer then asks again. `upload_bank.py` still
refuses `--flash`. Nothing in the build calls `flash.sh`.
