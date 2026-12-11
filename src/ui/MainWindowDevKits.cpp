// The title strip tools next to Development Tools: API workbench, code map, load test,
// translations, scheduled jobs, dependencies and screen recording.
#include "ui/MainWindow.h"

#include "codemap/CodeMapView.h"
#include "cron/CronView.h"
#include "editor/CodeEditorTab.h"
#include "http/ApiView.h"
#include "loadtest/LoadTestView.h"
#include "media/ScreenRecorder.h"
#include "sbom/SbomView.h"
#include "theme/ThemeManager.h"
#include "ui/Backdrop.h"
#include "translate/TranslationEditor.h"
#include "ui/Toast.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMenu>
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
	addCommand(tools, QT_TR_NOOP("API: Open API Workbench"), QKeySequence(), [this] { openApiWorkbench(); }, QStringLiteral("api"));
	addCommand(tools, QT_TR_NOOP("Code Map: Open Code Map"), QKeySequence(), [this] { openCodeMap(); }, QStringLiteral("codemap"));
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

void MainWindow::openLoadTest()
{
	if (!existing<LoadTestView>(allTabs(), [this](EditorTab *t) { return groupOf(t); })) {
		addTab(new LoadTestView(m_activeGroup), true);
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
