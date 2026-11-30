#pragma once

// A distortion pedal on the 303's output, ahead of its VOLUME as far as the sound goes (see step()), modelled stage by stage on the Boss DS-1's long-published circuit:
//
//   input (the 303's line level brought down to a guitar's, and further down or up by DIST) -> one-transistor booster (about +35 dB, lopsided clipping) -> op-amp gain stage
//   (1 + DIST x 100k / 4.7k, which only lifts what is above 72 Hz, and rolls off above 16 kHz at full) -> 2.2k into two
//   anti-parallel 1N4148s to ground with 10 nF across them -> TONE: a low-pass (6.8k, 100 nF) and a high-pass (22 nF,
//   6.8k) with the 20k pot between them, its wiper loaded by the 100k LEVEL pot -> output coupling.
//
// It runs at the voice's internal rate (2x or 4x the host's), ahead of the voice's own decimator, so what the clippers
// add above the audio band is filtered out with the rest. The diode node is solved by backward Euler through a table of
// the (monotonic) node equation, the tone network by the trapezoidal rule. Off, it is not run at all.

#include <algorithm>
#include <cmath>
#include <vector>

namespace tb303 {

class Distortion {
public:
	// Not on the audio thread: builds the diode table for this rate.
	void prepare(double rate)
	{
		m_h = 1 / rate;
		aIn = pole(7.0);
		aBoost = pole(33.0);
		aCouple = pole(7.0);
		aGain = pole(1 / (2 * kPi * 4.7e3 * 0.47e-6)); // R13, C8: 72 Hz
		aOut = pole(7.0);
		aSmooth = 1 - std::exp(-m_h / 0.01);
		m_mixStep = m_h / 0.005;
		// the diode node: v (1 + a) + b sinh(v / s) = v0 + a u, tabulated as v over the right-hand side
		m_a = m_h / (kR * kC);
		const double b = m_h / kC * 2 * kIs;
		m_table.assign(kTable + 1, 0.0);
		for (int i = 0; i <= kTable; ++i) {
			const double rhs = -kSpan + 2 * kSpan * i / kTable;
			double lo = -1.5, hi = 1.5;
			for (int k = 0; k < 52; ++k) {
				const double v = 0.5 * (lo + hi);
				(v * (1 + m_a) + b * std::sinh(v / kS) > rhs ? hi : lo) = v;
			}
			m_table[size_t(i)] = 0.5 * (lo + hi);
		}
		reset();
	}

	void reset()
	{
		lpIn = lpBoost = lpCouple = lpGain = lpFb = lpOut = 0;
		vNode = 0;
		i12 = i11 = 0;
		m_drive = m_driveTo;
		m_tone = m_toneTo;
		m_level = m_levelTo;
		m_mix = m_on ? 1.0 : 0.0;
		m_count = 0;
		setTone();
		setDrive();
	}

	// Knobs as pot rotations, 0 to 1. Between render calls.
	void set(bool on, double drive, double tone, double level)
	{
		const bool wasIdle = !active();
		m_on = on;
		m_driveTo = std::clamp(drive, 0.0, 1.0);
		m_toneTo = std::clamp(tone, 0.0, 1.0);
		m_levelTo = std::clamp(level, 0.0, 1.0);
		if (wasIdle && on) { // start from rest, with the knobs where they are, and fade in
			reset();
			m_mix = 0;
		}
	}

	bool active() const { return m_on || m_mix > 0; }

	// One sample at the internal rate: volts at the 303's output in, volts out. master: how loud the 303's VOLUME is set,
	// relative to the level the pedal is meant to be fed (VOLUME 7). The pedal takes the signal without it and gets it
	// back after, so VOLUME turns the whole sound up and down without changing the distortion.
	double step(double in, double master = 1)
	{
		if ((++m_count & 31) == 0)
			follow();
		m_level += aSmooth * (m_levelTo - m_level);

		const double fed = in / std::max(master, 1e-6);
		double x = m_trim * (fed - (lpIn += aIn * (fed - lpIn)));
		// booster: high-passed, then clipped sooner upward than downward
		x -= (lpBoost += aBoost * (x - lpBoost));
		x *= kBoost;
		x = x >= 0 ? softClip(x, 3.2) : softClip(x, 4.2);
		x -= (lpCouple += aCouple * (x - lpCouple));
		// op-amp: unity, plus the DIST gain on what passes R13 and C8, up to its rails
		const double hp = x - (lpGain += aGain * (x - lpGain));
		lpFb += m_aFb * (m_gain * hp - lpFb);
		const double u = std::clamp(x + lpFb, -3.8, 3.8);
		vNode = diode(vNode + m_a * u);
		// TONE: nodes A (low-pass) and B (high-pass) and the wiper W
		const double bA = vNode / kR16 + i12, bB = m_g11 * vNode - i11;
		const double A = m_inv[0] * bA + m_inv[1] * bB;
		const double B = m_inv[2] * bA + m_inv[3] * bB;
		const double W = m_inv[4] * bA + m_inv[5] * bB;
		i12 = 2 * m_g12 * A - i12;
		i11 = 2 * m_g11 * (vNode - B) - i11;
		double y = W - (lpOut += aOut * (W - lpOut));
		y *= m_level * kMakeUp * m_comp;

		if (m_on)
			m_mix = std::min(1.0, m_mix + m_mixStep);
		else
			m_mix = std::max(0.0, m_mix - m_mixStep);
		return in + m_mix * (y * master - in);
	}

private:
	static constexpr double kPi = 3.14159265358979323846;
	static constexpr double kInput = 0.04;                    // line to guitar level, DIST at the middle
	static constexpr double kDriveLoDb = -18, kDriveHiDb = 11.3; // the input at DIST 0 and 10, against the middle
	static constexpr double kBoost = 56;                      // +35 dB
	static constexpr double kR = 2.2e3, kC = 10e-9;           // R14, C10
	static constexpr double kIs = 2.52e-9, kS = 1.752 * 0.025693; // 1N4148: saturation current, n Vt
	static constexpr double kR16 = 6.8e3, kR17 = 6.8e3, kPot = 20e3, kLoad = 100e3, kC11 = 22e-9, kC12 = 100e-9;
	static constexpr double kMakeUp = 1.0;                    // LEVEL at the middle: about as loud as the pedal off
	static constexpr int kTable = 4096;
	static constexpr double kSpan = 4.5;

	// rational tanh (Pade), exact at 0 in value and slope, meeting +/-1 at |x| = 3
	static double softClip(double x, double limit)
	{
		const double t = std::clamp(x / limit, -3.0, 3.0), t2 = t * t;
		return limit * t * (27 + t2) / (27 + 9 * t2);
	}

	double pole(double hz) const { return 1 - std::exp(-2 * kPi * hz * m_h); }

	double diode(double rhs) const
	{
		const double at = std::clamp((rhs + kSpan) * (kTable / (2 * kSpan)), 0.0, kTable - 1e-6);
		const int i = int(at);
		return m_table[size_t(i)] + (at - i) * (m_table[size_t(i) + 1] - m_table[size_t(i)]);
	}

	void follow() // DIST and TONE, every 32 samples
	{
		const double k = std::min(1.0, 32 * aSmooth);
		if (m_drive != m_driveTo) {
			m_drive += k * (m_driveTo - m_drive);
			if (std::fabs(m_drive - m_driveTo) < 1e-4)
				m_drive = m_driveTo;
			setDrive();
		}
		if (m_tone != m_toneTo) {
			m_tone += k * (m_toneTo - m_tone);
			if (std::fabs(m_tone - m_toneTo) < 1e-4)
				m_tone = m_toneTo;
			setTone();
		}
	}

	void setDrive()
	{
		// DIST also sets how hard the pedal is fed (kDriveLoDb below the middle, kDriveHiDb above it), so it runs from
		// clean to further than the pedal's own pot goes.
		const double k = 2 * m_drive - 1;
		m_trim = kInput * std::pow(10.0, (k < 0 ? -k * kDriveLoDb : k * kDriveHiDb) / 20);
		// and the output makes up for it, so that DIST changes the sound far more than the loudness: dB at DIST 0, 1.25,
		// 2.5 ... 10, measured on a 303 line: about -1 dB against the clean sound at 0, level at 5, +2 dB at 10.
		static constexpr double kComp[9] = {25.85, 12.43, 6.32, 2.42, 0, -0.93, -1.64, -2.07, -2.19};
		const double at = std::min(m_drive * 8, 7.999);
		const int i = int(at);
		m_comp = std::pow(10.0, (kComp[i] + (at - i) * (kComp[i + 1] - kComp[i])) / 20);
		const double rf = std::max(100e3 * m_drive, 100.0);
		m_gain = rf / 4.7e3;
		m_aFb = pole(1 / (2 * kPi * rf * 100e-12)); // C7 across the feedback resistance
	}

	// The 3x3 node equations, of which only the columns for the two driven nodes (A, B) are needed.
	void setTone()
	{
		m_g12 = 2 * kC12 / m_h;
		m_g11 = 2 * kC11 / m_h;
		const double gaw = 1 / std::max(kPot * m_tone, 100.0), gwb = 1 / std::max(kPot * (1 - m_tone), 100.0);
		const double m00 = 1 / kR16 + gaw + m_g12, m11 = 1 / kR17 + gwb + m_g11, m22 = gaw + gwb + 1 / kLoad;
		const double m02 = -gaw, m12 = -gwb;
		// symmetric, with m01 = 0
		const double c00 = m11 * m22 - m12 * m12, c01 = m12 * m02, c02 = -m11 * m02;
		const double c11 = m00 * m22 - m02 * m02, c12 = -m00 * m12;
		const double det = m00 * c00 + m02 * c02;
		m_inv[0] = c00 / det;
		m_inv[1] = c01 / det;
		m_inv[2] = c01 / det;
		m_inv[3] = c11 / det;
		m_inv[4] = c02 / det;
		m_inv[5] = c12 / det;
	}

	std::vector<double> m_table;
	double m_h = 1 / 176400.0, m_a = 0;
	double aIn = 0, aBoost = 0, aCouple = 0, aGain = 0, aOut = 0, aSmooth = 0, m_aFb = 1;
	double lpIn = 0, lpBoost = 0, lpCouple = 0, lpGain = 0, lpFb = 0, lpOut = 0;
	double m_trim = 0.04, m_comp = 1, vNode = 0, i12 = 0, i11 = 0, m_g12 = 0, m_g11 = 0, m_gain = 0;
	double m_inv[6] = {};
	double m_drive = 0.5, m_tone = 0.5, m_level = 0.5, m_driveTo = 0.5, m_toneTo = 0.5, m_levelTo = 0.5;
	double m_mix = 0, m_mixStep = 0;
	unsigned m_count = 0;
	bool m_on = false;
};

} // namespace tb303
