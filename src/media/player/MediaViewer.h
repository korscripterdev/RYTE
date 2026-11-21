#pragma once

#include "editor/EditorTab.h"

class QAudioOutput;
class QComboBox;
class QLabel;
class QMediaPlayer;
class QSlider;
class QStackedWidget;
class QToolButton;
class QVideoWidget;

// Audio and video player tab (Qt Multimedia; its FFmpeg backend ships with RYTE): mp3, wav, ogg,
// flac, m4a, opus… and mp4, mkv, webm, avi, mov… with seek, volume, loop,
// speed, full screen and frame capture.
class MediaViewer : public EditorTab
{
	Q_OBJECT

public:
	MediaViewer(const QString &filePath, bool video, QWidget *parent = nullptr);
	~MediaViewer() override;

	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return m_video ? QStringLiteral("video") : QStringLiteral("music"); }
	void reload() override;

	void togglePlay();
	void seekBy(qint64 ms);

protected:
	void keyPressEvent(QKeyEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;
	void hideEvent(QHideEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void updateButtons();
	void updateInfo();
	void setVolume(int percent);
	QImage currentFrame() const;
	static QString formatTime(qint64 ms);

	QString m_path;
	bool m_video;
	QMediaPlayer *m_player;
	QAudioOutput *m_audio;
	QVideoWidget *m_videoWidget = nullptr;
	QLabel *m_cover = nullptr;
	QLabel *m_name = nullptr;
	QLabel *m_details = nullptr;
	QLabel *m_error;
	QToolButton *m_play;
	QToolButton *m_loop;
	QToolButton *m_mute;
	QToolButton *m_fullScreen = nullptr;
	QSlider *m_seek;
	QSlider *m_volume;
	QComboBox *m_speed;
	QLabel *m_time;
	bool m_seeking = false;
};
