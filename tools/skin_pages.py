"""The two tabs of the skin: the 1.0.2 layout (skin/tabs.py), lettering and wordmark, described once for the renderer.
Each function draws the page's printing and the case's sections (tools/make_acid_skin.py Page) and places the controls at
the same coordinates. Coordinates are pixels of the MPC's 1280 x 628 plugin area.

Q-Link groups are blocks of up to four neighbouring controls, in reading order, each with the frame the MPC draws
round it (x0, y0, x1, y1): kept to the printed sections, clear of captions under the Q tag in its top-left corner."""

NAME = ("ACID", "303")


def logo(p, sub):
    p.wordmark(60, 66, NAME, 46)
    p.text(1218, 67, sub, 19, "Bold", p.DIM, "rm")


def right_column(p):
    p.well(1040, 124, 1252, 336)
    p.well(1040, 354, 1252, 578)
    p.header(1146, 160, 180, "DEVIL FISH")
    p.key("devil_fish", 1146, 238, "ON")


def tb303(p):
    logo(p, "CIRCUIT-MODELLED ACID BASS SYNTHESIZER")
    row = 238
    p.well(26, 124, 1024, 336)
    for x, key, name in zip([100, 270, 440, 610, 780, 950],
                            ["tune", "cutoff", "resonance", "env_mod", "decay", "accent"],
                            ["TUNE", "CUTOFF", "RESONANCE", "ENV MOD", "DECAY", "ACCENT"]):
        p.knob(key, x, row, 46, name)
    y = 492
    for x0, x1 in ((26, 290), (300, 690), (700, 1024)):
        p.well(x0, 354, x1, 578)
    p.header(150, 384, 170, "WAVE")
    p.switch("waveform", 132, y, 2)
    p.saw_icon(170, y - 26)
    p.square_icon(170, y + 26)
    p.header(500, 384, 280, "VOLUME")
    p.knob("volume", 500, y - 4, 56)
    p.end_labels(500, y - 4, 56, "MIN", "MAX")
    p.header(860, 384, 200, "ACCENT")
    p.key("accent_hold", 860, y, "HOLD")
    right_column(p)
    p.header(1146, 384, 180, "QUALITY")
    p.switch("quality", 1126, y, 3, ["HQ", "AUTO", "ECO"], label_dx=30)
    p.qlinks((["tune", "cutoff", "resonance", "env_mod"], (30, 128, 676, 330)),
             (["decay", "accent", "devil_fish"], (714, 128, 1248, 330)),
             (["waveform", "volume", "accent_hold", "quality"], (30, 358, 1248, 576)))


def devil_fish(p):
    logo(p, "DEVIL FISH MODS  -  OFF: THE STANDARD 303")
    right_column(p)
    row = 238
    p.well(26, 124, 1024, 336)
    p.knob("soft_attack", 100, row, 46, "SOFT ATTACK")
    p.knob("normal_decay", 270, row, 46)
    p.knob("accent_decay", 440, row, 46)
    p.text(355, row - 80, "NORMAL  —  DECAY  —  ACCENT", 18)
    p.knob("filter_tracking", 610, row, 46, "FILTER TRACKING")
    p.knob("overdrive", 780, row, 46, "OVERDRIVE")
    p.knob("filter_fm", 950, row, 46, "FILTER FM")
    y = 492
    for x0, x1 in ((26, 182), (192, 462), (472, 632), (642, 1024)):
        p.well(x0, 354, x1, 578)
    p.knob("slide_time", 100, y, 44, "SLIDE TIME", name_dy=-82)
    p.switch("sweep_speed", 285, y, 3, ["FAST", "NORM", "SLOW"], label_dx=30, label_side="l", name="SWEEP\nSPEED", name_dy=-62)
    p.switch("accent_sweep", 395, y, 3, ["2", "1", "0"], label_dx=28, name="ACCENT\nSWEEP", name_dy=-62)
    p.text(395, y + 64, "1, 0: HI RES", 14, "SemiBold", p.DIM)
    p.switch("muffler", 550, y, 3, ["2", "1", "0"], label_dx=28, name="MUFFLER", name_dy=-62)
    p.header(830, 384, 260, "SUB OSC")
    p.key("sub_osc", 750, y, "ON", w=90)
    p.switch("sub_level", 880, y, 3, ["HIGH", "MID", "LOW"], label_dx=28)
    p.header(1146, 384, 180, "VCO")
    p.switch("vco", 1131, y, 2, ["ON", "OFF"], label_dx=28)
    p.qlinks((["soft_attack", "normal_decay", "accent_decay", "filter_tracking"], (30, 128, 690, 330)),
             (["overdrive", "filter_fm", "devil_fish"], (704, 128, 1248, 330)),
             (["slide_time", "sweep_speed", "accent_sweep", "muffler"], (30, 358, 628, 576)),
             (["sub_osc", "sub_level", "vco"], (646, 358, 1248, 576)))


TABS = [("303", tb303), ("DEVIL FISH", devil_fish)]
