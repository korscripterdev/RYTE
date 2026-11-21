// Audio › spectral noise reduction from a noise print.
#include "media/audio/AudioDsp.h"

#include "media/audio/AudioDspInternal.h"

#include <climits>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

using namespace AudioDsp::Internal;

namespace AudioDsp {

NoiseProfile captureNoise(const Buffer &b, Range r, int fftSize)
{
	r = clamp(b, r);
	NoiseProfile p;
	p.fftSize = nextPow2(qMax(256, fftSize));
	const int n = p.fftSize;
	if (r.length() < n) {
		return p;
	}
	p.magnitude.assign(size_t(n / 2 + 1), 0.0);
	int frames = 0;
	std::vector<std::complex<double>> buf(static_cast<size_t>(n));
	for (qint64 start = r.from; start + n <= r.to; start += n / 2) {
		for (const auto &ch : b.channels) {
			for (int i = 0; i < n; ++i) buf[size_t(i)] = ch[size_t(start + i)] * (0.5 - 0.5 * std::cos(2 * kPi * i / n));
			fft(buf, false);
			for (int k = 0; k <= n / 2; ++k) p.magnitude[size_t(k)] += std::abs(buf[size_t(k)]);
			++frames;
		}
	}
	for (double &m : p.magnitude) m /= qMax(1, frames);
	return p;
}

void reduceNoise(Buffer &b, Range r, const NoiseProfile &profile, double reductionDb, double sensitivity)
{
	r = clamp(b, r);
	if (!profile.isValid()) return;
	const int n = profile.fftSize, hop = n / 4;
	const double floorGain = dbToGain(-qAbs(reductionDb));
	std::vector<double> window(static_cast<size_t>(n));
	for (int i = 0; i < n; ++i) window[size_t(i)] = 0.5 - 0.5 * std::cos(2 * kPi * i / n);
	const qint64 len = r.length();
	for (auto &ch : b.channels) {
		std::vector<double> out(size_t(len + n), 0.0), norm(size_t(len + n), 0.0);
		std::vector<double> smooth(size_t(n / 2 + 1), 1.0);
		std::vector<std::complex<double>> buf(static_cast<size_t>(n));
		for (qint64 start = -n; start < len; start += hop) {
			for (int i = 0; i < n; ++i) {
				const qint64 at = start + i;
				buf[size_t(i)] = (at >= 0 && at < len ? ch[size_t(r.from + at)] : 0.f) * window[size_t(i)];
			}
			fft(buf, false);
			for (int k = 0; k <= n / 2; ++k) {
				const double mag = std::abs(buf[size_t(k)]);
				const double noise = profile.magnitude[size_t(k)] * sensitivity;
				// Spectral gating with smoothing over time, so the result does not warble.
				double g = mag > noise ? 1.0 - floorGainComplement(noise, mag) : floorGain;
				g = qBound(floorGain, g, 1.0);
				smooth[size_t(k)] = 0.6 * smooth[size_t(k)] + 0.4 * g;
				buf[size_t(k)] *= smooth[size_t(k)];
				if (k > 0 && k < n / 2) buf[size_t(n - k)] = std::conj(buf[size_t(k)]);
			}
			fft(buf, true);
			for (int i = 0; i < n; ++i) {
				const qint64 at = start + i;
				if (at < 0 || at >= len) continue;
				out[size_t(at)] += buf[size_t(i)].real() * window[size_t(i)];
				norm[size_t(at)] += window[size_t(i)] * window[size_t(i)];
			}
		}
		for (qint64 i = 0; i < len; ++i) ch[size_t(r.from + i)] = float(norm[size_t(i)] > 1e-9 ? out[size_t(i)] / norm[size_t(i)] : 0.0);
	}
}

} // namespace AudioDsp
