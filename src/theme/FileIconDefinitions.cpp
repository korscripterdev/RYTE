#include "theme/FileIconTheme.h"

#include <QDir>

// The parts of FileIconTheme that only read a theme file (no settings, no UI), so tests can use them.
namespace FileIconTheme {

namespace {

QHash<QString, QString> stringMap(const QJsonValue &v, bool lowerKeys)
{
	QHash<QString, QString> out;
	const QJsonObject o = v.toObject();
	for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
		out.insert(lowerKeys ? it.key().toLower() : it.key(), it.value().toString());
	}
	return out;
}

void merge(QHash<QString, QString> &into, const QHash<QString, QString> &from)
{
	for (auto it = from.constBegin(); it != from.constEnd(); ++it) {
		into.insert(it.key(), it.value());
	}
}

} // namespace

QString Definitions::iconPath(const QString &fileName, bool isFolder, bool expanded, const std::function<QString()> &languageId) const
{
	const QString lower = fileName.toLower();
	QString id;
	if (isFolder) {
		id = expanded ? folderNamesExpanded.value(lower, folderNames.value(lower)) : folderNames.value(lower);
		if (id.isEmpty()) {
			id = expanded && !folderExpanded.isEmpty() ? folderExpanded : folder;
		}
		return iconPaths.value(id);
	}
	id = fileNames.value(lower);
	// "a.test.js": test.js, then js.
	for (qsizetype dot = lower.indexOf(QLatin1Char('.')); id.isEmpty() && dot >= 0; dot = lower.indexOf(QLatin1Char('.'), dot + 1)) {
		id = fileExtensions.value(lower.mid(dot + 1));
	}
	if (id.isEmpty() && languageId && !languageIds.isEmpty()) {
		id = languageIds.value(languageId());
	}
	if (id.isEmpty()) {
		id = file;
	}
	return iconPaths.value(id);
}

Definitions parse(const QJsonObject &json, const QString &baseDir, bool light)
{
	Definitions d;
	const QJsonObject defs = json.value(QStringLiteral("iconDefinitions")).toObject();
	for (auto it = defs.constBegin(); it != defs.constEnd(); ++it) {
		const QString path = it.value().toObject().value(QStringLiteral("iconPath")).toString();
		if (!path.isEmpty()) {
			d.iconPaths.insert(it.key(), QDir::cleanPath(QDir(baseDir).filePath(path)));
		}
	}
	const auto apply = [&d](const QJsonObject &o) {
		if (o.contains(QStringLiteral("file"))) {
			d.file = o.value(QStringLiteral("file")).toString();
		}
		if (o.contains(QStringLiteral("folder"))) {
			d.folder = o.value(QStringLiteral("folder")).toString();
		}
		if (o.contains(QStringLiteral("folderExpanded"))) {
			d.folderExpanded = o.value(QStringLiteral("folderExpanded")).toString();
		}
		merge(d.fileExtensions, stringMap(o.value(QStringLiteral("fileExtensions")), true));
		merge(d.fileNames, stringMap(o.value(QStringLiteral("fileNames")), true));
		merge(d.languageIds, stringMap(o.value(QStringLiteral("languageIds")), false));
		merge(d.folderNames, stringMap(o.value(QStringLiteral("folderNames")), true));
		merge(d.folderNamesExpanded, stringMap(o.value(QStringLiteral("folderNamesExpanded")), true));
	};
	apply(json);
	if (light) {
		apply(json.value(QStringLiteral("light")).toObject());
	}
	return d;
}

} // namespace FileIconTheme
