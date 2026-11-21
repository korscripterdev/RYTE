#include "media/codec/AudioEncoder.h"

#include "media/codec/MediaWriter.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QSaveFile>

namespace MediaCodec {

QList<AudioTarget> audioTargets()
{
	static const QList<AudioTarget> all = [] {
		QList<AudioTarget> list { { QStringLiteral("wav"), QStringLiteral("WAV"), QMediaFormat::Wave, QMediaFormat::AudioCodec::Wave } };
		const QList<AudioTarget> candidates {
			{ QStringLiteral("mp3"), QStringLiteral("MP3"), QMediaFormat::MP3, QMediaFormat::AudioCodec::MP3 },
			{ QStringLiteral("m4a"), QStringLiteral("M4A (AAC)"), QMediaFormat::Mpeg4Audio, QMediaFormat::AudioCodec::AAC },
			{ QStringLiteral("flac"), QStringLiteral("FLAC"), QMediaFormat::FLAC, QMediaFormat::AudioCodec::FLAC },
			{ QStringLiteral("ogg"), QStringLiteral("OGG Vorbis"), QMediaFormat::Ogg, QMediaFormat::AudioCodec::Vorbis },
			{ QStringLiteral("opus"), QStringLiteral("Opus"), QMediaFormat::Ogg, QMediaFormat::AudioCodec::Opus },
		};
		for (const AudioTarget &t : candidates) {
			if (canEncode(t.container, t.codec)) list << t;
		}
		return list;
	}();
	return all;
}

QString audioSaveFilter()
{
	QStringList parts;
	for (const AudioTarget &t : audioTargets()) parts << QStringLiteral("%1 (*.%2)").arg(t.label, t.suffix);
	return parts.join(QStringLiteral(";;"));
}

bool canWriteAudio(const QString &suffix)
{
	const QString s = suffix.toLower() == QLatin1String("wave") ? QStringLiteral("wav") : suffix.toLower() == QLatin1String("aac") ? QStringLiteral("m4a") : suffix.toLower();
	for (const AudioTarget &t : audioTargets()) {
		if (t.suffix == s) return true;
	}
	return false;
}

bool encodeAudio(const QString &path, const AudioDsp::Buffer &b, QString *error, int bitRateKbps, int wavBits, const std::function<bool(double)> &progress)
{
	QString suffix = QFileInfo(path).suffix().toLower();
	if (suffix == QLatin1String("wave")) suffix = QStringLiteral("wav");
	if (suffix == QLatin1String("aac")) suffix = QStringLiteral("m4a");
	if (suffix == QLatin1String("wav")) {
		QSaveFile f(path);
		if (!f.open(QIODevice::WriteOnly) || f.write(AudioDsp::toWav(b, wavBits)) < 0 || !f.commit()) {
			*error = f.errorString();
			return false;
		}
		return true;
	}
	const AudioTarget *target = nullptr;
	const QList<AudioTarget> targets = audioTargets();
	for (const AudioTarget &t : targets) {
		if (t.suffix == suffix) target = &t;
	}
	if (!target) {
		QStringList names;
		for (const AudioTarget &t : targets) names << t.label;
		*error = QCoreApplication::translate("MediaCodec", "RYTE cannot write .%1 sound on this computer; choose %2").arg(suffix, names.join(QStringLiteral(", ")));
		return false;
	}
	// Lossy encoders take the common rates and at most stereo.
	AudioDsp::Buffer source = b;
	const bool lossy = target->codec == QMediaFormat::AudioCodec::MP3 || target->codec == QMediaFormat::AudioCodec::AAC
		|| target->codec == QMediaFormat::AudioCodec::Vorbis || target->codec == QMediaFormat::AudioCodec::Opus;
	if (lossy) {
		int rate = source.rate;
		if (target->codec == QMediaFormat::AudioCodec::Opus) rate = 48000;
		else if (rate != 32000 && rate != 44100 && rate != 48000) rate = rate < 38000 ? 44100 : 48000;
		const int channels = qBound(1, source.channelCount(), 2);
		if (rate != source.rate || channels != source.channelCount()) source = AudioDsp::convert(source, channels, rate);
	}
	WriterSettings s;
	s.path = path;
	s.container = target->container;
	s.audioCodec = target->codec;
	s.sampleRate = source.rate;
	s.channels = qMax(1, source.channelCount());
	s.audioBitRate = lossy ? bitRateKbps * 1000 : 0;
	qint64 at = 0;
	const qint64 total = source.frames();
	return writeMedia(
		s, {},
		[&](AudioDsp::Buffer *chunk) {
			if (at >= total) return false;
			const qint64 n = qMin<qint64>(48000, total - at);
			*chunk = AudioDsp::slice(source, { at, at + n });
			at += n;
			return true;
		},
		progress, error);
}

} // namespace MediaCodec
