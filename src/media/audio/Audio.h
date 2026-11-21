#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

// Plain WAV handling (PCM 8/16/24/32-bit and 32-bit float): read, cut, write, peaks, and time
// text. Qt Core only, so the asset checks and tests use it; other formats go through MediaCodec.
namespace Audio {

struct Wav {
	int channels = 0;
	int sampleRate = 0;
	int bitsPerSample = 0;
	bool isFloat = false;
	QByteArray frames; // interleaved samples, as stored
	qint64 frameCount() const { return channels && bitsPerSample ? frames.size() / (channels * bitsPerSample / 8) : 0; }
	double seconds() const { return sampleRate ? double(frameCount()) / sampleRate : 0; }
};

bool readWav(const QByteArray &data, Wav *wav, QString *error);
QByteArray writeWav(const Wav &wav);
// The part between two times (seconds), same format.
Wav cut(const Wav &wav, double from, double to);
// Peak levels (0–1) for `buckets` slices of the whole sound, the loudest channel.
QList<float> peaks(const Wav &wav, int buckets);
QString timeText(double seconds);			  // 1:02.345
bool parseTime(const QString &text, double *seconds); // "62.3", "1:02.3", "0:01:02"

} // namespace Audio
