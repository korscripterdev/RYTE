#include "ui/MainWindow.h"

#include "extensions/ExtensionManager.h"

#include "core/Diagnostics.h"
#include "core/FileSearch.h"
#include "core/Hangul.h"
#include "core/Workspace.h"
#include "editor/Snippets.h"
#include "explorer/SearchEditorTab.h"
#include "debug/DebugConsole.h"
#include "debug/DebugManager.h"
#include "debug/DebugPanel.h"
#include "debug/DebugToolbar.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "editor/ImageViewer.h"
#include "editor/Languages.h"
#include "editor/MarkdownPreview.h"
#include "explorer/ExplorerPanel.h"
#include "explorer/SearchPanel.h"
#include "fontview/FontViewer.h"
#include "git/GitPanel.h"
#include "git/GitService.h"
#include "lsp/LanguageServers.h"
#include "project/ProjectPanel.h"
#include "project/ProjectTools.h"
#include "terminal/TerminalPanel.h"
#include "terminal/TerminalWidget.h"
#include "theme/ThemeEditor.h"
#include "theme/FileIconTheme.h"
#include "theme/ThemeManager.h"
#include "ui/ActivityBar.h"
#include "ui/Animations.h"
#include "ui/Backdrop.h"
#include "ui/CommandPalette.h"
#include "ui/DropOverlay.h"
#include "ui/EditorGroup.h"
#include "ui/EditorSplitter.h"
#include "ui/HierarchyPanel.h"
#include "ui/OutlinePanel.h"
#include "ui/OpenEditorsView.h"
#include "ui/TimelineView.h"
#include "ui/ProblemsPanel.h"
#include "ui/ReferencesPanel.h"
#include "ui/SettingsPage.h"
#include "ui/HelpPage.h"
#include "ui/FileActions.h"
#include "ui/KeybindingsPage.h"
#ifdef RYTE_HAS_WEBENGINE
#include "web/BrowserTab.h"
#include "web/HtmlPreview.h"
#include "web/WebEngine.h"
#endif
#include "ui/FileAssociationsDialog.h"
#include "core/FileAssociations.h"
#include "editor/BinaryNotice.h"
#include "data/HexEditor.h"
#include "testing/TestingPanel.h"
#ifdef RYTE_HAS_SQL
#include "sql/SqliteViewer.h"
#endif
#include "editor/OpenAsNotice.h"
#include "editor/DiffView.h"
#ifdef RYTE_HAS_PDF
#include "pdf/PdfViewer.h"
#endif
#ifdef RYTE_HAS_MULTIMEDIA
#include "media/player/MediaViewer.h"
#endif
#include "ui/Toast.h"
#include "ui/WelcomePage.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QScreen>
#include <QSaveFile>
#include <QSettings>
#include <climits>
#include <QtConcurrent>

#include "core/Env.h"
#include "core/InputSource.h"
#include "core/Keybindings.h"
#include "core/Settings.h"
#include "core/Tasks.h"
#include "core/TextCodec.h"
#include "python/PythonEnv.h"
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QTextBlock>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

#ifdef Q_OS_WIN
#include <dwmapi.h>
#include <windows.h>
#endif

#include "ui/MainWindowPanels.h"

// Pickers: quick open, command palette, symbols, hierarchies, snippets, themes, languages.

void MainWindow::showHierarchy(const QString &kind, const QString &direction)
{
	CodeEditorTab *tab = currentCodeTab();
	LspClient *client = tab ? tab->editor()->lspClient() : nullptr;
	const QString capability = kind == QLatin1String("type") ? QStringLiteral("typeHierarchyProvider") : QStringLiteral("callHierarchyProvider");
	if (!client || !client->isReady() || !client->hasCapability(capability)) {
		notify(kind == QLatin1String("type") ? tr("The language server has no type hierarchy for this file") : tr("The language server has no call hierarchy for this file"),
			Toast::Warning);
		return;
	}
	const QTextCursor c = tab->editor()->textCursor();
	QPointer<MainWindow> self(this);
	QPointer<LspClient> guard(client);
	client->prepareHierarchy(kind, tab->filePath(), c.blockNumber(), c.positionInBlock(), [self, guard, kind, direction](QList<LspHierarchyItem> items) {
		if (!self || !guard) {
			return;
		}
		if (items.isEmpty()) {
			self->notify(tr("No symbol at the cursor"), Toast::Info);
			return;
		}
		self->m_hierarchy->showHierarchy(guard, kind, direction, items);
		self->showBottomTab(HierarchyTab);
	});
}

void MainWindow::workspaceSymbols()
{
	CodeEditorTab *tab = currentCodeTab();
	LspClient *client = tab ? tab->editor()->lspClient() : nullptr;
	if (!client || !client->hasCapability(QStringLiteral("workspaceSymbolProvider"))) {
		notify(tr("Open a file with a language server to search its symbols"), Toast::Info);
		return;
	}
	QPointer<LspClient> guard(client);
	QPointer<MainWindow> self(this);
	m_palette->openDynamic(tr("Search symbols in the workspace"), [guard, self](const QString &query, std::function<void(QList<PaletteItem>)> done) {
		if (!guard || query.trimmed().isEmpty()) {
			done({});
			return;
		}
		guard->requestWorkspaceSymbols(query.trimmed(), [self, done](QList<LspHierarchyItem> symbols) {
			QList<PaletteItem> items;
			for (const LspHierarchyItem &s : std::as_const(symbols)) {
				const QString path = s.path;
				const int line = s.line;
				const int column = s.character;
				const QString detail = (s.detail.isEmpty() ? QString() : s.detail + QStringLiteral("  ·  ")) + FileSearch::displayPath(path);
				items << PaletteItem { s.name, detail, s.kind == 12 || s.kind == 6 ? QStringLiteral("play") : QStringLiteral("list-tree"),
					[self, path, line, column] {
						if (self) {
							self->openFile(path, line, column);
						}
					} };
			}
			done(items);
		});
	});
}

void MainWindow::newSearchEditor(bool fromSearchView)
{
	auto *tab = new SearchEditorTab(m_activeGroup);
	tab->setOpenTextsProvider([this] {
		QHash<QString, QString> texts;
		for (EditorTab *t : allTabs()) {
			auto *code = qobject_cast<CodeEditorTab *>(t);
			if (code && !code->filePath().isEmpty() && code->isModified()) {
				texts.insert(QDir::cleanPath(code->filePath()), code->editor()->toPlainText());
			}
		}
		return texts;
	});
	connect(tab, &SearchEditorTab::openLocation, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
	SearchEditorTab::Settings s;
	s.contextLines = qBound(0, Settings::intValue("search.searchEditor.defaultContextLines"), 20);
	if (fromSearchView) {
		s.query = m_search->queryText();
		s.include = m_search->includeText();
		s.exclude = m_search->excludeText();
		s.matchCase = m_search->matchCase();
		s.wholeWord = m_search->wholeWord();
		s.regex = m_search->useRegex();
	} else if (auto *code = currentCodeTab()) {
		const QString selected = code->editor()->textCursor().selectedText();
		if (!selected.contains(QChar::ParagraphSeparator)) {
			s.query = selected;
		}
	}
	addTab(tab);
	tab->setSearch(s, !s.query.isEmpty());
	tab->focusQuery();
}

void MainWindow::configureUserSnippets()
{
	const auto openOrCreate = [this](const QString &path, const QString &languageName) {
		if (!QFileInfo::exists(path)) {
			QDir().mkpath(QFileInfo(path).absolutePath());
			QFile f(path);
			if (f.open(QIODevice::WriteOnly)) {
				QString help = tr("Place your %1 snippets here. Each snippet has a name, a \"prefix\" that triggers it with Tab or in the suggestion list, a \"body\" and a \"description\". "
								  "Use $1, $2 for tab stops, $0 for the final caret position, ${1:label} for placeholders (the same number is edited together) and ${1|one,two|} for choices.")
								   .arg(languageName);
				QStringList comment;
				QString line;
				for (const QString &word : help.split(QLatin1Char(' '))) {
					if (line.size() + word.size() > 100) {
						comment << QStringLiteral("\t// ") + line.trimmed();
						line.clear();
					}
					line += word + QLatin1Char(' ');
				}
				comment << QStringLiteral("\t// ") + line.trimmed();
				const QString text = QStringLiteral("{\n%1\n\t//\n\t// \"Print to console\": {\n\t// \t\"prefix\": \"log\",\n\t// \t\"body\": [\n\t// \t\t\"console.log('$1');\",\n\t// \t\t\"$2\"\n\t// \t],\n\t// \t\"description\": \"Log output to console\"\n\t// }\n}\n")
										 .arg(comment.join(QLatin1Char('\n')));
				f.write(text.toUtf8());
			}
		}
		Snippets::invalidate();
		openFile(path);
	};
	QList<PaletteItem> items;
	items << PaletteItem { tr("New Global Snippets file…"), tr("for every language"), QStringLiteral("plus"), [this, openOrCreate] {
		bool ok = false;
		const QString name = QInputDialog::getText(this, tr("New Global Snippets file"), tr("File name"), QLineEdit::Normal, QStringLiteral("global"), &ok).trimmed();
		if (ok && !name.isEmpty()) {
			openOrCreate(Snippets::userSnippetsDir() + QLatin1Char('/') + name + QStringLiteral(".code-snippets"), tr("global"));
		}
	} };
	if (!m_root.isEmpty()) {
		const QString root = m_root;
		items << PaletteItem { tr("New Snippets file for '%1'…").arg(QFileInfo(root).fileName()), QDir::toNativeSeparators(root + QStringLiteral("/.vscode")), QStringLiteral("plus"),
			[this, openOrCreate, root] {
				bool ok = false;
				const QString name = QInputDialog::getText(this, tr("New Snippets file"), tr("File name"), QLineEdit::Normal, QFileInfo(root).fileName(), &ok).trimmed();
				if (ok && !name.isEmpty()) {
					openOrCreate(root + QStringLiteral("/.vscode/") + name + QStringLiteral(".code-snippets"), QFileInfo(root).fileName());
				}
			} };
	}
	// Existing snippet files.
	QStringList existing;
	for (const QFileInfo &fi : QDir(Snippets::userSnippetsDir()).entryInfoList({ QStringLiteral("*.json"), QStringLiteral("*.code-snippets") }, QDir::Files)) {
		existing << fi.absoluteFilePath();
	}
	if (!m_root.isEmpty()) {
		for (const QFileInfo &fi : QDir(m_root + QStringLiteral("/.vscode")).entryInfoList({ QStringLiteral("*.code-snippets") }, QDir::Files)) {
			existing << fi.absoluteFilePath();
		}
	}
	for (const QString &path : std::as_const(existing)) {
		items << PaletteItem { QFileInfo(path).fileName(), tr("existing snippets"), QStringLiteral("file-code"), [this, path] { openFile(path); } };
	}
	for (const LanguageDef *lang : Languages::all()) {
		const QString path = Snippets::userSnippetsDir() + QLatin1Char('/') + lang->id + QStringLiteral(".json");
		if (existing.contains(path)) {
			continue;
		}
		const QString name = lang->name;
		items << PaletteItem { name, QStringLiteral("(%1)").arg(lang->id), QStringLiteral("file-code"), [openOrCreate, path, name] { openOrCreate(path, name); } };
	}
	m_palette->open(items, tr("Select snippets file or create snippets"));
}

void MainWindow::quickOpen()
{
	if (singleFileBlocks({})) {
		return;
	}
	QList<PaletteItem> items;
	QSet<QString> listed;
	const auto relative = [](const QString &path) {
		for (const QString &root : Workspace::paths()) {
			if (QDir::cleanPath(path).startsWith(QDir::cleanPath(root) + QLatin1Char('/'))) {
				return QDir(root).relativeFilePath(path);
			}
		}
		return QDir::toNativeSeparators(path);
	};
	for (EditorTab *tab : allTabs()) {
		if (!tab->filePath().isEmpty() && !listed.contains(tab->filePath())) {
			const QString path = tab->filePath();
			listed.insert(path);
			items << PaletteItem { tab->title(), tr("open editor"), tab->iconName(), [this, path] { openQuickResult(path); }, relative(path) };
		}
	}
	// Recently opened files next, so an empty Ctrl+P lists them first.
	int recent = 0;
	for (const QString &path : QSettings().value(QStringLiteral("recentFiles")).toStringList()) {
		if (recent >= 10 || listed.contains(path) || !QFileInfo(path).isFile()) {
			continue;
		}
		listed.insert(path);
		++recent;
		items << PaletteItem { QFileInfo(path).fileName(), tr("recently opened") + QStringLiteral("  ·  ") + relative(path), QStringLiteral("file-code"),
			[this, path] { openQuickResult(path); }, relative(path) };
	}
	for (const QString &folderRoot : Workspace::paths()) {
		const QStringList skip = Settings::listValue("search.exclude") + Settings::listValue("files.exclude");
		QList<QRegularExpression> skipPatterns;
		for (const QString &pattern : skip) {
			skipPatterns << QRegularExpression(QRegularExpression::wildcardToRegularExpression(pattern.trimmed()), QRegularExpression::CaseInsensitiveOption);
		}
		QDirIterator it(folderRoot, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
		const QDir root(folderRoot);
		const qsizetype firstFile = items.size();
		const int limit = qMax(1000, Settings::intValue("quickOpen.maxFiles"));
		while (it.hasNext() && items.size() < limit) {
			const QString path = it.next();
			const QString rel = root.relativeFilePath(path);
			bool skipped = false;
			for (const QString &part : rel.split(QLatin1Char('/'))) {
				for (const QRegularExpression &re : skipPatterns) {
					if (re.match(part).hasMatch()) {
						skipped = true;
						break;
					}
				}
				if (skipped) {
					break;
				}
			}
			if (skipped) {
				continue;
			}
			if (listed.contains(path)) {
				continue;
			}
			const QString icon = Languages::isFontFile(path) ? QStringLiteral("font") : QStringLiteral("file-code");
			// The relative path is searched too: "ui/main" finds src/ui/MainWindow.cpp.
			items << PaletteItem { QFileInfo(path).fileName(), Workspace::folders().size() > 1 ? FileSearch::displayPath(path) : rel, icon,
				[this, path] { openQuickResult(path); }, rel };
		}
		// Folder order, files by name (가나다, file2 before file10) until something is typed.
		if (Settings::boolValue("explorer.naturalSort")) {
			std::stable_sort(items.begin() + firstFile, items.end(), [](const PaletteItem &x, const PaletteItem &y) {
				return Hangul::naturalCompare(x.alias, y.alias) < 0;
			});
		}
	}
	items << PaletteItem { tr("> Show All Commands"), QKeySequence(tr("Ctrl+Shift+P")).toString(QKeySequence::NativeText), QStringLiteral("search"),
		[this] { commandPalette(); } };
	m_palette->setLocationSuffixes(true);
	m_palette->setHelpNext(paletteHelpItems());
	m_palette->open(items, tr("Search files by name (file:line or file@symbol; type : to go to a line)"));
}

// Quick Open result, with "file:12:3" or "file@symbol" from what was typed.
void MainWindow::openQuickResult(const QString &path)
{
	const QString suffix = m_palette->locationSuffix();
	static const QRegularExpression lineCol(QStringLiteral("^:(\\d+)(?::(\\d+))?$"));
	const QRegularExpressionMatch m = lineCol.match(suffix);
	if (m.hasMatch()) {
		openFile(path, m.captured(1).toInt() - 1, qMax(0, m.captured(2).toInt() - 1));
		return;
	}
	auto *code = qobject_cast<CodeEditorTab *>(openFile(path));
	const QString symbol = suffix.startsWith(QLatin1Char('@')) ? suffix.mid(1) : QString();
	if (!code || symbol.isEmpty()) {
		return;
	}
	// A symbol from the outline, else the first place the name appears.
	std::function<bool(const QList<LspSymbol> &)> find = [&](const QList<LspSymbol> &symbols) {
		for (const LspSymbol &s : symbols) {
			if (s.name.compare(symbol, Qt::CaseInsensitive) == 0 || (s.name.startsWith(symbol, Qt::CaseInsensitive) && symbol.size() > 2)) {
				code->editor()->goToLine(s.line, s.character);
				return true;
			}
			if (find(s.children)) {
				return true;
			}
		}
		return false;
	};
	if (!find(code->symbols())) {
		const QTextCursor hit = code->editor()->document()->find(QRegularExpression(QStringLiteral("\\b%1\\b").arg(QRegularExpression::escape(symbol))));
		if (!hit.isNull()) {
			code->editor()->goToLine(hit.blockNumber(), hit.positionInBlock() - int(symbol.size()));
		}
	}
}

QList<PaletteItem> MainWindow::commandItems()
{
	QList<PaletteItem> items;
	for (QAction *a : m_commands) {
		if (a->property("paletteHidden").toBool()) {
			continue;
		}
		QString text = a->text().section(QLatin1Char('\t'), 0, 0);
		text.remove(QLatin1Char('&'));
		text.remove(QStringLiteral("…"));
		QString shortcut = Keybindings::displayText(a->shortcut());
		if (shortcut.isEmpty()) {
			shortcut = Keybindings::displayText(a->text().section(QLatin1Char('\t'), 1));
		}
		QPointer<QAction> action(a);
		const QString id = a->property("commandId").toString();
		items << PaletteItem { text, shortcut, a->data().toString(), [action] {
			if (action) {
				// Extension commands skip their key bindings' when-clauses when chosen here.
				action->setProperty("fromPalette", true);
				action->trigger();
				if (action) {
					action->setProperty("fromPalette", false);
				}
			}
		}, id == text ? QString() : id };
	}
	return items;
}

void MainWindow::commandPalette()
{
	QList<PaletteItem> items = commandItems();
	// Recently used commands first.
	if (Settings::boolValue("workbench.commandPalette.recentFirst")) {
		QList<PaletteItem> recent;
		for (const QString &id : std::as_const(m_recentCommands)) {
			for (int i = 0; i < items.size(); ++i) {
				if (items.at(i).alias == id || (items.at(i).alias.isEmpty() && items.at(i).label == tr(id.toUtf8().constData()))) {
					PaletteItem item = items.takeAt(i);
					item.detail = item.detail.isEmpty() ? tr("recently used") : item.detail + QStringLiteral("  ·  ") + tr("recently used");
					recent << item;
					break;
				}
			}
		}
		items = recent + items;
	}
	m_palette->setEnglishInput(InputSource::wantedFor("palette"));
	m_palette->setPrefixesNext(true);
	m_palette->setHelpNext(paletteHelpItems());
	m_palette->open(items, tr("Type a command (? for help, \"set\" to change a setting)"));
}

void MainWindow::goToSymbol()
{
	auto *code = currentCodeTab();
	if (!code) {
		return;
	}
	QList<PaletteItem> items;
	QPointer<CodeEditorTab> tab(code);
	std::function<void(const QList<LspSymbol> &, const QString &)> add = [&](const QList<LspSymbol> &symbols, const QString &container) {
		for (const LspSymbol &s : symbols) {
			const int line = s.line;
			const int col = s.character;
			items << PaletteItem { s.name, container.isEmpty() ? tr("line %1").arg(line + 1) : container, OutlinePanel::kindIcon(s.kind),
				[tab, line, col] {
					if (tab) {
						tab->editor()->goToLine(line, col);
					}
				}, QString(), OutlinePanel::kindName(s.kind) };
			add(s.children, s.name);
		}
	};
	add(code->symbols(), QString());
	m_palette->setGroupWithColon(true);
	m_palette->open(items, tr("Go to symbol in editor (type : to group by kind)"));
}

void MainWindow::themePicker()
{
	QList<PaletteItem> items;
	const QString current = RYTE_THEME.theme().id;
	for (const Theme &t : RYTE_THEME.availableThemes()) {
		items << PaletteItem { t.name, t.id == current ? tr("current") : (t.builtIn ? tr("built-in") : tr("custom · %1").arg(t.author)),
			QStringLiteral("palette"), [t] { RYTE_THEME.setTheme(t, true); } };
	}
	items << PaletteItem { tr("Create or edit a theme…"), tr("Theme Studio"), QStringLiteral("plus"), [this] { openThemeStudio(); } };
	m_palette->open(items, tr("Select color theme"));
}

void MainWindow::fileIconThemePicker()
{
	const QString current = Settings::stringValue("workbench.fileIconTheme");
	const auto choose = [this](const QString &id) {
		Settings::setValue(QStringLiteral("workbench.fileIconTheme"), id);
		FileIconTheme::reload();
		for (QTabWidget *g : std::as_const(m_groups)) {
			for (int i = 0; i < g->count(); ++i) {
				if (auto *tab = qobject_cast<EditorTab *>(g->widget(i)); tab && Settings::boolValue("workbench.editor.showIcons")) {
					g->setTabIcon(i, tabIcon(tab));
				}
			}
		}
	};
	QList<PaletteItem> items;
	items << PaletteItem { tr("RYTE (built-in)"), current.isEmpty() ? tr("current") : tr("built-in"), QStringLiteral("file-code"), [choose] { choose(QString()); } };
	for (const FileIconTheme::Contribution &c : FileIconTheme::contributions()) {
		const QString id = c.id;
		items << PaletteItem { c.label.isEmpty() ? c.id : c.label, c.id == current ? tr("current") : c.extension, QStringLiteral("file"), [choose, id] { choose(id); } };
	}
	if (items.size() == 1) {
		items << PaletteItem { tr("Find File Icon Themes in Extensions…"), tr("install one, then pick it here"), QStringLiteral("extensions"),
			[this] { showExtensionsPanel(); } };
	}
	m_palette->open(items, tr("Select file icon theme"));
}

void MainWindow::languagePicker()
{
	auto *code = currentCodeTab();
	if (!code) {
		return;
	}
	QList<PaletteItem> items;
	QPointer<CodeEditorTab> tab(code);
	const QString current = code->editor()->language().definitionName;
	items << PaletteItem { Languages::plainText().name, tr("plain text"), QStringLiteral("file"), [this, tab] {
		if (tab) {
			tab->editor()->setLanguage(Languages::plainText());
			updateStatus();
		}
	} };
	for (const LanguageDef *lang : Languages::all()) {
		const QString detail = lang->definitionName == current ? tr("current") : lang->section;
		const QString name = lang->definitionName;
		items << PaletteItem { lang->name, detail, QStringLiteral("file-code"), [this, tab, name] {
			if (tab) {
				tab->editor()->setLanguage(Languages::byId(name));
				updateStatus();
			}
		} };
	}
	m_palette->open(items, tr("Select language mode (%n languages)", nullptr, Languages::count()));
}

void MainWindow::goToLine()
{
	if (!currentCodeTab()) {
		return;
	}
	m_palette->open({}, tr("Line[:column]"), QStringLiteral(":"));
}
