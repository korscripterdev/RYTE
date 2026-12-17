#include "ui/FileActions.h"

#include "theme/ThemeManager.h"

#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

namespace FileActions {

namespace {

QString tr(const char *text)
{
	return QCoreApplication::translate("FileActions", text);
}

} // namespace

QString revealLabel()
{
#ifdef Q_OS_MACOS
	return tr("Reveal in Finder");
#elif defined(Q_OS_WIN)
	return tr("Reveal in File Explorer");
#else
	return tr("Open Containing Folder");
#endif
}

void copyPath(const QString &path)
{
	QApplication::clipboard()->setText(QDir::toNativeSeparators(path));
}

bool saveCopyAs(QWidget *parent, const QString &path)
{
	const QFileInfo fi(path);
	const QString target = QFileDialog::getSaveFileName(parent, tr("Save a Copy As"), fi.absoluteFilePath(),
		fi.suffix().isEmpty() ? QString() : QStringLiteral("*.%1").arg(fi.suffix()));
	if (target.isEmpty() || QFileInfo(target).absoluteFilePath() == fi.absoluteFilePath()) {
		return false;
	}
	if (QFile::exists(target)) {
		QFile::remove(target);
	}
	if (!QFile::copy(path, target)) {
		QMessageBox::warning(parent, tr("Save a Copy As"), tr("Could not save %1").arg(QDir::toNativeSeparators(target)));
		return false;
	}
	return true;
}

void reveal(const QString &path)
{
#ifdef Q_OS_MACOS
	QProcess::startDetached(QStringLiteral("open"), { QStringLiteral("-R"), path });
#elif defined(Q_OS_WIN)
	QProcess::startDetached(QStringLiteral("explorer.exe"), { QStringLiteral("/select,"), QDir::toNativeSeparators(path) });
#else
	QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}

bool isRunnable(const QString &path)
{
	const QFileInfo fi(path);
	const QString suffix = fi.suffix().toLower();
	static const QStringList anywhere { QStringLiteral("sh"), QStringLiteral("command"), QStringLiteral("py"), QStringLiteral("jar") };
#ifdef Q_OS_MACOS
	static const QStringList own { QStringLiteral("app"), QStringLiteral("pkg"), QStringLiteral("mpkg"), QStringLiteral("dmg") };
#elif defined(Q_OS_WIN)
	static const QStringList own { QStringLiteral("exe"), QStringLiteral("msi"), QStringLiteral("bat"), QStringLiteral("cmd"), QStringLiteral("ps1"), QStringLiteral("com") };
#else
	static const QStringList own { QStringLiteral("appimage"), QStringLiteral("deb"), QStringLiteral("rpm"), QStringLiteral("run"), QStringLiteral("bin") };
#endif
	if (own.contains(suffix) || anywhere.contains(suffix)) {
		return true;
	}
#ifndef Q_OS_WIN
	if (suffix == QLatin1String("exe") || suffix == QLatin1String("msi")) {
		return !QStandardPaths::findExecutable(QStringLiteral("wine")).isEmpty();
	}
	return fi.isFile() && fi.isExecutable() && suffix.isEmpty();
#else
	return false;
#endif
}

void run(QWidget *parent, const QString &path)
{
	const QFileInfo fi(path);
	const QString name = fi.fileName();
	if (QMessageBox::question(parent, tr("Run Program"),
			tr("Run %1?\n\nA program can change files and settings on this computer. Run only programs you trust.").arg(name),
			QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel)
		!= QMessageBox::Yes) {
		return;
	}
	const QString suffix = fi.suffix().toLower();
	const QString dir = fi.absolutePath();
	bool started = false;
	if (suffix == QLatin1String("py")) {
		const QString python = QStandardPaths::findExecutable(QStringLiteral("python3")).isEmpty() ? QStringLiteral("python") : QStringLiteral("python3");
		started = QProcess::startDetached(python, { fi.absoluteFilePath() }, dir);
	} else if (suffix == QLatin1String("jar")) {
		started = QProcess::startDetached(QStringLiteral("java"), { QStringLiteral("-jar"), fi.absoluteFilePath() }, dir);
	} else if (suffix == QLatin1String("sh") || suffix == QLatin1String("command")) {
		started = QProcess::startDetached(QStringLiteral("/bin/sh"), { fi.absoluteFilePath() }, dir);
	}
#ifdef Q_OS_MACOS
	else {
		// open runs apps, opens installers in Installer and mounts disk images.
		started = QProcess::startDetached(QStringLiteral("open"), { fi.absoluteFilePath() });
	}
#elif defined(Q_OS_WIN)
	else if (suffix == QLatin1String("msi")) {
		started = QProcess::startDetached(QStringLiteral("msiexec"), { QStringLiteral("/i"), QDir::toNativeSeparators(fi.absoluteFilePath()) }, dir);
	} else if (suffix == QLatin1String("ps1")) {
		started = QProcess::startDetached(QStringLiteral("powershell"), { QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"), QStringLiteral("-File"), QDir::toNativeSeparators(fi.absoluteFilePath()) }, dir);
	} else {
		started = QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absoluteFilePath()));
	}
#else
	else if (suffix == QLatin1String("exe") || suffix == QLatin1String("msi")) {
		const QStringList arguments = suffix == QLatin1String("msi")
			? QStringList { QStringLiteral("msiexec"), QStringLiteral("/i"), fi.absoluteFilePath() }
			: QStringList { fi.absoluteFilePath() };
		started = QProcess::startDetached(QStringLiteral("wine"), arguments, dir);
	} else if (suffix == QLatin1String("deb") || suffix == QLatin1String("rpm")) {
		started = QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absoluteFilePath())); // the software installer
	} else {
		if (!fi.isExecutable()) {
			QFile::setPermissions(path, QFile::permissions(path) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
		}
		started = QProcess::startDetached(fi.absoluteFilePath(), {}, dir);
	}
#endif
	if (!started) {
		QMessageBox::warning(parent, tr("Run Program"), tr("Could not start %1.").arg(name));
	}
}

void openWith(QWidget *parent, const QString &path)
{
#ifdef Q_OS_WIN
	QProcess::startDetached(QStringLiteral("rundll32.exe"), { QStringLiteral("shell32.dll,OpenAs_RunDLL"), QDir::toNativeSeparators(path) });
	Q_UNUSED(parent)
#elif defined(Q_OS_MACOS)
	const QString app = QFileDialog::getOpenFileName(parent, tr("Open With"), QStringLiteral("/Applications"), tr("Applications (*.app)"));
	if (!app.isEmpty() && !QProcess::startDetached(QStringLiteral("open"), { QStringLiteral("-a"), app, path })) {
		QMessageBox::warning(parent, tr("Open With"), tr("Could not open %1 with %2.").arg(QFileInfo(path).fileName(), QFileInfo(app).completeBaseName()));
	}
#else
	const QString program = QFileDialog::getOpenFileName(parent, tr("Open With"), QStringLiteral("/usr/bin"));
	if (!program.isEmpty() && !QProcess::startDetached(program, { path })) {
		QMessageBox::warning(parent, tr("Open With"), tr("Could not open %1 with %2.").arg(QFileInfo(path).fileName(), QFileInfo(program).fileName()));
	}
#endif
}

void addTo(QMenu *menu, QWidget *parent, const QString &path)
{
	menu->addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy Path"), parent, [path] { copyPath(path); });
	menu->addAction(RYTE_THEME.icon(QStringLiteral("save")), tr("Save a Copy As…"), parent, [parent, path] { saveCopyAs(parent, path); });
	menu->addAction(RYTE_THEME.icon(QStringLiteral("folder")), revealLabel(), parent, [path] { reveal(path); });
	menu->addAction(RYTE_THEME.icon(QStringLiteral("external")), tr("Open With…"), parent, [parent, path] { openWith(parent, path); });
}

}
