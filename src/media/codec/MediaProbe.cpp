#include "media/codec/MediaProbe.h"
#include "media/codec/FfmpegFallback.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QImageReader>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QSize>
#include <QUrl>
#include <QVideoSink>

#include <functional>

namespace MediaCodec {

bool waitUntil(const std::function<bool()> &done, int timeoutMs)
{
	QElapsedTimer timer;
	timer.start();
	while (!done()) {
		if (timer.elapsed() > timeoutMs) {
			return false;
		}
		QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents, 20);
	}
	return true;
}

MediaInfo probe(const QString &path, QString *error, int timeoutMs)
{
	MediaInfo info;
	const QString suffix = QFileInfo(path).suffix().toLower();
	if (imageSuffixes().contains(suffix) && suffix != QLatin1String("gif")) {
		const QSize size = QImageReader(path).size();
		if (size.isValid()) {
			info.isImage = true;
			info.width = size.width();
			info.height = size.height();
			return info;
		}
	}
	if (!QFileInfo(path).isFile()) {
		if (error) *error = QCoreApplication::translate("MediaCodec", "The file does not exist");
		return info;
	}
	if (FfmpegFallback::needed() && !FfmpegFallback::executable(QStringLiteral("ffprobe")).isEmpty())
		return FfmpegFallback::probe(path, error, timeoutMs);
	QMediaPlayer player;
	QVideoSink sink; // without a video output the player does not report the video stream
	player.setVideoSink(&sink);
	bool settled = false;
	QObject::connect(&player, &QMediaPlayer::mediaStatusChanged, &player, [&](QMediaPlayer::MediaStatus s) {
		if (s == QMediaPlayer::LoadedMedia || s == QMediaPlayer::InvalidMedia || s == QMediaPlayer::BufferedMedia) settled = true;
	});
	QObject::connect(&player, &QMediaPlayer::errorOccurred, &player, [&](QMediaPlayer::Error, const QString &message) {
		if (error) *error = message;
		settled = true;
	});
	player.setSource(QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()));
	if (!waitUntil([&] { return settled; }, timeoutMs)) {
		if (error) *error = QCoreApplication::translate("MediaCodec", "The file could not be read in time");
		return info;
	}
	if (player.mediaStatus() == QMediaPlayer::InvalidMedia) {
		if (error && error->isEmpty()) *error = QCoreApplication::translate("MediaCodec", "This is not a sound or video file RYTE can read");
		return info;
	}
	info.duration = player.duration() / 1000.0;
	info.hasAudio = player.hasAudio();
	info.hasVideo = player.hasVideo();
	const QMediaMetaData meta = player.metaData();
	const QSize size = meta.value(QMediaMetaData::Resolution).toSize();
	info.width = size.width();
	info.height = size.height();
	info.fps = meta.value(QMediaMetaData::VideoFrameRate).toDouble();
	if (info.hasVideo && (info.width <= 0 || info.height <= 0) && !player.videoTracks().isEmpty()) {
		const QSize s = player.videoTracks().first().value(QMediaMetaData::Resolution).toSize();
		info.width = s.width();
		info.height = s.height();
	}
	if (info.hasVideo && info.fps <= 0 && !player.videoTracks().isEmpty()) {
		info.fps = player.videoTracks().first().value(QMediaMetaData::VideoFrameRate).toDouble();
	}
	return info;
}

} // namespace MediaCodec
