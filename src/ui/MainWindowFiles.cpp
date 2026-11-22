// Files: imports that follow a rename, files from outside the workspace, read-only files and
// large files.
#include "ui/MainWindow.h"

#include "core/Settings.h"
#include "core/TextCodec.h"
#include "core/Workspace.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "editor/EditorTab.h"
#include "ui/Toast.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

bool isSourceFile(const QString &path)
{
	static const QStringList suffixes = { QStringLiteral("js"), QStringLiteral("jsx"), QStringLiteral("ts"), QStringLiteral("tsx"), QStringLiteral("mjs"),
		QStringLiteral("cjs"), QStringLiteral("vue"), QStringLiteral("svelte"), QStringLiteral("py"), QStringLiteral("c"), QStringLiteral("cc"),
		QStringLiteral("cpp"), QStringLiteral("cxx"), QStringLiteral("h"), QStringLiteral("hh"), QStringLiteral("hpp"), QStringLiteral("m"),
		QStringLiteral("mm"), QStringLiteral("css"), QStringLiteral("scss"), QStringLiteral("less"), QStringLiteral("html"), QStringLiteral("php"),
		QStringLiteral("rb"), QStringLiteral("lua"), QStringLiteral("go"), QStringLiteral("rs"), QStringLiteral("java"), QStringLiteral("kt"),
		QStringLiteral("cs"), QStringLiteral("dart"), QStringLiteral("swift"), QStringLiteral("md") };
	return suffixes.contains(QFileInfo(path).suffix().toLower());
}

bool skippedFolder(const QString &name)
{
	static const QStringList skip = { QStringLiteral(".git"), QStringLiteral("node_modules"), QStringLiteral("build"), QStringLiteral("dist"),
		QStringLiteral("out"), QStringLiteral(".venv"), QStringLiteral("venv"), QStringLiteral("__pycache__"), QStringLiteral("target"), QStringLiteral(".gradle") };
	return skip.contains(name);
}

} // namespace

// After a file is renamed in the explorer: import / include / require lines that name the old
// file are offered to be changed to the new name (files.updateImportsOnRename).
void MainWindow::updateImportsAfterRename(const QString &from, const QString &to)
{
	const QString mode = Settings::stringValue("files.updateImportsOnRename");
	const QString oldBase = QFileInfo(from).completeBaseName();
	const QString newBase = QFileInfo(to).completeBaseName();
	if (mode == QLatin1String("never") || oldBase == newBase || oldBase.size() < 2 || Workspace::paths().isEmpty() || QFileInfo(to).isDir()) {
		return;
	}
	static const QRegularExpression importLine(QStringLiteral(
		"^\\s*(import\\b|from\\b|#\\s*include\\b|@import\\b|@use\\b|require\\b|require_relative\\b|use\\b|using\\b|export\\b.*\\bfrom\\b|mod\\b|"
		".*\\brequire\\s*\\(|.*\\bimport\\s*\\(|<script\\b|<link\\b|\\[.*\\]\\()"));
	const QRegularExpression name(QStringLiteral("(?<=[/\"'.\\s<(])%1(?=[.\"'>/\\s;)]|$)").arg(QRegularExpression::escape(oldBase)));
	QHash<QString, QString> updated;
	int lines = 0;
	int scanned = 0;
	for (const QString &root : Workspace::paths()) {
		QDirIterator it(root, QDir::Files, QDirIterator::Subdirectories);
		while (it.hasNext() && scanned < 4000) {
			const QString path = it.next();
			const QStringList parts = QDir(root).relativeFilePath(path).split(QLatin1Char('/'));
			if (std::any_of(parts.begin(), parts.end() - 1, skippedFolder) || !isSourceFile(path) || it.fileInfo().size() > 1024 * 1024
				|| CodeEditorTab::samePath(path, to)) {
				continue;
			}
			++scanned;
			QString text;
			bool open = false;
			for (EditorTab *tab : allTabs()) {
				auto *code = qobject_cast<CodeEditorTab *>(tab);
				if (code && CodeEditorTab::samePath(code->filePath(), path)) {
					text = code->editor()->toPlainText();
					open = true;
					break;
				}
			}
			if (!open) {
				QFile f(path);
				if (!f.open(QIODevice::ReadOnly)) {
					continue;
				}
				const QByteArray data = f.readAll();
				text = TextCodec::decode(data, TextCodec::detect(data, true));
			}
			if (!text.contains(oldBase)) {
				continue;
			}
			QStringList rows = text.split(QLatin1Char('\n'));
			bool changed = false;
			for (QString &row : rows) {
				if (importLine.match(row).hasMatch() && name.match(row).hasMatch()) {
					row.replace(name, newBase);
					changed = true;
					++lines;
				}
			}
			if (changed) {
				updated.insert(path, rows.join(QLatin1Char('\n')));
			}
		}
	}
	if (updated.isEmpty()) {
		return;
	}
	if (mode != QLatin1String("always")) {
		QMessageBox box(this);
		box.setWindowTitle(tr("Update Imports"));
		box.setText(tr("%1 was renamed to %2.").arg(QFileInfo(from).fileName(), QFileInfo(to).fileName()));
		box.setInformativeText(tr("Update %n import line(s) that name it?", nullptr, lines) + QStringLiteral("\n\n")
			+ QStringList(updated.keys()).replaceInStrings(QRegularExpression(QStringLiteral("^.*/")), QString()).join(QStringLiteral(", ")));
		QPushButton *yes = box.addButton(tr("Update"), QMessageBox::AcceptRole);
		box.addButton(tr("Skip"), QMessageBox::RejectRole);
		box.exec();
		if (box.clickedButton() != yes) {
			return;
		}
	}
	for (auto it = updated.constBegin(); it != updated.constEnd(); ++it) {
		CodeEditorTab *open = nullptr;
		for (EditorTab *tab : allTabs()) {
			auto *code = qobject_cast<CodeEditorTab *>(tab);
			if (code && CodeEditorTab::samePath(code->filePath(), it.key())) {
				open = code;
			}
		}
		if (open) {
			open->editor()->replaceAllText(it.value()); // stays unsaved and undoable
			continue;
		}
		QFile in(it.key());
		QByteArray data;
		if (in.open(QIODevice::ReadOnly)) {
			data = in.readAll();
			in.close();
		}
		const QString encoding = TextCodec::detect(data, true);
		QString text = it.value();
		if (data.contains("\r\n")) {
			text.replace(QLatin1Char('\n'), QLatin1String("\r\n"));
		}
		QSaveFile out(it.key());
		if (out.open(QIODevice::WriteOnly)) {
			out.write(TextCodec::encode(text, encoding));
			out.commit();
		}
	}
	notify(tr("Updated %n import line(s).", nullptr, lines), Toast::Success);
}

// A file from outside the open folders: offer (once per folder) to add its folder.
void MainWindow::offerFolderOf(const QString &path)
{
	if (Workspace::paths().isEmpty() || !Settings::boolValue("files.offerOutsideFolder")) {
		return;
	}
	const QString folder = QFileInfo(path).absolutePath();
	// Copies RYTE made itself (a remote file, a file from inside an archive) live in the temporary
	// folder: adding that folder to the workspace is never what the user wants.
	const QString temp = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).canonicalPath();
	if (!temp.isEmpty() && QFileInfo(folder).canonicalFilePath().startsWith(temp + QLatin1Char('/'))) {
		return;
	}
	for (const QString &root : Workspace::paths()) {
		if (QDir::cleanPath(path).startsWith(QDir::cleanPath(root) + QLatin1Char('/'))) {
			return;
		}
	}
	if (m_offeredFolders.contains(folder)) {
		return;
	}
	m_offeredFolders.insert(folder);
	auto *box = new QMessageBox(this);
	box->setAttribute(Qt::WA_DeleteOnClose);
	box->setWindowTitle(tr("File Outside the Workspace"));
	box->setText(tr("%1 is not in the open folders.").arg(QFileInfo(path).fileName()));
	box->setInformativeText(tr("Add its folder %1 to the workspace? Search, Quick Open and Git then cover it too.").arg(QDir::toNativeSeparators(folder)));
	QPushButton *add = box->addButton(tr("Add Folder"), QMessageBox::AcceptRole);
	box->addButton(tr("Not Now"), QMessageBox::RejectRole);
	connect(box, &QMessageBox::finished, this, [this, box, add, folder] {
		if (box->clickedButton() == add) {
			addFolderToWorkspace(folder);
		}
	});
	box->open(); // not modal: the file is already open
}

bool MainWindow::isReadOnlyFile(const EditorTab *tab) const
{
	return tab && !tab->filePath().isEmpty() && QFileInfo::exists(tab->filePath()) && !QFileInfo(tab->filePath()).isWritable();
}

// Before opening a large text file: open it, open it read-only (faster to scroll, no accidental
// edits) or leave it. Returns false to cancel; readOnly is set for the second choice.
bool MainWindow::confirmLargeFile(const QString &path, bool *readOnly)
{
	*readOnly = false;
	const qint64 limit = qint64(qMax(1, Settings::intValue("files.largeFileWarningMB"))) * 1024 * 1024;
	const qint64 size = QFileInfo(path).size();
	if (size < limit) {
		return true;
	}
	QMessageBox box(this);
	box.setWindowTitle(tr("Large File"));
	box.setText(tr("%1 is %2.").arg(QFileInfo(path).fileName(), QLocale().formattedDataSize(size)));
	box.setInformativeText(tr("Opening it takes about %1 of memory. Open it read-only to scroll faster and avoid accidental edits.")
							   .arg(QLocale().formattedDataSize(size * 4)));
	QPushButton *open = box.addButton(tr("Open"), QMessageBox::AcceptRole);
	QPushButton *view = box.addButton(tr("Open Read-Only"), QMessageBox::AcceptRole);
	box.addButton(QMessageBox::Cancel);
	box.setDefaultButton(view);
	box.exec();
	*readOnly = box.clickedButton() == view;
	return box.clickedButton() == open || box.clickedButton() == view;
}
