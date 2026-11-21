#include "media/video/VideoProject.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace VideoProject {

namespace {

bool isVisual(const Project &p, const Clip &c)
{
	if (c.track < 0 || c.track >= p.tracks.size() || p.tracks[c.track].kind != Track::Video || p.tracks[c.track].hidden) {
		return false;
	}
	return true;
}

} // namespace

double Project::duration() const
{
	double d = 0;
	for (const Clip &c : clips) {
		d = qMax(d, c.end());
	}
	return d;
}

int Project::clipIndex(const QString &id) const
{
	for (int i = 0; i < clips.size(); ++i) {
		if (clips[i].id == id) {
			return i;
		}
	}
	return -1;
}

QString newId()
{
	return QUuid::createUuid().toString(QUuid::Id128).left(12);
}

Project makeNew()
{
	Project p;
	p.tracks = { Track { Track::Video, QStringLiteral("V1") }, Track { Track::Video, QStringLiteral("V2") }, Track { Track::Audio, QStringLiteral("A1") },
		Track { Track::Audio, QStringLiteral("A2") } };
	return p;
}

QByteArray toJson(const Project &p, const QString &folder)
{
	QJsonArray tracks, clips, markers;
	for (const Track &t : p.tracks) {
		tracks.append(QJsonObject { { "kind", t.kind == Track::Video ? "video" : "audio" }, { "name", t.name }, { "muted", t.muted }, { "hidden", t.hidden },
			{ "volume", t.volume } });
	}
	static const char *kinds[] = { "media", "title", "color", "image" };
	for (const Clip &c : p.clips) {
		QString source = c.source;
		if (!source.isEmpty() && !folder.isEmpty() && QFileInfo(source).isAbsolute()) {
			const QString rel = QDir(folder).relativeFilePath(source);
			if (!rel.startsWith(QLatin1String("../../../"))) {
				source = rel; // the project moves with its media
			}
		}
		clips.append(QJsonObject { { "id", c.id }, { "kind", kinds[int(c.kind)] }, { "track", c.track }, { "source", source }, { "in", c.in }, { "out", c.out },
			{ "start", c.start }, { "speed", c.speed }, { "volume", c.volume }, { "opacity", c.opacity }, { "x", c.x }, { "y", c.y }, { "scale", c.scale },
			{ "rotation", c.rotation }, { "fadeIn", c.fadeIn }, { "fadeOut", c.fadeOut }, { "brightness", c.brightness }, { "contrast", c.contrast },
			{ "saturation", c.saturation }, { "blur", c.blur }, { "grayscale", c.grayscale }, { "muted", c.muted }, { "text", c.text }, { "fontSize", c.fontSize },
			{ "color", c.color.name(QColor::HexArgb) }, { "background", c.background.name(QColor::HexArgb) } });
	}
	for (double m : p.markers) markers.append(m);
	return QJsonDocument(QJsonObject { { "formatVersion", kFormatVersion }, { "width", p.width }, { "height", p.height }, { "fps", p.fps },
							 { "background", p.background.name() }, { "tracks", tracks }, { "clips", clips }, { "markers", markers } })
		.toJson(QJsonDocument::Indented);
}

bool fromJson(const QByteArray &json, const QString &folder, Project *out, QString *error)
{
	if (json.size() > 32 * 1024 * 1024) {
		*error = QStringLiteral("The project is larger than 32 MB");
		return false;
	}
	QJsonParseError pe;
	const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
	if (!doc.isObject()) {
		*error = pe.errorString();
		return false;
	}
	const QJsonObject o = doc.object();
	if (o.value(QStringLiteral("formatVersion")).toInt() > kFormatVersion) {
		*error = QStringLiteral("The project was made by a newer RYTE");
		return false;
	}
	Project p;
	p.width = qBound(16, o.value(QStringLiteral("width")).toInt(1920), 8192);
	p.height = qBound(16, o.value(QStringLiteral("height")).toInt(1080), 8192);
	p.width -= p.width % 2; // H.264 needs even sizes
	p.height -= p.height % 2;
	p.fps = qBound(1.0, o.value(QStringLiteral("fps")).toDouble(30), 240.0);
	p.background = QColor(o.value(QStringLiteral("background")).toString(QStringLiteral("#000000")));
	for (const QJsonValue &v : o.value(QStringLiteral("tracks")).toArray()) {
		const QJsonObject t = v.toObject();
		Track tr;
		tr.kind = t.value(QStringLiteral("kind")).toString() == QLatin1String("audio") ? Track::Audio : Track::Video;
		tr.name = t.value(QStringLiteral("name")).toString().left(40);
		tr.muted = t.value(QStringLiteral("muted")).toBool();
		tr.hidden = t.value(QStringLiteral("hidden")).toBool();
		tr.volume = qBound(0.0, t.value(QStringLiteral("volume")).toDouble(1), 8.0);
		p.tracks << tr;
		if (p.tracks.size() >= 32) break;
	}
	if (p.tracks.isEmpty()) {
		p.tracks = makeNew().tracks;
	}
	static const QStringList kinds { QStringLiteral("media"), QStringLiteral("title"), QStringLiteral("color"), QStringLiteral("image") };
	for (const QJsonValue &v : o.value(QStringLiteral("clips")).toArray()) {
		const QJsonObject j = v.toObject();
		Clip c;
		c.id = j.value(QStringLiteral("id")).toString(newId());
		c.kind = Clip::Kind(qMax(0, int(kinds.indexOf(j.value(QStringLiteral("kind")).toString()))));
		c.track = qBound(0, j.value(QStringLiteral("track")).toInt(), int(p.tracks.size()) - 1);
		c.source = j.value(QStringLiteral("source")).toString();
		if (!c.source.isEmpty() && QFileInfo(c.source).isRelative() && !folder.isEmpty()) {
			c.source = QDir::cleanPath(QDir(folder).filePath(c.source));
		}
		c.in = qMax(0.0, j.value(QStringLiteral("in")).toDouble());
		c.out = qMax(c.in + 0.01, j.value(QStringLiteral("out")).toDouble(c.in + 5));
		c.start = qMax(0.0, j.value(QStringLiteral("start")).toDouble());
		c.speed = qBound(0.1, j.value(QStringLiteral("speed")).toDouble(1), 16.0);
		c.volume = qBound(0.0, j.value(QStringLiteral("volume")).toDouble(1), 8.0);
		c.opacity = qBound(0.0, j.value(QStringLiteral("opacity")).toDouble(1), 1.0);
		c.x = j.value(QStringLiteral("x")).toDouble();
		c.y = j.value(QStringLiteral("y")).toDouble();
		c.scale = qBound(0.01, j.value(QStringLiteral("scale")).toDouble(1), 20.0);
		c.rotation = j.value(QStringLiteral("rotation")).toDouble();
		c.fadeIn = qMax(0.0, j.value(QStringLiteral("fadeIn")).toDouble());
		c.fadeOut = qMax(0.0, j.value(QStringLiteral("fadeOut")).toDouble());
		c.brightness = qBound(-1.0, j.value(QStringLiteral("brightness")).toDouble(), 1.0);
		c.contrast = qBound(0.0, j.value(QStringLiteral("contrast")).toDouble(1), 3.0);
		c.saturation = qBound(0.0, j.value(QStringLiteral("saturation")).toDouble(1), 3.0);
		c.blur = qBound(0.0, j.value(QStringLiteral("blur")).toDouble(), 50.0);
		c.grayscale = j.value(QStringLiteral("grayscale")).toBool();
		c.muted = j.value(QStringLiteral("muted")).toBool();
		c.text = j.value(QStringLiteral("text")).toString().left(2000);
		c.fontSize = qBound(4.0, j.value(QStringLiteral("fontSize")).toDouble(64), 1000.0);
		c.color = QColor(j.value(QStringLiteral("color")).toString(QStringLiteral("#ffffffff")));
		c.background = QColor(j.value(QStringLiteral("background")).toString(QStringLiteral("#00000000")));
		p.clips << c;
		if (p.clips.size() >= 5000) break;
	}
	for (const QJsonValue &v : o.value(QStringLiteral("markers")).toArray()) p.markers << v.toDouble();
	*out = p;
	return true;
}

bool split(Project &p, const QString &clipId, double at, QString *newClip)
{
	const int i = p.clipIndex(clipId);
	if (i < 0) return false;
	Clip &a = p.clips[i];
	if (at <= a.start + 0.01 || at >= a.end() - 0.01) return false;
	Clip b = a;
	b.id = newId();
	const double sourceAt = a.in + (at - a.start) * a.speed;
	a.out = sourceAt;
	a.fadeOut = 0;
	b.in = sourceAt;
	b.start = at;
	b.fadeIn = 0;
	p.clips.insert(i + 1, b);
	if (newClip) *newClip = b.id;
	return true;
}

void removeGap(Project &p, int track, double at)
{
	// The gap is from the end of the last clip before `at` to the first clip after it.
	double gapStart = 0, gapEnd = 1e300;
	for (const Clip &c : p.clips) {
		if (c.track != track) continue;
		if (c.end() <= at) gapStart = qMax(gapStart, c.end());
		if (c.start >= at) gapEnd = qMin(gapEnd, c.start);
		if (c.start < at && c.end() > at) return; // not a gap
	}
	if (gapEnd >= 1e299) return;
	const double shift = gapEnd - gapStart;
	for (Clip &c : p.clips) {
		if (c.track == track && c.start >= gapEnd - 1e-9) c.start -= shift;
	}
}

QList<int> clipsAt(const Project &p, double t)
{
	QList<int> out;
	for (int i = 0; i < p.clips.size(); ++i) {
		const Clip &c = p.clips[i];
		if (isVisual(p, c) && t >= c.start && t < c.end()) out << i;
	}
	std::stable_sort(out.begin(), out.end(), [&p](int a, int b) { return p.clips[a].track < p.clips[b].track; });
	return out;
}

QString timecode(double seconds, double fps)
{
	seconds = qMax(0.0, seconds);
	const qint64 frames = qint64(std::floor(seconds * fps + 1e-6));
	const int f = int(frames % qint64(std::lround(fps)));
	const qint64 total = qint64(std::floor(seconds));
	return QStringLiteral("%1:%2:%3:%4").arg(total / 3600, 2, 10, QLatin1Char('0')).arg((total / 60) % 60, 2, 10, QLatin1Char('0')).arg(total % 60, 2, 10, QLatin1Char('0')).arg(f, 2, 10, QLatin1Char('0'));
}

} // namespace VideoProject
