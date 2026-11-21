#pragma once

#include <QString>
#include <QStringList>

// What a media file holds. Plain data (no Qt Multimedia), so project code and tests can use it.
namespace MediaCodec {

struct MediaInfo {
	double duration = 0; // seconds; 0 for a still picture
	int width = 0, height = 0;
	double fps = 0;
	bool hasVideo = false, hasAudio = false;
	bool isImage = false;
	bool isValid() const { return hasVideo || hasAudio || isImage; }
};

// File name endings RYTE opens as sound, video or pictures without anything installed.
QStringList audioSuffixes();
QStringList videoSuffixes();
QStringList imageSuffixes();
// "Sound (*.mp3 *.wav …)"-style patterns for file dialogs: "*.mp3 *.wav …".
QString patterns(const QStringList &suffixes);

} // namespace MediaCodec
