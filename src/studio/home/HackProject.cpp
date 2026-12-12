#include "studio/home/HackProject.h"

#include "reverse/BinaryFile.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

QStringList HackProject::scanBinaries(const QString &folder)
{
	QStringList out;
	if (folder.isEmpty() || !QFileInfo(folder).isDir()) {
		return out;
	}
	static const QStringList java { QStringLiteral("jar"), QStringLiteral("class"), QStringLiteral("apk"), QStringLiteral("dex") };
	QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories);
	int seen = 0;
	while (it.hasNext() && seen < 5000 && out.size() < 500) { // shortcut: stops after 5000 files / 500 programs, enough for a project folder
		const QString path = it.next();
		++seen;
		const QStringList parts = QDir(folder).relativeFilePath(path).split(QLatin1Char('/'));
		bool hidden = false;
		for (int i = 0; i + 1 < parts.size(); ++i) {
			hidden = hidden || parts[i].startsWith(QLatin1Char('.')) || parts[i] == QLatin1String("node_modules");
		}
		if (hidden) {
			continue;
		}
		if (java.contains(QFileInfo(path).suffix().toLower()) || BinaryFile::sniffFile(path)) {
			out << path;
		}
	}
	out.sort(Qt::CaseInsensitive);
	return out;
}
