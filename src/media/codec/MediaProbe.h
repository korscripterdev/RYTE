#pragma once

#include "media/codec/MediaInfo.h"

#include <functional>

// Reads what a file holds (length, picture size, frame rate, sound and video streams) with Qt's
// media backend, which ships with RYTE: nothing has to be installed.
namespace MediaCodec {

MediaInfo probe(const QString &path, QString *error = nullptr, int timeoutMs = 15000);

// Runs the event loop until `done` returns true or `timeoutMs` passes; false on timeout. The media
// classes report through signals, so synchronous helpers wait with this.
bool waitUntil(const std::function<bool()> &done, int timeoutMs);

} // namespace MediaCodec
