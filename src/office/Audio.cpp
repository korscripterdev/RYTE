#include "office/Audio.h"

#include <QtEndian>

#include <cmath>
#include <cstring>

namespace Audio {

namespace {

void put32(QByteArray &b, quint32 v)
{
	for (int i = 0; i < 4; ++i) {
		b.append(char((v >> (8 * i)) & 0xff));
	}
}
void put16(QByteArray &b, quint16 v)
{
	b.append(char(v & 0xff)).append(char(v >> 8));
}

// One sample as -1…1.
double sample(const Wav &w, const char *p)
{
	switch (w.bitsPerSample) {
	case 8: return (uchar(*p) - 128) / 128.0;
	case 16: return qFromLittleEndian<qint16>(p) / 32768.0;
	case 24: {
		qint32 v = uchar(p[0]) | (uchar(p[1]) << 8) | (qint8(p[2]) << 16);
		return v / 8388608.0;
	}
	default:
		if (w.isFloat) {
			const quint32 bits = qFromLittleEndian<quint32>(p);
			float f;
			std::memcpy(&f, &bits, 4);
			return f;
		}
		return qFromLittleEndian<qint32>(p) / 2147483648.0;
	}
}

} // namespace

bool readWav(const QByteArray &data, Wav *out, QString *error)
{
	if (data.size() < 12 || !data.startsWith("RIFF") || data.mid(8, 4) != "WAVE") {
		*error = QStringLiteral("Not a WAV file");
		return false;
	}
	Wav w;
	bool haveFormat = false;
	for (qint64 at = 12; at + 8 <= data.size();) {
		const QByteArray id = data.mid(at, 4);
		const qint64 size = qFromLittleEndian<quint32>(data.constData() + at + 4);
		const qint64 body = at + 8;
		if (id == "fmt " && size >= 16 && body + 16 <= data.size()) {
			int format = qFromLittleEndian<quint16>(data.constData() + body);
			w.channels = qFromLittleEndian<quint16>(data.constData() + body + 2);
			w.sampleRate = int(qFromLittleEndian<quint32>(data.constData() + body + 4));
			w.bitsPerSample = qFromLittleEndian<quint16>(data.constData() + body + 14);
			if (format == 0xfffe && size >= 26) { // WAVE_FORMAT_EXTENSIBLE: the real format is in the sub-format GUID
				format = qFromLittleEndian<quint16>(data.constData() + body + 24);
			}
			if (format != 1 && format != 3) {
				*error = QStringLiteral("Compressed WAV (format %1) is not supported; ffmpeg can convert it").arg(format);
				return false;
			}
			w.isFloat = format == 3;
			haveFormat = true;
		} else if (id == "data") {
			if (!haveFormat) {
				*error = QStringLiteral("The data comes before the format");
				return false;
			}
			w.frames = data.mid(body, qMin(size, data.size() - body)); // a cut-short file keeps what is there
			break;
		}
		at = body + size + (size & 1);
	}
	const bool okBits = w.bitsPerSample == 8 || w.bitsPerSample == 16 || w.bitsPerSample == 24 || w.bitsPerSample == 32;
	if (!haveFormat || w.channels < 1 || w.channels > 32 || w.sampleRate < 1 || !okBits || (w.isFloat && w.bitsPerSample != 32)) {
		*error = QStringLiteral("Unsupported or damaged WAV format");
		return false;
	}
	const int frame = w.channels * w.bitsPerSample / 8;
	w.frames.truncate(w.frames.size() - w.frames.size() % frame);
	*out = w;
	return true;
}

QByteArray writeWav(const Wav &w)
{
	QByteArray out("RIFF");
	put32(out, quint32(36 + w.frames.size()));
	out += "WAVEfmt ";
	put32(out, 16);
	put16(out, w.isFloat ? 3 : 1);
	put16(out, quint16(w.channels));
	put32(out, quint32(w.sampleRate));
	put32(out, quint32(w.sampleRate * w.channels * w.bitsPerSample / 8));
	put16(out, quint16(w.channels * w.bitsPerSample / 8));
	put16(out, quint16(w.bitsPerSample));
	out += "data";
	put32(out, quint32(w.frames.size()));
	out += w.frames;
	if (w.frames.size() & 1) {
		out.append('\0');
	}
	return out;
}

Wav cut(const Wav &w, double from, double to)
{
	Wav out = w;
	const int frame = w.channels * w.bitsPerSample / 8;
	const qint64 a = qBound<qint64>(0, qint64(std::llround(qMin(from, to) * w.sampleRate)), w.frameCount());
	const qint64 b = qBound<qint64>(0, qint64(std::llround(qMax(from, to) * w.sampleRate)), w.frameCount());
	out.frames = w.frames.mid(a * frame, (b - a) * frame);
	return out;
}

QList<float> peaks(const Wav &w, int buckets)
{
	QList<float> out(qMax(1, buckets), 0.0f);
	const qint64 frames = w.frameCount();
	if (frames == 0) {
		return out;
	}
	const int bytes = w.bitsPerSample / 8;
	for (qint64 f = 0; f < frames; ++f) {
		const int bucket = int(f * out.size() / frames);
		for (int c = 0; c < w.channels; ++c) {
			const float v = float(std::fabs(sample(w, w.frames.constData() + (f * w.channels + c) * bytes)));
			out[bucket] = qMax(out[bucket], qMin(1.0f, v));
		}
	}
	return out;
}

QList<float> peaksFromPcm16(const QByteArray &pcm, int buckets)
{
	Wav w;
	w.channels = 1;
	w.sampleRate = 8000;
	w.bitsPerSample = 16;
	w.frames = pcm.left(pcm.size() & ~qsizetype(1));
	return peaks(w, buckets);
}

QStringList ffmpegTrimArguments(const QString &input, const QString &output, double from, double to, bool reencode)
{
	QStringList args { QStringLiteral("-hide_banner"), QStringLiteral("-nostdin"), QStringLiteral("-y") };
	// -ss before -i seeks fast; with re-encoding ffmpeg still cuts at the exact frame.
	args << QStringLiteral("-ss") << QString::number(qMax(0.0, from), 'f', 3) << QStringLiteral("-i") << input << QStringLiteral("-t")
		 << QString::number(qMax(0.0, to - from), 'f', 3);
	if (!reencode) {
		args << QStringLiteral("-c") << QStringLiteral("copy");
	}
	return args << QStringLiteral("--") << output;
}

QStringList ffmpegDecodeArguments(const QString &input)
{
	return { QStringLiteral("-hide_banner"), QStringLiteral("-nostdin"), QStringLiteral("-i"), input, QStringLiteral("-vn"), QStringLiteral("-ac"), QStringLiteral("1"),
		QStringLiteral("-ar"), QStringLiteral("8000"), QStringLiteral("-f"), QStringLiteral("s16le"), QStringLiteral("-") };
}

QString timeText(double s)
{
	const qint64 ms = qint64(std::llround(qMax(0.0, s) * 1000));
	return QStringLiteral("%1:%2.%3").arg(ms / 60000).arg((ms / 1000) % 60, 2, 10, QLatin1Char('0')).arg(ms % 1000, 3, 10, QLatin1Char('0'));
}

bool parseTime(const QString &text, double *seconds)
{
	const QStringList parts = text.trimmed().split(QLatin1Char(':'));
	if (parts.isEmpty() || parts.size() > 3) {
		return false;
	}
	double total = 0;
	for (const QString &p : parts) {
		bool ok = false;
		const double v = p.toDouble(&ok);
		if (!ok || v < 0) {
			return false;
		}
		total = total * 60 + v;
	}
	*seconds = total;
	return true;
}

} // namespace Audio
