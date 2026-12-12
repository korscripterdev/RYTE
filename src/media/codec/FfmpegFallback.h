#pragma once

#include "media/codec/MediaWriter.h"
#include "media/codec/MediaInfo.h"

// Qt's native backends do not implement custom frame/buffer recording. Keep Qt's
// FFmpeg backend when present; otherwise use an installed FFmpeg command-line tool.
namespace MediaCodec::FfmpegFallback {
bool needed();
QString executable(const QString &name);
bool canEncode(QMediaFormat::FileFormat container, QMediaFormat::AudioCodec audio, QMediaFormat::VideoCodec video);
MediaInfo probe(const QString &path, QString *error, int timeoutMs, int *videoStream = nullptr);
bool write(const WriterSettings &settings, const FrameSource &frames, const SoundSource &sound,
	const std::function<bool(double)> &progress, QString *error);
}
