#include "media/codec/VideoFrameReader.h"

#include "media/codec/MediaProbe.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QMediaPlayer>
#include <QUrl>
#include <QVideoSink>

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

VideoFrameReader::~VideoFrameReader() = default;

bool VideoFrameReader::open(const QString &path, QString *error)
{
	m_path = path;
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
