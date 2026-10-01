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

void addTo(QMenu *menu, QWidget *parent, const QString &path)
{
	menu->addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy Path"), parent, [path] { copyPath(path); });
	menu->addAction(RYTE_THEME.icon(QStringLiteral("save")), tr("Save a Copy As…"), parent, [parent, path] { saveCopyAs(parent, path); });
	menu->addAction(RYTE_THEME.icon(QStringLiteral("folder")), revealLabel(), parent, [path] { reveal(path); });
}

}
