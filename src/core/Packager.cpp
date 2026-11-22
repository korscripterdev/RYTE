#include "core/Packager.h"

#include "core/Archives.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>

namespace Packager {

namespace {

QString tr(const char *text)
{
	return QCoreApplication::translate("Packager", text);
}

bool run(const QString &program, const QStringList &args, QString *error, const QString &cwd = QString())
{
	QProcess p;
	if (!cwd.isEmpty()) {
		p.setWorkingDirectory(cwd);
	}
	p.start(program, args);
	if (!p.waitForStarted(10000)) {
		*error = tr("Could not start %1").arg(QFileInfo(program).fileName());
		return false;
	}
	if (!p.waitForFinished(15 * 60 * 1000)) {
		p.kill();
		p.waitForFinished(2000);
		*error = tr("%1 took too long").arg(QFileInfo(program).fileName());
		return false;
	}
	if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
		const QString err = QString::fromUtf8(p.readAllStandardError() + p.readAllStandardOutput()).trimmed();
		*error = QStringLiteral("%1: %2").arg(QFileInfo(program).fileName(), err.isEmpty() ? QString::number(p.exitCode()) : err.right(800));
		return false;
	}
	return true;
}

bool writeFile(const QString &path, const QByteArray &data, QFile::Permissions perms = {})
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size()) {
		return false;
	}
	f.close();
	return perms ? f.setPermissions(perms) : true;
}

constexpr QFile::Permissions kExec = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther;

// Files keep their permissions; links stay links (their own target text, so relative links still work).
bool copyTree(const QString &from, const QString &to, QString *error)
{
	const QFileInfo src(from);
	if (!src.isDir()) {
		QDir().mkpath(QFileInfo(to).absolutePath());
		QFile::remove(to);
		if (!QFile::copy(from, to)) {
			*error = tr("Could not copy %1").arg(from);
			return false;
		}
		return true;
	}
	QDir().mkpath(to);
	QDirIterator it(from, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QFileInfo fi(it.next());
		const QString target = QDir(to).filePath(QDir(from).relativeFilePath(fi.filePath()));
		if (fi.isSymLink()) {
			QDir().mkpath(QFileInfo(target).absolutePath());
			if (!QFile::link(fi.readSymLink(), target)) {
				*error = tr("Could not copy %1").arg(fi.filePath());
				return false;
			}
		} else if (fi.isDir()) {
			QDir().mkpath(target);
		} else if (!QFile::copy(fi.filePath(), target)) {
			*error = tr("Could not copy %1").arg(fi.filePath());
			return false;
		}
	}
	return true;
}

qint64 treeSize(const QString &dir)
{
	qint64 total = 0;
	QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::System | QDir::NoSymLinks, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		total += QFileInfo(it.next()).size();
	}
	return total;
}

QString debArch(const QString &a)
{
	if (!a.isEmpty()) {
		return a;
	}
	const QString cpu = QSysInfo::currentCpuArchitecture();
	return cpu == QLatin1String("arm64") ? QStringLiteral("arm64") : cpu == QLatin1String("i386") ? QStringLiteral("i386") : QStringLiteral("amd64");
}

QString archArch(const QString &a)
{
	const QString d = debArch(a);
	return d == QLatin1String("arm64") ? QStringLiteral("aarch64") : d == QLatin1String("amd64") ? QStringLiteral("x86_64") : d;
}

QString version(const Spec &s)
{
	return s.version.trimmed().isEmpty() ? QStringLiteral("1.0.0") : s.version.trimmed();
}

QString zstd()
{
	return QStandardPaths::findExecutable(QStringLiteral("zstd"));
}

QString makensis()
{
	QString p = QStandardPaths::findExecutable(QStringLiteral("makensis"));
#ifdef Q_OS_WIN
	if (p.isEmpty()) {
		for (const QString &dir : { qEnvironmentVariable("ProgramFiles(x86)"), qEnvironmentVariable("ProgramFiles") }) {
			const QString c = QDir(dir).filePath(QStringLiteral("NSIS/makensis.exe"));
			if (!dir.isEmpty() && QFileInfo::exists(c)) {
				return c;
			}
		}
	}
#endif
	return p;
}

// The program laid out as it is installed on Linux: /opt/<pkg>/…, a /usr/bin link, a menu entry and an icon.
bool linuxTree(const Spec &spec, const QString &root, QString *error)
{
	const QString pkg = packageName(spec.name);
	const QString opt = QDir(root).filePath(QStringLiteral("opt/") + pkg);
	const QFileInfo in(spec.input);
	if (!copyTree(spec.input, in.isDir() ? opt : QDir(opt).filePath(in.fileName()), error)) {
		return false;
	}
	const QString exe = startProgram(spec);
	QFile::setPermissions(QDir(opt).filePath(exe), QFile::permissions(QDir(opt).filePath(exe)) | kExec);
	QDir().mkpath(QDir(root).filePath(QStringLiteral("usr/bin")));
	if (!QFile::link(QStringLiteral("/opt/%1/%2").arg(pkg, exe), QDir(root).filePath(QStringLiteral("usr/bin/") + pkg))) {
		*error = tr("Could not create the link in /usr/bin");
		return false;
	}
	const bool icon = !spec.icon.isEmpty() && QFileInfo::exists(spec.icon);
	if (icon && !copyTree(spec.icon, QDir(root).filePath(QStringLiteral("usr/share/pixmaps/%1.png").arg(pkg)), error)) {
		return false;
	}
	return writeFile(QDir(root).filePath(QStringLiteral("usr/share/applications/%1.desktop").arg(pkg)), desktopEntry(spec, icon).toUtf8());
}

QStringList rootOwned()
{
	return { QStringLiteral("--uid"), QStringLiteral("0"), QStringLiteral("--gid"), QStringLiteral("0"), QStringLiteral("--uname"), QStringLiteral("root"),
		QStringLiteral("--gname"), QStringLiteral("root") };
}

bool buildDeb(const Spec &spec, const QString &out, QString *error)
{
	const QString tar = Archives::bsdtar();
	QTemporaryDir tmp;
	if (tar.isEmpty() || !tmp.isValid()) {
		*error = missingTool(Kind::Deb);
		return false;
	}
	const QString data = tmp.filePath(QStringLiteral("data"));
	const QString control = tmp.filePath(QStringLiteral("control"));
	if (!linuxTree(spec, data, error)
		|| !writeFile(QDir(control).filePath(QStringLiteral("control")), debControl(spec, debArch(spec.arch), (treeSize(data) + 1023) / 1024).toUtf8())) {
		return false;
	}
	const QStringList common = rootOwned() << QStringLiteral("--format") << QStringLiteral("gnutar") << QStringLiteral("-czf");
	if (!run(tar, QStringList(common) << tmp.filePath(QStringLiteral("control.tar.gz")) << QStringLiteral("-C") << control << QStringLiteral("."), error)
		|| !run(tar, QStringList(common) << tmp.filePath(QStringLiteral("data.tar.gz")) << QStringLiteral("-C") << data << QStringLiteral("."), error)) {
		return false;
	}
	QFile c(tmp.filePath(QStringLiteral("control.tar.gz")));
	QFile d(tmp.filePath(QStringLiteral("data.tar.gz")));
	if (!c.open(QIODevice::ReadOnly) || !d.open(QIODevice::ReadOnly)) {
		*error = tr("Could not read the package parts");
		return false;
	}
	const QByteArray deb = arArchive({ { QStringLiteral("debian-binary"), QByteArrayLiteral("2.0\n") }, { QStringLiteral("control.tar.gz"), c.readAll() },
		{ QStringLiteral("data.tar.gz"), d.readAll() } });
	if (!writeFile(out, deb)) {
		*error = tr("Could not write %1").arg(out);
		return false;
	}
	return true;
}

bool buildArch(const Spec &spec, const QString &out, QString *error)
{
	const QString tar = Archives::bsdtar();
	QTemporaryDir tmp;
	if (tar.isEmpty() || zstd().isEmpty() || !tmp.isValid()) {
		*error = missingTool(Kind::ArchPkg);
		return false;
	}
	const QString root = tmp.filePath(QStringLiteral("pkg"));
	if (!linuxTree(spec, root, error)
		|| !writeFile(QDir(root).filePath(QStringLiteral(".PKGINFO")), pkgInfo(spec, archArch(spec.arch), treeSize(root), QDateTime::currentSecsSinceEpoch()).toUtf8())) {
		return false;
	}
	// pacman reads .PKGINFO first, so it leads the archive.
	QStringList entries { QStringLiteral(".PKGINFO") };
	for (const QString &e : QDir(root).entryList(QDir::AllEntries | QDir::NoDotAndDotDot)) {
		entries << e;
	}
	const QString plain = tmp.filePath(QStringLiteral("pkg.tar"));
	if (!run(tar, rootOwned() << QStringLiteral("--format") << QStringLiteral("gnutar") << QStringLiteral("-cf") << plain << entries, error, root)) {
		return false;
	}
	QFile::remove(out);
	return run(zstd(), { QStringLiteral("-q"), QStringLiteral("-19"), QStringLiteral("-T0"), plain, QStringLiteral("-o"), out }, error);
}

bool buildApp(const Spec &spec, const QString &app, QString *error)
{
	const QFileInfo in(spec.input);
	if (in.suffix().compare(QLatin1String("app"), Qt::CaseInsensitive) == 0 && in.isDir()) {
		return copyTree(spec.input, app, error); // already an app
	}
	const QString contents = QDir(app).filePath(QStringLiteral("Contents"));
	QString exe;
	if (in.isDir()) {
		// The folder goes into Resources; a small launcher in MacOS starts the chosen program from there.
		if (!copyTree(spec.input, QDir(contents).filePath(QStringLiteral("Resources/app")), error)) {
			return false;
		}
		exe = packageName(spec.name);
		QString target = startProgram(spec);
		target.replace(QLatin1Char('"'), QStringLiteral("\\\""));
		const QByteArray launcher = QStringLiteral("#!/bin/sh\nhere=\"$(cd \"$(dirname \"$0\")\" && pwd)\"\ncd \"$here/../Resources/app\"\nexec \"./%1\" \"$@\"\n")
										.arg(target)
										.toUtf8();
		if (!writeFile(QDir(contents).filePath(QStringLiteral("MacOS/") + exe), launcher, kExec)) {
			*error = tr("Could not write %1").arg(app);
			return false;
		}
		QFile::setPermissions(QDir(contents).filePath(QStringLiteral("Resources/app/") + startProgram(spec)),
			QFile::permissions(QDir(contents).filePath(QStringLiteral("Resources/app/") + startProgram(spec))) | kExec);
	} else {
		exe = in.fileName();
		const QString to = QDir(contents).filePath(QStringLiteral("MacOS/") + exe);
		if (!copyTree(spec.input, to, error)) {
			return false;
		}
		QFile::setPermissions(to, QFile::permissions(to) | kExec);
	}
	bool icon = false;
	const QString iconutil = QStandardPaths::findExecutable(QStringLiteral("iconutil"));
	const QString sips = QStandardPaths::findExecutable(QStringLiteral("sips"));
	if (!spec.icon.isEmpty() && QFileInfo::exists(spec.icon) && !iconutil.isEmpty() && !sips.isEmpty()) {
		QTemporaryDir tmp;
		const QString set = tmp.filePath(QStringLiteral("icon.iconset"));
		QDir().mkpath(set);
		bool ok = tmp.isValid();
		for (int size : { 16, 32, 128, 256, 512 }) {
			for (int scale : { 1, 2 }) {
				const QString name = QStringLiteral("icon_%1x%1%2.png").arg(size).arg(scale == 2 ? QStringLiteral("@2x") : QString());
				const QString px = QString::number(size * scale);
				QString ignored;
				ok = ok && run(sips, { QStringLiteral("-z"), px, px, spec.icon, QStringLiteral("--out"), QDir(set).filePath(name) }, &ignored);
			}
		}
		QString ignored;
		icon = ok && run(iconutil, { QStringLiteral("-c"), QStringLiteral("icns"), set, QStringLiteral("-o"), QDir(contents).filePath(QStringLiteral("Resources/AppIcon.icns")) }, &ignored);
	}
	if (!writeFile(QDir(contents).filePath(QStringLiteral("Info.plist")), infoPlist(spec, exe, icon).toUtf8())) {
		*error = tr("Could not write %1").arg(app);
		return false;
	}
	// Apple silicon runs only signed code; an ad-hoc signature is enough on the computer that made it.
	const QString codesign = QStandardPaths::findExecutable(QStringLiteral("codesign"));
	if (!codesign.isEmpty()) {
		QString ignored;
		run(codesign, { QStringLiteral("--force"), QStringLiteral("--deep"), QStringLiteral("--sign"), QStringLiteral("-"), app }, &ignored);
	}
	return true;
}

bool buildDmg(const Spec &spec, const QString &out, QString *error)
{
	const QString hdiutil = QStandardPaths::findExecutable(QStringLiteral("hdiutil"));
	QTemporaryDir tmp;
	if (hdiutil.isEmpty() || !tmp.isValid()) {
		*error = missingTool(Kind::Dmg);
		return false;
	}
	const QString stage = tmp.filePath(QStringLiteral("stage"));
	if (!buildApp(spec, QDir(stage).filePath(fileName(spec, Kind::MacApp)), error)) {
		return false;
	}
	QFile::link(QStringLiteral("/Applications"), QDir(stage).filePath(QStringLiteral("Applications"))); // drag here to install
	QFile::remove(out);
	return run(hdiutil, { QStringLiteral("create"), QStringLiteral("-volname"), spec.name, QStringLiteral("-srcfolder"), stage, QStringLiteral("-ov"), QStringLiteral("-format"),
		QStringLiteral("UDZO"), out }, error);
}

bool buildNsis(const Spec &spec, const QString &out, QString *error)
{
	const QString tool = makensis();
	QTemporaryDir tmp;
	if (tool.isEmpty() || !tmp.isValid()) {
		*error = missingTool(Kind::WindowsInstaller);
		return false;
	}
	const QString files = tmp.filePath(QStringLiteral("files"));
	const QFileInfo in(spec.input);
	if (!copyTree(spec.input, in.isDir() ? files : QDir(files).filePath(in.fileName()), error)) {
		return false;
	}
	const QString script = tmp.filePath(QStringLiteral("installer.nsi"));
	// NSIS reads the script in the system code page unless it starts with a BOM.
	if (!writeFile(script, QByteArray("\xEF\xBB\xBF") + nsisScript(spec, files, out).toUtf8())) {
		*error = tr("Could not write %1").arg(script);
		return false;
	}
	return run(tool, { QStringLiteral("-V2"), script }, error);
}

QString xml(QString s)
{
	return s.replace(QLatin1Char('&'), QStringLiteral("&amp;")).replace(QLatin1Char('<'), QStringLiteral("&lt;")).replace(QLatin1Char('>'), QStringLiteral("&gt;"));
}

QString nsis(QString s)
{
	// Inside "…": $ starts a variable and $\" is a quote.
	return s.replace(QLatin1Char('$'), QStringLiteral("$$")).replace(QLatin1Char('"'), QStringLiteral("$\\\""));
}

QString oneLine(const QString &s)
{
	return QString(s).replace(QLatin1Char('\n'), QLatin1Char(' ')).trimmed();
}

} // namespace

QList<Kind> kinds()
{
	return { Kind::MacApp, Kind::Dmg, Kind::Deb, Kind::ArchPkg, Kind::WindowsInstaller };
}

QString label(Kind kind)
{
	switch (kind) {
	case Kind::MacApp: return tr("macOS app (.app)");
	case Kind::Dmg: return tr("macOS disk image (.dmg)");
	case Kind::Deb: return tr("Debian / Ubuntu package (.deb)");
	case Kind::ArchPkg: return tr("Arch Linux package (.pkg.tar.zst)");
	case Kind::WindowsInstaller: return tr("Windows installer (.exe)");
	}
	return {};
}

QString missingTool(Kind kind)
{
	switch (kind) {
	case Kind::MacApp: return {};
	case Kind::Dmg:
		return QStandardPaths::findExecutable(QStringLiteral("hdiutil")).isEmpty() ? tr("Disk images are made with hdiutil, which only macOS has.") : QString();
	case Kind::Deb: return Archives::bsdtar().isEmpty() ? tr("Needs bsdtar (libarchive).") : QString();
	case Kind::ArchPkg:
		return Archives::bsdtar().isEmpty() ? tr("Needs bsdtar (libarchive).") : zstd().isEmpty() ? tr("Needs zstd.") : QString();
	case Kind::WindowsInstaller: return makensis().isEmpty() ? tr("Needs NSIS (makensis).") : QString();
	}
	return {};
}

QString packageName(const QString &name)
{
	QString s = name.toLower();
	s.replace(QRegularExpression(QStringLiteral("[^a-z0-9+.]+")), QStringLiteral("-"));
	s.remove(QRegularExpression(QStringLiteral("^[-+.]+|[-+.]+$")));
	return s.isEmpty() ? QStringLiteral("app") : s;
}

QString startProgram(const Spec &spec)
{
	const QFileInfo in(spec.input);
	return in.isDir() ? QDir::cleanPath(spec.executable) : in.fileName();
}

QString fileName(const Spec &spec, Kind kind)
{
	const QString pkg = packageName(spec.name);
	switch (kind) {
	case Kind::MacApp: return spec.name + QStringLiteral(".app");
	case Kind::Dmg: return QStringLiteral("%1-%2.dmg").arg(spec.name, version(spec));
	case Kind::Deb: return QStringLiteral("%1_%2_%3.deb").arg(pkg, version(spec), debArch(spec.arch));
	case Kind::ArchPkg: return QStringLiteral("%1-%2-1-%3.pkg.tar.zst").arg(pkg, version(spec), archArch(spec.arch));
	case Kind::WindowsInstaller: return QStringLiteral("%1-%2-setup.exe").arg(spec.name, version(spec));
	}
	return {};
}

bool build(const Spec &spec, Kind kind, const QString &outDir, QString *outPath, QString *error)
{
	const QFileInfo in(spec.input);
	if (!in.exists()) {
		*error = tr("%1 does not exist").arg(spec.input);
		return false;
	}
	if (spec.name.trimmed().isEmpty() || spec.name.contains(QLatin1Char('/')) || spec.name.contains(QLatin1Char('\\'))) {
		*error = tr("Give the program a name without slashes");
		return false;
	}
	const QString start = startProgram(spec);
	if (in.isDir() && (start.isEmpty() || start.startsWith(QLatin1String("..")) || QDir::isAbsolutePath(start) || !QFileInfo(QDir(spec.input).filePath(start)).isFile())) {
		if ((kind != Kind::MacApp && kind != Kind::Dmg) || in.suffix().compare(QLatin1String("app"), Qt::CaseInsensitive) != 0) {
			*error = tr("Choose the program to start inside the folder");
			return false;
		}
	}
	QDir().mkpath(outDir);
	*outPath = QDir(outDir).filePath(fileName(spec, kind));
	switch (kind) {
	case Kind::MacApp:
		if (QFileInfo::exists(*outPath)) {
			QDir(*outPath).removeRecursively();
		}
		return buildApp(spec, *outPath, error);
	case Kind::Dmg: return buildDmg(spec, *outPath, error);
	case Kind::Deb: return buildDeb(spec, *outPath, error);
	case Kind::ArchPkg: return buildArch(spec, *outPath, error);
	case Kind::WindowsInstaller: return buildNsis(spec, *outPath, error);
	}
	return false;
}

QString infoPlist(const Spec &spec, const QString &executable, bool hasIcon)
{
	const QString id = spec.id.trimmed().isEmpty() ? QStringLiteral("com.example.") + packageName(spec.name) : spec.id.trimmed();
	QString s = QStringLiteral(
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
		"<plist version=\"1.0\">\n<dict>\n"
		"\t<key>CFBundleName</key>\n\t<string>%1</string>\n"
		"\t<key>CFBundleDisplayName</key>\n\t<string>%1</string>\n"
		"\t<key>CFBundleIdentifier</key>\n\t<string>%2</string>\n"
		"\t<key>CFBundleVersion</key>\n\t<string>%3</string>\n"
		"\t<key>CFBundleShortVersionString</key>\n\t<string>%3</string>\n"
		"\t<key>CFBundleExecutable</key>\n\t<string>%4</string>\n"
		"\t<key>CFBundlePackageType</key>\n\t<string>APPL</string>\n"
		"\t<key>CFBundleInfoDictionaryVersion</key>\n\t<string>6.0</string>\n"
		"\t<key>NSHighResolutionCapable</key>\n\t<true/>\n")
					.arg(xml(spec.name), xml(id), xml(version(spec)), xml(executable));
	if (hasIcon) {
		s += QStringLiteral("\t<key>CFBundleIconFile</key>\n\t<string>AppIcon</string>\n");
	}
	return s + QStringLiteral("</dict>\n</plist>\n");
}

QString debControl(const Spec &spec, const QString &arch, qint64 installedKiB)
{
	const QString desc = oneLine(spec.description).isEmpty() ? spec.name : oneLine(spec.description);
	return QStringLiteral("Package: %1\nVersion: %2\nArchitecture: %3\nMaintainer: %4\nInstalled-Size: %5\nSection: misc\nPriority: optional\nDescription: %6\n")
		.arg(packageName(spec.name), version(spec), arch, oneLine(spec.maintainer).isEmpty() ? QStringLiteral("Unknown <unknown@example.com>") : oneLine(spec.maintainer))
		.arg(installedKiB)
		.arg(desc);
}

QString pkgInfo(const Spec &spec, const QString &arch, qint64 installedBytes, qint64 buildTime)
{
	return QStringLiteral("pkgname = %1\npkgbase = %1\npkgver = %2-1\npkgdesc = %3\nbuilddate = %4\npackager = %5\nsize = %6\narch = %7\n")
		.arg(packageName(spec.name), version(spec), oneLine(spec.description).isEmpty() ? spec.name : oneLine(spec.description))
		.arg(buildTime)
		.arg(oneLine(spec.maintainer).isEmpty() ? QStringLiteral("Unknown Packager") : oneLine(spec.maintainer))
		.arg(installedBytes)
		.arg(arch);
}

QString desktopEntry(const Spec &spec, bool hasIcon)
{
	QString s = QStringLiteral("[Desktop Entry]\nType=Application\nName=%1\nExec=/usr/bin/%2 %U\nTerminal=false\nCategories=Utility;\n").arg(oneLine(spec.name), packageName(spec.name));
	if (!oneLine(spec.description).isEmpty()) {
		s += QStringLiteral("Comment=%1\n").arg(oneLine(spec.description));
	}
	if (hasIcon) {
		s += QStringLiteral("Icon=%1\n").arg(packageName(spec.name));
	}
	return s;
}

QString nsisScript(const Spec &spec, const QString &sourceDir, const QString &outFile)
{
	QString exe = startProgram(spec);
	exe.replace(QLatin1Char('/'), QLatin1Char('\\'));
	const QString key = QStringLiteral("Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\") + packageName(spec.name);
	const QString name = nsis(spec.name);
	return QStringLiteral(
		"Unicode true\n"
		"!include \"MUI2.nsh\"\n"
		"Name \"%1\"\n"
		"OutFile \"%2\"\n"
		"InstallDir \"$PROGRAMFILES64\\%1\"\n"
		"InstallDirRegKey HKLM \"%3\" \"InstallLocation\"\n"
		"RequestExecutionLevel admin\n"
		"!insertmacro MUI_PAGE_DIRECTORY\n"
		"!insertmacro MUI_PAGE_INSTFILES\n"
		"!insertmacro MUI_UNPAGE_CONFIRM\n"
		"!insertmacro MUI_UNPAGE_INSTFILES\n"
		"!insertmacro MUI_LANGUAGE \"English\"\n"
		"Section \"Install\"\n"
		"  SetOutPath \"$INSTDIR\"\n"
		"  File /r \"%4\\*\"\n"
		"  WriteUninstaller \"$INSTDIR\\Uninstall.exe\"\n"
		"  CreateShortCut \"$SMPROGRAMS\\%1.lnk\" \"$INSTDIR\\%5\"\n"
		"  WriteRegStr HKLM \"%3\" \"DisplayName\" \"%1\"\n"
		"  WriteRegStr HKLM \"%3\" \"DisplayVersion\" \"%6\"\n"
		"  WriteRegStr HKLM \"%3\" \"Publisher\" \"%7\"\n"
		"  WriteRegStr HKLM \"%3\" \"InstallLocation\" \"$INSTDIR\"\n"
		"  WriteRegStr HKLM \"%3\" \"UninstallString\" \"$\\\"$INSTDIR\\Uninstall.exe$\\\"\"\n"
		"SectionEnd\n"
		"Section \"Uninstall\"\n"
		"  Delete \"$SMPROGRAMS\\%1.lnk\"\n"
		"  RMDir /r \"$INSTDIR\"\n"
		"  DeleteRegKey HKLM \"%3\"\n"
		"SectionEnd\n")
		.arg(name, nsis(QDir::toNativeSeparators(outFile)), key, nsis(QDir::toNativeSeparators(sourceDir)), nsis(exe), nsis(version(spec)), nsis(oneLine(spec.maintainer)));
}

QByteArray arArchive(const QList<std::pair<QString, QByteArray>> &members)
{
	QByteArray out("!<arch>\n");
	for (const auto &[name, data] : members) {
		// name/16 mtime/12 uid/6 gid/6 mode/8 size/10 "`\n"; data is padded to an even length.
		QByteArray header;
		header += name.toLatin1().left(16).leftJustified(16, ' ');
		header += QByteArray::number(QDateTime::currentSecsSinceEpoch()).leftJustified(12, ' ');
		header += QByteArray("0").leftJustified(6, ' ');
		header += QByteArray("0").leftJustified(6, ' ');
		header += QByteArray("100644").leftJustified(8, ' ');
		header += QByteArray::number(data.size()).leftJustified(10, ' ');
		header += "`\n";
		out += header + data;
		if (data.size() % 2) {
			out += '\n';
		}
	}
	return out;
}

} // namespace Packager
