// Game scene editor › Export Center: HTML5 page, web app (PWA) folder, itch.io zip.
#include "studio/game/SceneEditor.h"

#include "office/common/EditorKit.h"
#include "studio/game/GameExport.h"
#include "studio/game/GameRuntime.h"

#include <QButtonGroup>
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
		{ tr("itch.io (zip)"), tr("A .zip with index.html at the top: upload it on itch.io as an HTML game.") } };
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
