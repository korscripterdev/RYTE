#pragma once

#include "media/codec/MediaInfo.h"

#include <functional>

// Reads length, picture size, frame rate and streams with Qt's media backend; uses an
// installed ffprobe when Qt's FFmpeg backend is absent to avoid native metadata races.
namespace MediaCodec {

MediaInfo probe(const QString &path, QString *error = nullptr, int timeoutMs = 15000);

// Runs the event loop until `done` returns true or `timeoutMs` passes; false on timeout. The media
// classes report through signals, so synchronous helpers wait with this.
bool waitUntil(const std::function<bool()> &done, int timeoutMs);

} // namespace MediaCodec
