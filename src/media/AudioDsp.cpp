#include "media/AudioDsp.h"

#include <QRandomGenerator>
#include <QtEndian>

#include <climits>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

namespace AudioDsp {

namespace {

constexpr double kPi = 3.14159265358979323846;

double dbToGain(double db)
{
	return std::pow(10.0, db / 20.0);
}

double gainToDb(double g)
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
float cubicAt(const std::vector<float> &s, double pos)
{
	const qint64 i = qint64(std::floor(pos));
	const double t = pos - i;
	const auto at = [&](qint64 k) { return k < 0 ? s.front() : k >= qint64(s.size()) ? s.back() : s[size_t(k)]; };
	const double p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
	return float(p1 + 0.5 * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0))));
}

// How much of a bin is noise, as a fraction to take away (Wiener-like: noise² / signal²).
double floorGainComplement(double noise, double mag)
{
	return mag > 0 ? qMin(1.0, (noise * noise) / (mag * mag)) : 1.0;
}

int nextPow2(int n)
{
	int p = 1;
	while (p < n) p <<= 1;
	return p;
}

} // namespace

Buffer make(int channels, int rate, qint64 frames)
{
	Buffer b;
	b.rate = rate;
	b.channels.assign(size_t(qMax(1, channels)), std::vector<float>(size_t(qMax<qint64>(0, frames)), 0.f));
	return b;
}

QString timeText(double seconds)
{
	const bool neg = seconds < 0;
	seconds = std::fabs(seconds);
	const int m = int(seconds / 60);
	const double s = seconds - m * 60;
	return (neg ? QStringLiteral("-") : QString()) + QStringLiteral("%1:%2").arg(m).arg(s, 6, 'f', 3, QLatin1Char('0'));
}

// ---- Files ----------------------------------------------------------------------------------

bool fromWav(const QByteArray &d, Buffer *out, QString *error)
{
	if (d.size() < 12 || !d.startsWith("RIFF") || d.mid(8, 4) != "WAVE") {
		*error = QStringLiteral("Not a WAV file");
		return false;
	}
	int format = 0, channels = 0, rate = 0, bits = 0;
	qint64 dataAt = -1, dataSize = 0;
	qint64 at = 12;
	while (at + 8 <= d.size()) {
		const QByteArray id = d.mid(at, 4);
		const qint64 size = qFromLittleEndian<quint32>(d.constData() + at + 4);
		const qint64 body = at + 8;
		if (id == "fmt " && size >= 16 && body + 16 <= d.size()) {
			format = qFromLittleEndian<quint16>(d.constData() + body);
			channels = qFromLittleEndian<quint16>(d.constData() + body + 2);
			rate = int(qFromLittleEndian<quint32>(d.constData() + body + 4));
			bits = qFromLittleEndian<quint16>(d.constData() + body + 14);
			if (format == 0xFFFE && size >= 40 && body + 26 <= d.size()) {
				format = qFromLittleEndian<quint16>(d.constData() + body + 24); // the sub-format GUID starts with the format code
			}
		} else if (id == "data") {
			dataAt = body;
			dataSize = qMin(size, qint64(d.size()) - body); // files cut short keep what is there
		}
		at = body + size + (size & 1);
	}
	if (dataAt < 0 || channels <= 0 || channels > 32 || rate <= 0 || rate > 768000) {
		*error = QStringLiteral("The WAV file has no usable format or data");
		return false;
	}
	const bool isFloat = format == 3;
	if (!(format == 1 || isFloat) || !(bits == 8 || bits == 16 || bits == 24 || bits == 32 || (isFloat && bits == 64))) {
		*error = QStringLiteral("Unsupported WAV encoding (format %1, %2-bit)").arg(format).arg(bits);
		return false;
	}
	const int bytes = bits / 8;
	const qint64 frames = dataSize / (bytes * channels);
	if (frames * channels > 400'000'000) {
		*error = QStringLiteral("The sound is too long to edit in memory");
		return false;
	}
	Buffer b = make(channels, rate, frames);
	const char *p = d.constData() + dataAt;
	for (qint64 f = 0; f < frames; ++f) {
		for (int c = 0; c < channels; ++c) {
			const char *s = p + (f * channels + c) * bytes;
			float v = 0;
			if (isFloat) {
				if (bits == 32) {
					std::memcpy(&v, s, 4);
				} else {
					double dv;
					std::memcpy(&dv, s, 8);
					v = float(dv);
				}
			} else if (bits == 8) {
				v = (quint8(*s) - 128) / 128.f;
			} else if (bits == 16) {
				v = qFromLittleEndian<qint16>(s) / 32768.f;
			} else if (bits == 24) {
				const qint32 x = qint32(quint8(s[0]) | (quint8(s[1]) << 8) | (qint8(s[2]) << 16));
				v = x / 8388608.f;
			} else {
				v = float(qFromLittleEndian<qint32>(s) / 2147483648.0);
			}
			b.channels[size_t(c)][size_t(f)] = v;
		}
	}
	*out = b;
	return true;
}

QByteArray toWav(const Buffer &b, int bits)
{
	bits = (bits == 24 || bits == 32) ? bits : 16;
	const bool isFloat = bits == 32;
	const int ch = b.channelCount();
	const qint64 frames = b.frames();
	const qint64 dataSize = frames * ch * (bits / 8);
	QByteArray out;
	out.reserve(int(qMin<qint64>(dataSize + 44, INT_MAX)));
	const auto u32 = [&out](quint32 v) { char c[4]; qToLittleEndian(v, c); out.append(c, 4); };
	const auto u16 = [&out](quint16 v) { char c[2]; qToLittleEndian(v, c); out.append(c, 2); };
	out += "RIFF";
	u32(quint32(36 + dataSize));
	out += "WAVEfmt ";
	u32(16);
	u16(isFloat ? 3 : 1);
	u16(quint16(ch));
	u32(quint32(b.rate));
	u32(quint32(b.rate * ch * (bits / 8)));
	u16(quint16(ch * (bits / 8)));
	u16(quint16(bits));
	out += "data";
	u32(quint32(dataSize));
	const qsizetype base = out.size();
	out.resize(base + qsizetype(dataSize));
	char *p = out.data() + base;
	for (qint64 f = 0; f < frames; ++f) {
		for (int c = 0; c < ch; ++c) {
			const float v = b.channels[size_t(c)][size_t(f)];
			if (isFloat) {
				std::memcpy(p, &v, 4);
				p += 4;
			} else if (bits == 16) {
				const qint16 s = qint16(qBound(-32768.0, std::round(double(v) * 32767.0), 32767.0));
				qToLittleEndian(s, p);
				p += 2;
			} else {
				const qint32 s = qint32(qBound(-8388608.0, std::round(double(v) * 8388607.0), 8388607.0));
				p[0] = char(s & 0xff);
				p[1] = char((s >> 8) & 0xff);
				p[2] = char((s >> 16) & 0xff);
				p += 3;
			}
		}
	}
	return out;
}

Buffer fromF32(const QByteArray &pcm, int channels, int rate)
{
	const qint64 frames = pcm.size() / (4 * qMax(1, channels));
	Buffer b = make(channels, rate, frames);
	const char *p = pcm.constData();
	for (qint64 f = 0; f < frames; ++f) {
		for (int c = 0; c < channels; ++c) {
			float v;
			std::memcpy(&v, p + (f * channels + c) * 4, 4);
			b.channels[size_t(c)][size_t(f)] = std::isfinite(v) ? v : 0.f;
		}
	}
	return b;
}

QByteArray toF32(const Buffer &b, qint64 from, qint64 to)
{
	if (to < 0 || to > b.frames()) to = b.frames();
	from = qBound<qint64>(0, from, to);
	const int ch = b.channelCount();
	QByteArray out(qsizetype((to - from) * ch * 4), Qt::Uninitialized);
	char *p = out.data();
	for (qint64 f = from; f < to; ++f) {
		for (int c = 0; c < ch; ++c) {
			std::memcpy(p, &b.channels[size_t(c)][size_t(f)], 4);
			p += 4;
		}
	}
	return out;
}

// ---- Edits ----------------------------------------------------------------------------------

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

// ---- Effects --------------------------------------------------------------------------------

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

void toMono(Buffer &b)
{
	b = convert(b, 1, b.rate);
}

void swapChannels(Buffer &b)
{
	if (b.channelCount() >= 2) std::swap(b.channels[0], b.channels[1]);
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

// ---- Analysis --------------------------------------------------------------------------------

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
