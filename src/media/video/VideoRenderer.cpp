#include "media/video/VideoRenderer.h"

#include "media/codec/AudioDecoder.h"
#include "media/codec/AudioEncoder.h"
#include "media/codec/MediaProbe.h"
#include "media/codec/MediaWriter.h"
#include "media/codec/VideoFrameReader.h"
#include "media/video/VideoAudioMix.h"
#include "media/video/VideoCompositor.h"
#include "studio/pixel/PixelDoc.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QImageReader>
#include <QSaveFile>
#include <QSet>

#include <cmath>
#include <memory>

using VideoProject::Clip;
using VideoProject::MediaInfo;
using VideoProject::Project;

namespace {
constexpr int kMixRate = 48000;

QSize evenSize(QSize s)
{
	return QSize(qMax(2, s.width() / 2 * 2), qMax(2, s.height() / 2 * 2));
}
} // namespace

QList<VideoRenderer::Format> VideoRenderer::formats()
{
	QList<Format> list;
	if (MediaCodec::bestMp4VideoCodec() != QMediaFormat::VideoCodec::Unspecified) {
		list << Format { QStringLiteral("mp4"), QCoreApplication::translate("VideoRenderer", "MP4 video"), true };
	}
	list << Format { QStringLiteral("gif"), QCoreApplication::translate("VideoRenderer", "Animated GIF"), true };
	list << Format { QStringLiteral("png"), QCoreApplication::translate("VideoRenderer", "PNG picture of the first frame"), true };
	for (const MediaCodec::AudioTarget &t : MediaCodec::audioTargets()) {
		list << Format { t.suffix, QCoreApplication::translate("VideoRenderer", "Sound only: %1").arg(t.label), false };
	}
	return list;
}

VideoRenderer::VideoRenderer(QObject *parent)
	: QObject(parent)
{
}

VideoRenderer::~VideoRenderer()
{
	qDeleteAll(m_previewReaders);
}

MediaInfo VideoRenderer::info(const QString &source)
{
	auto it = m_infos.find(source);
	if (it == m_infos.end()) {
		it = m_infos.insert(source, source.isEmpty() ? MediaInfo() : MediaCodec::probe(source));
	}
	return it.value();
}

void VideoRenderer::forget()
{
	m_infos.clear();
	m_sounds.clear();
	m_soundFailed.clear();
	m_pictures.clear();
	qDeleteAll(m_previewReaders);
	m_previewReaders.clear();
}

void VideoRenderer::probeAll(const Project &p)
{
	for (const Clip &c : p.clips) {
		if ((c.kind == Clip::Media || c.kind == Clip::Image) && !c.source.isEmpty()) {
			if (c.kind == Clip::Image && !m_infos.contains(c.source)) {
				MediaInfo i;
				i.isImage = true;
				m_infos.insert(c.source, i);
			} else {
				info(c.source);
			}
		}
	}
}

const AudioDsp::Buffer *VideoRenderer::sound(const QString &source)
{
	auto it = m_sounds.constFind(source);
	if (it != m_sounds.cend()) return &it.value();
	if (m_soundFailed.value(source)) return nullptr;
	AudioDsp::Buffer b;
	QString error;
	if (!MediaCodec::decodeAudio(source, &b, &error)) {
		m_soundFailed.insert(source, true);
		return nullptr;
	}
	return &m_sounds.insert(source, std::move(b)).value();
}

QImage VideoRenderer::picture(const QString &source)
{
	auto it = m_pictures.constFind(source);
	if (it != m_pictures.cend()) return it.value();
	QImageReader reader(source);
	reader.setAutoTransform(true);
	QImage img = reader.read();
	if (!img.isNull() && (img.width() > 4096 || img.height() > 4096)) img = img.scaled(4096, 4096, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	m_pictures.insert(source, img);
	return img;
}

QImage VideoRenderer::previewFrame(const Project &p, double t, QSize size)
{
	probeAll(p);
	return VideoCompositor::compose(
		p, t, size,
		[this](const Clip &c, double sourceSeconds) -> QImage {
			const MediaInfo mi = m_infos.value(c.source);
			if (c.kind == Clip::Image || mi.isImage) return picture(c.source);
			VideoFrameReader *reader = m_previewReaders.value(c.source);
			if (!reader) {
				reader = new VideoFrameReader(this);
				QString error;
				if (!reader->open(c.source, &error)) {
					delete reader;
					return QImage();
				}
				m_previewReaders.insert(c.source, reader);
			}
			return reader->frameAt(sourceSeconds);
		},
		m_infos);
}

AudioDsp::Buffer VideoRenderer::mixSound(const Project &p, double from, double to, const std::function<bool(double)> &progress, bool *cancelled)
{
	// Decode every source with sound first (they are cached for the next export).
	QStringList sources;
	for (const Clip &c : p.clips) {
		if (VideoAudioMix::isAudible(p, c, m_infos.value(c.source)) && !sources.contains(c.source)) sources << c.source;
	}
	for (int i = 0; i < sources.size(); ++i) {
		if (progress && !progress(double(i) / qMax<qsizetype>(1, sources.size()))) {
			*cancelled = true;
			return {};
		}
		sound(sources[i]);
	}
	return VideoAudioMix::mix(p, from, to, kMixRate, [this](const QString &s) { return sound(s); }, m_infos);
}

bool VideoRenderer::render(const Project &p, const Output &out, const QString &path, const std::function<bool(double)> &progress, QString *error)
{
	probeAll(p);
	const double from = qMax(0.0, out.from);
	const double to = out.to < 0 ? p.duration() : qMin(out.to, p.duration());
	const QString suffix = out.suffix.toLower();
	if (to - from <= 0 && suffix != QLatin1String("png")) {
		*error = tr("Nothing to render: the timeline is empty");
		return false;
	}
	const QSize size = evenSize(out.size.isValid() && !out.size.isEmpty() ? out.size : QSize(p.width, p.height));
	bool cancelled = false;
	// The sound decoding takes the first fifth of the progress bar, the pictures the rest.
	const auto stage = [&progress](double a, double b) {
		return [progress, a, b](double f) { return !progress || progress(a + (b - a) * qBound(0.0, f, 1.0)); };
	};

	if (MediaCodec::canWriteAudio(suffix) && suffix != QLatin1String("png")) {
		AudioDsp::Buffer mixed = mixSound(p, from, to, stage(0, 0.5), &cancelled);
		if (cancelled) {
			*error = tr("Cancelled");
			return false;
		}
		const double seconds = qMax(0.01, to - from);
		return MediaCodec::encodeAudio(path, mixed, error, 256, 16, [&](double s) { return stage(0.5, 1)(s / seconds); });
	}

	if (suffix == QLatin1String("png") || suffix == QLatin1String("jpg")) {
		const QImage img = previewFrame(p, from, size);
		if (!img.save(path)) {
			*error = tr("Could not write %1").arg(QFileInfo(path).fileName());
			return false;
		}
		return true;
	}

	// Pictures in order: one reader per video clip, started where the clip first shows.
	QHash<QString, VideoFrameReader *> readers; // by clip id
	QSet<QString> unreadable;
	std::unique_ptr<QObject> readerOwner(new QObject);
	const auto sourcePicture = [&](const Clip &c, double sourceSeconds) -> QImage {
		const MediaInfo mi = m_infos.value(c.source);
		if (c.kind == Clip::Image || mi.isImage) return picture(c.source);
		VideoFrameReader *reader = readers.value(c.id);
		if (!reader) {
			if (unreadable.contains(c.id)) return QImage();
			reader = new VideoFrameReader(readerOwner.get());
			QString e;
			if (!reader->open(c.source, &e)) {
				unreadable.insert(c.id);
				return QImage();
			}
			reader->start(sourceSeconds);
			readers.insert(c.id, reader);
		}
		return reader->frameFor(sourceSeconds);
	};

	if (suffix == QLatin1String("gif")) {
		// GIF: at most 15 frames a second and 640 pixels wide keeps the file reasonable.
		const double fps = qMin(p.fps, out.maxFps > 0 ? out.maxFps : 15.0);
		QSize gifSize = size;
		if (gifSize.width() > 640) gifSize = evenSize(QSize(640, int(640.0 * size.height() / size.width())));
		const qint64 count = qMax<qint64>(1, qint64(std::ceil((to - from) * fps)));
		if (count > 3000) {
			*error = tr("A GIF this long would be huge; export at most 200 seconds, or choose MP4");
			return false;
		}
		PixelDoc::Document doc;
		doc.width = gifSize.width();
		doc.height = gifSize.height();
		doc.fps = qMax(1, int(std::lround(fps)));
		doc.layers << PixelDoc::Layer { QStringLiteral("Video") };
		for (qint64 i = 0; i < count; ++i) {
			if (progress && !progress(double(i) / count)) {
				*error = tr("Cancelled");
				return false;
			}
			const QImage frame = VideoCompositor::compose(p, from + i / fps, gifSize, sourcePicture, m_infos);
			doc.frames << QList<QImage> { frame.convertToFormat(QImage::Format_ARGB32) };
		}
		QSaveFile f(path);
		if (!f.open(QIODevice::WriteOnly) || f.write(PixelDoc::toGif(doc)) < 0 || !f.commit()) {
			*error = f.errorString();
			return false;
		}
		return true;
	}

	if (suffix != QLatin1String("mp4")) {
		*error = tr("RYTE cannot export .%1 here").arg(suffix);
		return false;
	}
	const QMediaFormat::VideoCodec codec = MediaCodec::bestMp4VideoCodec();
	if (codec == QMediaFormat::VideoCodec::Unspecified) {
		*error = tr("This computer has no MP4 video encoder; export a GIF or the sound instead");
		return false;
	}
	bool anySound = false;
	for (const Clip &c : p.clips) anySound = anySound || VideoAudioMix::isAudible(p, c, m_infos.value(c.source));
	AudioDsp::Buffer mixed;
	if (anySound) {
		mixed = mixSound(p, from, to, stage(0, 0.2), &cancelled);
		if (cancelled) {
			*error = tr("Cancelled");
			return false;
		}
	}
	const double fps = out.maxFps > 0 ? qMin(p.fps, out.maxFps) : p.fps;
	const qint64 count = qMax<qint64>(1, qint64(std::ceil((to - from) * fps)));
	MediaCodec::WriterSettings s;
	s.path = path;
	s.container = QMediaFormat::MPEG4;
	s.videoCodec = codec;
	s.audioCodec = anySound ? QMediaFormat::AudioCodec::AAC : QMediaFormat::AudioCodec::Unspecified;
	s.size = size;
	s.fps = fps;
	const double bitsPerPixel = 0.03 + qBound(0, out.quality, 100) / 100.0 * 0.17;
	s.videoBitRate = int(qBound(300000.0, size.width() * size.height() * fps * bitsPerPixel, 120000000.0));
	s.sampleRate = kMixRate;
	s.channels = 2;
	s.audioBitRate = 192000;
	qint64 soundAt = 0;
	const double seconds = to - from;
	return MediaCodec::writeMedia(
		s,
		[&](qint64 index, QImage *frame) {
			if (index >= count) return false;
			*frame = VideoCompositor::compose(p, from + index / fps, size, sourcePicture, m_infos);
			return true;
		},
		anySound ? MediaCodec::SoundSource([&](AudioDsp::Buffer *chunk) {
			if (soundAt >= mixed.frames()) return false;
			const qint64 n = qMin<qint64>(kMixRate / 2, mixed.frames() - soundAt);
			*chunk = AudioDsp::slice(mixed, { soundAt, soundAt + n });
			soundAt += n;
			return true;
		})
				 : MediaCodec::SoundSource(),
		[&](double done) { return stage(anySound ? 0.2 : 0, 1)(done / qMax(0.01, seconds)); }, error);
}
