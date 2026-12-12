#include "media/codec/VideoFrameReader.h"

#include "media/codec/MediaProbe.h"
#include "media/codec/FfmpegFallback.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QMediaPlayer>
#include <QUrl>
#include <QVideoSink>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>

#include <cmath>

namespace {
constexpr int kQueueHigh = 8; // pause decoding above this many waiting frames
constexpr int kQueueLow = 3;
constexpr double kFastRate = 8.0;
} // namespace

VideoFrameReader::VideoFrameReader(QObject *parent)
	: QObject(parent)
	, m_player(new QMediaPlayer(this))
	, m_sink(new QVideoSink(this))
{
	m_player->setVideoSink(m_sink);
	connect(m_sink, &QVideoSink::videoFrameChanged, this, &VideoFrameReader::received);
	connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus s) {
		if (s == QMediaPlayer::LoadedMedia || s == QMediaPlayer::BufferedMedia) m_loaded = true;
		if (s == QMediaPlayer::EndOfMedia) m_ended = true;
	});
}

VideoFrameReader::~VideoFrameReader() { stopFallback(); }

bool VideoFrameReader::open(const QString &path, QString *error)
{
	stopFallback();
	m_path = path;
	m_fallback = MediaCodec::FfmpegFallback::needed() && !MediaCodec::FfmpegFallback::executable(QStringLiteral("ffmpeg")).isEmpty()
		&& !MediaCodec::FfmpegFallback::executable(QStringLiteral("ffprobe")).isEmpty();
	if (m_fallback) {
		m_rawSize = {};
		const auto info = MediaCodec::FfmpegFallback::probe(path, error, 15000, &m_rawStream);
		if (!info.hasVideo || info.width <= 0 || info.height <= 0 || qint64(info.width) * info.height > 64'000'000) {
			if (error && error->isEmpty()) *error = QCoreApplication::translate("MediaCodec", "The file has no picture");
			return false;
		}
		m_rawSize = QSize(info.width, info.height); m_rawDuration = info.duration;
		m_rawFps = std::isfinite(info.fps) && info.fps > 0 ? info.fps : 30;
		return true;
	}
	m_loaded = false;
	m_ended = false;
	QString playerError;
	auto c = connect(m_player, &QMediaPlayer::errorOccurred, this, [&](QMediaPlayer::Error, const QString &message) { playerError = message; });
	m_player->setSource(QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()));
	const bool ok = MediaCodec::waitUntil([&] { return m_loaded || !playerError.isEmpty() || m_player->mediaStatus() == QMediaPlayer::InvalidMedia; }, 15000);
	disconnect(c);
	if (!ok || !m_loaded || !m_player->hasVideo()) {
		*error = !playerError.isEmpty() ? playerError
			: !ok					   ? QCoreApplication::translate("MediaCodec", "The file could not be read in time")
										 : QCoreApplication::translate("MediaCodec", "The file has no picture");
		return false;
	}
	return true;
}

double VideoFrameReader::duration() const
{
	if (m_fallback) return m_rawDuration;
	return m_player->duration() / 1000.0;
}

void VideoFrameReader::received(const QVideoFrame &frame)
{
	if (!frame.isValid()) return;
	if (m_seekTarget >= 0) {
		// Paused seeking delivers the frame at (or just before) the target.
		m_seekFrame = frame;
		return;
	}
	if (m_sequential) {
		m_queue.enqueue(frame);
		flow();
	}
}

void VideoFrameReader::flow()
{
	if (!m_sequential || m_ended) return;
	if (m_queue.size() >= kQueueHigh && m_player->playbackState() == QMediaPlayer::PlayingState) {
		m_player->pause();
	} else if (m_queue.size() <= kQueueLow && m_player->playbackState() != QMediaPlayer::PlayingState) {
		m_player->play();
	}
}

QImage VideoFrameReader::frameAt(double seconds, int timeoutMs)
{
	if (m_fallback) {
		if (!startFallback(seconds)) return {};
		auto image = readFallback(timeoutMs); stopFallback(); return image;
	}
	m_sequential = false;
	m_queue.clear();
	m_player->pause();
	m_seekFrame = QVideoFrame();
	m_seekTarget = qint64(seconds * 1000000);
	m_player->setPosition(qint64(seconds * 1000));
	MediaCodec::waitUntil([&] { return m_seekFrame.isValid() && m_seekFrame.startTime() >= m_seekTarget - 200000; }, timeoutMs);
	m_seekTarget = -1;
	return m_seekFrame.isValid() ? m_seekFrame.toImage() : QImage();
}

void VideoFrameReader::start(double seconds)
{
	if (m_fallback) { startFallback(seconds); return; }
	m_sequential = true;
	m_ended = false;
	m_queue.clear();
	m_current = QVideoFrame();
	m_player->pause();
	m_player->setPosition(qint64(qMax(0.0, seconds) * 1000));
	m_player->setPlaybackRate(kFastRate);
	m_player->play();
}

QImage VideoFrameReader::frameFor(double seconds, int timeoutMs)
{
	if (m_fallback) {
		if (!m_decoder || seconds < m_rawStart + m_rawIndex / m_rawFps) if (!startFallback(seconds)) return {};
		if (m_rawDuration > 0 && seconds >= m_rawDuration + 0.5) return {};
		while (m_rawIndex < 0 || m_rawStart + (m_rawIndex + 1) / m_rawFps <= seconds + 1e-7) {
			const auto image = readFallback(timeoutMs);
			if (image.isNull()) {
				if (seconds > m_rawStart + (m_rawIndex + 1) / m_rawFps + 0.5) return {};
				break;
			}
			m_rawFrame = image; ++m_rawIndex;
		}
		return m_rawFrame;
	}
	const qint64 target = qint64(seconds * 1000000);
	QElapsedTimer timer;
	timer.start();
	for (;;) {
		// Hand over every frame that starts by `target`; the last one is the picture to show.
		while (!m_queue.isEmpty() && m_queue.head().startTime() <= target) {
			m_current = m_queue.dequeue();
		}
		flow();
		const bool haveLater = !m_queue.isEmpty();
		if (haveLater || m_ended || timer.elapsed() > timeoutMs) {
			break;
		}
		if (m_player->playbackState() != QMediaPlayer::PlayingState) m_player->play();
		QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents, 10);
	}
	if (m_ended && m_queue.isEmpty() && m_current.isValid() && target > m_current.endTime() + 500000) {
		return QImage(); // past the end of the video
	}
	return m_current.isValid() ? m_current.toImage() : QImage();
}

void VideoFrameReader::stopFallback()
{
	if (m_decoder) { m_decoder->kill(); m_decoder->waitForFinished(3000); delete m_decoder; m_decoder = nullptr; }
	delete m_pixels; m_pixels = nullptr;
}

bool VideoFrameReader::startFallback(double seconds)
{
	stopFallback(); m_rawIndex = -1; m_rawFrame = {};
	if (!std::isfinite(seconds) || !m_rawSize.isValid()) return false;
	m_rawStart = std::floor(qMax(0.0, seconds) * m_rawFps) / m_rawFps;
	QTcpServer server;
	if (!server.listen(QHostAddress::LocalHost, 0)) return false;
	m_decoder = new QProcess(this);
	// A bounded local socket provides backpressure while the compositor is busy. QProcess's
	// ordinary stdout buffering would otherwise accumulate an entire decoded movie in RAM.
	m_decoder->setStandardOutputFile(QProcess::nullDevice());
	connect(m_decoder, &QProcess::readyReadStandardError, m_decoder, [process=m_decoder] { process->readAllStandardError(); });
	m_decoder->start(MediaCodec::FfmpegFallback::executable(QStringLiteral("ffmpeg")), {
		QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-nostdin"),
		QStringLiteral("-ss"), QString::number(m_rawStart, 'f', 9), QStringLiteral("-protocol_whitelist"), QStringLiteral("file,pipe"),
		QStringLiteral("-i"), QFileInfo(m_path).absoluteFilePath(), QStringLiteral("-map"), QStringLiteral("0:%1").arg(m_rawStream),
		QStringLiteral("-an"), QStringLiteral("-sn"), QStringLiteral("-dn"),
		QStringLiteral("-vf"), QStringLiteral("fps=%1").arg(m_rawFps, 0, 'g', 12), QStringLiteral("-pix_fmt"), QStringLiteral("rgba"),
		QStringLiteral("-threads"), QStringLiteral("1"), QStringLiteral("-f"), QStringLiteral("rawvideo"),
		QStringLiteral("tcp://127.0.0.1:%1").arg(server.serverPort())});
	if (!m_decoder->waitForStarted(5000)) { stopFallback(); return false; }
	QElapsedTimer timer; timer.start();
	while (!server.hasPendingConnections()) {
		server.waitForNewConnection(25);
		if (server.hasPendingConnections()) break;
		QCoreApplication::processEvents(QEventLoop::AllEvents);
		if (m_decoder->state() == QProcess::NotRunning || timer.elapsed() > 5000) { stopFallback(); return false; }
	}
	m_pixels = server.nextPendingConnection(); m_pixels->setParent(this);
	m_pixels->setReadBufferSize(qint64(m_rawSize.width()) * m_rawSize.height() * 8);
	return true;
}

QImage VideoFrameReader::readFallback(int timeoutMs)
{
	if (!m_pixels) return {};
	const qint64 length = qint64(m_rawSize.width()) * m_rawSize.height() * 4;
	QByteArray bytes; bytes.reserve(length);
	QElapsedTimer timer; timer.start();
	while (bytes.size() < length) {
		bytes += m_pixels->read(length - bytes.size());
		if (bytes.size() == length) break;
		if (timer.elapsed() > timeoutMs || m_pixels->state() == QAbstractSocket::UnconnectedState) return {};
		m_pixels->waitForReadyRead(20);
		QCoreApplication::processEvents(QEventLoop::AllEvents);
	}
	return QImage(reinterpret_cast<const uchar *>(bytes.constData()), m_rawSize.width(), m_rawSize.height(), QImage::Format_RGBA8888).copy();
}
