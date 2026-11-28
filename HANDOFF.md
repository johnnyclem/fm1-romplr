# MPC Sample RmPLR — LOCAL CODING AGENT HANDOFF

**Date:** 2026-11-26  
**Target:** Akai MPC Sample, currently firmware **1.3.x** (exact build **NOT verified**)  
**Mission:** Build and safely install an instrument/rompler mode that browses 1,718 real patches, offers random/category random, family-matched four-part Sets with lock/reroll, plays through pads/TRS MIDI keyboard, captures MIDI and audio, and hands results into the stock MPC project.

## Read this before doing anything on the MPC

**This is an implementable starter package, NOT finished firmware, not a device installer, and not proof of on-device compatibility.** It contains all three original sound archives, the corrected bank, fully validated SD staging, working Python desktop reference functions, five passing host tests, sample rendered MIDI/WAV files, and an existing library audit/Set candidate index. The MPC bridge, real-time engine, display, MIDI device integration, installation and native MPC project insertion **are still TODO**. Do not pretend the provided Python files run as native MPC firmware.

**Safety invariant:** no firmware flashing, no writing to internal partitions, no unverified `LD_PRELOAD`, no overwrite of user projects. On-device modifications require backup, confirmed exact firmware fingerprint, explicit user approval, documented rollback, and an isolated throwaway project. Never auto-install or upgrade firmware from a build/test script.

## Package contents

```text
mpc_rompler_handoff/
  HANDOFF.md                  <-- this document
  README.md                   <-- quick start
  library/bank.txt            <-- canonical 1,718-patch bank (excluded missing snare)
  assets/Rompler_SD_CARD.zip  <-- original patch definitions + rmplr WAVs
  assets/symple.zip           <-- supplemental samples/symple
  assets/bb_drums.zip         <-- supplemental samples/bb_drums
  tools/analyze_library.py    <-- previous full read-only analyzer
  tools/prepare_sd.py         <-- safely stages cleaned samples and patches
  tools/rompler_core.py       <-- host-only parser/random/Set/MIDI/WAV reference
  tools/demo_capture.py       <-- host-only WAV+SMF output proof
  tests/test_core.py          <-- standard-library unit tests
  reports/summary.json       <-- verified bank/sample counts
  reports/patch_index.json   <-- name/category/role/family index
  reports/set_candidates.json <-- name-derived Set possibilities
  reports/demo_capture/      <-- host render proof, NOT on-device test
  docs/ACCEPTANCE.md
  docs/RESEARCH.md
```

## Ground truth from actual uploaded archives

- Base archive: `Rompler_SD_CARD.zip`; supplements: `symple.zip` and `bb_drums.zip`, extracted into `samples/`.
- Original bank has 1,719 entries. The only excluded patch is `bb_drums_snare_1` because the referenced `samples/bb_drums/bb_drums_snare_1.wav` is missing.
- Canonical cleaned bank: **1,718 patches, 2,048 zones, 2,048 resolvable WAV files, 0 missing sample references**. Format header audit: 48 kHz, mono, PCM16 for checked WAVs. File contents have not all been decoded and audibly checked.
- **Four complete name-derived four-role candidate families**: `almostthere`, `clouds`, `kings`, `tumblingdown`; **26 three-role** and **80 two-role** families. Shared names do not establish harmonic compatibility.
- The existing `patch.txt` format includes `NAME`, `ONESHOT`, `ATTACK`, `DECAY`, `SUSTAIN`, `RELEASE`, `LEVEL`, and one or more `ZONE root low high samples/...wav gain` lines. Final field interpreted as gain only provisionally; verify the source Daisy parser.
- No audio assets were fabricated or silently replaced. Retain originals; Stage uses bank overlay and removes one incomplete directory.

## Immediate local commands (Mac/Linux, Python 3.10+)

Run from this directory:

```bash
python3 -m unittest discover -s tests -v
python3 tools/prepare_sd.py \
  --base assets/Rompler_SD_CARD.zip \
  --symple assets/symple.zip \
  --drums assets/bb_drums.zip \
  --output ./build/sd_root
python3 tools/demo_capture.py ./build/sd_root --output ./build/demo
```

The staging script **refuses existing nonempty output directories**, by design. After staging, inspect `build/sd_root/{patches,samples}`; this is a local directory, **not an automatic SD-card deployment**. The demo uses the actual `acoustic_note_guitar_almostthere` patch; outputs `demo.wav`, `demo.mid`, `capture.json`.

For a fresh audit of original archives (the original analyzer will report the one missing snare unless applying the cleaned-bank overlay):

```bash
python3 tools/analyze_library.py assets/Rompler_SD_CARD.zip \
  --supplement assets/symple.zip assets/bb_drums.zip \
  --output ./build/original_audit
```

Use the staged directory as the authoritative cleaned library, not the original analyzer's unclean source index. `reports/` contains the prior post-clean results.

## Work plan for the agent — execute in order

### Phase 0 — Device reconnaissance and reversible entry path (blocking)

1. Record exact stock firmware build, model/hardware revision, available SD space, boot/recovery instructions, and current installed mods; capture read-only diagnostics with owner permission. “1.3.x” alone is insufficient to proceed.
2. Read the upstream `ioma8/mpc-sample-sdk` source, README, examples and release history. SDK presently documents **1.3.0.12** target and AArch64 Rust `cdylib`/`LD_PRELOAD` integration. Pin exact commit/tag to lockfile; do not assume SDK API names from memory.
3. Evaluate at least one proven SD-card reversible example (`ioma8/mpc-minimod`) and its actual install/uninstall script. Document all persistent changes, ownership, exact rollback and power-cycle recovery.
4. Keep firmware **1.3.x**; do not upgrade to 1.4 to unblock this. Akai's 1.4 plugin builder advertises plugin support but is **not evidence that our instrument mode or live-stock project edits work through its plugin API**. The 1.3 SDK's hooks are version-specific.
5. Capture user approval separately **before** actual hook installation or any modification to stock startup.

**Phase 0 exit:** checked exact-build compatibility with SDK, reference mod starts and exits safely in isolated test environment, rollback tested, no project changed.

### Phase 1 — Native library index & deterministic sampler

- Port the `rompler_core.py` parser and schema to a host-testable Rust crate; don't embed Python on target.
- Preserve `bank.txt` display order and names. Build efficient index for category, family, favorites, recent patches, and full search. Treat `patch_index.json` role/family values as heuristics.
- Stream or preload samples off SD without blocking audio callbacks. Use bounded memory, background loading, voice stealing, pitch shift, ADSR, one-shot behavior, sample gain, and smooth patch transitions. **16 voices** is first target, not measured performance.
- Verify actual semantics for `ONESHOT`, `ZONE` final number, and note-off against original Daisy firmware if available; document assumptions when source absent.
- Host test pitch, envelopes, voice stealing, sample bounds, stress with 1,718 patches, memory and dropout behavior. Compare reference output against expected samples.

**Phase 1 exit:** deterministic note-on/off host sampler, valid 1,718-patch index; no memory/audio-thread allocations; error-free 1-hour soak on target hardware if authorized.

### Phase 2 — Discovery UI, Random, Sets

- Controls: encoder browsing and performance mode, 16-pad chromatic map, octave/scale shift, external TRS Type A MIDI note/velocity/note-off/sustain; validate exact physical input mappings.
- Random: all, per-category, Favorites, within current Set; no-repeat shuffle bag. Ensure out-of-scope/nonexistent patch never chosen.
- Sets: synth/bass/chord/lead roles, one selected patch per role, lock/unlock, reroll one role/all unlocked, safe save/load, persistent favorites and recent, optimistic no-harmony-claim labels. For a family lacking a role, show an explicit empty role instead of inventing a patch.
- Make `PLAY ONE` baseline; layers/splits are later enhancements. Never stall audio callback during patch changes.

**Phase 2 exit:** browsing, random, sets and lock/reroll operate without project mutation; all controls work on device; 1,718 patch choices reachable.

### Phase 3 — Performance capture

- Build a timestamped, bounded and wrap-safe MIDI event log (tempo in PPQ or steady clock). Collect note-on/off, velocity, MIDI channel, sustain, pitch bend/modulation when supported, selected patch/Set part at event time.
- Support explicit capture and retrospective capture; preserve hanging notes and state at window boundary; no stale notes on stop. Quantization optional and non-destructive.
- Export Standard MIDI File and WAV; for Sets create four independent MIDI tracks/stems plus optional mix, with a shared capture manifest. Use a background WAV writer or offline renderer—**never write files on the audio thread**.
- Host reference `write_smf` currently emits basic type-0 SMF note events and single-tempo metadata only; `render_events` is **simple mono offline reference** (linear resampling, no looping/effects/sustain). It is not production DSP. Implement type-1 multitrack and exact event/state behavior in native engine.

**Phase 3 exit:** captures accurately round-trip on desktop, sample-accurate or stated tolerance for timing, no dropped events under bounded stress, consistent WAV/MIDI rendition.

### Phase 4 — Stock MPC project bridge — highest risk

1. Start with **WAV export to user-visible SD storage** and manual stock MPC sample import; prove saved/reopened project contains WAV on a throwaway project.
2. Research SDK live sample-object access and stock sequence/event data structures. Do not mutate undocumented or unverified memory just to meet a milestone.
3. Prove import or construction of **editable** MIDI sequences in a test project using a verified API or a thoroughly validated offline project conversion. MIDI file export alone is **NOT** native sequence insertion.
4. Build explicit commit/cancel UI; export first, then commit atomically if possible; keep original project unchanged on failure.
5. Test power loss, full storage, repeated commits, duplicate names, project reload, capture after Set changes, and rollback.

**Phase 4 exit:** owner can record a melody, press Commit, return to stock project, save/reopen, and confirm expected MIDI notes and WAV audio, with project A/B evidence.

### Phase 5 — Safe install / owner handoff

- Produce an actual pinned AArch64 build, reproducible build log, checksums, verified dependencies, release notes, `install.sh` and `uninstall.sh` **only after validating the SDK's current supported install recipe**.
- Add explicit firmware fingerprint guard; no silent fallback on unknown version.
- Run stock backup and independent rollback test. Require user confirmation before touching target. Make deployment SD-based and reversible where upstream permits.
- Publish exact device test evidence (firmware string, build SHA, test cases, screen/video, audio captures, sample projects) and clearly separate validated vs unverified.

## Required test gates / DoD

See `docs/ACCEPTANCE.md` for checklist. Release is **blocked** until: (a) exact device firmware supported, (b) safe rollback confirmed, (c) all 1,718 patches indexed, (d) MIDI performance capture passes round-trip timing checks, (e) WAV can be imported into stock project, (f) editable MIDI handoff verified or explicitly documented as separate unfinished feature, (g) stock project preserved through exit and re-entry.

## Known constraints and defects

- User reports firmware 1.3.x, **not confirmed** exactly 1.3.0.12. A mismatched SDK binary may crash stock app.
- Not every sample is an instrument: chords, loops, vocals, transient one-shots require category-aware defaults. No metadata proof of tempo/key for Set families.
- Some patch name classifications are inaccurate: category heuristic is not authoritative. Avoid false harmonic claims and manual edit corruption.
- Offline Python renderer is a small reference, not polyphonic real-time firmware, and caps output to 10 minutes.
- The package contains a large original base ZIP plus both supplemental ZIPs, **not** a single pre-merged firmware-installable image.
- `sample/` WAV imports have no asserted rights beyond the user's supplied source; do not redistribute publicly without rights clearance.

## Links for agent to read and pin (do not assume latest API remains compatible)

- Rust 1.3 SDK: https://github.com/ioma8/mpc-sample-sdk
- Reference Rust mod: https://github.com/ioma8/mpc-minimod
- Modding guide: https://samplemods.com/guide/agent-mod-guide/
- Official 1.4 plugin-builder SDK (alternative evaluation ONLY): https://github.com/inmusic-software/mpc-plugin-builder-sdk
- Official 1.4 developer FAQ: https://support.akaipro.com/en/support/solutions/articles/69000885361-mpc-sample-1-4-dev-enhancements-beta-frequently-asked-questions

## First instruction to the coding agent

> Inspect this repository and run the included host tests and SD staging commands. Do not connect to or modify the MPC yet. Confirm the exact device firmware build and pinned upstream SDK compatibility. Implement a native Rust sampler and MIDI event recorder with reproducible host tests. Then propose a reversible firmware-matched MPC adapter and show test evidence before requesting install approval. Preserve the existing stock MPC project. Report every feature as implemented, tested, or blocked—never conflate the desktop demo with an on-device firmware build.
