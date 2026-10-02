#pragma once

#include <QHash>
#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

struct SearchHit {
	QString path;
	int line = 0;
	int column = 0;
	int length = 0;
	QString text;
	QStringList before; // context lines (search editor)
	QStringList after;
};

// Search in the files of the workspace folders: the engine behind the Search
// view and search editors. Runs on a worker thread (pure function).
namespace FileSearch {

struct Query {
	QStringList roots;
	QRegularExpression pattern;
	QString include;   // comma separated globs, matched against file names
	QString exclude;   // comma separated globs, matched against relative paths
	QHash<QString, QString> openTexts; // unsaved editor contents by path
	int contextLines = 0;
	bool useExcludeSettings = true;
	// Filled from settings by prepare(); used by search().
	QStringList skipDirs;
	int maxResults = 5000;
	qint64 maxFileSize = 2 * 1024 * 1024;
	bool followSymlinks = true;
};

// Fills the settings-dependent parts (call on the GUI thread).
void prepare(Query &query);
QList<SearchHit> search(const Query &query);
// "src/main.cpp", or "folder › src/main.cpp" in a multi-root workspace.
QString displayPath(const QString &path);

}
