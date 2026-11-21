// Audio › analysis (levels, BS.1770 loudness, spectrum, peaks), the FFT and the tone generator.
#include "media/audio/AudioDsp.h"

#include "media/audio/AudioDspInternal.h"

#include <QRandomGenerator>

#include <climits>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

using namespace AudioDsp::Internal;

namespace AudioDsp {

void fft(std::vector<std::complex<double>> &a, bool inverse)
{
	const size_t n = a.size();
	for (size_t i = 1, j = 0; i < n; ++i) {
		size_t bit = n >> 1;
		for (; j & bit; bit >>= 1) j ^= bit;
		j ^= bit;
		if (i < j) std::swap(a[i], a[j]);
	}
	for (size_t len = 2; len <= n; len <<= 1) {
		const double ang = 2 * kPi / double(len) * (inverse ? 1 : -1);
		const std::complex<double> wl(std::cos(ang), std::sin(ang));
		for (size_t i = 0; i < n; i += len) {
			std::complex<double> w(1);
			for (size_t j = 0; j < len / 2; ++j) {
				const std::complex<double> u = a[i + j], v = a[i + j + len / 2] * w;
				a[i + j] = u + v;
				a[i + j + len / 2] = u - v;
				w *= wl;
			}
		}
	}
	if (inverse) {
		for (auto &x : a) x /= double(n);
	}
}

Buffer generate(Wave wave, double frequency, double amplitude, double seconds, int rate, int channels)
{
	const qint64 n = qint64(qMax(0.0, seconds) * rate);
	Buffer b = make(channels, rate, n);
	double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0; // pink noise (Paul Kellet)
	QRandomGenerator rng(1234);
	for (qint64 i = 0; i < n; ++i) {
		const double t = double(i) / rate;
		const double phase = std::fmod(t * frequency, 1.0);
		double v = 0;
		switch (wave) {
		case Wave::Sine: v = std::sin(2 * kPi * frequency * t); break;
		case Wave::Square: v = phase < 0.5 ? 1 : -1; break;
		case Wave::Triangle: v = 4 * std::fabs(phase - 0.5) - 1; break;
		case Wave::Sawtooth: v = 2 * phase - 1; break;
		case Wave::WhiteNoise: v = rng.generateDouble() * 2 - 1; break;
		case Wave::PinkNoise: {
			const double white = rng.generateDouble() * 2 - 1;
			b0 = 0.99886 * b0 + white * 0.0555179; b1 = 0.99332 * b1 + white * 0.0750759; b2 = 0.96900 * b2 + white * 0.1538520;
			b3 = 0.86650 * b3 + white * 0.3104856; b4 = 0.55000 * b4 + white * 0.5329522; b5 = -0.7616 * b5 - white * 0.0168980;
			v = (b0 + b1 + b2 + b3 + b4 + b5 + b6 + white * 0.5362) * 0.11;
			b6 = white * 0.115926;
			break;
		}
		}
		for (auto &ch : b.channels) ch[size_t(i)] = float(v * amplitude);
	}
	return b;
}

Stats analyze(const Buffer &b, Range r)
{
	r = clamp(b, r);
	Stats s;
	if (r.length() <= 0) return s;
	double peak = 0, sum = 0, dc = 0;
	qint64 count = 0;
	for (const auto &ch : b.channels) {
		for (qint64 i = r.from; i < r.to; ++i) {
			const double v = ch[size_t(i)];
			peak = qMax(peak, std::fabs(v));
			sum += v * v;
			dc += v;
			if (std::fabs(v) >= 0.9999) ++s.clipped;
			++count;
		}
	}
	s.peakDb = gainToDb(peak);
	s.rmsDb = count ? gainToDb(std::sqrt(sum / count)) : -INFINITY;
	s.dcOffset = count ? dc / count : 0;
	// BS.1770: K-weighting (high shelf + high pass), 400 ms blocks with 75 % overlap, gated.
	Buffer k = slice(b, r);
	const Biquad shelf = Biquad::make(EqBand::HighShelf, 1681.97, 3.99984, 0.7072, b.rate);
	const Biquad hp = Biquad::make(EqBand::HighPass, 38.1355, 0, 0.5003, b.rate);
	for (auto &ch : k.channels) {
		shelf.run(ch.data(), qint64(ch.size()));
		hp.run(ch.data(), qint64(ch.size()));
	}
	const qint64 block = qint64(0.4 * b.rate), step = block / 4;
	std::vector<double> blocks;
	for (qint64 start = 0; block > 0 && start + block <= k.frames(); start += step) {
		double z = 0;
		for (const auto &ch : k.channels) {
			double e = 0;
			for (qint64 i = start; i < start + block; ++i) e += double(ch[size_t(i)]) * ch[size_t(i)];
			z += e / block;
		}
		blocks.push_back(z);
	}
	const auto loudness = [](double z) { return z > 0 ? -0.691 + 10 * std::log10(z) : -INFINITY; };
	std::vector<double> gated;
	for (double z : blocks) {
		if (loudness(z) > -70) gated.push_back(z);
	}
	if (!gated.empty()) {
		const double absMean = std::accumulate(gated.begin(), gated.end(), 0.0) / gated.size();
		const double relGate = loudness(absMean) - 10;
		double total = 0;
		int n = 0;
		for (double z : gated) {
			if (loudness(z) > relGate) { total += z; ++n; }
		}
		s.lufs = n ? loudness(total / n) : -INFINITY;
	}
	return s;
}

std::vector<double> spectrum(const Buffer &b, Range r, int fftSize)
{
	r = clamp(b, r);
	const int n = nextPow2(qMax(256, fftSize));
	std::vector<double> mag(size_t(n / 2 + 1), 0.0);
	std::vector<std::complex<double>> buf(static_cast<size_t>(n));
	int frames = 0;
	for (qint64 start = r.from; start + n <= r.to && frames < 2000; start += n / 2) {
		for (const auto &ch : b.channels) {
			for (int i = 0; i < n; ++i) buf[size_t(i)] = ch[size_t(start + i)] * (0.5 - 0.5 * std::cos(2 * kPi * i / n));
			fft(buf, false);
			for (int k = 0; k <= n / 2; ++k) mag[size_t(k)] += std::abs(buf[size_t(k)]);
			++frames;
		}
	}
	for (double &m : mag) {
		m = frames ? 20 * std::log10(qMax(1e-12, m / frames / (n / 4.0))) : -120;
	}
	return mag;
}

std::vector<std::pair<float, float>> peaks(const Buffer &b, int channel, qint64 from, qint64 to, int columns)
{
	std::vector<std::pair<float, float>> out(size_t(qMax(0, columns)), { 0.f, 0.f });
	if (channel < 0 || channel >= b.channelCount() || columns <= 0 || to <= from) return out;
	const auto &ch = b.channels[size_t(channel)];
	const double per = double(to - from) / columns;
	for (int c = 0; c < columns; ++c) {
		const qint64 s = qBound<qint64>(0, from + qint64(c * per), b.frames());
		const qint64 e = qBound<qint64>(s, from + qint64((c + 1) * per) + 1, b.frames());
		float lo = 0, hi = 0;
		// Long spans are sampled, so drawing an hour of sound stays fast.
		const qint64 stride = qMax<qint64>(1, (e - s) / 256);
		for (qint64 i = s; i < e; i += stride) {
			lo = qMin(lo, ch[size_t(i)]);
			hi = qMax(hi, ch[size_t(i)]);
		}
		out[size_t(c)] = { lo, hi };
	}
	return out;
}

} // namespace AudioDsp
