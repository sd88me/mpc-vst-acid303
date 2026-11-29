"""Age for the case: textures the Blender scene lays over the printed plastic (tools/blender/case.py), drawn from a
fixed seed so every run, and both tabs, show the same well-used box.

  grime(scene)  RGBA: yellowed patches, dirt packed into the section steps, seams and edges, rubbed rings round the
                knobs, smudges and specks
  wear(scene)   RGB: R = pale scratches and rubbed edges, G = dark scratches and chips, B = roughness (0.5 = unchanged)
  age_print(ink, scene)  the lettering thinned where hands have been, and pin-holed

Needs numpy and Pillow."""
import math

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

SEED = 303
S = 2                       # texture pixels per screen pixel
AMOUNT = 0.8                # how worn: 0 = new; much above 1 the lettering starts to suffer


def noise(rng, w, h, cell, octaves=4, fall=0.55):
    """Fractal value noise in 0..1; `cell` = the largest feature, texture pixels."""
    out = np.zeros((h, w), np.float32)
    amp = total = 0.0
    amp = 1.0
    for o in range(octaves):
        c = max(1.0, cell / 2 ** o)
        low = rng.random((int(h / c) + 3, int(w / c) + 3), dtype=np.float32)
        im = Image.fromarray((low * 255).astype(np.uint8)).resize((int(low.shape[1] * c) + 1, int(low.shape[0] * c) + 1), Image.BICUBIC)
        out += amp * np.asarray(im, np.float32)[:h, :w] / 255.0
        total += amp
        amp *= fall
    return out / total


def smooth(x, lo, hi):
    t = np.clip((x - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def mask(scene, paint, blur=0.0):
    w, h = scene["size"]
    im = Image.new("L", (w * S, h * S), 0)
    paint(ImageDraw.Draw(im))
    if blur:
        im = im.filter(ImageFilter.GaussianBlur(blur * S))
    return np.asarray(im, np.float32) / 255.0


def lines(scene, width, blur):
    """The places dirt packs into: the section steps, the seams and the case's outer edge."""
    def paint(d):
        for x0, y0, x1, y1, _ in scene["wells"]:
            d.rectangle([(x0 + 2) * S, (y0 + 2) * S, (x1 - 2) * S, (y1 - 2) * S], outline=255, width=int(width * S))
        for y in scene["seams"]:
            d.line([(scene["face"][0] * S, y * S), (scene["face"][2] * S, y * S)], fill=255, width=int(width * 1.4 * S))
        x0, y0, x1, y1 = scene["face"]
        d.rectangle([x0 * S, y0 * S, x1 * S, y1 * S], outline=255, width=int(width * 1.8 * S))
    return mask(scene, paint, blur)


def corners(scene, radius, blur):
    def paint(d):
        for x0, y0, x1, y1, _ in scene["wells"]:
            for x, y in ((x0, y0), (x1, y0), (x0, y1), (x1, y1)):
                d.ellipse([(x - radius) * S, (y - radius) * S, (x + radius) * S, (y + radius) * S], fill=255)
        x0, y0, x1, y1 = scene["face"]
        for x, y in ((x0, y0), (x1, y0), (x0, y1), (x1, y1)):
            d.ellipse([(x - radius * 3) * S, (y - radius * 3) * S, (x + radius * 3) * S, (y + radius * 3) * S], fill=255)
    return mask(scene, paint, blur)


def rings(scene, inner, outer, blur):
    def paint(d):
        for k in scene["knobs"]:
            x, y, r = k["x"], k["y"], k["r"]
            d.ellipse([(x - r - outer) * S, (y - r - outer) * S, (x + r + outer) * S, (y + r + outer) * S], fill=255)
            d.ellipse([(x - r - inner) * S, (y - r - inner) * S, (x + r + inner) * S, (y + r + inner) * S], fill=0)
    return mask(scene, paint, blur)


def handled(scene):
    """Where fingers go: round the knobs, over the switches and keys, along the front edge. 0..1, soft."""
    def paint(d):
        for k in scene["knobs"]:
            x, y, r = k["x"], k["y"], k["r"] + 24
            d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=190)
        for p in scene["switches"] + scene["keys"]:
            x, y = p["x"], p["y"]
            d.ellipse([(x - 62) * S, (y - 48) * S, (x + 62) * S, (y + 56) * S], fill=235)
        x0, _, x1, y1 = scene["face"]
        d.rectangle([x0 * S, (y1 - 26) * S, x1 * S, y1 * S], fill=255)
    return mask(scene, paint, 16)


def over(base_rgb, base_a, colour, alpha):
    """Lay a flat colour with coverage `alpha` over (base_rgb, base_a), straight alpha."""
    a = alpha + base_a * (1 - alpha)
    rgb = (np.array(colour, np.float32) * alpha[..., None] + base_rgb * (base_a * (1 - alpha))[..., None]) / np.maximum(a, 1e-6)[..., None]
    return rgb, a


def grime(scene):
    rng = np.random.default_rng(SEED)
    w, h = scene["size"][0] * S, scene["size"][1] * S
    rgb = np.zeros((h, w, 3), np.float32)
    a = np.zeros((h, w), np.float32)
    big = noise(rng, w, h, 520, 4)
    mid = noise(rng, w, h, 130, 4)
    fine = noise(rng, w, h, 26, 3)
    speckle = noise(rng, w, h, 5, 2)
    x = np.linspace(0, 1, w, dtype=np.float32)[None, :]
    y = np.linspace(0, 1, h, dtype=np.float32)[:, None]
    # UV yellowing: uneven, deeper toward one side and the corners
    edge = np.maximum(np.abs(x - 0.5) * 2, np.abs(y - 0.5) * 2) ** 3
    yellow = smooth(big, 0.38, 0.74) * 0.20 + edge * 0.10 + smooth(x * 0.6 + y * 0.4, 0.45, 1.0) * 0.06
    rgb, a = over(rgb, a, (171, 142, 82), yellow * (0.75 + 0.5 * mid))
    # dirt in the steps, seams and edges, heaviest in the corners
    packed = lines(scene, 4.0, 2.8) * smooth(mid * 0.6 + fine * 0.4, 0.38, 0.74) * 0.66
    packed = np.maximum(packed, lines(scene, 2.0, 1.0) * (0.20 + 0.35 * fine))
    rgb, a = over(rgb, a, (66, 52, 34), np.clip(packed * AMOUNT, 0, 0.85))
    rgb, a = over(rgb, a, (58, 46, 30), corners(scene, 8, 8) * smooth(fine, 0.34, 0.72) * 0.42 * AMOUNT)
    # a ring of dirt where a cloth never reaches, round each knob
    rgb, a = over(rgb, a, (74, 62, 44), rings(scene, -1, 8, 3.5) * smooth(mid, 0.30, 0.70) * 0.30 * AMOUNT)
    # greasy smudges and a few old stains
    smudge = smooth(noise(rng, w, h, 90, 5, 0.65), 0.60, 0.82) * handled(scene)
    rgb, a = over(rgb, a, (96, 82, 58), smudge * 0.24 * AMOUNT)
    stain = np.zeros((h, w), np.float32)
    for _ in range(7):
        cx, cy, r = rng.uniform(0, w), rng.uniform(0, h), rng.uniform(26, 80) * S / 2
        d = np.hypot(np.arange(w)[None, :] - cx, np.arange(h)[:, None] - cy) / r + (fine - 0.5) * 0.9
        stain = np.maximum(stain, (smooth(d, 0.55, 0.98) * (1 - smooth(d, 0.98, 1.12))) * rng.uniform(0.5, 1.0)
                           + (1 - smooth(d, 0.2, 1.0)) * 0.25)
    rgb, a = over(rgb, a, (128, 102, 62), stain * 0.17 * AMOUNT)
    # general soiling and specks
    rgb, a = over(rgb, a, (88, 78, 60), smooth(speckle * 0.5 + fine * 0.5, 0.52, 0.80) * 0.10 * AMOUNT)
    dots = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(dots)
    for _ in range(int(520 * AMOUNT)):
        cx, cy, r = rng.uniform(0, w), rng.uniform(0, h), rng.choice([0.6, 0.8, 1.0, 1.5, 2.4], p=[0.36, 0.3, 0.2, 0.11, 0.03])
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=int(rng.uniform(70, 230)))
    rgb, a = over(rgb, a, (38, 30, 20), np.asarray(dots.filter(ImageFilter.GaussianBlur(0.5)), np.float32) / 255 * 0.75)
    out = np.dstack([rgb, np.clip(a, 0, 1) * 255]).astype(np.uint8)
    return Image.fromarray(out, "RGBA")


def scratch(d, rng, x, y, angle, length, shade, width=1):
    """A slightly wandering scratch that fades out at its ends."""
    steps = max(3, int(length / 7))
    px, py = x, y
    for i in range(steps):
        angle += rng.normal(0, 0.05)
        nx, ny = px + math.cos(angle) * length / steps, py + math.sin(angle) * length / steps
        fade = math.sin(math.pi * (i + 0.5) / steps) ** 0.7
        d.line([(px, py), (nx, ny)], fill=int(shade * fade), width=width)
        px, py = nx, ny


def wear(scene):
    rng = np.random.default_rng(SEED + 1)
    w, h = scene["size"][0] * S, scene["size"][1] * S
    pale = Image.new("L", (w, h), 0)
    dark = Image.new("L", (w, h), 0)
    dp, dd = ImageDraw.Draw(pale), ImageDraw.Draw(dark)
    # hairlines all over, a few long ones, and clusters where something has been dragged
    for _ in range(int(380 * AMOUNT)):
        scratch(dp, rng, rng.uniform(0, w), rng.uniform(0, h), rng.normal(0.15, 1.1), rng.lognormal(3.0, 0.7), rng.uniform(35, 150))
    for _ in range(int(16 * AMOUNT)):
        x, y, ang, ln = rng.uniform(0, w), rng.uniform(0, h), rng.normal(0.1, 0.5), rng.uniform(150, 520)
        scratch(dp, rng, x, y, ang, ln, rng.uniform(110, 210))
        if rng.random() < 0.5:          # a deeper one holds dirt beside its bright edge
            scratch(dd, rng, x, y + 2, ang, ln * 0.8, rng.uniform(90, 160))
    for _ in range(int(11 * AMOUNT)):
        x, y, ang = rng.uniform(0, w), rng.uniform(0, h), rng.uniform(-0.8, 0.8)
        for _ in range(int(rng.uniform(14, 34))):
            scratch(dp, rng, x + rng.normal(0, 38), y + rng.normal(0, 20), ang + rng.normal(0, 0.07), rng.uniform(10, 55),
                    rng.uniform(30, 110))
    for _ in range(int(60 * AMOUNT)):
        scratch(dd, rng, rng.uniform(0, w), rng.uniform(0, h), rng.normal(0, 1.4), rng.uniform(4, 22), rng.uniform(80, 200))
    # the outer edge and the section corners: paint rubbed through to paler plastic, and small chips
    x0, y0, x1, y1 = [v * S for v in scene["face"]]

    def on_edge():
        side = rng.integers(4)
        if side < 2:
            return rng.uniform(x0, x1), (y0 if side == 0 else y1) + rng.normal(0, 3.5)
        return (x0 if side == 2 else x1) + rng.normal(0, 3.5), rng.uniform(y0, y1)

    for _ in range(int(240 * AMOUNT)):
        x, y = on_edge()
        rx, ry = rng.uniform(2, 16), rng.uniform(1, 3.5)
        if x < x0 + 14 or x > x1 - 14:
            rx, ry = ry, rx
        dp.ellipse([x - rx, y - ry, x + rx, y + ry], fill=int(rng.uniform(60, 190)))
    for bx, by in ((x0, y0), (x1, y0), (x0, y1), (x1, y1)):
        for _ in range(int(46 * AMOUNT)):
            x, y = bx + rng.normal(0, 15), by + rng.normal(0, 11)
            r = rng.uniform(1, 5.5)
            (dd if rng.random() < 0.35 else dp).ellipse([x - r, y - r * 0.7, x + r, y + r * 0.7], fill=int(rng.uniform(90, 210)))
    for _ in range(int(34 * AMOUNT)):
        x, y = on_edge()
        pts = [(x + rng.normal(0, 3.5), y + rng.normal(0, 2.5)) for _ in range(5)]
        dd.polygon(pts, fill=int(rng.uniform(120, 230)))
    pale_a = np.asarray(pale.filter(ImageFilter.GaussianBlur(0.55)), np.float32) / 255
    dark_a = np.asarray(dark.filter(ImageFilter.GaussianBlur(0.6)), np.float32) / 255
    pale_a *= 0.55 + 0.9 * noise(rng, w, h, 14, 3)
    for x0, y0, x1, y1 in scene["plates"]:      # fewer scratches show across the title plates' lettering
        pale_a[int(y0 * S):int(y1 * S), int(x0 * S):int(x1 * S)] *= 0.45
    # roughness: handled places polished a little glossy, scuffed and dirty ones dulled
    hands = handled(scene)
    rough = 0.5 - hands * 0.14 * smooth(noise(rng, w, h, 70, 4), 0.25, 0.75) + (noise(rng, w, h, 240, 4) - 0.5) * 0.22 + pale_a * 0.18
    out = np.dstack([np.clip(pale_a, 0, 1), np.clip(dark_a, 0, 1), np.clip(rough, 0, 1)])
    return Image.fromarray((out * 255).astype(np.uint8), "RGB")


def age_print(ink, scene):
    """The lettering, worn: thinner where it is handled and in patches, with pin-holes. Stays readable."""
    rng = np.random.default_rng(SEED + 2)
    tw, th = ink.size
    w, h = scene["size"][0] * S, scene["size"][1] * S
    patch = smooth(noise(rng, w, h, 110, 5, 0.62), 0.52, 0.80)
    grain = noise(rng, w, h, 6, 3)
    rubbed = patch * (0.10 + 0.20 * handled(scene)) + smooth(grain, 0.68, 0.86) * 0.32 + (grain - 0.5) * 0.08
    keep = np.clip(1 - rubbed * AMOUNT, 0.68, 1.0)
    for x0, y0, x1, y1 in scene["plates"]:      # the black title plates wear far less than the fine lettering
        box = (slice(int(y0 * S), int(y1 * S)), slice(int(x0 * S), int(x1 * S)))
        keep[box] = 1 - (1 - keep[box]) * 0.30
    keep = Image.fromarray((keep * 255).astype(np.uint8)).resize((tw, th), Image.BICUBIC)
    out = ink.copy()
    out.putalpha(ImageChops.multiply(ink.getchannel("A"), keep))
    return out
