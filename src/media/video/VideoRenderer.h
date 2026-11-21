#pragma once

#include "media/audio/AudioDsp.h"
#include "media/video/VideoProject.h"

#include <QHash>
#include <QImage>
#include <QObject>
#include <QSize>

#include <functional>

class VideoFrameReader;

// Turns a video project into pictures and files with nothing installed: source pictures come from
// VideoFrameReader, sound from MediaCodec::decodeAudio, frames from VideoCompositor, the sound from
// VideoAudioMix, and files from MediaCodec::writeMedia (MP4, sound formats), RYTE's GIF writer or PNG.
class VideoRenderer : public QObject
{
	Q_OBJECT

public:
	struct Format {
		QString suffix;
		QString label;
		bool picture = true; // false: sound only
	};
	// What this computer can export (MP4 needs an H.264 or MPEG-4 encoder, found at run time).
	static QList<Format> formats();

	struct Output {
		QString suffix = QStringLiteral("mp4");
		QSize size;		  // empty: the project's size
		int quality = 75; // 0–100
		double from = 0, to = -1; // seconds of the timeline; -1 = to the end
		double maxFps = 0;		  // 0 = the project's rate
	};

	explicit VideoRenderer(QObject *parent = nullptr);
	~VideoRenderer() override;

	VideoProject::MediaInfo info(const QString &source); // probed once, then cached
	const QHash<QString, VideoProject::MediaInfo> &infos() const { return m_infos; }
	void forget(); // after files changed on disk

	// The picture at `t` for the editor, by seeking (about a tenth of a second per video clip).
	QImage previewFrame(const VideoProject::Project &p, double t, QSize size);

	// `progress` gets 0–1 and returns false to cancel.
	bool render(const VideoProject::Project &p, const Output &out, const QString &path, const std::function<bool(double)> &progress, QString *error);

private:
	const AudioDsp::Buffer *sound(const QString &source);
	QImage picture(const QString &source);
	void probeAll(const VideoProject::Project &p);
	AudioDsp::Buffer mixSound(const VideoProject::Project &p, double from, double to, const std::function<bool(double)> &progress, bool *cancelled);

	QHash<QString, VideoProject::MediaInfo> m_infos;
	QHash<QString, AudioDsp::Buffer> m_sounds;
	QHash<QString, bool> m_soundFailed;
	QHash<QString, QImage> m_pictures;
	QHash<QString, VideoFrameReader *> m_previewReaders;
};
