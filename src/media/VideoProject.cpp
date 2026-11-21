#include "media/VideoProject.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QUuid>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace VideoProject {

namespace {

QString num(double v)
{
	QString s = QString::number(v, 'f', 4);
	while (s.contains(QLatin1Char('.')) && (s.endsWith(QLatin1Char('0')) || s.endsWith(QLatin1Char('.')))) {
		s.chop(1);
	}
	return s.isEmpty() || s == QLatin1String("-0") ? QStringLiteral("0") : s;
}

QString ffColor(const QColor &c)
{
	return QStringLiteral("0x%1@%2").arg(c.name().mid(1).toUpper(), num(c.alphaF()));
}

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

MediaInfo parseProbe(const QString &text)
{
	MediaInfo m;
	static const QRegularExpression duration(QStringLiteral("Duration: (\\d+):(\\d+):(\\d+(?:\\.\\d+)?)"));
	static const QRegularExpression video(QStringLiteral("Stream #[^\\n]*Video: ([a-z0-9_]+)[^\\n]*?, (\\d{2,5})x(\\d{2,5})"));
	static const QRegularExpression fps(QStringLiteral("([0-9.]+) fps"));
	const auto d = duration.match(text);
	if (d.hasMatch()) {
		m.duration = d.captured(1).toDouble() * 3600 + d.captured(2).toDouble() * 60 + d.captured(3).toDouble();
	}
	const auto v = video.match(text);
	if (v.hasMatch()) {
		m.hasVideo = true;
		m.width = v.captured(2).toInt();
		m.height = v.captured(3).toInt();
		const QString codec = v.captured(1);
		static const QStringList stills { QStringLiteral("png"), QStringLiteral("mjpeg"), QStringLiteral("bmp"), QStringLiteral("webp"), QStringLiteral("tiff"),
			QStringLiteral("jpegls") };
		m.isImage = stills.contains(codec) && (!d.hasMatch() || m.duration <= 0.05);
		const auto f = fps.match(text.mid(v.capturedStart()));
		if (f.hasMatch()) m.fps = f.captured(1).toDouble();
	}
	m.hasAudio = text.contains(QRegularExpression(QStringLiteral("Stream #[^\\n]*Audio:")));
	return m;
}

MediaInfo probe(const QString &ffmpeg, const QString &file)
{
	QProcess p;
	p.start(ffmpeg, { QStringLiteral("-hide_banner"), QStringLiteral("-i"), file });
	p.waitForFinished(20000);
	return parseProbe(QString::fromLocal8Bit(p.readAllStandardError()));
}

double progressSeconds(const QString &line)
{
	if (line.startsWith(QLatin1String("out_time_ms=")) || line.startsWith(QLatin1String("out_time_us="))) {
		bool ok = false;
		const double us = line.mid(12).trimmed().toDouble(&ok);
		return ok ? us / 1e6 : -1;
	}
	return -1;
}

QString timecode(double seconds, double fps)
{
	seconds = qMax(0.0, seconds);
	const qint64 frames = qint64(std::floor(seconds * fps + 1e-6));
	const int f = int(frames % qint64(std::lround(fps)));
	const qint64 total = qint64(std::floor(seconds));
	return QStringLiteral("%1:%2:%3:%4").arg(total / 3600, 2, 10, QLatin1Char('0')).arg((total / 60) % 60, 2, 10, QLatin1Char('0')).arg(total % 60, 2, 10, QLatin1Char('0')).arg(f, 2, 10, QLatin1Char('0'));
}

QStringList ffmpegArguments(const Project &p, const Output &out, const QString &outputPath, const QHash<QString, MediaInfo> &infos,
	const std::function<QString(const Clip &)> &titleImage, QString *error)
{
	const double from = qMax(0.0, out.from);
	const double to = out.to < 0 ? qMax(p.duration(), from + 0.04) : out.to;
	const double total = to - from;
	if (total <= 0) {
		*error = QStringLiteral("Nothing to render");
		return {};
	}
	const int W = p.width, H = p.height;
	QStringList args { QStringLiteral("-hide_banner"), QStringLiteral("-y") };
	QStringList graph;
	QStringList audioLabels;
	int input = 0;
	QString base = QStringLiteral("base0");
	graph << QStringLiteral("color=c=%1:s=%2x%3:r=%4:d=%5,format=rgba[base0]").arg(ffColor(p.background)).arg(W).arg(H).arg(num(p.fps), num(total));

	// Clips in drawing order: by track, then by time.
	QList<int> order;
	for (int i = 0; i < p.clips.size(); ++i) order << i;
	std::stable_sort(order.begin(), order.end(), [&p](int a, int b) {
		return p.clips[a].track != p.clips[b].track ? p.clips[a].track < p.clips[b].track : p.clips[a].start < p.clips[b].start;
	});
	int layer = 0;
	for (int i : order) {
		Clip c = p.clips[i];
		if (c.end() <= from || c.start >= to) continue;
		// A clip that starts before the rendered part begins later in its source.
		if (c.start < from) {
			c.in += (from - c.start) * c.speed;
			c.fadeIn = 0;
			c.start = from;
		}
		const double dur = qMin(c.end(), to) - c.start;
		if (dur <= 0.001) continue;
		const double srcLen = dur * c.speed;
		const Track &track = p.tracks.value(c.track);
		const MediaInfo info = infos.value(c.source);
		const bool visual = track.kind == Track::Video && !track.hidden && c.kind != Clip::Media ? true : (track.kind == Track::Video && !track.hidden && info.hasVideo);
		const bool sound = c.kind == Clip::Media && info.hasAudio && !c.muted && !track.muted && c.volume > 0 && track.volume > 0;
		int inputIndex = -1;
		if (c.kind == Clip::Media) {
			if (c.source.isEmpty() || (!info.hasVideo && !info.hasAudio)) continue;
			if (info.isImage) {
				args << QStringLiteral("-loop") << QStringLiteral("1") << QStringLiteral("-t") << num(srcLen) << QStringLiteral("-i") << c.source;
			} else {
				args << QStringLiteral("-ss") << num(c.in) << QStringLiteral("-t") << num(srcLen) << QStringLiteral("-i") << c.source;
			}
			inputIndex = input++;
		} else if (c.kind == Clip::Image || c.kind == Clip::Title) {
			const QString file = c.kind == Clip::Title ? (titleImage ? titleImage(c) : QString()) : c.source;
			if (file.isEmpty()) continue;
			args << QStringLiteral("-loop") << QStringLiteral("1") << QStringLiteral("-t") << num(srcLen) << QStringLiteral("-i") << file;
			inputIndex = input++;
		}
		const QString shift = num(c.start - from);
		if (visual && !out.audioOnly) {
			QStringList f;
			if (c.kind == Clip::Color) {
				f << QStringLiteral("color=c=%1:s=%2x%3:r=%4:d=%5").arg(ffColor(c.color)).arg(W).arg(H).arg(num(p.fps), num(dur));
			} else {
				f << QStringLiteral("[%1:v]setpts=(PTS-STARTPTS)/%2").arg(inputIndex).arg(num(c.speed));
				f << QStringLiteral("fps=%1").arg(num(p.fps));
				// Fit inside the frame, then the clip's own scale.
				f << QStringLiteral("scale=w=%1:h=%2:force_original_aspect_ratio=decrease").arg(qMax(2, int(W * c.scale) / 2 * 2)).arg(qMax(2, int(H * c.scale) / 2 * 2));
			}
			f << QStringLiteral("format=rgba");
			if (c.brightness != 0 || c.contrast != 1 || c.saturation != 1) {
				f << QStringLiteral("eq=brightness=%1:contrast=%2:saturation=%3").arg(num(c.brightness), num(c.contrast), num(c.saturation));
			}
			if (c.grayscale) f << QStringLiteral("hue=s=0");
			if (c.blur > 0) f << QStringLiteral("boxblur=%1").arg(num(c.blur));
			if (c.rotation != 0) {
				const QString rad = num(c.rotation * M_PI / 180);
				f << QStringLiteral("rotate=%1:c=none:ow=rotw(%1):oh=roth(%1)").arg(rad);
			}
			if (c.opacity < 1) f << QStringLiteral("colorchannelmixer=aa=%1").arg(num(c.opacity));
			if (c.fadeIn > 0) f << QStringLiteral("fade=t=in:st=0:d=%1:alpha=1").arg(num(qMin(c.fadeIn, dur)));
			if (c.fadeOut > 0) f << QStringLiteral("fade=t=out:st=%1:d=%2:alpha=1").arg(num(qMax(0.0, dur - c.fadeOut)), num(qMin(c.fadeOut, dur)));
			f << QStringLiteral("setpts=PTS+%1/TB").arg(shift);
			const QString label = QStringLiteral("v%1").arg(layer);
			graph << f.join(QLatin1Char(',')) + QStringLiteral("[%1]").arg(label);
			const QString next = QStringLiteral("base%1").arg(layer + 1);
			graph << QStringLiteral("[%1][%2]overlay=x=(W-w)/2+%3:y=(H-h)/2+%4:eof_action=pass:enable='between(t,%5,%6)'[%7]")
						 .arg(base, label, num(c.x), num(c.y), shift, num(c.start - from + dur), next);
			base = next;
			++layer;
		}
		if (sound) {
			QStringList a;
			a << QStringLiteral("[%1:a]asetpts=PTS-STARTPTS").arg(inputIndex);
			// atempo takes 0.5–2 per stage.
			double s = c.speed;
			while (s > 2.0) {
				a << QStringLiteral("atempo=2");
				s /= 2;
			}
			while (s < 0.5) {
				a << QStringLiteral("atempo=0.5");
				s /= 0.5;
			}
			if (std::fabs(s - 1) > 1e-6) a << QStringLiteral("atempo=%1").arg(num(s));
			a << QStringLiteral("aformat=sample_rates=48000:channel_layouts=stereo");
			a << QStringLiteral("volume=%1").arg(num(c.volume * track.volume));
			if (c.fadeIn > 0) a << QStringLiteral("afade=t=in:st=0:d=%1").arg(num(qMin(c.fadeIn, dur)));
			if (c.fadeOut > 0) a << QStringLiteral("afade=t=out:st=%1:d=%2").arg(num(qMax(0.0, dur - c.fadeOut)), num(qMin(c.fadeOut, dur)));
			a << QStringLiteral("adelay=%1:all=1").arg(qint64(std::llround((c.start - from) * 1000)));
			const QString label = QStringLiteral("a%1").arg(audioLabels.size());
			graph << a.join(QLatin1Char(',')) + QStringLiteral("[%1]").arg(label);
			audioLabels << QLatin1Char('[') + label + QLatin1Char(']');
		}
	}
	// The picture, at the output size.
	QString video = base;
	const bool scaled = out.width > 0 && out.height > 0 && (out.width != W || out.height != H);
	const QString container = out.container.toLower();
	if (!out.audioOnly) {
		QStringList f { QStringLiteral("[%1]").arg(base) };
		QString chain;
		if (scaled) chain += QStringLiteral("scale=%1:%2,").arg(out.width / 2 * 2).arg(out.height / 2 * 2);
		if (container == QLatin1String("gif")) {
			graph << QStringLiteral("[%1]%2fps=%3,split[g1][g2]").arg(base, chain, num(qMin(p.fps, 20.0)));
			graph << QStringLiteral("[g1]palettegen=stats_mode=diff[pal]");
			graph << QStringLiteral("[g2][pal]paletteuse=dither=bayer:bayer_scale=4[vout]");
		} else if (container == QLatin1String("png") || container == QLatin1String("jpg")) {
			graph << QStringLiteral("[%1]%2format=rgba[vout]").arg(base, chain);
		} else {
			graph << QStringLiteral("[%1]%2format=yuv420p[vout]").arg(base, chain);
		}
		video = QStringLiteral("vout");
	}
	if (audioLabels.isEmpty()) {
		graph << QStringLiteral("anullsrc=r=48000:cl=stereo,atrim=0:%1[aout]").arg(num(total));
	} else if (audioLabels.size() == 1) {
		graph << QStringLiteral("%1atrim=0:%2[aout]").arg(audioLabels.first(), num(total));
	} else {
		graph << QStringLiteral("%1amix=inputs=%2:normalize=0:duration=longest,atrim=0:%3[aout]").arg(audioLabels.join(QString())).arg(audioLabels.size()).arg(num(total));
	}
	args << QStringLiteral("-filter_complex") << graph.join(QLatin1Char(';'));
	if (container == QLatin1String("png") || container == QLatin1String("jpg")) {
		args << QStringLiteral("-map") << QStringLiteral("[vout]") << QStringLiteral("-frames:v") << QStringLiteral("1") << QStringLiteral("-update") << QStringLiteral("1");
	} else if (container == QLatin1String("gif")) {
		args << QStringLiteral("-map") << QStringLiteral("[vout]") << QStringLiteral("-loop") << QStringLiteral("0");
	} else if (out.audioOnly || container == QLatin1String("mp3") || container == QLatin1String("wav") || container == QLatin1String("m4a")) {
		args << QStringLiteral("-map") << QStringLiteral("[aout]");
		if (container == QLatin1String("mp3")) args << QStringLiteral("-c:a") << QStringLiteral("libmp3lame") << QStringLiteral("-b:a") << QStringLiteral("256k");
		else if (container == QLatin1String("m4a")) args << QStringLiteral("-c:a") << QStringLiteral("aac") << QStringLiteral("-b:a") << QStringLiteral("256k");
	} else {
		args << QStringLiteral("-map") << QStringLiteral("[vout]") << QStringLiteral("-map") << QStringLiteral("[aout]");
		if (container == QLatin1String("webm")) {
			args << QStringLiteral("-c:v") << QStringLiteral("libvpx-vp9") << QStringLiteral("-crf") << QString::number(qBound(0, out.crf + 10, 63)) << QStringLiteral("-b:v")
				 << QStringLiteral("0") << QStringLiteral("-row-mt") << QStringLiteral("1") << QStringLiteral("-c:a") << QStringLiteral("libopus") << QStringLiteral("-b:a")
				 << QStringLiteral("160k");
		} else {
			args << QStringLiteral("-c:v") << QStringLiteral("libx264") << QStringLiteral("-preset") << out.preset << QStringLiteral("-crf") << QString::number(qBound(0, out.crf, 51))
				 << QStringLiteral("-c:a") << QStringLiteral("aac") << QStringLiteral("-b:a") << QStringLiteral("192k") << QStringLiteral("-movflags") << QStringLiteral("+faststart");
		}
		args << QStringLiteral("-r") << num(p.fps);
	}
	if (container != QLatin1String("png") && container != QLatin1String("jpg")) {
		args << QStringLiteral("-t") << num(total);
	}
	args << outputPath;
	Q_UNUSED(video);
	return args;
}

} // namespace VideoProject
