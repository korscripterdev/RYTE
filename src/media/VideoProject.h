#pragma once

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
// correction and blur. Rendering builds one ffmpeg filter graph from the project, so the
// preview frame and the exported file come from the same description.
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
	double brightness = 0, contrast = 1, saturation = 1; // ffmpeg eq ranges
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

// What ffmpeg knows about a media file.
struct MediaInfo {
	double duration = 0;
	int width = 0, height = 0;
	double fps = 0;
	bool hasVideo = false, hasAudio = false;
	bool isImage = false;
};
MediaInfo parseProbe(const QString &ffmpegStderr); // from `ffmpeg -i file`
MediaInfo probe(const QString &ffmpeg, const QString &file);

// Rendering.
struct Output {
	QString container = QStringLiteral("mp4"); // mp4, webm, mov, gif, mp3, wav, png (one frame)
	int width = 0, height = 0;				   // 0 = the project's
	int crf = 20;
	QString preset = QStringLiteral("medium");
	double from = 0, to = -1; // the part of the timeline (seconds); -1 = to the end
	bool audioOnly = false;
};
// Inputs: titles need a picture each, made by the caller (`titleImage` writes it and returns
// the path). `infos` holds the probed source files by path.
QStringList ffmpegArguments(const Project &p, const Output &out, const QString &outputPath, const QHash<QString, MediaInfo> &infos,
	const std::function<QString(const Clip &)> &titleImage, QString *error);
// ffmpeg's -progress lines ("out_time_ms=…") → seconds rendered, or -1.
double progressSeconds(const QString &line);
QString timecode(double seconds, double fps); // 00:01:02:15

} // namespace VideoProject
