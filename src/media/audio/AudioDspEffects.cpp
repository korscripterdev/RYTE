// Audio › effects: gain, normalize, fades, speed, time stretch, pitch, EQ, dynamics, reverb, echo, pan.
#include "media/audio/AudioDsp.h"

#include "media/audio/AudioDspInternal.h"

#include <climits>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

using namespace AudioDsp::Internal;

namespace AudioDsp {

void gain(Buffer &b, Range r, double dB)
{
	r = clamp(b, r);
	const float g = float(dbToGain(dB));
	for (auto &ch : b.channels) {
		for (qint64 i = r.from; i < r.to; ++i) ch[size_t(i)] *= g;
	}
}

double normalize(Buffer &b, Range r, double targetDb, bool rms)
{
	r = clamp(b, r);
	double level = 0;
	if (rms) {
		double sum = 0;
		qint64 n = 0;
		for (const auto &ch : b.channels) {
			for (qint64 i = r.from; i < r.to; ++i) { sum += double(ch[size_t(i)]) * ch[size_t(i)]; ++n; }
		}
		level = n ? std::sqrt(sum / n) : 0;
	} else {
		for (const auto &ch : b.channels) {
			for (qint64 i = r.from; i < r.to; ++i) level = qMax(level, double(std::fabs(ch[size_t(i)])));
		}
	}
	if (level <= 0) {
		return 0;
	}
	const double db = targetDb - gainToDb(level);
	gain(b, r, db);
	return db;
}

void fade(Buffer &b, Range r, bool in, Curve curve)
{
	r = clamp(b, r);
	const qint64 n = r.length();
	if (n <= 0) return;
	for (qint64 i = 0; i < n; ++i) {
		double t = double(i) / qMax<qint64>(1, n - 1);
		if (!in) t = 1 - t;
		double g;
		switch (curve) {
		case Curve::Logarithmic: g = std::log10(1 + 9 * t); break;
		case Curve::Exponential: g = (std::pow(10.0, t) - 1) / 9; break;
		case Curve::SCurve: g = 0.5 - 0.5 * std::cos(kPi * t); break;
		default: g = t;
		}
		for (auto &ch : b.channels) ch[size_t(r.from + i)] *= float(g);
	}
}

void reverse(Buffer &b, Range r)
{
	r = clamp(b, r);
	for (auto &ch : b.channels) std::reverse(ch.begin() + r.from, ch.begin() + r.to);
}

void invert(Buffer &b, Range r)
{
	r = clamp(b, r);
	for (auto &ch : b.channels)
		for (qint64 i = r.from; i < r.to; ++i) ch[size_t(i)] = -ch[size_t(i)];
}

void removeDc(Buffer &b, Range r)
{
	r = clamp(b, r);
	if (r.length() <= 0) return;
	for (auto &ch : b.channels) {
		const double mean = std::accumulate(ch.begin() + r.from, ch.begin() + r.to, 0.0) / r.length();
		for (qint64 i = r.from; i < r.to; ++i) ch[size_t(i)] -= float(mean);
	}
}

void changeSpeed(Buffer &b, Range r, double factor)
{
	r = clamp(b, r);
	if (factor <= 0 || r.length() < 2) return;
	const qint64 outLen = qMax<qint64>(1, qint64(std::llround(r.length() / factor)));
	for (auto &ch : b.channels) {
		const std::vector<float> src(ch.begin() + r.from, ch.begin() + r.to);
		std::vector<float> out(static_cast<size_t>(outLen));
		for (qint64 i = 0; i < outLen; ++i) out[size_t(i)] = cubicAt(src, i * factor);
		ch.erase(ch.begin() + r.from, ch.begin() + r.to);
		ch.insert(ch.begin() + r.from, out.begin(), out.end());
	}
}

void timeStretch(Buffer &b, Range r, double factor)
{
	r = clamp(b, r);
	if (factor <= 0 || r.length() < 4096) {
		changeSpeed(b, r, 1 / factor); // too short to stretch: speed it instead
		return;
	}
	// WSOLA: windows of ~40 ms, the next one chosen near its ideal place where it fits the output best.
	const int win = nextPow2(qMax(512, b.rate / 25));
	const int hop = win / 4;
	const int tolerance = win / 8;
	const qint64 len = r.length();
	const qint64 outLen = qint64(std::llround(len * factor));
	std::vector<double> window(static_cast<size_t>(win));
	for (int i = 0; i < win; ++i) window[size_t(i)] = 0.5 - 0.5 * std::cos(2 * kPi * i / win);
	// A mono mix finds the offsets; every channel then uses the same ones.
	std::vector<float> mono(size_t(len), 0.f);
	for (const auto &ch : b.channels)
		for (qint64 i = 0; i < len; ++i) mono[size_t(i)] += ch[size_t(r.from + i)] / b.channelCount();
	std::vector<qint64> offsets;
	qint64 prev = 0;
	for (qint64 outPos = 0; outPos < outLen; outPos += hop) {
		const qint64 ideal = qint64(outPos / factor);
		qint64 best = ideal;
		if (!offsets.empty()) {
			// The natural continuation of the previous window is prev + hop; find what matches it.
			double bestScore = -INFINITY;
			const qint64 target = prev + hop;
			for (qint64 k = qMax<qint64>(0, ideal - tolerance); k <= qMin<qint64>(len - win, ideal + tolerance); k += 4) {
				double s = 0;
				for (int i = 0; i < win; i += 8) {
					const qint64 a = target + i, c = k + i;
					if (a >= len || c >= len) break;
					s += double(mono[size_t(a)]) * mono[size_t(c)];
				}
				if (s > bestScore) {
					bestScore = s;
					best = k;
				}
			}
		}
		best = qBound<qint64>(0, best, qMax<qint64>(0, len - win));
		offsets.push_back(best);
		prev = best;
	}
	for (auto &ch : b.channels) {
		std::vector<double> out(size_t(outLen + win), 0.0), norm(size_t(outLen + win), 0.0);
		for (size_t k = 0; k < offsets.size(); ++k) {
			const qint64 outPos = qint64(k) * hop;
			for (int i = 0; i < win; ++i) {
				const qint64 src = offsets[k] + i;
				if (src >= len) break;
				out[size_t(outPos + i)] += ch[size_t(r.from + src)] * window[size_t(i)];
				norm[size_t(outPos + i)] += window[size_t(i)];
			}
		}
		std::vector<float> result(static_cast<size_t>(outLen));
		for (qint64 i = 0; i < outLen; ++i) result[size_t(i)] = float(norm[size_t(i)] > 1e-6 ? out[size_t(i)] / norm[size_t(i)] : 0.0);
		ch.erase(ch.begin() + r.from, ch.begin() + r.to);
		ch.insert(ch.begin() + r.from, result.begin(), result.end());
	}
}

void pitchShift(Buffer &b, Range r, double semitones)
{
	r = clamp(b, r);
	const double ratio = std::pow(2.0, semitones / 12.0);
	const qint64 len = r.length();
	timeStretch(b, r, ratio);
	changeSpeed(b, Range { r.from, r.from + qint64(std::llround(len * ratio)) }, ratio);
}

void equalize(Buffer &b, Range r, const QList<EqBand> &bands)
{
	r = clamp(b, r);
	for (const EqBand &band : bands) {
		const Biquad bq = Biquad::make(band.type, band.frequency, band.gainDb, band.q, b.rate);
		for (auto &ch : b.channels) bq.run(ch.data() + r.from, r.length());
	}
}

double eqResponse(const QList<EqBand> &bands, double frequency, int rate)
{
	double db = 0;
	for (const EqBand &band : bands) db += Biquad::make(band.type, band.frequency, band.gainDb, band.q, rate).response(frequency, rate);
	return db;
}

void compress(Buffer &b, Range r, const Dynamics &d)
{
	r = clamp(b, r);
	const double att = std::exp(-1.0 / (qMax(0.01, d.attackMs) * 0.001 * b.rate));
	const double rel = std::exp(-1.0 / (qMax(0.01, d.releaseMs) * 0.001 * b.rate));
	const double makeup = dbToGain(d.makeupDb);
	double envDb = -120;
	for (qint64 i = r.from; i < r.to; ++i) {
		double peak = 0;
		for (const auto &ch : b.channels) peak = qMax(peak, double(std::fabs(ch[size_t(i)])));
		const double inDb = peak > 1e-9 ? gainToDb(peak) : -120;
		envDb = inDb > envDb ? att * envDb + (1 - att) * inDb : rel * envDb + (1 - rel) * inDb;
		// Gain computer with a soft knee.
		const double over = envDb - d.thresholdDb;
		double reduction = 0;
		if (2 * over < -d.kneeDb) {
			reduction = 0;
		} else if (2 * std::fabs(over) <= d.kneeDb && d.kneeDb > 0) {
			reduction = (1 / qMax(1.0, d.ratio) - 1) * (over + d.kneeDb / 2) * (over + d.kneeDb / 2) / (2 * d.kneeDb);
		} else {
			reduction = (1 / qMax(1.0, d.ratio) - 1) * over;
		}
		const float g = float(dbToGain(reduction) * makeup);
		for (auto &ch : b.channels) ch[size_t(i)] *= g;
	}
}

void limit(Buffer &b, Range r, double ceilingDb, double releaseMs)
{
	r = clamp(b, r);
	const double ceiling = dbToGain(ceilingDb);
	const double rel = std::exp(-1.0 / (qMax(0.1, releaseMs) * 0.001 * b.rate));
	// Look 2 ms ahead so the gain is down before the peak arrives.
	const qint64 ahead = qMax<qint64>(1, b.rate / 500);
	std::vector<double> need(size_t(r.length()), 1.0);
	for (qint64 i = r.from; i < r.to; ++i) {
		double peak = 0;
		for (const auto &ch : b.channels) peak = qMax(peak, double(std::fabs(ch[size_t(i)])));
		const double g = peak > ceiling ? ceiling / peak : 1.0;
		for (qint64 k = qMax(r.from, i - ahead); k <= i; ++k) need[size_t(k - r.from)] = qMin(need[size_t(k - r.from)], g);
	}
	double gcur = 1.0;
	for (qint64 i = r.from; i < r.to; ++i) {
		const double target = need[size_t(i - r.from)];
		gcur = target < gcur ? target : rel * gcur + (1 - rel) * target;
		for (auto &ch : b.channels) ch[size_t(i)] = float(qBound(-ceiling, ch[size_t(i)] * gcur, ceiling));
	}
}

void gate(Buffer &b, Range r, double thresholdDb, double attackMs, double holdMs, double releaseMs)
{
	r = clamp(b, r);
	const double threshold = dbToGain(thresholdDb);
	const double attStep = 1.0 / qMax(1.0, attackMs * 0.001 * b.rate);
	const double relStep = 1.0 / qMax(1.0, releaseMs * 0.001 * b.rate);
	const qint64 hold = qint64(holdMs * 0.001 * b.rate);
	double g = 0;
	qint64 held = 0;
	const qint64 window = qMax(1, b.rate / 1000);
	double env = 0;
	for (qint64 i = r.from; i < r.to; ++i) {
		double peak = 0;
		for (const auto &ch : b.channels) peak = qMax(peak, double(std::fabs(ch[size_t(i)])));
		env = qMax(peak, env * (1.0 - 1.0 / window));
		if (env >= threshold) {
			held = hold;
			g = qMin(1.0, g + attStep);
		} else if (held > 0) {
			--held;
		} else {
			g = qMax(0.0, g - relStep);
		}
		for (auto &ch : b.channels) ch[size_t(i)] *= float(g);
	}
}

void reverb(Buffer &b, Range r, const ReverbSettings &s)
{
	r = clamp(b, r);
	// Freeverb (Jezar at Dreampoint, public domain): 8 combs and 4 all-passes per channel.
	static const int combTuning[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
	static const int allTuning[4] = { 556, 441, 341, 225 };
	const double scale = b.rate / 44100.0;
	const double feedback = s.roomSize * 0.28 + 0.7;
	const double damp = s.damping * 0.4;
	const double wet = s.wet * 3.0, dry = s.dry * 2.0;
	const double wet1 = wet * (s.width / 2 + 0.5), wet2 = wet * ((1 - s.width) / 2);
	// A tail after the range keeps the echo from being cut off.
	const qint64 tail = qMin<qint64>(qint64(b.rate * 2.5 * s.roomSize), b.frames() - r.to);
	struct Line {
		std::vector<float> buf;
		size_t pos = 0;
		float store = 0;
	};
	const int ch = b.channelCount();
	std::vector<std::vector<Line>> combs(size_t(ch), std::vector<Line>(8)), alls(size_t(ch), std::vector<Line>(4));
	for (int c = 0; c < ch; ++c) {
		const int spread = c % 2 ? 23 : 0;
		for (int i = 0; i < 8; ++i) combs[size_t(c)][size_t(i)].buf.assign(size_t((combTuning[i] + spread) * scale), 0.f);
		for (int i = 0; i < 4; ++i) alls[size_t(c)][size_t(i)].buf.assign(size_t((allTuning[i] + spread) * scale), 0.f);
	}
	std::vector<float> outs(static_cast<size_t>(ch));
	for (qint64 i = r.from; i < r.to + tail; ++i) {
		double input = 0;
		if (i < r.to) {
			for (const auto &chan : b.channels) input += chan[size_t(i)];
			input = input / ch * 0.015;
		}
		for (int c = 0; c < ch; ++c) {
			double o = 0;
			for (Line &l : combs[size_t(c)]) {
				const float y = l.buf[l.pos];
				l.store = float(y * (1 - damp) + l.store * damp);
				l.buf[l.pos] = float(input + l.store * feedback);
				l.pos = (l.pos + 1) % l.buf.size();
				o += y;
			}
			for (Line &l : alls[size_t(c)]) {
				const float bufout = l.buf[l.pos];
				const double y = -o + bufout;
				l.buf[l.pos] = float(o + bufout * 0.5);
				l.pos = (l.pos + 1) % l.buf.size();
				o = y;
			}
			outs[size_t(c)] = float(o);
		}
		for (int c = 0; c < ch; ++c) {
			const double other = outs[size_t((c + 1) % ch)];
			const double w = outs[size_t(c)] * wet1 + (ch > 1 ? other * wet2 : 0);
			float &x = b.channels[size_t(c)][size_t(i)];
			x = float((i < r.to ? x * dry : x) + w);
		}
	}
}

void echo(Buffer &b, Range r, double delayMs, double feedback, double mix)
{
	r = clamp(b, r);
	const qint64 d = qMax<qint64>(1, qint64(delayMs * 0.001 * b.rate));
	feedback = qBound(0.0, feedback, 0.95);
	for (auto &ch : b.channels) {
		std::vector<float> line(size_t(d), 0.f);
		size_t pos = 0;
		for (qint64 i = r.from; i < r.to; ++i) {
			const float delayed = line[pos];
			line[pos] = float(ch[size_t(i)] + delayed * feedback);
			pos = (pos + 1) % line.size();
			ch[size_t(i)] = float(ch[size_t(i)] * (1 - mix * 0.5) + delayed * mix);
		}
	}
}

void pan(Buffer &b, Range r, double position)
{
	if (b.channelCount() < 2) return;
	r = clamp(b, r);
	position = qBound(-1.0, position, 1.0);
	// Equal-power panning.
	const double a = (position + 1) * kPi / 4;
	const float l = float(std::cos(a) * std::sqrt(2.0)), rr = float(std::sin(a) * std::sqrt(2.0));
	for (qint64 i = r.from; i < r.to; ++i) {
		b.channels[0][size_t(i)] *= l;
		b.channels[1][size_t(i)] *= rr;
	}
}

} // namespace AudioDsp
