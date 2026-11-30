# Acid-303 2.0: native port

2.0 replaces the wrapper build (`vst/`) with a native front end around the same voice, and a new native skin.
Branch `rev-sdk`, started from 1.0.2 (tag `acid303-vst-v1.0.2`).

## Frozen from the released 1.0.2

- Name `Acid-303`, maker `sd88me`, uid `A303` (`0x41333033`), instrument, no inputs, stereo out, no programs.
- 24 parameters in the order of `vst/params.lock`. The index is the VST parameter number. New ones are only appended
  (2.0 appends five, below, for 29 in all).
- `tests/data/released-1.0.2.tsv` holds what the released binary itself reports. `tools/check_identity.py` holds
  `plugin.json`, `vst/params.lock` and `vst/params.json` to it.
- Two parameters share the name `Accent` (`accent`, `accent_hold`), as released.

Beta builds are `Acid-303 2 Beta`, uid `A30B`, and install next to the release.

## Saved state of 1.0.2

One NUL-terminated string with every parameter in its own units, choices by label:
`tune=0;cutoff=5;...;sub_level=MID;vco=ON; `. Held notes and CC 65 are not saved. The factory preset
(`Presets/0000-Default.xpl`) holds an empty state (one NUL byte): loading it changes nothing.

`tests/data/legacy-1.0.2-*.chunk` were saved by the released binaries (`tests/make_legacy_chunks.sh`, both CPUs
agree). `*.expect.tsv` is what 1.0.2 itself reports after loading each one.

### ACCENT SWEEP and MUFFLER in 1.0.2

Their option labels are `2`, `1`, `0`, top to bottom. 1.0.2 read a digit label back as an option number, so:

- it reported both parameters mirrored (the host writes the top position and reads back the bottom one);
- loading a saved project swapped the top and bottom positions of both, on every load. A default patch
  (muffler off) came back with muffler 2 and with the no-sweep, high-resonance accent. This is audible only with
  DEVIL FISH on. Reproduced on the released binary: three saves in a row read `2;0`, `0;2`, `2;0`.

The saved labels themselves are the positions at the time of the save. **2.0 reads them as labels**, so a project
comes back as it was saved. For these two, `*.expect.tsv` shows the swapped values and the tests use the chunk.

## Controls changed in 2.0 (owner, 2026-11-30)

| # | key | 2.0 |
|---|---|---|
| 21 | `sub_osc` | retired, shown as `(unused)` |
| 22 | `sub_level` | retired, shown as `(unused)` |
| 23 | `vco` | retired, shown as `(unused)`; the VCO is always on |
| 24 | `sub_volume` | new, `Sub Level` 0-10: 0 is off; 2.5, 5 and 10 are 1.x's LOW, MID and HIGH. Default 0 |
| 25 | `distortion` | new, OFF / ON. Default OFF |
| 26-28 | `dist_drive`, `dist_tone`, `dist_level` | new, 0-10, default 5 |

Loading an old state: the sub knob takes what `sub_osc` and `sub_level` said, and the distortion is off. A project
saved with **VCO OFF now plays with the VCO on**. Automation or controller mappings on the three retired parameters
do nothing. The sub oscillator is still part of the Devil Fish (silent with it off).

### Distortion

`src/lemus/distortion.h`: a DS-1 style pedal, modelled stage by stage (booster, op-amp gain, diode clipper, TONE
network, LEVEL), on the voice's output at its internal rate (2x / 4x), before the decimator. It works with the Devil
Fish on or off. VOLUME stays the master (owner, 2026-11-30): the pedal is fed as at VOLUME 7 and its output scaled by
the pot's setting, so VOLUME changes loudness only. DIST also sets the level into the pedal (-18 dB at 0, +11 dB at 10,
unchanged at 5) with the output making up for it, so it runs from nearly clean to past the pedal's own range at about
the same loudness (-1 dB at 0, +2 dB at 10 against clean); LEVEL sets the distorted sound's loudness against the clean one. The line level is brought down to a
guitar's at its input, so DIST has a range (crunch to full). At DIST and LEVEL 5 it is about as loud as off. Off, it is
not run. Measured offline: about 9 % (ECO) to 14 % (HQ) more render time on x86; the worst alias found with sine input
was -40 dB (ECO, 2 kHz, DIST full), -58 dB in HQ. Not yet heard or measured on a device.

## Presets (new in 2.0; owner, 2026-11-30)

- 1.0.2 had no programs. 2.0's PRESET menu lists the factory presets (`vst/presets.json`), then 64 user slots
  (`U01 <name>`, free ones `U01 --`).
- SAVE (both tabs) opens the naming keyboard with the picked preset's name; the keyboard's SAVE stores the sound as it
  was when it opened, over the user preset of the same name or else in the first free slot. DELETE removes the picked
  user preset at once.
- A preset holds the sound, not VOLUME (the master) or QUALITY (the device's choice).
- Picking the preset already picked does nothing, and the host's re-pick within 2 s of a state load is ignored: a
  project comes back as saved.
- User presets: `<plugin folder>/acid303-presets.dat`, shared by all projects. `src/user_presets.h`.
- Parameters 29 on are the front end's own (`tools/local_params.py`): the two buttons, the keyboard. Not automatable.

## Released behaviour the front end keeps

- CC 20-35 set the first tab's Q-Link parameters: CC 20 cutoff, 21 resonance, 22 env_mod, 23 decay, 24 accent,
  25 tune, 26 volume, 27 waveform, 28 accent_hold, 29 quality.
- NRPN n (CC 99/98, value on CC 6, fine on 38) sets parameter n. CC 100/101 (an RPN) ends the selection.
- Velocity 100 or more accents; a note that overlaps the held one, or CC 65, slides; CC 120/123 release all notes.
- QUALITY AUTO is ECO on 32-bit ARM and HQ on 64-bit ARM.
- Value text: no decimals for TUNE (unit `ct`), one decimal for the 0-10 knobs.

## Layout, build and tests

- `src/Acid303Plugin.cpp` is the front end. It includes the engine (`vst/engine.cpp`, shared with the 1.x wrapper
  build) and drives it directly; `src/lemus_*.cpp` compile the voice. `tools/gen_params.py` writes `src/params.h`
  from `vst/params.json` after the identity check.
- `./build.sh` (or `beta`) builds both CPUs into `build/folder/`. It uses the plugin builder's framework, exports map
  and validator with its zig compiler, but calls zig itself: the voice needs `-O3 -ffast-math`, which `build.py`
  cannot pass. arm32 links against glibc 2.29.
- `./build.sh test`: `tests/host_test.cpp` under ASan/UBSan and its two-thread part under TSan, then the host
  simulator. `tests/compare_release.sh` renders the same sequences on the released binary and on the port, both CPUs,
  under ARM emulation.

## Differences from 1.0.2

- A note that starts as the previous one ends gets its attack. In 1.0.2 the two reached the voice as one unbroken
  gate and the second note played on at the decayed level (reproduced on the released binary).
- MIDI is applied at its sample position (1.0.2: at the start of the block).
- ACCENT SWEEP and MUFFLER read back and load correctly (see above).
- Float output (1.0.2 rounded to 16 bits); any host sample rate (1.0.2 assumed 44.1 kHz).
- Resume and a state load release held notes.

- The control changes above.

Everything else sounds as 1.0.2: with the same input and 16-bit rounding the renders differ by 80 dB or more under
the signal, on both CPUs.

## Skin

`tools/make_acid_skin.py` (printing, controls, previews), `tools/patina.py` (wear), `tools/blender/case.py` (the case,
Cycles in Docker), `tools/skin_pages.py` (the two tabs and their Q-Link groups). Mock-ups: `docs/skin-preview/`.
`tools/make_tui.py` builds the working skin into `skins/` (committed; `build.sh` copies it): one background per tab,
a transparent 64-frame knob strip per size, toggle pictures under touch segments, keycap buttons. It checks the Q-Link
blocks and touch areas, and writes `build/skin/tui-*.png`, the pages rebuilt from `TUI.json` (they match the mock-ups).

Direction (owner): the 1.0.2 layout and wordmarks on a real 303-like case: square corners, aged grey plastic with
wear; the knobs and keycaps exactly as 1.0.2 (drawn by `skin/make_skin.py` itself); Model-72's toggle switch
(`skin/assets/TOGGLES.md`). No other maker's marks.

Layout (owner, 2026-11-30). 303 tab: CUTOFF, RESONANCE, ENV MOD, DECAY (Q-Link bank 1); ACCENT, TUNE, VOLUME
(bank 2); the distortion (bank 3); WAVE, ACCENT HOLD, QUALITY (bank 4). Devil Fish tab: its six knobs and the sub
oscillator as before, then SLIDE TIME and the three switches, and the DEVIL FISH key with a second VOLUME knob (bank 4).
VOLUME is one parameter shown on both tabs.

## Release (2.0.0)

`./build.sh test && ./build.sh && tools/package_catalog.sh` makes `dist/`: the armv7 and aarch64 zips (as 1.0.2: .so
at the folder root, factory presets as `.xpl` files, `acid303-presets.dat` as user data; `catalog_check.py` passes)
and a one-folder zip without the `.xpl` files. Notes: `docs/RELEASE-NOTES-2.0.0.md`. The 1.x release workflow is
removed (it built the wrapper version). `docs/device-*.png` stay: the plugin catalog links to them.

Still open:
- CPU measured after the release (README). The Force's peaks are higher than 1.0.2's, worst in a control sweep: not yet
  looked into. The published armv7 zip carries no bench result (`BENCH=` adds one).
- Never run: the Force; the zips' own `install.sh`; save, restart, reload of a project.
- The font licences (`skin/assets/FONTS.md`) are to be confirmed.
- `tested.json` for 2.0.
- `mpc_remote.py update` replaces the whole plugin folder: copy `acid303-presets.dat` off the device first and back.

## Status

- 2026-11-29: phase 1, release checked (build route, parameter table, state).
- 2026-11-29: phase 2, identity frozen; old-state test data from the released binaries.
- 2026-11-29: phase 3, native front end; offline tests and the sound comparison pass; both CPUs build. Not yet run
  on a device. The skin is the builder's default pages.
- 2026-11-29: phase 4, skin mock-ups; waiting for approval. The working skin (film strips, TUI.json) is not built yet.
- 2026-11-30: owner's changes to the controls and skin: sub oscillator knob, VCO OFF removed, distortion, new switches
  and layout. Offline tests and the sound comparison pass. Mock-ups waiting for approval.
- 2026-11-30: mock-ups approved. Working skin built and validated offline for the release and beta folders. Not yet on a
  device.
- 2026-11-30: beta installed on the Live III; the MPC loaded it (arm64) after the restart. Device checks pending.
- 2026-11-30: factory and user presets with the naming keyboard. Offline tests pass; not yet tried on a device.
- 2026-11-30: owner reports the beta on the Live III looks good; a user preset was saved there. Release files prepared.
- 2026-11-30: on the Live III the release build replaced 1.0.2 (copied in, not by `install.sh`). A project saved by 1.0.x
  opened with it: every 303-tab control as saved (Devil Fish tab not looked at). 1.0.2 and the projects are backed up in
  `/nvme/acid303-backup-1.0.2/`. The saved sounds of that device's four 1.0.x projects also load correctly offline.
