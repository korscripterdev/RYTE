// The Tools menu: text tools, editing utilities, bookmarks, HTML, files, tabs,
// navigation history, clipboard history, symbols, Git extras and view toggles.
#include "ai/AiCli.h"
#include "core/Env.h"
#include "terminal/TerminalPanel.h"
#include "dbclient/DbView.h"
#include "docker/DockerView.h"
#include "ports/PortsView.h"
#include "ui/MainWindowPanels.h"
#include "ui/MainWindow.h"

#include "core/Settings.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "editor/Languages.h"
#include "editor/TextTools.h"
#include "explorer/SearchPanel.h"
#include "git/GitService.h"
#include "theme/ThemeManager.h"
#include "ui/CommandPalette.h"
#include "ui/ActivityBar.h"

#include <QApplication>
#include <QClipboard>
#include <QSettings>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QMenuBar>
#include <QMessageBox>
#include <QPointer>
#include <QRegularExpression>
#include <QScreen>
#include <QTabBar>
#include <QTabWidget>
#include <QTextBlock>
#include <QUrl>
#include <QToolButton>

QString MainWindow::askText(const QString &label, const QString &initial)
{
	bool ok = false;
	const QString text = QInputDialog::getText(this, tr("RYTE"), label, QLineEdit::Normal, initial, &ok);
	return ok ? text : QString();
}

bool MainWindow::isPinned(EditorTab *tab) const
{
	return tab && tab->property("rytePinned").toBool();
}

void MainWindow::togglePinned(EditorTab *tab)
{
	if (!tab) {
		return;
	}
	tab->setProperty("rytePinned", !isPinned(tab));
	if (QTabWidget *g = groupOf(tab)) {
		// Pinned tabs go to the front, after the other pinned ones.
		if (isPinned(tab)) {
			int target = 0;
			while (target < g->count() && isPinned(qobject_cast<EditorTab *>(g->widget(target))) && g->widget(target) != tab) {
				++target;
			}
			g->tabBar()->moveTab(g->indexOf(tab), target);
		}
	}
	updateTabTitle(tab);
}

void MainWindow::recordNavigation(const QString &path, int line)
{
	if (m_navigating || path.isEmpty()) {
		return;
	}
	// Only jumps count: another file, or more than 10 lines away.
	if (path == m_navPath && qAbs(line - m_navLine) <= 10) {
		m_navLine = line;
		return;
	}
	if (!m_navPath.isEmpty()) {
		m_navBack << qMakePair(m_navPath, m_navLine);
		if (m_navBack.size() > 100) {
			m_navBack.removeFirst();
		}
		m_navForward.clear();
	}
	m_navPath = path;
	m_navLine = line;
}

void MainWindow::navigate(int direction)
{
	QList<QPair<QString, int>> &from = direction < 0 ? m_navBack : m_navForward;
	QList<QPair<QString, int>> &to = direction < 0 ? m_navForward : m_navBack;
	while (!from.isEmpty()) {
		const QPair<QString, int> target = from.takeLast();
		if (!QFileInfo::exists(target.first)) {
			continue;
		}
		if (!m_navPath.isEmpty()) {
			to << qMakePair(m_navPath, m_navLine);
		}
		m_navigating = true;
		openFile(target.first, target.second - 1);
		m_navigating = false;
		m_navPath = target.first;
		m_navLine = target.second;
		return;
	}
}

void MainWindow::runGit(const QStringList &args, const QString &doneMessage)
{
	auto &git = GitService::instance();
	if (!git.isRepository()) {
		notify(tr("Open a folder that is a Git repository first."), 1);
		return;
	}
	QPointer<MainWindow> self(this);
	git.run(args, [self, doneMessage](bool ok, const QString &output) {
		if (!self) {
			return;
		}
		if (ok) {
			if (!doneMessage.isEmpty()) {
				self->notify(doneMessage);
			}
		} else {
			self->notify(output.trimmed().left(400), 2);
		}
		GitService::instance().scheduleRefresh();
	});
}

void MainWindow::showDevelopmentTools()
{
	auto *menu = new QMenu(this);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	menu->setObjectName(QStringLiteral("DevelopmentToolsMenu"));
	const auto command = [this](QMenu *target, const char *id) {
		for (QAction *action : m_commands) {
			if (action->property("commandId").toString() == QLatin1String(id)) {
				target->addAction(action);
				return;
			}
		}
	};
	const auto group = [menu](const QString &icon, const QString &title) {
		return menu->addMenu(RYTE_THEME.icon(icon), title);
	};
	if (m_encodeMenu) {
		m_encodeMenu->setIcon(RYTE_THEME.icon(QStringLiteral("decode")));
		menu->addMenu(m_encodeMenu);
		menu->addSeparator();
	}
	menu->addAction(RYTE_THEME.icon(QStringLiteral("file-code")), tr("Jupyter Notebook…"), this, [this] {
		const QString path = QFileDialog::getOpenFileName(this, tr("Jupyter Notebook…"), m_root, QStringLiteral("Jupyter (*.ipynb)"));
		if (!path.isEmpty()) {
			openFile(path);
		}
	});
	auto *profiler = group(QStringLiteral("zap"), tr("Profiler"));
	command(profiler, "Profile Current Python File");
	command(profiler, "Profile Program…");
	auto *coverage = group(QStringLiteral("check"), tr("Code Coverage"));
	command(coverage, "Coverage: Run Python Tests (pytest)");
	command(coverage, "Coverage: Run Current Python File");
	command(coverage, "Coverage: Load Report…");
	command(menu, "Database: Open Database Client");
	command(menu, "Docker: Open Containers and Images");
	auto *container = group(QStringLiteral("package"), tr("Dev Containers"));
	command(container, "Dev Container: Reopen in Container");
	command(container, "Dev Container: Rebuild Container");
	command(container, "Dev Container: Reopen Locally");
	command(container, "Dev Container: Open Terminal in Container");
	auto *remote = group(QStringLiteral("globe"), tr("Remote Development (SSH)"));
	command(remote, "Remote: Open Remote Folder over SSH…");
	command(remote, "Remote: SSH, SFTP and FTP Hosts…");
	command(remote, "Remote: Open Terminal in Remote Folder");
	command(remote, "Remote: Sync Remote Folder Now");
	auto *emulator = group(QStringLiteral("cpu"), tr("Reversing Emulator"));
	command(emulator, "Reverse: Open for Reversing…");
	command(emulator, "Reverse: Emulate from Here");
	menu->addAction(RYTE_THEME.icon(QStringLiteral("globe")), tr("Packet Analyzer…"), this, [this] {
		const QString path = QFileDialog::getOpenFileName(this, tr("Packet Analyzer…"), m_root, QStringLiteral("Packet captures (*.pcap *.pcapng)"));
		if (!path.isEmpty()) {
			openFile(path);
		}
	});
	menu->popup(m_toolsButton->mapToGlobal(QPoint(0, m_toolsButton->height() + 4)));
}

void MainWindow::buildToolsMenu(QMenuBar *bar)
{
	auto withEditor = [this](std::function<void(CodeEditor *)> fn) {
		return [this, fn] {
			if (auto *tab = currentCodeTab()) {
				fn(tab->editor());
			}
		};
	};
	QMenu *tools = bar->addMenu(tr("T&ools"));
	tools->setProperty("commandCategory", "TOOLS");
	setupOsDev(tools->addMenu(RYTE_THEME.icon(QStringLiteral("cpu")), tr("OS Dev")));
	setupRemote(tools->addMenu(RYTE_THEME.icon(QStringLiteral("globe")), tr("Remote Machines")));
	addCommand(tools, QT_TR_NOOP("Database: Open Database Client"), QKeySequence(), [this] {
		for (EditorTab *tab : allTabs()) {
			if (qobject_cast<DbView *>(tab)) {
				groupOf(tab)->setCurrentWidget(tab);
				return;
			}
		}
		addTab(new DbView(m_activeGroup), true);
	}, QStringLiteral("list-tree"));
	addCommand(tools, QT_TR_NOOP("Docker: Open Containers and Images"), QKeySequence(), [this] {
		for (EditorTab *tab : allTabs()) {
			if (qobject_cast<DockerView *>(tab)) {
				groupOf(tab)->setCurrentWidget(tab);
				return;
			}
		}
		auto *view = new DockerView(m_root, m_activeGroup);
		connect(view, &DockerView::runInTerminal, this, [this](const QString &program, const QStringList &args, const QString &cwd, const QString &title) {
			showBottomTab(TerminalTab);
			m_terminal->runInNewTerminal(AiCli::shellCommand(program, args, Env::isWindows()), cwd.isEmpty() ? QDir::homePath() : cwd, title);
		});
		addTab(view, true);
	}, QStringLiteral("package"));
	addCommand(tools, QT_TR_NOOP("Workspace: Run Command in Every Folder…"), QKeySequence(), [this] { workspaceTerminals(false); }, QStringLiteral("terminal"));
	addCommand(tools, QT_TR_NOOP("Workspace: Stop Group Terminals"), QKeySequence(), [this] { workspaceTerminals(true); }, QStringLiteral("stop"));
	addCommand(tools, QT_TR_NOOP("Terminal: Command Favourites…"), QKeySequence(), [this] { terminalFavourites(); }, QStringLiteral("terminal"));
	addCommand(tools, QT_TR_NOOP("Environment: Switch Profile…"), QKeySequence(), [this] { pickEnvProfile(); }, QStringLiteral("settings"));
	addCommand(tools, QT_TR_NOOP("Ports: Show Listening Ports and Processes"), QKeySequence(), [this] {
		for (EditorTab *tab : allTabs()) {
			if (qobject_cast<PortsView *>(tab)) {
				groupOf(tab)->setCurrentWidget(tab);
				return;
			}
		}
		auto *view=new PortsView(m_activeGroup);
		connect(view,&PortsView::changePort,this,&MainWindow::changeProjectPort);
		addTab(view,true);
	}, QStringLiteral("globe"));
	addCommand(tools, QT_TR_NOOP("Dev Container: Reopen in Container"), QKeySequence(), [this] { reopenInContainer(false); }, QStringLiteral("package"));
	addCommand(tools, QT_TR_NOOP("Dev Container: Rebuild Container"), QKeySequence(), [this] { reopenInContainer(true); }, QStringLiteral("refresh"));
	addCommand(tools, QT_TR_NOOP("Dev Container: Reopen Locally"), QKeySequence(), [this] { reopenLocally(); }, QStringLiteral("folder"));
	addCommand(tools, QT_TR_NOOP("Dev Container: Open Terminal in Container"), QKeySequence(), [this] { openContainerTerminal(); }, QStringLiteral("terminal"));
#ifdef RYTE_HAS_WEBENGINE
	addCommand(tools, QT_TR_NOOP("Collaborate: Host WebRTC Pair Programming…"), QKeySequence(), [this] { hostCollab(true); }, QStringLiteral("live"));
	addCommand(tools, QT_TR_NOOP("Collaborate: Join WebRTC Pair Programming…"), QKeySequence(), [this] { showCollabSettings(false, true); }, QStringLiteral("live"));
#endif
	addCommand(tools, QT_TR_NOOP("Collaborate: Host a Session…"), QKeySequence(), [this] { hostCollab(); }, QStringLiteral("live"));
	addCommand(tools, QT_TR_NOOP("Collaborate: Join a Session…"), QKeySequence(), [this] { joinCollab(); }, QStringLiteral("live"));
	addCommand(tools, QT_TR_NOOP("Collaborate: Share Editor or Debugger…"), QKeySequence(), [this]{shareCollabView(false);}, QStringLiteral("live"));
	addCommand(tools, QT_TR_NOOP("Collaborate: Stop Sharing View"), QKeySequence(), [this]{shareCollabView(true);}, QStringLiteral("stop"));
	addCommand(tools, QT_TR_NOOP("Collaborate: Open Shared View"), QKeySequence(), [this]{openCollabView();}, QStringLiteral("live"));
	addCommand(tools, QT_TR_NOOP("Collaborate: Unity Project…"), QKeySequence(), [this]{openUnityCollab();}, QStringLiteral("package"));
	addCommand(tools, QT_TR_NOOP("Collaborate: AI Debate…"), QKeySequence(), [this]{startAiDebate();}, QStringLiteral("live"));
	addCommand(tools, QT_TR_NOOP("Collaborate: Open a Shared File…"), QKeySequence(), [this] { openCollabFile(); }, QStringLiteral("files"));
	addCommand(tools, QT_TR_NOOP("Collaborate: Leave Session"), QKeySequence(QStringLiteral("Ctrl+Alt+Shift+E")), [this] { leaveCollab(); }, QStringLiteral("close"));
	addDevKitCommands(tools);

	// Text tools, grouped as TextTools::menus() says.
	QHash<QString, QMenu *> submenus;
	for (const QString &name : TextTools::menus()) {
		submenus.insert(name, tools->addMenu(tr(name.toUtf8().constData())));
	}
	m_encodeMenu = submenus.value(QStringLiteral("Encode / Decode"));
	for (const TextTools::Tool &tool : TextTools::all()) {
		const TextTools::Tool *t = &tool;
		addCommand(submenus.value(QString::fromUtf8(tool.menu)), tool.id, tool.keys ? QKeySequence(QString::fromLatin1(tool.keys)) : QKeySequence(),
			withEditor([this, t](CodeEditor *e) {
				TextTools::Context ctx;
				ctx.ask = [this](const QString &label, const QString &initial) { return askText(label, initial); };
				ctx.message = [this](const QString &message) { notify(message); };
				e->applyTextTool(*t, ctx);
			}));
	}
	tools->addSeparator();

	// Editing
	QMenu *editing = tools->addMenu(tr("Editing"));
	addCommand(editing, QT_TR_NOOP("Increment Number"), QKeySequence(tr("Ctrl+Alt+=")), withEditor([](CodeEditor *e) { e->incrementNumber(1); }));
	addCommand(editing, QT_TR_NOOP("Decrement Number"), QKeySequence(tr("Ctrl+Alt+-")), withEditor([](CodeEditor *e) { e->incrementNumber(-1); }));
	addCommand(editing, QT_TR_NOOP("Increment Number by 10"), QKeySequence(), withEditor([](CodeEditor *e) { e->incrementNumber(10); }));
	addCommand(editing, QT_TR_NOOP("Decrement Number by 10"), QKeySequence(), withEditor([](CodeEditor *e) { e->incrementNumber(-10); }));
	addCommand(editing, QT_TR_NOOP("Increment Number by 0.1"), QKeySequence(), withEditor([](CodeEditor *e) { e->incrementNumber(0.1); }));
	addCommand(editing, QT_TR_NOOP("Decrement Number by 0.1"), QKeySequence(), withEditor([](CodeEditor *e) { e->incrementNumber(-0.1); }));
	editing->addSeparator();
	addCommand(editing, QT_TR_NOOP("Add Cursors to Line Ends"), QKeySequence(tr("Shift+Alt+I")), withEditor([](CodeEditor *e) { e->addCursorsToLineEnds(); }));
	addCommand(editing, QT_TR_NOOP("Cursor Undo"), QKeySequence(tr("Ctrl+U")), withEditor([](CodeEditor *e) { e->removeLastCursor(); }));
	addCommand(editing, QT_TR_NOOP("Select Word"), QKeySequence(), withEditor([](CodeEditor *e) { e->selectWord(); }));
	addCommand(editing, QT_TR_NOOP("Select Paragraph"), QKeySequence(), withEditor([](CodeEditor *e) { e->selectParagraph(); }));
	addCommand(editing, QT_TR_NOOP("Delete All Left"), QKeySequence(), withEditor([](CodeEditor *e) { e->deleteAllLeft(); }));
	addCommand(editing, QT_TR_NOOP("Delete All Right"), QKeySequence(), withEditor([](CodeEditor *e) { e->deleteAllRight(); }));
	addCommand(editing, QT_TR_NOOP("Transpose Characters"), QKeySequence(), withEditor([](CodeEditor *e) { e->transposeCharacters(); }));
	addCommand(editing, QT_TR_NOOP("Insert Documentation Comment"), QKeySequence(tr("Ctrl+Alt+D")), withEditor([](CodeEditor *e) { e->insertDocComment(); }));
	addCommand(editing, QT_TR_NOOP("Pick Color…"), QKeySequence(), withEditor([](CodeEditor *e) { e->pickColorAtCursor(); }), QStringLiteral("palette"));
	addCommand(editing, QT_TR_NOOP("Paste from Clipboard History…"), QKeySequence(tr("Ctrl+Alt+V")), [this] { pasteFromHistory(); });
	addCommand(editing, QT_TR_NOOP("Pin a Clipboard Item…"), QKeySequence(), [this] { pinClipboardItem(false); }, QStringLiteral("pin"));
	addCommand(editing, QT_TR_NOOP("Unpin a Clipboard Item…"), QKeySequence(), [this] { pinClipboardItem(true); }, QStringLiteral("pin"));
	addCommand(editing, QT_TR_NOOP("Paste as JSON String"), QKeySequence(), withEditor([](CodeEditor *e) {
		const QString text = QApplication::clipboard()->text();
		QString json = QString::fromUtf8(QJsonDocument(QJsonArray { text }).toJson(QJsonDocument::Compact)).mid(1).chopped(1);
		e->textCursor().insertText(json);
	}));
	addCommand(editing, QT_TR_NOOP("Insert Symbol…"), QKeySequence(), [this] { insertSymbol(); });
	addCommand(editing, QT_TR_NOOP("Trigger Inline Suggestion"), QKeySequence(), withEditor([](CodeEditor *e) { e->triggerInlineSuggestion(); }));
	addCommand(editing, QT_TR_NOOP("Show Next Inline Suggestion"), QKeySequence(), withEditor([](CodeEditor *e) { e->cycleInlineSuggestion(1); }));
	addCommand(editing, QT_TR_NOOP("Show Previous Inline Suggestion"), QKeySequence(), withEditor([](CodeEditor *e) { e->cycleInlineSuggestion(-1); }));
	addCommand(editing, QT_TR_NOOP("Accept Next Word of Inline Suggestion"), QKeySequence(), withEditor([](CodeEditor *e) { e->acceptGhost(1); }));
	addCommand(editing, QT_TR_NOOP("Accept Next Line of Inline Suggestion"), QKeySequence(), withEditor([](CodeEditor *e) { e->acceptGhost(2); }));

	// Bookmarks
	QMenu *bookmarks = tools->addMenu(tr("Bookmarks"));
	addCommand(bookmarks, QT_TR_NOOP("Toggle Bookmark"), QKeySequence(tr("Ctrl+Alt+K")), withEditor([](CodeEditor *e) { e->toggleBookmark(); }), QStringLiteral("bookmark"));
	addCommand(bookmarks, QT_TR_NOOP("Next Bookmark"), QKeySequence(tr("Ctrl+Alt+L")), withEditor([](CodeEditor *e) { e->goToBookmark(1); }));
	addCommand(bookmarks, QT_TR_NOOP("Previous Bookmark"), QKeySequence(tr("Ctrl+Alt+J")), withEditor([](CodeEditor *e) { e->goToBookmark(-1); }));
	addCommand(bookmarks, QT_TR_NOOP("List Bookmarks…"), QKeySequence(), [this] { showBookmarks(); });
	addCommand(bookmarks, QT_TR_NOOP("Clear Bookmarks"), QKeySequence(), withEditor([](CodeEditor *e) { e->clearBookmarks(); }));

	// HTML & Emmet
	QMenu *html = tools->addMenu(tr("HTML && Emmet"));
	addCommand(html, QT_TR_NOOP("Emmet: Wrap with Abbreviation…"), QKeySequence(), withEditor([this](CodeEditor *e) {
		const QString abbr = askText(tr("Abbreviation (for example div.box or ul>li*):"), QStringLiteral("div"));
		if (!abbr.isNull() && !e->emmetWrap(abbr)) {
			notify(tr("\"%1\" is not an abbreviation RYTE understands.").arg(abbr), 1);
		}
	}));
	addCommand(html, QT_TR_NOOP("Emmet: Remove Tag"), QKeySequence(), withEditor([](CodeEditor *e) { e->htmlRemoveTag(); }));
	addCommand(html, QT_TR_NOOP("Emmet: Go to Matching Pair"), QKeySequence(), withEditor([](CodeEditor *e) { e->htmlGoToMatchingTag(); }));
	addCommand(html, QT_TR_NOOP("Emmet: Update Tag…"), QKeySequence(), withEditor([this](CodeEditor *e) {
		const QString name = askText(tr("New tag name:"), QString());
		if (!name.isNull()) {
			e->htmlRenameTag(name);
		}
	}));

	// Navigation
	QMenu *nav = tools->addMenu(tr("Navigation"));
	addCommand(nav, QT_TR_NOOP("Go Back"), QKeySequence(tr("Alt+Left")), [this] { navigate(-1); }, QStringLiteral("arrow-left"));
	addCommand(nav, QT_TR_NOOP("Go Forward"), QKeySequence(tr("Alt+Right")), [this] { navigate(1); }, QStringLiteral("arrow-right"));
	addCommand(nav, QT_TR_NOOP("Go to Last Edit Location"), QKeySequence(tr("Ctrl+K, Ctrl+Q")), withEditor([](CodeEditor *e) { e->goToLastEdit(); }));
	addCommand(nav, QT_TR_NOOP("Find Next Selection"), QKeySequence(tr("Ctrl+F3")), withEditor([](CodeEditor *e) { e->findSelection(1); }));
	addCommand(nav, QT_TR_NOOP("Find Previous Selection"), QKeySequence(tr("Ctrl+Shift+F3")), withEditor([](CodeEditor *e) { e->findSelection(-1); }));
	addCommand(nav, QT_TR_NOOP("Open Path or Link at Cursor"), QKeySequence(), withEditor([this](CodeEditor *e) {
		int line = 0;
		const QString target = e->pathOrUrlAtCursor(&line);
		if (target.isEmpty()) {
			notify(tr("There is no file path or link at the cursor."), 1);
		} else if (target.contains(QLatin1String("://"))) {
			QDesktopServices::openUrl(QUrl(target));
		} else {
			openFile(target, line - 1);
		}
	}));
	addCommand(nav, QT_TR_NOOP("Find TODO and FIXME Comments"), QKeySequence(), [this] {
		showSidePanel(1); // the Search view
		m_search->setRegex(true);
		m_search->setQuery(QStringLiteral("\\b(TODO|FIXME|HACK|XXX|BUG)\\b"));
	});

	// Editor tabs
	QMenu *tabs = tools->addMenu(tr("Editor Tabs"));
	addCommand(tabs, QT_TR_NOOP("Close Editors to the Right"), QKeySequence(), [this] {
		QTabWidget *g = m_activeGroup;
		if (!g) {
			return;
		}
		for (int i = g->count() - 1; i > g->currentIndex(); --i) {
			auto *tab = qobject_cast<EditorTab *>(g->widget(i));
			if (tab && !isPinned(tab) && !closeTab(tab)) {
				return;
			}
		}
	});
	addCommand(tabs, QT_TR_NOOP("Close Editors to the Left"), QKeySequence(), [this] {
		QTabWidget *g = m_activeGroup;
		if (!g) {
			return;
		}
		for (int i = g->currentIndex() - 1; i >= 0; --i) {
			auto *tab = qobject_cast<EditorTab *>(g->widget(i));
			if (tab && !isPinned(tab) && !closeTab(tab)) {
				return;
			}
		}
	});
	addCommand(tabs, QT_TR_NOOP("Pin / Unpin Editor"), QKeySequence(tr("Ctrl+K, Shift+Enter")), [this] { togglePinned(currentTab()); }, QStringLiteral("pin"));
	addCommand(tabs, QT_TR_NOOP("Move Editor Left"), QKeySequence(tr("Ctrl+Shift+PgUp")), [this] {
		if (m_activeGroup && m_activeGroup->currentIndex() > 0) {
			m_activeGroup->tabBar()->moveTab(m_activeGroup->currentIndex(), m_activeGroup->currentIndex() - 1);
		}
	});
	addCommand(tabs, QT_TR_NOOP("Move Editor Right"), QKeySequence(tr("Ctrl+Shift+PgDown")), [this] {
		if (m_activeGroup && m_activeGroup->currentIndex() < m_activeGroup->count() - 1) {
			m_activeGroup->tabBar()->moveTab(m_activeGroup->currentIndex(), m_activeGroup->currentIndex() + 1);
		}
	});
	addCommand(tabs, QT_TR_NOOP("Toggle Maximized Editor"), QKeySequence(tr("Ctrl+K, Ctrl+M")), [this] {
		m_editorMaximized = !m_editorMaximized;
		if (m_editorMaximized) {
			m_restoreSidebar = m_sideCard->isVisible();
			m_restorePanel = m_bottomCard->isVisible();
			m_restoreSecondary = m_secondaryCard->isVisible();
			setSidebarVisible(false);
			setPanelVisible(false);
			setSecondaryVisible(false);
		} else {
			setSidebarVisible(m_restoreSidebar);
			setPanelVisible(m_restorePanel);
			setSecondaryVisible(m_restoreSecondary);
		}
	});

	// Files
	QMenu *files = tools->addMenu(tr("Files"));
	addCommand(files, QT_TR_NOOP("Duplicate File"), QKeySequence(), [this] {
		EditorTab *tab = currentTab();
		if (!tab || tab->filePath().isEmpty()) {
			return;
		}
		const QFileInfo info(tab->filePath());
		QString target;
		for (int n = 1; n < 1000; ++n) {
			target = info.dir().filePath(QStringLiteral("%1 copy%2%3").arg(info.completeBaseName(), n > 1 ? QStringLiteral(" %1").arg(n) : QString(),
				info.suffix().isEmpty() ? QString() : QLatin1Char('.') + info.suffix()));
			if (!QFileInfo::exists(target)) {
				break;
			}
		}
		if (tab->isModified()) {
			saveTab(tab);
		}
		if (QFile::copy(info.absoluteFilePath(), target)) {
			openFile(target);
		} else {
			notify(tr("Could not copy the file."), 2);
		}
	}, QStringLiteral("copy"));
	addCommand(files, QT_TR_NOOP("New File from Selection"), QKeySequence(), [this] {
		auto *code = currentCodeTab();
		if (!code) {
			return;
		}
		const QString text = code->editor()->textCursor().selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
		const QString language = code->editor()->language().id;
		newUntitled();
		if (auto *fresh = currentCodeTab()) {
			fresh->editor()->setLanguage(Languages::byId(language));
			fresh->editor()->setPlainText(text);
		}
	});
	addCommand(files, QT_TR_NOOP("New Untitled File with Language…"), QKeySequence(), [this] {
		newUntitled();
		languagePicker();
	});
	addCommand(files, QT_TR_NOOP("Rename Active File…"), QKeySequence(), [this] {
		EditorTab *tab = currentTab();
		if (!tab || tab->filePath().isEmpty()) {
			return;
		}
		const QFileInfo info(tab->filePath());
		const QString name = askText(tr("New name:"), info.fileName());
		if (name.isNull() || name.trimmed().isEmpty() || name == info.fileName()) {
			return;
		}
		if (tab->isModified() && !saveTab(tab)) {
			return;
		}
		const QString target = info.dir().filePath(name.trimmed());
		if (QFileInfo::exists(target) || !QFile::rename(info.absoluteFilePath(), target)) {
			notify(tr("Could not rename to %1.").arg(name), 2);
			return;
		}
		closeTab(tab);
		openFile(target);
	});
	addCommand(files, QT_TR_NOOP("Delete Active File"), QKeySequence(), [this] {
		EditorTab *tab = currentTab();
		if (!tab || tab->filePath().isEmpty()) {
			return;
		}
		const QString path = tab->filePath();
		if (QMessageBox::question(this, tr("Delete File"), tr("Move %1 to the trash?").arg(QFileInfo(path).fileName())) != QMessageBox::Yes) {
			return;
		}
		tab->setProperty("ryteForceClose", true);
		if (QFile::moveToTrash(path)) {
			closeTab(tab);
		} else {
			notify(tr("Could not move the file to the trash."), 2);
		}
	});
	addCommand(files, QT_TR_NOOP("Save without Formatting"), QKeySequence(tr("Ctrl+K, S")), [this] {
		if (auto *code = currentCodeTab()) {
			code->saveWithoutFormatting();
			updateTabTitle(code);
		}
	});
	addCommand(files, QT_TR_NOOP("Copy File Name"), QKeySequence(), [this] {
		if (EditorTab *tab = currentTab()) {
			QApplication::clipboard()->setText(tab->filePath().isEmpty() ? tab->title() : QFileInfo(tab->filePath()).fileName());
		}
	});
	addCommand(files, QT_TR_NOOP("Copy Reference…"), QKeySequence(), [this] { copyReferencePicker(); }, QStringLiteral("copy"));
	addCommand(files, QT_TR_NOOP("Copy Without Indentation"), QKeySequence(), [this] {
		if (auto *code = currentCodeTab()) {
			code->editor()->copyWithoutIndentation();
		}
	}, QStringLiteral("copy"));
	addCommand(files, QT_TR_NOOP("Copy Line Reference"), QKeySequence(), [this] {
		if (auto *code = currentCodeTab()) {
			const QString path = code->filePath().isEmpty() ? code->title() : QDir::toNativeSeparators(code->filePath());
			QApplication::clipboard()->setText(QStringLiteral("%1:%2").arg(path).arg(code->editor()->textCursor().blockNumber() + 1));
		}
	});
	addCommand(files, QT_TR_NOOP("Copy as Markdown Code Block"), QKeySequence(), [this] {
		if (auto *code = currentCodeTab()) {
			QString text = code->editor()->textCursor().selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
			if (text.isEmpty()) {
				text = code->editor()->textCursor().block().text();
			}
			QApplication::clipboard()->setText(QStringLiteral("```%1\n%2\n```").arg(code->editor()->language().id, text));
		}
	});
	addCommand(files, QT_TR_NOOP("File Statistics"), QKeySequence(), [this] {
		if (auto *code = currentCodeTab()) {
			const QString text = code->editor()->toPlainText();
			const qsizetype words = text.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts).size();
			const QFileInfo info(code->filePath());
			notify(tr("%1: %2 lines, %3 words, %4 characters, %5 on disk").arg(code->title()).arg(code->editor()->blockCount()).arg(words).arg(text.size())
					.arg(info.exists() ? QLocale().formattedDataSize(info.size()) : tr("not saved")));
		}
	});

	// Git extras
	QMenu *git = tools->addMenu(tr("Git"));
	addCommand(git, QT_TR_NOOP("Git: Copy Branch Name"), QKeySequence(), [this] {
		QApplication::clipboard()->setText(GitService::instance().branch());
		notify(tr("Copied %1").arg(GitService::instance().branch()));
	});
	const auto remoteFileUrl = [this](std::function<void(QString)> done) {
		auto *code = currentCodeTab();
		auto &g = GitService::instance();
		if (!code || code->filePath().isEmpty() || !g.isRepository()) {
			notify(tr("Open a file of a Git repository first."), 1);
			return;
		}
		const QString rel = QDir(g.root()).relativeFilePath(code->filePath());
		const int line = code->editor()->textCursor().blockNumber() + 1;
		const QString branch = g.branch();
		QPointer<MainWindow> self(this);
		g.run({ QStringLiteral("remote"), QStringLiteral("get-url"), QStringLiteral("origin") }, [self, rel, line, branch, done](bool ok, const QString &out) {
			if (!self) {
				return;
			}
			QString url = out.trimmed();
			if (!ok || url.isEmpty()) {
				self->notify(tr("This repository has no 'origin' remote."), 1);
				return;
			}
			static const QRegularExpression ssh(QStringLiteral("^git@([^:]+):(.+)$"));
			const QRegularExpressionMatch m = ssh.match(url);
			if (m.hasMatch()) {
				url = QStringLiteral("https://%1/%2").arg(m.captured(1), m.captured(2));
			}
			if (url.endsWith(QLatin1String(".git"))) {
				url.chop(4);
			}
			const bool gitlab = url.contains(QLatin1String("gitlab"));
			done(QStringLiteral("%1/%2blob/%3/%4#L%5").arg(url, gitlab ? QStringLiteral("-/") : QString(), branch, rel).arg(line));
		}, true);
	};
	addCommand(git, QT_TR_NOOP("Git: Copy Remote File URL"), QKeySequence(), [this, remoteFileUrl] {
		remoteFileUrl([this](const QString &url) {
			QApplication::clipboard()->setText(url);
			notify(tr("Copied %1").arg(url));
		});
	});
	addCommand(git, QT_TR_NOOP("Git: Open File on Remote"), QKeySequence(), [remoteFileUrl] {
		remoteFileUrl([](const QString &url) { QDesktopServices::openUrl(QUrl(url)); });
	}, QStringLiteral("external"));
	addCommand(git, QT_TR_NOOP("Git: Stage All Changes"), QKeySequence(), [this] { runGit({ QStringLiteral("add"), QStringLiteral("-A") }, tr("Staged all changes.")); });
	addCommand(git, QT_TR_NOOP("Git: Unstage All Changes"), QKeySequence(), [this] { runGit({ QStringLiteral("reset"), QStringLiteral("-q") }, tr("Unstaged all changes.")); });
	addCommand(git, QT_TR_NOOP("Git: Discard All Changes"), QKeySequence(), [this] {
		if (QMessageBox::warning(this, tr("Discard All Changes"), tr("Discard every change in tracked files? This cannot be undone."),
				QMessageBox::Discard | QMessageBox::Cancel) == QMessageBox::Discard) {
			runGit({ QStringLiteral("checkout"), QStringLiteral("--"), QStringLiteral(".") }, tr("Discarded all changes."));
		}
	});
	addCommand(git, QT_TR_NOOP("Git: Undo Last Commit"), QKeySequence(), [this] {
		if (QMessageBox::question(this, tr("Undo Last Commit"), tr("Undo the last commit and keep its changes staged?")) == QMessageBox::Yes) {
			runGit({ QStringLiteral("reset"), QStringLiteral("--soft"), QStringLiteral("HEAD~1") }, tr("The last commit was undone; its changes are staged."));
		}
	});
	addCommand(git, QT_TR_NOOP("Git: Amend Last Commit (Staged Changes)"), QKeySequence(), [this] {
		runGit({ QStringLiteral("commit"), QStringLiteral("--amend"), QStringLiteral("--no-edit") }, tr("Added the staged changes to the last commit."));
	});
	addCommand(git, QT_TR_NOOP("Git: Sync (Pull and Push)"), QKeySequence(), [] { GitService::instance().pullThenPush(); }, QStringLiteral("refresh"));
	addCommand(git, QT_TR_NOOP("Git: Fetch and Prune"), QKeySequence(), [this] { runGit({ QStringLiteral("fetch"), QStringLiteral("--prune") }, tr("Fetched.")); });
	addCommand(git, QT_TR_NOOP("Git: Create Tag…"), QKeySequence(), [this] {
		const QString tag = askText(tr("Tag name:"), QString());
		if (!tag.isNull() && !tag.trimmed().isEmpty()) {
			runGit({ QStringLiteral("tag"), tag.trimmed() }, tr("Created tag %1.").arg(tag.trimmed()));
		}
	});
	addCommand(git, QT_TR_NOOP("Git: Delete Tag…"), QKeySequence(), [this] {
		QPointer<MainWindow> self(this);
		GitService::instance().run({ QStringLiteral("tag"), QStringLiteral("--list") }, [self](bool, const QString &out) {
			if (!self) {
				return;
			}
			QList<PaletteItem> items;
			for (const QString &tag : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
				items << PaletteItem { tag.trimmed(), QString(), QStringLiteral("tag"), [self, tag] {
					if (self) {
						self->runGit({ QStringLiteral("tag"), QStringLiteral("-d"), tag.trimmed() }, tr("Deleted tag %1.").arg(tag.trimmed()));
					}
				} };
			}
			if (items.isEmpty()) {
				self->notify(tr("There are no tags."));
				return;
			}
			self->m_palette->open(items, tr("Pick a tag to delete"));
		}, true);
	});
	addCommand(git, QT_TR_NOOP("Git: Push Tags"), QKeySequence(), [this] { runGit({ QStringLiteral("push"), QStringLiteral("--tags") }, tr("Pushed the tags.")); });
	const auto branchPicker = [this](const QString &placeholder, std::function<void(QString)> run) {
		QPointer<MainWindow> self(this);
		GitService::instance().branches([self, placeholder, run](QStringList branches, QString current) {
			if (!self) {
				return;
			}
			QList<PaletteItem> items;
			for (const QString &b : branches) {
				if (b != current) {
					items << PaletteItem { b, QString(), QStringLiteral("branch"), [run, b] { run(b); } };
				}
			}
			self->m_palette->open(items, placeholder);
		});
	};
	addCommand(git, QT_TR_NOOP("Git: Merge Branch…"), QKeySequence(), [this, branchPicker] {
		branchPicker(tr("Select a branch to merge into the current one"), [this](const QString &b) { runGit({ QStringLiteral("merge"), b }, tr("Merged %1.").arg(b)); });
	});
	addCommand(git, QT_TR_NOOP("Git: Rebase onto Branch…"), QKeySequence(), [this, branchPicker] {
		branchPicker(tr("Select a branch to rebase onto"), [this](const QString &b) { runGit({ QStringLiteral("rebase"), b }, tr("Rebased onto %1.").arg(b)); });
	});
	addCommand(git, QT_TR_NOOP("Git: Delete Branch…"), QKeySequence(), [this, branchPicker] {
		branchPicker(tr("Select a branch to delete"), [this](const QString &b) { runGit({ QStringLiteral("branch"), QStringLiteral("-d"), b }, tr("Deleted branch %1.").arg(b)); });
	});
	addCommand(git, QT_TR_NOOP("Git: Rename Branch…"), QKeySequence(), [this] {
		const QString name = askText(tr("New name for the current branch:"), GitService::instance().branch());
		if (!name.isNull() && !name.trimmed().isEmpty()) {
			runGit({ QStringLiteral("branch"), QStringLiteral("-m"), name.trimmed() }, tr("Renamed the branch to %1.").arg(name.trimmed()));
		}
	});
	addCommand(git, QT_TR_NOOP("Git: Add File to .gitignore"), QKeySequence(), [this] {
		auto &g = GitService::instance();
		EditorTab *tab = currentTab();
		if (!tab || tab->filePath().isEmpty() || !g.isRepository()) {
			return;
		}
		QFile f(QDir(g.root()).filePath(QStringLiteral(".gitignore")));
		if (f.open(QIODevice::Append | QIODevice::Text)) {
			f.write((QLatin1Char('/') + QDir(g.root()).relativeFilePath(tab->filePath()) + QLatin1Char('\n')).toUtf8());
			notify(tr("Added to .gitignore."));
			g.scheduleRefresh();
		}
	});
	addCommand(git, QT_TR_NOOP("Git: Open .gitignore"), QKeySequence(), [this] {
		auto &g = GitService::instance();
		if (g.isRepository()) {
			const QString path = QDir(g.root()).filePath(QStringLiteral(".gitignore"));
			if (!QFileInfo::exists(path)) {
				QFile f(path);
				f.open(QIODevice::WriteOnly);
			}
			openFile(path);
		}
	});
	addCommand(git, QT_TR_NOOP("Git: Show Commit Graph"), QKeySequence(), [this] { openGitGraph(); }, QStringLiteral("branch"));
	addCommand(git, QT_TR_NOOP("Git: Show File History"), QKeySequence(), [this] {
		auto *code = currentCodeTab();
		if (!code || code->filePath().isEmpty()) {
			return;
		}
		const QString name = QFileInfo(code->filePath()).fileName();
		QPointer<MainWindow> self(this);
		GitService::instance().run({ QStringLiteral("log"), QStringLiteral("--follow"), QStringLiteral("--date=short"),
										QStringLiteral("--pretty=format:%h  %ad  %an  %s"), QStringLiteral("-n"), QStringLiteral("300"), QStringLiteral("--"), code->filePath() },
			[self, name](bool ok, const QString &out) {
				if (!self || !ok) {
					return;
				}
				auto *tab = new CodeEditorTab(tr("History of %1").arg(name), out, QStringLiteral("plaintext"), self->m_activeGroup);
				self->wireCodeTab(tab);
				self->addTab(tab);
			}, true);
	});

	// View toggles (settings)
	buildSecurityCommands(tools);
	QMenu *toggles = tools->addMenu(tr("Toggles"));
	const auto title = [](const char *key) {
		const Settings::Definition *def = Settings::definition(QString::fromLatin1(key));
		return def ? Settings::displayTitle(*def) : QString::fromLatin1(key);
	};
	const auto toggle = [this, title](const char *key) {
		return [this, key, title] {
			const bool on = !Settings::boolValue(key);
			Settings::setValue(QString::fromLatin1(key), on);
			notify(on ? tr("%1: on").arg(title(key)) : tr("%1: off").arg(title(key)));
		};
	};
	const auto cycle = [this, title](const char *key, const QString &a, const QString &b) {
		return [this, key, a, b, title] {
			const QString next = Settings::stringValue(key) == a ? b : a;
			Settings::setValue(QString::fromLatin1(key), next);
			const Settings::Definition *def = Settings::definition(QString::fromLatin1(key));
			QString label = next;
			for (const Settings::Option &o : def ? def->options : QList<Settings::Option>()) {
				if (o.value == next) {
					label = Settings::displayOption(o);
				}
			}
			notify(QStringLiteral("%1: %2").arg(title(key), label));
		};
	};
	addCommand(toggles, QT_TR_NOOP("Toggle Render Whitespace"), QKeySequence(), cycle("editor.renderWhitespace", QStringLiteral("none"), QStringLiteral("all")));
	addCommand(toggles, QT_TR_NOOP("Toggle Line Numbers"), QKeySequence(), cycle("editor.lineNumbers", QStringLiteral("on"), QStringLiteral("off")));
	addCommand(toggles, QT_TR_NOOP("Toggle Inlay Hints"), QKeySequence(), cycle("editor.inlayHints.enabled", QStringLiteral("on"), QStringLiteral("off")));
	addCommand(toggles, QT_TR_NOOP("Toggle Auto Save"), QKeySequence(), cycle("files.autoSave", QStringLiteral("off"), QStringLiteral("afterDelay")));
	addCommand(toggles, QT_TR_NOOP("Toggle Sticky Scroll"), QKeySequence(), toggle("editor.stickyScroll.enabled"));
	addCommand(toggles, QT_TR_NOOP("Toggle Bracket Pair Colorization"), QKeySequence(), toggle("editor.bracketPairColorization.enabled"));
	addCommand(toggles, QT_TR_NOOP("Toggle Autocomplete"), QKeySequence(), toggle("editor.autocomplete.enabled"));
	addCommand(toggles, QT_TR_NOOP("Toggle Inline Suggestions"), QKeySequence(), toggle("editor.inlineSuggest.enabled"));
	addCommand(toggles, QT_TR_NOOP("Toggle Code Lens"), QKeySequence(), toggle("editor.codeLens"));
	addCommand(toggles, QT_TR_NOOP("Toggle Semantic Highlighting"), QKeySequence(), toggle("editor.semanticHighlighting.enabled"));
	addCommand(toggles, QT_TR_NOOP("Toggle Indent Guides"), QKeySequence(), toggle("editor.guides.indentation"));
	addCommand(toggles, QT_TR_NOOP("Toggle Rainbow Indent Guides"), QKeySequence(), toggle("editor.guides.rainbow"));
	addCommand(toggles, QT_TR_NOOP("Toggle Color Decorators"), QKeySequence(), toggle("editor.colorDecorators"));
	addCommand(toggles, QT_TR_NOOP("Toggle Trailing Whitespace Highlight"), QKeySequence(), toggle("editor.renderTrailingWhitespace"));
	addCommand(toggles, QT_TR_NOOP("Toggle TODO Highlight"), QKeySequence(), toggle("editor.highlightTodo"));
	addCommand(toggles, QT_TR_NOOP("Toggle Typewriter Scrolling"), QKeySequence(), toggle("editor.typewriterScrolling"));
	addCommand(toggles, QT_TR_NOOP("Toggle Format on Save"), QKeySequence(), toggle("editor.formatOnSave"));
	addCommand(toggles, QT_TR_NOOP("Toggle Control Characters"), QKeySequence(), toggle("editor.renderControlCharacters"));
	addCommand(toggles, QT_TR_NOOP("Toggle Suggestion Preview"), QKeySequence(), toggle("editor.suggest.preview"));
	addCommand(toggles, QT_TR_NOOP("Toggle Auto Closing Tags"), QKeySequence(), toggle("html.autoClosingTags"));
	addCommand(toggles, QT_TR_NOOP("Toggle Linked Tag Editing"), QKeySequence(), toggle("editor.linkedEditing"));
	addCommand(toggles, QT_TR_NOOP("Toggle Word Count in Status Bar"), QKeySequence(), toggle("workbench.statusBar.showWordCount"));
	addCommand(toggles, QT_TR_NOOP("Toggle Read-Only Editor"), QKeySequence(), withEditor([this](CodeEditor *e) {
		e->setReadOnly(!e->isReadOnly());
		notify(e->isReadOnly() ? tr("The editor is read-only.") : tr("The editor can be edited."));
	}));

	// Clipboard history follows the system clipboard.
	connect(QApplication::clipboard(), &QClipboard::dataChanged, this, [this] {
		const QString text = QApplication::clipboard()->text();
		if (text.isEmpty() || text.size() > 200000) {
			return;
		}
		m_clipboardHistory.removeAll(text);
		m_clipboardHistory.prepend(text);
		// Where it came from, when it was copied in an editor.
		if (auto *editor = qobject_cast<CodeEditor *>(QApplication::focusWidget())) {
			const QString file = editor->filePath().isEmpty() ? tr("untitled") : QFileInfo(editor->filePath()).fileName();
			m_clipboardSources.insert(text, QStringLiteral("%1 · %2").arg(file, editor->language().name));
		} else {
			m_clipboardSources.remove(text);
		}
		while (m_clipboardHistory.size() > qMax(1, Settings::intValue("editor.clipboardHistorySize"))) {
			m_clipboardSources.remove(m_clipboardHistory.takeLast());
		}
	});
}

void MainWindow::pasteFromHistory()
{
	auto *code = currentCodeTab();
	if (!code) {
		return;
	}
	const QStringList pinned = QSettings().value(QStringLiteral("clipboard/pinned")).toStringList();
	if (m_clipboardHistory.isEmpty() && pinned.isEmpty()) {
		notify(tr("Nothing has been copied yet."));
		return;
	}
	QList<PaletteItem> items;
	QPointer<CodeEditorTab> target(code);
	for (const QString &text : pinned) {
		items << PaletteItem { text.simplified().left(90), tr("pinned"), QStringLiteral("pin"), [target, text] {
			if (target) {
				target->editor()->textCursor().insertText(text);
				target->editor()->setFocus();
			}
		} };
	}
	for (const QString &text : std::as_const(m_clipboardHistory)) {
		if (pinned.contains(text)) continue;
		const int lines = int(text.count(QLatin1Char('\n'))) + 1;
		QString detail = lines > 1 ? tr("%n lines", nullptr, lines) : QString();
		if (const QString from = m_clipboardSources.value(text); !from.isEmpty()) {
			detail = detail.isEmpty() ? from : detail + QStringLiteral("  ·  ") + from;
		}
		items << PaletteItem { text.simplified().left(90), detail, m_clipboardSources.contains(text) ? QStringLiteral("file-code") : QStringLiteral("copy"), [target, text] {
			if (target) {
				target->editor()->textCursor().insertText(text);
				target->editor()->setFocus();
			}
		} };
	}
	m_palette->open(items, tr("Paste from clipboard history"));
}

void MainWindow::pinClipboardItem(bool unpin)
{
	const QStringList pinned = QSettings().value(QStringLiteral("clipboard/pinned")).toStringList();
	const QStringList &source = unpin ? pinned : m_clipboardHistory;
	if (source.isEmpty()) {
		notify(unpin ? tr("Nothing is pinned.") : tr("Nothing has been copied yet."));
		return;
	}
	QList<PaletteItem> items;
	for (const QString &text : source) {
		if (!unpin && pinned.contains(text)) continue;
		const int lines = int(text.count(QLatin1Char('\n'))) + 1;
		items << PaletteItem { text.simplified().left(90), lines > 1 ? tr("%n lines", nullptr, lines) : QString(), QStringLiteral("pin"), [this, text, unpin] {
			QSettings s;
			QStringList list = s.value(QStringLiteral("clipboard/pinned")).toStringList();
			list.removeAll(text);
			if (!unpin) list.prepend(text);
			s.setValue(QStringLiteral("clipboard/pinned"), list);
			notify(unpin ? tr("Unpinned.") : tr("Pinned: it stays at the top of Paste from Clipboard History."), Toast::Success);
		} };
	}
	m_palette->open(items, unpin ? tr("Unpin which item?") : tr("Pin which copied item?"));
}

void MainWindow::insertSymbol()
{
	auto *code = currentCodeTab();
	if (!code) {
		return;
	}
	static const QString symbols = QStringLiteral(
		"→←↑↓↔⇒⇐⇔↵⏎✓✗✔✘•·…—–±×÷≠≈≤≥∞√∑∏∫∂∆∇∈∉∩∪⊂⊃∀∃¬∧∨⊕°′″‰§¶©®™€£¥₩¢"
		"αβγδεζηθικλμνξοπρστυφχψωΑΒΓΔΘΛΞΠΣΦΨΩ"
		"─│┌┐└┘├┤┬┴┼═║╔╗╚╝╠╣╦╩╬█▓▒░▲▼◀▶◆◇○●□■★☆♠♣♥♦"
		"😀😂😍😎🤔😢😡👍👎👏🙏💪🔥✨🎉🚀💡⚠️❌✅⭐📌📎📝📦🐛🔧🔒🔑💻📱");
	QList<PaletteItem> items;
	QPointer<CodeEditorTab> target(code);
	for (const char32_t u : symbols.toUcs4()) {
		if (u == 0xFE0F) {
			continue;
		}
		const QString ch = QString::fromUcs4(&u, 1);
		items << PaletteItem { ch, QStringLiteral("U+%1").arg(quint32(u), 4, 16, QLatin1Char('0')).toUpper(), QString(), [target, ch] {
			if (target) {
				target->editor()->textCursor().insertText(ch);
				target->editor()->setFocus();
			}
		} };
	}
	m_palette->open(items, tr("Insert a symbol (type its code, like 2192)"));
}

void MainWindow::showBookmarks()
{
	QList<PaletteItem> items;
	for (EditorTab *tab : allTabs()) {
		auto *code = qobject_cast<CodeEditorTab *>(tab);
		if (!code) {
			continue;
		}
		QPointer<CodeEditorTab> target(code);
		for (const int line : code->editor()->bookmarkLines()) {
			const QString text = code->editor()->document()->findBlockByNumber(line).text().trimmed();
			// Named bookmarks show their name, the line goes to the detail.
			const QString label = code->editor()->bookmarkLabel(line);
			const QString where = QStringLiteral("%1:%2").arg(code->title()).arg(line + 1);
			items << PaletteItem { !label.isEmpty() ? label : text.isEmpty() ? tr("(empty line)") : text.left(100),
				label.isEmpty() ? where : where + QStringLiteral("  ·  ") + text.left(60),
				QStringLiteral("bookmark"), [this, target, line] {
					if (target) {
						if (QTabWidget *g = groupOf(target)) {
							setActiveGroup(g);
							g->setCurrentWidget(target);
						}
						target->editor()->goToLine(line);
						target->editor()->setFocus();
					}
				} };
		}
	}
	if (items.isEmpty()) {
		notify(tr("No bookmarks. Ctrl+Alt+K adds one."));
		return;
	}
	m_palette->open(items, tr("Go to a bookmark"));
}
