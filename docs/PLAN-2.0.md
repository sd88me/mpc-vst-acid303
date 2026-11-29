# Acid-303 2.0: native port

2.0 replaces the wrapper build (`vst/`) with a native front end around the same voice, and a new native skin.
Branch `rev-sdk`, started from 1.0.2 (tag `acid303-vst-v1.0.2`).

## Frozen from the released 1.0.2

- Name `Acid-303`, maker `sd88me`, uid `A303` (`0x41333033`), instrument, no inputs, stereo out, no programs.
- 24 parameters in the order of `vst/params.lock`. The index is the VST parameter number. New ones are only appended.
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

Everything else sounds as 1.0.2: with the same input and 16-bit rounding the renders differ by 80 dB or more under
the signal, on both CPUs.

## Skin

`tools/make_acid_skin.py` (printing, controls, previews), `tools/patina.py` (wear), `tools/blender/case.py` (the case,
Cycles in Docker), `tools/skin_pages.py` (the two tabs and their Q-Link groups). Mock-ups: `docs/skin-preview/`.

Direction (owner, 2026-11-29): the 1.0.2 layout and wordmarks on a real 303-like case: square corners, aged grey
plastic with wear; the knobs exactly as 1.0.2 (they are drawn by `skin/make_skin.py` itself; so are the toggles and
keycaps). No other maker's marks.

## Left for the release

- Packaging: keep the 1.x file name and place (`acid303.so` at the folder root) so old `.xpl` presets stay valid,
  ship `Presets/0000-Default.xpl`, replace the 1.x release workflow, README for both device families.
- CPU is not measured on a device yet.

## Status

- 2026-11-29: phase 1, release checked (build route, parameter table, state).
- 2026-11-29: phase 2, identity frozen; old-state test data from the released binaries.
- 2026-11-29: phase 3, native front end; offline tests and the sound comparison pass; both CPUs build. Not yet run
  on a device. The skin is the builder's default pages.
- 2026-11-29: phase 4, skin mock-ups; waiting for approval. The working skin (film strips, TUI.json) is not built yet.
