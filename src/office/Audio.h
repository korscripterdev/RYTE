#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

// Sound and video editing for the Designer Studio. WAV is read, cut and written by RYTE itself
// (PCM 8/16/24/32-bit and 32-bit float), so a waveform and a trim work with nothing installed.
// Other formats (MP3, AAC, FLAC, OGG, video) go through ffmpeg when it is installed.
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
// From 16-bit little-endian mono samples (what ffmpeg is asked to decode other formats into).
QList<float> peaksFromPcm16(const QByteArray &pcm, int buckets);

// ffmpeg arguments: cut `input` from `from` to `to` seconds into `output`. Without re-encoding the
// cut snaps to keyframes (fast, no quality loss); with it the cut is exact.
QStringList ffmpegTrimArguments(const QString &input, const QString &output, double from, double to, bool reencode);
QStringList ffmpegDecodeArguments(const QString &input); // to 8 kHz mono 16-bit PCM on stdout
QString timeText(double seconds);			  // 1:02.345
bool parseTime(const QString &text, double *seconds); // "62.3", "1:02.3", "0:01:02"

} // namespace Audio
