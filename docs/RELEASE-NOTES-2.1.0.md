# Acid-303 2.1.0

The circuit model gains a second voice: **MODEL** (a new switch, OFF by default) selects the accuracy work ported from
[ro-mono-303](https://github.com/lemus-dev/lemus) v0.3.1 — a refitted unit for the TB-303 filter, noise and VCA, with
the higher cutoff ceiling the service trim implies. **OFF is the sound of 1.x and 2.0.0**, so existing projects and
presets are untouched; turn it on per preset or per Q-Link to try the new voice.

**New**
- **MODEL: OFF / ON** (NRPN 29; no on-screen widget yet — reach it from a preset, a Q-Link, or your controller).
  Model 2 measures a cutoff of about 1.85 kHz at the top of the range, against 1.35 kHz for model 1.
- Model 2 also brings the noise and VCA behaviour of the refitted unit: a touch of noise into the VCA, and the
  envelope-modulated mid point of the filter curve.

**CPU** (one instance, 44.1 kHz, Live III): model 1 is the same as 2.0.0; model 2 costs about one more point of an
audio block on average.

**Fixed / changed**
- Nothing else: the parameter numbers, presets and project format are the same as 2.0.0. Install it over 2.0.0.
