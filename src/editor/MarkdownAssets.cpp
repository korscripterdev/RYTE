#include "editor/MarkdownAssets.h"

#include "core/Settings.h"
#include "editor/Languages.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>

namespace MarkdownAssets {

namespace {

QString assetFolder(const QString &markdownPath)
{
	QString name = Settings::stringValue("markdown.imageFolder").trimmed();
	if (name.isEmpty()) {
		name = QStringLiteral("assets");
	}
	return QDir::cleanPath(QFileInfo(markdownPath).absoluteDir().filePath(name));
}

QByteArray fileHash(const QString &path)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		return {};
	}
	QCryptographicHash hash(QCryptographicHash::Sha1);
	hash.addData(&f);
	return hash.result();
}

// A free file name in folder: name.png, name-1.png, name-2.png …
QString freeName(const QDir &folder, const QString &baseName, const QString &suffix)
{
	QString candidate = baseName + QLatin1Char('.') + suffix;
	for (int n = 1; folder.exists(candidate); ++n) {
		candidate = QStringLiteral("%1-%2.%3").arg(baseName).arg(n).arg(suffix);
	}
	return folder.filePath(candidate);
}

QString link(const QString &markdownPath, const QString &image)
{
	QString rel = relativePath(markdownPath, image);
	if (rel.contains(QLatin1Char(' ')) || rel.contains(QLatin1Char('(')) || rel.contains(QLatin1Char(')'))) {
		rel = QLatin1Char('<') + rel + QLatin1Char('>');
	}
	return QStringLiteral("![%1](%2)").arg(QFileInfo(image).completeBaseName(), rel);
}

bool inside(const QString &folder, const QString &path)
{
	const QString f = QDir::cleanPath(folder) + QLatin1Char('/');
	return QDir::cleanPath(path).startsWith(f, Qt::CaseInsensitive);
}

} // namespace

bool isImage(const QString &path)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	return suffix == QLatin1String("svg") || Languages::isImageFile(path);
}

QString relativePath(const QString &fromFile, const QString &target)
{
	return QFileInfo(fromFile).absoluteDir().relativeFilePath(QFileInfo(target).absoluteFilePath());
}

QString linksForFiles(const QString &markdownPath, const QStringList &images, QString *error)
{
	const QString markdownDir = QFileInfo(markdownPath).absolutePath();
	const QDir assets(assetFolder(markdownPath));
	QStringList links;
	for (const QString &image : images) {
		const QString source = QFileInfo(image).absoluteFilePath();
		QString target = source;
		// Images already under the document's folder are linked where they are.
		if (!inside(markdownDir, source)) {
			if (!assets.exists() && !QDir().mkpath(assets.path())) {
				*error = QCoreApplication::translate("MarkdownAssets", "Could not create the folder %1").arg(QDir::toNativeSeparators(assets.path()));
				return {};
			}
			target = assets.filePath(QFileInfo(source).fileName());
			// The same picture dropped twice reuses the copy.
			if (QFileInfo::exists(target) && fileHash(target) != fileHash(source)) {
				target = freeName(assets, QFileInfo(source).completeBaseName(), QFileInfo(source).suffix());
			}
			if (!QFileInfo::exists(target) && !QFile::copy(source, target)) {
				*error = QCoreApplication::translate("MarkdownAssets", "Could not copy %1 to %2")
							 .arg(QFileInfo(source).fileName(), QDir::toNativeSeparators(assets.path()));
				return {};
			}
		}
		links << link(markdownPath, target);
	}
	return links.join(QLatin1Char('\n'));
}

QString linkForImage(const QString &markdownPath, const QImage &image, QString *error)
{
	const QDir assets(assetFolder(markdownPath));
	if (!assets.exists() && !QDir().mkpath(assets.path())) {
		*error = QCoreApplication::translate("MarkdownAssets", "Could not create the folder %1").arg(QDir::toNativeSeparators(assets.path()));
		return {};
	}
	const QString name = QStringLiteral("image-") + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
	const QString target = freeName(assets, name, QStringLiteral("png"));
	if (!image.save(target, "PNG")) {
		*error = QCoreApplication::translate("MarkdownAssets", "Could not save the image to %1").arg(QDir::toNativeSeparators(target));
		return {};
	}
	return link(markdownPath, target);
}

} // namespace MarkdownAssets
