#pragma once

#include "media/audio/AudioDsp.h"

#include <functional>

// Sound from any file RYTE reads — MP3, AAC/M4A, FLAC, OGG Vorbis, Opus, WMA, ALAC, WavPack, AIFF,
// and the sound of video files — as float samples. WAV is read by RYTE itself; everything else
// goes through Qt's media backend, which ships with RYTE (no ffmpeg or other program to install).
namespace MediaCodec {

// `progress` gets 0–1 and returns false to cancel. `maxSeconds` guards memory (the editor keeps
// the whole sound as 32-bit floats).
bool decodeAudio(const QString &path, AudioDsp::Buffer *out, QString *error, const std::function<bool(double)> &progress = {},
	double maxSeconds = 6 * 3600);

} // namespace MediaCodec
