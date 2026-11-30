#!/usr/bin/env python3
"""The released identity is frozen: this checks the repo against what the released 1.0.2 binary itself reports
(tests/data/released-1.0.2.tsv, made by tests/make_legacy_chunks.sh).

  plugin.json        name, maker, uid, instrument, 0 in / 2 out
  vst/params.lock    starts with the released keys in the released order (index = VST parameter number); append only. It
                     ends with the front end's own parameters (tools/local_params.py)
  vst/params.json    the released parameters keep their names, units, ranges, option lists and defaults

The generator of the parameter table imports check(), so a build fails if any of these drift."""
import json
import os

from local_params import LOCAL

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")

# 1.0.2 read and showed these two mirrored: their option labels are digits, which it took for option numbers.
# Their true option order and defaults are the ones in vst/params.json (docs/PLAN-2.0.md).
MIRRORED = {"accent_sweep", "muffler"}

# Controls 2.0 removed. Their parameters stay (number, options, default: old projects load) under this name.
RETIRED = {"sub_osc": "(unused)", "sub_level": "(unused)", "vco": "(unused)"}


def released():
    with open(os.path.join(ROOT, "tests/data/released-1.0.2.tsv")) as f:
        lines = f.read().splitlines()
    identity = dict(kv.split("=", 1) for kv in lines[0].lstrip("# ").split("\t"))
    columns = lines[1].split("\t")
    return identity, [dict(zip(columns, line.split("\t"))) for line in lines[2:]]


def check():
    identity, params = released()
    errors = []

    def expect(what, got, want):
        if got != want:
            errors.append("%s is %r, released %r" % (what, got, want))

    with open(os.path.join(ROOT, "plugin.json")) as f:
        manifest = json.load(f)
    for key, rel in (("name", "name"), ("manufacturer", "vendor"), ("uid", "uid")):
        expect("plugin.json " + key, manifest.get(key), identity[rel])
    expect("plugin.json kind", manifest.get("kind"), "instrument")
    expect("plugin.json numInputs", str(manifest.get("numInputs")), identity["inputs"])
    expect("plugin.json numOutputs", str(manifest.get("numOutputs")), identity["outputs"])

    with open(os.path.join(ROOT, "vst/params.lock")) as f:
        lock = [line.strip() for line in f if line.strip()]
    with open(os.path.join(ROOT, "vst/params.json")) as f:
        spec = json.load(f)["params"]
    keys = [p["key"] for p in spec]
    want = [p["key"] for p in params]
    expect("number of released parameters", str(len(want)), identity["params"])
    expect("vst/params.lock (released part)", lock[: len(want)], want)
    expect("vst/params.json + local keys against vst/params.lock", keys + [k for k, _ in LOCAL], lock)

    for old, new in zip(params, spec):
        key = old["key"]
        expect(key + " name", new["name"], RETIRED.get(key, old["name"]))
        expect(key + " unit", new.get("unit", ""), old["unit"])
        if "options" in new:
            n = len(new["options"])
            default = new["options"].index(new["default"]) / (n - 1)
            if key in MIRRORED:
                expect(key + " options", sorted(new["options"]), sorted(old["options"].split("|")))
                default = 1 - default  # as 1.0.2 reported it
            else:
                expect(key + " options", "|".join(new["options"]), old["options"])
        else:
            span = new["max"] - new["min"]
            default = (new["default"] - new["min"]) / span
            fmt = "%.0f" if span > 20 else "%.1f"  # 1.0.2's value text
            expect(key + " minimum", fmt % new["min"], old["min_text"])
            expect(key + " maximum", fmt % new["max"], old["max_text"])
        expect(key + " default", "%.4f" % default, "%.4f" % float(old["default"]))

    if errors:
        raise SystemExit("released identity changed:\n  " + "\n  ".join(errors))
    return identity, params


if __name__ == "__main__":
    ident, ps = check()
    print("identity OK: %s %s, %d released parameters in order" % (ident["name"], ident["uid"], len(ps)))
