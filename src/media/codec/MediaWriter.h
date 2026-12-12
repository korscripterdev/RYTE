#pragma once

#include "media/audio/AudioDsp.h"

#include <QImage>
#include <QMediaFormat>
#include <QSize>

#include <functional>

// Writes sound and/or pictures into a media file (MP4, MP3, M4A, FLAC…). Uses Qt's FFmpeg
// backend, or an installed FFmpeg CLI when that plugin is absent. The caller hands over
// pictures and sound incrementally; the CLI path spools sound to a temporary file for A/V muxing.
namespace MediaCodec {

struct WriterSettings {
	QString path;
	QMediaFormat::FileFormat container = QMediaFormat::MPEG4;
	QMediaFormat::VideoCodec videoCodec = QMediaFormat::VideoCodec::Unspecified; // Unspecified: no picture
	QMediaFormat::AudioCodec audioCodec = QMediaFormat::AudioCodec::Unspecified; // Unspecified: no sound
	QSize size;
	double fps = 30;
	int videoBitRate = 0; // bits a second; 0 = the encoder's choice for high quality
	int sampleRate = 48000;
	int channels = 2;
	int audioBitRate = 0;
};

// The next picture (in order, `fps` a second); false when there are no more.
using FrameSource = std::function<bool(qint64 index, QImage *frame)>;
// The next piece of sound (any length, the settings' rate and channels); false when there is no more.
using SoundSource = std::function<bool(AudioDsp::Buffer *chunk)>;

// `progress` gets the seconds written so far and returns false to cancel (the file is removed).
bool writeMedia(const WriterSettings &settings, const FrameSource &frames, const SoundSource &sound, const std::function<bool(double)> &progress,
	QString *error);

// Whether this computer's media backend writes that combination.
bool canEncode(QMediaFormat::FileFormat container, QMediaFormat::AudioCodec audio,
	QMediaFormat::VideoCodec video = QMediaFormat::VideoCodec::Unspecified);
// The best picture codec for MP4 here: H.264 when there is an encoder, else MPEG-4 Part 2.
QMediaFormat::VideoCodec bestMp4VideoCodec();

} // namespace MediaCodec
