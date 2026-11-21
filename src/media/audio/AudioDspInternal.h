#pragma once

// AudioDsp's helpers shared by its files: decibels, the biquad filter, interpolation, FFT sizes.
#include "media/audio/AudioDsp.h"

#include <QRandomGenerator>
#include <QtEndian>

#include <climits>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

namespace AudioDsp::Internal {

constexpr double kPi = 3.14159265358979323846;

inline double dbToGain(double db)
{
	return std::pow(10.0, db / 20.0);
}

inline double gainToDb(double g)
{
	return g > 0 ? 20.0 * std::log10(g) : -INFINITY;
}

// RBJ audio-EQ-cookbook biquad, direct form I, one state per channel.
struct Biquad {
	double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
	static Biquad make(EqBand::Type type, double f, double gainDb, double q, int rate)
	{
		Biquad bq;
		const double A = std::pow(10.0, gainDb / 40.0);
		const double w0 = 2 * kPi * qBound(1.0, f, rate * 0.499) / rate;
		const double cw = std::cos(w0), sw = std::sin(w0);
		const double alpha = sw / (2 * qMax(0.05, q));
		double b0, b1, b2, a0, a1, a2;
		switch (type) {
		case EqBand::LowPass:
			b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
			break;
		case EqBand::HighPass:
			b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
			break;
		case EqBand::Notch:
			b0 = 1; b1 = -2 * cw; b2 = 1; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
			break;
		case EqBand::LowShelf: {
			const double s = 2 * std::sqrt(A) * alpha;
			b0 = A * ((A + 1) - (A - 1) * cw + s); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - s);
			a0 = (A + 1) + (A - 1) * cw + s; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - s;
			break;
		}
		case EqBand::HighShelf: {
			const double s = 2 * std::sqrt(A) * alpha;
			b0 = A * ((A + 1) + (A - 1) * cw + s); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - s);
			a0 = (A + 1) - (A - 1) * cw + s; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - s;
			break;
		}
		case EqBand::Peak:
		default:
			b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A; a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A;
			break;
		}
		bq.b0 = b0 / a0; bq.b1 = b1 / a0; bq.b2 = b2 / a0; bq.a1 = a1 / a0; bq.a2 = a2 / a0;
		return bq;
	}
	void run(float *x, qint64 n) const
	{
		double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
		for (qint64 i = 0; i < n; ++i) {
			const double in = x[i];
			const double y = b0 * in + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
			x2 = x1; x1 = in; y2 = y1; y1 = y;
			x[i] = float(y);
		}
	}
	double response(double f, int rate) const
	{
		const std::complex<double> z = std::polar(1.0, -2 * kPi * f / rate);
		const std::complex<double> num = b0 + b1 * z + b2 * z * z;
		const std::complex<double> den = 1.0 + a1 * z + a2 * z * z;
		return 20 * std::log10(std::abs(num / den));
	}
};

// Cubic (Catmull-Rom) sample at a fractional position.
inline float cubicAt(const std::vector<float> &s, double pos)
{
	const qint64 i = qint64(std::floor(pos));
	const double t = pos - i;
	const auto at = [&](qint64 k) { return k < 0 ? s.front() : k >= qint64(s.size()) ? s.back() : s[size_t(k)]; };
	const double p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
	return float(p1 + 0.5 * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0))));
}

// How much of a bin is noise, as a fraction to take away (Wiener-like: noise² / signal²).
inline double floorGainComplement(double noise, double mag)
{
	return mag > 0 ? qMin(1.0, (noise * noise) / (mag * mag)) : 1.0;
}

inline int nextPow2(int n)
{
	int p = 1;
	while (p < n) p <<= 1;
	return p;
}

} // namespace AudioDsp::Internal
