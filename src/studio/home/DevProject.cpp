#include "studio/home/DevProject.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

namespace {
const QList<QStringList> kSuffixes { { QStringLiteral("ryui") }, { QStringLiteral("ryflow") }, { QStringLiteral("ryscene") },
	{ QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("gif"), QStringLiteral("webp"), QStringLiteral("svg"),
		QStringLiteral("wav"), QStringLiteral("mp3"), QStringLiteral("ogg"), QStringLiteral("ryshader"), QStringLiteral("js") } };
}

QList<QStringList> DevProject::scan(const QString &folder)
{
	QList<QStringList> groups(kSuffixes.size());
	if (folder.isEmpty() || !QFileInfo(folder).isDir()) {
		return groups;
	}
	static const QStringList skip { QStringLiteral("node_modules"), QStringLiteral("build"), QStringLiteral("dist"), QStringLiteral("export") };
	QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories);
	int seen = 0;
	while (it.hasNext() && seen < 5000) { // shortcut: stops after 5000 files, enough for a Dev project, not a whole home folder
		const QString path = it.next();
		++seen;
		const QString rel = QDir(folder).relativeFilePath(path);
		const QStringList parts = rel.split(QLatin1Char('/'));
		bool hidden = false;
		for (int i = 0; i + 1 < parts.size(); ++i) {
			hidden = hidden || parts[i].startsWith(QLatin1Char('.')) || skip.contains(parts[i]);
		}
		if (hidden) {
			continue;
		}
		const QString suffix = QFileInfo(path).suffix().toLower();
		for (int g = 0; g < kSuffixes.size(); ++g) {
			// scripts count as assets only inside plugins/, where the game engine reads them
			if (kSuffixes[g].contains(suffix) && (suffix != QLatin1String("js") || rel.startsWith(QLatin1String("plugins/")))) {
				groups[g] << path;
			}
		}
	}
	for (QStringList &g : groups) {
		g.sort(Qt::CaseInsensitive);
	}
	return groups;
}
