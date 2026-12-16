// Status bar and notifications: the notification bell (history, Do Not Disturb), progress of
// long jobs, the offline sign, the input method, file size and line count, sums of selected
// numbers, an indentation mismatch badge, hiding items by right-clicking them, shortcuts in
// the tooltips, what the problem count does when clicked, the unsaved-changes sign of the
// window, what saving shows, and a sound when a long command ends while RYTE is in the back.
#include "ui/MainWindow.h"

#include "core/InputSource.h"
#include "core/Keybindings.h"
#include "core/Settings.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "editor/EditorTab.h"
#include "lsp/LanguageServers.h"
#include "explorer/ExplorerPanel.h"
#include "theme/ThemeManager.h"
#include "ui/Backdrop.h"
#include "ui/MainWindowPanels.h"
#include "ui/SettingsPage.h"
#include "ui/Toast.h"

#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QNetworkInformation>
#include <QProgressBar>
#include <QRegularExpression>
#include <QTabBar>
#include <QTabWidget>
#include <QTextBlock>
#include <QTimer>
#include <QToolButton>

namespace {

// Status bar items that can be hidden from the status bar's context menu.
struct StatusItem
{
	const char *id;
	const char *title;
};

const StatusItem kStatusItems[] = {
	{ "branch", QT_TRANSLATE_NOOP("MainWindow", "Source Control Branch") },
	{ "problems", QT_TRANSLATE_NOOP("MainWindow", "Problems") },
	{ "cursor", QT_TRANSLATE_NOOP("MainWindow", "Cursor Position") },
	{ "selectionSum", QT_TRANSLATE_NOOP("MainWindow", "Sum of Selected Numbers") },
	{ "fileInfo", QT_TRANSLATE_NOOP("MainWindow", "File Size and Lines") },
	{ "autoClose", QT_TRANSLATE_NOOP("MainWindow", "Auto-Closing Brackets") },
	{ "indent", QT_TRANSLATE_NOOP("MainWindow", "Indentation") },
	{ "encoding", QT_TRANSLATE_NOOP("MainWindow", "Encoding") },
	{ "eol", QT_TRANSLATE_NOOP("MainWindow", "End of Line") },
	{ "language", QT_TRANSLATE_NOOP("MainWindow", "Language Mode") },
	{ "python", QT_TRANSLATE_NOOP("MainWindow", "Python Interpreter") },
	{ "lsp", QT_TRANSLATE_NOOP("MainWindow", "Language Server") },
	{ "inputMethod", QT_TRANSLATE_NOOP("MainWindow", "Input Method") },
	{ "theme", QT_TRANSLATE_NOOP("MainWindow", "Color Theme") },
	{ "notifications", QT_TRANSLATE_NOOP("MainWindow", "Notifications") },
	{ "lineBlame", QT_TRANSLATE_NOOP("MainWindow", "Blame of the Current Line") },
	{ "matches", QT_TRANSLATE_NOOP("MainWindow", "Occurrences of the Selection") },
	{ "focusTimer", QT_TRANSLATE_NOOP("MainWindow", "Focus Timer") },
};

// Numbers in a selection: 1,234.5  -12  3.0e2 (thousands separators allowed).
QList<double> numbersIn(const QString &text)
{
	static const QRegularExpression number(QStringLiteral("(?<![\\w.])[-+]?(?:\\d{1,3}(?:,\\d{3})+|\\d+)(?:\\.\\d+)?(?:[eE][-+]?\\d+)?(?![\\w.])"));
	QList<double> values;
	auto it = number.globalMatch(text);
	while (it.hasNext() && values.size() < 100000) {
		bool ok = false;
		const double v = it.next().captured(0).remove(QLatin1Char(',')).toDouble(&ok);
		if (ok) {
			values << v;
		}
	}
	return values;
}

QString formatNumber(double v)
{
	if (std::abs(v) >= 1e15 || (v != 0 && std::abs(v) < 1e-6)) {
		return QString::number(v, 'g', 10);
	}
	QString s = QLocale().toString(v, 'f', 6);
	if (s.contains(QLocale().decimalPoint())) {
		while (s.endsWith(QLatin1Char('0'))) {
			s.chop(1);
		}
		if (s.endsWith(QLocale().decimalPoint())) {
			s.chop(QLocale().decimalPoint().size());
		}
	}
	return s;
}

} // namespace

// ---------------------------------------------------------------------------
// Notifications
// ---------------------------------------------------------------------------

void MainWindow::notify(const QString &message, int kind, const QList<Toast::Action> &actions)
{
	Toast::notify(m_backdrop, message, static_cast<Toast::Kind>(kind), 3800, actions);
}

QString MainWindow::commandKeys(const QString &commandId) const
{
	for (QAction *a : std::as_const(m_commands)) {
		if (a->property("commandId").toString() == commandId) {
			const QList<QKeySequence> keys = Keybindings::effectiveKeys(a);
			return keys.isEmpty() ? QString() : Keybindings::displayText(keys.first());
		}
	}
	return QString();
}

void MainWindow::runCommandById(const QString &commandId)
{
	for (QAction *a : std::as_const(m_commands)) {
		if (a->property("commandId").toString() == commandId) {
			a->trigger();
			return;
		}
	}
}

// ---------------------------------------------------------------------------
// Building the extra items
// ---------------------------------------------------------------------------

void MainWindow::buildStatusExtras(QHBoxLayout *layout)
{
	buildExtraStatusItems(layout);
	const Theme &t = RYTE_THEME.theme();
	// Left side, after the problems: progress of long jobs and the offline sign.
	m_progressBox = new QWidget(m_statusBar);
	auto *progressLayout = new QHBoxLayout(m_progressBox);
	progressLayout->setContentsMargins(6, 0, 6, 0);
	progressLayout->setSpacing(6);
	m_progressLabel = new QLabel(m_progressBox);
	m_progressBar = new QProgressBar(m_progressBox);
	m_progressBar->setFixedSize(90, 6);
	m_progressBar->setTextVisible(false);
	progressLayout->addWidget(m_progressLabel);
	progressLayout->addWidget(m_progressBar);
	m_progressBox->hide();
	layout->insertWidget(layout->indexOf(m_backStatus) + 1, m_progressBox);

	m_offlineStatus = new QLabel(m_statusBar);
	m_offlineStatus->setPixmap(RYTE_THEME.pixmap(QStringLiteral("wifi-off"), 14, t.color("warning")));
	m_offlineStatus->setToolTip(tr("Offline: language server downloads, AI suggestions and Git push, pull and fetch won't work until the connection is back."));
	m_offlineStatus->hide();
	layout->insertWidget(layout->indexOf(m_progressBox) + 1, m_offlineStatus);

	// Right side: sum of selected numbers and file information next to the cursor position.
	m_selectionStatus = new QLabel(m_statusBar);
	m_selectionStatus->hide();
	m_selectionStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->insertWidget(layout->indexOf(m_cursorStatus) + 1, m_selectionStatus);
	m_fileInfoStatus = new QLabel(m_statusBar);
	m_fileInfoStatus->hide();
	layout->insertWidget(layout->indexOf(m_selectionStatus) + 1, m_fileInfoStatus);

	m_envStatus = new QToolButton(m_statusBar);
	m_envStatus->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_envStatus->setIconSize(QSize(14, 14));
	m_envStatus->hide();
	layout->insertWidget(layout->indexOf(m_backStatus) + 1, m_envStatus);
	connect(m_envStatus, &QToolButton::clicked, this, &MainWindow::pickEnvProfile);

	m_imeStatus = new QToolButton(m_statusBar);
	m_imeStatus->hide();
	layout->insertWidget(layout->indexOf(m_themeStatus), m_imeStatus);
	connect(m_imeStatus, &QToolButton::clicked, this, [this] {
		InputSource::toggle(this);
		QTimer::singleShot(150, this, &MainWindow::updateInputMethodStatus);
	});
	m_imeTimer.setInterval(800);
	connect(&m_imeTimer, &QTimer::timeout, this, &MainWindow::updateInputMethodStatus);
	m_imeTimer.start();

	m_bellStatus = new QToolButton(m_statusBar);
	m_bellStatus->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_bellStatus->setIconSize(QSize(14, 14));
	layout->addWidget(m_bellStatus);
	connect(m_bellStatus, &QToolButton::clicked, this, [this] {
		Toast::showCenter(m_bellStatus, [this] { openSettingsAt(QStringLiteral("notifications.")); });
	});
	auto &center = Toast::Center::instance();
	connect(&center, &Toast::Center::changed, this, &MainWindow::updateBell);
	connect(&center, &Toast::Center::released, this, [this](int count) {
		notify(tr("%n notification(s) arrived while notifications were paused.", nullptr, count), Toast::Info,
			{ { tr("Show"), [this] { Toast::showCenter(m_bellStatus); } } });
	});

	// Offline sign from the system's network information (where Qt has a backend).
	if (QNetworkInformation::loadBackendByFeatures(QNetworkInformation::Feature::Reachability)) {
		if (QNetworkInformation *info = QNetworkInformation::instance()) {
			const auto update = [this, info] {
				const bool offline = info->reachability() == QNetworkInformation::Reachability::Disconnected;
				m_offlineStatus->setVisible(offline && Settings::boolValue("workbench.statusBar.showOffline"));
			};
			connect(info, &QNetworkInformation::reachabilityChanged, this, update);
			update();
		}
	}

	// Right-click: hide this item, or bring back hidden ones.
	m_statusBar->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_statusBar, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		showStatusBarMenu(m_statusBar->childAt(pos), m_statusBar->mapToGlobal(pos));
	});
	const QHash<QString, QWidget *> items = statusItems();
	for (auto it = items.constBegin(); it != items.constEnd(); ++it) {
		it.value()->setProperty("ryteStatusItem", it.key());
	}

	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key.startsWith(QLatin1String("workbench.statusBar.")) || key.startsWith(QLatin1String("notifications.")) || key == QLatin1String("problems.statusBarClick")) {
			updateStatus();
			updateBell();
		}
	});
	connect(Keybindings::notifier(), &Keybindings::Notifier::changed, this, &MainWindow::updateStatusTooltips);
	// Language servers being installed.
	auto &servers = LanguageServers::instance();
	connect(&servers, &LanguageServers::statusChanged, this, [this](const QString &serverId, const QString &status) {
		const QString id = QStringLiteral("lsp:") + serverId;
		if (status == QLatin1String("installing")) {
			beginProgress(id, tr("Installing %1…").arg(serverId));
		} else {
			endProgress(id);
		}
	});
	connect(&servers, &LanguageServers::downloadProgress, this, [this](qint64 received, qint64 total) {
		for (auto it = m_progress.begin(); it != m_progress.end(); ++it) {
			if (it.key().startsWith(QLatin1String("lsp:"))) {
				it.value().second = total > 0 ? int(received * 100 / total) : -1;
			}
		}
		refreshProgress();
	});
	updateBell();
	QTimer::singleShot(0, this, &MainWindow::updateStatusTooltips);
}

QHash<QString, QWidget *> MainWindow::statusItems() const
{
	return {
		{ QStringLiteral("branch"), m_branchStatus },
		{ QStringLiteral("problems"), m_problemStatus },
		{ QStringLiteral("cursor"), m_cursorStatus },
		{ QStringLiteral("selectionSum"), m_selectionStatus },
		{ QStringLiteral("fileInfo"), m_fileInfoStatus },
		{ QStringLiteral("autoClose"), m_autoCloseStatus },
		{ QStringLiteral("indent"), m_indentStatus },
		{ QStringLiteral("encoding"), m_encodingStatus },
		{ QStringLiteral("eol"), m_eolStatus },
		{ QStringLiteral("language"), m_languageStatus },
		{ QStringLiteral("python"), m_pythonStatus },
		{ QStringLiteral("lsp"), m_lspStatus },
		{ QStringLiteral("inputMethod"), m_imeStatus },
		{ QStringLiteral("theme"), m_themeStatus },
		{ QStringLiteral("notifications"), m_bellStatus },
		{ QStringLiteral("lineBlame"), m_blameStatus },
		{ QStringLiteral("matches"), m_matchStatus },
		{ QStringLiteral("focusTimer"), m_timerStatus },
	};
}

void MainWindow::showStatusBarMenu(QWidget *child, const QPoint &globalPos)
{
	QString clicked;
	for (QWidget *w = child; w && w != m_statusBar; w = w->parentWidget()) {
		if (w->property("ryteStatusItem").isValid()) {
			clicked = w->property("ryteStatusItem").toString();
			break;
		}
	}
	QStringList hidden = Settings::listValue("workbench.statusBar.hiddenItems");
	QMenu menu(this);
	if (!clicked.isEmpty()) {
		for (const StatusItem &item : kStatusItems) {
			if (clicked == QLatin1String(item.id)) {
				menu.addAction(tr("Hide '%1'").arg(tr(item.title)), this, [clicked] {
					QStringList list = Settings::listValue("workbench.statusBar.hiddenItems");
					list << clicked;
					Settings::setValue(QStringLiteral("workbench.statusBar.hiddenItems"), list);
				});
				menu.addSeparator();
			}
		}
	}
	for (const StatusItem &item : kStatusItems) {
		const QString id = QString::fromLatin1(item.id);
		QAction *a = menu.addAction(tr(item.title));
		a->setCheckable(true);
		a->setChecked(!hidden.contains(id));
		connect(a, &QAction::toggled, this, [id](bool on) {
			QStringList list = Settings::listValue("workbench.statusBar.hiddenItems");
			list.removeAll(id);
			if (!on) {
				list << id;
			}
			Settings::setValue(QStringLiteral("workbench.statusBar.hiddenItems"), list);
		});
	}
	if (!hidden.isEmpty()) {
		menu.addSeparator();
		menu.addAction(tr("Show All Items"), this, [] { Settings::reset(QStringLiteral("workbench.statusBar.hiddenItems")); });
	}
	menu.exec(globalPos);
}

// Called at the end of updateStatus(): items that depend on the file, then the hidden ones.
void MainWindow::updateStatusExtras()
{
	if (!m_fileInfoStatus) {
		return;
	}
	auto *code = currentCodeTab();
	// File size and line count.
	if (code && Settings::boolValue("workbench.statusBar.showFileSize")) {
		const QFileInfo info(code->filePath());
		QString text = tr("%n line(s)", nullptr, code->editor()->blockCount());
		if (info.exists()) {
			text = QLocale().formattedDataSize(info.size(), 1) + QStringLiteral(" · ") + text;
		}
		m_fileInfoStatus->setText(text);
		m_fileInfoStatus->setToolTip(info.exists() ? tr("Size on disk (as last saved) and number of lines") : tr("Number of lines (not saved yet)"));
		m_fileInfoStatus->show();
	} else {
		m_fileInfoStatus->hide();
	}
	// Indentation that doesn't match the file.
	if (code && m_indentStatus->isVisible()) {
		const QString mismatch = indentationMismatch(code);
		const Theme &t = RYTE_THEME.theme();
		m_indentStatus->setStyleSheet(mismatch.isEmpty() ? QString() : QStringLiteral("color: %1;").arg(t.color("warning").name()));
		m_indentStatus->setToolTip(mismatch.isEmpty() ? tr("Select Indentation") : mismatch + QLatin1Char('\n') + tr("Click to change or convert the indentation."));
		m_indentStatus->setIcon(mismatch.isEmpty() ? QIcon() : RYTE_THEME.icon(QStringLiteral("warning"), t.color("warning")));
	}
	updateInputMethodStatus();
	updateBell();
	m_macroStatus->setVisible(CodeEditor::isRecordingMacro());
	extrasCursorMoved(code);
	const QStringList hidden = Settings::listValue("workbench.statusBar.hiddenItems");
	const QHash<QString, QWidget *> items = statusItems();
	for (const QString &id : hidden) {
		if (QWidget *w = items.value(id)) {
			w->hide();
		}
	}
}

// What the file's lines use against what new lines get ("" when they agree).
QString MainWindow::indentationMismatch(CodeEditorTab *code) const
{
	if (!Settings::boolValue("workbench.statusBar.warnIndentationMismatch")) {
		return QString();
	}
	const EditorOptions &opt = code->editor()->options();
	int tabs = 0;
	int spaces = 0;
	int n = 0;
	for (QTextBlock b = code->editor()->document()->begin(); b.isValid() && n < 3000; b = b.next(), ++n) {
		const QString text = b.text();
		if (text.startsWith(QLatin1Char('\t'))) {
			++tabs;
		} else if (text.startsWith(QStringLiteral("  ")) && !text.trimmed().startsWith(QLatin1Char('*'))) {
			++spaces;
		}
	}
	if (tabs + spaces < 4) {
		return QString();
	}
	if (opt.insertSpaces && tabs > spaces * 3) {
		return tr("This file is indented with tabs, but new lines get spaces.");
	}
	if (!opt.insertSpaces && spaces > tabs * 3) {
		return tr("This file is indented with spaces, but new lines get tabs.");
	}
	return QString();
}

void MainWindow::updateSelectionStatus(CodeEditorTab *code)
{
	if (!m_selectionStatus) {
		return;
	}
	const QString selected = code ? code->editor()->textCursor().selectedText() : QString();
	if (selected.size() < 3 || selected.size() > 200000 || !Settings::boolValue("workbench.statusBar.showSelectionSum")
		|| Settings::listValue("workbench.statusBar.hiddenItems").contains(QStringLiteral("selectionSum"))) {
		m_selectionStatus->hide();
		return;
	}
	const QList<double> values = numbersIn(selected);
	if (values.size() < 2) {
		m_selectionStatus->hide();
		return;
	}
	double sum = 0;
	double low = values.first();
	double high = values.first();
	for (double v : values) {
		sum += v;
		low = qMin(low, v);
		high = qMax(high, v);
	}
	m_selectionStatus->setText(tr("Sum %1  Avg %2").arg(formatNumber(sum), formatNumber(sum / values.size())));
	m_selectionStatus->setToolTip(tr("%n number(s) selected", nullptr, int(values.size())) + QLatin1Char('\n')
		+ tr("Sum: %1\nAverage: %2\nMin: %3\nMax: %4").arg(formatNumber(sum), formatNumber(sum / values.size()), formatNumber(low), formatNumber(high)));
	m_selectionStatus->show();
}

void MainWindow::updateInputMethodStatus()
{
	if (!m_imeStatus) {
		return;
	}
	const QString mode = Settings::stringValue("workbench.statusBar.showInputMethod");
	if (mode == QLatin1String("off") || !isActiveWindow() || Settings::listValue("workbench.statusBar.hiddenItems").contains(QStringLiteral("inputMethod"))) {
		if (mode == QLatin1String("off")) {
			m_imeStatus->hide();
		}
		return;
	}
	const QString label = InputSource::currentLabel(this);
	if (label.isEmpty()) {
		m_imeStatus->hide();
		return;
	}
	// "auto": shown once a non-Latin input method has been used (Korean users), never for English-only typing.
	if (label != QLatin1String("A")) {
		m_seenNonLatinInput = true;
	}
	m_imeStatus->setVisible(mode == QLatin1String("on") || m_seenNonLatinInput);
	if (m_imeStatus->text() != label) {
		m_imeStatus->setText(label);
		m_imeStatus->setToolTip(label == QLatin1String("A") ? tr("Input method: English (click to switch back)")
															 : tr("Input method: %1 (click to switch to English)").arg(label));
	}
}

void MainWindow::updateBell()
{
	if (!m_bellStatus) {
		return;
	}
	const auto &center = Toast::Center::instance();
	const Theme &t = RYTE_THEME.theme();
	const bool dnd = center.doNotDisturb();
	m_bellStatus->setIcon(RYTE_THEME.icon(dnd ? QStringLiteral("bell-off") : QStringLiteral("bell"), center.unread() ? t.color("accent") : t.color("statusBarText")));
	m_bellStatus->setText(center.unread() ? QString::number(center.unread()) : QString());
	QString tip = dnd ? tr("Notifications (Do Not Disturb)") : tr("Notifications");
	if (center.unread()) {
		tip += QLatin1Char('\n') + tr("%n new", nullptr, center.unread());
	}
	m_bellStatus->setToolTip(tip);
	m_bellStatus->setVisible(Settings::boolValue("workbench.statusBar.showNotifications")
		&& !Settings::listValue("workbench.statusBar.hiddenItems").contains(QStringLiteral("notifications")));
}

// Every item's tooltip names the shortcut of what clicking it does.
void MainWindow::updateStatusTooltips()
{
	const auto tip = [this](QWidget *w, const QString &text, const QString &commandId) {
		if (!w) {
			return;
		}
		const QString keys = commandId.isEmpty() ? QString() : commandKeys(commandId);
		w->setToolTip(keys.isEmpty() ? text : QStringLiteral("%1 (%2)").arg(text, keys));
	};
	tip(m_branchStatus, tr("Switch branch — right-click for changed files"), QStringLiteral("Git: Checkout to…"));
	tip(m_problemStatus, Settings::stringValue("problems.statusBarClick") == QLatin1String("next") ? tr("Go to the next problem") : tr("Show the Problems panel"),
		Settings::stringValue("problems.statusBarClick") == QLatin1String("next") ? QStringLiteral("Next Problem") : QStringLiteral("Problems"));
	tip(m_cursorStatus, tr("Go to Line"), QStringLiteral("Go to Line…"));
	tip(m_languageStatus, tr("Select Language Mode"), QStringLiteral("Change Language Mode…"));
	tip(m_themeStatus, tr("Select Color Theme"), QStringLiteral("Color Theme…"));
	tip(m_encodingStatus, tr("Select Encoding"), QString());
	tip(m_eolStatus, tr("Select End of Line Sequence"), QString());
	tip(m_pythonStatus, tr("Select Python Interpreter"), QStringLiteral("Python: Select Interpreter"));
	tip(m_backStatus, tr("Back to where you were before going to the definition"), QStringLiteral("Go Back"));
}

// ---------------------------------------------------------------------------
// Progress of long jobs (language server downloads, clone, Git push / pull …)
// ---------------------------------------------------------------------------

void MainWindow::beginProgress(const QString &id, const QString &text)
{
	m_progress.insert(id, qMakePair(text, -1));
	refreshProgress();
}

void MainWindow::setProgress(const QString &id, int percent, const QString &text)
{
	if (!m_progress.contains(id)) {
		m_progress.insert(id, qMakePair(text, percent));
	}
	auto &entry = m_progress[id];
	entry.second = percent;
	if (!text.isEmpty()) {
		entry.first = text;
	}
	refreshProgress();
}

void MainWindow::endProgress(const QString &id)
{
	m_progress.remove(id);
	refreshProgress();
}

void MainWindow::refreshProgress()
{
	if (!m_progressBox) {
		return;
	}
	if (m_progress.isEmpty() || !Settings::boolValue("workbench.statusBar.showProgress")) {
		m_progressBox->hide();
		return;
	}
	const auto first = m_progress.constBegin();
	QString text = first.value().first;
	if (m_progress.size() > 1) {
		text += QStringLiteral(" (+%1)").arg(m_progress.size() - 1);
	}
	m_progressLabel->setText(text);
	const int percent = first.value().second;
	m_progressBar->setRange(0, percent < 0 ? 0 : 100); // 0..0 is the busy animation
	if (percent >= 0) {
		m_progressBar->setValue(percent);
	}
	QStringList lines;
	for (auto it = m_progress.constBegin(); it != m_progress.constEnd(); ++it) {
		lines << (it.value().second >= 0 ? QStringLiteral("%1 — %2%").arg(it.value().first).arg(it.value().second) : it.value().first);
	}
	m_progressBox->setToolTip(lines.join(QLatin1Char('\n')));
	m_progressBox->show();
}

// ---------------------------------------------------------------------------
// Problems, saving, the window's unsaved sign, finished commands
// ---------------------------------------------------------------------------

void MainWindow::problemStatusClicked()
{
	if (Settings::stringValue("problems.statusBarClick") == QLatin1String("next")) {
		auto *tab = currentCodeTab();
		if (tab && !tab->editor()->diagnostics().isEmpty()) {
			runCommandById(QStringLiteral("Next Problem"));
			return;
		}
	}
	showBottomTab(ProblemsTab);
}

void MainWindow::saveFeedback(EditorTab *tab)
{
	const QString mode = Settings::stringValue("files.saveFeedback");
	if (mode == QLatin1String("sound")) {
		QApplication::beep();
		return;
	}
	if (mode != QLatin1String("flash")) {
		return;
	}
	QTabWidget *group = groupOf(tab);
	if (!group) {
		return;
	}
	const int index = group->indexOf(tab);
	const Theme &t = RYTE_THEME.theme();
	group->tabBar()->setTabTextColor(index, t.color("success"));
	group->setTabIcon(index, RYTE_THEME.icon(QStringLiteral("check"), t.color("success")));
	QPointer<EditorTab> guard(tab);
	QPointer<QTabWidget> g(group);
	QTimer::singleShot(650, this, [guard, g] {
		if (!guard || !g) {
			return;
		}
		const int i = g->indexOf(guard);
		if (i >= 0) {
			g->tabBar()->setTabTextColor(i, QColor());
			g->setTabIcon(i, RYTE_THEME.icon(guard->iconName()));
		}
	});
}

// Unsaved files: the dot in the macOS close button, "*" in the title elsewhere (and the taskbar).
void MainWindow::updateDirtyIndicator()
{
	bool dirty = false;
	if (Settings::boolValue("window.showUnsavedInTitle")) {
		for (EditorTab *tab : allTabs()) {
			if (tab->isModified()) {
				dirty = true;
				break;
			}
		}
	}
	if (!windowTitle().contains(QLatin1String("[*]"))) {
		setWindowTitle(windowTitle() + QStringLiteral("[*]"));
	}
	setWindowModified(dirty);
}

// A long build, test or command that ends while RYTE isn't the active window: a sound and the
// dock / taskbar asks for attention.
void MainWindow::commandEndedInBackground(const QString &command, int exitCode, qint64 ms)
{
	const int threshold = Settings::intValue("terminal.integrated.notifyAfterSeconds");
	if (threshold <= 0 || ms < threshold * 1000 || isActiveWindow()) {
		return;
	}
	if (Settings::boolValue("terminal.integrated.soundWhenDone")) {
		QApplication::beep();
	}
	QApplication::alert(this);
	notify(exitCode == 0 ? tr("Finished: %1 (%2 s)").arg(command.left(80)).arg(ms / 1000)
						 : tr("Failed with code %1: %2").arg(exitCode).arg(command.left(80)),
		exitCode == 0 ? Toast::Success : Toast::Error, { { tr("Show Terminal"), [this] { showBottomTab(TerminalTab); } } });
}

void MainWindow::openSettingsAt(const QString &search)
{
	openSettings();
	if (auto *page = qobject_cast<SettingsPage *>(currentTab())) {
		page->search(search);
	}
}

// ---------------------------------------------------------------------------
// Undo instead of "Are you sure?"
// ---------------------------------------------------------------------------

void MainWindow::wireUndoToasts()
{
	connect(m_explorer, &ExplorerPanel::movedToTrash, this, [this](const QStringList &originals, const QStringList &inTrash) {
		const QString what = originals.size() == 1 ? QFileInfo(originals.first()).fileName() : tr("%n item(s)", nullptr, int(originals.size()));
		notify(tr("Moved %1 to the trash").arg(what), Toast::Info, { { tr("Undo"), [this, originals, inTrash] {
			int restored = 0;
			for (int i = 0; i < originals.size() && i < inTrash.size(); ++i) {
				if (!inTrash.at(i).isEmpty() && !QFileInfo::exists(originals.at(i)) && QFile::rename(inTrash.at(i), originals.at(i))) {
					++restored;
				}
			}
			if (restored < originals.size()) {
				notify(tr("Some items could not be put back; they are still in the trash."), Toast::Warning);
			}
		} } });
	});
}

void MainWindow::announceClosedTabs(const QStringList &paths)
{
	QStringList files;
	for (const QString &p : paths) {
		if (!p.isEmpty()) {
			files << p;
		}
	}
	if (files.size() < 2) {
		return;
	}
	notify(tr("Closed %n editor(s)", nullptr, int(files.size())), Toast::Info, { { tr("Reopen"), [this, files] {
		for (const QString &f : files) {
			if (QFileInfo::exists(f)) {
				openFile(f);
			}
		}
	} } });
}
