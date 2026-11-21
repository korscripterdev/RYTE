// Audio › WAV (PCM 8/16/24/32-bit and float) and raw float samples in and out.
#include "media/audio/AudioDsp.h"

#include "media/audio/AudioDspInternal.h"

#include <climits>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

using namespace AudioDsp::Internal;

namespace AudioDsp {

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

} // namespace AudioDsp
