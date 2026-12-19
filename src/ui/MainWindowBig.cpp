// Big features: data views (CSV/TSV table, JSON tree, hex editor, SQLite browser), the HTTP
// client for .http files, the Git graph and interactive rebase, project scripts, the Testing
// view and named tab sessions (also kept per Git branch).
#include "ui/MainWindow.h"

#include "core/Env.h"
#include "core/Settings.h"
#include "explorer/ExplorerPanel.h"
#include "data/CsvTableView.h"
#include "data/HexEditor.h"
#include "data/JsonTreeView.h"
#include "logview/LogView.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "editor/Languages.h"
#include "git/GitGraphView.h"
#include "git/RebaseDialog.h"
#include "http/HttpClient.h"
#include "project/ProjectPanel.h"
#include "ui/ActivityBar.h"
#include "reverse/BinaryFile.h"
#include "reverse/MemoryScanner.h"
#include "reverse/ReverseView.h"
#include "project/ProjectScripts.h"
#include "testing/TestingPanel.h"
#include "theme/ThemeManager.h"
#include "ui/CommandPalette.h"
#include "ui/MainWindowPanels.h"
#include "ui/Toast.h"

#include <QApplication>
#include <QClipboard>
#include <QCryptographicHash>
#include <QLineEdit>
#include <functional>
#include <QVBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QPointer>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QProcess>
#include <QStandardPaths>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QResizeEvent>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTextBlock>
#include <QToolButton>

namespace {

bool isHttpFile(const QString &path)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	return suffix == QLatin1String("http") || suffix == QLatin1String("rest");
}

// Keeps a button in the top-right corner of an editor.
class CornerButton : public QObject
{
public:
	CornerButton(QWidget *host, QToolButton *button) : QObject(button), m_host(host), m_button(button)
	{
		host->installEventFilter(this);
		place();
	}
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (watched == m_host && (event->type() == QEvent::Resize || event->type() == QEvent::Show)) {
			place();
		}
		return false;
	}

private:
	void place()
	{
		m_button->adjustSize();
		m_button->move(m_host->width() - m_button->width() - 28, 6);
		m_button->raise();
	}
	QWidget *m_host;
	QToolButton *m_button;
};

QString sessionKey(const QString &root, const QString &branch)
{
	return QStringLiteral("sessions/branch/") + QString::fromLatin1(QCryptographicHash::hash((root + QLatin1Char('|') + branch).toUtf8(), QCryptographicHash::Sha1).toHex());
}

} // namespace

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

void MainWindow::buildBigCommands(const ExtraMenus &menus)
{
	// Data views
	addCommand(menus.view, QT_TR_NOOP("Explorer: Expand All Folders"), QKeySequence(), [this] { m_explorer->expandAllFolders(); }, QStringLiteral("chevron-down"));
	addCommand(menus.view, QT_TR_NOOP("Explorer: Screenshot of the Folder Tree…"), QKeySequence(), [this] { m_explorer->screenshotTree(); }, QStringLiteral("image"));
	addCommand(menus.view, QT_TR_NOOP("View: Toggle Screenshot Mode"), QKeySequence(), [this] {
		const bool on = !Settings::boolValue("explorer.screenshotMode");
		Settings::setValue(QStringLiteral("explorer.screenshotMode"), on);
		notify(on ? tr("Screenshot mode on: entries marked Hide in Screenshot Mode are hidden") : tr("Screenshot mode off"));
	}, QStringLiteral("eye"));
	addCommand(menus.view, QT_TR_NOOP("Open as Table (CSV / TSV)"), QKeySequence(), [this] { openDataView(0); }, QStringLiteral("list-tree"));
	addCommand(menus.view, QT_TR_NOOP("Open as Tree (JSON)"), QKeySequence(), [this] { openDataView(1); }, QStringLiteral("list-tree"));
	addCommand(menus.view, QT_TR_NOOP("Open as Filtered Log"), QKeySequence(), [this] {
		EditorTab *tab = currentTab();
		const QString path = tab ? tab->filePath() : QString();
		if (path.isEmpty() || !QFileInfo(path).isFile()) {
			notify(tr("Open a log or text file first"), Toast::Warning);
			return;
		}
		auto *view = new LogView(path, m_activeGroup);
		connect(view, &LogView::openLocation, this, [this](const QString &file, int line) { openFile(file, line, 0); });
		addTab(view, true);
	}, QStringLiteral("search"));
	addCommand(menus.file, QT_TR_NOOP("Open in Hex Editor"), QKeySequence(), [this] {
		EditorTab *tab = currentTab();
		if (tab && !tab->filePath().isEmpty()) {
			openHexEditor(tab->filePath());
		} else {
			const QString path = QFileDialog::getOpenFileName(this, tr("Open in Hex Editor"), m_root);
			if (!path.isEmpty()) {
				openHexEditor(path);
			}
		}
	}, QStringLiteral("file-code"));
	addCommand(menus.file, QT_TR_NOOP("Reverse: Open for Reversing…"), QKeySequence(), [this] {
		EditorTab *tab = currentTab();
		openReverse(tab && !tab->filePath().isEmpty() && Languages::looksBinary(tab->filePath()) ? tab->filePath() : QString());
	}, QStringLiteral("cpu"));
	addCommand(menus.file, QT_TR_NOOP("Reverse: Decompile JAR or Class…"), QKeySequence(), [this] {
		EditorTab *tab = currentTab();
		const QString path = tab ? tab->filePath() : QString();
		decompileJava(isJavaBinary(path) ? path : QString());
	}, QStringLiteral("cpu"));
	addCommand(menus.file, QT_TR_NOOP("Reverse: Decompile APK or DEX to Java…"), QKeySequence(), [this] {
		EditorTab *tab = currentTab();
		const QString path = tab ? tab->filePath() : QString();
		decompileApk(isAndroidBinary(path) ? path : QString());
	}, QStringLiteral("cpu"));
	addCommand(menus.file, QT_TR_NOOP("Reverse: Memory Scanner"), QKeySequence(), [this] { addTab(new MemoryScanner(m_activeGroup)); }, QStringLiteral("search"));
	// The reversing workspace's own keys (X N ; Y Shift+F1 F2 F7 F8 F9) as commands, for the palette and scripts.
	QMenu *reversing = menus.go->addMenu(tr("Reversing"));
	const auto reverseCommand = [this, reversing](const char *id, void (ReverseView::*fn)()) {
		addCommand(reversing, id, QKeySequence(), [this, fn] {
			if (auto *view = qobject_cast<ReverseView *>(currentTab())) {
				(view->*fn)();
			} else {
				notify(tr("Open a binary for reversing first (Reverse: Open for Reversing…)"));
			}
		}, QStringLiteral("cpu"));
	};
	reverseCommand(QT_TR_NOOP("Reverse: Cross-References"), &ReverseView::showXrefs);
	reverseCommand(QT_TR_NOOP("Reverse: Rename"), &ReverseView::renameHere);
	reverseCommand(QT_TR_NOOP("Reverse: Comment"), &ReverseView::commentHere);
	reverseCommand(QT_TR_NOOP("Reverse: Function Prototype"), &ReverseView::setPrototype);
	reverseCommand(QT_TR_NOOP("Reverse: Types"), &ReverseView::editTypes);
	reverseCommand(QT_TR_NOOP("Reverse: Decompile"), &ReverseView::showDecompiled);
	reverseCommand(QT_TR_NOOP("Reverse: Make Signatures from This Binary"), &ReverseView::makeSignatures);
	reverseCommand(QT_TR_NOOP("Reverse: Patch Bytes"), &ReverseView::patchBytes);
	reverseCommand(QT_TR_NOOP("Reverse: Fill with NOPs"), &ReverseView::nopHere);
	reverseCommand(QT_TR_NOOP("Reverse: Invert Condition"), &ReverseView::invertCondition);
	reverseCommand(QT_TR_NOOP("Reverse: Revert Patch"), &ReverseView::revertPatch);
	reverseCommand(QT_TR_NOOP("Reverse: Save Patched File"), &ReverseView::savePatched);
	reverseCommand(QT_TR_NOOP("Reverse: Compare with Another Build"), &ReverseView::compareWith);
	reverseCommand(QT_TR_NOOP("Reverse: Toggle Breakpoint"), &ReverseView::toggleBreakpoint);
	reverseCommand(QT_TR_NOOP("Reverse: Debug or Continue"), &ReverseView::debugContinue);
	reverseCommand(QT_TR_NOOP("Reverse: Step Into Instruction"), &ReverseView::debugStepInto);
	reverseCommand(QT_TR_NOOP("Reverse: Step Over Instruction"), &ReverseView::debugStepOver);
	reverseCommand(QT_TR_NOOP("Reverse: Run to Return"), &ReverseView::debugStepOut);
	reverseCommand(QT_TR_NOOP("Reverse: Stop Debugging"), &ReverseView::debugStop);
	reverseCommand(QT_TR_NOOP("Reverse: Emulate from Here"), &ReverseView::emulateHere);

	// HTTP client
	QMenu *http = menus.run->addMenu(tr("HTTP Client"));
	addCommand(http, QT_TR_NOOP("HTTP: Send Request"), QKeySequence(QStringLiteral("Ctrl+Alt+Return")), [this] { sendHttpRequest(); }, QStringLiteral("globe"));
	addCommand(http, QT_TR_NOOP("HTTP: Copy Request as curl"), QKeySequence(), [this] {
		auto *code = currentCodeTab();
		if (!code) {
			return;
		}
		const HttpRequest request = HttpRequest::at(code->editor()->toPlainText(), code->editor()->textCursor().blockNumber(), code->filePath());
		if (!request.error.isEmpty()) {
			notify(request.error, Toast::Warning);
			return;
		}
		QApplication::clipboard()->setText(request.toCurl());
		notify(tr("Copied the request as a curl command"), Toast::Success);
	}, QStringLiteral("copy"));
	addCommand(http, QT_TR_NOOP("HTTP: Paste curl as Request"), QKeySequence(), [this] {
		const QString request = HttpRequest::fromCurl(QApplication::clipboard()->text());
		if (request.isEmpty()) {
			notify(tr("The clipboard has no curl command"), Toast::Warning);
			return;
		}
		auto *code = currentCodeTab();
		if (!code || !isHttpFile(code->filePath())) {
			newUntitled();
			code = currentCodeTab();
		}
		if (code) {
			QTextCursor c = code->editor()->textCursor();
			c.insertText((c.block().text().isEmpty() ? QString() : QStringLiteral("\n")) + QStringLiteral("###\n") + request);
		}
	});
	addCommand(http, QT_TR_NOOP("HTTP: New Request File"), QKeySequence(), [this] {
		newUntitled();
		if (auto *code = currentCodeTab()) {
			code->editor()->insertPlainText(QStringLiteral(
				"@base = https://httpbin.org\n\n"
				"### Get something\nGET {{base}}/get?id=1\nAccept: application/json\n\n"
				"### Send JSON\nPOST {{base}}/post\nContent-Type: application/json\n\n{\n  \"name\": \"RYTE\",\n  \"time\": \"{{$isoTimestamp}}\"\n}\n"));
			notify(tr("Save it as a .http file; Ctrl+Alt+Enter sends the request at the cursor."));
		}
	}, QStringLiteral("file"));

	// Git
	addCommand(menus.git, QT_TR_NOOP("Git: Show Graph"), QKeySequence(), [this] { openGitGraph(); }, QStringLiteral("branch"));
	buildGitHubCommands(menus.git);
	addCommand(menus.git, QT_TR_NOOP("Git: Interactive Rebase…"), QKeySequence(), [this] {
		auto &git = GitService::instance();
		if (!git.isRepository()) {
			notify(tr("The open folder is not a Git repository"));
			return;
		}
		git.run({ QStringLiteral("log"), QStringLiteral("-n"), QStringLiteral("40"), QStringLiteral("--format=%H%x1f%s%x1f%an") }, [this](bool, const QString &out) {
			QList<PaletteItem> items;
			for (const QString &line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
				const QStringList f = line.split(QChar(0x1f));
				const QString hash = f.value(0);
				items << PaletteItem { f.value(1), QStringLiteral("%1 · %2").arg(hash.left(7), f.value(2)), QStringLiteral("branch"), [this, hash] { interactiveRebase(hash); } };
			}
			m_palette->open(items, tr("Rebase the commits after which one?"));
		}, true);
	}, QStringLiteral("branch"));
	addCommand(menus.git, QT_TR_NOOP("Git: Continue Rebase"), QKeySequence(), [this] {
		GitService::instance().run({ QStringLiteral("rebase"), QStringLiteral("--continue") },
			[this](bool ok, const QString &out) { rebaseFinished(ok, out); }, false, { { QStringLiteral("GIT_EDITOR"), QStringLiteral("true") } });
	});
	addCommand(menus.git, QT_TR_NOOP("Git: Skip Commit in Rebase"), QKeySequence(), [this] {
		GitService::instance().run({ QStringLiteral("rebase"), QStringLiteral("--skip") }, [this](bool ok, const QString &out) { rebaseFinished(ok, out); });
	});
	addCommand(menus.git, QT_TR_NOOP("Git: Abort Rebase"), QKeySequence(), [this] {
		GitService::instance().run({ QStringLiteral("rebase"), QStringLiteral("--abort") }, [this](bool ok, const QString &out) {
			notify(ok ? tr("The rebase was undone; the branch is as it was") : out.trimmed(), ok ? Toast::Success : Toast::Error);
			GitService::instance().refresh();
		});
	});

	// Scripts and tests
	addCommand(menus.terminal, QT_TR_NOOP("Run Script…"), QKeySequence(), [this] { runScriptPicker(); }, QStringLiteral("play"));
	addCommand(menus.view, QT_TR_NOOP("Testing"), QKeySequence(), [this] { showSidePanel(TestingPanelIndex); }, QStringLiteral("check"));
	addCommand(menus.run, QT_TR_NOOP("Test: Run All Tests"), QKeySequence(), [this] {
		showSidePanel(TestingPanelIndex);
		m_testing->runAll();
	}, QStringLiteral("check"));
	addCommand(menus.run, QT_TR_NOOP("Test: Run Failed Tests"), QKeySequence(), [this] {
		showSidePanel(TestingPanelIndex);
		m_testing->runFailed();
	}, QStringLiteral("repeat"));
	addCommand(menus.run, QT_TR_NOOP("Test: Find Tests Again"), QKeySequence(), [this] { m_testing->discover(); }, QStringLiteral("refresh"));

	// Sessions
	QMenu *sessions = menus.file->addMenu(tr("Sessions"));
	addCommand(sessions, QT_TR_NOOP("Sessions: Save Tabs As…"), QKeySequence(), [this] { saveSessionAs(); }, QStringLiteral("save"));
	addCommand(sessions, QT_TR_NOOP("Sessions: Switch…"), QKeySequence(), [this] { sessionPicker(false); }, QStringLiteral("layout"));
	addCommand(sessions, QT_TR_NOOP("Sessions: Delete…"), QKeySequence(), [this] { sessionPicker(true); }, QStringLiteral("trash"));
}

void MainWindow::wireBig()
{
	connect(m_testing, &TestingPanel::openLocation, this, [this](const QString &path, int line, int column) { openFile(path, line, column); });
	connect(m_testing, &TestingPanel::finished, this, [this](int passed, int failed, int skipped) {
		Q_UNUSED(skipped);
		if (failed > 0) {
			notify(tr("Tests: %1 passed, %2 failed").arg(passed).arg(failed), Toast::Error,
				{ { tr("Show"), [this] { showSidePanel(TestingPanelIndex); } }, { tr("Run Failed"), [this] { m_testing->runFailed(); } } });
		} else if (passed > 0) {
			notify(tr("Tests: all %1 passed").arg(passed), Toast::Success);
		}
	});
	connect(m_project, &ProjectPanel::openFileRequested, this, [this](const QString &path) { openFile(path); });
	// Tabs that follow the branch: a branch switch saves the tabs of the old one and brings back
	// the new one's.
	connect(&GitService::instance(), &GitService::statusChanged, this, &MainWindow::followBranch);
}

// ---------------------------------------------------------------------------
// Data views
// ---------------------------------------------------------------------------

void MainWindow::openToSide(EditorTab *tab)
{
	const int index = int(m_groups.indexOf(m_activeGroup));
	QTabWidget *target = index + 1 < m_groups.size() ? m_groups.at(index + 1)
		: m_groups.size() >= qMax(1, Settings::intValue("workbench.editor.maxGroups")) ? m_groups.last() : createGroup();
	tab->setParent(target);
	addTab(tab, true, target);
	QList<int> sizes;
	for (int i = 0; i < m_groups.size(); ++i) {
		sizes << 1000;
	}
	m_editorSplit->setSizes(sizes);
}

void MainWindow::openDataView(int kind)
{
	auto *code = currentCodeTab();
	if (!code) {
		notify(kind == 0 ? tr("Open a CSV or TSV file first") : tr("Open a JSON file first"), Toast::Warning);
		return;
	}
	EditorTab *view = nullptr;
	if (kind == 0) {
		auto *table = new CsvTableView(code, m_activeGroup);
		connect(table, &CsvTableView::showLineRequested, this, [this](CodeEditorTab *source, int line) {
			if (QTabWidget *g = groupOf(source)) {
				setActiveGroup(g);
				g->setCurrentWidget(source);
				source->editor()->goToLine(line);
			}
		});
		view = table;
	} else {
		auto *tree = new JsonTreeView(code, m_activeGroup);
		connect(tree, &JsonTreeView::showLineRequested, this, [this](CodeEditorTab *source, int line) {
			if (QTabWidget *g = groupOf(source)) {
				setActiveGroup(g);
				g->setCurrentWidget(source);
				source->editor()->goToLine(line);
			}
		});
		view = tree;
	}
	if (Settings::boolValue("markdown.preview.openToSide")) {
		openToSide(view);
	} else {
		addTab(view);
	}
}

bool MainWindow::isJavaBinary(const QString &path)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	return suffix == QLatin1String("jar") || suffix == QLatin1String("class") || suffix == QLatin1String("war");
}

bool MainWindow::isAndroidBinary(const QString &path)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	return suffix == QLatin1String("apk") || suffix == QLatin1String("dex") || suffix == QLatin1String("aar");
}

// The JDK's java, or empty. macOS ships a /usr/bin/java stub that only asks to install Java.
static QString findJava()
{
	const QString home = qEnvironmentVariable("JAVA_HOME");
#ifdef Q_OS_WIN
	const QString exe = QStringLiteral("java.exe");
#else
	const QString exe = QStringLiteral("java");
#endif
	if (!home.isEmpty() && QFileInfo(home + QStringLiteral("/bin/") + exe).isExecutable()) {
		return home + QStringLiteral("/bin/") + exe;
	}
#ifdef Q_OS_MACOS
	QProcess probe;
	probe.start(QStringLiteral("/usr/libexec/java_home"), {});
	if (!probe.waitForFinished(5000) || probe.exitCode() != 0) {
		return QString();
	}
	const QString macHome = QString::fromUtf8(probe.readAllStandardOutput()).trimmed();
	if (QFileInfo(macHome + QStringLiteral("/bin/java")).isExecutable()) {
		return macHome + QStringLiteral("/bin/java");
	}
#endif
	return QStandardPaths::findExecutable(QStringLiteral("java"));
}

void MainWindow::decompileJava(QString path)
{
	if (path.isEmpty()) {
		path = QFileDialog::getOpenFileName(this, tr("Decompile JAR or Class"), m_root, tr("Java (*.jar *.class *.war);;All Files (*)"));
		if (path.isEmpty()) {
			return;
		}
	}
	const QString java = findJava();
	if (java.isEmpty()) {
		// Offer the platform's own installer; otherwise say where Java comes from.
		QString install;
#if defined(Q_OS_MACOS)
		if (!QStandardPaths::findExecutable(QStringLiteral("brew")).isEmpty()) {
			install = QStringLiteral("brew install --cask temurin");
		}
#elif defined(Q_OS_WIN)
		if (!QStandardPaths::findExecutable(QStringLiteral("winget")).isEmpty()) {
			install = QStringLiteral("winget install --id EclipseAdoptium.Temurin.21.JDK -e");
		}
#else
		if (!QStandardPaths::findExecutable(QStringLiteral("apt-get")).isEmpty()) {
			install = QStringLiteral("sudo apt-get install -y default-jre");
		} else if (!QStandardPaths::findExecutable(QStringLiteral("dnf")).isEmpty()) {
			install = QStringLiteral("sudo dnf install -y java-21-openjdk");
		}
#endif
		if (install.isEmpty()) {
			QMessageBox::information(this, tr("Java Is Needed"),
				tr("Decompiling Java needs Java 11 or newer, which was not found.\n\nInstall a JDK (for example Temurin from https://adoptium.net), then run this command again."));
			return;
		}
		if (QMessageBox::question(this, tr("Java Is Needed"),
				tr("Decompiling Java needs Java 11 or newer, which was not found. Install it now?\n\n%1\n\nRun this command again when the installation finishes.").arg(install),
				QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes)
			== QMessageBox::Yes) {
			runInTerminal(install, QDir::homePath());
		}
		return;
	}
	const QString app = QCoreApplication::applicationDirPath();
#ifdef Q_OS_MACOS
	const QString jars = QDir::cleanPath(app + QStringLiteral("/../Resources/java"));
#else
	const QString jars = app + QStringLiteral("/java");
#endif
	const QStringList engines { QStringLiteral("Vineflower"), QStringLiteral("CFR") };
	bool ok = false;
	const QString engine = QInputDialog::getItem(this, tr("Decompile JAR or Class"), tr("Decompiler:"), engines, 0, false, &ok);
	if (!ok) {
		return;
	}
	const QString jar = jars + (engine == QLatin1String("CFR") ? QStringLiteral("/cfr.jar") : QStringLiteral("/vineflower.jar"));
	if (!QFileInfo::exists(jar)) {
		notify(tr("%1 is not included in this build of RYTE").arg(engine), Toast::Error);
		return;
	}
	const QFileInfo input(path);
	const QString out = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/decompiled/")
		+ input.completeBaseName() + QLatin1Char('-') + engine.toLower();
	QDir(out).removeRecursively(); // a fresh result, not one mixed with an older run
	QDir().mkpath(out);
	const QStringList args = engine == QLatin1String("CFR") ? QStringList { QStringLiteral("-jar"), jar, input.absoluteFilePath(), QStringLiteral("--outputdir"), out }
														   : QStringList { QStringLiteral("-jar"), jar, input.absoluteFilePath(), out };
	auto *process = new QProcess(this);
	process->setProcessChannelMode(QProcess::MergedChannels);
	notify(tr("Decompiling %1 with %2…").arg(input.fileName(), engine));
	connect(process, &QProcess::finished, this, [this, process, out, input, engine](int code) {
		const QString log = QString::fromUtf8(process->readAll());
		process->deleteLater();
		QDirIterator it(out, { QStringLiteral("*.java") }, QDir::Files, QDirIterator::Subdirectories);
		if (!it.hasNext()) {
			notify(tr("%1 could not decompile %2 (exit code %3)").arg(engine, input.fileName()).arg(code), Toast::Error);
			appendExtensionOutput(QStringLiteral("Java Decompiler"), log, true, true, true);
			return;
		}
		addFolderToWorkspace(out);
		openFile(it.next());
		notify(tr("Decompiled %1 into %2").arg(input.fileName(), QDir::toNativeSeparators(out)));
	});
	connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart) {
			notify(tr("Could not start Java: %1").arg(process->errorString()), Toast::Error);
			process->deleteLater();
		}
	});
	process->start(java, args);
}

// jadx turns an .apk/.dex/.jar/.class into readable Java source in a folder the user picks.
void MainWindow::decompileApk(QString path)
{
	if (path.isEmpty()) {
		path = QFileDialog::getOpenFileName(this, tr("Decompile to Java"), m_root,
			tr("Android/Java (*.apk *.dex *.jar *.aar *.class);;All Files (*)"));
		if (path.isEmpty()) {
			return;
		}
	}
	const QString jadx = Env::findTool(QStringLiteral("jadx"));
	if (jadx.isEmpty()) {
		notify(tr("jadx is not installed (brew install jadx, or github.com/skylot/jadx)"), Toast::Warning);
		return;
	}
	const QFileInfo input(path);
	const QString out = QFileDialog::getExistingDirectory(this, tr("Folder for the Java source"), input.absolutePath());
	if (out.isEmpty()) {
		return;
	}
	QDir().mkpath(out);
	auto *process = new QProcess(this);
	process->setProcessChannelMode(QProcess::MergedChannels);
	notify(tr("Decompiling %1 with jadx…").arg(input.fileName()));
	connect(process, &QProcess::finished, this, [this, process, out, input](int code) {
		const QString log = QString::fromUtf8(process->readAll());
		process->deleteLater();
		QDirIterator it(out, { QStringLiteral("*.java") }, QDir::Files, QDirIterator::Subdirectories);
		if (!it.hasNext()) {
			notify(tr("jadx could not decompile %1 (exit code %2)").arg(input.fileName()).arg(code), Toast::Error);
			appendExtensionOutput(QStringLiteral("APK Decompiler"), log, true, true, true);
			return;
		}
		addFolderToWorkspace(out);
		openFile(it.next());
		notify(tr("Decompiled %1 into %2").arg(input.fileName(), QDir::toNativeSeparators(out)));
	});
	connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart) {
			notify(tr("Could not start jadx: %1").arg(process->errorString()), Toast::Error);
			process->deleteLater();
		}
	});
	process->start(jadx, { input.absoluteFilePath(), QStringLiteral("-d"), out });
}

void MainWindow::openReverse(QString path)
{
	if (path.isEmpty()) {
		path = QFileDialog::getOpenFileName(this, tr("Open for Reversing"), m_root);
		if (path.isEmpty()) {
			return;
		}
	}
	if (isAndroidBinary(path)) {
		decompileApk(path); // apk/dex/aar -> Java source via jadx
		return;
	}
	if (isJavaBinary(path)) {
		decompileJava(path); // bytecode, not machine code
		return;
	}
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		notify(tr("Could not read %1: %2").arg(QFileInfo(path).fileName(), f.errorString()), Toast::Error);
		return;
	}
	// Headers name the CPU; raw images (firmware, shellcode) don't, so the picker always asks.
	const QByteArray head = f.read(64 * 1024 * 1024);
	const BinaryFile::Info info = BinaryFile::parse(head);
	Disasm::Arch guess = Disasm::guessArch(info.arch, info.bits);
	// The CPU picked last time for this file, from its analysis database.
	QString dbPath, dbError;
	const QString saved = AnalysisDb::load(path, AnalysisDb::hashOf(head), &dbPath, &dbError).arch;
	for (const Disasm::ArchInfo &a : Disasm::architectures()) {
		if (a.name == saved) {
			guess = a.arch;
		}
	}
	QStringList names;
	int current = 0;
	for (const Disasm::ArchInfo &a : Disasm::architectures()) {
		if (a.arch == guess) {
			current = int(names.size());
		}
		names << a.name;
	}
	const QString detected = info.format.isEmpty() ? tr("No executable header found; the file is read as raw code from offset 0.")
												   : tr("%1 file for %2.").arg(info.format, info.arch);
	bool ok = false;
	const QString picked = QInputDialog::getItem(this, tr("Open for Reversing"), detected + QLatin1Char('\n') + tr("CPU architecture:"), names, current, false, &ok);
	if (!ok) {
		return;
	}
	auto *view = new ReverseView(QFileInfo(path).absoluteFilePath(), Disasm::architectures().at(names.indexOf(picked)).arch, m_activeGroup);
	connect(view, &ReverseView::openHexRequested, this, [this](const QString &p, qint64 offset) { openHexEditor(p, offset); });
	connect(view, &ReverseView::openRequested, this, [this] { openReverse(QString()); });
	connect(view, &ReverseView::runRequested, this, [this](const QString &command, const QString &cwd) { runInTerminal(command, cwd); });
	connect(view, &ReverseView::diffRequested, this, [this](const QString &title, const QString &leftLabel, const QString &leftText, const QString &rightLabel, const QString &rightText) {
		openDiff(title, leftLabel, leftText, QStringLiteral("listing.asm"), rightLabel, rightText, false);
	});
	addTab(view);
}

void MainWindow::openHexEditor(const QString &path, qint64 offset)
{
	HexEditor *hex = nullptr;
	for (EditorTab *tab : allTabs()) {
		if (qobject_cast<HexEditor *>(tab) && CodeEditorTab::samePath(tab->filePath(), path)) {
			hex = static_cast<HexEditor *>(tab);
			if (QTabWidget *g = groupOf(tab)) {
				setActiveGroup(g);
				g->setCurrentWidget(tab);
			}
			break;
		}
	}
	if (!hex) {
		hex = new HexEditor(QFileInfo(path).absoluteFilePath(), m_activeGroup);
		addTab(hex);
	}
	if (offset >= 0) {
		hex->jumpTo(offset);
	}
}

// ---------------------------------------------------------------------------
// Git graph and rebase
// ---------------------------------------------------------------------------

void MainWindow::openGitGraph()
{
	for (EditorTab *tab : allTabs()) {
		if (auto *graph = qobject_cast<GitGraphView *>(tab)) {
			if (QTabWidget *g = groupOf(graph)) {
				setActiveGroup(g);
				g->setCurrentWidget(graph);
			}
			graph->reload();
			return;
		}
	}
	auto *graph = new GitGraphView(m_activeGroup);
	connect(graph, &GitGraphView::message, this, [this](const QString &text, bool error) { notify(text, error ? Toast::Error : Toast::Success); });
	connect(graph, &GitGraphView::rebaseRequested, this, &MainWindow::interactiveRebase);
	connect(graph, &GitGraphView::diffRequested, this, [this](const QString &commit, const QString &parent, const QString &path) {
		auto &git = GitService::instance();
		const QString absolute = QDir(git.root()).filePath(path);
		git.showFile(parent, absolute, [this, commit, parent, absolute, path](bool, QByteArray before) {
			GitService::instance().showFile(commit, absolute, [this, commit, parent, absolute, path, before](bool, QByteArray after) {
				openDiff(QStringLiteral("%1 (%2)").arg(QFileInfo(path).fileName(), commit.left(7)), parent.isEmpty() ? tr("(none)") : parent.left(7),
					QString::fromUtf8(before), absolute, commit.left(7), QString::fromUtf8(after), false);
			});
		});
	});
	addTab(graph);
}

void MainWindow::interactiveRebase(const QString &base)
{
	RebaseDialog dialog(base, this);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	notify(tr("Rebasing…"));
	dialog.start([this](bool ok, const QString &output) { rebaseFinished(ok, output); });
}

void MainWindow::rebaseFinished(bool ok, const QString &output)
{
	GitService::instance().refresh();
	for (EditorTab *tab : allTabs()) {
		if (auto *graph = qobject_cast<GitGraphView *>(tab)) {
			graph->reload();
		}
	}
	if (ok) {
		notify(tr("Rebase finished"), Toast::Success);
		return;
	}
	// Usually a conflict: fix the files, then continue (or give up).
	const QString last = output.trimmed().section(QLatin1Char('\n'), -3);
	notify(tr("The rebase stopped: %1\nResolve the conflicts and stage the files, then continue.").arg(last), Toast::Error,
		{ { tr("Continue"), [this] { runCommandById(QStringLiteral("Git: Continue Rebase")); } },
			{ tr("Abort"), [this] { runCommandById(QStringLiteral("Git: Abort Rebase")); } },
			{ tr("Show Changes"), [this] { showSidePanel(GitPanelIndex); } } });
}

// ---------------------------------------------------------------------------
// HTTP
// ---------------------------------------------------------------------------

void MainWindow::sendHttpRequest()
{
	auto *code = currentCodeTab();
	if (!code) {
		return;
	}
	const QString text = code->editor()->toPlainText();
	const int line = code->editor()->textCursor().blockNumber();
	const QString path = code->filePath();
	const HttpRequest request = HttpRequest::at(text, line, path);
	if (!request.error.isEmpty()) {
		notify(request.error, Toast::Warning);
		return;
	}
	if (!m_httpResponse) {
		m_httpResponse = new HttpResponseView(m_activeGroup);
		openToSide(m_httpResponse);
	} else if (QTabWidget *g = groupOf(m_httpResponse)) {
		g->setCurrentWidget(m_httpResponse);
	}
	// Send Again repeats this request as the file says it now.
	QPointer<CodeEditorTab> source(code);
	const int requestLine = request.line;
	disconnect(m_httpResponse, &HttpResponseView::sendAgainRequested, this, nullptr);
	connect(m_httpResponse, &HttpResponseView::sendAgainRequested, this, [this, source, requestLine] {
		if (source && m_httpResponse) {
			const HttpRequest again = HttpRequest::at(source->editor()->toPlainText(), requestLine, source->filePath());
			if (again.error.isEmpty()) {
				m_httpResponse->send(again);
			}
		}
	});
	m_httpResponse->send(request);
}

void MainWindow::addHttpButton(CodeEditorTab *code)
{
	if (!isHttpFile(code->filePath()) || code->property("ryteHttpButton").toBool()) {
		return;
	}
	code->setProperty("ryteHttpButton", true);
	auto *button = new QToolButton(code);
	button->setIcon(RYTE_THEME.icon(QStringLiteral("play"), RYTE_THEME.theme().color("accent")));
	button->setText(tr("Send Request"));
	button->setToolTip(tr("Send the request at the cursor (Ctrl+Alt+Enter)"));
	button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	button->setCursor(Qt::PointingHandCursor);
	new CornerButton(code, button);
	button->show();
	connect(button, &QToolButton::clicked, this, [this, code] {
		if (QTabWidget *g = groupOf(code)) {
			setActiveGroup(g);
			g->setCurrentWidget(code);
		}
		sendHttpRequest();
	});
}

// ---------------------------------------------------------------------------
// Scripts
// ---------------------------------------------------------------------------

void MainWindow::runScriptPicker()
{
	const QList<ProjectScripts::Script> scripts = ProjectScripts::find(m_root);
	if (scripts.isEmpty()) {
		notify(tr("No scripts found (package.json, Makefile, justfile, Cargo.toml, go.mod …)"));
		return;
	}
	QList<PaletteItem> items;
	for (const ProjectScripts::Script &s : scripts) {
		const QString command = s.command;
		const QString folder = s.folder;
		PaletteItem item { s.name, s.group + QStringLiteral(" · ") + (s.detail.isEmpty() ? s.command : s.detail), QStringLiteral("play"),
			[this, command, folder] { runInTerminal(command, folder); } };
		item.group = s.group;
		items << item;
	}
	m_palette->setGroupWithColon(true);
	m_palette->open(items, tr("Run a script (: groups them by tool)"));
}

// ---------------------------------------------------------------------------
// Sessions
// ---------------------------------------------------------------------------

void MainWindow::saveSessionAs()
{
	bool ok = false;
	const QString name = QInputDialog::getText(this, tr("Save Tabs As Session"), tr("Session name"), QLineEdit::Normal,
		m_root.isEmpty() ? QString() : QFileInfo(m_root).fileName(), &ok).trimmed();
	if (!ok || name.isEmpty()) {
		return;
	}
	QSettings s;
	QVariantMap sessions = s.value(QStringLiteral("sessions/named")).toMap();
	QVariantMap entry;
	entry.insert(QStringLiteral("layout"), editorLayout(m_editorSplit));
	entry.insert(QStringLiteral("root"), m_root);
	entry.insert(QStringLiteral("saved"), QDateTime::currentDateTime());
	entry.insert(QStringLiteral("count"), int(allTabs().size()));
	sessions.insert(name, entry);
	s.setValue(QStringLiteral("sessions/named"), sessions);
	notify(tr("Saved %n tab(s) as \"%1\"", nullptr, int(allTabs().size())).arg(name), Toast::Success);
}

void MainWindow::sessionPicker(bool remove)
{
	QSettings s;
	const QVariantMap sessions = s.value(QStringLiteral("sessions/named")).toMap();
	if (sessions.isEmpty()) {
		notify(tr("No sessions yet. File › Sessions › Save Tabs As… keeps the open tabs under a name."));
		return;
	}
	QList<PaletteItem> items;
	for (auto it = sessions.constBegin(); it != sessions.constEnd(); ++it) {
		const QString name = it.key();
		const QVariantMap entry = it.value().toMap();
		const QString detail = tr("%n tab(s)", nullptr, entry.value(QStringLiteral("count")).toInt()) + QStringLiteral(" · ")
			+ QLocale().toString(entry.value(QStringLiteral("saved")).toDateTime(), QLocale::ShortFormat)
			+ (entry.value(QStringLiteral("root")).toString().isEmpty() ? QString() : QStringLiteral(" · ") + QFileInfo(entry.value(QStringLiteral("root")).toString()).fileName());
		items << PaletteItem { name, detail, remove ? QStringLiteral("trash") : QStringLiteral("layout"), [this, name, entry, remove] {
			if (remove) {
				QSettings settings;
				QVariantMap all = settings.value(QStringLiteral("sessions/named")).toMap();
				all.remove(name);
				settings.setValue(QStringLiteral("sessions/named"), all);
				notify(tr("Deleted the session \"%1\"").arg(name));
				return;
			}
			const QString root = entry.value(QStringLiteral("root")).toString();
			if (!root.isEmpty() && QDir(root).exists() && !CodeEditorTab::samePath(root, m_root)) {
				openFolder(root);
			}
			restoreSessionLayout(entry.value(QStringLiteral("layout")).toMap());
		} };
	}
	m_palette->open(items, remove ? tr("Delete which session?") : tr("Switch to a session (the open tabs close first)"));
}

void MainWindow::restoreSessionLayout(const QVariantMap &layout)
{
	closeAllTabs(false);
	// Closing can be refused (unsaved changes): then the session is not opened.
	for (EditorTab *tab : allTabs()) {
		if (!tab->filePath().isEmpty() || tab->isModified()) {
			notify(tr("Close or save the open tabs first"), Toast::Warning);
			return;
		}
	}
	if (!restoreEditorLayout(layout)) {
		// A single group: the plain list of files.
		const QVariantList children = layout.value(QStringLiteral("children")).toList();
		const QVariantMap node = children.isEmpty() ? layout : children.first().toMap();
		for (const QString &path : node.value(QStringLiteral("files")).toStringList()) {
			if (QFileInfo::exists(path)) {
				openFile(path);
			}
		}
	}
}

void MainWindow::followBranch()
{
	auto &git = GitService::instance();
	const QString branch = git.isRepository() ? git.branch() : QString();
	const QString root = git.root();
	if (branch.isEmpty() || root.isEmpty()) {
		return;
	}
	if (m_sessionBranch.isEmpty() || m_sessionRoot != root) {
		m_sessionBranch = branch;
		m_sessionRoot = root;
		return;
	}
	if (branch == m_sessionBranch) {
		return;
	}
	const QString previous = m_sessionBranch;
	m_sessionBranch = branch;
	if (!Settings::boolValue("workbench.sessions.followBranch")) {
		return;
	}
	QSettings s;
	s.setValue(sessionKey(root, previous), editorLayout(m_editorSplit));
	const QVariantMap saved = s.value(sessionKey(root, branch)).toMap();
	if (saved.isEmpty()) {
		return; // the first visit keeps the tabs as they are
	}
	restoreSessionLayout(saved);
	notify(tr("Opened the tabs you had on %1").arg(branch), Toast::Info);
}
