#include "project/AssetCheck.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QLocale>
#include <QSet>

namespace AssetCheck {

namespace {

const QSet<QString> &imageSuffixes()
{
	static const QSet<QString> s { QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("webp"), QStringLiteral("bmp"),
		QStringLiteral("tga"), QStringLiteral("gif"), QStringLiteral("tif"), QStringLiteral("tiff") };
	return s;
}

const QSet<QString> &audioSuffixes()
{
	static const QSet<QString> s { QStringLiteral("wav"), QStringLiteral("mp3"), QStringLiteral("ogg"), QStringLiteral("flac"), QStringLiteral("aif"),
		QStringLiteral("aiff"), QStringLiteral("m4a"), QStringLiteral("aac") };
	return s;
}

QString tr(const char *text)
{
	return QCoreApplication::translate("AssetCheck", text);
}

QString size(qint64 bytes)
{
	return QLocale().formattedDataSize(bytes);
}

} // namespace

bool isImage(const QString &path)
{
	return imageSuffixes().contains(QFileInfo(path).suffix().toLower());
}

bool isAudio(const QString &path)
{
	return audioSuffixes().contains(QFileInfo(path).suffix().toLower());
}

bool isPowerOfTwo(int n)
{
	return n > 0 && (n & (n - 1)) == 0;
}

int nearestPowerOfTwo(int n)
{
	if (n <= 1) {
		return 1;
	}
	int lower = 1;
	while (lower * 2 <= n) {
		lower *= 2;
	}
	const int upper = lower * 2;
	return n - lower <= upper - n ? lower : upper;
}

bool looksLikeGameAsset(const QString &root, const QString &path)
{
	if (!root.isEmpty()) {
		const QDir r(root);
		if (r.exists(QStringLiteral("project.godot")) || (r.exists(QStringLiteral("Assets")) && r.exists(QStringLiteral("ProjectSettings")))
			|| !r.entryList({ QStringLiteral("*.uproject") }, QDir::Files).isEmpty()) {
			return true;
		}
	}
	const QString lower = QDir::fromNativeSeparators(path).toLower();
	return lower.contains(QLatin1String("/textures/")) || lower.contains(QLatin1String("/texture/")) || lower.contains(QLatin1String("/sprites/"))
		|| lower.contains(QLatin1String("/sprite/"));
}

QList<LspDiagnostic> check(const QString &path, const Limits &limits)
{
	QList<LspDiagnostic> out;
	const auto add = [&](const QString &message) {
		LspDiagnostic d;
		d.severity = 2;
		d.message = message;
		d.source = kSource;
		out << d;
	};
	const qint64 bytes = QFileInfo(path).size();
	if (isImage(path)) {
		const QSize s = QImageReader(path).size(); // header only, no decoding
		if (limits.imageBytes > 0 && bytes > limits.imageBytes) {
			add(tr("Image is %1, over the %2 recommended for mobile and the web").arg(size(bytes), size(limits.imageBytes)));
		}
		if (s.isValid() && limits.maxSide > 0 && qMax(s.width(), s.height()) > limits.maxSide) {
			add(tr("Image is %1×%2, larger than %3 pixels on a side").arg(s.width()).arg(s.height()).arg(limits.maxSide));
		}
		if (s.isValid() && limits.powerOfTwo && (!isPowerOfTwo(s.width()) || !isPowerOfTwo(s.height()))) {
			add(tr("Texture is %1×%2; sides that are a power of two (e.g. %3×%4) load and mipmap better")
					.arg(s.width()).arg(s.height()).arg(nearestPowerOfTwo(s.width())).arg(nearestPowerOfTwo(s.height())));
		}
	} else if (isAudio(path) && limits.audioBytes > 0 && bytes > limits.audioBytes) {
		add(tr("Sound is %1, over the %2 recommended for mobile and the web").arg(size(bytes), size(limits.audioBytes)));
	}
	return out;
}

QStringList findAssets(const QStringList &roots, int limit)
{
	static const QSet<QString> skip { QStringLiteral(".git"), QStringLiteral("node_modules"), QStringLiteral("build"), QStringLiteral("dist"),
		QStringLiteral("out"), QStringLiteral("target"), QStringLiteral("Library"), QStringLiteral("Temp"), QStringLiteral("obj"), QStringLiteral(".godot"),
		QStringLiteral("Intermediate"), QStringLiteral("Saved"), QStringLiteral(".venv"), QStringLiteral("Pods") };
	QStringList found;
	QStringList folders = roots;
	while (!folders.isEmpty() && found.size() < limit) {
		const QDir dir(folders.takeFirst());
		for (const QFileInfo &fi : dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
			if (fi.isDir()) {
				if (!skip.contains(fi.fileName()) && !fi.fileName().startsWith(QLatin1Char('.'))) {
					folders << fi.absoluteFilePath();
				}
			} else if (isImage(fi.fileName()) || isAudio(fi.fileName())) {
				found << fi.absoluteFilePath();
			}
		}
	}
	return found;
}

bool compressImage(const QString &path, const Limits &limits, const QString &backupDir, QString *report, QString *error)
{
	QImageReader reader(path);
	reader.setAutoTransform(true);
	const QByteArray format = reader.format();
	QImage image = reader.read();
	if (image.isNull()) {
		*error = reader.errorString();
		return false;
	}
	const QSize original = image.size();
	QSize target = original;
	if (limits.maxSide > 0 && qMax(target.width(), target.height()) > limits.maxSide) {
		target.scale(limits.maxSide, limits.maxSide, Qt::KeepAspectRatio);
	}
	if (limits.powerOfTwo) {
		// Textures are stretched to the nearest power of two (as game engines do), never above maxSide.
		const auto pot = [&](int n) {
			int p = nearestPowerOfTwo(n);
			while (limits.maxSide > 0 && p > limits.maxSide) {
				p /= 2;
			}
			return p;
		};
		target = QSize(pot(target.width()), pot(target.height()));
	}
	if (target != original) {
		image = image.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	}
	const QByteArray fmt = format.isEmpty() ? QFileInfo(path).suffix().toLower().toLatin1() : format;
	if (!QImageWriter::supportedImageFormats().contains(fmt)) {
		*error = tr("RYTE can't write %1 files").arg(QString::fromLatin1(fmt).toUpper());
		return false;
	}
	const qint64 before = QFileInfo(path).size();
	const QString temp = path + QStringLiteral(".ryte-compress");
	{
		QImageWriter writer(temp, fmt);
		writer.setQuality(fmt == "png" ? 0 : 82); // PNG: quality 0 means the strongest compression
		writer.setOptimizedWrite(true);
		writer.setProgressiveScanWrite(true);
		if (!writer.write(image)) {
			*error = writer.errorString();
			QFile::remove(temp);
			return false;
		}
	}
	const qint64 after = QFileInfo(temp).size();
	if (target == original && after >= before) {
		QFile::remove(temp);
		*error = tr("Already as small as RYTE can make it without changing the file type (%1)").arg(size(before));
		return false;
	}
	// Keep the original, then swap the file in.
	QDir().mkpath(backupDir);
	const QString backup = QDir(backupDir).filePath(QFileInfo(path).fileName());
	QFile::remove(backup);
	if (!QFile::copy(path, backup) || !QFile::remove(path) || !QFile::rename(temp, path)) {
		QFile::remove(temp);
		*error = tr("Could not replace the file");
		return false;
	}
	*report = tr("%1: %2×%3, %4 → %5×%6, %7 (original kept in %8)")
				  .arg(QFileInfo(path).fileName())
				  .arg(original.width()).arg(original.height()).arg(size(before))
				  .arg(target.width()).arg(target.height()).arg(size(after))
				  .arg(QDir::toNativeSeparators(backupDir));
	return true;
}

QStringList audioArguments(const QString &input, const QString &output)
{
	const QString suffix = QFileInfo(input).suffix().toLower();
	QStringList args { QStringLiteral("-hide_banner"), QStringLiteral("-y"), QStringLiteral("-i"), input, QStringLiteral("-map_metadata"), QStringLiteral("-1") };
	if (suffix == QLatin1String("wav") || suffix == QLatin1String("aif") || suffix == QLatin1String("aiff")) {
		args << QStringLiteral("-c:a") << QStringLiteral("pcm_s16le") << QStringLiteral("-ar") << QStringLiteral("44100"); // 16-bit, 44.1 kHz
	} else if (suffix == QLatin1String("ogg")) {
		args << QStringLiteral("-c:a") << QStringLiteral("libvorbis") << QStringLiteral("-q:a") << QStringLiteral("4");
	} else if (suffix == QLatin1String("flac")) {
		args << QStringLiteral("-c:a") << QStringLiteral("flac") << QStringLiteral("-compression_level") << QStringLiteral("12") << QStringLiteral("-sample_fmt")
			 << QStringLiteral("s16");
	} else {
		args << QStringLiteral("-b:a") << QStringLiteral("128k");
	}
	return args << output;
}

} // namespace AssetCheck
