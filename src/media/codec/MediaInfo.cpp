#include "media/codec/MediaInfo.h"

namespace MediaCodec {

QStringList audioSuffixes()
{
	return { QStringLiteral("wav"), QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("ogg"), QStringLiteral("oga"), QStringLiteral("opus"),
		QStringLiteral("m4a"), QStringLiteral("aac"), QStringLiteral("wma"), QStringLiteral("aif"), QStringLiteral("aiff"), QStringLiteral("wv"),
		QStringLiteral("ac3"), QStringLiteral("caf") };
}

QStringList videoSuffixes()
{
	return { QStringLiteral("mp4"), QStringLiteral("m4v"), QStringLiteral("mov"), QStringLiteral("mkv"), QStringLiteral("webm"), QStringLiteral("avi"),
		QStringLiteral("wmv"), QStringLiteral("mpg"), QStringLiteral("mpeg"), QStringLiteral("ts"), QStringLiteral("m2ts"), QStringLiteral("3gp"),
		QStringLiteral("flv"), QStringLiteral("ogv") };
}

QStringList imageSuffixes()
{
	return { QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("gif"), QStringLiteral("webp"), QStringLiteral("bmp") };
}

QString patterns(const QStringList &suffixes)
{
	QStringList out;
	for (const QString &s : suffixes) out << QStringLiteral("*.") + s;
	return out.join(QLatin1Char(' '));
}

} // namespace MediaCodec
