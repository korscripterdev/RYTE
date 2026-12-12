// Game scene editor › Export Center: HTML5 page, web app (PWA) folder, itch.io zip, desktop program.
#include "studio/game/SceneEditor.h"

#include "office/common/EditorKit.h"
#include "studio/game/GameExport.h"
#include "studio/game/GameRuntime.h"

#include <QApplication>
#include <QButtonGroup>
#include <QLibraryInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSaveFile>
#include <QVBoxLayout>

namespace {
// Writes the files and reads each back, so "exported" is only said when they are really there.
bool writeAll(const QString &dir, const QList<GameExport::File> &files, QString *error)
{
	if (!QDir().mkpath(dir)) {
		*error = SceneEditor::tr("Could not create %1").arg(QDir::toNativeSeparators(dir));
		return false;
	}
	for (const GameExport::File &f : files) {
		QSaveFile out(QDir(dir).filePath(f.name));
		if (!out.open(QIODevice::WriteOnly) || out.write(f.data) != f.data.size() || !out.commit()) {
			*error = out.errorString();
			return false;
		}
		if (QFileInfo(QDir(dir).filePath(f.name)).size() != f.data.size()) {
			*error = SceneEditor::tr("%1 was not written completely").arg(f.name);
			return false;
		}
	}
	return true;
}
} // namespace

void SceneEditor::exportGame()
{
	const QString folder = QFileInfo(m_path).absolutePath();
	const QString base = QFileInfo(m_path).completeBaseName();
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Export Game"));
	auto *l = new QVBoxLayout(&dialog);
	auto *group = new QButtonGroup(&dialog);
	const QList<QPair<QString, QString>> targets {
		{ tr("HTML5 page"), tr("One .html file with the game, the engine and every asset. Opens in any browser, also from a USB stick.") },
		{ tr("Web app (PWA)"), tr("A folder to put on a web server (HTTPS): players can install it on a phone or computer and play offline after the first visit.") },
		{ tr("itch.io (zip)"), tr("A .zip with index.html at the top: upload it on itch.io as an HTML game.") },
		{ tr("Desktop program (this system)"), tr("A program that plays the game in its own window (F11 for full screen), with the Qt libraries copied in when macdeployqt or windeployqt is found.") } };
	for (int i = 0; i < targets.size(); ++i) {
		auto *radio = new QRadioButton(targets[i].first, &dialog);
		radio->setChecked(i == 0);
		group->addButton(radio, i);
		l->addWidget(radio);
		auto *note = new QLabel(targets[i].second, &dialog);
		note->setObjectName(QStringLiteral("Muted"));
		note->setWordWrap(true);
		note->setContentsMargins(24, 0, 0, 6);
		l->addWidget(note);
	}
	const QStringList problems = GameExport::check(m_scene, folder);
	auto *checks = new QLabel(problems.isEmpty() ? tr("Checks: no problems found.") : tr("Checks:\n• %1").arg(problems.join(QStringLiteral("\n• "))), &dialog);
	checks->setWordWrap(true);
	l->addWidget(checks);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
	buttons->addButton(tr("Export…"), QDialogButtonBox::AcceptRole);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	l->addWidget(buttons);
	if (dialog.exec() != QDialog::Accepted) return;

	const int target = group->checkedId();
	QString error, where;
	qint64 bytes = 0;
	int count = 0;
	if (target == 3) {
		const QString parent = QFileDialog::getExistingDirectory(this, tr("Folder for the Desktop Program"), folder);
		if (parent.isEmpty()) return;
#ifdef Q_OS_MACOS
		where = QDir(parent).filePath(base + QStringLiteral(".app"));
		const QString player = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("ryte-player"));
		const QString deployTool = QStringLiteral("macdeployqt");
#elif defined(Q_OS_WIN)
		where = QDir(parent).filePath(base);
		const QString player = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("ryte-player.exe"));
		const QString deployTool = QStringLiteral("windeployqt");
#else
		where = QDir(parent).filePath(base);
		const QString player = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("ryte-player"));
		const QString deployTool;
#endif
		if (QDir(where).exists() && !QDir(where).isEmpty()
			&& QMessageBox::question(this, tr("Export Game"), tr("%1 already exists. Replace the exported files in it?").arg(QDir::toNativeSeparators(where))) != QMessageBox::Yes) {
			return;
		}
		const QString exe = GameExport::desktop(m_scene, folder, player, where, &error);
		if (exe.isEmpty()) {
			EditorKit::showError(this, tr("Export Game"), error);
			return;
		}
		// The Qt libraries, so it also runs where Qt isn't installed.
		const QString tool = deployTool.isEmpty() ? QString()
			: QStandardPaths::findExecutable(deployTool, { QLibraryInfo::path(QLibraryInfo::BinariesPath) }).isEmpty() ? QStandardPaths::findExecutable(deployTool)
			: QStandardPaths::findExecutable(deployTool, { QLibraryInfo::path(QLibraryInfo::BinariesPath) });
		QString note;
		if (tool.isEmpty()) {
			note = tr("The Qt libraries were not copied in (no macdeployqt or windeployqt found), so it runs only where Qt 6 is installed.");
		} else {
			QApplication::setOverrideCursor(Qt::WaitCursor);
			QProcess deploy;
			deploy.start(tool, { where.endsWith(QLatin1String(".app")) ? where : exe });
			bool done = deploy.waitForFinished(5 * 60 * 1000) && deploy.exitStatus() == QProcess::NormalExit;
#ifdef Q_OS_MACOS
			// macdeployqt leaves copied libraries with broken signatures, and macOS won't start such an app:
			// sign it again for this computer (ad hoc) and only call it done when the signature checks out.
			QProcess sign;
			sign.start(QStringLiteral("codesign"), { QStringLiteral("--force"), QStringLiteral("--deep"), QStringLiteral("-s"), QStringLiteral("-"), where });
			sign.waitForFinished(2 * 60 * 1000);
			QProcess verify;
			verify.start(QStringLiteral("codesign"), { QStringLiteral("--verify"), QStringLiteral("--deep"), where });
			done = done && verify.waitForFinished(2 * 60 * 1000) && verify.exitCode() == 0;
#else
			done = done && deploy.exitCode() == 0;
#endif
			QApplication::restoreOverrideCursor();
			note = done ? tr("Qt libraries copied in with %1.").arg(QFileInfo(tool).fileName())
						: tr("%1 failed, so the Qt libraries may be missing: %2").arg(QFileInfo(tool).fileName(), QString::fromLocal8Bit(deploy.readAllStandardError()).trimmed().left(300));
		}
		m_status->setText(tr("Exported the desktop program to %1. %2").arg(QDir::toNativeSeparators(where), note));
		return;
	}
	if (target == 1) {
		const QString parent = QFileDialog::getExistingDirectory(this, tr("Folder for the Web App"), folder);
		if (parent.isEmpty()) return;
		where = QDir(parent).filePath(base + QStringLiteral("-web"));
		if (QDir(where).exists() && !QDir(where).isEmpty()
			&& QMessageBox::question(this, tr("Export Game"), tr("%1 already exists. Replace the exported files in it?").arg(QDir::toNativeSeparators(where))) != QMessageBox::Yes) {
			return;
		}
		// The icon is the scene as it looks in the editor.
		QImage icon(512, 512, QImage::Format_ARGB32_Premultiplied);
		icon.fill(Qt::black);
		if (m_preview && !m_preview->displayList().isEmpty()) {
			const double w = m_scene.value(QStringLiteral("width")).toDouble(960), h = m_scene.value(QStringLiteral("height")).toDouble(540);
			icon = QImage(int(w), int(h), QImage::Format_ARGB32_Premultiplied);
			QPainter p(&icon);
			m_preview->paint(p, QRectF(0, 0, w, h), m_preview->displayList());
		}
		const QList<GameExport::File> files = GameExport::webApp(m_scene, folder, icon, &error);
		if (files.isEmpty() || !writeAll(where, files, &error)) {
			EditorKit::showError(this, tr("Export Game"), error);
			return;
		}
		count = int(files.size());
		for (const GameExport::File &f : files) bytes += f.data.size();
	} else {
		const bool zip = target == 2;
		where = EditorKit::saveFileName(this, tr("Export Game"), base + (zip ? QStringLiteral(".zip") : QStringLiteral(".html")), zip ? tr("Zip archive (*.zip)") : tr("Web page (*.html)"));
		if (where.isEmpty()) return;
		const QByteArray data = zip ? GameExport::itchZip(m_scene, folder, &error) : GameExport::html(m_scene, folder, &error);
		if (data.isEmpty()) {
			EditorKit::showError(this, tr("Export Game"), error);
			return;
		}
		if (!EditorKit::writeFile(this, where, data)) return;
		if (QFileInfo(where).size() != data.size()) {
			EditorKit::showError(this, tr("Export Game"), tr("%1 was not written completely").arg(QDir::toNativeSeparators(where)));
			return;
		}
		count = 1;
		bytes = data.size();
	}
	m_status->setText(tr("Exported %n file(s), %1 KB, to %2", nullptr, count).arg(qMax<qint64>(1, bytes / 1024)).arg(QDir::toNativeSeparators(where)));
}
