// Convenience part 3: commands for editing (quotes, surrounding pairs, values, surround
// templates, macros), moving (subwords, scrolling, folds, changes, errors, header/source,
// test files), files and windows (from the clipboard, next to the active file, closed
// editors, default app, contents, image, print, always on top, maximized panel), the
// terminal (find, output to an editor, paths), Git (line blame, the line's commit, stage
// lines or the file, compare with a branch), language servers (Fix All), the status bar
// (matches of the selection, focus timer, macro), the palette calculator, named bookmarks
// and the problems / output panels.
#include "ui/MainWindow.h"

#include "core/Diff.h"
#include "core/Settings.h"
#include "core/TextCodec.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "editor/Languages.h"
#include "editor/TextTools.h"
#include "explorer/ExplorerPanel.h"
#include "terminal/TerminalPanel.h"
#include "terminal/TerminalView.h"
#include "terminal/TerminalWidget.h"
#include "theme/ThemeManager.h"
#include "ui/CommandPalette.h"
#include "ui/FileActions.h"
#include "ui/MainWindowPanels.h"
#include "ui/ProblemsPanel.h"
#include "ui/Toast.h"

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPointer>
#include <QRegularExpression>
#include <QSplitter>
#include <QTabBar>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextDocument>
#include <QToolButton>
#include <QUrl>

#ifdef RYTE_HAS_PRINT
#include <QPrintDialog>
#include <QPrinter>
#endif

namespace {

bool isHiddenStatusItem(const char *id)
{
	return Settings::listValue("workbench.statusBar.hiddenItems").contains(QLatin1String(id));
}

// The language of pasted text, from what it looks like.
QString guessLanguage(const QString &text)
{
	const QString t = text.trimmed();
	if (t.startsWith(QLatin1String("#!"))) {
		const QString first = t.section(QLatin1Char('\n'), 0, 0);
		if (first.contains(QLatin1String("python"))) {
			return QStringLiteral("python");
		}
		if (first.contains(QLatin1String("node"))) {
			return QStringLiteral("javascript");
		}
		if (first.contains(QLatin1String("ruby"))) {
			return QStringLiteral("ruby");
		}
		if (first.contains(QLatin1String("pwsh"))) {
			return QStringLiteral("powershell");
		}
		return QStringLiteral("shellscript");
	}
	if ((t.startsWith(QLatin1Char('{')) && t.endsWith(QLatin1Char('}'))) || (t.startsWith(QLatin1Char('[')) && t.endsWith(QLatin1Char(']')))) {
		QJsonParseError error;
		QJsonDocument::fromJson(t.toUtf8(), &error);
		if (error.error == QJsonParseError::NoError) {
			return QStringLiteral("json");
		}
	}
	if (t.startsWith(QLatin1String("<?xml"))) {
		return QStringLiteral("xml");
	}
	static const QRegularExpression html(QStringLiteral("^<(!doctype html|html|head|body|div|p|span|ul|table|section|a\\s)"), QRegularExpression::CaseInsensitiveOption);
	if (html.match(t).hasMatch()) {
		return QStringLiteral("html");
	}
	const auto has = [&t](const char *pattern) {
		return QRegularExpression(QString::fromLatin1(pattern), QRegularExpression::MultilineOption).match(t).hasMatch();
	};
	if (has("^#include\\s*[<\"]") || has("\\bstd::") || has("^template\\s*<")) {
		return QStringLiteral("cpp");
	}
	if (has("^package main\\b") || has("^func \\w+\\(")) {
		return QStringLiteral("go");
	}
	if (has("^\\s*fn \\w+\\(") || has("\\blet mut\\b") || has("^use \\w+::")) {
		return QStringLiteral("rust");
	}
	if (has("^\\s*(public |private )?(static )?(class|interface) \\w+") && has(";\\s*$") && !has("^using System")) {
		return has("^\\s*fun ") ? QStringLiteral("kotlin") : QStringLiteral("java");
	}
	if (has("^using System") || has("^namespace [\\w.]+\\s*[{;]")) {
		return QStringLiteral("csharp");
	}
	if (has("^\\s*(def|class) \\w+.*:\\s*$") || has("^(import \\w+|from [\\w.]+ import )")) {
		return QStringLiteral("python");
	}
	if (has("^\\s*(interface|type) \\w+.*[={]") || has(":\\s*(string|number|boolean)\\b")) {
		return QStringLiteral("typescript");
	}
	if (has("\\b(function|const|let)\\b") || has("=>") || has("\\bconsole\\.")) {
		return QStringLiteral("javascript");
	}
	if (has("^\\s*(SELECT|INSERT INTO|UPDATE|CREATE TABLE|DELETE FROM)\\b")) {
		return QStringLiteral("sql");
	}
	if (has("^[.#]?[\\w-]+(\\s*[,>+~]\\s*[.#]?[\\w-]+)*\\s*\\{[^}]*:[^}]*;")) {
		return QStringLiteral("css");
	}
	if (has("^#{1,6} \\S") || has("^```") || has("^\\s*[-*] \\[[ x]\\] ")) {
		return QStringLiteral("markdown");
	}
	if (has("^[\\w-]+:\\s*\\S") && !t.contains(QLatin1Char('{')) && !t.contains(QLatin1Char(';'))) {
		return QStringLiteral("yaml");
	}
	return QStringLiteral("plaintext");
}

// The usual extension for a language, for names of new files.
QString extensionFor(const LanguageDef &language)
{
	static const QHash<QString, QString> common = {
		{ QStringLiteral("cpp"), QStringLiteral("cpp") }, { QStringLiteral("c"), QStringLiteral("c") }, { QStringLiteral("python"), QStringLiteral("py") },
		{ QStringLiteral("javascript"), QStringLiteral("js") }, { QStringLiteral("typescript"), QStringLiteral("ts") },
		{ QStringLiteral("javascriptreact"), QStringLiteral("jsx") }, { QStringLiteral("typescriptreact"), QStringLiteral("tsx") },
		{ QStringLiteral("markdown"), QStringLiteral("md") }, { QStringLiteral("json"), QStringLiteral("json") }, { QStringLiteral("html"), QStringLiteral("html") },
		{ QStringLiteral("css"), QStringLiteral("css") }, { QStringLiteral("java"), QStringLiteral("java") }, { QStringLiteral("csharp"), QStringLiteral("cs") },
		{ QStringLiteral("go"), QStringLiteral("go") }, { QStringLiteral("rust"), QStringLiteral("rs") }, { QStringLiteral("shellscript"), QStringLiteral("sh") },
		{ QStringLiteral("yaml"), QStringLiteral("yaml") }, { QStringLiteral("plaintext"), QStringLiteral("txt") }, { QStringLiteral("kotlin"), QStringLiteral("kt") },
		{ QStringLiteral("swift"), QStringLiteral("swift") }, { QStringLiteral("lua"), QStringLiteral("lua") }, { QStringLiteral("ruby"), QStringLiteral("rb") },
		{ QStringLiteral("php"), QStringLiteral("php") }, { QStringLiteral("sql"), QStringLiteral("sql") }, { QStringLiteral("xml"), QStringLiteral("xml") },
		{ QStringLiteral("powershell"), QStringLiteral("ps1") }, { QStringLiteral("dart"), QStringLiteral("dart") }, { QStringLiteral("toml"), QStringLiteral("toml") },
	};
	if (common.contains(language.id)) {
		return common.value(language.id);
	}
	for (const QString &ext : language.extensions) {
		if (!ext.contains(QLatin1Char('*')) && !ext.contains(QLatin1Char('.')) && !ext.isEmpty()) {
			return ext;
		}
	}
	return QStringLiteral("txt");
}

// Files with one of these names under the folders, nearest first (build output and
// dependencies are skipped).
QStringList findFilesNamed(const QStringList &roots, const QStringList &names, int limit)
{
	static const QStringList skipped = { QStringLiteral(".git"), QStringLiteral("node_modules"), QStringLiteral("build"), QStringLiteral("dist"),
		QStringLiteral("out"), QStringLiteral(".venv"), QStringLiteral("venv"), QStringLiteral("target"), QStringLiteral("__pycache__"),
		QStringLiteral(".cache"), QStringLiteral(".gradle"), QStringLiteral(".idea") };
	QStringList found;
	int visited = 0;
	for (const QString &root : roots) {
		QDirIterator it(root, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
		while (it.hasNext() && visited < 60000) {
			const QString path = it.next();
			++visited;
			const QFileInfo info = it.fileInfo();
			bool skip = false;
			for (const QString &part : QDir(root).relativeFilePath(path).split(QLatin1Char('/'))) {
				skip = skip || skipped.contains(part);
			}
			if (skip || info.isDir()) {
				continue;
			}
			if (names.contains(info.fileName(), Qt::CaseSensitive)) {
				found << info.absoluteFilePath();
				if (found.size() >= limit) {
					return found;
				}
			}
		}
	}
	return found;
}

// Printing on white paper: light syntax colors of a dark theme get darker.
QString printableHtml(QString html)
{
	static const QRegularExpression color(QStringLiteral("(?<![-\\w])color:(#[0-9a-fA-F]{6})"));
	QString out;
	qsizetype last = 0;
	auto it = color.globalMatch(html);
	while (it.hasNext()) {
		const QRegularExpressionMatch m = it.next();
		QColor c(m.captured(1));
		if (c.lightnessF() > 0.55) {
			c = QColor::fromHslF(c.hslHueF() < 0 ? 0 : c.hslHueF(), c.hslSaturationF(), 0.32);
		}
		out += html.mid(last, m.capturedStart() - last) + QStringLiteral("color:") + c.name();
		last = m.capturedEnd();
	}
	out += html.mid(last);
	static const QRegularExpression background(QStringLiteral("background:#[0-9a-fA-F]{6};"));
	out.replace(background, QStringLiteral("background:#ffffff;"));
	return out;
}

QString relativeTime(const QDateTime &time)
{
	const qint64 days = time.daysTo(QDateTime::currentDateTime());
	if (days < 1) {
		return QCoreApplication::translate("MainWindow", "today");
	}
	if (days < 30) {
		return QCoreApplication::translate("MainWindow", "%n day(s) ago", nullptr, int(days));
	}
	if (days < 365) {
		const int count = int(days / 30); // outside the call: lupdate 6.8 hangs on '/' in translate()'s count
		return QCoreApplication::translate("MainWindow", "%n month(s) ago", nullptr, count);
	}
	const int count = int(days / 365); // outside the call: lupdate 6.8 hangs on '/' in translate()'s count
	return QCoreApplication::translate("MainWindow", "%n year(s) ago", nullptr, count);
}

} // namespace

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

void MainWindow::buildExtraCommands(const ExtraMenus &menus)
{
	auto withEditor = [this](std::function<void(CodeEditor *)> fn) {
		return [this, fn] {
			if (auto *tab = currentCodeTab()) {
				fn(tab->editor());
			}
		};
	};
	auto keys = [](const char *text) { return QKeySequence(QString::fromLatin1(text)); };

	// File
	QMenu *file = menus.file;
	file->addSeparator();
	addCommand(file, QT_TR_NOOP("New File from Clipboard"), QKeySequence(), [this] { newFileFromClipboard(); }, QStringLiteral("file"));
	addCommand(file, QT_TR_NOOP("New File Next to Active File…"), QKeySequence(), [this] { newFileNextToActive(); }, QStringLiteral("plus"));
	addCommand(file, QT_TR_NOOP("Reopen Closed Editor…"), QKeySequence(), [this] { reopenClosedEditorPicker(); }, QStringLiteral("undo"));
	addCommand(file, QT_TR_NOOP("Open with Default Application"), QKeySequence(), [this] {
		if (EditorTab *tab = currentTab(); tab && !tab->filePath().isEmpty()) {
			openWithDefaultApp(tab->filePath());
		}
	}, QStringLiteral("folder-open"));
	addCommand(file, QT_TR_NOOP("Open With…"), QKeySequence(), [this] {
		if (EditorTab *tab = currentTab(); tab && !tab->filePath().isEmpty()) {
			FileActions::openWith(this, tab->filePath());
		}
	}, QStringLiteral("external"));
	addCommand(file, QT_TR_NOOP("Run Program…"), QKeySequence(), [this] {
		const QString path = QFileDialog::getOpenFileName(this, tr("Run Program"), m_root.isEmpty() ? QDir::homePath() : m_root);
		if (!path.isEmpty()) {
			FileActions::run(this, path);
		}
	}, QStringLiteral("play"));
	addCommand(file, QT_TR_NOOP("Copy File Contents"), QKeySequence(), [this] {
		if (auto *code = currentCodeTab()) {
			QApplication::clipboard()->setText(code->editor()->toPlainText());
			notify(tr("Copied the contents of %1").arg(code->title()), Toast::Success);
		} else if (EditorTab *tab = currentTab(); tab && !tab->filePath().isEmpty()) {
			copyFileContents(tab->filePath());
		}
	}, QStringLiteral("copy"));
	addCommand(file, QT_TR_NOOP("Compare Selection with Clipboard"), QKeySequence(), [this] { compareSelectionWithClipboard(); }, QStringLiteral("split"));
#ifdef RYTE_HAS_PRINT
	addCommand(file, QT_TR_NOOP("Print…"), QKeySequence(), [this] { printActiveFile(); }, QStringLiteral("file"));
#endif
	addCommand(file, QT_TR_NOOP("Export as HTML…"), QKeySequence(), [this] { exportActiveFileAsHtml(); }, QStringLiteral("globe"));

	// Edit
	QMenu *edit = menus.edit;
	edit->addSeparator();
	addCommand(edit, QT_TR_NOOP("Cycle Quotes"), keys("Ctrl+Alt+'"), withEditor([](CodeEditor *e) { e->cycleQuotes(); }));
	addCommand(edit, QT_TR_NOOP("Change Surrounding Brackets or Quotes…"), QKeySequence(), [this] { changePairPicker(); });
	addCommand(edit, QT_TR_NOOP("Remove Surrounding Brackets or Quotes"), QKeySequence(), withEditor([](CodeEditor *e) { e->changeSurroundingPair(QString()); }));
	addCommand(edit, QT_TR_NOOP("Toggle Value"), keys("Ctrl+Alt+T"), withEditor([](CodeEditor *e) { e->toggleValue(); }), QStringLiteral("refresh"));
	addCommand(edit, QT_TR_NOOP("Duplicate and Comment Out"), QKeySequence(), withEditor([](CodeEditor *e) { e->duplicateAndComment(); }));
	addCommand(edit, QT_TR_NOOP("Surround With…"), QKeySequence(), [this] { surroundPicker(); });
	addCommand(edit, QT_TR_NOOP("Fix All (Language Server)"), QKeySequence(), withEditor([](CodeEditor *e) { e->fixAll(); }), QStringLiteral("check"));
	addCommand(edit, QT_TR_NOOP("Copy Code as Image"), QKeySequence(), [this] { copyCodeAsImage(false); }, QStringLiteral("copy"));
	addCommand(edit, QT_TR_NOOP("Save Code as Image…"), QKeySequence(), [this] { copyCodeAsImage(true); });
	QMenu *macro = edit->addMenu(tr("Macro"));
	addCommand(macro, QT_TR_NOOP("Macro: Start / Stop Recording"), keys("Ctrl+Alt+R"), [this] {
		const bool recording = CodeEditor::toggleMacroRecording();
		if (recording) {
			notify(tr("Recording a macro: type in the editor, then press %1 again.").arg(commandKeys(QStringLiteral("Macro: Start / Stop Recording"))));
		} else {
			notify(tr("Macro recorded (%n step(s)). %1 plays it.", nullptr, CodeEditor::macroLength()).arg(commandKeys(QStringLiteral("Macro: Play"))), Toast::Success);
		}
		updateStatus();
	}, QStringLiteral("record"));
	addCommand(macro, QT_TR_NOOP("Macro: Play"), keys("Ctrl+Alt+P"), [this] {
		if (CodeEditor::isRecordingMacro()) {
			CodeEditor::toggleMacroRecording(); // finish the recording first
			updateStatus();
		}
		if (auto *code = currentCodeTab()) {
			code->editor()->playMacro();
		}
	}, QStringLiteral("play"));

	// Selection
	QMenu *selection = menus.selection;
	selection->addSeparator();
	addCommand(selection, QT_TR_NOOP("Select Inside Brackets or Quotes"), keys("Ctrl+Alt+I"), withEditor([](CodeEditor *e) { e->selectInsidePair(); }));
#ifdef Q_OS_MACOS
	const char *subLeft = "Meta+Alt+Left";
	const char *subRight = "Meta+Alt+Right";
	const char *subSelectLeft = "Meta+Alt+Shift+Left";
	const char *subSelectRight = "Meta+Alt+Shift+Right";
	const char *subDeleteLeft = "Meta+Alt+Backspace";
	const char *subDeleteRight = "Meta+Alt+Del";
	const char *lineUp = "Meta+PgUp";
	const char *lineDown = "Meta+PgDown";
#else
	const char *subLeft = "Ctrl+Alt+Left";
	const char *subRight = "Ctrl+Alt+Right";
	const char *subSelectLeft = "Ctrl+Alt+Shift+Left";
	const char *subSelectRight = "Ctrl+Alt+Shift+Right";
	const char *subDeleteLeft = "Ctrl+Alt+Backspace";
	const char *subDeleteRight = "Ctrl+Alt+Del";
	const char *lineUp = "Ctrl+Up";
	const char *lineDown = "Ctrl+Down";
#endif
	addEditorCommand(selection, QT_TR_NOOP("Cursor Word Part Left"), subLeft, withEditor([](CodeEditor *e) { e->moveSubword(false, false); }));
	addEditorCommand(selection, QT_TR_NOOP("Cursor Word Part Right"), subRight, withEditor([](CodeEditor *e) { e->moveSubword(true, false); }));
	addEditorCommand(selection, QT_TR_NOOP("Select Word Part Left"), subSelectLeft, withEditor([](CodeEditor *e) { e->moveSubword(false, true); }));
	addEditorCommand(selection, QT_TR_NOOP("Select Word Part Right"), subSelectRight, withEditor([](CodeEditor *e) { e->moveSubword(true, true); }));
	addEditorCommand(selection, QT_TR_NOOP("Delete Word Part Left"), subDeleteLeft, withEditor([](CodeEditor *e) { e->deleteSubword(false); }));
	addEditorCommand(selection, QT_TR_NOOP("Delete Word Part Right"), subDeleteRight, withEditor([](CodeEditor *e) { e->deleteSubword(true); }));
	selection->addSeparator();
	static const char *const foldLevels[] = { QT_TR_NOOP("Fold Level 1"), QT_TR_NOOP("Fold Level 2"), QT_TR_NOOP("Fold Level 3"),
		QT_TR_NOOP("Fold Level 4"), QT_TR_NOOP("Fold Level 5") };
	QMenu *folding = selection->addMenu(tr("Folding"));
	for (int level = 1; level <= 5; ++level) {
		addCommand(folding, foldLevels[level - 1], QKeySequence(QStringLiteral("Ctrl+K, Ctrl+%1").arg(level)), withEditor([level](CodeEditor *e) { e->foldLevel(level); }));
	}
	addCommand(folding, QT_TR_NOOP("Fold All Block Comments"), keys("Ctrl+K, Ctrl+/"), withEditor([](CodeEditor *e) { e->foldBlockComments(); }));
	addCommand(folding, QT_TR_NOOP("Fold All Except Around the Cursor"), keys("Ctrl+K, Ctrl+-"), withEditor([](CodeEditor *e) { e->foldAllExceptCursor(); }));
	addCommand(folding, QT_TR_NOOP("Toggle Fold"), keys("Ctrl+K, Ctrl+L"), withEditor([](CodeEditor *e) { e->toggleFoldAtCursor(); }));

	// View
	QMenu *view = menus.view;
	view->addSeparator();
	addEditorCommand(view, QT_TR_NOOP("Scroll Line Up"), lineUp, withEditor([](CodeEditor *e) { e->scrollByLines(-1); }));
	addEditorCommand(view, QT_TR_NOOP("Scroll Line Down"), lineDown, withEditor([](CodeEditor *e) { e->scrollByLines(1); }));
	addCommand(view, QT_TR_NOOP("Cursor Line to Center, Top, Bottom"), keys("Ctrl+K, L"), withEditor([](CodeEditor *e) { e->cycleCursorLinePosition(); }));
	addCommand(view, QT_TR_NOOP("Toggle Focus Mode"), QKeySequence(), [] {
		Settings::setValue(QStringLiteral("editor.focusMode"), !Settings::boolValue("editor.focusMode"));
	}, QStringLiteral("eye"));
	addCommand(view, QT_TR_NOOP("Toggle Always on Top"), QKeySequence(), [] {
		Settings::setValue(QStringLiteral("window.alwaysOnTop"), !Settings::boolValue("window.alwaysOnTop"));
	}, QStringLiteral("layout"));
	addCommand(view, QT_TR_NOOP("Toggle Maximized Panel"), QKeySequence(), [this] { togglePanelMaximized(); }, QStringLiteral("panel-bottom"));
	addCommand(view, QT_TR_NOOP("Focus Timer: Start / Stop"), QKeySequence(), [this] { toggleFocusTimer(); }, QStringLiteral("clock"));

	// Go
	QMenu *go = menus.go;
	go->addSeparator();
	addCommand(go, QT_TR_NOOP("Go to Enclosing Block"), keys("Ctrl+K, Ctrl+P"), withEditor([](CodeEditor *e) { e->goToEnclosingBlock(); }), QStringLiteral("arrow-left"));
	addCommand(go, QT_TR_NOOP("Go to Next Change"), keys("Alt+F5"), [this] {
		if (auto *code = currentCodeTab(); code && !code->editor()->goToChange(1)) {
			notify(tr("No changes in this file since the last commit"));
		}
	}, QStringLiteral("chevron-down"));
	addCommand(go, QT_TR_NOOP("Go to Previous Change"), keys("Shift+Alt+F5"), [this] {
		if (auto *code = currentCodeTab(); code && !code->editor()->goToChange(-1)) {
			notify(tr("No changes in this file since the last commit"));
		}
	}, QStringLiteral("chevron-up"));
	addCommand(go, QT_TR_NOOP("Go to Next Error"), keys("Ctrl+F8"), [this] {
		if (auto *code = currentCodeTab(); code && !code->editor()->goToError(1)) {
			notify(tr("No errors in this file"), Toast::Success);
		}
	}, QStringLiteral("error"));
	addCommand(go, QT_TR_NOOP("Go to Previous Error"), keys("Ctrl+Shift+F8"), [this] {
		if (auto *code = currentCodeTab(); code && !code->editor()->goToError(-1)) {
			notify(tr("No errors in this file"), Toast::Success);
		}
	}, QStringLiteral("error"));
	addCommand(go, QT_TR_NOOP("Switch Header/Source"), keys("Alt+O"), [this] {
		EditorTab *tab = currentTab();
		if (!tab || tab->filePath().isEmpty()) {
			return;
		}
		const QFileInfo info(tab->filePath());
		static const QStringList headers = { QStringLiteral("h"), QStringLiteral("hh"), QStringLiteral("hpp"), QStringLiteral("hxx"), QStringLiteral("h++"),
			QStringLiteral("inl"), QStringLiteral("ipp") };
		static const QStringList sources = { QStringLiteral("cpp"), QStringLiteral("cc"), QStringLiteral("c"), QStringLiteral("cxx"), QStringLiteral("c++"),
			QStringLiteral("m"), QStringLiteral("mm") };
		const QString suffix = info.suffix().toLower();
		if (!headers.contains(suffix) && !sources.contains(suffix)) {
			notify(tr("Switch Header/Source works on C, C++ and Objective-C files"));
			return;
		}
		QStringList names;
		for (const QString &ext : headers.contains(suffix) ? sources : headers) {
			names << info.completeBaseName() + QLatin1Char('.') + ext;
		}
		// The same folder, then folders next to it (src ↔ include), then the whole workspace.
		QStringList folders { info.absolutePath() };
		const QDir parent(info.absolutePath() + QStringLiteral("/.."));
		for (const QString &sibling : { QStringLiteral("include"), QStringLiteral("inc"), QStringLiteral("src"), QStringLiteral("source"), QStringLiteral("lib") }) {
			if (parent.exists(sibling)) {
				folders << parent.absoluteFilePath(sibling);
			}
		}
		for (const QString &folder : std::as_const(folders)) {
			for (const QString &name : std::as_const(names)) {
				const QString candidate = QDir(folder).absoluteFilePath(name);
				if (QFileInfo::exists(candidate)) {
					openFile(candidate);
					return;
				}
			}
		}
		const QStringList found = findFilesNamed({ m_root.isEmpty() ? info.absolutePath() : m_root }, names, 1);
		if (!found.isEmpty()) {
			openFile(found.first());
		} else {
			notify(tr("No matching header or source file for %1").arg(info.fileName()));
		}
	}, QStringLiteral("split"));
	addCommand(go, QT_TR_NOOP("Go to Test or Implementation File"), QKeySequence(), [this] {
		EditorTab *tab = currentTab();
		if (!tab || tab->filePath().isEmpty()) {
			return;
		}
		const QFileInfo info(tab->filePath());
		const QString ext = info.suffix();
		QString stem = info.completeBaseName();
		// foo.test.ts / foo.spec.ts / foo_test.go / test_foo.py / FooTest.java / FooTests.cs / foo_spec.rb
		static const QRegularExpression testName(QStringLiteral("^(?:test_(.+)|(.+?)(?:\\.test|\\.spec|_test|_spec|Tests?))$"));
		const QRegularExpressionMatch m = testName.match(stem);
		QStringList names;
		if (m.hasMatch()) {
			const QString base = m.captured(1).isEmpty() ? m.captured(2) : m.captured(1);
			names << base + QLatin1Char('.') + ext;
			// foo.test.ts may test foo.tsx, FooTest.kt tests Foo.kt.
			if (ext == QLatin1String("ts") || ext == QLatin1String("js")) {
				names << base + QLatin1Char('.') + ext + QLatin1Char('x');
			}
		} else {
			for (const QString &pattern : { QStringLiteral("%1.test.%2"), QStringLiteral("%1.spec.%2"), QStringLiteral("%1_test.%2"),
					 QStringLiteral("test_%1.%2"), QStringLiteral("%1Test.%2"), QStringLiteral("%1Tests.%2"), QStringLiteral("%1_spec.%2") }) {
				names << pattern.arg(stem, ext);
			}
			if (ext == QLatin1String("tsx") || ext == QLatin1String("jsx")) {
				names << QStringLiteral("%1.test.%2").arg(stem, ext.left(2)) << QStringLiteral("%1.spec.%2").arg(stem, ext.left(2));
			}
		}
		QStringList folders { info.absolutePath(), info.absolutePath() + QStringLiteral("/__tests__"), info.absolutePath() + QStringLiteral("/tests"),
			info.absolutePath() + QStringLiteral("/test"), info.absolutePath() + QStringLiteral("/..") };
		for (const QString &folder : std::as_const(folders)) {
			for (const QString &name : std::as_const(names)) {
				const QString candidate = QDir::cleanPath(QDir(folder).absoluteFilePath(name));
				if (QFileInfo::exists(candidate) && !CodeEditorTab::samePath(candidate, info.absoluteFilePath())) {
					openFile(candidate);
					return;
				}
			}
		}
		const QStringList found = findFilesNamed({ m_root.isEmpty() ? info.absolutePath() : m_root }, names, 1);
		if (!found.isEmpty()) {
			openFile(found.first());
		} else {
			notify(m.hasMatch() ? tr("No file found that %1 tests").arg(info.fileName()) : tr("No test file found for %1").arg(info.fileName()));
		}
	}, QStringLiteral("check"));
	addCommand(go, QT_TR_NOOP("Name This Bookmark…"), QKeySequence(), [this] { labelBookmark(); }, QStringLiteral("bookmark"));

	// Terminal
	QMenu *terminal = menus.terminal;
	terminal->addSeparator();
	addCommand(terminal, QT_TR_NOOP("Terminal: Find"), QKeySequence(), [this] {
		showBottomTab(TerminalTab);
		m_terminal->showFind();
	}, QStringLiteral("search"));
	addCommand(terminal, QT_TR_NOOP("Terminal: Open Output in Editor"), QKeySequence(), [this] { terminalContentsToEditor(false); }, QStringLiteral("file-code"));
	addCommand(terminal, QT_TR_NOOP("Terminal: Save Output As…"), QKeySequence(), [this] { terminalContentsToEditor(true); });
	addCommand(terminal, QT_TR_NOOP("Terminal: Insert Active File Path"), QKeySequence(), [this] { insertActiveFilePathInTerminal(); }, QStringLiteral("file"));

	// Git
	QMenu *gitMenu = menus.git;
	gitMenu->addSeparator();
	addCommand(gitMenu, QT_TR_NOOP("Git: Stage Current File"), QKeySequence(), [this] { stageActiveFile(0); }, QStringLiteral("plus"));
	addCommand(gitMenu, QT_TR_NOOP("Git: Unstage Current File"), QKeySequence(), [this] { stageActiveFile(1); });
	addCommand(gitMenu, QT_TR_NOOP("Git: Discard Changes in Current File"), QKeySequence(), [this] { stageActiveFile(2); }, QStringLiteral("undo"));
	addCommand(gitMenu, QT_TR_NOOP("Git: Stage Selected Lines"), QKeySequence(), [this] { stageSelectedRanges(); }, QStringLiteral("plus"));
	addCommand(gitMenu, QT_TR_NOOP("Git: Show Commit of Current Line"), QKeySequence(), [this] { showLineCommit(false); }, QStringLiteral("git"));
	addCommand(gitMenu, QT_TR_NOOP("Git: Copy Commit Hash of Current Line"), QKeySequence(), [this] { showLineCommit(true); }, QStringLiteral("copy"));
	addCommand(gitMenu, QT_TR_NOOP("Git: Compare File with Branch…"), QKeySequence(), [this] { compareWithBranch(); }, QStringLiteral("split"));
	Q_UNUSED(menus.run);
}

// ---------------------------------------------------------------------------
// Pickers: surround templates, surrounding pairs, closed editors
// ---------------------------------------------------------------------------

void MainWindow::surroundPicker()
{
	auto *code = currentCodeTab();
	if (!code || code->editor()->isReadOnly()) {
		return;
	}
	const QList<CodeEditor::SurroundTemplate> templates = code->editor()->surroundTemplates();
	if (templates.isEmpty()) {
		notify(tr("No templates to surround with for %1").arg(code->editor()->language().name));
		return;
	}
	QList<PaletteItem> items;
	QPointer<CodeEditorTab> target(code);
	for (const CodeEditor::SurroundTemplate &t : templates) {
		QString preview = t.body;
		preview.replace(QStringLiteral("$SELRAW"), QStringLiteral("…")).replace(QStringLiteral("$SEL"), QStringLiteral("…"));
		// "${1:condition}" shows as "condition", other tab stops not at all.
		static const QRegularExpression withDefault(QStringLiteral("\\$\\{\\d+:([^}]*)\\}"));
		static const QRegularExpression stop(QStringLiteral("\\$\\{\\d+\\}|\\$\\d"));
		preview.replace(withDefault, QStringLiteral("\\1")).remove(stop).replace(QStringLiteral("\\$"), QStringLiteral("$")).replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
		items << PaletteItem { t.name, preview.simplified().left(60), QStringLiteral("file-code"), [target, t] {
			if (target) {
				target->editor()->surroundWith(t);
				target->editor()->setFocus();
			}
		} };
	}
	m_palette->open(items, tr("Surround the selected lines with…"));
}

void MainWindow::changePairPicker()
{
	auto *code = currentCodeTab();
	if (!code || code->editor()->isReadOnly()) {
		return;
	}
	const QString current = code->editor()->surroundingPair();
	if (current.isEmpty()) {
		notify(tr("There are no brackets or quotes around the cursor"));
		return;
	}
	QPointer<CodeEditorTab> target(code);
	QList<PaletteItem> items;
	for (const QString &pair : { QStringLiteral("()"), QStringLiteral("[]"), QStringLiteral("{}"), QStringLiteral("<>"), QStringLiteral("\"\""),
			 QStringLiteral("''"), QStringLiteral("``") }) {
		if (pair == current) {
			continue;
		}
		items << PaletteItem { QStringLiteral("%1 … %2").arg(pair.at(0)).arg(pair.at(1)), tr("instead of %1 … %2").arg(current.at(0)).arg(current.at(1)),
			QStringLiteral("refresh"), [target, pair] {
				if (target) {
					target->editor()->changeSurroundingPair(pair);
				}
			} };
	}
	items << PaletteItem { tr("Remove"), tr("take away %1 … %2").arg(current.at(0)).arg(current.at(1)), QStringLiteral("trash"), [target] {
		if (target) {
			target->editor()->changeSurroundingPair(QString());
		}
	} };
	m_palette->open(items, tr("Change %1 … %2 to").arg(current.at(0)).arg(current.at(1)));
}

void MainWindow::reopenClosedEditorPicker()
{
	QList<PaletteItem> items;
	for (int i = int(m_closedEditors.size()) - 1; i >= 0; --i) {
		const QString path = m_closedEditors.at(i);
		if (!QFileInfo::exists(path)) {
			continue;
		}
		const QString shown = m_root.isEmpty() ? QDir::toNativeSeparators(QFileInfo(path).path()) : QDir(m_root).relativeFilePath(QFileInfo(path).path());
		items << PaletteItem { QFileInfo(path).fileName(), shown, QStringLiteral("file-code"), [this, path] {
			m_closedEditors.removeAll(path);
			openFile(path);
		} };
	}
	if (items.isEmpty()) {
		notify(tr("No closed editors to reopen"));
		return;
	}
	m_palette->open(items, tr("Reopen a closed editor"));
}

// ---------------------------------------------------------------------------
// Files and windows
// ---------------------------------------------------------------------------

void MainWindow::newFileFromClipboard()
{
	const QString text = QApplication::clipboard()->text();
	if (text.isEmpty()) {
		notify(tr("The clipboard has no text"));
		return;
	}
	newUntitled();
	auto *code = currentCodeTab();
	if (!code) {
		return;
	}
	code->editor()->setLanguage(Languages::byId(guessLanguage(text)));
	QTextCursor c(code->editor()->document());
	c.insertText(QString(text).replace(QLatin1String("\r\n"), QLatin1String("\n")));
	QTextCursor top(code->editor()->document());
	code->editor()->setTextCursor(top);
	updateStatus();
}

void MainWindow::newFileNextToActive()
{
	EditorTab *tab = currentTab();
	const QString folder = tab && !tab->filePath().isEmpty() ? QFileInfo(tab->filePath()).absolutePath() : m_root;
	if (folder.isEmpty()) {
		newUntitled();
		return;
	}
	const QString suggestion = tab && !tab->filePath().isEmpty() ? QStringLiteral("untitled.") + QFileInfo(tab->filePath()).suffix() : QString();
	const QString name = askText(tr("New file in %1 (folders are made too: sub/name.txt)").arg(QDir::toNativeSeparators(folder)), suggestion).trimmed();
	if (name.isEmpty()) {
		return;
	}
	const QString path = QDir::cleanPath(QDir(folder).absoluteFilePath(name));
	if (!QFileInfo::exists(path)) {
		QDir().mkpath(QFileInfo(path).absolutePath());
		QFile f(path);
		if (!f.open(QIODevice::WriteOnly)) {
			notify(tr("Could not create %1").arg(QDir::toNativeSeparators(path)), Toast::Error);
			return;
		}
	}
	openFile(path);
}

QString MainWindow::suggestedFileName(CodeEditorTab *code) const
{
	if (!code || !Settings::boolValue("files.suggestNameFromContent")) {
		return QString();
	}
	const QString ext = extensionFor(code->editor()->language());
	QString name;
	// A class, function or heading names the file best; else the first line.
	static const QRegularExpression declaration(QStringLiteral("\\b(?:class|struct|interface|enum|object|def|function|fn|func)\\s+([A-Za-z_][\\w]*)"));
	static const QRegularExpression heading(QStringLiteral("^\\s*#{1,6}\\s+(.+)$"));
	int checked = 0;
	for (QTextBlock b = code->editor()->document()->begin(); b.isValid() && checked < 60; b = b.next(), ++checked) {
		const QString text = b.text().trimmed();
		if (text.isEmpty()) {
			continue;
		}
		if (const QRegularExpressionMatch m = heading.match(text); m.hasMatch() && ext == QLatin1String("md")) {
			name = m.captured(1);
			break;
		}
		if (const QRegularExpressionMatch m = declaration.match(text); m.hasMatch()) {
			name = m.captured(1);
			break;
		}
	}
	if (name.isEmpty()) {
		const QTextBlock first = code->editor()->document()->firstBlock();
		for (QTextBlock b = first; b.isValid(); b = b.next()) {
			if (!b.text().trimmed().isEmpty()) {
				name = b.text().trimmed();
				break;
			}
		}
		// Comment marks and punctuation are not part of a name.
		name.remove(QRegularExpression(QStringLiteral("^[/#*<!\\-\\s;'\"]+")));
	}
	// Letters (Hangul too), digits, '-' and '_' only; spaces become '-'.
	name = name.left(40);
	QString clean;
	for (const QChar ch : std::as_const(name)) {
		if (ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('-')) {
			clean += ch;
		} else if (ch.isSpace() && !clean.endsWith(QLatin1Char('-'))) {
			clean += QLatin1Char('-');
		}
	}
	while (clean.endsWith(QLatin1Char('-'))) {
		clean.chop(1);
	}
	if (clean.isEmpty()) {
		return QString();
	}
	return clean + QLatin1Char('.') + ext;
}

void MainWindow::openWithDefaultApp(const QString &path)
{
	if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
		notify(tr("No application is set to open %1").arg(QFileInfo(path).fileName()), Toast::Warning);
	}
}

void MainWindow::copyFileContents(const QString &path)
{
	QFile f(path);
	if (QFileInfo(path).size() > 20 * 1024 * 1024 || !f.open(QIODevice::ReadOnly)) {
		notify(tr("Could not read %1").arg(QFileInfo(path).fileName()), Toast::Error);
		return;
	}
	const QByteArray data = f.readAll();
	if (data.contains('\0')) {
		// Binary files go to the clipboard as files, like in a file manager.
		auto *mime = new QMimeData;
		mime->setUrls({ QUrl::fromLocalFile(path) });
		QApplication::clipboard()->setMimeData(mime);
		notify(tr("%1 is not text: copied as a file instead").arg(QFileInfo(path).fileName()));
		return;
	}
	QApplication::clipboard()->setText(TextCodec::decode(data, TextCodec::detect(data, true)));
	notify(tr("Copied the contents of %1").arg(QFileInfo(path).fileName()), Toast::Success);
}

void MainWindow::compareSelectionWithClipboard()
{
	auto *code = currentCodeTab();
	if (!code) {
		return;
	}
	const QString selected = code->editor()->textCursor().selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
	if (selected.isEmpty()) {
		notify(tr("Select the text to compare first"));
		return;
	}
	const QString clipboard = QApplication::clipboard()->text();
	openDiff(tr("Clipboard ↔ Selection"), tr("Clipboard"), clipboard, code->filePath(), tr("Selection"), selected, false);
}

void MainWindow::setAlwaysOnTop(bool on)
{
	if (bool(windowFlags() & Qt::WindowStaysOnTopHint) == on) {
		return;
	}
	const bool visible = isVisible();
	setWindowFlag(Qt::WindowStaysOnTopHint, on);
	if (visible) {
		show(); // changing the flag hides the window
	}
}

void MainWindow::togglePanelMaximized()
{
	m_panelMaximized = !m_panelMaximized;
	if (m_panelMaximized) {
		setPanelVisible(true, false);
	}
	m_editorCard->setVisible(!m_panelMaximized);
	if (auto *button = m_bottomTabs->cornerWidget(Qt::TopRightCorner)->findChild<QToolButton *>(QStringLiteral("MaximizePanel"))) {
		button->setIcon(RYTE_THEME.icon(m_panelMaximized ? QStringLiteral("chevron-down") : QStringLiteral("chevron-up")));
		button->setToolTip(m_panelMaximized ? tr("Restore panel size") : tr("Maximize panel (double-click a panel tab)"));
	}
}

void MainWindow::copyCodeAsImage(bool save)
{
	auto *code = currentCodeTab();
	if (!code) {
		return;
	}
	CodeEditor *editor = code->editor();
	QTextCursor c = editor->textCursor();
	int start = c.selectionStart();
	int end = c.selectionEnd();
	if (!c.hasSelection()) {
		if (editor->blockCount() > 400) {
			notify(tr("Select the code to copy as an image (the file is long)"));
			return;
		}
		start = 0;
		end = editor->document()->characterCount() - 1;
	}
	// Whole lines, without the trailing line break.
	start = editor->document()->findBlock(start).position();
	const QTextBlock last = editor->document()->findBlock(end > start && end == editor->document()->findBlock(end).position() ? end - 1 : end);
	end = last.position() + last.length() - 1;
	const QImage image = editor->codeImage(start, end);
	if (save) {
		const QString base = code->filePath().isEmpty() ? QStringLiteral("code") : QFileInfo(code->filePath()).completeBaseName();
		const QString path = QFileDialog::getSaveFileName(this, tr("Save Code as Image"), QDir(m_root.isEmpty() ? QDir::homePath() : m_root).filePath(base + QStringLiteral(".png")),
			tr("PNG images (*.png)"));
		if (!path.isEmpty()) {
			if (image.save(path)) {
				notify(tr("Saved %1").arg(QFileInfo(path).fileName()), Toast::Success);
			} else {
				notify(tr("Could not save %1").arg(QFileInfo(path).fileName()), Toast::Error);
			}
		}
		return;
	}
	QApplication::clipboard()->setImage(image);
	notify(tr("Copied the code as an image"), Toast::Success);
}

void MainWindow::printActiveFile()
{
#ifdef RYTE_HAS_PRINT
	auto *code = currentCodeTab();
	if (!code) {
		return;
	}
	QPrinter printer(QPrinter::HighResolution);
	printer.setDocName(code->title());
	QPrintDialog dialog(&printer, this);
	dialog.setWindowTitle(tr("Print %1").arg(code->title()));
	const QTextCursor c = code->editor()->textCursor();
	if (c.hasSelection()) {
		dialog.setOption(QAbstractPrintDialog::PrintSelection);
	}
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	const bool selectionOnly = printer.printRange() == QPrinter::Selection && c.hasSelection();
	QTextDocument doc;
	doc.setHtml(printableHtml(code->editor()->htmlForRange(selectionOnly ? c.selectionStart() : 0,
		selectionOnly ? c.selectionEnd() : code->editor()->document()->characterCount() - 1)));
	doc.print(&printer);
#endif
}

void MainWindow::exportActiveFileAsHtml()
{
	auto *code = currentCodeTab();
	if (!code) {
		return;
	}
	const QString base = code->filePath().isEmpty() ? code->title() : QFileInfo(code->filePath()).fileName();
	const QString path = QFileDialog::getSaveFileName(this, tr("Export as HTML"),
		QDir(code->filePath().isEmpty() ? (m_root.isEmpty() ? QDir::homePath() : m_root) : QFileInfo(code->filePath()).absolutePath()).filePath(base + QStringLiteral(".html")),
		tr("HTML files (*.html)"));
	if (path.isEmpty()) {
		return;
	}
	const QTextCursor c = code->editor()->textCursor();
	const int start = c.hasSelection() ? c.selectionStart() : 0;
	const int end = c.hasSelection() ? c.selectionEnd() : code->editor()->document()->characterCount() - 1;
	const QString background = RYTE_THEME.theme().color("editorBackground").name();
	const QString html = QStringLiteral("<!DOCTYPE html>\n<html>\n<head>\n<meta charset=\"utf-8\">\n<title>%1</title>\n</head>\n<body style=\"margin:0; background:%2;\">\n%3\n</body>\n</html>\n")
							 .arg(base.toHtmlEscaped(), background, code->editor()->htmlForRange(start, end));
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(html.toUtf8()) < 0) {
		notify(tr("Could not save %1").arg(QFileInfo(path).fileName()), Toast::Error);
		return;
	}
	notify(tr("Exported %1").arg(QFileInfo(path).fileName()), Toast::Success, { { tr("Open"), [path] { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); } } });
}

// ---------------------------------------------------------------------------
// Terminal
// ---------------------------------------------------------------------------

void MainWindow::terminalContentsToEditor(bool save)
{
	TerminalWidget *terminal = m_terminal->active();
	if (!terminal) {
		return;
	}
	const QString text = terminal->contents();
	if (text.trimmed().isEmpty()) {
		notify(tr("The terminal is empty"));
		return;
	}
	if (save) {
		const QString path = QFileDialog::getSaveFileName(this, tr("Save Terminal Output"),
			QDir(m_root.isEmpty() ? QDir::homePath() : m_root).filePath(QStringLiteral("terminal-%1.log").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")))),
			tr("Log files (*.log *.txt)"));
		if (path.isEmpty()) {
			return;
		}
		QFile f(path);
		if (!f.open(QIODevice::WriteOnly) || f.write(text.toUtf8() + '\n') < 0) {
			notify(tr("Could not save %1").arg(QFileInfo(path).fileName()), Toast::Error);
			return;
		}
		notify(tr("Saved %1").arg(QFileInfo(path).fileName()), Toast::Success, { { tr("Open"), [this, path] { openFile(path); } } });
		return;
	}
	newUntitled();
	if (auto *code = currentCodeTab()) {
		code->setTitle(tr("Terminal Output"));
		updateTabTitle(code);
		QTextCursor c(code->editor()->document());
		c.insertText(text + QLatin1Char('\n'));
		code->editor()->moveCursor(QTextCursor::End);
	}
}

void MainWindow::insertActiveFilePathInTerminal()
{
	EditorTab *tab = currentTab();
	if (!tab || tab->filePath().isEmpty()) {
		notify(tr("The active editor has no file on disk"));
		return;
	}
	showBottomTab(TerminalTab);
	TerminalWidget *terminal = m_terminal->active();
	if (!terminal) {
		terminal = m_terminal->newTerminal(false);
	}
	// Relative to the terminal's folder when the file is inside it.
	const QString cwd = terminal->workingDirectory();
	QString path = tab->filePath();
	if (!cwd.isEmpty()) {
		const QString relative = QDir(cwd).relativeFilePath(path);
		if (!relative.startsWith(QLatin1String(".."))) {
			path = relative;
		}
	}
	terminal->sendInput(TerminalView::quotePath(QDir::toNativeSeparators(path)) + QLatin1Char(' '));
	m_terminal->focusInput();
}

// ---------------------------------------------------------------------------
// Git
// ---------------------------------------------------------------------------

void MainWindow::updateLineBlame(CodeEditorTab *code)
{
	if (!m_blameStatus) {
		return;
	}
	auto &git = GitService::instance();
	if (!code || code->filePath().isEmpty() || !git.isRepository() || !Settings::boolValue("workbench.statusBar.showLineBlame") || isHiddenStatusItem("lineBlame")
		|| Settings::boolValue("git.blame.editorDecoration.enabled")) {
		m_blameStatus->hide();
		return;
	}
	const QString path = code->filePath();
	if (!m_blameCache.contains(path)) {
		m_blameStatus->hide();
		if (!m_blamePending.contains(path) && git.statusFor(path) != QLatin1Char('?')) {
			m_blamePending.insert(path);
			QPointer<MainWindow> self(this);
			git.blame(path, [self, path](QHash<int, GitBlameLine> lines) {
				if (!self) {
					return;
				}
				self->m_blamePending.remove(path);
				self->m_blameCache.insert(path, lines);
				if (auto *current = self->currentCodeTab(); current && current->filePath() == path) {
					self->updateLineBlame(current);
				}
			});
		}
		return;
	}
	// Blame belongs to the saved file: with unsaved edits the lines may have moved.
	const int line = code->editor()->textCursor().blockNumber();
	const GitBlameLine blame = m_blameCache.value(path).value(line);
	if (blame.hash.isEmpty() || code->isModified()) {
		m_blameStatus->hide();
		return;
	}
	if (blame.uncommitted()) {
		m_blameStatus->setText(tr("You, uncommitted"));
		m_blameStatus->setToolTip(tr("This line is not committed yet"));
	} else {
		m_blameStatus->setText(QStringLiteral("%1, %2").arg(blame.author, relativeTime(blame.time)));
		m_blameStatus->setToolTip(QStringLiteral("%1  %2\n%3, %4\n\n%5").arg(blame.hash.left(8), blame.summary, blame.author,
			QLocale().toString(blame.time, QLocale::ShortFormat), tr("Click to show the commit")));
	}
	m_blameStatus->show();
}

void MainWindow::showLineCommit(bool copyHashOnly)
{
	auto *code = currentCodeTab();
	auto &git = GitService::instance();
	if (!code || code->filePath().isEmpty() || !git.isRepository()) {
		notify(tr("The file is not in a Git repository"));
		return;
	}
	const QString path = code->filePath();
	const int line = code->editor()->textCursor().blockNumber();
	if (code->editor()->isSessionEdited(code->editor()->textCursor().block()) && code->isModified()) {
		notify(tr("This line is not committed yet"));
		return;
	}
	QPointer<MainWindow> self(this);
	const QString relative = QDir(git.root()).relativeFilePath(path);
	git.run({ QStringLiteral("--no-optional-locks"), QStringLiteral("blame"), QStringLiteral("--porcelain"), QStringLiteral("-L"),
				QStringLiteral("%1,%1").arg(line + 1), QStringLiteral("--"), relative },
		[self, copyHashOnly, relative](bool ok, const QString &out) {
			if (!self) {
				return;
			}
			const QString hash = out.section(QLatin1Char(' '), 0, 0).trimmed();
			if (!ok || hash.isEmpty() || hash.startsWith(QLatin1String("0000000"))) {
				self->notify(tr("This line is not committed yet"));
				return;
			}
			if (copyHashOnly) {
				QApplication::clipboard()->setText(hash);
				self->notify(tr("Copied %1").arg(hash.left(10)), Toast::Success);
				return;
			}
			GitService::instance().run({ QStringLiteral("show"), QStringLiteral("--format=fuller"), QStringLiteral("--no-color"), hash, QStringLiteral("--"), relative },
				[self, hash](bool shown, const QString &text) {
					if (!self || !shown) {
						return;
					}
					auto *tab = new CodeEditorTab(tr("Commit %1").arg(hash.left(8)), text, QStringLiteral("diff"), self->m_activeGroup);
					self->wireCodeTab(tab);
					self->addTab(tab);
				},
				true);
		},
		true);
}

void MainWindow::stageActiveFile(int action)
{
	EditorTab *tab = currentTab();
	auto &git = GitService::instance();
	if (!tab || tab->filePath().isEmpty() || !git.isRepository()) {
		notify(tr("The file is not in a Git repository"));
		return;
	}
	const QString path = tab->filePath();
	if (action == 2) {
		if (Settings::boolValue("git.confirmDiscard")
			&& QMessageBox::question(this, tr("Discard Changes"), tr("Discard all changes in %1? This can't be undone.").arg(tab->title())) != QMessageBox::Yes) {
			return;
		}
		if (tab->isModified()) {
			tab->save(); // the editor's text is what gets thrown away, so it must match the disk
		}
		git.discard({ path });
		QTimer::singleShot(400, this, [tab = QPointer<EditorTab>(tab)] {
			if (tab) {
				tab->reload();
			}
		});
		return;
	}
	if (action == 0 && tab->isModified()) {
		saveTab(tab);
	}
	action == 0 ? git.stage({ path }) : git.unstage({ path });
	notify(action == 0 ? tr("Staged %1").arg(tab->title()) : tr("Unstaged %1").arg(tab->title()), Toast::Success);
}

void MainWindow::stageSelectedRanges()
{
	auto *code = currentCodeTab();
	auto &git = GitService::instance();
	if (!code || code->filePath().isEmpty() || !git.isRepository()) {
		notify(tr("The file is not in a Git repository"));
		return;
	}
	CodeEditor *editor = code->editor();
	const QTextCursor c = editor->textCursor();
	const int first = editor->document()->findBlock(c.selectionStart()).blockNumber();
	int last = editor->document()->findBlock(c.selectionEnd()).blockNumber();
	if (c.hasSelection() && last > first && c.selectionEnd() == editor->document()->findBlockByNumber(last).position()) {
		--last;
	}
	const QString path = code->filePath();
	const QString current = editor->toPlainText();
	const QString encoding = code->encoding();
	const bool crlf = code->isCrlf();
	QPointer<MainWindow> self(this);
	git.showFile(QString(), path, [self, path, current, encoding, crlf, first, last](bool ok, QByteArray data) {
		if (!self) {
			return;
		}
		// What is staged now (nothing for a new file), with the changes that touch the selected
		// lines taken from the editor.
		QString indexText = ok ? (encoding.startsWith(QLatin1String("utf8")) ? QString::fromUtf8(data) : TextCodec::decode(data, encoding)) : QString();
		const bool indexCrlf = ok ? indexText.contains(QLatin1String("\r\n")) : crlf;
		indexText.replace(QLatin1String("\r\n"), QLatin1String("\n"));
		const QStringList original = ok ? indexText.split(QLatin1Char('\n')) : QStringList();
		const QStringList now = current.split(QLatin1Char('\n'));
		QStringList result;
		int leftPos = 0;
		int staged = 0;
		for (const Diff::Hunk &h : Diff::lines(original, now)) {
			const bool touched = h.rightCount == 0 ? (h.rightStart >= first && h.rightStart <= last + 1)
												   : (h.rightStart <= last && h.rightStart + h.rightCount - 1 >= first);
			result += original.mid(leftPos, h.leftStart - leftPos);
			result += touched ? now.mid(h.rightStart, h.rightCount) : original.mid(h.leftStart, h.leftCount);
			leftPos = h.leftStart + h.leftCount;
			staged += touched;
		}
		result += original.mid(leftPos);
		if (staged == 0) {
			self->notify(tr("The selected lines have no changes to stage"));
			return;
		}
		const QString joined = result.join(indexCrlf ? QStringLiteral("\r\n") : QStringLiteral("\n"));
		const QByteArray bytes = encoding == QLatin1String("utf8") ? joined.toUtf8() : TextCodec::encode(joined, encoding);
		GitService::instance().stageContent(path, bytes, [self, staged](bool done, const QString &message) {
			if (!self) {
				return;
			}
			if (done) {
				self->notify(tr("Staged %n change(s) from the selected lines", nullptr, staged), Toast::Success);
			} else {
				self->notify(tr("Could not stage the lines: %1").arg(message.trimmed()), Toast::Error);
			}
		});
	});
}

void MainWindow::compareWithBranch()
{
	auto *code = currentCodeTab();
	auto &git = GitService::instance();
	if (!code || code->filePath().isEmpty() || !git.isRepository()) {
		notify(tr("The file is not in a Git repository"));
		return;
	}
	const QString path = code->filePath();
	QPointer<MainWindow> self(this);
	git.branches([self, path](QStringList branches, QString current) {
		if (!self) {
			return;
		}
		GitService::instance().remoteOnlyBranches([self, path, branches, current](QStringList remote) {
			if (!self) {
				return;
			}
			QList<PaletteItem> items;
			for (const QString &branch : branches + remote) {
				items << PaletteItem { branch, branch == current ? tr("current branch (committed version)") : QString(), QStringLiteral("branch"), [self, path, branch] {
					if (!self) {
						return;
					}
					GitService::instance().showFile(branch, path, [self, path, branch](bool ok, QByteArray data) {
						if (!self) {
							return;
						}
						if (!ok) {
							self->notify(tr("%1 does not exist on %2").arg(QFileInfo(path).fileName(), branch));
							return;
						}
						self->openDiff(QStringLiteral("%1 (%2) ↔ %1").arg(QFileInfo(path).fileName(), branch), branch, QString::fromUtf8(data).replace(QLatin1String("\r\n"), QLatin1String("\n")),
							path, tr("Working Tree"), QString(), true);
					});
				} };
			}
			self->m_palette->open(items, tr("Compare %1 with the version on a branch").arg(QFileInfo(path).fileName()));
		});
	});
}

// ---------------------------------------------------------------------------
// Status bar: line blame, matches of the selection, focus timer, macro
// ---------------------------------------------------------------------------

void MainWindow::buildExtraStatusItems(QHBoxLayout *layout)
{
	// Debounced: they follow the cursor.
	m_matchTimer.setSingleShot(true);
	m_matchTimer.setInterval(150);
	connect(&m_matchTimer, &QTimer::timeout, this, &MainWindow::updateMatchCount);
	m_blameTimer.setSingleShot(true);
	m_blameTimer.setInterval(250);
	connect(&m_blameTimer, &QTimer::timeout, this, [this] { updateLineBlame(currentCodeTab()); });
	m_focusTimer.setInterval(1000);
	connect(&m_focusTimer, &QTimer::timeout, this, &MainWindow::updateFocusTimer);

	m_blameStatus = new QToolButton(m_statusBar);
	m_blameStatus->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_blameStatus->setIcon(RYTE_THEME.icon(QStringLiteral("git")));
	m_blameStatus->setIconSize(QSize(13, 13));
	m_blameStatus->hide();
	layout->insertWidget(layout->indexOf(m_backStatus) + 1, m_blameStatus);
	connect(m_blameStatus, &QToolButton::clicked, this, [this] { showLineCommit(false); });

	m_macroStatus = new QToolButton(m_statusBar);
	m_macroStatus->setText(tr("● Recording macro"));
	m_macroStatus->setToolTip(tr("Click to stop recording"));
	m_macroStatus->setStyleSheet(QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("error").name()));
	m_macroStatus->hide();
	layout->insertWidget(layout->indexOf(m_blameStatus) + 1, m_macroStatus);
	connect(m_macroStatus, &QToolButton::clicked, this, [this] { runCommandById(QStringLiteral("Macro: Start / Stop Recording")); });

	m_matchStatus = new QLabel(m_statusBar);
	m_matchStatus->hide();
	layout->insertWidget(layout->indexOf(m_cursorStatus) + 1, m_matchStatus);

	m_timerStatus = new QToolButton(m_statusBar);
	m_timerStatus->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_timerStatus->setIcon(RYTE_THEME.icon(QStringLiteral("clock")));
	m_timerStatus->setIconSize(QSize(13, 13));
	m_timerStatus->hide();
	layout->insertWidget(layout->indexOf(m_themeStatus), m_timerStatus);
	connect(m_timerStatus, &QToolButton::clicked, this, [this] {
		QMenu menu(this);
		menu.addAction(tr("Start Focus (%n min)", nullptr, Settings::intValue("workbench.focusTimer.minutes")), this, [this] {
			m_focusBreak = false;
			m_focusTimerEnd = QDateTime::currentMSecsSinceEpoch() + qint64(Settings::intValue("workbench.focusTimer.minutes")) * 60000;
			m_focusTimer.start();
			updateFocusTimer();
		});
		menu.addAction(tr("Start Break (%n min)", nullptr, Settings::intValue("workbench.focusTimer.breakMinutes")), this, [this] {
			m_focusBreak = true;
			m_focusTimerEnd = QDateTime::currentMSecsSinceEpoch() + qint64(Settings::intValue("workbench.focusTimer.breakMinutes")) * 60000;
			m_focusTimer.start();
			updateFocusTimer();
		});
		menu.addAction(tr("Stop"), this, [this] {
			m_focusTimerEnd = 0;
			m_focusTimer.stop();
			updateFocusTimer();
		});
		menu.exec(m_timerStatus->mapToGlobal(QPoint(0, -menu.sizeHint().height())));
	});
}

void MainWindow::extrasCursorMoved(CodeEditorTab *code)
{
	m_matchTimer.start();
	// Blame changes only when the line does.
	const int line = code ? code->editor()->textCursor().blockNumber() : -1;
	if (!code || line != m_blameStatus->property("ryteLine").toInt() || code->filePath() != m_blameStatus->property("rytePath").toString()) {
		m_blameStatus->setProperty("ryteLine", line);
		m_blameStatus->setProperty("rytePath", code ? code->filePath() : QString());
		m_blameTimer.start();
	}
}

void MainWindow::updateMatchCount()
{
	if (!m_matchStatus) {
		return;
	}
	auto *code = currentCodeTab();
	const QString selected = code ? code->editor()->textCursor().selectedText() : QString();
	if (!code || selected.trimmed().isEmpty() || selected.contains(QChar::ParagraphSeparator) || selected.size() > 200
		|| !Settings::boolValue("workbench.statusBar.showMatchCount") || isHiddenStatusItem("matches") || code->editor()->document()->characterCount() > 3000000) {
		m_matchStatus->hide();
		return;
	}
	const QString text = code->editor()->toPlainText();
	int count = 0;
	for (qsizetype i = text.indexOf(selected); i >= 0 && count < 100000; i = text.indexOf(selected, i + selected.size())) {
		++count;
	}
	if (count < 2) {
		m_matchStatus->hide();
		return;
	}
	m_matchStatus->setText(tr("%n match(es)", nullptr, count));
	m_matchStatus->setToolTip(tr("\"%1\" appears %n time(s) in this file (Ctrl+Shift+L selects them all)", nullptr, count).arg(selected.left(60)));
	m_matchStatus->show();
}

void MainWindow::toggleFocusTimer()
{
	if (m_focusTimerEnd > 0) {
		m_focusTimerEnd = 0;
		m_focusTimer.stop();
		notify(tr("Focus timer stopped"));
	} else {
		m_focusBreak = false;
		m_focusTimerEnd = QDateTime::currentMSecsSinceEpoch() + qint64(Settings::intValue("workbench.focusTimer.minutes")) * 60000;
		m_focusTimer.start();
		notify(tr("Focus for %n minute(s). The time is in the status bar.", nullptr, Settings::intValue("workbench.focusTimer.minutes")));
	}
	updateFocusTimer();
}

void MainWindow::updateFocusTimer()
{
	if (!m_timerStatus) {
		return;
	}
	if (m_focusTimerEnd <= 0 || isHiddenStatusItem("focusTimer")) {
		m_timerStatus->setVisible(m_focusTimerEnd > 0 && !isHiddenStatusItem("focusTimer"));
		return;
	}
	const qint64 left = m_focusTimerEnd - QDateTime::currentMSecsSinceEpoch();
	if (left <= 0) {
		const bool wasBreak = m_focusBreak;
		m_focusTimerEnd = 0;
		m_focusTimer.stop();
		m_timerStatus->hide();
		QApplication::beep();
		QApplication::alert(this);
		const auto startNext = [this, wasBreak] {
			m_focusBreak = !wasBreak;
			const int minutes = Settings::intValue(wasBreak ? "workbench.focusTimer.minutes" : "workbench.focusTimer.breakMinutes");
			m_focusTimerEnd = QDateTime::currentMSecsSinceEpoch() + qint64(minutes) * 60000;
			m_focusTimer.start();
			updateFocusTimer();
		};
		if (wasBreak) {
			notify(tr("The break is over."), Toast::Info, { { tr("Start Focus"), startNext } });
		} else {
			notify(tr("Focus time is up. Take a break!"), Toast::Success, { { tr("Start Break"), startNext } });
		}
		return;
	}
	const qint64 seconds = (left + 999) / 1000;
	m_timerStatus->setText(QStringLiteral("%1%2:%3").arg(m_focusBreak ? tr("Break") + QLatin1Char(' ') : QString())
		.arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0')));
	m_timerStatus->setToolTip(m_focusBreak ? tr("Break time left (click for options)") : tr("Focus time left (click for options)"));
	m_timerStatus->show();
}

// ---------------------------------------------------------------------------
// Palette calculator, named bookmarks, panels
// ---------------------------------------------------------------------------

QList<PaletteItem> MainWindow::calculatorItems(const QString &expression)
{
	if (expression.trimmed().isEmpty()) {
		return { PaletteItem { tr("Type a calculation, e.g. =(1920 - 64) / 3"), tr("+ - * / % ^, parentheses, sqrt, sin, pi …"), QStringLiteral("info"), {} } };
	}
	bool ok = false;
	const QString result = TextTools::evaluateMath(expression, &ok);
	if (!ok) {
		return { PaletteItem { tr("Not a calculation RYTE understands yet"), expression, QStringLiteral("warning"), {} } };
	}
	QList<PaletteItem> items;
	items << PaletteItem { QStringLiteral("= %1").arg(result), tr("Enter copies the result"), QStringLiteral("copy"), [this, result] {
		QApplication::clipboard()->setText(result);
		notify(tr("Copied %1").arg(result), Toast::Success);
	} };
	if (auto *code = currentCodeTab(); code && !code->editor()->isReadOnly()) {
		QPointer<CodeEditorTab> target(code);
		items << PaletteItem { tr("Insert %1 into the editor").arg(result), QString(), QStringLiteral("plus"), [target, result] {
			if (target) {
				target->editor()->insertPlainText(result);
				target->editor()->setFocus();
			}
		} };
	}
	return items;
}

void MainWindow::labelBookmark()
{
	auto *code = currentCodeTab();
	if (!code) {
		return;
	}
	CodeEditor *editor = code->editor();
	const int line = editor->textCursor().blockNumber();
	bool ok = false;
	const QString label = QInputDialog::getText(this, tr("Name This Bookmark"), tr("Name for the bookmark on line %1 (empty: no name)").arg(line + 1), QLineEdit::Normal,
		editor->bookmarkLabel(line), &ok);
	if (!ok) {
		return;
	}
	if (label.trimmed().isEmpty() && !editor->bookmarkLines().contains(line)) {
		editor->toggleBookmark();
		return;
	}
	editor->setBookmarkLabel(line, label);
}

void MainWindow::wireOutputPanel()
{
	m_output->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_output, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		QMenu *menu = m_output->createStandardContextMenu(pos);
		menu->addSeparator();
		menu->addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy All"), this, [this] { QApplication::clipboard()->setText(m_output->toPlainText()); });
		menu->addAction(RYTE_THEME.icon(QStringLiteral("file-code")), tr("Open in Editor"), this, [this] {
			const QString text = m_output->toPlainText();
			auto *tab = new CodeEditorTab(tr("Output"), text, QStringLiteral("plaintext"), m_activeGroup);
			wireCodeTab(tab);
			addTab(tab);
		});
		QAction *wrap = menu->addAction(tr("Word Wrap"));
		wrap->setCheckable(true);
		wrap->setChecked(m_output->lineWrapMode() != QPlainTextEdit::NoWrap);
		connect(wrap, &QAction::toggled, this, [this](bool on) {
			m_output->setLineWrapMode(on ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
		});
		menu->addAction(RYTE_THEME.icon(QStringLiteral("trash")), tr("Clear Output"), m_output, &QPlainTextEdit::clear);
		menu->exec(m_output->viewport()->mapToGlobal(pos));
		delete menu;
	});
}

void MainWindow::wireExtras()
{
	connect(&GitService::instance(), &GitService::statusChanged, this, [this] {
		m_blameCache.clear(); // a save or a commit changes who changed what
		m_blameTimer.start();
	});
	// "=2*21" in the command palette.
	m_palette->addPrefixProvider({ QStringLiteral("=") }, [this](const QString &rest) {
		if (!Settings::boolValue("workbench.commandPalette.calculator")) {
			return QList<PaletteItem>();
		}
		return calculatorItems(rest);
	});

	// The panel's top-right corner: problem filter (on the Problems tab), maximize, close.
	QWidget *close = m_bottomTabs->cornerWidget(Qt::TopRightCorner);
	auto *corner = new QWidget(m_bottomTabs);
	auto *cornerLayout = new QHBoxLayout(corner);
	cornerLayout->setContentsMargins(0, 0, 0, 0);
	cornerLayout->setSpacing(2);
	auto *filter = new QLineEdit(corner);
	filter->setPlaceholderText(tr("Filter problems"));
	filter->setClearButtonEnabled(true);
	filter->setFixedWidth(180);
	auto *errorsOnly = new QToolButton(corner);
	errorsOnly->setCheckable(true);
	errorsOnly->setIcon(RYTE_THEME.icon(QStringLiteral("error"), RYTE_THEME.theme().color("error")));
	errorsOnly->setToolTip(tr("Show errors only"));
	auto *maximize = new QToolButton(corner);
	maximize->setObjectName(QStringLiteral("MaximizePanel"));
	maximize->setIcon(RYTE_THEME.icon(QStringLiteral("chevron-up")));
	maximize->setToolTip(tr("Maximize panel (double-click a panel tab)"));
	cornerLayout->addWidget(filter);
	cornerLayout->addWidget(errorsOnly);
	cornerLayout->addWidget(maximize);
	if (close) {
		close->setParent(corner);
		cornerLayout->addWidget(close);
	}
	m_bottomTabs->setCornerWidget(corner, Qt::TopRightCorner);
	corner->show();
	if (close) {
		close->show();
	}
	const auto applyFilter = [this, filter, errorsOnly] { m_problems->setFilter(filter->text(), errorsOnly->isChecked()); };
	connect(filter, &QLineEdit::textChanged, this, applyFilter);
	connect(errorsOnly, &QToolButton::toggled, this, applyFilter);
	const auto showFilter = [this, filter, errorsOnly] {
		const bool problems = m_bottomTabs->currentWidget() == m_problems;
		filter->setVisible(problems);
		errorsOnly->setVisible(problems);
	};
	connect(m_bottomTabs, &QTabWidget::currentChanged, this, showFilter);
	showFilter();
	connect(maximize, &QToolButton::clicked, this, &MainWindow::togglePanelMaximized);
	connect(m_bottomTabs->tabBar(), &QTabBar::tabBarDoubleClicked, this, [this](int index) {
		if (index >= 0) {
			togglePanelMaximized();
		}
	});
	wireOutputPanel();
	connect(m_explorer, &ExplorerPanel::copyContentsRequested, this, &MainWindow::copyFileContents);

	// Always on top, from the start and when the setting changes.
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key == QLatin1String("window.alwaysOnTop")) {
			setAlwaysOnTop(Settings::boolValue("window.alwaysOnTop"));
		} else if (key == QLatin1String("workbench.statusBar.showLineBlame") || key == QLatin1String("git.blame.editorDecoration.enabled")) {
			m_blameTimer.start();
		} else if (key == QLatin1String("workbench.statusBar.hiddenItems")) {
			m_blameTimer.start();
			m_matchTimer.start();
			updateFocusTimer();
		} else if (key == QLatin1String("editor.focusMode")) {
			notify(Settings::boolValue("editor.focusMode") ? tr("Focus mode: the code around the cursor stays bright") : tr("Focus mode off"));
		}
	});
	if (Settings::boolValue("window.alwaysOnTop")) {
		setWindowFlag(Qt::WindowStaysOnTopHint, true);
	}
}
