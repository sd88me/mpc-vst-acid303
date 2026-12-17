# Acid-303 2.1.0

The voice is refitted to the real machine. 2.1 plays the unit that upstream refitted in December 2026 — the accuracy
work shipped after the simulation Acid-303 was first built on (from
[ro-mono-303](https://github.com/lemus-dev/lemus) v0.3.1, ported here) — as its default voice.

**What the refit changed**
- **The knobs against their dials.** Every control was re-measured against the schematic's dials and the unit refitted
  with them: the cutoff, resonance, decay, accent and envelope tapers now land where the real machine's do, not where
  a first fit put them.
- **A filter that opens up.** The top of the cutoff range now measures about 1.85 kHz, against 1.35 kHz before — the
  service notes' trimmer setting (TM3 at 2.0 ms), as on a real 303 trammed for the full range.
- **The noise and the VCA of the refitted unit:** a touch of noise into the VCA, and the envelope-modulated mid point
  of the filter curve, so the voice behaves like the circuit at the edges of its range.

**Compatibility**
- The same plugin: name, id, parameter numbers, project and preset format. Install it over 2.0.0; projects saved with
  2.0 and earlier open in it and play the refitted voice. The sound of 2.0 and before remains available as the
  voice's first fit (parameter 29, NRPN 29, or a Q-Link).

**CPU** (one instance, 44.1 kHz, Live III): the refitted voice costs about one more point of an audio block on
average than 2.0 did — same class of load, one instance per project as before.
