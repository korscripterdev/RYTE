#pragma once

#include <QImage>
#include <QObject>
#include <QQueue>
#include <QVideoFrame>

class QMediaPlayer;
class QVideoSink;
class QProcess;
class QTcpSocket;

// Pictures from a video file with Qt's media backend (ships with RYTE). Two ways in:
//  - frameAt(): one exact frame by seeking — for the editor's preview;
//  - start() + frameFor(): every frame in order, decoded faster than real time with flow control,
//    so none is skipped — for exporting.
class VideoFrameReader : public QObject
{
	Q_OBJECT

public:
	explicit VideoFrameReader(QObject *parent = nullptr);
	~VideoFrameReader() override;

	bool open(const QString &path, QString *error);
	QString path() const { return m_path; }
	double duration() const; // seconds

	QImage frameAt(double seconds, int timeoutMs = 5000);

	void start(double seconds);
	// The frame showing at `seconds` (later calls must not go back in time); null at the end.
	QImage frameFor(double seconds, int timeoutMs = 10000);

private:
	bool startFallback(double seconds);
	QImage readFallback(int timeoutMs);
	void stopFallback();
	void received(const QVideoFrame &frame);
	void flow();

	QString m_path;
	QMediaPlayer *m_player;
	QVideoSink *m_sink;
	QQueue<QVideoFrame> m_queue;
	QVideoFrame m_current;	   // the latest frame handed out
	bool m_sequential = false;
	bool m_ended = false;
	bool m_loaded = false;
	QVideoFrame m_seekFrame;
	qint64 m_seekTarget = -1; // microseconds
	bool m_fallback = false;
	QSize m_rawSize;
	int m_rawStream = 0;
	double m_rawDuration = 0, m_rawFps = 30, m_rawStart = 0;
	qint64 m_rawIndex = -1;
	QProcess *m_decoder = nullptr;
	QTcpSocket *m_pixels = nullptr;
	QImage m_rawFrame;
};
