#include "ui/MainWindow.h"

#include "core/Settings.h"
#include "coverage/CoverageView.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "python/PythonEnv.h"
#include "theme/ThemeManager.h"
#include "ui/Toast.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QJsonObject>
#include <QTextBlock>

namespace {

const QString kRan = QStringLiteral("ryte.coverage#ran");
const QString kMissed = QStringLiteral("ryte.coverage#missed");

} // namespace

CoverageView *MainWindow::coverageView()
{
	if (!m_coverageView) {
		// shortcut: the tab keeps the folder it was opened for; after opening another folder, close it to start over
		m_coverageView = new CoverageView(m_root, m_activeGroup);
		connect(m_coverageView, &CoverageView::openLocation, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
		const auto all = [this] {
			for (EditorTab *tab : allTabs()) {
				if (auto *code = qobject_cast<CodeEditorTab *>(tab)) {
					applyCoverage(code);
				}
			}
		};
		connect(m_coverageView, &CoverageView::coverageChanged, this, all);
		connect(m_coverageView, &QObject::destroyed, this, all); // closing the tab takes the colors away
	}
	if (allTabs().contains(m_coverageView)) {
		groupOf(m_coverageView)->setCurrentWidget(m_coverageView);
	} else {
		addTab(m_coverageView);
	}
	return m_coverageView;
}

void MainWindow::applyCoverage(CodeEditorTab *code)
{
	CodeEditor *editor = code->editor();
	editor->removeExtensionDecorations(kRan);
	editor->removeExtensionDecorations(kMissed);
	if (!m_coverageView || !m_coverageView->showInEditors() || code->filePath().isEmpty()) {
		return;
	}
	const FileCoverage *f = m_coverageView->coverage().file(code->filePath());
	if (!f) {
		return;
	}
	QList<CodeEditor::ExtensionDecoration> ran;
	QList<CodeEditor::ExtensionDecoration> missed;
	QTextDocument *doc = editor->document();
	for (auto it = f->lines.cbegin(); it != f->lines.cend(); ++it) {
		const QTextBlock block = doc->findBlockByNumber(it.key() - 1);
		if (!block.isValid()) {
			continue; // the file is shorter than when the report was made
		}
		CodeEditor::ExtensionDecoration d;
		d.range = QTextCursor(block);
		(it.value() > 0 ? ran : missed).append(d);
	}
	const Theme &theme = RYTE_THEME.theme();
	const auto style = [](const QColor &color) { // #RRGGBBAA, faint enough to keep the syntax colors readable
		return QJsonObject { { QStringLiteral("backgroundColor"), color.name(QColor::HexRgb) + QStringLiteral("2e") },
							 { QStringLiteral("isWholeLine"), true } };
	};
	editor->setExtensionDecorations(kRan, style(theme.color("gitAdded")), ran);
	editor->setExtensionDecorations(kMissed, style(theme.color("error")), missed);
}

void MainWindow::loadCoverageReport()
{
	QStringList reports = Coverage::findReports(m_root);
	QString path;
	const QString browse = tr("Browse…");
	if (!reports.isEmpty()) {
		QStringList shown;
		for (const QString &r : reports) {
			shown << QDir(m_root).relativeFilePath(r);
		}
		shown << browse;
		bool ok = false;
		const QString pick = QInputDialog::getItem(this, tr("Load Coverage Report"), tr("Reports found in the workspace (newest first):"), shown, 0, false, &ok);
		if (!ok) {
			return;
		}
		if (pick != browse) {
			path = reports.value(shown.indexOf(pick));
		}
	}
	if (path.isEmpty()) {
		path = QFileDialog::getOpenFileName(this, tr("Load Coverage Report"), m_root,
			tr("Coverage reports (*.info *.lcov *.xml *.out);;All files (*)"));
	}
	if (!path.isEmpty()) {
		coverageView()->loadReport(path);
	}
}

void MainWindow::runPythonCoverage(bool tests)
{
	CodeEditorTab *code = currentCodeTab();
	QString target;
	if (!tests) {
		target = code ? code->filePath() : QString();
		if (target.isEmpty() || QFileInfo(target).suffix().compare(QLatin1String("py"), Qt::CaseInsensitive) != 0) {
			notify(tr("Open a Python file (.py) to run it with coverage."), Toast::Warning);
			return;
		}
		if (code->isModified() && !code->save()) {
			return;
		}
	} else if (m_root.isEmpty()) {
		notify(tr("Open the project folder to run its tests with coverage."), Toast::Warning);
		return;
	}
	const QString python = PythonEnv::interpreter(m_root);
	if (python.isEmpty()) {
		notify(tr("No Python interpreter was found. Choose one with Python: Select Interpreter."), Toast::Warning);
		return;
	}
	QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	PythonEnv::activate(env, python);
	CoverageView *view = coverageView();
	if (tests) {
		view->runPython(python, env, QStringLiteral("module"), QStringLiteral("pytest"), {}, m_root);
	} else {
		view->runPython(python, env, QStringLiteral("run"), target, {}, m_root.isEmpty() ? QFileInfo(target).absolutePath() : m_root);
	}
}
