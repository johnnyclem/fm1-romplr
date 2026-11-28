# MPC Sample RmPLR — Complete source assets + agent handoff

**START HERE: [`HANDOFF.md`](HANDOFF.md)**

The bundle includes the user's three original sound archives, corrected 1,718-patch master bank, post-clean indexes, safe staging tools, tested host-side reference parser/random/Set creator/WAV+MIDI proof, and implementation/acceptance guidance for a local coding agent.

**Not yet included:** compiled native firmware, device-safe installer, real-time sampler, MPC display integration, proven 1.3.x firmware hooks or editable MIDI insertion into stock MPC projects. These require a hardware-integrated build and actual test evidence.

## Quick start

```bash
python3 -m unittest discover -s tests -v
python3 tools/prepare_sd.py --base assets/Rompler_SD_CARD.zip --symple assets/symple.zip --drums assets/bb_drums.zip --output ./build/sd_root
python3 tools/demo_capture.py ./build/sd_root --output ./build/demo
```

No command above changes the MPC; all files are written under `./build/`.

## Downloads split for size limits

The coding package is distributed separately from the three large sound archives. Keep the uploaded archives `Rompler_SD_CARD.zip`, `symple.zip`, and `bb_drums.zip` unchanged. Copy all three into this package's `assets/` folder. Do not extract them there. The SHA-256 digests in `assets/SHA256SUMS.json` verify the originals.
