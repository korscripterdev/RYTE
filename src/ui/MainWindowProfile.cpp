#include "ui/MainWindow.h"

#include "editor/CodeEditorTab.h"
#include "profiler/ProfileRunner.h"
#include "profiler/ProfileView.h"
#include "python/PythonEnv.h"
#include "ui/Toast.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QProcess>

void MainWindow::profilePythonFile()
{
	CodeEditorTab *code = currentCodeTab();
	const QString path = code ? code->filePath() : QString();
	if (path.isEmpty() || QFileInfo(path).suffix().compare(QLatin1String("py"), Qt::CaseInsensitive) != 0) {
		notify(tr("Open a Python file (.py) to profile it."), Toast::Warning);
		return;
	}
	if (code->isModified() && !code->save()) {
		return;
	}
	const QString python = PythonEnv::interpreter(m_root);
	if (python.isEmpty()) {
		notify(tr("No Python interpreter was found. Choose one with Python: Select Interpreter."), Toast::Warning);
		return;
	}
	QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	PythonEnv::activate(env, python);
	const QString dir = QFileInfo(path).absolutePath();
	auto *view = new ProfileView(tr("Profile: %1").arg(QFileInfo(path).fileName()), m_activeGroup);
	view->setSourceRoot(m_root.isEmpty() ? dir : m_root);
	connect(view, &ProfileView::openLocation, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
	addTab(view);
	view->runner()->startPython(python, env, path, {}, dir);
}

void MainWindow::profileProgram()
{
	QString why;
	if (!ProfileRunner::nativeAvailable(&why)) {
		notify(why, Toast::Warning);
		return;
	}
	const QString program = QFileDialog::getOpenFileName(this, tr("Profile Program"), m_root);
	if (program.isEmpty()) {
		return;
	}
	bool ok = false;
	const QString args = QInputDialog::getText(this, tr("Profile Program"), tr("Arguments for %1 (empty for none):").arg(QFileInfo(program).fileName()),
		QLineEdit::Normal, m_profileArgs, &ok);
	if (!ok) {
		return;
	}
	m_profileArgs = args;
	const QString dir = m_root.isEmpty() ? QFileInfo(program).absolutePath() : m_root;
	auto *view = new ProfileView(tr("Profile: %1").arg(QFileInfo(program).fileName()), m_activeGroup);
	view->setSourceRoot(dir);
	connect(view, &ProfileView::openLocation, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
	addTab(view);
	view->runner()->startNative(program, QProcess::splitCommand(args), dir);
}
