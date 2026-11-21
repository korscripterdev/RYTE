// Extensions in the window: the Extensions view, contributed commands, key
// bindings, menus, views, status bar items, output channels and webviews, and
// the answers to the extension host's requests about editors and dialogs.
#include "ui/MainWindow.h"

#include "core/Keybindings.h"
#include "core/Settings.h"
#include "core/Workspace.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "editor/Languages.h"
#include "explorer/ExplorerPanel.h"
#include "extensions/ExtensionDetails.h"
#include "extensions/ExtensionManager.h"
#include "extensions/ExtensionViews.h"
#include "extensions/ExtensionsPanel.h"
#include "extensions/NewExtensionDialog.h"
#include "terminal/TerminalPanel.h"
#include "terminal/TerminalWidget.h"
#include "theme/ThemeManager.h"
#include "ui/ActivityBar.h"
#include "ui/CommandPalette.h"
#include "ui/SettingsPage.h"
#include "ui/Toast.h"
#ifdef RYTE_HAS_WEBENGINE
#include "web/ExtensionWebview.h"
#endif

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QScrollBar>
#include <QRegularExpression>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTextBlock>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace {

QString normPath(const QString &path)
{
	return QDir::cleanPath(QDir::fromNativeSeparators(path));
}

QJsonObject pos(int line, int character)
{
	return QJsonObject { { "line", line }, { "character", character } };
}

QJsonObject cursorPos(const QTextCursor &c, int position)
{
	const QTextBlock block = c.document()->findBlock(position);
	return pos(block.blockNumber(), position - block.position());
}

int toPosition(CodeEditor *editor, const QJsonObject &p)
{
	return editor->positionAt(p.value(QStringLiteral("line")).toInt(), p.value(QStringLiteral("character")).toInt());
}

QTextCursor rangeCursor(CodeEditor *editor, const QJsonObject &range)
{
	QTextCursor c(editor->document());
	const int start = toPosition(editor, range.value(QStringLiteral("start")).toObject());
	const int end = range.contains(QStringLiteral("end")) ? toPosition(editor, range.value(QStringLiteral("end")).toObject()) : start;
	c.setPosition(qMin(start, end));
	c.setPosition(qMax(start, end), QTextCursor::KeepAnchor);
	return c;
}

// "$(icon) text" in status bar items and messages: RYTE icons where they exist, the rest dropped.
QString stripIcons(const QString &text, QString *firstIcon)
{
	static const QRegularExpression re(QStringLiteral("\\$\\(([\\w-]+)(~spin)?\\)"));
	QString out = text;
	const auto m = re.match(text);
	if (m.hasMatch() && firstIcon && m.capturedStart() == 0) {
		*firstIcon = m.captured(1);
	}
	out.remove(re);
	return out.trimmed();
}

QString keyText(const QString &vscodeKey)
{
	// "ctrl+shift+alt+k ctrl+k" -> "Ctrl+Shift+Alt+K, Ctrl+K" (QKeySequence portable text).
	QStringList chords;
	for (const QString &chord : vscodeKey.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
		QStringList parts;
		for (QString part : chord.split(QLatin1Char('+'))) {
			part = part.trimmed();
			if (part.compare(QLatin1String("cmd"), Qt::CaseInsensitive) == 0 || part.compare(QLatin1String("meta"), Qt::CaseInsensitive) == 0
				|| part.compare(QLatin1String("win"), Qt::CaseInsensitive) == 0) {
				parts << QStringLiteral("Meta");
			} else if (part.compare(QLatin1String("ctrl"), Qt::CaseInsensitive) == 0) {
				parts << QStringLiteral("Ctrl");
			} else if (part.size() == 1) {
				parts << part.toUpper();
			} else {
				part[0] = part.at(0).toUpper();
				parts << part;
			}
		}
		chords << parts.join(QLatin1Char('+'));
	}
	return chords.join(QStringLiteral(", "));
}

// Well-known VS Code command ids -> RYTE commands.
QString ryteCommandFor(const QString &id)
{
	static const QHash<QString, QString> map {
		{ "workbench.action.files.save", "Save" },
		{ "workbench.action.files.saveAll", "Save All" },
		{ "workbench.action.files.saveAs", "Save As…" },
		{ "workbench.action.files.newUntitledFile", "New File" },
		{ "workbench.action.files.openFile", "Open File…" },
		{ "workbench.action.files.openFolder", "Open Folder…" },
		{ "workbench.action.closeActiveEditor", "Close Editor" },
		{ "workbench.action.closeAllEditors", "Close All Editors" },
		{ "workbench.action.showCommands", "Command Palette…" },
		{ "workbench.action.quickOpen", "Quick Open File…" },
		{ "workbench.action.gotoLine", "Go to Line…" },
		{ "workbench.action.openSettings", "Settings" },
		{ "workbench.action.openSettingsJson", "Open Settings (JSON)" },
		{ "workbench.action.openGlobalKeybindings", "Open Keyboard Shortcuts" },
		{ "workbench.action.togglePanel", "Toggle Panel" },
		{ "workbench.action.toggleSidebarVisibility", "Toggle Primary Side Bar" },
		{ "workbench.action.toggleZenMode", "Zen Mode" },
		{ "workbench.action.toggleFullScreen", "Toggle Full Screen" },
		{ "workbench.action.splitEditor", "Split Editor" },
		{ "workbench.action.terminal.new", "New Terminal" },
		{ "workbench.action.terminal.focus", "Focus Terminal" },
		{ "workbench.action.reloadWindow", "Reload Extensions" },
		{ "workbench.view.explorer", "Explorer" },
		{ "workbench.view.scm", "Source Control" },
		{ "workbench.view.extensions", "Extensions" },
		{ "workbench.action.output.toggleOutput", "Output" },
		{ "workbench.actions.view.problems", "Problems" },
		{ "editor.action.formatDocument", "Format Document" },
		{ "editor.action.formatSelection", "Format Selection" },
		{ "editor.action.commentLine", "Toggle Line Comment" },
		{ "editor.action.blockComment", "Toggle Block Comment" },
		{ "editor.action.revealDefinition", "Go to Definition" },
		{ "editor.action.goToReferences", "Find All References" },
		{ "editor.action.rename", "Rename Symbol" },
		{ "editor.action.triggerSuggest", "Trigger Suggest" },
		{ "editor.action.inlineSuggest.trigger", "Trigger Inline Suggestion" },
		{ "editor.action.organizeImports", "Organize Imports" },
		{ "editor.action.quickFix", "Quick Fix" },
		{ "editor.action.selectAll", "Select All" },
		{ "editor.action.sortLinesAscending", "Sort Lines Ascending" },
		{ "editor.action.sortLinesDescending", "Sort Lines Descending" },
		{ "editor.action.transformToUppercase", "Transform to Uppercase" },
		{ "editor.action.transformToLowercase", "Transform to Lowercase" },
		{ "editor.action.trimTrailingWhitespace", "Trim Trailing Whitespace" },
		{ "editor.fold", "Fold" },
		{ "editor.unfold", "Unfold" },
		{ "editor.foldAll", "Fold All" },
		{ "editor.unfoldAll", "Unfold All" },
		{ "undo", "Undo" },
		{ "redo", "Redo" },
		{ "actions.find", "Find" },
		{ "workbench.action.findInFiles", "Find in Files" },
		{ "git.commit", "Git: Commit…" },
		{ "git.pull", "Git: Pull" },
		{ "git.push", "Git: Push" },
		{ "git.sync", "Git: Sync (Pull and Push)" },
		{ "workbench.action.debug.start", "Start Debugging / Continue" },
		{ "workbench.action.debug.run", "Run Without Debugging" },
		{ "workbench.action.tasks.runTask", "Run Task…" },
		{ "workbench.action.tasks.build", "Run Build Task" },
	};
	return map.value(id);
}

} // namespace

// ---------------------------------------------------------------- setup

void MainWindow::setupExtensions()
{
	auto &manager = ExtensionManager::instance();

	// The Extensions view, after RYTE's own side bar views.
	m_extensionsPanel = new ExtensionsPanel(m_sideStack);
	m_extensionsPanelIndex = m_activityBar->addItem(QStringLiteral("extensions"), tr("Extensions (Ctrl+Shift+X)"));
	m_sideStack->insertWidget(m_extensionsPanelIndex, m_extensionsPanel);
	connect(m_extensionsPanel, &ExtensionsPanel::detailsRequested, this, &MainWindow::openExtensionDetails);
	connect(m_extensionsPanel, &ExtensionsPanel::actionRequested, this, &MainWindow::runExtensionAction);
	connect(m_extensionsPanel, &ExtensionsPanel::message, this, [this](const QString &text, bool error) { notify(text, error ? Toast::Error : Toast::Success); });

	// Output channels: the Output tab gets a channel picker.
	const int outputIndex = m_bottomTabs->indexOf(m_output);
	if (outputIndex >= 0) {
		const QIcon icon = m_bottomTabs->tabIcon(outputIndex);
		const QString text = m_bottomTabs->tabText(outputIndex);
		m_bottomTabs->removeTab(outputIndex);
		auto *box = new QWidget(m_bottomTabs);
		auto *v = new QVBoxLayout(box);
		v->setContentsMargins(0, 2, 0, 0);
		v->setSpacing(2);
		auto *row = new QHBoxLayout;
		row->setContentsMargins(4, 0, 4, 0);
		m_outputChannel = new QComboBox(box);
		m_outputChannel->setMinimumWidth(200);
		m_outputChannel->addItem(tr("RYTE"), QString());
		auto *clear = new QToolButton(box);
		clear->setIcon(RYTE_THEME.icon(QStringLiteral("trash")));
		clear->setToolTip(tr("Clear Output"));
		clear->setAutoRaise(true);
		row->addStretch();
		row->addWidget(m_outputChannel);
		row->addWidget(clear);
		v->addLayout(row);
		m_outputStack = new QStackedWidget(box);
		m_output->setParent(m_outputStack);
		m_outputStack->addWidget(m_output);
		v->addWidget(m_outputStack, 1);
		m_bottomTabs->insertTab(outputIndex, box, icon, text);
		connect(m_outputChannel, &QComboBox::currentIndexChanged, this, [this](int i) {
			const QString key = m_outputChannel->itemData(i).toString();
			m_outputStack->setCurrentWidget(key.isEmpty() ? m_output : m_outputChannels.value(key, m_output));
		});
		connect(clear, &QToolButton::clicked, this, [this] {
			if (auto *edit = qobject_cast<QPlainTextEdit *>(m_outputStack->currentWidget())) {
				edit->clear();
			}
		});
	}
	connect(&manager, &ExtensionManager::output, this,
		[this](const QString &extension, const QString &channel, const QString &text, bool newline, bool clear, bool show) {
			Q_UNUSED(extension)
			appendExtensionOutput(channel, text, newline, clear, show);
		});
	connect(&manager, &ExtensionManager::log, this, [this](const QString &level, const QString &extension, const QString &message) {
		appendExtensionOutput(tr("Extension Host"), QStringLiteral("[%1]%2 %3").arg(level, extension.isEmpty() ? QString() : QStringLiteral(" [%1]").arg(extension), message),
			true, false, false);
		if (level == QLatin1String("error") && Settings::boolValue("extensions.enabled")) {
			// Errors in code being developed are worth seeing right away.
			const ExtensionInfo *e = ExtensionManager::instance().find(extension);
			if (e && e->location == ExtensionInfo::Development) {
				notify(QStringLiteral("%1: %2").arg(e->manifest.displayName, message.section(QLatin1Char('\n'), 0, 0)), Toast::Error);
			}
		}
	});
	connect(&manager, &ExtensionManager::restartRequired, this, [this](const QString &reason) { notify(reason, Toast::Warning); });
	connect(&manager, &ExtensionManager::contributionsChanged, this, &MainWindow::rebuildExtensionContributions);
	connect(&manager, &ExtensionManager::commandsRegistered, this, [] {});

	// Status bar message from extensions.
	m_extensionMessage = new QLabel(m_statusBar);
	m_extensionMessage->hide();
	if (auto *layout = qobject_cast<QHBoxLayout *>(m_statusBar->layout())) {
		layout->insertWidget(layout->indexOf(m_debugStatus) + 1, m_extensionMessage);
	}
	m_extensionMessageTimer.setSingleShot(true);
	connect(&m_extensionMessageTimer, &QTimer::timeout, m_extensionMessage, &QLabel::hide);

	manager.setUiHandler([this](const QString &method, const QJsonObject &params, const ExtensionHost::Reply &reply) {
		return handleExtensionRequest(method, params, reply);
	});
	manager.setPermissionPrompt([this](const ExtensionInfo &e, const QString &permission, const QString &detail) {
		QString what;
		if (permission == QLatin1String("network")) {
			what = tr("connect to the internet (%1)").arg(detail);
		} else if (permission == QLatin1String("process")) {
			what = tr("run programs on this computer (%1)").arg(detail);
		} else {
			what = tr("read or change files outside the workspace (%1)").arg(detail);
		}
		QMessageBox box(QMessageBox::Question, tr("Extension permission"),
			tr("The extension \"%1\" (%2) wants to %3.").arg(e.manifest.displayName, e.manifest.id, what), QMessageBox::NoButton, this);
		box.setInformativeText(tr("Allow only extensions you trust. You can change this later by reinstalling the extension."));
		QPushButton *allow = box.addButton(tr("Allow"), QMessageBox::AcceptRole);
		box.addButton(tr("Deny"), QMessageBox::RejectRole);
		box.exec();
		return box.clickedButton() == static_cast<QAbstractButton *>(allow);
	});
	manager.setContextProvider([this](const QString &key) { return extensionContextKey(key); });

	CodeEditor::contextMenuHook = [this](CodeEditor *editor, QMenu *menu) {
		m_menuContext.clear();
		m_menuContext.insert(QStringLiteral("resourcePath"), editor->filePath());
		populateExtensionMenu(menu, QStringLiteral("editor/context"), QJsonArray { QDir::toNativeSeparators(editor->filePath()) });
	};
	ExplorerPanel::contextMenuHook = [this](QMenu *menu, const QString &path, bool folder) {
		m_menuContext.clear();
		const QFileInfo info(path);
		m_menuContext.insert(QStringLiteral("resourcePath"), path);
		m_menuContext.insert(QStringLiteral("resourceFilename"), info.fileName());
		m_menuContext.insert(QStringLiteral("resourceExtname"), info.suffix().isEmpty() ? QString() : QStringLiteral(".") + info.suffix());
		m_menuContext.insert(QStringLiteral("resourceLangId"), folder ? QString() : Languages::forFile(path).id);
		m_menuContext.insert(QStringLiteral("explorerResourceIsFolder"), folder);
		m_menuContext.insert(QStringLiteral("resourceDirname"), info.absolutePath());
		populateExtensionMenu(menu, QStringLiteral("explorer/context"), QJsonArray { QDir::toNativeSeparators(path) });
		m_menuContext.clear();
	};

	// The Extensions menu, before Help.
	QMenuBar *bar = menuBar();
	auto *menu = new QMenu(tr("E&xtensions"), bar);
	QAction *helpMenu = nullptr;
	for (QAction *a : bar->actions()) {
		if (a->menu() && a->text() == tr("&Help")) {
			helpMenu = a;
		}
	}
	bar->insertMenu(helpMenu, menu);
	addCommand(menu, QT_TR_NOOP("Extensions"), QKeySequence(tr("Ctrl+Shift+X")), [this] { showExtensionsPanel(); }, QStringLiteral("extensions"));
	menu->addSeparator();
	addCommand(menu, QT_TR_NOOP("Extensions: New Extension…"), QKeySequence(), [this] { newExtension(); }, QStringLiteral("plus"));
	addCommand(menu, QT_TR_NOOP("Extensions: Install from File…"), QKeySequence(), [this] { runExtensionAction(QStringLiteral("installFile")); }, QStringLiteral("download"));
	addCommand(menu, QT_TR_NOOP("Extensions: Install from Folder…"), QKeySequence(), [this] { runExtensionAction(QStringLiteral("installFolder")); });
	addCommand(menu, QT_TR_NOOP("Extensions: Install from Download Link…"), QKeySequence(), [this] { runExtensionAction(QStringLiteral("installUrl")); });
	addCommand(menu, QT_TR_NOOP("Extensions: Add Development Folder…"), QKeySequence(), [this] { runExtensionAction(QStringLiteral("addDevelopmentFolder")); }, QStringLiteral("folder-open"));
	addCommand(menu, QT_TR_NOOP("Extensions: Package Extension…"), QKeySequence(), [this] { packageExtension(); }, QStringLiteral("package"));
	menu->addSeparator();
	addCommand(menu, QT_TR_NOOP("Reload Extensions"), QKeySequence(), [] { ExtensionManager::instance().reload(); }, QStringLiteral("refresh"));
	addCommand(menu, QT_TR_NOOP("Extensions: Show Extension Host Log"), QKeySequence(), [this] { runExtensionAction(QStringLiteral("log")); }, QStringLiteral("info"));
	addCommand(menu, QT_TR_NOOP("Extensions: Open Extensions Folder"), QKeySequence(), [this] { runExtensionAction(QStringLiteral("openFolder")); }, QStringLiteral("folder"));

	rebuildExtensionContributions();
	connect(&ExtensionManager::instance(), &ExtensionManager::extensionsChanged, this, [this] { pruneStudioExtensions(); });
}

void MainWindow::showExtensionsPanel()
{
	showSidePanel(m_extensionsPanelIndex);
	m_extensionsPanel->focusSearch();
}

void MainWindow::openExtensionDetails(const QString &id)
{
	for (EditorTab *tab : allTabs()) {
		if (auto *d = qobject_cast<ExtensionDetails *>(tab); d && d->extensionId() == id) {
			if (QTabWidget *g = groupOf(d)) {
				setActiveGroup(g);
				g->setCurrentWidget(d);
			}
			return;
		}
	}
	auto *details = new ExtensionDetails(id);
	connect(details, &ExtensionDetails::message, this, [this](const QString &text, bool error) { notify(text, error ? Toast::Error : Toast::Success); });
	connect(details, &ExtensionDetails::settingsRequested, this, [this](const QString &extId) { runExtensionAction(QStringLiteral("settings:") + extId); });
	connect(details, &ExtensionDetails::titleChanged, this, [this, details] { updateTabTitle(details); });
	addTab(details);
}

void MainWindow::appendExtensionOutput(const QString &channel, const QString &text, bool newline, bool clear, bool show)
{
	if (!m_outputStack) {
		return;
	}
	QPlainTextEdit *edit = m_outputChannels.value(channel);
	if (!edit) {
		edit = new QPlainTextEdit(m_outputStack);
		edit->setReadOnly(true);
		edit->setFrameShape(QFrame::NoFrame);
		edit->setMaximumBlockCount(10000);
		edit->setStyleSheet(QStringLiteral("background: transparent;"));
		edit->setFont(RYTE_THEME.editorFont());
		m_outputStack->addWidget(edit);
		m_outputChannels.insert(channel, edit);
		m_outputChannel->addItem(channel, channel);
	}
	if (clear) {
		edit->clear();
	}
	if (!text.isEmpty()) {
		QTextCursor c(edit->document());
		c.movePosition(QTextCursor::End);
		c.insertText(newline ? text + QLatin1Char('\n') : text);
		edit->verticalScrollBar()->setValue(edit->verticalScrollBar()->maximum());
	}
	if (show) {
		m_outputChannel->setCurrentIndex(m_outputChannel->findData(channel));
		showBottomTab(m_bottomTabs->indexOf(m_outputStack->parentWidget()));
	}
}

// ---------------------------------------------------------------- contributions

void MainWindow::rebuildExtensionContributions()
{
	auto &manager = ExtensionManager::instance();
	// Commands
	for (QAction *a : std::as_const(m_extensionActions)) {
		m_commands.removeAll(a);
		removeAction(a);
		a->deleteLater();
	}
	m_extensionActions.clear();
	QSet<QString> hidden; // menus.commandPalette entries with a false when
	for (const ExtensionInfo &e : manager.extensions()) {
		for (const ExtensionMenuItem &m : e.manifest.menus) {
			if (m.menu == QLatin1String("commandPalette") && m.when.trimmed() == QLatin1String("false")) {
				hidden << m.command;
			}
		}
	}
#ifdef Q_OS_MACOS
	const bool mac = true;
#else
	const bool mac = false;
#endif
	for (const ExtensionInfo &e : manager.extensions()) {
		if (!e.enabled || !e.error.isEmpty()) {
			continue;
		}
		for (const ExtensionCommand &c : e.manifest.commands) {
			auto *action = new QAction(c.category.isEmpty() ? c.title : c.category + QStringLiteral(": ") + c.title, this);
			action->setProperty("commandId", c.command);
			action->setProperty("extension", e.manifest.id);
			action->setShortcutContext(Qt::ApplicationShortcut);
			action->setData(c.icon.isEmpty() ? QStringLiteral("extensions") : c.icon);
			if (hidden.contains(c.command)) {
				action->setProperty("paletteHidden", true);
			}
			QList<QKeySequence> keys;
			QStringList whens;
			QJsonArray args;
			for (const ExtensionKeybinding &k : e.manifest.keybindings) {
				const QString key = mac && !k.mac.isEmpty() ? k.mac : k.key;
				if (k.command == c.command && !key.isEmpty()) {
					keys << QKeySequence(keyText(key));
					whens << k.when;
					if (k.args.isArray()) {
						args = k.args.toArray();
					} else if (!k.args.isUndefined() && !k.args.isNull()) {
						args = QJsonArray { k.args };
					}
				}
			}
			action->setProperty("defaultKeys", QVariant::fromValue(keys));
			const QString command = c.command;
			const QString enablement = c.enablement;
			connect(action, &QAction::triggered, this, [this, command, enablement, whens, args, action] {
				auto &manager = ExtensionManager::instance();
				// A key whose when-clause does not hold goes to the RYTE command with the same key.
				if (!action->property("fromPalette").toBool() && !whens.isEmpty()
					&& std::none_of(whens.cbegin(), whens.cend(), [&manager](const QString &w) { return manager.when(w); })) {
					for (QAction *other : std::as_const(m_commands)) {
						if (other != action && !other->property("extension").isValid()) {
							for (const QKeySequence &k : action->shortcuts()) {
								if (other->shortcuts().contains(k)) {
									other->trigger();
									return;
								}
							}
						}
					}
					return;
				}
				if (!enablement.isEmpty() && !manager.when(enablement)) {
					return;
				}
				manager.executeCommand(command, args, [this, command](const QJsonValue &, const QString &error) {
					if (!error.isEmpty()) {
						notify(tr("%1: %2").arg(command, error), Toast::Error);
					}
				});
			});
			addAction(action);
			m_commands << action;
			m_extensionActions << action;
			Keybindings::apply(action);
		}
	}

	// Views: containers on the activity bar, sections in the Explorer, panel tabs.
	for (const QPointer<QWidget> &w : std::as_const(m_extensionSections)) {
		if (w) {
			if (int i = m_bottomTabs->indexOf(w); i >= 0) {
				m_bottomTabs->removeTab(i);
			}
			w->deleteLater();
		}
	}
	m_extensionSections.clear();
	m_extensionTrees.clear();
	QSet<QString> liveContainers;
	const auto makeTree = [this](const ExtensionInfo &e, const ExtensionView &view, QWidget **titleActions) {
		auto *tree = new ExtensionTreeView(view.id);
		m_extensionTrees.insert(view.id, tree);
		connect(tree, &ExtensionTreeView::contextMenuRequested, this,
			[this](const QString &viewId, const QString &contextValue, const QString &handle, const QPoint &global) {
				QMenu menu(this);
				m_menuContext.clear();
				m_menuContext.insert(QStringLiteral("view"), viewId);
				m_menuContext.insert(QStringLiteral("viewItem"), contextValue);
				// The command gets the tree element, as in VS Code.
				populateExtensionMenu(&menu, QStringLiteral("view/item/context"), {}, [viewId, handle](const QString &command) {
					ExtensionManager::instance().treeExecute(viewId, handle, command, {});
				});
				m_menuContext.clear();
				if (!menu.isEmpty()) {
					menu.exec(global);
				}
			});
		// view/title: buttons beside the view's name.
		auto *actions = new QWidget;
		auto *h = new QHBoxLayout(actions);
		h->setContentsMargins(0, 0, 0, 0);
		h->setSpacing(0);
		auto &manager = ExtensionManager::instance();
		for (const ExtensionInfo &owner : manager.extensions()) {
			for (const ExtensionMenuItem &m : owner.manifest.menus) {
				if (m.menu != QLatin1String("view/title")) {
					continue;
				}
				m_menuContext.clear();
				m_menuContext.insert(QStringLiteral("view"), view.id);
				const bool show = manager.when(m.when);
				m_menuContext.clear();
				if (!show) {
					continue;
				}
				QString title = m.command;
				QString icon;
				for (const ExtensionCommand &c : owner.manifest.commands) {
					if (c.command == m.command) {
						title = c.title;
						icon = c.icon;
					}
				}
				auto *b = new QToolButton(actions);
				b->setAutoRaise(true);
				b->setToolTip(title);
				if (!icon.isEmpty()) {
					b->setIcon(RYTE_THEME.icon(icon));
				} else {
					b->setText(title);
				}
				const QString command = m.command;
				connect(b, &QToolButton::clicked, this, [this, command] { executeAnyCommand(command, {}, {}); });
				h->addWidget(b);
			}
		}
		auto *refresh = new QToolButton(actions);
		refresh->setAutoRaise(true);
		refresh->setIcon(RYTE_THEME.icon(QStringLiteral("refresh")));
		refresh->setToolTip(tr("Refresh"));
		connect(refresh, &QToolButton::clicked, tree, &ExtensionTreeView::reload);
		h->addWidget(refresh);
		*titleActions = actions;
		Q_UNUSED(e)
		return tree;
	};
	for (const ExtensionInfo &e : manager.extensions()) {
		if (!e.enabled || !e.error.isEmpty()) {
			continue;
		}
		const ExtensionManifest &m = e.manifest;
		for (const ExtensionViewContainer &c : m.viewContainers) {
			QList<ExtensionView> views;
			for (const ExtensionView &v : m.views) {
				if (v.container == c.id && v.type == QLatin1String("tree")) {
					views << v;
				}
			}
			if (views.isEmpty()) {
				continue;
			}
			auto *page = new ExtensionViewPage(c.title);
			for (const ExtensionView &v : std::as_const(views)) {
				QWidget *actions = nullptr;
				ExtensionTreeView *tree = makeTree(e, v, &actions);
				page->addView(v.id, v.name, tree, actions);
			}
			if (c.location == QLatin1String("panel")) {
				m_bottomTabs->addTab(page, RYTE_THEME.icon(c.icon.isEmpty() ? QStringLiteral("extensions") : c.icon), c.title);
				m_extensionSections << page;
				continue;
			}
			const QString key = m.id + QLatin1Char('/') + c.id;
			liveContainers << key;
			ExtensionContainer &slot = m_extensionContainers[key];
			if (slot.index < 0) {
				slot.index = m_activityBar->addItem(c.icon.isEmpty() ? QStringLiteral("extensions") : c.icon, c.title);
				m_sideStack->insertWidget(slot.index, page);
			} else {
				if (slot.page) {
					m_sideStack->removeWidget(slot.page);
					slot.page->deleteLater();
				}
				m_sideStack->insertWidget(slot.index, page);
				m_activityBar->setItem(slot.index, c.icon.isEmpty() ? QStringLiteral("extensions") : c.icon, c.title);
				m_activityBar->setItemVisible(slot.index, true);
			}
			slot.page = page;
			const QStringList viewIds = [&views] {
				QStringList ids;
				for (const ExtensionView &v : views) {
					ids << v.id;
				}
				return ids;
			}();
			connect(m_activityBar, &ActivityBar::currentChanged, page, [index = slot.index, viewIds](int current) {
				if (current == index) {
					for (const QString &id : viewIds) {
						ExtensionManager::instance().viewOpened(id);
					}
				}
			});
		}
		// Views in RYTE's own containers (explorer, scm, debug, test): Explorer sections.
		for (const ExtensionView &v : m.views) {
			bool own = false;
			for (const ExtensionViewContainer &c : m.viewContainers) {
				own = own || c.id == v.container;
			}
			if (own || v.type != QLatin1String("tree")) {
				continue;
			}
			QWidget *actions = nullptr;
			ExtensionTreeView *tree = makeTree(e, v, &actions);
			auto *box = new QWidget;
			auto *bv = new QVBoxLayout(box);
			bv->setContentsMargins(0, 0, 0, 0);
			bv->setSpacing(0);
			if (actions) {
				auto *row = new QHBoxLayout;
				row->addStretch();
				row->addWidget(actions);
				bv->addLayout(row);
			}
			bv->addWidget(tree, 1);
			QWidget *header = m_explorer->addSection(QStringLiteral("ext.") + v.id, v.name.toUpper(), box, false, 200);
			m_extensionSections << header << box;
		}
	}
	for (auto it = m_extensionContainers.begin(); it != m_extensionContainers.end(); ++it) {
		if (!liveContainers.contains(it.key())) {
			m_activityBar->setItemVisible(it->index, false);
			if (it->page) {
				m_sideStack->removeWidget(it->page);
				it->page->deleteLater();
				// Keep the stack indices aligned with the activity bar.
				auto *placeholder = new QWidget;
				m_sideStack->insertWidget(it->index, placeholder);
				it->page = placeholder;
			}
			if (m_sideStack->currentIndex() == it->index) {
				showSidePanel(0);
			}
		}
	}
}

void MainWindow::populateExtensionMenu(QMenu *menu, const QString &menuId, const QJsonArray &args, const std::function<void(const QString &)> &run)
{
	auto &manager = ExtensionManager::instance();
	struct Entry {
		QString group;
		QString title;
		QString command;
		QString icon;
	};
	QList<Entry> entries;
	for (const ExtensionInfo &e : manager.extensions()) {
		if (!e.enabled || !e.error.isEmpty()) {
			continue;
		}
		for (const ExtensionMenuItem &m : e.manifest.menus) {
			if (m.menu != menuId || !manager.when(m.when)) {
				continue;
			}
			Entry entry { m.group, m.command, m.command, QString() };
			for (const ExtensionCommand &c : e.manifest.commands) {
				if (c.command == m.command) {
					entry.title = c.category.isEmpty() ? c.title : c.title;
					entry.icon = c.icon;
					if (!c.enablement.isEmpty() && !manager.when(c.enablement)) {
						entry.command.clear();
					}
				}
			}
			if (m.group == QLatin1String("inline")) {
				continue; // inline buttons are not shown in menus
			}
			entries << entry;
		}
	}
	if (entries.isEmpty()) {
		return;
	}
	// Groups "1_modification@2": by group name, then order.
	std::stable_sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
		const QString ga = a.group.section(QLatin1Char('@'), 0, 0);
		const QString gb = b.group.section(QLatin1Char('@'), 0, 0);
		if (ga != gb) {
			return ga < gb;
		}
		return a.group.section(QLatin1Char('@'), 1).toInt() < b.group.section(QLatin1Char('@'), 1).toInt();
	});
	menu->addSeparator();
	QString lastGroup = entries.first().group.section(QLatin1Char('@'), 0, 0);
	for (const Entry &entry : std::as_const(entries)) {
		const QString group = entry.group.section(QLatin1Char('@'), 0, 0);
		if (group != lastGroup) {
			menu->addSeparator();
			lastGroup = group;
		}
		QAction *a = menu->addAction(entry.icon.isEmpty() ? QIcon() : RYTE_THEME.icon(entry.icon), entry.title);
		a->setEnabled(!entry.command.isEmpty());
		const QString command = entry.command;
		connect(a, &QAction::triggered, this, [this, command, args, run] {
			if (run) {
				run(command);
			} else {
				executeAnyCommand(command, args, {});
			}
		});
	}
}

QVariant MainWindow::extensionContextKey(const QString &key) const
{
	if (m_menuContext.contains(key)) {
		return m_menuContext.value(key);
	}
	if (m_extensionContext.contains(key)) {
		return m_extensionContext.value(key);
	}
	CodeEditorTab *code = currentCodeTab();
	CodeEditor *editor = code ? code->editor() : nullptr;
	if (key == QLatin1String("editorTextFocus") || key == QLatin1String("editorFocus") || key == QLatin1String("textInputFocus")) {
		return editor && editor->hasFocus();
	}
	if (key == QLatin1String("editorIsOpen") || key == QLatin1String("activeEditor")) {
		return code != nullptr ? QVariant(key == QLatin1String("activeEditor") ? QStringLiteral("workbench.editors.files.textFileEditor") : QStringLiteral("true")) : QVariant(false);
	}
	if (key == QLatin1String("editorLangId") || key == QLatin1String("resourceLangId")) {
		return editor ? editor->language().id : QString();
	}
	if (key == QLatin1String("editorHasSelection")) {
		return editor && editor->textCursor().hasSelection();
	}
	if (key == QLatin1String("editorHasMultipleSelections")) {
		return editor && editor->cursorCount() > 1;
	}
	if (key == QLatin1String("editorReadonly")) {
		return editor && editor->isReadOnly();
	}
	if (key == QLatin1String("isInDiffEditor")) {
		return false;
	}
	const QString path = m_menuContext.value(QStringLiteral("resourcePath"), code ? code->filePath() : QString()).toString();
	const QFileInfo info(path);
	if (key == QLatin1String("resourceFilename")) {
		return info.fileName();
	}
	if (key == QLatin1String("resourceExtname")) {
		return info.suffix().isEmpty() ? QString() : QStringLiteral(".") + info.suffix();
	}
	if (key == QLatin1String("resourcePath") || key == QLatin1String("resource")) {
		return path;
	}
	if (key == QLatin1String("resourceDirname")) {
		return path.isEmpty() ? QString() : info.absolutePath();
	}
	if (key == QLatin1String("resourceScheme")) {
		return path.isEmpty() ? QStringLiteral("untitled") : QStringLiteral("file");
	}
	if (key == QLatin1String("isFileSystemResource")) {
		return !path.isEmpty();
	}
	if (key == QLatin1String("sideBarVisible")) {
		return m_sidebarVisible;
	}
	if (key == QLatin1String("panelVisible")) {
		return m_panelVisible;
	}
	if (key == QLatin1String("activeViewlet")) {
		return m_sideStack->currentIndex() == m_extensionsPanelIndex ? QStringLiteral("workbench.view.extensions") : QStringLiteral("workbench.view.explorer");
	}
	return QVariant();
}

// ---------------------------------------------------------------- editors

QString MainWindow::extensionPathOf(CodeEditorTab *tab) const
{
	if (!tab) {
		return QString();
	}
	return tab->filePath().isEmpty() ? QStringLiteral("untitled:") + tab->title() : QDir::toNativeSeparators(tab->filePath());
}

CodeEditorTab *MainWindow::codeTabForPath(const QString &path) const
{
	if (path.startsWith(QLatin1String("untitled:"))) {
		const QString title = path.mid(9);
		for (EditorTab *tab : allTabs()) {
			auto *code = qobject_cast<CodeEditorTab *>(tab);
			if (code && code->filePath().isEmpty() && code->title() == title) {
				return code;
			}
		}
		return nullptr;
	}
	const QString wanted = normPath(path);
	CodeEditorTab *fallback = nullptr;
	for (EditorTab *tab : allTabs()) {
		auto *code = qobject_cast<CodeEditorTab *>(tab);
		if (code && !code->filePath().isEmpty() && CodeEditorTab::samePath(code->filePath(), wanted)) {
			if (code == currentCodeTab()) {
				return code;
			}
			fallback = fallback ? fallback : code;
		}
	}
	return fallback;
}

QJsonObject MainWindow::extensionEditorState(CodeEditorTab *tab) const
{
	if (!tab) {
		return {};
	}
	CodeEditor *e = tab->editor();
	const QTextCursor c = e->textCursor();
	return QJsonObject {
		{ "path", extensionPathOf(tab) },
		{ "languageId", e->language().id },
		{ "version", e->document()->revision() },
		{ "untitled", tab->filePath().isEmpty() },
		{ "dirty", tab->isModified() },
		{ "tabSize", Settings::intValue("editor.tabSize", e->language().id) },
		{ "insertSpaces", Settings::boolValue("editor.insertSpaces", e->language().id) },
		{ "selections", QJsonArray { QJsonObject { { "anchor", cursorPos(c, c.anchor()) }, { "active", cursorPos(c, c.position()) } } } },
	};
}

void MainWindow::wireExtensionEditorEvents(CodeEditorTab *tab)
{
	auto &manager = ExtensionManager::instance();
	CodeEditor *editor = tab->editor();
	manager.languageOpened(editor->language().id);
	QPointer<CodeEditorTab> guard(tab);
	if (manager.host()->isReady()) {
		manager.sendEvent(QStringLiteral("documentOpened"), extensionEditorState(tab));
	}
	auto *changed = new QTimer(tab);
	changed->setSingleShot(true);
	changed->setInterval(250);
	connect(changed, &QTimer::timeout, this, [this, guard] {
		if (guard && ExtensionManager::instance().host()->isReady()) {
			ExtensionManager::instance().sendEvent(QStringLiteral("documentChanged"), extensionEditorState(guard));
		}
	});
	connect(editor->document(), &QTextDocument::contentsChanged, changed, qOverload<>(&QTimer::start));
	auto *selection = new QTimer(tab);
	selection->setSingleShot(true);
	selection->setInterval(120);
	connect(selection, &QTimer::timeout, this, [this, guard] {
		if (guard && guard == currentCodeTab() && ExtensionManager::instance().host()->isReady()) {
			ExtensionManager::instance().sendEvent(QStringLiteral("selection"), extensionEditorState(guard));
		}
	});
	connect(editor, &QPlainTextEdit::cursorPositionChanged, selection, qOverload<>(&QTimer::start));
	connect(editor->document(), &QTextDocument::modificationChanged, this, [this, guard](bool modified) {
		if (!modified && guard && !guard->filePath().isEmpty() && ExtensionManager::instance().host()->isReady()) {
			ExtensionManager::instance().sendEvent(QStringLiteral("documentSaved"), extensionEditorState(guard));
		}
	});
	const QString path = extensionPathOf(tab);
	connect(tab, &QObject::destroyed, this, [path] {
		if (ExtensionManager::instance().host()->isReady()) {
			ExtensionManager::instance().sendEvent(QStringLiteral("documentClosed"), QJsonObject { { "path", path } });
		}
	});
}

// ---------------------------------------------------------------- commands

void MainWindow::executeAnyCommand(const QString &command, const QJsonArray &args, const ExtensionReply &reply)
{
	auto &manager = ExtensionManager::instance();
	const auto done = [reply](const QJsonValue &result, const QString &error) {
		if (reply) {
			reply(result, error);
		}
	};
	if (manager.ownsCommand(command)) {
		manager.executeCommand(command, args, [this, done, command, quiet = bool(reply)](const QJsonValue &result, const QString &error) {
			if (!error.isEmpty() && !quiet) {
				notify(tr("%1: %2").arg(command, error), Toast::Error);
			}
			done(result, error);
		});
		return;
	}
	// Built-in commands extensions use often.
	if (command == QLatin1String("setContext")) {
		m_extensionContext.insert(args.at(0).toString(), args.at(1).toVariant());
		return done(QJsonValue(), QString());
	}
	if (command == QLatin1String("vscode.open") || command == QLatin1String("ryte.open")) {
		QString path = args.at(0).isObject() ? args.at(0).toObject().value(QStringLiteral("fsPath")).toString() : args.at(0).toString();
		if (path.startsWith(QLatin1String("http://")) || path.startsWith(QLatin1String("https://"))) {
			QDesktopServices::openUrl(QUrl(path));
		} else {
			openFile(normPath(path));
		}
		return done(QJsonValue(), QString());
	}
	if (command == QLatin1String("revealInExplorer") || command == QLatin1String("revealFileInOS")) {
		const QString path = normPath(args.at(0).toString());
		if (command == QLatin1String("revealFileInOS")) {
			QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
		} else {
			m_explorer->revealFile(path);
			showSidePanel(0);
		}
		return done(QJsonValue(), QString());
	}
	if (command == QLatin1String("workbench.action.openSettings") && args.size() > 0) {
		openSettings();
		for (EditorTab *tab : allTabs()) {
			if (auto *page = qobject_cast<SettingsPage *>(tab)) {
				page->search(args.at(0).toString());
			}
		}
		return done(QJsonValue(), QString());
	}
	if (command == QLatin1String("workbench.extensions.search") || command == QLatin1String("workbench.extensions.action.showExtensionsWithIds")) {
		showExtensionsPanel();
		m_extensionsPanel->setSearch(args.at(0).isArray() ? args.at(0).toArray().at(0).toString() : args.at(0).toString());
		return done(QJsonValue(), QString());
	}
	QString id = ryteCommandFor(command);
	if (id.isEmpty()) {
		id = command;
	}
	for (QAction *a : std::as_const(m_commands)) {
		if (a->property("commandId").toString() == id) {
			a->trigger();
			return done(QJsonValue(), QString());
		}
	}
	done(QJsonValue(), tr("command '%1' not found").arg(command));
}

// ---------------------------------------------------------------- actions

void MainWindow::runExtensionAction(const QString &action)
{
	auto &manager = ExtensionManager::instance();
	if (action == QLatin1String("new")) {
		newExtension();
	} else if (action == QLatin1String("installFile")) {
		const QString file = QFileDialog::getOpenFileName(this, tr("Install Extension"), QDir::homePath(), tr("Extensions (*.rytex *.vsix *.zip)"));
		if (file.isEmpty()) {
			return;
		}
		QString id;
		QString error;
		if (manager.install(file, &id, &error)) {
			notify(tr("Installed %1.").arg(id), Toast::Success);
			openExtensionDetails(id);
		} else {
			notify(error, Toast::Error);
		}
	} else if (action == QLatin1String("installUrl")) {
		// A .rytex / .vsix you published yourself (e.g. a GitHub release asset).
		bool accepted = false;
		const QString text = QInputDialog::getText(this, tr("Install from Download Link"), tr("Address of the extension file (.rytex or .vsix):"),
			QLineEdit::Normal, QString(), &accepted).trimmed();
		if (!accepted || text.isEmpty()) {
			return;
		}
		const QUrl url(text);
		if (!url.isValid() || (url.scheme() != QLatin1String("https") && url.scheme() != QLatin1String("http"))) {
			notify(tr("Enter an http or https address."), Toast::Error);
			return;
		}
		notify(tr("Downloading %1…").arg(url.fileName().isEmpty() ? url.host() : url.fileName()));
		QPointer<MainWindow> self(this);
		manager.installFromUrl(url, [self](bool ok, const QString &result) {
			if (!self) {
				return;
			}
			if (ok) {
				self->notify(tr("Installed %1.").arg(result), Toast::Success);
				self->openExtensionDetails(result);
			} else {
				self->notify(tr("Could not install: %1").arg(result), Toast::Error);
			}
		});
	} else if (action == QLatin1String("installFolder")) {
		const QString folder = QFileDialog::getExistingDirectory(this, tr("Install Extension from Folder"), m_root.isEmpty() ? QDir::homePath() : m_root);
		if (folder.isEmpty()) {
			return;
		}
		QString id;
		QString error;
		if (manager.install(folder, &id, &error)) {
			notify(tr("Installed %1.").arg(id), Toast::Success);
		} else {
			notify(error, Toast::Error);
		}
	} else if (action == QLatin1String("addDevelopmentFolder")) {
		const QString folder = QFileDialog::getExistingDirectory(this, tr("Add Development Folder"), m_root.isEmpty() ? QDir::homePath() : m_root);
		if (folder.isEmpty()) {
			return;
		}
		if (ExtensionManifest::manifestFile(folder).isEmpty()) {
			notify(tr("%1 has no ryte-extension.json or package.json.").arg(QDir::toNativeSeparators(folder)), Toast::Error);
			return;
		}
		manager.addDevelopmentFolder(folder);
		notify(tr("Loaded the extension in %1. It reloads whenever its files change.").arg(QFileInfo(folder).fileName()), Toast::Success);
	} else if (action == QLatin1String("package")) {
		packageExtension();
	} else if (action.startsWith(QLatin1String("package:"))) {
		packageExtension(action.mid(8));
	} else if (action == QLatin1String("reload")) {
		manager.reload();
		notify(tr("Extensions reloaded."), Toast::Success);
	} else if (action == QLatin1String("log")) {
		appendExtensionOutput(tr("Extension Host"), QString(), false, false, true);
	} else if (action == QLatin1String("openFolder")) {
		QDir().mkpath(ExtensionManager::extensionsDir());
		QDesktopServices::openUrl(QUrl::fromLocalFile(ExtensionManager::extensionsDir()));
	} else if (action.startsWith(QLatin1String("settings:"))) {
		const ExtensionInfo *e = manager.find(action.mid(9));
		QString query;
		if (e) {
			for (const QJsonValue &v : e->manifest.configuration) {
				const QJsonObject props = v.toObject().value(QStringLiteral("properties")).toObject();
				if (!props.isEmpty()) {
					query = props.keys().first().section(QLatin1Char('.'), 0, 0) + QLatin1Char('.');
					break;
				}
			}
		}
		openSettings();
		for (EditorTab *tab : allTabs()) {
			if (auto *page = qobject_cast<SettingsPage *>(tab)) {
				page->search(query);
			}
		}
	}
}

void MainWindow::newExtension()
{
	NewExtensionDialog dialog(this);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	QDir().mkpath(dialog.parentFolder());
	QString error;
	const QString folder = ExtensionManager::createFromTemplate(dialog.templateId(), dialog.parentFolder(), dialog.name(), dialog.displayName(),
		dialog.publisher(), &error);
	if (folder.isEmpty()) {
		notify(error, Toast::Error);
		return;
	}
	ExtensionManager::instance().addDevelopmentFolder(folder);
	if (dialog.openInNewWindow()) {
		QProcess::startDetached(QCoreApplication::applicationFilePath(), { QStringLiteral("--new-window"), QDir::toNativeSeparators(folder) });
	} else {
		if (m_root.isEmpty()) {
			openFolder(folder);
		} else {
			addFolderToWorkspace(folder);
		}
		ExtensionManifest manifest;
		if (ExtensionManifest::load(folder, QStringLiteral("en"), &manifest, nullptr) && manifest.hasCode()) {
			openFile(QDir(folder).filePath(manifest.main));
		} else {
			openFile(ExtensionManifest::manifestFile(folder));
		}
		if (QFileInfo::exists(QDir(folder).filePath(QStringLiteral("README.md")))) {
			// Shown next to the code: what to try first.
			openFile(QDir(folder).filePath(QStringLiteral("README.md")));
		}
	}
	notify(tr("Created %1. Edit and save: the extension reloads by itself.").arg(dialog.displayName()), Toast::Success);
}

void MainWindow::packageExtension(const QString &folderArg)
{
	QString folder = folderArg;
	if (folder.isEmpty()) {
		// The development extension the active file belongs to, or ask.
		const QString current = currentTab() ? currentTab()->filePath() : QString();
		for (const ExtensionInfo &e : ExtensionManager::instance().extensions()) {
			if (e.location == ExtensionInfo::Development && !current.isEmpty() && normPath(current).startsWith(normPath(e.path) + QLatin1Char('/'))) {
				folder = e.path;
			}
		}
		if (folder.isEmpty()) {
			folder = QFileDialog::getExistingDirectory(this, tr("Package Extension"), m_root.isEmpty() ? QDir::homePath() : m_root);
		}
		if (folder.isEmpty()) {
			return;
		}
	}
	ExtensionManifest manifest;
	QString error;
	if (!ExtensionManifest::load(folder, QStringLiteral("en"), &manifest, &error)) {
		notify(error, Toast::Error);
		return;
	}
	const QString suggested = QDir(QFileInfo(folder).absolutePath()).filePath(QStringLiteral("%1-%2.rytex").arg(manifest.name, manifest.version));
	const QString out = QFileDialog::getSaveFileName(this, tr("Package Extension"), suggested, tr("RYTE extension (*.rytex)"));
	if (out.isEmpty()) {
		return;
	}
	if (ExtensionManager::package(folder, out, &error)) {
		notify(tr("Packaged %1. Share the file; RYTE installs it with Extensions › Install from File.").arg(QFileInfo(out).fileName()), Toast::Success);
	} else {
		notify(tr("Packaging failed: %1").arg(error), Toast::Error);
	}
}

void MainWindow::layoutExtensionStatusItems()
{
	auto *layout = qobject_cast<QHBoxLayout *>(m_statusBar->layout());
	if (!layout) {
		return;
	}
	QList<ExtensionStatusItem> left;
	QList<ExtensionStatusItem> right;
	for (const ExtensionStatusItem &item : std::as_const(m_extensionStatusItems)) {
		if (item.button) {
			layout->removeWidget(item.button);
			(item.left ? left : right) << item;
		}
	}
	// Higher priority: further left (VS Code's order).
	const auto byPriority = [](const ExtensionStatusItem &a, const ExtensionStatusItem &b) { return a.priority > b.priority; };
	std::sort(left.begin(), left.end(), byPriority);
	std::sort(right.begin(), right.end(), byPriority);
	int at = layout->indexOf(m_extensionMessage) >= 0 ? layout->indexOf(m_extensionMessage) : layout->indexOf(m_debugStatus) + 1;
	for (const ExtensionStatusItem &item : std::as_const(left)) {
		layout->insertWidget(at++, item.button);
	}
	at = layout->indexOf(m_cursorStatus);
	for (const ExtensionStatusItem &item : std::as_const(right)) {
		layout->insertWidget(at++, item.button);
	}
}

// ---------------------------------------------------------------- requests

bool MainWindow::handleExtensionRequest(const QString &method, const QJsonObject &params, const ExtensionReply &reply)
{
	const auto ok = [&reply](const QJsonValue &v = QJsonValue()) {
		if (reply) {
			reply(v, QString());
		}
		return true;
	};
	const auto fail = [&reply](const QString &error) {
		if (reply) {
			reply(QJsonValue(), error);
		}
		return true;
	};
	const QString ext = params.value(QStringLiteral("extension")).toString();
	const QString path = params.value(QStringLiteral("path")).toString();

	// ---- Studio editors (MainWindowStudioApi.cpp)
	if (method.startsWith(QLatin1String("ryte/studio/"))) {
		if (handleStudioRequest(method, params, reply)) {
			return true;
		}
	}

	// ---- commands
	if (method == QLatin1String("ryte/command/execute")) {
		executeAnyCommand(params.value(QStringLiteral("command")).toString(), params.value(QStringLiteral("args")).toArray(), reply);
		return true;
	}
	if (method == QLatin1String("ryte/command/list")) {
		QJsonArray ids;
		for (QAction *a : std::as_const(m_commands)) {
			ids.append(a->property("commandId").toString());
		}
		return ok(ids);
	}

	// ---- windows and dialogs
	if (method == QLatin1String("ryte/window/showMessage")) {
		const QString type = params.value(QStringLiteral("type")).toString();
		const QString text = stripIcons(params.value(QStringLiteral("message")).toString(), nullptr);
		const QJsonArray items = params.value(QStringLiteral("items")).toArray();
		const ExtensionInfo *e = ExtensionManager::instance().find(ext);
		const QString source = e ? e->manifest.displayName : ext;
		if (items.isEmpty() && !params.value(QStringLiteral("modal")).toBool()) {
			notify(source.isEmpty() ? text : QStringLiteral("%1: %2").arg(source, text),
				type == QLatin1String("error") ? Toast::Error : type == QLatin1String("warning") ? Toast::Warning : Toast::Info);
			return ok(-1);
		}
		auto *box = new QMessageBox(type == QLatin1String("error") ? QMessageBox::Critical : type == QLatin1String("warning") ? QMessageBox::Warning : QMessageBox::Information,
			source.isEmpty() ? QStringLiteral("RYTE") : source, text, QMessageBox::NoButton, this);
		box->setAttribute(Qt::WA_DeleteOnClose);
		box->setInformativeText(params.value(QStringLiteral("detail")).toString());
		QList<QAbstractButton *> buttons;
		for (const QJsonValue &v : items) {
			buttons.append(box->addButton(v.toString(), QMessageBox::AcceptRole));
		}
		box->addButton(params.value(QStringLiteral("modal")).toBool() ? tr("Cancel") : tr("Close"), QMessageBox::RejectRole);
		const ExtensionReply answer = reply;
		connect(box, &QMessageBox::finished, this, [box, buttons, answer](int) {
			const int index = int(buttons.indexOf(box->clickedButton()));
			if (answer) {
				answer(index, QString());
			}
		});
		box->setWindowModality(params.value(QStringLiteral("modal")).toBool() ? Qt::WindowModal : Qt::NonModal);
		box->show();
		return true;
	}
	if (method == QLatin1String("ryte/window/quickPick")) {
		const QJsonArray items = params.value(QStringLiteral("items")).toArray();
		const QString placeholder = params.value(QStringLiteral("placeHolder")).toString();
		if (params.value(QStringLiteral("canPickMany")).toBool()) {
			QDialog dialog(this);
			dialog.setWindowTitle(placeholder.isEmpty() ? tr("Select") : placeholder);
			auto *v = new QVBoxLayout(&dialog);
			auto *list = new QListWidget(&dialog);
			for (const QJsonValue &item : items) {
				const QJsonObject o = item.toObject();
				auto *li = new QListWidgetItem(o.value(QStringLiteral("label")).toString(), list);
				li->setToolTip(o.value(QStringLiteral("description")).toString());
				if (o.value(QStringLiteral("separator")).toBool()) {
					li->setFlags(Qt::NoItemFlags);
				} else {
					li->setFlags(li->flags() | Qt::ItemIsUserCheckable);
					li->setCheckState(o.value(QStringLiteral("picked")).toBool() ? Qt::Checked : Qt::Unchecked);
				}
			}
			v->addWidget(list);
			auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
			connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
			connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
			v->addWidget(buttons);
			if (dialog.exec() != QDialog::Accepted) {
				return ok(QJsonValue());
			}
			QJsonArray chosen;
			for (int i = 0; i < list->count(); ++i) {
				if (list->item(i)->checkState() == Qt::Checked) {
					chosen.append(i);
				}
			}
			return ok(chosen);
		}
		QList<PaletteItem> entries;
		auto answered = std::make_shared<bool>(false);
		const ExtensionReply answer = reply;
		for (int i = 0; i < items.size(); ++i) {
			const QJsonObject o = items.at(i).toObject();
			if (o.value(QStringLiteral("separator")).toBool()) {
				continue;
			}
			QString icon;
			const QString label = stripIcons(o.value(QStringLiteral("label")).toString(), &icon);
			QString detail = o.value(QStringLiteral("description")).toString();
			if (!o.value(QStringLiteral("detail")).toString().isEmpty()) {
				detail += (detail.isEmpty() ? QString() : QStringLiteral("  ·  ")) + o.value(QStringLiteral("detail")).toString();
			}
			entries << PaletteItem { label, detail, icon, [answered, answer, i] {
				*answered = true;
				if (answer) {
					answer(QJsonArray { i }, QString());
				}
			} };
		}
		m_palette->open(entries, placeholder.isEmpty() ? tr("Select an item") : placeholder);
		m_palette->setCancelHandler([answered, answer] {
			if (!*answered && answer) {
				answer(QJsonValue(), QString());
			}
		});
		return true;
	}
	if (method == QLatin1String("ryte/window/inputBox")) {
		QInputDialog dialog(this);
		dialog.setWindowTitle(QStringLiteral("RYTE"));
		dialog.setLabelText(params.value(QStringLiteral("prompt")).toString().isEmpty() ? params.value(QStringLiteral("placeHolder")).toString()
																						 : params.value(QStringLiteral("prompt")).toString());
		dialog.setTextValue(params.value(QStringLiteral("value")).toString());
		dialog.setTextEchoMode(params.value(QStringLiteral("password")).toBool() ? QLineEdit::Password : QLineEdit::Normal);
		if (dialog.exec() != QDialog::Accepted) {
			return ok(QJsonValue());
		}
		return ok(dialog.textValue());
	}
	if (method == QLatin1String("ryte/window/openDialog")) {
		const QString title = params.value(QStringLiteral("title")).toString();
		const QString start = m_root.isEmpty() ? QDir::homePath() : m_root;
		QStringList paths;
		if (params.value(QStringLiteral("canSelectFolders")).toBool()) {
			const QString dir = QFileDialog::getExistingDirectory(this, title, start);
			if (!dir.isEmpty()) {
				paths << dir;
			}
		} else {
			QStringList filters;
			const QJsonObject f = params.value(QStringLiteral("filters")).toObject();
			for (auto it = f.constBegin(); it != f.constEnd(); ++it) {
				QStringList patterns;
				for (const QJsonValue &x : it.value().toArray()) {
					patterns << QStringLiteral("*.") + x.toString();
				}
				filters << QStringLiteral("%1 (%2)").arg(it.key(), patterns.join(QLatin1Char(' ')));
			}
			if (params.value(QStringLiteral("canSelectMany")).toBool()) {
				paths = QFileDialog::getOpenFileNames(this, title, start, filters.join(QStringLiteral(";;")));
			} else {
				const QString file = QFileDialog::getOpenFileName(this, title, start, filters.join(QStringLiteral(";;")));
				if (!file.isEmpty()) {
					paths << file;
				}
			}
		}
		QJsonArray out;
		for (const QString &p : std::as_const(paths)) {
			out.append(QDir::toNativeSeparators(p));
		}
		return ok(out);
	}
	if (method == QLatin1String("ryte/window/saveDialog")) {
		const QString file = QFileDialog::getSaveFileName(this, params.value(QStringLiteral("title")).toString(), params.value(QStringLiteral("defaultPath")).toString());
		return ok(file.isEmpty() ? QJsonValue() : QJsonValue(QDir::toNativeSeparators(file)));
	}
	if (method == QLatin1String("ryte/window/showTextDocument")) {
		CodeEditorTab *code = codeTabForPath(path);
		if (code) {
			if (QTabWidget *g = groupOf(code)) {
				setActiveGroup(g);
				g->setCurrentWidget(code);
			}
		} else {
			code = qobject_cast<CodeEditorTab *>(openFile(normPath(path)));
		}
		if (!code) {
			return fail(tr("Could not open %1").arg(path));
		}
		const QJsonObject selection = params.value(QStringLiteral("selection")).toObject();
		if (!selection.isEmpty()) {
			const QTextCursor c = rangeCursor(code->editor(), selection);
			code->editor()->setTextCursor(c);
			code->editor()->centerCursor();
		}
		code->editor()->setFocus();
		return ok(extensionEditorState(code));
	}

	// ---- editors
	if (method == QLatin1String("ryte/editor/active")) {
		return ok(currentCodeTab() ? QJsonValue(extensionEditorState(currentCodeTab())) : QJsonValue());
	}
	CodeEditorTab *code = path.isEmpty() ? nullptr : codeTabForPath(path);
	if (method == QLatin1String("ryte/editor/state")) {
		return ok(code ? QJsonValue(extensionEditorState(code)) : QJsonValue());
	}
	if (method == QLatin1String("ryte/editor/setSelections")) {
		if (code) {
			const QJsonArray list = params.value(QStringLiteral("selections")).toArray();
			if (!list.isEmpty()) {
				const QJsonObject s = list.first().toObject();
				QTextCursor c(code->editor()->document());
				c.setPosition(toPosition(code->editor(), s.value(QStringLiteral("anchor")).toObject()));
				c.setPosition(toPosition(code->editor(), s.value(QStringLiteral("active")).toObject()), QTextCursor::KeepAnchor);
				code->editor()->setTextCursor(c);
			}
		}
		return ok();
	}
	if (method == QLatin1String("ryte/editor/edit") || method == QLatin1String("ryte/editor/insertSnippet")) {
		if (!code) {
			return fail(tr("The editor is closed"));
		}
		if (code->editor()->isReadOnly()) {
			return ok(false);
		}
		if (method.endsWith(QLatin1String("insertSnippet"))) {
			CodeEditor *editor = code->editor();
			if (params.value(QStringLiteral("range")).isObject()) {
				QTextCursor c = rangeCursor(editor, params.value(QStringLiteral("range")).toObject());
				c.removeSelectedText();
				editor->setTextCursor(c);
			}
			editor->insertSnippetText(params.value(QStringLiteral("snippet")).toString());
			return ok(true);
		}
		QList<LspTextEdit> edits;
		for (const QJsonValue &v : params.value(QStringLiteral("edits")).toArray()) {
			const QJsonObject o = v.toObject();
			const QJsonObject range = o.value(QStringLiteral("range")).toObject();
			LspTextEdit e;
			e.startLine = range.value(QStringLiteral("start")).toObject().value(QStringLiteral("line")).toInt();
			e.startCharacter = range.value(QStringLiteral("start")).toObject().value(QStringLiteral("character")).toInt();
			e.endLine = range.value(QStringLiteral("end")).toObject().value(QStringLiteral("line")).toInt();
			e.endCharacter = range.value(QStringLiteral("end")).toObject().value(QStringLiteral("character")).toInt();
			e.newText = o.value(QStringLiteral("newText")).toString();
			edits << e;
		}
		code->editor()->applyEdits(edits);
		return ok(true);
	}
	if (method == QLatin1String("ryte/editor/setDecorations")) {
		const QString type = params.value(QStringLiteral("type")).toString();
		const QJsonObject style = params.value(QStringLiteral("style")).toObject();
		for (EditorTab *tab : allTabs()) {
			auto *c = qobject_cast<CodeEditorTab *>(tab);
			if (!c || extensionPathOf(c).compare(QDir::toNativeSeparators(normPath(path)), Qt::CaseInsensitive) != 0
				&& !(path.startsWith(QLatin1String("untitled:")) && extensionPathOf(c) == path)) {
				continue;
			}
			QList<CodeEditor::ExtensionDecoration> ranges;
			for (const QJsonValue &v : params.value(QStringLiteral("ranges")).toArray()) {
				const QJsonObject r = v.toObject();
				ranges << CodeEditor::ExtensionDecoration { rangeCursor(c->editor(), r.value(QStringLiteral("range")).toObject()),
					r.value(QStringLiteral("hoverMessage")).toString(), r.value(QStringLiteral("after")).toString() };
			}
			c->editor()->setExtensionDecorations(type, style, ranges);
		}
		return ok();
	}
	if (method == QLatin1String("ryte/editor/disposeDecoration")) {
		for (EditorTab *tab : allTabs()) {
			if (auto *c = qobject_cast<CodeEditorTab *>(tab)) {
				c->editor()->removeExtensionDecorations(params.value(QStringLiteral("type")).toString());
			}
		}
		return ok();
	}
	if (method == QLatin1String("ryte/editor/reveal")) {
		if (code) {
			if (QTabWidget *g = groupOf(code)) {
				g->setCurrentWidget(code);
			}
			if (params.value(QStringLiteral("range")).isObject()) {
				const QTextCursor c = rangeCursor(code->editor(), params.value(QStringLiteral("range")).toObject());
				QTextCursor caret = code->editor()->textCursor();
				caret.setPosition(c.selectionStart());
				code->editor()->setTextCursor(caret);
				code->editor()->centerCursor();
			}
		}
		return ok();
	}

	// ---- documents
	if (method == QLatin1String("ryte/document/info")) {
		return ok(QJsonObject { { "open", code != nullptr }, { "dirty", code && code->isModified() } });
	}
	if (method == QLatin1String("ryte/document/version") || method == QLatin1String("ryte/document/getText")) {
		if (code) {
			QJsonObject o { { "version", code->editor()->document()->revision() }, { "languageId", code->editor()->language().id } };
			if (method.endsWith(QLatin1String("getText"))) {
				o.insert(QStringLiteral("text"), code->editor()->toPlainText());
			}
			return ok(o);
		}
		// Not open: the file on disk (version from its modification time).
		QFile f(normPath(path));
		const QFileInfo info(f);
		QJsonObject o { { "version", double(info.lastModified().toMSecsSinceEpoch() % 1000000000) }, { "languageId", Languages::forFile(path).id } };
		if (method.endsWith(QLatin1String("getText"))) {
			if (!f.open(QIODevice::ReadOnly)) {
				return fail(tr("Could not read %1").arg(path));
			}
			o.insert(QStringLiteral("text"), QString::fromUtf8(f.readAll()).replace(QLatin1String("\r\n"), QLatin1String("\n")));
		}
		return ok(o);
	}
	if (method == QLatin1String("ryte/document/list")) {
		QJsonArray list;
		for (EditorTab *tab : allTabs()) {
			if (auto *c = qobject_cast<CodeEditorTab *>(tab)) {
				list.append(extensionEditorState(c));
			}
		}
		return ok(list);
	}
	if (method == QLatin1String("ryte/document/open")) {
		if (code) {
			return ok(extensionEditorState(code));
		}
		const QString file = normPath(path);
		if (!QFileInfo(file).isFile()) {
			return fail(tr("%1 does not exist").arg(QDir::toNativeSeparators(file)));
		}
		return ok(QJsonObject { { "path", QDir::toNativeSeparators(file) }, { "languageId", Languages::forFile(file).id }, { "version", 1 } });
	}
	if (method == QLatin1String("ryte/document/openUntitled")) {
		newUntitled();
		CodeEditorTab *tab = currentCodeTab();
		if (!tab) {
			return fail(tr("Could not create a document"));
		}
		tab->editor()->setPlainText(params.value(QStringLiteral("content")).toString());
		tab->editor()->setLanguage(Languages::byId(params.value(QStringLiteral("language")).toString()));
		return ok(extensionEditorState(tab));
	}
	if (method == QLatin1String("ryte/document/save")) {
		return ok(code ? saveTab(code) : false);
	}
	if (method == QLatin1String("ryte/document/setLanguage")) {
		if (code) {
			code->editor()->setLanguage(Languages::byId(params.value(QStringLiteral("language")).toString()));
			updateStatus();
			return ok(extensionEditorState(code));
		}
		return fail(tr("The document is not open"));
	}

	// ---- workspace
	if (method == QLatin1String("ryte/workspace/applyEdit")) {
		LspWorkspaceEdit edit;
		for (const QJsonValue &v : params.value(QStringLiteral("edits")).toArray()) {
			const QJsonObject o = v.toObject();
			const QJsonObject range = o.value(QStringLiteral("range")).toObject();
			LspTextEdit e;
			e.startLine = range.value(QStringLiteral("start")).toObject().value(QStringLiteral("line")).toInt();
			e.startCharacter = range.value(QStringLiteral("start")).toObject().value(QStringLiteral("character")).toInt();
			e.endLine = range.value(QStringLiteral("end")).toObject().value(QStringLiteral("line")).toInt();
			e.endCharacter = range.value(QStringLiteral("end")).toObject().value(QStringLiteral("character")).toInt();
			e.newText = o.value(QStringLiteral("newText")).toString();
			edit[normPath(o.value(QStringLiteral("path")).toString())] << e;
		}
		applyWorkspaceEdit(edit);
		return ok(true);
	}
	if (method == QLatin1String("ryte/workspace/saveAll")) {
		saveAll();
		return ok(true);
	}

	// ---- status bar, progress, terminals
	if (method == QLatin1String("ryte/statusBar/update")) {
		const QString id = params.value(QStringLiteral("id")).toString();
		ExtensionStatusItem &item = m_extensionStatusItems[id];
		if (!params.value(QStringLiteral("visible")).toBool()) {
			if (item.button) {
				item.button->deleteLater();
			}
			m_extensionStatusItems.remove(id);
			return ok();
		}
		const bool created = !item.button;
		if (created) {
			item.button = new QToolButton(m_statusBar);
			item.button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
			item.button->setIconSize(QSize(14, 14));
			connect(item.button, &QToolButton::clicked, this, [this, id] {
				const QPointer<QToolButton> b = m_extensionStatusItems.value(id).button;
				if (b && !b->property("command").toString().isEmpty()) {
					executeAnyCommand(b->property("command").toString(), b->property("args").toJsonArray(), {});
				}
			});
		}
		QString icon;
		const QString text = stripIcons(params.value(QStringLiteral("text")).toString(), &icon);
		item.button->setText(text);
		item.button->setIcon(icon.isEmpty() ? QIcon() : RYTE_THEME.icon(icon));
		item.button->setToolTip(params.value(QStringLiteral("tooltip")).toString());
		item.button->setProperty("command", params.value(QStringLiteral("command")).toString());
		item.button->setProperty("args", params.value(QStringLiteral("args")).toArray());
		const QColor color = Theme::parseColor(params.value(QStringLiteral("color")).toString());
		item.button->setStyleSheet(color.isValid() ? QStringLiteral("QToolButton { color: %1; }").arg(color.name()) : QString());
		const bool left = params.value(QStringLiteral("alignment")).toInt(1) == 1;
		const int priority = params.value(QStringLiteral("priority")).toInt();
		if (created || item.left != left || item.priority != priority) {
			item.left = left;
			item.priority = priority;
			layoutExtensionStatusItems();
		}
		item.button->show();
		return ok();
	}
	if (method == QLatin1String("ryte/statusBar/message")) {
		m_extensionMessage->setText(stripIcons(params.value(QStringLiteral("text")).toString(), nullptr));
		m_extensionMessage->show();
		const int timeout = params.value(QStringLiteral("timeout")).toInt(5000);
		m_extensionMessageTimer.start(qMax(500, timeout));
		return ok();
	}
	if (method == QLatin1String("ryte/progress")) {
		const QString id = params.value(QStringLiteral("id")).toString();
		const QString state = params.value(QStringLiteral("state")).toString();
		if (state == QLatin1String("end")) {
			if (QLabel *label = m_extensionProgress.take(id)) {
				label->deleteLater();
			}
			return ok();
		}
		QPointer<QLabel> &label = m_extensionProgress[id];
		if (!label) {
			label = new QLabel(m_statusBar);
			if (auto *layout = qobject_cast<QHBoxLayout *>(m_statusBar->layout())) {
				layout->insertWidget(layout->indexOf(m_debugStatus) + 1, label);
			}
		}
		const QString title = params.value(QStringLiteral("title")).toString();
		const QString message = params.value(QStringLiteral("message")).toString();
		label->setText(QStringLiteral("⟳ ") + stripIcons(message.isEmpty() ? title : title.isEmpty() ? message : title + QStringLiteral(": ") + message, nullptr));
		return ok();
	}
	if (method == QLatin1String("ryte/terminal")) {
		const QString action = params.value(QStringLiteral("action")).toString();
		const QString id = params.value(QStringLiteral("id")).toString();
		if (action == QLatin1String("create")) {
			TerminalWidget *t = m_terminal->newTerminal();
			const QString cwd = params.value(QStringLiteral("cwd")).toString();
			if (t && !cwd.isEmpty()) {
				t->setWorkingDirectory(normPath(cwd));
			}
			m_extensionTerminals.insert(id, t);
			return ok();
		}
		TerminalWidget *t = m_extensionTerminals.value(id);
		if (action == QLatin1String("send") && t) {
			t->sendInput(params.value(QStringLiteral("text")).toString());
		} else if (action == QLatin1String("show")) {
			showBottomTab(m_bottomTabs->indexOf(m_terminal));
			if (t) {
				t->focusInput();
			}
		} else if (action == QLatin1String("dispose") && t) {
			if (m_terminal->active() == t) {
				m_terminal->killActive();
			}
			m_extensionTerminals.remove(id);
		}
		return ok();
	}

	// ---- tree views
	if (method == QLatin1String("ryte/tree/register") || method == QLatin1String("ryte/tree/refresh")) {
		if (ExtensionTreeView *tree = m_extensionTrees.value(params.value(QStringLiteral("viewId")).toString())) {
			if (method.endsWith(QLatin1String("register"))) {
				tree->reload();
			} else {
				tree->refresh(params.value(QStringLiteral("handle")).toString());
			}
		}
		return ok();
	}
	if (method == QLatin1String("ryte/tree/message") || method == QLatin1String("ryte/tree/title")) {
		if (ExtensionTreeView *tree = m_extensionTrees.value(params.value(QStringLiteral("viewId")).toString())) {
			if (method.endsWith(QLatin1String("message"))) {
				tree->setMessage(params.value(QStringLiteral("message")).toString());
			}
		}
		return ok();
	}
	if (method == QLatin1String("ryte/tree/unregister")) {
		return ok();
	}

	// ---- webviews
	const QString panelId = params.value(QStringLiteral("panelId")).toString();
	if (method == QLatin1String("ryte/webview/create")) {
#ifdef RYTE_HAS_WEBENGINE
		auto *view = new ExtensionWebview(panelId, params.value(QStringLiteral("title")).toString(), params.value(QStringLiteral("extensionPath")).toString(),
			params.value(QStringLiteral("enableScripts")).toBool());
		connect(view, &ExtensionWebview::closeRequested, this, [this, view] { closeTab(view); });
		connect(view, &ExtensionWebview::titleChanged, this, [this, view] { updateTabTitle(view); });
		m_extensionWebviews.insert(panelId, view);
		addTab(view);
		return ok();
#else
		notify(tr("Webviews need Qt WebEngine, which this build of RYTE does not have."), Toast::Warning);
		return fail(tr("Webviews are not available"));
#endif
	}
#ifdef RYTE_HAS_WEBENGINE
	auto *webview = qobject_cast<ExtensionWebview *>(m_extensionWebviews.value(panelId).data());
	if (method == QLatin1String("ryte/webview/update")) {
		if (webview) {
			if (params.contains(QStringLiteral("html"))) {
				webview->setHtml(params.value(QStringLiteral("html")).toString());
			}
			if (params.contains(QStringLiteral("title"))) {
				webview->setTitle(params.value(QStringLiteral("title")).toString());
			}
			if (params.value(QStringLiteral("reveal")).toBool()) {
				if (QTabWidget *g = groupOf(webview)) {
					g->setCurrentWidget(webview);
				}
			}
		}
		return ok();
	}
	if (method == QLatin1String("ryte/webview/postMessage")) {
		if (!webview) {
			return ok(false);
		}
		webview->postMessage(params.value(QStringLiteral("message")));
		return ok(true);
	}
	if (method == QLatin1String("ryte/webview/dispose")) {
		if (webview) {
			webview->disposeFromExtension();
		}
		m_extensionWebviews.remove(panelId);
		return ok();
	}
#endif
	return false;
}
