#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QTemporaryDir>
#include <QTimer>

#include <functional>
#include <memory>

class QWidget;

// Records a widget (RYTE's window or the editor area) as frames, then has ffmpeg turn them
// into a GIF or an MP4. Only RYTE's own drawing is captured: no other apps, no screen access.
class ScreenRecorder : public QObject
{
	Q_OBJECT

public:
	static constexpr int MaxSeconds = 120;
	explicit ScreenRecorder(QObject *parent = nullptr);
	bool start(QWidget *target, int fps, QString *error);
	void stop();
	bool recording() const { return m_timer.isActive(); }
	int frames() const { return m_frames; }
	double seconds() const { return m_clock.isValid() ? m_clock.elapsed() / 1000.0 : 0; }
	// Encodes what was recorded; GIF when the path ends in .gif, else H.264 MP4.
	void save(const QString &path, std::function<void(bool ok, const QString &error)> done);
	static QStringList ffmpegArguments(const QString &framesPattern, int fps, const QString &output);

signals:
	void stopped();

private:
	void grab();

	QPointer<QWidget> m_target;
	std::unique_ptr<QTemporaryDir> m_dir;
	QTimer m_timer;
	QElapsedTimer m_clock;
	int m_fps = 10;
	int m_frames = 0;
};
