#include "editor/CodeEditorTab.h"

#include "editor/CodeEditor.h"
#include "debug/DebugManager.h"
#include "editor/FindBar.h"
#include "git/GitService.h"
#include "lsp/LanguageServers.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QTextBlock>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

// Innermost symbol chain containing the given line.
void symbolPath(const QList<LspSymbol> &symbols, int line, QList<LspSymbol> *out)
{
	for (const LspSymbol &s : symbols) {
		if (line >= s.line && line <= qMax(s.line, s.endLine)) {
			*out << s;
			symbolPath(s.children, line, out);
			return;
		}
	}
}

QToolButton *crumbButton(const QString &text, const QString &icon, QWidget *parent)
{
	auto *b = new QToolButton(parent);
	b->setText(text);
	b->setToolButtonStyle(icon.isEmpty() ? Qt::ToolButtonTextOnly : Qt::ToolButtonTextBesideIcon);
	if (!icon.isEmpty()) {
		b->setIcon(RYTE_THEME.icon(icon));
		b->setIconSize(QSize(14, 14));
	}
	b->setAutoRaise(true);
	b->setStyleSheet(QStringLiteral("QToolButton { padding: 1px 4px; color: %1; }").arg(RYTE_THEME.theme().color("textMuted").name()));
	return b;
}

} // namespace

CodeEditorTab::CodeEditorTab(const QString &filePath, QWidget *parent)
	: EditorTab(parent)
	, m_path(QDir::cleanPath(filePath))
{
	setupEditor();
	m_editor->setFilePath(m_path);
	m_editor->setLanguage(Languages::forFile(m_path));
	load();
	m_watcher.addPath(m_path);
	connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
		if (m_saving) {
			return;
		}
		// Editors often replace files atomically; re-arm the watcher.
		QTimer::singleShot(150, this, [this] {
			if (!m_watcher.files().contains(m_path) && QFileInfo::exists(m_path)) {
				m_watcher.addPath(m_path);
			}
			if (!isModified()) {
				reload();
			}
		});
	});
	attachLanguageServer();
	refreshGitGutter();
	connect(&GitService::instance(), &GitService::statusChanged, this, [this] { m_gitTimer.start(); });
	wireBreakpoints();
}

CodeEditorTab::CodeEditorTab(const QString &title, const QString &content, const QString &languageId, QWidget *parent)
	: EditorTab(parent)
	, m_virtualTitle(title)
{
	setupEditor();
	m_editor->setLanguage(Languages::byId(languageId));
	m_editor->setPlainText(content);
	m_editor->setReadOnly(true);
	m_editor->document()->setModified(false);
	m_breadcrumbs->hide();
}

CodeEditorTab::CodeEditorTab(CodeEditorTab *source, QWidget *parent)
	: EditorTab(parent)
	, m_path(source->m_path)
	, m_virtualTitle(source->m_virtualTitle)
	, m_crlf(source->m_crlf)
	, m_bom(source->m_bom)
{
	setupEditor();
	m_editor->shareDocumentWith(source->editor());
	m_editor->setReadOnly(source->editor()->isReadOnly());
	m_symbols = source->m_symbols;
	if (auto *client = source->editor()->lspClient()) {
		m_editor->setLspClient(client, false);
	}
	connect(&LanguageServers::instance(), &LanguageServers::diagnosticsChanged, this, [this](const QString &path, const QList<LspDiagnostic> &diags) {
		if (samePath(path, m_path)) {
			m_editor->setDiagnostics(diags);
		}
	});
	connect(source, &CodeEditorTab::symbolsChanged, this, [this, source] {
		m_symbols = source->m_symbols;
		updateBreadcrumbs();
		emit symbolsChanged();
	});
	refreshGitGutter();
	connect(&GitService::instance(), &GitService::statusChanged, this, [this] { m_gitTimer.start(); });
	updateBreadcrumbs();
	wireBreakpoints();
}

void CodeEditorTab::wireBreakpoints()
{
	auto &debug = DebugManager::instance();
	QList<int> lines;
	for (const Breakpoint &bp : debug.breakpoints(m_path)) {
		lines << bp.line;
	}
	m_editor->setBreakpointLines(lines);
	connect(m_editor, &CodeEditor::breakpointsEdited, this, [this](const QList<int> &edited) {
		if (!m_path.isEmpty()) {
			DebugManager::instance().setBreakpointLines(m_path, edited);
		}
	});
	connect(&debug, &DebugManager::breakpointsChanged, this, [this](const QString &path) {
		if (!samePath(path, m_path)) {
			return;
		}
		QList<int> current;
		for (const Breakpoint &bp : DebugManager::instance().breakpoints(m_path)) {
			current << bp.line;
		}
		if (current != m_editor->breakpointLines()) {
			m_editor->setBreakpointLines(current);
		}
	});
}

CodeEditorTab *CodeEditorTab::untitled(const QString &title, QWidget *parent)
{
	auto *tab = new CodeEditorTab(title, QString(), QStringLiteral("plaintext"), parent);
	tab->m_editor->setReadOnly(false);
	return tab;
}

void CodeEditorTab::setupEditor()
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	m_breadcrumbs = new QWidget(this);
	m_crumbLayout = new QHBoxLayout(m_breadcrumbs);
	m_crumbLayout->setContentsMargins(8, 2, 8, 2);
	m_crumbLayout->setSpacing(0);
	layout->addWidget(m_breadcrumbs);

	m_editor = new CodeEditor(this);
	layout->addWidget(m_editor, 1);
	m_findBar = new FindBar(m_editor, this);
	connect(m_editor->document(), &QTextDocument::modificationChanged, this, [this](bool modified) {
		emit modificationChanged(modified);
		emit titleChanged();
	});

	m_symbolTimer.setSingleShot(true);
	m_symbolTimer.setInterval(700);
	connect(&m_symbolTimer, &QTimer::timeout, this, &CodeEditorTab::refreshSymbols);
	connect(m_editor->document(), &QTextDocument::contentsChanged, &m_symbolTimer, qOverload<>(&QTimer::start));
	connect(m_editor, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditorTab::updateBreadcrumbs);

	m_gitTimer.setSingleShot(true);
	m_gitTimer.setInterval(400);
	connect(&m_gitTimer, &QTimer::timeout, this, &CodeEditorTab::refreshGitGutter);
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, [this] {
		m_lastCrumbSymbol = QStringLiteral("\x01");
		updateBreadcrumbs();
	});
	QTimer::singleShot(0, this, [this] {
		refreshSymbols();
		updateBreadcrumbs();
	});
}

void CodeEditorTab::attachLanguageServer()
{
	auto &servers = LanguageServers::instance();
	const QString languageId = m_editor->language().id;
	const QString serverId = LanguageServers::serverForLanguage(languageId);
	if (serverId.isEmpty()) {
		return;
	}
	if (servers.workspace().isEmpty()) {
		servers.setWorkspace(QFileInfo(m_path).absolutePath());
	}
	connect(&servers, &LanguageServers::clientReady, this, [this, serverId](const QString &id, LspClient *client) {
		if (id == serverId) {
			m_editor->setLspClient(client);
			QTimer::singleShot(600, this, &CodeEditorTab::refreshSymbols);
		}
	});
	connect(&servers, &LanguageServers::diagnosticsChanged, this, [this](const QString &path, const QList<LspDiagnostic> &diags) {
		if (samePath(path, m_path)) {
			m_editor->setDiagnostics(diags);
		}
	});
	if (LspClient *client = servers.clientFor(languageId)) {
		m_editor->setLspClient(client);
	}
}

bool CodeEditorTab::samePath(const QString &a, const QString &b)
{
#ifdef Q_OS_WIN
	return QDir::cleanPath(a).compare(QDir::cleanPath(b), Qt::CaseInsensitive) == 0;
#else
	return QDir::cleanPath(a) == QDir::cleanPath(b);
#endif
}

QString CodeEditorTab::title() const
{
	return m_virtualTitle.isEmpty() ? QFileInfo(m_path).fileName() : m_virtualTitle;
}

bool CodeEditorTab::isModified() const
{
	return !m_editor->isReadOnly() && m_editor->document()->isModified();
}

bool CodeEditorTab::isReadOnlyView() const
{
	return m_editor->isReadOnly();
}

bool CodeEditorTab::load()
{
	QFile f(m_path);
	if (!f.open(QIODevice::ReadOnly)) {
		m_editor->setPlainText(QString());
		return false;
	}
	QByteArray data = f.readAll();
	m_bom = data.startsWith("\xEF\xBB\xBF");
	if (m_bom) {
		data.remove(0, 3);
	}
	QString text = QString::fromUtf8(data);
	m_crlf = text.contains(QLatin1String("\r\n"));
	text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
	m_editor->setPlainText(text);
	m_editor->document()->setModified(false);
	return true;
}

void CodeEditorTab::reload()
{
	if (!m_virtualTitle.isEmpty() || m_editor->isDocumentShared()) {
		if (m_editor->isDocumentShared() && !isModified()) {
			// Reload through the shared document so both views stay in sync.
			const int line = m_editor->textCursor().blockNumber();
			load();
			m_editor->goToLine(line);
		}
		return;
	}
	const int line = m_editor->textCursor().blockNumber();
	const int col = m_editor->textCursor().positionInBlock();
	load();
	m_editor->goToLine(line, col);
	if (auto *lsp = m_editor->lspClient()) {
		lsp->changeDocument(m_path, m_editor->toPlainText());
	}
	refreshGitGutter();
}

bool CodeEditorTab::save()
{
	if (m_path.isEmpty()) {
		return false;
	}
	QString text = m_editor->toPlainText();
	if (QSettings().value(QStringLiteral("editor/trimTrailingWhitespace"), true).toBool()) {
		QStringList lines = text.split(QLatin1Char('\n'));
		for (QString &l : lines) {
			qsizetype end = l.size();
			while (end > 0 && (l[end - 1] == QLatin1Char(' ') || l[end - 1] == QLatin1Char('\t'))) {
				--end;
			}
			l.truncate(end);
		}
		const QString trimmed = lines.join(QLatin1Char('\n'));
		if (trimmed != text) {
			// Only touch lines that changed so the undo history stays readable.
			QTextCursor c(m_editor->document());
			c.beginEditBlock();
			for (QTextBlock b = m_editor->document()->begin(); b.isValid(); b = b.next()) {
				const QString t = b.text();
				qsizetype end = t.size();
				while (end > 0 && (t[end - 1] == QLatin1Char(' ') || t[end - 1] == QLatin1Char('\t'))) {
					--end;
				}
				if (end != t.size() && !(b == m_editor->textCursor().block())) {
					QTextCursor lc(b);
					lc.setPosition(b.position() + int(end));
					lc.setPosition(b.position() + int(t.size()), QTextCursor::KeepAnchor);
					lc.removeSelectedText();
				}
			}
			c.endEditBlock();
			text = m_editor->toPlainText();
		}
	}
	if (m_crlf) {
		text.replace(QLatin1Char('\n'), QLatin1String("\r\n"));
	}
	m_saving = true;
	QSaveFile f(m_path);
	bool ok = f.open(QIODevice::WriteOnly);
	if (ok) {
		if (m_bom) {
			f.write("\xEF\xBB\xBF");
		}
		f.write(text.toUtf8());
		ok = f.commit();
	}
	QTimer::singleShot(300, this, [this] {
		m_saving = false;
		if (!m_watcher.files().contains(m_path) && QFileInfo::exists(m_path)) {
			m_watcher.addPath(m_path);
		}
	});
	if (ok) {
		m_editor->document()->setModified(false);
		if (auto *lsp = m_editor->lspClient()) {
			lsp->saveDocument(m_path);
		}
		m_gitTimer.start();
	}
	return ok;
}

bool CodeEditorTab::saveAs(const QString &path)
{
	if (!m_path.isEmpty()) {
		m_watcher.removePath(m_path);
	}
	m_path = QDir::cleanPath(path);
	m_virtualTitle.clear();
	m_editor->setFilePath(m_path);
	m_editor->setLanguage(Languages::forFile(m_path));
	const bool ok = save();
	m_watcher.addPath(m_path);
	emit titleChanged();
	attachLanguageServer();
	updateBreadcrumbs();
	return ok;
}

// ---------------------------------------------------------------------------
// Symbols and breadcrumbs
// ---------------------------------------------------------------------------

QList<LspSymbol> CodeEditorTab::fallbackSymbols() const
{
	// Lightweight outline for files without a language server, using the
	// language's outline rules from languages.json.
	QList<LspSymbol> out;
	const LanguageDef &lang = m_editor->language();
	if (lang.outline.isEmpty()) {
		return out;
	}
	for (QTextBlock b = m_editor->document()->begin(); b.isValid() && out.size() < 2000; b = b.next()) {
		const QString text = b.text();
		for (const OutlineRule &rule : lang.outline) {
			const QRegularExpressionMatch m = rule.pattern.match(text);
			if (!m.hasMatch()) {
				continue;
			}
			LspSymbol s;
			s.name = m.captured(rule.nameGroup).trimmed();
			if (s.name.isEmpty()) {
				continue;
			}
			s.kind = rule.kindGroup > 0 ? Languages::symbolKindForWord(m.captured(rule.kindGroup)) : rule.kind;
			s.detail = rule.kindGroup > 0 ? m.captured(rule.kindGroup) : QString();
			s.line = s.endLine = b.blockNumber();
			s.character = int(m.capturedStart(rule.nameGroup));
			out << s;
			break;
		}
	}
	return out;
}

void CodeEditorTab::refreshSymbols()
{
	if (m_editor->isDocumentShared() && m_editor->lspClient() && !m_editor->property("ryteAnnounced").toBool()) {
		return; // secondary split views mirror their source tab's symbols
	}
	LspClient *lsp = m_editor->lspClient();
	if (lsp && lsp->isReady() && !m_path.isEmpty()) {
		lsp->changeDocument(m_path, m_editor->toPlainText());
		QPointer<CodeEditorTab> self(this);
		lsp->requestSymbols(m_path, [self](QList<LspSymbol> symbols) {
			if (!self) {
				return;
			}
			self->m_symbols = symbols.isEmpty() ? self->fallbackSymbols() : symbols;
			self->updateBreadcrumbs();
			emit self->symbolsChanged();
		});
		return;
	}
	m_symbols = fallbackSymbols();
	updateBreadcrumbs();
	emit symbolsChanged();
}

void CodeEditorTab::updateBreadcrumbs()
{
	if (!m_breadcrumbs || m_path.isEmpty()) {
		if (m_breadcrumbs) {
			m_breadcrumbs->setVisible(false);
		}
		return;
	}
	QList<LspSymbol> chain;
	symbolPath(m_symbols, m_editor->textCursor().blockNumber(), &chain);
	QStringList names;
	for (const LspSymbol &s : chain) {
		names << s.name;
	}
	const QString key = m_path + QLatin1Char('|') + names.join(QLatin1Char('/'));
	if (key == m_lastCrumbSymbol) {
		return;
	}
	m_lastCrumbSymbol = key;
	m_breadcrumbs->setVisible(true);

	while (QLayoutItem *item = m_crumbLayout->takeAt(0)) {
		delete item->widget();
		delete item;
	}
	const QString root = LanguageServers::instance().workspace();
	const QString rel = root.isEmpty() ? QFileInfo(m_path).fileName() : QDir(root).relativeFilePath(m_path);
	const QStringList parts = rel.split(QLatin1Char('/'), Qt::SkipEmptyParts);
	auto separator = [this] {
		auto *sep = new QLabel(m_breadcrumbs);
		sep->setPixmap(RYTE_THEME.pixmap(QStringLiteral("chevron-right"), 12, RYTE_THEME.theme().color("textMuted")));
		m_crumbLayout->addWidget(sep);
	};
	QString accumulated = root;
	for (int i = 0; i < parts.size(); ++i) {
		accumulated = accumulated.isEmpty() ? parts.at(i) : accumulated + QLatin1Char('/') + parts.at(i);
		auto *b = crumbButton(parts.at(i), i == parts.size() - 1 ? QStringLiteral("file-code") : QString(), m_breadcrumbs);
		const QString target = accumulated;
		connect(b, &QToolButton::clicked, this, [this, target] { emit breadcrumbFileClicked(target); });
		m_crumbLayout->addWidget(b);
		if (i < parts.size() - 1 || !chain.isEmpty()) {
			separator();
		}
	}
	for (int i = 0; i < chain.size(); ++i) {
		const LspSymbol sym = chain.at(i);
		auto *b = crumbButton(sym.name, QStringLiteral("project"), m_breadcrumbs);
		connect(b, &QToolButton::clicked, this, [this, b] {
			// Jump menu of top-level symbols.
			QMenu menu(this);
			for (const LspSymbol &s : m_symbols) {
				menu.addAction(s.name, this, [this, s] { m_editor->goToLine(s.line, s.character); });
			}
			menu.exec(b->mapToGlobal(QPoint(0, b->height())));
		});
		m_crumbLayout->addWidget(b);
		if (i < chain.size() - 1) {
			separator();
		}
	}
	m_crumbLayout->addStretch();
}

// ---------------------------------------------------------------------------
// Git gutter
// ---------------------------------------------------------------------------

void CodeEditorTab::refreshGitGutter()
{
	auto &git = GitService::instance();
	if (m_path.isEmpty() || !git.isRepository()) {
		m_editor->setLineChanges({});
		return;
	}
	QPointer<CodeEditorTab> self(this);
	git.run({ QStringLiteral("--no-optional-locks"), QStringLiteral("diff"), QStringLiteral("-U0"), QStringLiteral("--no-color"),
				QStringLiteral("--no-ext-diff"), QStringLiteral("--"), m_path },
		[self](bool ok, const QString &out) {
			if (!self) {
				return;
			}
			QHash<int, QChar> changes;
			if (ok) {
				static const QRegularExpression hunk(QStringLiteral("^@@ -(\\d+)(?:,(\\d+))? \\+(\\d+)(?:,(\\d+))? @@"), QRegularExpression::MultilineOption);
				auto it = hunk.globalMatch(out);
				while (it.hasNext()) {
					const QRegularExpressionMatch m = it.next();
					const int oldCount = m.captured(2).isEmpty() ? 1 : m.captured(2).toInt();
					const int newStart = m.captured(3).toInt();
					const int newCount = m.captured(4).isEmpty() ? 1 : m.captured(4).toInt();
					if (newCount == 0) {
						changes.insert(qMax(0, newStart - 1), QLatin1Char('D'));
						continue;
					}
					const QChar kind = oldCount == 0 ? QLatin1Char('A') : QLatin1Char('M');
					for (int l = newStart; l < newStart + newCount; ++l) {
						changes.insert(l - 1, kind);
					}
				}
			}
			self->m_editor->setLineChanges(changes);
		},
		true);
}

void CodeEditorTab::showFind(bool replace)
{
	positionFindBar();
	m_findBar->open(replace);
	positionFindBar();
}

void CodeEditorTab::positionFindBar()
{
	m_findBar->adjustSize();
	const int w = qMin(520, width() - 40);
	m_findBar->resize(w, m_findBar->sizeHint().height());
	m_findBar->move(width() - w - 24 - 96, m_breadcrumbs->isVisible() ? m_breadcrumbs->height() + 6 : 8);
}

void CodeEditorTab::resizeEvent(QResizeEvent *event)
{
	EditorTab::resizeEvent(event);
	positionFindBar();
}
