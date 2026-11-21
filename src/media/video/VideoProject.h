#pragma once

#include "media/codec/MediaInfo.h"

#include <QColor>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

// Video projects (.ryvideo, JSON) for the video editor: tracks of clips — media files (video,
// audio, pictures), titles and colour cards — each with its place on the timeline, the part of
// the source it uses, speed, volume, opacity, position, scale, rotation, fades, colour
// correction and blur. VideoCompositor draws a frame of it and VideoRenderer writes the file, so
// the preview and the export come from the same description.
namespace VideoProject {

constexpr int kFormatVersion = 1;

struct Clip {
	QString id;
	enum Kind { Media, Title, Color, Image } kind = Media;
	int track = 0;
	QString source; // a file, relative to the project when possible
	double in = 0;	 // seconds into the source
	double out = 5;	 // seconds into the source (Title / Color / Image: the length)
	double start = 0; // seconds on the timeline
	double speed = 1;
	double volume = 1;
	double opacity = 1;
	double x = 0, y = 0; // pixels from the centre
	double scale = 1;
	double rotation = 0;
	double fadeIn = 0, fadeOut = 0;
	double brightness = 0, contrast = 1, saturation = 1; // brightness -1…1 is added; contrast and saturation multiply
	double blur = 0;
	bool grayscale = false;
	bool muted = false; // a video's own sound
	QString text;		 // Title
	double fontSize = 64;
	QColor color = Qt::white; // Title text / Color card
	QColor background = QColor(0, 0, 0, 0);
	double duration() const { return (out - in) / qMax(0.01, speed); }
	double end() const { return start + duration(); }
};

struct Track {
	enum Kind { Video, Audio } kind = Video;
	QString name;
	bool muted = false;
	bool hidden = false;
	double volume = 1;
};

struct Project {
	int width = 1920, height = 1080;
	double fps = 30;
	QColor background = Qt::black;
	QList<Track> tracks; // video tracks draw over the ones before them
	QList<Clip> clips;
	QList<double> markers;
	double duration() const;
	int clipIndex(const QString &id) const;
};

Project makeNew();
QByteArray toJson(const Project &p, const QString &projectFolder);
bool fromJson(const QByteArray &json, const QString &projectFolder, Project *p, QString *error);
QString newId();

// Timeline edits.
bool split(Project &p, const QString &clipId, double at, QString *newId = nullptr);
void removeGap(Project &p, int track, double at); // ripple: pulls later clips of the track left
QList<int> clipsAt(const Project &p, double t);	  // visual clips showing at t, bottom to top

using MediaInfo = MediaCodec::MediaInfo;

QString timecode(double seconds, double fps); // 00:01:02:15

} // namespace VideoProject
