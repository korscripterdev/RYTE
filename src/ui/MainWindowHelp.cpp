// Settings, first steps and help: where a setting shows, Undo after a change, recently changed
// settings, changing a setting from the command palette, a short tour of a new version, help
// for a menu item with Shift+click, notes the first time a feature is used, VS Code shortcuts
// that differ, Check Settings, resetting parts of the configuration, settings backups, setup
// suggestions for a project, installing its language servers, and a problem report.
#include "ui/MainWindow.h"

#include "core/Env.h"
#include "core/I18n.h"
#include "core/Keybindings.h"
#include "core/Settings.h"
#include "core/Updates.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "editor/Languages.h"
#include "lsp/LanguageServers.h"
#include "python/PythonEnv.h"
#include "theme/ThemeManager.h"
#include "ui/ActivityBar.h"
#include "ui/Animations.h"
#include "ui/Backdrop.h"
#include "ui/CommandPalette.h"
#include "ui/HelpPage.h"
#include "ui/MainWindowPanels.h"
#include "ui/SettingsPage.h"
#include "ui/Toast.h"
#include "ui/WelcomePage.h"
#include "ui/MenuGrouping.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QStackedWidget>
#include <QSysInfo>
#include <QMessageBox>
#include <QPointer>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace {

// A bool / number / option value from what was typed ("on", "끄기", "2", "relative" …).
bool parseSettingValue(const Settings::Definition &def, const QString &text, QVariant *value, QString *shown)
{
	const QString t = text.trimmed();
	const QString lower = t.toLower();
	if (def.type == QLatin1String("bool")) {
		static const QStringList on = { QStringLiteral("on"), QStringLiteral("true"), QStringLiteral("yes"), QStringLiteral("1"), QStringLiteral("켜기"),
			QStringLiteral("켬"), QStringLiteral("예"), QStringLiteral("사용") };
		static const QStringList off = { QStringLiteral("off"), QStringLiteral("false"), QStringLiteral("no"), QStringLiteral("0"), QStringLiteral("끄기"),
			QStringLiteral("끔"), QStringLiteral("아니오"), QStringLiteral("사용 안 함") };
		if (on.contains(lower)) {
			*value = true;
		} else if (off.contains(lower)) {
			*value = false;
		} else if (t.isEmpty()) {
			*value = !Settings::value(def.key).toBool(); // no value: toggle
		} else {
			return false;
		}
		*shown = value->toBool() ? MainWindow::tr("on") : MainWindow::tr("off");
		return true;
	}
	if (def.type == QLatin1String("int") || def.type == QLatin1String("double")) {
		bool ok = false;
		const double v = t.toDouble(&ok);
		if (!ok) {
			return false;
		}
		const double bounded = def.maximum > def.minimum ? qBound(def.minimum, v, def.maximum) : v;
		*value = def.type == QLatin1String("int") ? QVariant(int(bounded)) : QVariant(bounded);
		*shown = value->toString();
		return true;
	}
	if (def.type == QLatin1String("enum")) {
		int best = 0;
		for (const Settings::Option &o : def.options) {
			const int score = qMax(CommandPalette::fuzzyScore(t, o.value), CommandPalette::fuzzyScore(t, Settings::displayOption(o)));
			if (score > best) {
				best = score;
				*value = o.value;
				*shown = Settings::displayOption(o);
			}
		}
		return best > 0;
	}
	if (def.type == QLatin1String("list")) {
		QStringList items;
		for (const QString &part : t.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
			items << part.trimmed();
		}
		*value = items;
		*shown = items.join(QStringLiteral(", "));
		return true;
	}
	if (def.type == QLatin1String("string") || def.type == QLatin1String("font") || def.type == QLatin1String("color")) {
		*value = t;
		*shown = t.isEmpty() ? MainWindow::tr("(empty)") : t;
		return true;
	}
	return false;
}

// VS Code's default keys (Windows / Linux) for commands RYTE has under the same name.
struct VsCodeKey
{
	const char *key;
	const char *command;
};

const VsCodeKey kVsCodeKeys[] = {
	{ "Ctrl+Shift+P", "Command Palette…" }, { "Ctrl+P", "Go to File…" }, { "Ctrl+G", "Go to Line…" }, { "Ctrl+Shift+O", "Go to Symbol in Editor…" },
	{ "Ctrl+T", "Go to Symbol in Workspace…" }, { "Ctrl+,", "Settings" }, { "Ctrl+K, Ctrl+S", "Keyboard Shortcuts" }, { "Ctrl+B", "Toggle Primary Side Bar" },
	{ "Ctrl+J", "Toggle Panel" }, { "Ctrl+`", "Toggle Terminal" }, { "Ctrl+Shift+`", "New Terminal" }, { "Ctrl+\\", "Split Editor" },
	{ "Ctrl+Shift+E", "Explorer" }, { "Ctrl+Shift+F", "Search" }, { "Ctrl+Shift+G", "Source Control" }, { "Ctrl+Shift+D", "Run and Debug View" },
	{ "Ctrl+Shift+X", "Extensions" }, { "Ctrl+Shift+M", "Problems" }, { "Ctrl+Shift+U", "Output" }, { "Ctrl+Shift+Y", "Debug Console" },
	{ "Ctrl+K, Z", "Zen Mode" }, { "Ctrl+K, M", "Change Language Mode…" }, { "Ctrl+K, Ctrl+T", "Color Theme…" }, { "Ctrl+Shift+K", "Delete Line" },
	{ "Alt+Up", "Move Line Up" }, { "Alt+Down", "Move Line Down" }, { "Shift+Alt+Up", "Copy Line Up" }, { "Shift+Alt+Down", "Copy Line Down" },
	{ "Ctrl+/", "Toggle Line Comment" }, { "Shift+Alt+A", "Toggle Block Comment" }, { "Shift+Alt+F", "Format Document" }, { "Alt+Z", "Toggle Word Wrap" },
	{ "F12", "Go to Definition" }, { "Shift+F12", "Go to References" }, { "F2", "Rename Symbol" }, { "Ctrl+.", "Quick Fix" },
	{ "Ctrl+Shift+[", "Fold" }, { "Ctrl+Shift+]", "Unfold" }, { "Ctrl+K, Ctrl+0", "Fold All" }, { "Ctrl+K, Ctrl+J", "Unfold All" },
	{ "Ctrl+Tab", "Next Editor" }, { "Ctrl+Shift+Tab", "Previous Editor" }, { "Ctrl+Shift+T", "Reopen Closed Editor" }, { "Ctrl+K, W", "Close All Editors" },
	{ "Ctrl+Shift+F5", "Restart Debugging" }, { "F5", "Start Debugging / Continue" }, { "Ctrl+F5", "Run Without Debugging" }, { "Shift+F5", "Stop" },
	{ "F9", "Toggle Breakpoint" }, { "Ctrl+Shift+B", "Build Project" }, { "Ctrl+Shift+V", "Open Preview (Markdown / HTML)" }, { "Ctrl+K, V", "Open Preview to the Side" },
	{ "Alt+Left", "Go Back" }, { "Alt+Right", "Go Forward" }, { "Ctrl+Shift+\\", "Go to Bracket" }, { "Ctrl+L", "Expand Line Selection" },
};

} // namespace

void MainWindow::wireHelpFeatures()
{
	// Remember recently changed settings for the chips at the top of Settings.
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [](const QString &key) {
		static const QStringList internal = { QStringLiteral("workbench.statusBar.hiddenItems"), QStringLiteral("notifications.doNotDisturb") };
		if (key.isEmpty() || !Settings::definition(key) || internal.contains(key)) {
			return;
		}
		QSettings s;
		QStringList recent = s.value(QStringLiteral("settings/recent")).toStringList();
		recent.removeAll(key);
		recent.prepend(key);
		while (recent.size() > 10) {
			recent.removeLast();
		}
		s.setValue(QStringLiteral("settings/recent"), recent);
	});
	// "set tab size 2" / "설정 탭 크기 2" in the command palette.
	m_palette->addPrefixProvider({ QStringLiteral("set "), QStringLiteral("설정 "), tr("set") + QLatin1Char(' ') }, [this](const QString &rest) { return settingItems(rest); });
	// Shift+click on a menu item opens its help.
	for (QMenu *menu : menuBar()->findChildren<QMenu *>()) {
		menu->installEventFilter(this);
	}
	installVsCodeKeyHints();
	QTimer::singleShot(1200, this, &MainWindow::showVersionTour);
	QTimer::singleShot(8000, this, [this] { checkForUpdates(true); });
}

void MainWindow::checkForUpdates(bool automatic)
{
	QSettings s;
	if (automatic) {
		// Not in tests, and at most once a day.
		const QDateTime last = s.value(QStringLiteral("update/lastCheck")).toDateTime();
		if (!Settings::boolValue("update.checkOnStartup") || qEnvironmentVariableIsSet("RYTE_TEST_SCRIPT")
			|| (last.isValid() && last.secsTo(QDateTime::currentDateTime()) < 24 * 3600)) {
			return;
		}
	}
	s.setValue(QStringLiteral("update/lastCheck"), QDateTime::currentDateTime());
	if (!m_updates) {
		m_updates = new Updates::Checker(this);
	}
	if (!automatic) {
		notify(tr("Checking for updates…"));
	}
	QPointer<MainWindow> self(this);
	m_updates->latest([self, automatic](const Updates::Release &release, const QString &error, bool notFound) {
		if (!self) {
			return;
		}
		const QString current = QStringLiteral(RYTE_VERSION);
		if (!error.isEmpty() || notFound) {
			if (!automatic) {
				self->notify(notFound ? tr("No RYTE release is published at github.com/%1 yet").arg(Updates::repository())
									  : tr("Could not check for updates: %1").arg(error),
					notFound ? Toast::Info : Toast::Warning);
			}
			return;
		}
		const bool newer = Updates::compareVersions(release.version, current) > 0;
		const QString skipped = QSettings().value(QStringLiteral("update/skipped")).toString();
		if (!newer || (automatic && skipped == release.version)) {
			if (!automatic) {
				self->notify(tr("RYTE %1 is the latest version").arg(current), Toast::Success);
			}
			return;
		}
		const QString download = release.downloadUrl;
		const QString page = release.pageUrl;
		const QString version = release.version;
		if (automatic) {
			self->notify(tr("RYTE %1 is available (you have %2)").arg(version, current), Toast::Info,
				{ Toast::Action { tr("Download"), [download] { QDesktopServices::openUrl(QUrl(download)); } },
					Toast::Action { tr("What's New"), [page] { QDesktopServices::openUrl(QUrl(page)); } },
					Toast::Action { tr("Skip This Version"), [version] { QSettings().setValue(QStringLiteral("update/skipped"), version); } } });
			return;
		}
		QMessageBox box(self);
		box.setWindowTitle(tr("Update Available"));
		box.setText(tr("RYTE %1 is available (you have %2).").arg(version, current));
		box.setTextFormat(Qt::PlainText);
		box.setInformativeText(release.notes.left(1500).trimmed());
		QPushButton *get = box.addButton(tr("Download"), QMessageBox::AcceptRole);
		QPushButton *skip = box.addButton(tr("Skip This Version"), QMessageBox::DestructiveRole);
		box.addButton(tr("Later"), QMessageBox::RejectRole);
		box.setDefaultButton(get);
		box.exec();
		if (box.clickedButton() == static_cast<QAbstractButton *>(get)) {
			QDesktopServices::openUrl(QUrl(download));
		} else if (box.clickedButton() == static_cast<QAbstractButton *>(skip)) {
			QSettings().setValue(QStringLiteral("update/skipped"), version);
		}
	});
}

// Palette items for "set <setting> <value>": the best matching settings with the value read for each.
QList<PaletteItem> MainWindow::settingItems(const QString &rest)
{
	QList<PaletteItem> items;
	const QString query = rest.trimmed();
	if (query.isEmpty()) {
		items << PaletteItem { tr("Type a setting and a value, e.g. \"tab size 2\" or \"minimap off\""), QString(), QStringLiteral("settings"), [this] { openSettings(); } };
		return items;
	}
	// The value is the last word (or nothing, for a toggle).
	QString name = query;
	QString valueText;
	const qsizetype space = query.lastIndexOf(QLatin1Char(' '));
	struct Scored
	{
		int score;
		const Settings::Definition *def;
		QString value;
	};
	QList<Scored> scored;
	for (const Settings::Definition &def : Settings::definitions()) {
		const QString title = Settings::displayTitle(def);
		for (int split = 0; split < 2; ++split) {
			const QString n = split == 0 || space < 0 ? query : query.left(space);
			const QString v = split == 0 || space < 0 ? QString() : query.mid(space + 1);
			const int score = qMax(qMax(CommandPalette::fuzzyScore(n, title), CommandPalette::fuzzyScore(n, def.key)), CommandPalette::fuzzyScore(n, def.title));
			if (score <= 0) {
				continue;
			}
			QVariant value;
			QString shown;
			if (!parseSettingValue(def, v, &value, &shown) || (v.isEmpty() && def.type != QLatin1String("bool"))) {
				if (split == 1 || def.type == QLatin1String("bool")) {
					continue;
				}
				scored << Scored { score - 30, &def, QString() }; // no value yet: open it in Settings
				continue;
			}
			scored << Scored { score + (split == 1 ? 10 : 0), &def, v };
		}
	}
	std::stable_sort(scored.begin(), scored.end(), [](const Scored &a, const Scored &b) { return a.score > b.score; });
	QSet<QString> seen;
	for (const Scored &s : std::as_const(scored)) {
		if (items.size() >= 12 || seen.contains(s.def->key)) {
			continue;
		}
		seen.insert(s.def->key);
		const Settings::Definition def = *s.def;
		QVariant value;
		QString shown;
		const QString title = Settings::displayTitle(def);
		if (parseSettingValue(def, s.value, &value, &shown) && (!s.value.isEmpty() || def.type == QLatin1String("bool"))) {
			const QString current = Settings::value(def.key).toString();
			items << PaletteItem { tr("%1 → %2").arg(title, shown), tr("now: %1").arg(current.isEmpty() ? tr("(empty)") : current), QStringLiteral("settings"),
				[this, def, value, title, shown] {
					const bool wasSet = Settings::isModified(def.key);
					const QVariant before = Settings::value(def.key);
					Settings::setValue(def.key, value);
					offerSettingUndo(def.key, before, wasSet, QString());
					Q_UNUSED(title);
					Q_UNUSED(shown);
				} };
		} else {
			items << PaletteItem { title, tr("open in Settings") + QStringLiteral("  ·  ") + def.key, QStringLiteral("settings"), [this, key = def.key] { openSettingsAt(key); } };
		}
	}
	if (items.isEmpty()) {
		items << PaletteItem { tr("No setting matches \"%1\"").arg(query), tr("search in Settings"), QStringLiteral("search"), [this, query] { openSettingsAt(query); } };
	}
	Q_UNUSED(name);
	Q_UNUSED(valueText);
	return items;
}

// What "?" lists in the command palette and Quick Open.
QList<PaletteItem> MainWindow::paletteHelpItems()
{
	return {
		{ tr("> Commands"), tr("everything RYTE can do (Ctrl+Shift+P)"), QStringLiteral("search"), [this] { commandPalette(); } },
		{ tr("file name"), tr("open a file; file:12 goes to line 12, file@name to a symbol (Ctrl+P)"), QStringLiteral("file-code"), [this] { quickOpen(); } },
		{ tr(": Go to Line"), tr("type : and a line number (Ctrl+G)"), QStringLiteral("chevron-right"), [this] { goToLine(); } },
		{ tr("@ Go to Symbol in Editor"), tr("functions and classes of this file; @: groups them by kind (Ctrl+Shift+O)"), QStringLiteral("list-tree"), [this] { goToSymbol(); } },
		{ tr("# Go to Symbol in Workspace"), tr("symbols of every file, from the language server (Ctrl+T)"), QStringLiteral("list-tree"), [this] { workspaceSymbols(); } },
		{ tr("set  Change a Setting"), tr("in the command palette: set tab size 2, set minimap off (also 설정 …)"), QStringLiteral("settings"), [this] {
			m_palette->setPrefixesNext(true);
			commandPalette();
		} },
		{ tr("ㅍㅇㅇㄱ  Korean Initials"), tr("initial consonants find commands: ㅍㅇㅇㄱ → 파일 열기"), QStringLiteral("search"), [this] { commandPalette(); } },
	};
}

// ---------------------------------------------------------------------------
// Settings: where used, Undo
// ---------------------------------------------------------------------------

void MainWindow::wireSettingsPage(SettingsPage *page)
{
	connect(page, &SettingsPage::whereUsedRequested, this, &MainWindow::showWhereSettingIsUsed);
	connect(page, &SettingsPage::settingCommitted, this, &MainWindow::offerSettingUndo);
}

void MainWindow::offerSettingUndo(const QString &key, const QVariant &before, bool wasSet, const QString &languageId)
{
	if (!Settings::boolValue("workbench.settings.undoNotification")) {
		return;
	}
	const Settings::Definition *def = Settings::definition(key);
	const QString title = def ? Settings::displayTitle(*def) : key;
	auto *toast = Toast::notify(m_backdrop, tr("Changed: %1").arg(title), Toast::Info, 5000, { { tr("Undo"), [key, before, wasSet, languageId] {
		if (wasSet) {
			Settings::setValue(key, before, languageId);
		} else {
			Settings::reset(key, languageId);
		}
	} } });
	Q_UNUSED(toast);
}

void MainWindow::showWhereSettingIsUsed(const QString &key)
{
	QWidget *target = m_editorCard;
	QString note;
	const auto starts = [&key](const char *prefix) { return key.startsWith(QLatin1String(prefix)); };
	if (starts("terminal.") || starts("run.")) {
		setPanelVisible(true);
		showBottomTab(TerminalTab);
		target = m_bottomCard;
	} else if (starts("problems.statusBarClick") || starts("workbench.statusBar.")) {
		target = m_statusBar;
	} else if (starts("problems.")) {
		setPanelVisible(true);
		showBottomTab(ProblemsTab);
		target = m_bottomCard;
	} else if (starts("explorer.") || starts("files.exclude")) {
		showSidePanel(ExplorerPanelIndex);
		target = m_sideCard;
	} else if (starts("search.")) {
		showSidePanel(SearchPanelIndex);
		target = m_sideCard;
	} else if (starts("git.")) {
		showSidePanel(GitPanelIndex);
		target = m_sideCard;
	} else if (starts("debug.")) {
		showSidePanel(DebugPanelIndex);
		target = m_sideCard;
	} else if (starts("workbench.activityBar")) {
		target = m_activityBar;
	} else if (starts("workbench.commandPalette") || starts("window.")) {
		target = m_titleStrip ? m_titleStrip : static_cast<QWidget *>(m_commandCenter);
	} else if (starts("notifications.")) {
		target = nullptr;
		notify(tr("Notifications appear here, and in the bell of the status bar."), Toast::Info);
	} else if (starts("workbench.editor.") || starts("workbench.tabs")) {
		target = m_editorCard;
		note = tr("Editor tabs");
	} else if (starts("workbench.sideBar") || starts("workbench.secondary")) {
		target = m_sideCard;
	}
	// Editor settings show on the editor next to Settings (or the Settings page itself).
	if (target) {
		flashWidget(target);
	}
	Q_UNUSED(note);
}

// A frame in the accent color around a part of the window, fading after a moment.
void MainWindow::flashWidget(QWidget *target)
{
	if (!target || !target->isVisible()) {
		return;
	}
	auto *frame = new QFrame(m_backdrop);
	frame->setAttribute(Qt::WA_TransparentForMouseEvents);
	const QColor accent = RYTE_THEME.theme().color("accent");
	frame->setStyleSheet(QStringLiteral("QFrame { border: 3px solid %1; border-radius: 8px; background: rgba(%2, %3, %4, 30); }")
							 .arg(accent.name())
							 .arg(accent.red())
							 .arg(accent.green())
							 .arg(accent.blue()));
	const QPoint topLeft = target->mapTo(m_backdrop, QPoint(0, 0));
	frame->setGeometry(QRect(topLeft, target->size()).adjusted(-2, -2, 2, 2));
	frame->show();
	frame->raise();
	QTimer::singleShot(1400, frame, [frame] { Anim::fadeOut(frame, 400, [frame] { frame->deleteLater(); }); });
}

// ---------------------------------------------------------------------------
// First steps: a tour of a new version, notes on first use, Shift+click help
// ---------------------------------------------------------------------------

void MainWindow::noteCommandUsed(const QString &commandId)
{
	QSettings s;
	QStringList used = s.value(QStringLiteral("commands/used")).toStringList();
	const bool first = !used.contains(commandId);
	if (first) {
		used << commandId;
		s.setValue(QStringLiteral("commands/used"), used);
	}
	if (!first || !Settings::boolValue("workbench.tips.firstUse")) {
		return;
	}
	// A word on what just happened, the first time.
	static const QHash<QString, const char *> notes = {
		{ QStringLiteral("Split Editor"), QT_TR_NOOP("Split: the same file in two editors. Drag a tab to an edge to split with another file; double-click the border to even the sizes.") },
		{ QStringLiteral("New Scratch Tab…"), QT_TR_NOOP("Scratch tabs are kept as you type, even after a restart, without saving a file. Open them again with Open Scratch Tab….") },
		{ QStringLiteral("Zen Mode"), QT_TR_NOOP("Zen Mode: only the editor. Press Ctrl+K Z again (or Escape twice) to come back. Notifications wait in the bell meanwhile.") },
		{ QStringLiteral("Toggle Column Selection Mode"), QT_TR_NOOP("Column selection: drag to select a rectangle; typing goes to every line.") },
		{ QStringLiteral("Recent Locations"), QT_TR_NOOP("Hold Ctrl and press Tab again to move down the list; let go to jump there.") },
		{ QStringLiteral("Flip Editor Layout"), QT_TR_NOOP("Flip again to go back. Shift+Alt+0 does it from the keyboard.") },
		{ QStringLiteral("Run Current File with Options…"), QT_TR_NOOP("These options are remembered for this file and used every time it runs.") },
		{ QStringLiteral("Undo History…"), QT_TR_NOOP("Picking a moment undoes everything after it; it can be redone the same way.") },
	};
	const auto it = notes.constFind(commandId);
	if (it != notes.constEnd()) {
		QTimer::singleShot(250, this, [this, text = QString(tr(it.value()))] { notify(text, Toast::Info); });
	}
}

void MainWindow::showVersionTour()
{
	const QString version = QStringLiteral(RYTE_VERSION).section(QLatin1Char('.'), 0, 1);
	QSettings s;
	const QString seen = s.value(QStringLiteral("tour/version")).toString();
	s.setValue(QStringLiteral("tour/version"), version);
	// Not on the very first start (the welcome page is enough), and only once per version.
	if (seen.isEmpty() || seen == version || !Settings::boolValue("workbench.tips.versionTour")) {
		return;
	}
	struct Card
	{
		QString title;
		QString text;
	};
	const QList<Card> cards = {
		{ tr("Debugging"), tr("Right-click the breakpoint margin for conditional breakpoints, hit counts and logpoints, which print a message instead of stopping. While paused, local values appear after the lines that use them. Run > Debug: Select and Start Debugging… starts a configuration from .vscode/launch.json, running its preLaunchTask first.") },
		{ tr("Security"), tr("API keys, tokens and passwords written into code are marked and shown as dots, and a commit that contains one asks first. Tools > Security moves a secret to .env, scans the folder or the Git history, checks dependencies against OSV.dev, and runs Semgrep; built-in rules flag SQL built from strings, eval, shell=True and the like.") },
		{ tr("GitHub, Extensions and Speed"), tr("Git > GitHub lists the pull requests and issues of the origin repository and checks a pull request out. Extensions can now bring TextMate grammars and file icon themes. Large and minified files open several times faster, and Help > Check for Updates looks for a newer release.") },
		{ tr("Data, Bytes and Databases"), tr("Open as Table shows CSV / TSV as a sortable, filterable table that edits the file; Open as Tree shows JSON with paths, search and value editing. Binary files open in a hex editor with a value inspector, and .db / .sqlite files open as tables you can browse, filter, edit and query.") },
		{ tr("HTTP, Git Graph and Rebase"), tr("Write requests in a .http file and send them with ▶ or Ctrl+Alt+Enter; variables, .env and curl import / export work. Git: Show Graph draws branches with a details pane and actions on each commit, and Interactive Rebase reorders, rewords, squashes and drops commits without a text editor.") },
		{ tr("Scripts, Tests and Sessions"), tr("The SCRIPTS section lists npm, make, just, task, cargo and more; double-click to run. The Testing panel finds pytest, Go, Rust, Jest / Vitest and CTest tests, runs all or only failed ones and shows the output. Save the open tabs as a named session, and tabs follow the Git branch you switch to.") },
		{ tr("Terminal and Run"), tr("Each command gets a dot in the margin (copy its output, run it again) and how long it took. Servers that start are announced with an Open button. Run Again (Ctrl+Shift+F5) repeats the last run, and ▾ next to ▶ lists recent runs and tasks. Run Current File with Options remembers arguments, an input file and expected output.") },
		{ tr("Git"), tr("↑ in the commit box brings back earlier messages; a list of files appears when nothing is staged. Push shows the commits first, a pull tells what came in, and switching branches with changes offers to stash them. Click the colored bar in the gutter to revert one change.") },
		{ tr("Notifications and Status Bar"), tr("Notifications can carry buttons (Undo, Open …), repeat as ×2, and are kept in the bell. Right-click the status bar to hide items. Selected numbers show their sum, and the input method (한/A) is shown.") },
		{ tr("Korean and Settings"), tr("Ctrl+→ stops before particles (파일|을), dkssud converts to 안녕, and the palette understands keys typed in the wrong layout. In the command palette, \"set tab size 2\" changes a setting; Settings shows where a setting is used and offers Undo.") },
		{ tr("Editing and Moving"), tr("Ctrl+Alt+' cycles quotes, Ctrl+Alt+T toggles true/false, == / != and more, Ctrl+Alt+I selects inside brackets, and Surround With… wraps lines in if / try. Ctrl+Alt+R records a macro, Ctrl+Alt+P plays it. Ctrl+Alt+← / → move by word parts, Ctrl+K Ctrl+1 … 5 fold by level, Alt+O switches header and source.") },
		{ tr("Files, Git and Panels"), tr("Ctrl+F finds in the terminal. The status bar shows who changed the line and how often the selection appears. Stage only the selected lines, compare with a branch, copy code as an image, keep the window on top, maximize the panel, calculate with = in the palette, and start a focus timer.") },
	};
	QDialog dialog(this);
	dialog.setWindowTitle(tr("What's New in RYTE %1").arg(QStringLiteral(RYTE_VERSION)));
	dialog.setMinimumWidth(520);
	auto *layout = new QVBoxLayout(&dialog);
	layout->setContentsMargins(24, 22, 24, 16);
	auto *stack = new QStackedWidget(&dialog);
	for (const Card &c : cards) {
		auto *page = new QWidget(stack);
		auto *v = new QVBoxLayout(page);
		v->setContentsMargins(0, 0, 0, 0);
		auto *title = new QLabel(c.title, page);
		title->setObjectName(QStringLiteral("Heading"));
		auto *text = new QLabel(c.text, page);
		text->setWordWrap(true);
		v->addWidget(title);
		v->addWidget(text);
		v->addStretch();
		stack->addWidget(page);
	}
	layout->addWidget(stack, 1);
	auto *buttons = new QHBoxLayout;
	auto *count = new QLabel(&dialog);
	count->setObjectName(QStringLiteral("Muted"));
	auto *skip = new QPushButton(tr("Skip"), &dialog);
	auto *more = new QPushButton(tr("Read More in Help"), &dialog);
	auto *next = new QPushButton(tr("Next"), &dialog);
	next->setObjectName(QStringLiteral("Primary"));
	next->setDefault(true);
	buttons->addWidget(count);
	buttons->addStretch();
	buttons->addWidget(skip);
	buttons->addWidget(more);
	buttons->addWidget(next);
	layout->addLayout(buttons);
	const auto update = [stack, count, next] {
		count->setText(QStringLiteral("%1 / %2").arg(stack->currentIndex() + 1).arg(stack->count()));
		next->setText(stack->currentIndex() + 1 < stack->count() ? MainWindow::tr("Next") : MainWindow::tr("Done"));
	};
	update();
	connect(skip, &QPushButton::clicked, &dialog, &QDialog::reject);
	connect(more, &QPushButton::clicked, &dialog, [this, &dialog] {
		dialog.accept();
		openWhatsNew();
	});
	connect(next, &QPushButton::clicked, &dialog, [stack, &dialog, update] {
		if (stack->currentIndex() + 1 < stack->count()) {
			stack->setCurrentIndex(stack->currentIndex() + 1);
			update();
		} else {
			dialog.accept();
		}
	});
	dialog.exec();
}

void MainWindow::openWhatsNew()
{
	openHelp(tr("What's New"));
}

// Shift+click on a menu item: its help instead of running it.
bool MainWindow::menuHelpClick(QMenu *menu, QEvent *event)
{
	if (event->type() != QEvent::MouseButtonRelease) {
		return false;
	}
	auto *mouse = static_cast<QMouseEvent *>(event);
	if (!(mouse->modifiers() & Qt::ShiftModifier) || mouse->button() != Qt::LeftButton) {
		return false;
	}
	QAction *action = menu->actionAt(mouse->position().toPoint());
	if (!action || action->menu() || action->property("commandId").toString().isEmpty()) {
		return false;
	}
	QString text = MenuGrouping::title(action).section(QLatin1Char('\t'), 0, 0);
	text.remove(QLatin1Char('&'));
	// Close the whole menu chain, then open the help on that command.
	for (QWidget *w = menu; w; w = qobject_cast<QMenu *>(w->parentWidget())) {
		w->close();
	}
	menuBar()->setActiveAction(nullptr);
	QTimer::singleShot(0, this, [this, text] {
		openHelp();
		for (EditorTab *tab : allTabs()) {
			if (auto *help = qobject_cast<HelpPage *>(tab)) {
				help->findText(text);
				break;
			}
		}
	});
	return true;
}

// VS Code keys that run something else (or nothing) in RYTE: pressing one says where it went.
void MainWindow::installVsCodeKeyHints()
{
	if (!Settings::boolValue("workbench.keyboard.vsCodeHints")) {
		return;
	}
	QSet<QString> taken;
	for (QAction *a : std::as_const(m_commands)) {
		for (const QKeySequence &k : Keybindings::effectiveKeys(a)) {
			taken.insert(k.toString(QKeySequence::PortableText));
		}
		for (const QKeySequence &k : a->property("editorKeys").value<QList<QKeySequence>>()) {
			taken.insert(k.toString(QKeySequence::PortableText));
		}
	}
	for (const VsCodeKey &entry : kVsCodeKeys) {
		const QKeySequence vsKey(QString::fromLatin1(entry.key));
		if (taken.contains(vsKey.toString(QKeySequence::PortableText))) {
			continue;
		}
		const QString command = QString::fromUtf8(entry.command);
		QAction *target = nullptr;
		for (QAction *a : std::as_const(m_commands)) {
			if (a->property("commandId").toString() == command) {
				target = a;
				break;
			}
		}
		if (!target) {
			continue;
		}
		auto *shortcut = new QShortcut(vsKey, this);
		shortcut->setContext(Qt::ApplicationShortcut);
		QPointer<QAction> action(target);
		connect(shortcut, &QShortcut::activated, this, [this, action, vsKey] {
			if (!action) {
				return;
			}
			const QList<QKeySequence> keys = Keybindings::effectiveKeys(action);
			const QString name = MenuGrouping::title(action).section(QLatin1Char('\t'), 0, 0).remove(QLatin1Char('&'));
			notify(keys.isEmpty() ? tr("%1 is \"%2\" in VS Code; in RYTE it has no key yet.").arg(Keybindings::displayText(vsKey), name)
								  : tr("%1 is \"%2\" in VS Code; in RYTE it is %3.").arg(Keybindings::displayText(vsKey), name, Keybindings::displayText(keys.first())),
				Toast::Info, { { tr("Run It"), [action] { if (action) action->trigger(); } }, { tr("Use This Key"), [action, vsKey] {
					if (action) {
						QList<QKeySequence> keys = Keybindings::effectiveKeys(action);
						keys << vsKey;
						Keybindings::setKeys(action->property("commandId").toString(), keys);
					}
				} } });
		});
	}
}

void MainWindow::showVsCodeKeyDifferences()
{
	QString text = tr("# VS Code shortcuts in RYTE") + QStringLiteral("\n\n");
	text += QStringLiteral("| VS Code | %1 | RYTE |\n| --- | --- | --- |\n").arg(tr("Command"));
	int differences = 0;
	for (const VsCodeKey &entry : kVsCodeKeys) {
		const QString command = QString::fromUtf8(entry.command);
		for (QAction *a : std::as_const(m_commands)) {
			if (a->property("commandId").toString() != command) {
				continue;
			}
			QList<QKeySequence> keys = Keybindings::effectiveKeys(a);
			keys += a->property("editorKeys").value<QList<QKeySequence>>();
			const QKeySequence vsKey(QString::fromLatin1(entry.key));
			if (keys.contains(vsKey)) {
				break;
			}
			++differences;
			QStringList shown;
			for (const QKeySequence &k : keys) {
				shown << Keybindings::displayText(k);
			}
			const QString name = MenuGrouping::title(a).section(QLatin1Char('\t'), 0, 0).remove(QLatin1Char('&'));
			text += QStringLiteral("| %1 | %2 | %3 |\n").arg(Keybindings::displayText(vsKey), name, shown.isEmpty() ? tr("(no key)") : shown.join(QStringLiteral(", ")));
			break;
		}
	}
	if (differences == 0) {
		text += QStringLiteral("| | %1 | |\n").arg(tr("Every listed VS Code shortcut works the same in RYTE."));
	}
	auto *tab = new CodeEditorTab(tr("VS Code Shortcuts"), text, QStringLiteral("markdown"), m_activeGroup);
	wireCodeTab(tab);
	addTab(tab);
}

void MainWindow::showShortcutCheatSheet()
{
	QMap<QString, QStringList> byKey;    // application shortcut -> commands sharing it (for conflicts)
	QMap<QString, QString> cheatSheet;   // command name -> shortcut(s), sorted by name
	for (QAction *a : std::as_const(m_commands)) {
		if (a->property("commandId").toString().isEmpty())
			continue;
		const QString name = MenuGrouping::title(a).section(QLatin1Char('\t'), 0, 0).remove(QLatin1Char('&'));
		const QList<QKeySequence> appKeys = Keybindings::effectiveKeys(a);
		for (const QKeySequence &k : appKeys)
			byKey[Keybindings::displayText(k)] << name;
		QList<QKeySequence> all = appKeys;
		all += a->property("editorKeys").value<QList<QKeySequence>>();
		if (all.isEmpty())
			continue;
		QStringList shown;
		for (const QKeySequence &k : all)
			shown << Keybindings::displayText(k);
		cheatSheet.insert(name, shown.join(QStringLiteral(", ")));
	}

	QString text = tr("# Keyboard shortcuts") + QStringLiteral("\n\n");
	int conflicts = 0;
	QString conflictRows;
	for (auto it = byKey.cbegin(); it != byKey.cend(); ++it) {
		if (it.value().size() < 2)
			continue;
		++conflicts;
		conflictRows += QStringLiteral("| `%1` | %2 |\n").arg(it.key(), it.value().join(QStringLiteral(", ")));
	}
	if (conflicts > 0) {
		text += QStringLiteral("## ⚠ %1\n\n").arg(tr("Conflicts (%1)").arg(conflicts));
		text += tr("These shortcuts trigger more than one command:") + QStringLiteral("\n\n");
		text += QStringLiteral("| %1 | %2 |\n| --- | --- |\n").arg(tr("Shortcut"), tr("Commands")) + conflictRows + QStringLiteral("\n");
	} else {
		text += QStringLiteral("## ✓ %1\n\n").arg(tr("No shortcut conflicts."));
	}

	text += QStringLiteral("## %1\n\n").arg(tr("All shortcuts (%1)").arg(cheatSheet.size()));
	text += QStringLiteral("| %1 | %2 |\n| --- | --- |\n").arg(tr("Command"), tr("Shortcut"));
	for (auto it = cheatSheet.cbegin(); it != cheatSheet.cend(); ++it)
		text += QStringLiteral("| %1 | `%2` |\n").arg(it.key(), it.value());

	auto *tab = new CodeEditorTab(tr("Keyboard Shortcuts"), text, QStringLiteral("markdown"), m_activeGroup);
	wireCodeTab(tab);
	addTab(tab);
}

// ---------------------------------------------------------------------------
// Check Settings, reset, backups
// ---------------------------------------------------------------------------

void MainWindow::checkSettings()
{
	QStringList problems;
	QStringList notes;
	// settings.json itself.
	QFile f(Settings::filePath());
	QJsonObject values;
	if (f.open(QIODevice::ReadOnly)) {
		const QByteArray data = f.readAll();
		QJsonParseError error;
		const QJsonDocument doc = QJsonDocument::fromJson(data, &error);
		if (error.error != QJsonParseError::NoError) {
			const int line = int(data.left(error.offset).count('\n')) + 1;
			problems << tr("settings.json is not valid JSON at line %1: %2. RYTE ignores the file until it is fixed.").arg(line).arg(error.errorString());
		} else {
			values = doc.object();
		}
	}
	for (auto it = values.constBegin(); it != values.constEnd(); ++it) {
		const QString key = it.key();
		if (key.startsWith(QLatin1Char('['))) {
			continue; // language blocks
		}
		const Settings::Definition *def = Settings::definition(key);
		if (!def) {
			notes << tr("“%1” is not a RYTE setting (a typo, or one of an extension that isn't installed).").arg(key);
			continue;
		}
		const QJsonValue v = it.value();
		if (def->type == QLatin1String("bool") && !v.isBool()) {
			problems << tr("“%1” should be true or false.").arg(key);
		} else if ((def->type == QLatin1String("int") || def->type == QLatin1String("double")) && !v.isDouble()) {
			problems << tr("“%1” should be a number.").arg(key);
		} else if ((def->type == QLatin1String("int") || def->type == QLatin1String("double")) && def->maximum > def->minimum
			&& (v.toDouble() < def->minimum || v.toDouble() > def->maximum)) {
			problems << tr("“%1” is %2; allowed is %3 to %4.").arg(key).arg(v.toDouble()).arg(def->minimum).arg(def->maximum);
		} else if (def->type == QLatin1String("enum")) {
			bool known = false;
			QStringList allowed;
			for (const Settings::Option &o : def->options) {
				known |= o.value == v.toString();
				allowed << o.value;
			}
			if (!known) {
				problems << tr("“%1” is “%2”; it can be: %3.").arg(key, v.toString(), allowed.join(QStringLiteral(", ")));
			}
		}
	}
	// Fonts that are not installed.
	const QStringList families = QFontDatabase::families();
	for (const Settings::Definition &def : Settings::definitions()) {
		if (def.type != QLatin1String("font")) {
			continue;
		}
		const QString family = Settings::value(def.key).toString().trimmed();
		if (!family.isEmpty() && !families.contains(family, Qt::CaseInsensitive)) {
			problems << tr("The font “%1” (%2) is not installed; RYTE uses a fallback.").arg(family, def.key);
		}
	}
	// One key, several commands.
	QHash<QString, QStringList> byKey;
	for (QAction *a : std::as_const(m_commands)) {
		for (const QKeySequence &k : Keybindings::effectiveKeys(a)) {
			byKey[Keybindings::displayText(k)] << MenuGrouping::title(a).section(QLatin1Char('\t'), 0, 0).remove(QLatin1Char('&'));
		}
	}
	for (auto it = byKey.constBegin(); it != byKey.constEnd(); ++it) {
		if (it.value().size() > 1) {
			problems << tr("%1 is bound to %2 commands: %3.").arg(it.key()).arg(it.value().size()).arg(it.value().join(QStringLiteral(", ")));
		}
	}
	// keybindings.json.
	QFile kf(Keybindings::filePath());
	if (kf.open(QIODevice::ReadOnly)) {
		QJsonParseError error;
		QJsonDocument::fromJson(kf.readAll(), &error);
		if (error.error != QJsonParseError::NoError) {
			problems << tr("keybindings.json is not valid JSON: %1.").arg(error.errorString());
		}
	}
	QString report = tr("# Settings Check") + QStringLiteral("\n\n");
	report += QStringLiteral("- settings.json: `%1`\n- keybindings.json: `%2`\n\n").arg(QDir::toNativeSeparators(Settings::filePath()), QDir::toNativeSeparators(Keybindings::filePath()));
	if (problems.isEmpty() && notes.isEmpty()) {
		report += tr("Everything looks fine: the files are valid, the fonts are installed and no key runs two commands.") + QLatin1Char('\n');
	}
	if (!problems.isEmpty()) {
		report += QStringLiteral("## ") + tr("Problems") + QStringLiteral("\n\n");
		for (const QString &p : std::as_const(problems)) {
			report += QStringLiteral("- ") + p + QLatin1Char('\n');
		}
		report += QLatin1Char('\n');
	}
	if (!notes.isEmpty()) {
		report += QStringLiteral("## ") + tr("Notes") + QStringLiteral("\n\n");
		for (const QString &n : std::as_const(notes)) {
			report += QStringLiteral("- ") + n + QLatin1Char('\n');
		}
	}
	auto *tab = new CodeEditorTab(tr("Settings Check"), report, QStringLiteral("markdown"), m_activeGroup);
	wireCodeTab(tab);
	addTab(tab);
	notify(problems.isEmpty() ? tr("Settings check: no problems") : tr("Settings check: %n problem(s)", nullptr, int(problems.size())),
		problems.isEmpty() ? Toast::Success : Toast::Warning);
}

void MainWindow::resetConfigurationDialog()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Reset to Defaults"));
	auto *layout = new QVBoxLayout(&dialog);
	layout->setContentsMargins(22, 20, 22, 16);
	auto *text = new QLabel(tr("Choose what goes back to the defaults. A copy of each file is kept first."), &dialog);
	text->setWordWrap(true);
	layout->addWidget(text);
	auto *settings = new QCheckBox(tr("Settings (settings.json)"), &dialog);
	auto *keys = new QCheckBox(tr("Keyboard shortcuts (keybindings.json)"), &dialog);
	auto *layoutBox = new QCheckBox(tr("Window layout (side bar, panel, sizes, editor groups)"), &dialog);
	auto *other = new QCheckBox(tr("Everything else (recent files, hidden notifications, remembered choices)"), &dialog);
	for (QCheckBox *c : { settings, keys, layoutBox, other }) {
		layout->addWidget(c);
	}
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
	QPushButton *reset = buttons->addButton(tr("Reset"), QDialogButtonBox::DestructiveRole);
	reset->setEnabled(false);
	for (QCheckBox *c : { settings, keys, layoutBox, other }) {
		connect(c, &QCheckBox::toggled, &dialog, [=] { reset->setEnabled(settings->isChecked() || keys->isChecked() || layoutBox->isChecked() || other->isChecked()); });
	}
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	connect(reset, &QPushButton::clicked, &dialog, &QDialog::accept);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
	const auto backupAndWrite = [&stamp](const QString &path, const QByteArray &empty) {
		if (QFile::exists(path)) {
			QFile::copy(path, path + QStringLiteral(".before-reset-") + stamp);
		}
		QFile f(path);
		if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
			f.write(empty);
		}
	};
	if (settings->isChecked()) {
		backupAndWrite(Settings::filePath(), "{\n}\n");
		Settings::reloadFromDisk();
	}
	if (keys->isChecked()) {
		backupAndWrite(Keybindings::filePath(), "[\n]\n");
		Keybindings::load();
	}
	QSettings s;
	if (layoutBox->isChecked()) {
		s.remove(QStringLiteral("layout"));
		s.remove(QStringLiteral("session/editorLayout"));
		s.remove(QStringLiteral("popups"));
	}
	if (other->isChecked()) {
		for (const QString &group : { QStringLiteral("recentFolders"), QStringLiteral("recentFiles"), QStringLiteral("notifications"), QStringLiteral("commands"),
				 QStringLiteral("settings"), QStringLiteral("keybindings"), QStringLiteral("tour"), QStringLiteral("runFile"), QStringLiteral("git") }) {
			s.remove(group);
		}
	}
	notify(tr("Reset. Restart RYTE to see the default layout."), Toast::Success, { { tr("Restart"), [this] {
		const QString program = QCoreApplication::applicationFilePath();
		if (close()) {
			QProcess::startDetached(program, {});
		}
	} } });
}

void MainWindow::restoreSettingsBackup()
{
	const QDir dir(Settings::backupFolder());
	QStringList files = dir.entryList({ QStringLiteral("settings-*.json") }, QDir::Files, QDir::Name | QDir::Reversed);
	if (files.isEmpty()) {
		notify(tr("No settings backups yet. RYTE keeps one each time settings.json changes."), Toast::Info);
		return;
	}
	QList<PaletteItem> items;
	for (const QString &name : files) {
		const QString path = dir.filePath(name);
		const QDateTime when = QDateTime::fromString(name.mid(9, 15), QStringLiteral("yyyyMMdd-HHmmss"));
		QFile f(path);
		int count = 0;
		if (f.open(QIODevice::ReadOnly)) {
			count = int(QJsonDocument::fromJson(f.readAll()).object().size());
		}
		items << PaletteItem { QLocale().toString(when, QLocale::LongFormat), tr("%n setting(s) changed from the defaults", nullptr, count), QStringLiteral("undo"), [this, path] {
			QFile::copy(Settings::filePath(), Settings::filePath() + QStringLiteral(".before-restore"));
			QFile::remove(Settings::filePath());
			if (QFile::copy(path, Settings::filePath())) {
				Settings::reloadFromDisk();
				notify(tr("Restored the settings from the backup."), Toast::Success);
			}
		} };
	}
	items << PaletteItem { tr("Open the Backup Folder"), QDir::toNativeSeparators(dir.absolutePath()), QStringLiteral("folder-open"), [dir] {
		QDesktopServices::openUrl(QUrl::fromLocalFile(dir.absolutePath()));
	} };
	m_palette->open(items, tr("Restore settings.json as it was at…"));
}

// ---------------------------------------------------------------------------
// Project setup and language servers
// ---------------------------------------------------------------------------

void MainWindow::suggestProjectSetup()
{
	if (m_root.isEmpty() || !Settings::boolValue("workbench.suggestProjectSetup")) {
		return;
	}
	QSettings s;
	const QString key = QStringLiteral("projectSetup/") + QString::fromLatin1(QCryptographicHash::hash(m_root.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
	if (s.value(key).toBool()) {
		return;
	}
	const QDir root(m_root);
	const bool python = root.exists(QStringLiteral("pyproject.toml")) || root.exists(QStringLiteral("requirements.txt")) || root.exists(QStringLiteral("setup.py"))
		|| root.exists(QStringLiteral("Pipfile")) || !root.entryList({ QStringLiteral("*.py") }, QDir::Files).isEmpty();
	if (!python) {
		return;
	}
	s.setValue(key, true);
	const QString interpreter = PythonEnv::interpreter(m_root);
	const bool venv = QFileInfo::exists(QFileInfo(QFileInfo(interpreter).absolutePath()).absolutePath() + QStringLiteral("/pyvenv.cfg"));
	QList<Toast::Action> actions;
	if (!venv) {
		actions << Toast::Action { tr("Create .venv"), [this] { createPythonEnvironment(); } };
	}
	actions << Toast::Action { tr("Select Interpreter"), [this] { pythonInterpreterPicker(); } };
	if (root.exists(QStringLiteral("requirements.txt"))) {
		actions << Toast::Action { tr("Install requirements.txt"), [this] {
			runInTerminal(QStringLiteral("python -m pip install -r requirements.txt"), m_root);
		} };
	}
	const QString server = LanguageServers::serverForLanguage(QStringLiteral("python"));
	if (!server.isEmpty() && LanguageServers::instance().statusFor(server) == QLatin1String("not-installed")) {
		actions << Toast::Action { tr("Install Python Language Server"), [server] { LanguageServers::instance().install(server); } };
	}
	notify(venv ? tr("Python project: using %1. Change the interpreter or set up the project here.").arg(PythonEnv::label(interpreter))
				: tr("This looks like a Python project without a virtual environment. Set it up?"),
		Toast::Info, actions);
}

void MainWindow::installLanguageServersForFolder()
{
	if (m_root.isEmpty()) {
		notify(tr("Open a folder first"), Toast::Info);
		return;
	}
	// Languages used in the folder (a quick scan), and their servers that are missing.
	QHash<QString, int> files;
	QDirIterator it(m_root, QDir::Files, QDirIterator::Subdirectories);
	int scanned = 0;
	static const QStringList skip = { QStringLiteral("/.git/"), QStringLiteral("/node_modules/"), QStringLiteral("/.venv/"), QStringLiteral("/build/"), QStringLiteral("/dist/") };
	while (it.hasNext() && scanned < 6000) {
		const QString path = it.next();
		bool skipped = false;
		for (const QString &s : skip) {
			skipped |= path.contains(s);
		}
		if (skipped) {
			continue;
		}
		++scanned;
		const QString server = LanguageServers::serverForLanguage(Languages::forFile(path).id);
		if (!server.isEmpty()) {
			++files[server];
		}
	}
	QStringList missing;
	for (auto i = files.constBegin(); i != files.constEnd(); ++i) {
		const QString status = LanguageServers::instance().statusFor(i.key());
		if (status == QLatin1String("not-installed") || status == QLatin1String("install-failed")) {
			missing << i.key();
		}
	}
	if (missing.isEmpty()) {
		notify(files.isEmpty() ? tr("No language this folder uses has a language server in RYTE.") : tr("The language servers this folder needs are installed."), Toast::Success);
		return;
	}
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Install Language Servers"));
	auto *layout = new QVBoxLayout(&dialog);
	layout->addWidget(new QLabel(tr("This folder uses languages whose servers are not installed yet:"), &dialog));
	auto *list = new QListWidget(&dialog);
	QHash<QString, QString> names;
	for (const ServerSpec &spec : LanguageServers::specs()) {
		names.insert(spec.id, spec.requirement.isEmpty() ? spec.name : QStringLiteral("%1 (%2)").arg(spec.name, spec.requirement));
	}
	for (const QString &id : std::as_const(missing)) {
		auto *item = new QListWidgetItem(tr("%1 — %n file(s)", nullptr, files.value(id)).arg(names.value(id, id)), list);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		item->setCheckState(Qt::Checked);
		item->setData(Qt::UserRole, id);
	}
	layout->addWidget(list);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
	buttons->addButton(tr("Install"), QDialogButtonBox::AcceptRole)->setDefault(true);
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	for (int i = 0; i < list->count(); ++i) {
		if (list->item(i)->checkState() == Qt::Checked) {
			LanguageServers::instance().install(list->item(i)->data(Qt::UserRole).toString());
		}
	}
}

// ---------------------------------------------------------------------------
// Report a problem
// ---------------------------------------------------------------------------

void MainWindow::reportProblem()
{
	QString report;
	report += QStringLiteral("RYTE %1 (Qt %2)\n").arg(QStringLiteral(RYTE_VERSION), QString::fromLatin1(qVersion()));
	report += QStringLiteral("%1 · %2 %3 · %4\n").arg(QSysInfo::prettyProductName(), QSysInfo::kernelType(), QSysInfo::kernelVersion(), QSysInfo::currentCpuArchitecture());
	report += QStringLiteral("UI: %1 · Theme: %2\n").arg(I18n::effectiveLanguage(), RYTE_THEME.theme().name);
	if (auto *code = currentCodeTab()) {
		report += QStringLiteral("Editor: %1\n").arg(code->editor()->language().name);
	}
	report += QStringLiteral("\n## What happened\n\n(describe what you did, what you expected and what happened instead)\n\n");
	if (m_output) {
		const QStringList lines = m_output->toPlainText().split(QLatin1Char('\n'));
		report += QStringLiteral("## Recent log\n\n```\n%1\n```\n").arg(lines.mid(qMax(0, int(lines.size()) - 40)).join(QLatin1Char('\n')));
	}
	// Personal paths and the account name stay out of the report.
	const QString home = QDir::homePath();
	report.replace(home, QStringLiteral("~"));
	report.replace(QDir::toNativeSeparators(home), QStringLiteral("~"));
	const QString user = qEnvironmentVariable(Env::isWindows() ? "USERNAME" : "USER");
	if (user.size() >= 3) {
		report.replace(user, QStringLiteral("<user>"));
	}
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Report a Problem"));
	dialog.resize(640, 480);
	auto *layout = new QVBoxLayout(&dialog);
	auto *text = new QLabel(tr("Check the report (your home folder and account name are hidden), then copy it into an issue or an email."), &dialog);
	text->setWordWrap(true);
	layout->addWidget(text);
	auto *edit = new QPlainTextEdit(report, &dialog);
	edit->setFont(RYTE_THEME.editorFont());
	layout->addWidget(edit, 1);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
	QPushButton *copy = buttons->addButton(tr("Copy"), QDialogButtonBox::ActionRole);
	copy->setObjectName(QStringLiteral("Primary"));
	QPushButton *save = buttons->addButton(tr("Save as File…"), QDialogButtonBox::ActionRole);
	const QString issueUrl = Settings::stringValue("workbench.issueReportUrl");
	QPushButton *open = issueUrl.isEmpty() ? nullptr : buttons->addButton(tr("Open Issue Page"), QDialogButtonBox::ActionRole);
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	connect(copy, &QPushButton::clicked, &dialog, [edit, copy] {
		QApplication::clipboard()->setText(edit->toPlainText());
		copy->setText(MainWindow::tr("Copied"));
	});
	connect(save, &QPushButton::clicked, &dialog, [this, edit] {
		const QString path = QFileDialog::getSaveFileName(this, tr("Save Report"), QDir::homePath() + QStringLiteral("/ryte-report.md"));
		QFile f(path);
		if (!path.isEmpty() && f.open(QIODevice::WriteOnly)) {
			f.write(edit->toPlainText().toUtf8());
		}
	});
	if (open) {
		connect(open, &QPushButton::clicked, &dialog, [edit, issueUrl] {
			QApplication::clipboard()->setText(edit->toPlainText());
			QDesktopServices::openUrl(QUrl(issueUrl));
		});
	}
	dialog.exec();
}
