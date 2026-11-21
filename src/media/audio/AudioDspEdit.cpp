// Audio › edits: ranges, cut, insert, mix, silence, channels and sample rates.
#include "media/audio/AudioDsp.h"

#include "media/audio/AudioDspInternal.h"

#include <climits>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

using namespace AudioDsp::Internal;

namespace AudioDsp {

Range clamp(const Buffer &b, Range r)
{
	r.from = qBound<qint64>(0, r.from, b.frames());
	r.to = qBound<qint64>(r.from, r.to, b.frames());
	return r;
}

Buffer slice(const Buffer &b, Range r)
{
	r = clamp(b, r);
	Buffer out;
	out.rate = b.rate;
	for (const auto &ch : b.channels) {
		out.channels.emplace_back(ch.begin() + r.from, ch.begin() + r.to);
	}
	return out;
}

void remove(Buffer &b, Range r)
{
	r = clamp(b, r);
	for (auto &ch : b.channels) {
		ch.erase(ch.begin() + r.from, ch.begin() + r.to);
	}
}

Buffer convert(const Buffer &b, int channels, int rate)
{
	Buffer out = b;
	if (out.rate != rate && rate > 0) {
		resample(out, rate);
	}
	if (out.channelCount() != channels && channels > 0) {
		Buffer c = make(channels, out.rate, out.frames());
		for (int k = 0; k < channels; ++k) {
			if (out.channelCount() == 1) {
				c.channels[size_t(k)] = out.channels[0];
			} else if (channels == 1) {
				for (qint64 f = 0; f < out.frames(); ++f) {
					double s = 0;
					for (const auto &ch : out.channels) s += ch[size_t(f)];
					c.channels[0][size_t(f)] = float(s / out.channelCount());
				}
			} else {
				c.channels[size_t(k)] = out.channels[size_t(qMin(k, out.channelCount() - 1))];
			}
		}
		out = c;
	}
	return out;
}

void insert(Buffer &b, qint64 at, const Buffer &other)
{
	const Buffer o = b.isEmpty() && b.channels.empty() ? other : convert(other, b.channelCount(), b.rate);
	if (b.channels.empty()) {
		b = o;
		return;
	}
	at = qBound<qint64>(0, at, b.frames());
	for (int c = 0; c < b.channelCount(); ++c) {
		auto &ch = b.channels[size_t(c)];
		ch.insert(ch.begin() + at, o.channels[size_t(c)].begin(), o.channels[size_t(c)].end());
	}
}

void mixIn(Buffer &b, qint64 at, const Buffer &other, double gainValue)
{
	const Buffer o = convert(other, b.channelCount(), b.rate);
	at = qMax<qint64>(0, at);
	if (at + o.frames() > b.frames()) {
		insertSilence(b, b.frames(), at + o.frames() - b.frames());
	}
	for (int c = 0; c < b.channelCount(); ++c) {
		for (qint64 f = 0; f < o.frames(); ++f) {
			b.channels[size_t(c)][size_t(at + f)] += float(o.channels[size_t(c)][size_t(f)] * gainValue);
		}
	}
}

void silence(Buffer &b, Range r)
{
	r = clamp(b, r);
	for (auto &ch : b.channels) {
		std::fill(ch.begin() + r.from, ch.begin() + r.to, 0.f);
	}
}

void insertSilence(Buffer &b, qint64 at, qint64 frames)
{
	at = qBound<qint64>(0, at, b.frames());
	for (auto &ch : b.channels) {
		ch.insert(ch.begin() + at, size_t(qMax<qint64>(0, frames)), 0.f);
	}
}

void toMono(Buffer &b)
{
	b = convert(b, 1, b.rate);
}

void swapChannels(Buffer &b)
{
	if (b.channelCount() >= 2) std::swap(b.channels[0], b.channels[1]);
}

void resample(Buffer &b, int newRate)
{
	if (newRate <= 0 || newRate == b.rate || b.isEmpty()) {
		b.rate = newRate > 0 ? newRate : b.rate;
		return;
	}
	// Windowed sinc (32 taps a side, Blackman), low-passed when going down.
	const double ratio = double(newRate) / b.rate;
	const double cutoff = qMin(1.0, ratio);
	const int taps = 32;
	const qint64 outLen = qint64(std::llround(b.frames() * ratio));
	for (auto &ch : b.channels) {
		std::vector<float> out(static_cast<size_t>(outLen));
		const qint64 n = qint64(ch.size());
		for (qint64 i = 0; i < outLen; ++i) {
			const double center = i / ratio;
			const qint64 c = qint64(std::floor(center));
			double sum = 0, wsum = 0;
			for (qint64 k = c - taps + 1; k <= c + taps; ++k) {
				const double x = (center - k) * cutoff;
				const double sinc = std::fabs(x) < 1e-9 ? 1.0 : std::sin(kPi * x) / (kPi * x);
				const double t = (k - center) / taps;
				if (std::fabs(t) > 1) continue;
				const double w = 0.42 + 0.5 * std::cos(kPi * t) + 0.08 * std::cos(2 * kPi * t);
				const double coef = sinc * w;
				const float s = k < 0 ? 0.f : k >= n ? 0.f : ch[size_t(k)];
				sum += s * coef;
				wsum += coef;
			}
			out[size_t(i)] = float(wsum != 0 ? sum / wsum : 0);
		}
		ch = std::move(out);
	}
	b.rate = newRate;
}

} // namespace AudioDsp
