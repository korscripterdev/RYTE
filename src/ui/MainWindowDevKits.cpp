// The title strip tools next to Development Tools: API workbench, code map, load test,
// translations, scheduled jobs, dependencies and screen recording.
#include "ui/MainWindow.h"

#include "ui/ActivityBar.h"

#include "codemap/CodeMapView.h"
#include "plot/PlotView.h"
#include "reload/HotReload.h"
#include "python/PythonEnv.h"
#include "trace/TraceView.h"
#include "core/Settings.h"
#include "cron/CronView.h"
#include "editor/CodeEditorTab.h"
#include "editor/CodeEditor.h"
#include "http/ApiView.h"
#include "loadtest/LoadTestView.h"
#include "forensic/ForensicView.h"
#include "websec/WebSecView.h"
#include "media/ScreenRecorder.h"
#include "sbom/SbomView.h"
#include "theme/ThemeManager.h"
#include "ui/Backdrop.h"
#include "ui/DropOverlay.h"
#include "translate/TranslationEditor.h"
#include "ui/Toast.h"
#include "ui/MainWindowPanels.h"
#include "terminal/TerminalPanel.h"
#include "terminal/TerminalWidget.h"
#include "ui/MenuGrouping.h"

#include <QDateTime>
#include <QProcess>
#include <QDialog>
#include <QVBoxLayout>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMenu>
#include <QPointer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTabWidget>
#include <QToolButton>
#include <QUrl>

namespace {

// The open tab of this kind, brought to the front; null when there is none.
template<typename T>
T *existing(const QList<EditorTab *> &tabs, std::function<QTabWidget *(EditorTab *)> groupOf)
{
	for (EditorTab *tab : tabs) {
		if (auto *view = qobject_cast<T *>(tab)) {
			groupOf(tab)->setCurrentWidget(tab);
			return view;
		}
	}
	return nullptr;
}

} // namespace

void MainWindow::addDevKitButtons(QHBoxLayout *layout)
{
	const QList<std::tuple<QString, QString, void (MainWindow::*)()>> kits {
		{ QStringLiteral("api"), tr("API Workbench: OpenAPI, GraphQL and gRPC, with a mock server"), &MainWindow::openApiWorkbench },
		{ QStringLiteral("codemap"), tr("Code Map: classes, calls, file dependencies, complexity"), &MainWindow::openCodeMap },
		{ QStringLiteral("gauge"), tr("Load Test"), &MainWindow::openLoadTest },
		{ QStringLiteral("translate"), tr("Translation Editor"), &MainWindow::openTranslations },
		{ QStringLiteral("clock"), tr("Scheduled Jobs: cron and systemd timers"), &MainWindow::openScheduledJobs },
		{ QStringLiteral("shield"), tr("Dependencies: licenses, updates and vulnerabilities"), &MainWindow::openDependencies },
		{ QStringLiteral("record"), tr("Record the Screen as GIF or Video"), &MainWindow::toggleRecording },
	};
	for (const auto &[icon, tip, slot] : kits) {
		auto *b = new QToolButton(m_backdrop);
		b->setToolTip(tip);
		b->setAutoRaise(true);
		b->setIconSize(QSize(18, 18));
		b->setFixedSize(30, 28);
		connect(b, &QToolButton::clicked, this, slot);
		layout->addWidget(b);
		m_devKitButtons.append({ b, icon });
		if (icon == QLatin1String("record")) {
			m_recordButton = b;
		}
	}
}

void MainWindow::addCommandBundles()
{
	addCommandBundle(QStringLiteral("package"), tr("Developer Conveniences: ports, environment profiles, filtered logs, clipboard pins, commit checks"),
		{ "Ports: Show Listening Ports and Processes", "Environment: Switch Profile…", "Open as Filtered Log",
			"Pin a Clipboard Item…", "Unpin a Clipboard Item…", "API: Open API Workbench" },
		"git.checkLeftovers", tr("Check Commits for Leftovers"));
	addCommandBundle(QStringLiteral("zap"), tr("Lab: plot sandbox, time-travel debugging, 3D call graph, pair programming"),
		{ "Plot: Open Plot Sandbox", "Time Travel: Record This Python File", "Time Travel: Open Trace…", "Code Map: Open Code Map",
		  "Collaborate: Host a Session…", "Collaborate: Join a Session…",
		  "Collaborate: Host WebRTC Pair Programming…", "Collaborate: Join WebRTC Pair Programming…",
		  "Collaborate: AI Debate…", "Collaborate: Unity Project…", "Collaborate: Leave Session" });
}

void MainWindow::addCommandBundle(const QString &icon, const QString &tip, const QList<const char *> &ids,
	const char *toggleKey, const QString &toggleText)
{
	QToolButton *b = m_activityBar->addBottomItem(icon, tip);
	b->setPopupMode(QToolButton::InstantPopup);
	b->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; width: 0; }"));
	auto *menu = new QMenu(b);
	b->setMenu(menu);
	connect(menu, &QMenu::aboutToShow, this, [this, menu, ids, toggleKey, toggleText] {
		menu->clear();
		const QColor color = RYTE_THEME.theme().color("icon");
		for (const char *id : ids) {
			for (QAction *a : std::as_const(m_commands)) {
				if (a->property("commandId").toString() == QString::fromUtf8(id)) {
					// A copy so the shared command keeps its own (iconless) look in the menus.
					QAction *item = menu->addAction(MenuGrouping::title(a), a, &QAction::trigger);
					if (a->data().isValid()) {
						item->setIcon(RYTE_THEME.icon(a->data().toString(), color));
					}
					break;
				}
			}
		}
		if (toggleKey) {
			menu->addSeparator();
			QAction *toggle = menu->addAction(toggleText);
			toggle->setCheckable(true);
			toggle->setChecked(Settings::boolValue(toggleKey));
			connect(toggle, &QAction::toggled, this, [toggleKey](bool on) { Settings::setValue(QString::fromUtf8(toggleKey), on); });
		}
	});
}

void MainWindow::updateDevKitIcons()
{
	const auto &t = RYTE_THEME.theme();
	for (const auto &b : std::as_const(m_devKitButtons)) {
		const bool live = b.first == m_recordButton && m_recorder && m_recorder->recording();
		b.first->setIcon(RYTE_THEME.icon(live ? QStringLiteral("stop") : b.second, live ? t.color("error") : t.color("icon")));
	}
}

void MainWindow::addDevKitCommands(QMenu *tools)
{
	addCommand(tools, QT_TR_NOOP("Files: Recently Changed…"), QKeySequence(), [this]{recentlyChangedFiles();}, QStringLiteral("clock"));
	addCommand(tools, QT_TR_NOOP("GPU: Capture Source Profile…"), QKeySequence(), [this]{captureGpuProfile();}, QStringLiteral("gauge"));
	addCommand(tools, QT_TR_NOOP("GPU: Stop Capture"), QKeySequence(), [this]{if(m_gpuProcess)m_gpuProcess->kill();}, QStringLiteral("stop"));
	addCommand(tools, QT_TR_NOOP("GPU: Clear Source Heatmap"), QKeySequence(), [this]{for(auto *tab:allTabs())if(auto *code=qobject_cast<CodeEditorTab*>(tab))code->editor()->removeExtensionDecorations(QStringLiteral("ryte.gpu#"));}, QStringLiteral("close"));
	addCommand(tools, QT_TR_NOOP("GPU: Import Source Profile…"), QKeySequence(), [this]{importGpuProfile();}, QStringLiteral("gauge"));
	addCommand(tools, QT_TR_NOOP("Native: Record Program…"), QKeySequence(), [this]{nativeRecord(QStringLiteral("record"));}, QStringLiteral("record"));
	addCommand(tools, QT_TR_NOOP("Native: Import Recording Archive…"), QKeySequence(), [this]{nativeRecord(QStringLiteral("import"));}, QStringLiteral("folder-open"));
	addCommand(tools, QT_TR_NOOP("Native: Replay Recording…"), QKeySequence(), [this]{nativeRecord(QStringLiteral("replay"));}, QStringLiteral("clock"));
	addCommand(tools, QT_TR_NOOP("Native: Step Back Instruction"), QKeySequence(), [this]{nativeRecord(QStringLiteral("back"));}, QStringLiteral("arrow-left"));
	addCommand(tools, QT_TR_NOOP("Native: Export Recording…"), QKeySequence(), [this]{nativeRecord(QStringLiteral("export"));}, QStringLiteral("save"));
	addCommand(tools, QT_TR_NOOP("Native: Stop Hot Reload"), QKeySequence(), [this]{if(m_hotReload)m_hotReload->stop();if(m_dotnetWatchTerminal)m_dotnetWatchTerminal->stop();}, QStringLiteral("stop"));
	addCommand(tools, QT_TR_NOOP("Native: Hot Swap Function…"), QKeySequence(), [this]{nativeHotSwap();}, QStringLiteral("zap"));

	addCommand(tools, QT_TR_NOOP("API: Open API Workbench"), QKeySequence(), [this] { openApiWorkbench(); }, QStringLiteral("api"));
	addCommand(tools, QT_TR_NOOP("Code Map: Open Code Map"), QKeySequence(), [this] { openCodeMap(); }, QStringLiteral("codemap"));
	addCommand(tools, QT_TR_NOOP("Plot: Plot Selection"), QKeySequence(), [this] {
		const auto *code=currentCodeTab(); if(!code)return;
		const auto text=code->editor()->textCursor().selectedText().replace(QChar::ParagraphSeparator,QLatin1Char('\n'));if(text.isEmpty())return;
		auto *dialog=new QDialog(this);dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->setWindowTitle(tr("Plot: Plot Selection"));dialog->resize(850,600);auto *layout=new QVBoxLayout(dialog);auto *plot=new PlotView(dialog);plot->setFormulas(text);layout->addWidget(plot);dialog->show();
	}, QStringLiteral("grid"));
	addCommand(tools, QT_TR_NOOP("Plot: Open Plot Sandbox"), QKeySequence(), [this] { addTab(new PlotView(m_activeGroup), true); }, QStringLiteral("grid"));
	addCommand(tools, QT_TR_NOOP("Time Travel: Record This Python File"), QKeySequence(), [this] { recordTrace(); }, QStringLiteral("record"));
	addCommand(tools, QT_TR_NOOP("Time Travel: Open Trace…"), QKeySequence(), [this] {
		const QString path = QFileDialog::getOpenFileName(this, tr("Open Trace"), m_root, tr("Trace files (*.trace)"));
		if (!path.isEmpty()) {
			TraceView *view = traceView();
			view->openTrace(path);
		}
	}, QStringLiteral("clock"));
	addCommand(tools, QT_TR_NOOP("Load Test: Open Load Test"), QKeySequence(), [this] { openLoadTest(); }, QStringLiteral("gauge"));
	addCommand(tools, QT_TR_NOOP("Translations: Open Translation Editor"), QKeySequence(), [this] { openTranslations(); }, QStringLiteral("translate"));
	addCommand(tools, QT_TR_NOOP("Scheduled Jobs: Open Cron and Timers"), QKeySequence(), [this] { openScheduledJobs(); }, QStringLiteral("clock"));
	addCommand(tools, QT_TR_NOOP("Dependencies: Open Dependency Report"), QKeySequence(), [this] { openDependencies(); }, QStringLiteral("shield"));
	addCommand(tools, QT_TR_NOOP("Screen: Start or Stop Recording"), QKeySequence(), [this] { toggleRecording(); }, QStringLiteral("record"));
}

void MainWindow::openApiWorkbench()
{
	if (existing<ApiView>(allTabs(), [this](EditorTab *t) { return groupOf(t); })) {
		return;
	}
	// The open file when it is an API description.
	QString spec;
	if (CodeEditorTab *code = currentCodeTab()) {
		const QString suffix = QFileInfo(code->filePath()).suffix().toLower();
		QFile f(code->filePath());
		if ((suffix == QLatin1String("yaml") || suffix == QLatin1String("yml") || suffix == QLatin1String("json")) && f.open(QIODevice::ReadOnly)) {
			const QByteArray head = f.read(4096);
			if (head.contains("openapi") || head.contains("swagger")) {
				spec = code->filePath();
			}
		}
	}
	addTab(new ApiView(m_root, spec, m_activeGroup), true);
}

void MainWindow::openCodeMap()
{
	if (existing<CodeMapView>(allTabs(), [this](EditorTab *t) { return groupOf(t); })) {
		return;
	}
	auto *view = new CodeMapView(m_root, m_activeGroup);
	connect(view, &CodeMapView::openLocation, this, [this](const QString &file, int line) { openFile(QDir(m_root).filePath(file), line); });
	addTab(view, true);
}

TraceView *MainWindow::traceView()
{
	// The trace opens below the code so the editor can follow the line while you step.
	QPointer<QTabWidget> codeGroup = m_activeGroup;
	auto *view = new TraceView(m_activeGroup);
	addTab(view, true);
	if (QTabWidget *below = splitGroup(groupOf(view), int(DropZone::Bottom)); below != groupOf(view)) {
		moveTabToGroup(view, below);
		below->setCurrentWidget(view);
	}
	connect(view, &TraceView::showLine, this, [this, view, codeGroup](const QString &path, int line) {
		if (codeGroup && codeGroup != groupOf(view)) m_activeGroup = codeGroup;
		openFile(path, line);
		view->setFocus(Qt::OtherFocusReason); // arrow keys keep stepping
	});
	return view;
}

void MainWindow::recordTrace()
{
	CodeEditorTab *code = currentCodeTab();
	if (!code || QFileInfo(code->filePath()).suffix().toLower() != QLatin1String("py")) {
		notify(tr("Open the Python file to record first."), Toast::Warning);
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
	traceView()->record(python, env, code->filePath());
}

void MainWindow::openLoadTest()
{
	if (!existing<LoadTestView>(allTabs(), [this](EditorTab *t) { return groupOf(t); })) {
		addTab(new LoadTestView(m_activeGroup), true);
	}
}

void MainWindow::openWebScanner(int mode)
{
	if (auto *view = existing<WebSecView>(allTabs(), [this](EditorTab *t) { return groupOf(t); })) {
		view->setMode(mode);
	} else {
		addTab(new WebSecView(mode, QString(), m_activeGroup), true);
	}
}

void MainWindow::openForensics(int mode)
{
	if (auto *view = existing<ForensicView>(allTabs(), [this](EditorTab *t) { return groupOf(t); })) {
		view->setMode(mode);
	} else {
		addTab(new ForensicView(mode, m_activeGroup), true);
	}
}

void MainWindow::openTranslations()
{
	if (existing<TranslationEditor>(allTabs(), [this](EditorTab *t) { return groupOf(t); })) {
		return;
	}
	QString path;
	if (CodeEditorTab *code = currentCodeTab()) {
		const QFileInfo fi(code->filePath());
		const QString suffix = fi.suffix().toLower();
		static const QRegularExpression folder(QStringLiteral("i18n|l10n|locale|lang|translation|messages"), QRegularExpression::CaseInsensitiveOption);
		if (suffix == QLatin1String("po") || suffix == QLatin1String("ts") || suffix == QLatin1String("arb")
			|| (suffix == QLatin1String("json") && folder.match(fi.absolutePath()).hasMatch())) {
			path = fi.filePath();
		}
	}
	addTab(new TranslationEditor(m_root, path, m_activeGroup), true);
}

void MainWindow::openScheduledJobs()
{
	if (existing<CronView>(allTabs(), [this](EditorTab *t) { return groupOf(t); })) {
		return;
	}
	auto *view = new CronView(m_activeGroup);
	connect(view, &CronView::openLocation, this, [this](const QString &file, int line) { openFile(file, line); });
	addTab(view, true);
}

void MainWindow::openDependencies()
{
	if (existing<SbomView>(allTabs(), [this](EditorTab *t) { return groupOf(t); })) {
		return;
	}
	auto *view = new SbomView(m_root, m_activeGroup);
	connect(view, &SbomView::runUpdate, this, [this](const QString &command, const QString &folder) { showBottomTab(TerminalTab); m_terminal->runInNewTerminal(command, folder, tr("Update and Test")); });
	connect(view, &SbomView::openLocation, this, [this](const QString &file, int line) { openFile(file, line); });
	connect(view, &SbomView::openUrl, this, [](const QString &url) { QDesktopServices::openUrl(QUrl(url)); });
	addTab(view, true);
}

void MainWindow::toggleRecording()
{
	if (!m_recorder) {
		m_recorder = new ScreenRecorder(this);
		connect(m_recorder, &ScreenRecorder::stopped, this, [this] {
			updateDevKitIcons();
			m_recordButton->setToolTip(tr("Record the Screen as GIF or Video"));
			const QString dir = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
			const QString name = QStringLiteral("RYTE-%1.gif").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
			QString path = QFileDialog::getSaveFileName(this, tr("Save Recording"), QDir(dir).filePath(name), tr("GIF (*.gif);;MP4 video (*.mp4)"));
			if (path.isEmpty()) {
				return;
			}
			if (!path.endsWith(QLatin1String(".gif"), Qt::CaseInsensitive) && !path.endsWith(QLatin1String(".mp4"), Qt::CaseInsensitive)) {
				path += QStringLiteral(".gif");
			}
			notify(tr("Making %1…").arg(QFileInfo(path).fileName()));
			m_recorder->save(path, [this, path](bool ok, const QString &error) {
				if (ok) {
					notify(tr("Saved the recording: %1").arg(QDir::toNativeSeparators(path)), Toast::Success);
				} else {
					notify(tr("ffmpeg could not make the recording: %1").arg(error), Toast::Error);
				}
			});
		});
	}
	if (m_recorder->recording()) {
		m_recorder->stop();
		return;
	}
	QMenu menu(this);
	QAction *window = menu.addAction(tr("Record RYTE's Window"));
	QAction *editors = menu.addAction(tr("Record the Editor Area"));
	menu.addSeparator();
	menu.addAction(tr("Up to %n seconds, 10 frames a second. Click the button again to stop.", nullptr, ScreenRecorder::MaxSeconds))->setEnabled(false);
	QAction *chosen = menu.exec(m_recordButton->mapToGlobal(QPoint(0, m_recordButton->height() + 4)));
	if (!chosen || (chosen != window && chosen != editors)) {
		return;
	}
	QString error;
	if (!m_recorder->start(chosen == window ? static_cast<QWidget *>(this) : m_editorCard, 10, &error)) {
		notify(error, Toast::Error);
		return;
	}
	m_recordButton->setToolTip(tr("Stop Recording"));
	updateDevKitIcons();
}
