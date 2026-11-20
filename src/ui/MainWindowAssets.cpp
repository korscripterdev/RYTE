// Asset checks: images and sounds too big for mobile and the web, textures whose sides are not a
// power of two (game projects), shown in Problems with a Compress button.
#include "ui/MainWindow.h"

#include "core/Diagnostics.h"
#include "core/Settings.h"
#include "core/Workspace.h"
#include "project/AssetCheck.h"
#include "ui/MainWindowPanels.h"
#include "ui/Toast.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <QtConcurrent>

namespace {

constexpr const char *kOwner = "assets";

// The project-wide limits; power-of-two is decided again per file for textures / sprites folders.
AssetCheck::Limits limitsFor(const QString &root)
{
	AssetCheck::Limits l;
	l.imageBytes = qint64(Settings::intValue("assets.maxImageKB")) * 1024;
	l.audioBytes = qint64(Settings::intValue("assets.maxAudioKB")) * 1024;
	l.maxSide = Settings::intValue("assets.maxTextureSize");
	const QString pot = Settings::stringValue("assets.powerOfTwo");
	l.powerOfTwo = pot == QLatin1String("always") || (pot == QLatin1String("auto") && AssetCheck::looksLikeGameAsset(root, QString()));
	return l;
}

QString backupFolder()
{
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/asset-backups/")
		+ QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-hhmmss"));
}

} // namespace

void MainWindow::checkAssets()
{
	Diagnostics::instance().clearOwner(QString::fromLatin1(kOwner));
	if (!Settings::boolValue("assets.checks")) {
		return;
	}
	QStringList roots = Workspace::paths();
	if (roots.isEmpty() && !m_root.isEmpty()) {
		roots << m_root;
	}
	if (roots.isEmpty()) {
		return;
	}
	const QString root = roots.first();
	const AssetCheck::Limits base = limitsFor(root);
	const bool potEverywhere = Settings::stringValue("assets.powerOfTwo") == QLatin1String("always");
	const bool potOff = Settings::stringValue("assets.powerOfTwo") == QLatin1String("off");
	QPointer<MainWindow> self(this);
	// Reading headers of thousands of files: off the UI thread.
	(void)QtConcurrent::run([self, roots, root, base, potEverywhere, potOff] {
		QList<QPair<QString, QList<LspDiagnostic>>> found;
		for (const QString &path : AssetCheck::findAssets(roots)) {
			AssetCheck::Limits limits = base;
			limits.powerOfTwo = !potOff && (potEverywhere || base.powerOfTwo || AssetCheck::looksLikeGameAsset(QString(), path));
			const QList<LspDiagnostic> problems = AssetCheck::check(path, limits);
			if (!problems.isEmpty()) {
				found << qMakePair(path, problems);
			}
			if (found.size() >= 300) {
				break; // shortcut: the first 300 flagged files only; the panel gets slow beyond that
			}
		}
		QMetaObject::invokeMethod(qApp, [self, found] {
			if (!self) {
				return;
			}
			for (const auto &f : found) {
				Diagnostics::instance().set(QString::fromLatin1(kOwner), f.first, f.second);
			}
		});
	});
}

void MainWindow::compressAsset(const QString &path)
{
	const QString root = Workspace::paths().value(0, m_root);
	AssetCheck::Limits limits = limitsFor(root);
	const QString pot = Settings::stringValue("assets.powerOfTwo");
	limits.powerOfTwo = pot != QLatin1String("off") && (limits.powerOfTwo || AssetCheck::looksLikeGameAsset(QString(), path));
	const auto recheck = [path, limits] {
		Diagnostics::instance().set(QString::fromLatin1(kOwner), path, AssetCheck::check(path, limits));
	};
	if (AssetCheck::isImage(path)) {
		QString report;
		QString error;
		if (AssetCheck::compressImage(path, limits, backupFolder(), &report, &error)) {
			notify(report, Toast::Success);
		} else {
			notify(tr("%1: %2").arg(QFileInfo(path).fileName(), error), Toast::Warning);
		}
		recheck();
		return;
	}
	// Sounds need ffmpeg; RYTE has no audio encoders of its own.
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) {
		notify(tr("Compressing sounds needs ffmpeg (https://ffmpeg.org; Homebrew: brew install ffmpeg, Windows: winget install ffmpeg)."), Toast::Warning);
		return;
	}
	const QFileInfo fi(path);
	const QString temp = fi.absolutePath() + QStringLiteral("/.ryte-compress.") + fi.suffix();
	auto *process = new QProcess(this);
	process->setProcessChannelMode(QProcess::MergedChannels);
	notify(tr("Compressing %1…").arg(fi.fileName()));
	connect(process, &QProcess::finished, this, [this, process, path, temp, recheck](int code) {
		process->deleteLater();
		const qint64 before = QFileInfo(path).size();
		const qint64 after = QFileInfo(temp).size();
		if (code != 0 || after <= 0) {
			QFile::remove(temp);
			notify(tr("ffmpeg could not compress %1").arg(QFileInfo(path).fileName()), Toast::Error);
			appendExtensionOutput(QStringLiteral("Assets"), QString::fromLocal8Bit(process->readAll()), true, true, false);
			return;
		}
		if (after >= before) {
			QFile::remove(temp);
			notify(tr("%1 is already as small as it gets in this format").arg(QFileInfo(path).fileName()), Toast::Warning);
			return;
		}
		const QString backups = backupFolder();
		QDir().mkpath(backups);
		const QString backup = QDir(backups).filePath(QFileInfo(path).fileName());
		if (!QFile::copy(path, backup) || !QFile::remove(path) || !QFile::rename(temp, path)) {
			QFile::remove(temp);
			notify(tr("Could not replace %1").arg(QFileInfo(path).fileName()), Toast::Error);
			return;
		}
		notify(tr("%1: %2 → %3 (original kept in %4)")
				   .arg(QFileInfo(path).fileName(), QLocale().formattedDataSize(before), QLocale().formattedDataSize(after), QDir::toNativeSeparators(backups)),
			Toast::Success);
		recheck();
	});
	process->start(ffmpeg, AssetCheck::audioArguments(path, temp));
}
