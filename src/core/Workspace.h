#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// The folders open in the window: one folder, or a multi-root workspace saved
// as a VS Code compatible .code-workspace file:
//
//   { "folders": [ { "path": "app" }, { "path": "../lib", "name": "Library" } ], "settings": { } }
//
// Relative folder paths are relative to the workspace file.
namespace Workspace {

struct Folder {
	QString path; // absolute, clean
	QString name; // optional display name
};

QList<Folder> folders();
QStringList paths();
QString primary();               // the first folder, or empty
QString file();                  // the .code-workspace file, or empty for an unsaved workspace
bool isMultiRoot();
QString title();                 // for the window and the explorer
QString folderFor(const QString &path); // the workspace folder containing path (deepest), or empty
QString displayName(const QString &folder);

void setFolders(const QList<Folder> &folders, const QString &file = QString());
bool addFolder(const QString &path); // false when already there
bool removeFolder(const QString &path);
bool load(const QString &file, QString *error);
bool save(const QString &file, QString *error);
bool isWorkspaceFile(const QString &path);
// JSON with comments and trailing commas (VS Code's JSONC) -> plain JSON.
QByteArray stripJsonComments(const QByteArray &json);

}
