#pragma once

#include <QHash>
#include <QIcon>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <functional>

// File icon themes from extensions (VS Code's "contributes.iconThemes"): icons by file name,
// extension (longest first: "test.js" before "js"), language and folder name, with "light"
// overrides. Icons are image files (SVG, PNG); icon-font themes are not supported. The theme in
// use is the setting workbench.fileIconTheme (empty: RYTE's own icons).
namespace FileIconTheme {

struct Contribution
{
	QString id;
	QString label;
	QString path;      // the theme's JSON file
	QString extension; // the extension that brings it
};

void setContributions(const QList<Contribution> &themes);
QList<Contribution> contributions();

// The definitions of one theme file, for lookups (also used by the tests).
struct Definitions
{
	QHash<QString, QString> iconPaths; // definition id -> image file
	QString file;
	QString folder;
	QString folderExpanded;
	QHash<QString, QString> fileExtensions; // lower case
	QHash<QString, QString> fileNames;      // lower case
	QHash<QString, QString> languageIds;
	QHash<QString, QString> folderNames;    // lower case
	QHash<QString, QString> folderNamesExpanded;
	// The image for a file or folder; languageId is asked for only when nothing more specific matched.
	QString iconPath(const QString &fileName, bool folder, bool expanded, const std::function<QString()> &languageId = {}) const;
};
Definitions parse(const QJsonObject &json, const QString &baseDir, bool light);

// For the active theme; a null QIcon when RYTE's own icons apply.
bool isActive();
QIcon icon(const QString &path, bool folder, bool expanded = false);
void reload(); // after the setting or the light / dark theme changed

} // namespace FileIconTheme
