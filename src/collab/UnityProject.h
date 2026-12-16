#pragma once
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>

namespace UnityProject
{
enum class Kind { Unity, Unreal, Godot };
QString engineName(Kind kind); // wire name: "unity" | "unreal" | "godot"
QString descriptor(const QString &root, Kind kind = Kind::Unity);
QStringList candidates(const QString &asset, Kind kind = Kind::Unity);
bool liveText(const QString &path, Kind kind = Kind::Unity);
QString recovery(Kind kind = Kind::Unity);
constexpr qint64 MaxFile = 64 * 1024 * 1024;
constexpr qint64 MaxProject = 2LL * 1024 * 1024 * 1024;
constexpr int MaxFiles = 10000;
struct File {
	QString hash;
	qint64 size = 0, stamp = 0;
};
struct Snapshot {
	QString version, error;
	QMap<QString, File> files;
};
struct Staged {
	QString path, hash, base, source;
	qint64 size = 0;
	bool removed = false;
};
bool portablePath(const QString &path, Kind kind = Kind::Unity);
QString group(const QString &path, Kind kind = Kind::Unity);
QString version(const QString &root, Kind kind = Kind::Unity);
QString safePath(const QString &root, const QString &path, Kind kind = Kind::Unity);
QString hash(const QString &root, const QString &path, QString *error = nullptr, Kind kind = Kind::Unity);
Snapshot scan(const QString &root, const QMap<QString, File> &previous = {}, Kind kind = Kind::Unity);
// Staging files are private local files. CAS protects both members of an asset/meta
// pair; recovery copies stay outside Assets if a commit must be restored.
bool apply(const QString &root, const QList<Staged> &files, QString *error, Kind kind = Kind::Unity);
} // namespace UnityProject
