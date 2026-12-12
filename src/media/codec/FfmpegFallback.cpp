#include "media/codec/FfmpegFallback.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibraryInfo>
#include <QPluginLoader>
#include <QProcess>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryFile>

#include <cmath>

namespace MediaCodec::FfmpegFallback {
namespace {
QString message(const char *source) { return QCoreApplication::translate("MediaCodec", source); }

QString muxer(QMediaFormat::FileFormat format)
{
	switch (format) {
	case QMediaFormat::MPEG4: return QStringLiteral("mp4");
	case QMediaFormat::QuickTime: return QStringLiteral("mov");
	case QMediaFormat::Matroska: return QStringLiteral("matroska");
	case QMediaFormat::WebM: return QStringLiteral("webm");
	case QMediaFormat::AVI: return QStringLiteral("avi");
	case QMediaFormat::WMV: case QMediaFormat::WMA: return QStringLiteral("asf");
	case QMediaFormat::Ogg: return QStringLiteral("ogg");
	case QMediaFormat::Mpeg4Audio: return QStringLiteral("ipod");
	case QMediaFormat::AAC: return QStringLiteral("adts");
	case QMediaFormat::MP3: return QStringLiteral("mp3");
	case QMediaFormat::FLAC: return QStringLiteral("flac");
	case QMediaFormat::Wave: return QStringLiteral("wav");
	default: return {};
	}
}
const QSet<QString> &encoders()
{
	static const QSet<QString> found = [] {
		QSet<QString> result;
		QProcess process;
		process.start(executable(QStringLiteral("ffmpeg")), {QStringLiteral("-hide_banner"), QStringLiteral("-encoders")});
		if (!process.waitForFinished(5000) || process.exitCode() != 0) { process.kill(); process.waitForFinished(); return result; }
		for (const auto &line : process.readAllStandardOutput().split('\n')) {
			const auto fields = line.simplified().split(' ');
			if (fields.size() > 1 && fields[0].size() == 6 && (fields[0][0] == 'A' || fields[0][0] == 'V')) result.insert(QString::fromLatin1(fields[1]));
		}
		return result;
	}();
	return found;
}
QString choose(std::initializer_list<const char *> names)
{
	for (const auto *name : names) if (encoders().contains(QString::fromLatin1(name))) return QString::fromLatin1(name);
	return {};
}
QString audioEncoder(QMediaFormat::AudioCodec codec)
{
	switch (codec) {
	case QMediaFormat::AudioCodec::MP3: return choose({"libmp3lame", "mp3"});
	case QMediaFormat::AudioCodec::AAC: return choose({"aac"});
	case QMediaFormat::AudioCodec::AC3: return choose({"ac3"});
	case QMediaFormat::AudioCodec::EAC3: return choose({"eac3"});
	case QMediaFormat::AudioCodec::FLAC: return choose({"flac"});
	case QMediaFormat::AudioCodec::Opus: return choose({"libopus"});
	case QMediaFormat::AudioCodec::Vorbis: return choose({"libvorbis"});
	case QMediaFormat::AudioCodec::Wave: return choose({"pcm_s16le"});
	case QMediaFormat::AudioCodec::WMA: return choose({"wmav2"});
	case QMediaFormat::AudioCodec::ALAC: return choose({"alac"});
	default: return {};
	}
}
QString videoEncoder(QMediaFormat::VideoCodec codec)
{
	switch (codec) {
	case QMediaFormat::VideoCodec::H264: return choose({"libx264"});
	case QMediaFormat::VideoCodec::H265: return choose({"libx265"});
	case QMediaFormat::VideoCodec::MPEG1: return choose({"mpeg1video"});
	case QMediaFormat::VideoCodec::MPEG2: return choose({"mpeg2video"});
	case QMediaFormat::VideoCodec::MPEG4: return choose({"mpeg4"});
	case QMediaFormat::VideoCodec::VP8: return choose({"libvpx"});
	case QMediaFormat::VideoCodec::VP9: return choose({"libvpx-vp9"});
	case QMediaFormat::VideoCodec::AV1: return choose({"libsvtav1", "libaom-av1"});
	case QMediaFormat::VideoCodec::Theora: return choose({"libtheora"});
	case QMediaFormat::VideoCodec::WMV: return choose({"wmv2"});
	case QMediaFormat::VideoCodec::MotionJPEG: return choose({"mjpeg"});
	default: return {};
	}
}
}

QString executable(const QString &name)
{
	QString path = QStandardPaths::findExecutable(name);
#ifdef Q_OS_MACOS
	if (path.isEmpty()) path = QStandardPaths::findExecutable(name, {QStringLiteral("/opt/homebrew/bin"), QStringLiteral("/usr/local/bin")});
#endif
	return path;
}
bool needed()
{
	static const bool result = [] {
		const auto backend = qgetenv("QT_MEDIA_BACKEND");
		if (!backend.isEmpty() && backend != "ffmpeg") return true;
		auto hasFfmpeg = [](const QJsonObject &meta) {
			return meta.value("MetaData").toObject().value("Keys").toArray().contains(QStringLiteral("ffmpeg"));
		};
		for (const auto &plugin : QPluginLoader::staticPlugins()) if (hasFfmpeg(plugin.metaData())) return false;
		QStringList paths = QCoreApplication::libraryPaths();
		paths << QLibraryInfo::path(QLibraryInfo::PluginsPath);
		for (const auto &path : paths) {
			const QDir directory(QDir(path).filePath(QStringLiteral("multimedia")));
			for (const auto &file : directory.entryList(QDir::Files)) {
				QPluginLoader loader(directory.filePath(file));
				if (hasFfmpeg(loader.metaData())) return false;
			}
		}
		return true;
	}();
	return result;
}
bool canEncode(QMediaFormat::FileFormat container, QMediaFormat::AudioCodec audio, QMediaFormat::VideoCodec video)
{
	if (executable(QStringLiteral("ffmpeg")).isEmpty() || muxer(container).isEmpty()) return false;
	return (audio == QMediaFormat::AudioCodec::Unspecified || !audioEncoder(audio).isEmpty())
		&& (video == QMediaFormat::VideoCodec::Unspecified || !videoEncoder(video).isEmpty());
}
MediaInfo probe(const QString &path, QString *error, int timeoutMs, int *videoStream)
{
	MediaInfo info;
	if (videoStream) *videoStream = -1;
	QProcess process;
	process.start(executable(QStringLiteral("ffprobe")), {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-protocol_whitelist"), QStringLiteral("file,pipe"),
		QStringLiteral("-show_entries"), QStringLiteral("format=duration:stream=index,codec_type,width,height,avg_frame_rate,duration:stream_disposition=attached_pic:stream_side_data=rotation"),
		QStringLiteral("-of"), QStringLiteral("json"), QFileInfo(path).absoluteFilePath()});
	if (!process.waitForFinished(qMax(1, timeoutMs))) {
		process.kill(); process.waitForFinished();
		if (error) *error = message("The file could not be read in time");
		return info;
	}
	if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
		if (error) *error = QString::fromUtf8(process.readAllStandardError()).right(8192);
		return info;
	}
	const auto object = QJsonDocument::fromJson(process.readAllStandardOutput()).object();
	info.duration = object.value("format").toObject().value("duration").toString().toDouble();
	for (const auto &value : object.value("streams").toArray()) {
		const auto stream = value.toObject();
		info.duration = qMax(info.duration, stream.value("duration").toString().toDouble());
		if (stream.value("codec_type") == QLatin1String("audio")) info.hasAudio = true;
		if (info.hasVideo || stream.value("codec_type") != QLatin1String("video") || stream.value("disposition").toObject().value("attached_pic").toInt() == 1) continue;
		info.hasVideo = true;
		if (videoStream) *videoStream = stream.value("index").toInt();
		info.width = stream.value("width").toInt(); info.height = stream.value("height").toInt();
		for (const auto &side : stream.value("side_data_list").toArray())
			if (qAbs(side.toObject().value("rotation").toInt()) % 180 == 90) qSwap(info.width, info.height);
		const auto fraction = stream.value("avg_frame_rate").toString().split('/');
		if (fraction.size() == 2 && fraction[1].toDouble() > 0) info.fps = fraction[0].toDouble() / fraction[1].toDouble();
	}
	if (!std::isfinite(info.duration) || info.duration < 0) info.duration = 0;
	if (error) error->clear();
	return info;
}

bool write(const WriterSettings &s, const FrameSource &frames, const SoundSource &sound,
	const std::function<bool(double)> &progress, QString *error)
{
	QString localError;
	if (!error) error = &localError;
	error->clear();
	const bool video = s.videoCodec != QMediaFormat::VideoCodec::Unspecified && bool(frames);
	const bool audio = s.audioCodec != QMediaFormat::AudioCodec::Unspecified && bool(sound);
	if (executable(QStringLiteral("ffmpeg")).isEmpty()) {
		*error = QCoreApplication::translate("MediaCodec", "This Qt installation needs FFmpeg on PATH to export audio and video."); return false;
	}
	if ((!video && !audio) || (video && (s.size.width() <= 0 || s.size.height() <= 0 || !std::isfinite(s.fps) || s.fps <= 0))
		|| (audio && (s.channels <= 0 || s.channels > 64 || s.sampleRate <= 0))) {
		*error = message("Nothing to write"); return false;
	}
	if (!canEncode(s.container, audio ? s.audioCodec : QMediaFormat::AudioCodec::Unspecified, video ? s.videoCodec : QMediaFormat::VideoCodec::Unspecified)) {
		*error = message("This computer has no encoder for that format"); return false;
	}
	QTemporaryFile pcm;
	// Spool only sound when there are two inputs. Pictures stream directly through a bounded pipe.
	if (video && audio) {
		if (!pcm.open()) { *error = pcm.errorString(); return false; }
		AudioDsp::Buffer chunk;
		while (sound(&chunk)) {
			if (chunk.rate != s.sampleRate || chunk.channelCount() != s.channels) chunk = AudioDsp::convert(chunk, s.channels, s.sampleRate);
			const auto bytes = AudioDsp::toF32(chunk);
			if (pcm.write(bytes) != bytes.size()) { *error = pcm.errorString(); return false; }
			QCoreApplication::processEvents(QEventLoop::AllEvents);
			if (progress && !progress(0)) { *error = message("Cancelled"); return false; }
		}
		if (!pcm.flush()) { *error = pcm.errorString(); return false; }
	}
	const auto outputDirectory = QFileInfo(s.path).absolutePath();
	QTemporaryFile encoded(QDir(outputDirectory).filePath(QStringLiteral(".ryte-media-XXXXXX")));
	if (!encoded.open()) { *error = encoded.errorString(); return false; }
	const auto temporaryPath = encoded.fileName(); encoded.close();
	QStringList args {QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-nostdin"), QStringLiteral("-y")};
	if (video) args << QStringLiteral("-f") << QStringLiteral("rawvideo") << QStringLiteral("-pixel_format") << QStringLiteral("rgba")
		<< QStringLiteral("-video_size") << QStringLiteral("%1x%2").arg(s.size.width()).arg(s.size.height()) << QStringLiteral("-framerate") << QString::number(s.fps, 'g', 12)
		<< QStringLiteral("-i") << QStringLiteral("pipe:0");
	if (audio) args << QStringLiteral("-f") << QStringLiteral("f32le") << QStringLiteral("-ar") << QString::number(s.sampleRate)
		<< QStringLiteral("-ac") << QString::number(s.channels) << QStringLiteral("-i") << (video ? pcm.fileName() : QStringLiteral("pipe:0"));
	if (video) {
		args << QStringLiteral("-map") << QStringLiteral("0:v:0") << QStringLiteral("-c:v") << videoEncoder(s.videoCodec) << QStringLiteral("-threads") << QStringLiteral("2")
			<< QStringLiteral("-pix_fmt") << (s.videoCodec == QMediaFormat::VideoCodec::MotionJPEG ? QStringLiteral("yuvj420p") : QStringLiteral("yuv420p"));
		if (s.videoBitRate > 0) args << QStringLiteral("-b:v") << QString::number(s.videoBitRate);
	}
	if (audio) {
		args << QStringLiteral("-map") << (video ? QStringLiteral("1:a:0") : QStringLiteral("0:a:0")) << QStringLiteral("-c:a") << audioEncoder(s.audioCodec);
		if (s.audioBitRate > 0) args << QStringLiteral("-b:a") << QString::number(s.audioBitRate);
	}
	args << QStringLiteral("-f") << muxer(s.container) << temporaryPath;
	QProcess process;
	QByteArray diagnostics;
	auto drain = [&] { diagnostics += process.readAllStandardError(); if (diagnostics.size() > 32768) diagnostics = diagnostics.right(32768); process.readAllStandardOutput(); };
	QObject::connect(&process, &QProcess::readyReadStandardError, &process, drain);
	process.start(executable(QStringLiteral("ffmpeg")), args);
	if (!process.waitForStarted(5000)) { *error = process.errorString(); return false; }
	bool cancelled = false;
	double seconds = 0;
	auto pump = [&] {
		drain(); QCoreApplication::processEvents(QEventLoop::AllEvents);
		if (progress && !progress(seconds)) { cancelled = true; return false; }
		return process.state() != QProcess::NotRunning;
	};
	auto send = [&](const QByteArray &bytes) {
		QElapsedTimer stall; stall.start();
		qsizetype at = 0;
		while (at < bytes.size() || process.bytesToWrite() > 0) {
			if (!pump()) return false;
			if (at < bytes.size() && process.bytesToWrite() < 1024 * 1024) {
				const auto n = process.write(bytes.constData() + at, qMin<qsizetype>(262144, bytes.size() - at));
				if (n < 0) return false;
				at += n;
			}
			if (process.waitForBytesWritten(50)) stall.restart();
			if (stall.elapsed() > 60000) { *error = message("The encoder stopped responding"); return false; }
		}
		return true;
	};
	bool ok = true;
	qint64 count = 0;
	if (video) {
		QImage frame;
		while (frames(count, &frame) && !frame.isNull()) {
			if (frame.size() != s.size) frame = frame.scaled(s.size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
			frame = frame.convertToFormat(QImage::Format_RGBA8888);
			seconds = count / s.fps;
			QByteArray pixels;
			if (frame.bytesPerLine() == s.size.width() * 4) pixels = QByteArray(reinterpret_cast<const char *>(frame.constBits()), frame.sizeInBytes());
			else for (int row = 0; row < frame.height(); ++row) pixels.append(reinterpret_cast<const char *>(frame.constScanLine(row)), frame.width() * 4);
			if (!send(pixels)) { ok = false; break; }
			++count;
		}
	} else {
		AudioDsp::Buffer chunk;
		while (sound(&chunk)) {
			if (chunk.rate != s.sampleRate || chunk.channelCount() != s.channels) chunk = AudioDsp::convert(chunk, s.channels, s.sampleRate);
			count += chunk.frames(); seconds = double(count) / s.sampleRate;
			if (!send(AudioDsp::toF32(chunk))) { ok = false; break; }
		}
	}
	process.closeWriteChannel();
	QElapsedTimer finishing; finishing.start();
	while (ok && process.state() != QProcess::NotRunning) {
		process.waitForFinished(50);
		// A normal exit during the final progress callback is success, not a pipe error.
		drain(); QCoreApplication::processEvents(QEventLoop::AllEvents);
		if (progress && !progress(seconds)) { cancelled = true; ok = false; }
		if (finishing.elapsed() > 120000) { *error = message("The encoder stopped responding"); ok = false; }
	}
	if (!ok) { process.kill(); process.waitForFinished(5000); }
	drain();
	if (cancelled) { *error = message("Cancelled"); return false; }
	if (!ok || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0 || count == 0) {
		if (error->isEmpty()) *error = diagnostics.isEmpty() ? message("The encoder wrote nothing") : QString::fromUtf8(diagnostics);
		return false;
	}
	QFile input(temporaryPath);
	QSaveFile output(s.path);
	if (!input.open(QIODevice::ReadOnly)) { *error = input.errorString(); return false; }
	if (!output.open(QIODevice::WriteOnly)) { *error = output.errorString(); return false; }
	while (!input.atEnd()) {
		const auto bytes = input.read(1024 * 1024);
		if (bytes.isEmpty() && input.error() != QFile::NoError) { *error = input.errorString(); return false; }
		if (output.write(bytes) != bytes.size()) { *error = output.errorString(); return false; }
		QCoreApplication::processEvents(QEventLoop::AllEvents);
		if (progress && !progress(seconds)) { *error = message("Cancelled"); return false; }
	}
	if (!output.commit()) { *error = output.errorString(); return false; }
	error->clear(); return true;
}
} // namespace MediaCodec::FfmpegFallback
