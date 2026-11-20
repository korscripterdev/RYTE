#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>

// RYTE's project manifest, <name>.ryproj: JSON, kept in version control, shared by every Studio.
// Per-user state (UI layout, AI chats, caches, backups) lives in .ryte/ next to it, never in here,
// and secrets are never written. A manifest can come from anyone, so reading it validates the size,
// the JSON, the version and every path (relative, inside the project, no symlink escapes). Opening
// a project runs nothing: build steps and plugins listed in it are data until the user acts on them.
namespace RyProject {

constexpr int kFormatVersion = 1;
constexpr qint64 kMaxBytes = 1024 * 1024;
inline const QString kSuffix = QStringLiteral("ryproj");

struct Manifest {
	int formatVersion = kFormatVersion;
	QString id;	  // a UUID, made once and never changed
	QString name;
	QString type; // app, game, library, web, design, document, other
	QMap<QString, bool> studios { { QStringLiteral("code"), true }, { QStringLiteral("dev"), false }, { QStringLiteral("designer"), false } };
	QMap<QString, QStringList> paths; // sources, scenes, assets, docs → folders relative to the project
	QJsonObject build;				  // per platform: windows, macos, linux, android
	QJsonArray plugins;				  // { "id", "version" }
	QJsonArray dependencies;
	QJsonObject extra; // keys this version does not know, kept as they were
};

bool isProjectFile(const QString &path);
QStringList knownTypes();
Manifest create(const QString &name, const QString &type);

struct LoadResult {
	bool ok = false;
	QString error;		 // why it could not be read (ok is false)
	QStringList warnings; // read, but something was dropped or fixed
	bool migrated = false; // was an older format version
	int fromVersion = 0;
};
LoadResult load(const QString &path, Manifest *out);
LoadResult parse(const QByteArray &json, const QString &projectRoot, Manifest *out);

// Writes atomically (a temporary file renamed over the old one). Secret-looking keys are left out.
bool save(const QString &path, const Manifest &manifest, QString *error);
QByteArray toJson(const Manifest &manifest);

// The path inside the project for a relative manifest path, or empty when it is absolute, climbs
// out with "..", or is a symlink that leads outside.
QString resolveInside(const QString &projectRoot, const QString &relative);

// A manifest for an existing folder (sources / assets / docs guessed from its folders), written as
// <folder>/<folder name>.ryproj. Nothing else in the folder changes; an existing manifest is kept.
QString createForFolder(const QString &folder, QString *error);
// The one .ryproj in a folder, or empty (none, or more than one).
QString findIn(const QString &folder);

} // namespace RyProject
