#!/usr/bin/env python3
"""Compare the port's renders with the released 1.0.2 binary's (tests/compare_release.sh). Needs numpy.

1.0.2 rendered 16-bit samples (x 32767, rounded; read back / 32768) and the port renders float, so the port's
output is put through the same rounding first; otherwise the comparison measures that rounding on quiet frames.

Per sequence: the level of the difference signal against the released render, and the spectral measure of
tools/voicetest (sixth-octave bands over 1024-sample frames, within 60 dB of the loudest): mean and worst frame, in dB.
A difference of up to 0.1 dB mean passes. back_to_back is expected to differ (2.x gives those notes their attack)."""
import sys

import numpy as np

SEQUENCES = ["default", "square_res", "hq", "eco", "devil_fish", "sweep", "back_to_back"]


def bands(x):
    n, hop = 1024, 512
    frames = np.stack([x[p:p + n] for p in range(0, len(x) - n + 1, hop)]) * np.hanning(n)
    power = np.abs(np.fft.rfft(frames, axis=1)) ** 2
    freq = np.arange(n // 2 + 1) * 44100 / n
    edges = 40 * 2 ** (np.arange(49) / 6)
    grouped = np.stack([power[:, (freq >= lo) & (freq < hi)].sum(axis=1) for lo, hi in zip(edges[:-1], edges[1:])], axis=1)
    return grouped, power.sum(axis=1)


def main(released, port):
    bad = 0
    for name in SEQUENCES:
        a = np.fromfile("%s/%s.f32" % (released, name), np.float32).astype(float)
        b = np.fromfile("%s/%s.f32" % (port, name), np.float32).astype(float)
        b = np.round(np.clip(b, -1, 1) * 32767) / 32768
        diff = 10 * np.log10(np.mean((a - b) ** 2) / np.mean(a ** 2) + 1e-30)
        ga, ea = bands(a)
        gb, _ = bands(b)
        loud = ea >= ea.max() * 1e-6
        d = 10 * np.log10((ga[loud] + 1e-12) / (gb[loud] + 1e-12))
        lsd = np.sqrt((ga[loud] / ga[loud].sum(axis=1, keepdims=True) * d * d).sum(axis=1))
        verdict = "differs as expected" if name == "back_to_back" else "ok" if lsd.mean() <= 0.1 else "FAIL"
        bad += verdict == "FAIL"
        print("  %-13s level %6.1f dBFS rms, difference %6.1f dB under it; spectrum mean %.3f dB, worst frame %.3f  %s"
              % (name, 10 * np.log10(np.mean(a ** 2)), -diff, lsd.mean(), lsd.max(), verdict))
    return bad


if __name__ == "__main__":
    sys.exit(1 if main(sys.argv[1], sys.argv[2]) else 0)
