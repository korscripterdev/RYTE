#pragma once

// Turns a built program (one executable, or its folder) into something to hand out:
// a macOS .app and .dmg, a Debian .deb, an Arch .pkg.tar.zst, or a Windows installer .exe.
// .app/.deb/.pkg.tar.zst need only bsdtar (and zstd); .dmg needs hdiutil (macOS); the .exe needs NSIS (makensis).
#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include <utility>

namespace Packager {

enum class Kind { MacApp, Dmg, Deb, ArchPkg, WindowsInstaller };

struct Spec
{
	QString input;      // the executable, or the folder that holds the program
	QString executable; // with a folder: the program to start, relative to it ("bin/app")
	QString name;       // "My App"
	QString id;         // "com.example.myapp"
	QString version;    // "1.0.0"
	QString description;
	QString maintainer; // "Name <mail>"
	QString icon;       // optional PNG
	QString arch;       // empty: this computer's (amd64/x86_64, arm64/aarch64)
};

QList<Kind> kinds();
QString label(Kind kind);
// The tool that is missing for this kind on this computer, or empty when it can be built.
QString missingTool(Kind kind);
QString fileName(const Spec &spec, Kind kind);
// Builds into `outDir`; `outPath` gets the file (or the .app folder).
bool build(const Spec &spec, Kind kind, const QString &outDir, QString *outPath, QString *error);

// Pieces, kept apart so they can be tested.
QString packageName(const QString &name); // "My App!" → "my-app"
QString startProgram(const Spec &spec);   // the executable's path relative to the installed folder
QString infoPlist(const Spec &spec, const QString &executable, bool hasIcon);
QString debControl(const Spec &spec, const QString &arch, qint64 installedKiB);
QString pkgInfo(const Spec &spec, const QString &arch, qint64 installedBytes, qint64 buildTime);
QString desktopEntry(const Spec &spec, bool hasIcon);
QString nsisScript(const Spec &spec, const QString &sourceDir, const QString &outFile);
QByteArray arArchive(const QList<std::pair<QString, QByteArray>> &members);

} // namespace Packager
