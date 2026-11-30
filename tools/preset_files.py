#!/usr/bin/env python3
"""The factory presets as MPC preset files: <folder>/Presets/NNNN-<name>.xpl, for MPC's instrument and preset browsers
(the same sounds the PRESET menu lists).

    tools/preset_files.py <plugin folder>          (MPC_VST_TOOLS: mpc-vst-plugins' tools, for xpl.py)

0000-Default is the empty state 1.0.x shipped under that name: loading it changes nothing, which on a new instance is
the default sound. The others hold every preset parameter ("key=value;...", which the plugin reads as a 1.0.x state
and its own newer keys), so VOLUME and QUALITY stay as they are."""
import json
import os
import sys

from local_params import NOT_IN_PRESETS

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


def states():
    """[(name, state bytes)] in the browser's order."""
    with open(os.path.join(ROOT, "vst/params.json")) as f:
        params = [p for p in json.load(f)["params"] if p["key"] not in NOT_IN_PRESETS]
    with open(os.path.join(ROOT, "vst/presets.json")) as f:
        presets = json.load(f)["presets"]
    out = [("Default", b"\0")]
    for row in presets:
        fields = "".join("%s=%s;" % (p["key"], row["values"].get(p["key"], p["default"])) for p in params)
        out.append((row["name"], fields.encode() + b"\0"))
    return out


def write(folder):
    sys.path.insert(0, os.environ.get("MPC_VST_TOOLS", os.path.expanduser("~/mpc-vst-plugins-postlaunch/tools")))
    import xpl
    so_path = "%payload-path%/sd88me - VST - Acid-303/acid303.so"
    os.makedirs(os.path.join(folder, "Presets"), exist_ok=True)
    for number, (name, state) in enumerate(states()):
        with open(os.path.join(folder, "Presets", "%04d-%s.xpl" % (number, name)), "w", encoding="utf-8") as f:
            f.write(xpl.xpl("Acid-303", "sd88me", so_path, int.from_bytes(b"A303", "big"), 2000, state, preset=name))
    return len(states())


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    print("%d preset files" % write(sys.argv[1]))
