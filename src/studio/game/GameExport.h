#pragma once

// Exporting a game scene: one HTML5 page (engine, scene and assets inside), an installable web
// app (PWA) folder, or a zip for itch.io. No widgets, so tests can call it.
#include <QByteArray>
#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace GameExport {

struct File
{
	QString name; // relative to the output folder
	QByteArray data;
};

// The page; `head` and `bodyEnd` are put into it as they are (the web app's manifest and service worker).
QByteArray html(const QJsonObject &scene, const QString &folder, QString *error, const QString &head = QString(), const QString &bodyEnd = QString());
// index.html, manifest.webmanifest, sw.js (works offline after the first visit) and two icons made from `icon`.
QList<File> webApp(const QJsonObject &scene, const QString &folder, const QImage &icon, QString *error);
// A zip with index.html at its top, as itch.io wants for HTML games.
QByteArray itchZip(const QJsonObject &scene, const QString &folder, QString *error);
// A desktop program: `player` (ryte-player) copied to `target` with the scene as game/main.ryscene,
// the folder's other scenes and every asset they use. A target ending in .app becomes a macOS bundle.
// Returns the program's path, or empty with `error` set. The Qt libraries are not copied here.
QString desktop(const QJsonObject &scene, const QString &folder, const QString &player, const QString &target, QString *error);
// What would stop or spoil an export: assets that are missing, outside the scene's folder or too big, an empty scene.
QStringList check(const QJsonObject &scene, const QString &folder);

} // namespace GameExport
