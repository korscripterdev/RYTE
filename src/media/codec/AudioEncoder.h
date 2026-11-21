#pragma once

#include "media/audio/AudioDsp.h"

#include <QList>
#include <QMediaFormat>

#include <functional>

// Sound files out: WAV by RYTE itself; MP3, M4A (AAC), FLAC and the rest through Qt's media
// backend, which ships with RYTE. Only the formats this computer can really write are offered.
namespace MediaCodec {

struct AudioTarget {
	QString suffix;
	QString label; // "MP3", "M4A (AAC)"…
	QMediaFormat::FileFormat container = QMediaFormat::UnspecifiedFormat;
	QMediaFormat::AudioCodec codec = QMediaFormat::AudioCodec::Unspecified;
};

QList<AudioTarget> audioTargets(); // WAV first
QString audioSaveFilter();		   // for file dialogs
bool canWriteAudio(const QString &suffix);

// `bitRateKbps` for lossy formats; `wavBits` 16, 24 or 32 (float). `progress` as in writeMedia.
bool encodeAudio(const QString &path, const AudioDsp::Buffer &b, QString *error, int bitRateKbps = 256, int wavBits = 16,
	const std::function<bool(double)> &progress = {});

} // namespace MediaCodec
