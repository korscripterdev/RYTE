// IntelliSense (the suggest widget) and inline suggestions (ghost text).
#include "editor/CompletionBridge.h"
#include "editor/CodeEditor.h"

#include "core/Hangul.h"
#include "extensions/ExtensionManager.h"

#include "core/Settings.h"
#include "editor/CodeHighlighter.h"
#include "editor/InlineCompletion.h"
#include "editor/Snippets.h"
#include "editor/SuggestWidget.h"
#include "theme/ThemeManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QKeyEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSet>
#include <QTextBlock>
#include <QToolTip>

namespace {

bool isWordCharacter(QChar c)
{
	return c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('$');
}

QSet<CodeEditor *> &editorRegistry()
{
	static QSet<CodeEditor *> editors;
	return editors;
}

// Strength of a guessed kind: a name seen as a class beats one seen as a plain word.
int kindRank(int kind)
{
	switch (kind) {
	case 7: case 22: case 13: case 8: return 6;
	case 3: return 5;
	case 2: return 4;
	case 6: return 3;
	case 10: return 2;
	default: return 1;
	}
}

} // namespace

void CodeEditor::registerEditor(bool add)
{
	if (add) {
		editorRegistry().insert(this);
	} else {
		editorRegistry().remove(this);
	}
}

QList<CodeEditor *> CodeEditor::openEditors()
{
	return editorRegistry().values();
}

// ---------------------------------------------------------------------------
// Suggest widget
// ---------------------------------------------------------------------------

void CodeEditor::setupSuggest()
{
	m_suggest = new SuggestWidget(this);
	connect(m_suggest, &SuggestWidget::accepted, this, [this] { acceptSuggestion(); });
	connect(m_suggest, &SuggestWidget::currentChanged, this, [this] {
		m_resolveTimer.start();
		updateSuggestPreview();
	});
	m_resolveTimer.setSingleShot(true);
	m_resolveTimer.setInterval(70);
	connect(&m_resolveTimer, &QTimer::timeout, this, [this] {
		const SuggestWidget::Entry *e = m_suggest->current();
		if (!e || !m_suggest->isOpen() || e->source != QLatin1String("lsp") || !m_lsp || !m_lsp->isReady()) {
			return;
		}
		if (!e->item.documentation.isEmpty() && !e->item.detail.isEmpty()) {
			return;
		}
		const QString label = e->item.label;
		QPointer<CodeEditor> self(this);
		m_lsp->resolveCompletion(e->item, [self, label](LspCompletionItem resolved) {
			if (!self || !self->m_suggest->isOpen()) {
				return;
			}
			const SuggestWidget::Entry *now = self->m_suggest->current();
			if (now && now->item.label == label) {
				self->m_suggest->updateCurrent(resolved);
			}
		});
	});
	m_requeryTimer.setSingleShot(true);
	m_requeryTimer.setInterval(40);
	connect(&m_requeryTimer, &QTimer::timeout, this, [this] { triggerCompletion(m_suggestExplicit); });

	m_inlineTimer.setSingleShot(true);
	connect(&m_inlineTimer, &QTimer::timeout, this, [this] { requestInlineSuggest(false); });
	m_aiTimer.setSingleShot(true);
	connect(&m_aiTimer, &QTimer::timeout, this, [this] { requestAiSuggest(); });
	connect(&CompletionBridge::service(), &Completion::CompletionService::completed, this, &CodeEditor::engineResult);
	registerEditor(true);
}

bool CodeEditor::isSuggestOpen() const
{
	return m_suggest && m_suggest->isOpen();
}

void CodeEditor::dismissSuggest()
{
	if (!m_suggest) {
		return;
	}
	m_requeryTimer.stop();
	m_resolveTimer.stop();
	if (m_suggest->isOpen()) {
		m_suggest->dismiss();
	}
	m_snippetChoice = false;
	m_pathMode = false;
	if (!m_engineOpening) {
		m_engineList.ticket = -1; // dismissed: a late engine answer must not reopen it
	}
	if (m_ghost.preview) {
		clearGhost();
	}
}

QList<SuggestWidget::Entry> CodeEditor::snippetEntries() const
{
	QList<SuggestWidget::Entry> out;
	if (!m_opt.snippets || m_opt.snippetSuggestions == QLatin1String("none")) {
		return out;
	}
	const int group = m_opt.snippetSuggestions == QLatin1String("top") ? -1 : m_opt.snippetSuggestions == QLatin1String("bottom") ? 1 : 0;
	for (const Snippet &s : Snippets::forLanguage(m_lang->id)) {
		SuggestWidget::Entry e;
		e.source = QStringLiteral("snippet");
		e.locality = group;
		e.item.label = s.prefix;
		e.item.filterText = s.prefix;
		e.item.insertText = s.body;
		e.item.isSnippet = true;
		e.item.kind = 15;
		e.item.labelDetail = Snippets::displayDescription(s);
		e.item.detail = e.item.labelDetail;
		out << e;
	}
	return out;
}

QString CodeEditor::suggestPrefix() const
{
	const QTextCursor caret = textCursor();
	if (m_suggestStart < 0 || caret.position() < m_suggestStart || caret.block() != document()->findBlock(m_suggestStart)) {
		return wordPrefix();
	}
	QTextCursor span(document());
	span.setPosition(m_suggestStart);
	span.setPosition(caret.position(), QTextCursor::KeepAnchor);
	return span.selectedText();
}

QList<SuggestWidget::Entry> CodeEditor::pathEntries()
{
	QList<SuggestWidget::Entry> out;
	m_pathMode = false;
	if (!Settings::boolValue("editor.suggest.paths")) {
		return out;
	}
	// Inside a string literal whose text so far looks like a path.
	const QTextCursor caret = textCursor();
	const QString before = caret.block().text().left(caret.positionInBlock());
	int quote = -1;
	QChar quoteChar;
	for (int i = 0; i < before.size(); ++i) {
		const QChar ch = before.at(i);
		if (ch == QLatin1Char('\\')) {
			++i;
			continue;
		}
		if (quote < 0 && (ch == QLatin1Char('"') || ch == QLatin1Char('\'') || ch == QLatin1Char('`'))) {
			quote = i;
			quoteChar = ch;
		} else if (quote >= 0 && ch == quoteChar) {
			quote = -1;
		}
	}
	if (quote < 0) {
		return out;
	}
	const QString content = before.mid(quote + 1);
	if (!content.contains(QLatin1Char('/')) && !content.startsWith(QLatin1Char('.'))) {
		return out;
	}
	const int slash = int(content.lastIndexOf(QLatin1Char('/')));
	const QString dirPart = slash >= 0 ? content.left(slash + 1) : QString();
	QString base;
	if (dirPart.startsWith(QLatin1Char('/')) || (dirPart.size() > 1 && dirPart.at(1) == QLatin1Char(':'))) {
		base = dirPart;
	} else if (!m_filePath.isEmpty()) {
		base = QFileInfo(m_filePath).absoluteDir().filePath(dirPart);
	} else {
		return out;
	}
	const QDir dir(base);
	if (!dir.exists()) {
		return out;
	}
	const QFileInfoList list = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDir::DirsFirst | QDir::IgnoreCase);
	for (const QFileInfo &info : list.mid(0, 800)) {
		SuggestWidget::Entry e;
		e.source = QStringLiteral("path");
		e.item.label = info.fileName() + (info.isDir() ? QStringLiteral("/") : QString());
		e.item.filterText = info.fileName();
		e.item.insertText = e.item.label;
		e.item.kind = info.isDir() ? 19 : 17;
		e.item.detail = info.isDir() ? QString() : QLocale().formattedDataSize(info.size());
		out << e;
	}
	m_pathMode = true;
	m_suggestStart = caret.position() - int(content.size() - (slash + 1));
	return out;
}

QList<SuggestWidget::Entry> CodeEditor::wordEntries(const QString &prefix) const
{
	QList<SuggestWidget::Entry> out;
	QHash<QString, int> kinds;
	QHash<QString, int> locality;
	const QTextCursor caret = textCursor();
	const int caretPos = caret.position();
	const int wordStart = caretPos - int(prefix.size());
	const QString lineBefore = caret.block().text().left(caret.positionInBlock() - prefix.size());
	const bool member = lineBefore.endsWith(QLatin1Char('.')) || lineBefore.endsWith(QLatin1String("->")) || lineBefore.endsWith(QLatin1String("::"));

	static const QRegularExpression wordRe(QStringLiteral("[\\p{L}_$][\\p{L}\\p{N}_$]*"));
	static const QRegularExpression functionRe(QStringLiteral("\\b(?:def|function|func|fn|fun|sub|proc|void|int|bool|auto|static|async)\\s+\\**([A-Za-z_$][\\w$]*)\\s*[(<]"));
	static const QRegularExpression cFunctionRe(QStringLiteral("\\b([A-Za-z_][\\w]*)\\s*\\([^()\\n;]*\\)\\s*(?:const\\s*)?(?:->\\s*[\\w:<>]+\\s*)?\\{"));
	static const QRegularExpression typeRe(QStringLiteral("\\b(class|struct|interface|enum|trait|type|record|protocol|object|union)\\s+([A-Za-z_$][\\w$]*)"));
	static const QRegularExpression variableRe(QStringLiteral("\\b(?:let|const|var|val|auto|my|local|mut)\\s+([A-Za-z_$][\\w$]*)"));
	static const QRegularExpression assignRe(QStringLiteral("(?:^|[;{(,]\\s*|\\n\\s*)([A-Za-z_$][\\w$]*)\\s*(?::\\s*[\\w<>\\[\\], ]+)?\\s*=(?!=)"));
	static const QRegularExpression memberCallRe(QStringLiteral("(?:\\.|->)([A-Za-z_$][\\w$]*)\\s*\\("));
	static const QRegularExpression memberRe(QStringLiteral("(?:\\.|->)([A-Za-z_$][\\w$]*)"));
	static const QSet<QString> notFunctions = { QStringLiteral("if"), QStringLiteral("for"), QStringLiteral("while"), QStringLiteral("switch"),
		QStringLiteral("catch"), QStringLiteral("return"), QStringLiteral("sizeof"), QStringLiteral("elif"), QStringLiteral("foreach") };

	const auto setKind = [&](const QString &word, int kind) {
		if (word.size() < 2) {
			return;
		}
		const int old = kinds.value(word, 0);
		if (old == 0 || kindRank(kind) > kindRank(old)) {
			kinds.insert(word, kind);
		}
	};
	const bool hangulWords = Settings::boolValue("editor.suggest.hangulWords");
	const auto scan = [&](const QString &text, bool current) {
		auto it = wordRe.globalMatch(text);
		int count = 0;
		while (it.hasNext() && count < 60000) {
			const QRegularExpressionMatch m = it.next();
			++count;
			const QString w = m.captured();
			if (current && m.capturedStart() == wordStart) {
				continue; // the word being typed
			}
			setKind(w, 1);
			// "파일을" also offers "파일".
			if (hangulWords && w.size() > 1 && Hangul::isSyllable(w.back())) {
				if (const int particle = Hangul::particleLength(w)) {
					setKind(w.left(w.size() - particle), 1);
				}
			}
			if (current) {
				const int d = qAbs(int(m.capturedStart()) - caretPos);
				const auto old = locality.constFind(w);
				if (old == locality.constEnd() || d < *old) {
					locality.insert(w, d);
				}
			} else if (!locality.contains(w)) {
				locality.insert(w, 10000000);
			}
		}
		for (const QRegularExpression *re : { &memberRe }) {
			auto mit = re->globalMatch(text);
			while (mit.hasNext()) {
				setKind(mit.next().captured(1), 10);
			}
		}
		auto calls = memberCallRe.globalMatch(text);
		while (calls.hasNext()) {
			setKind(calls.next().captured(1), 2);
		}
		auto vars = variableRe.globalMatch(text);
		while (vars.hasNext()) {
			setKind(vars.next().captured(1), 6);
		}
		auto assigns = assignRe.globalMatch(text);
		while (assigns.hasNext()) {
			setKind(assigns.next().captured(1), 6);
		}
		auto fns = functionRe.globalMatch(text);
		while (fns.hasNext()) {
			setKind(fns.next().captured(1), 3);
		}
		auto cfns = cFunctionRe.globalMatch(text);
		while (cfns.hasNext()) {
			const QString name = cfns.next().captured(1);
			if (!notFunctions.contains(name)) {
				setKind(name, 3);
			}
		}
		auto types = typeRe.globalMatch(text);
		while (types.hasNext()) {
			const QRegularExpressionMatch m = types.next();
			const QString keyword = m.captured(1);
			const int kind = keyword == QLatin1String("struct") ? 22 : keyword == QLatin1String("enum") ? 13
				: keyword == QLatin1String("interface") || keyword == QLatin1String("trait") || keyword == QLatin1String("protocol") ? 8 : 7;
			setKind(m.captured(2), kind);
		}
	};

	if (m_opt.wordBased) {
		QString text = toPlainText();
		if (text.size() > 400000) {
			const int from = qMax(0, caretPos - 200000);
			text = text.mid(from, 400000);
		}
		scan(text, true);
		const QString mode = Settings::stringValue("editor.wordBasedSuggestionsMode");
		if (mode != QLatin1String("currentDocument")) {
			int scanned = 0;
			for (CodeEditor *other : editorRegistry()) {
				if (other == this || other->document() == document() || scanned >= 8) {
					continue;
				}
				if (mode == QLatin1String("matchingDocuments") && other->m_lang != m_lang) {
					continue;
				}
				scan(other->toPlainText().left(200000), false);
				++scanned;
			}
		}
	}
	const QSet<QString> keywords(Languages::keywords(*m_lang).cbegin(), Languages::keywords(*m_lang).cend());
	for (auto it = kinds.constBegin(); it != kinds.constEnd(); ++it) {
		if (keywords.contains(it.key()) || it.key() == prefix || (!hangulWords && Hangul::hasHangul(it.key()))) {
			continue;
		}
		SuggestWidget::Entry e;
		e.source = QStringLiteral("word");
		e.item.label = e.item.insertText = e.item.filterText = it.key();
		e.item.kind = it.value();
		e.locality = locality.value(it.key(), 10000000);
		// After '.' / '->' / '::' members come first.
		if (member && (it.value() == 2 || it.value() == 10)) {
			e.locality -= 20000000;
		}
		if (!Settings::boolValue("editor.suggest.localityBonus")) {
			e.locality = 0;
		}
		out << e;
	}
	if (!member) {
		for (const QString &k : keywords) {
			if (k.size() < 2) {
				continue;
			}
			SuggestWidget::Entry e;
			e.source = QStringLiteral("keyword");
			e.item.label = e.item.insertText = e.item.filterText = k;
			e.item.kind = 14;
			out << e;
		}
	}
	return out;
}

void CodeEditor::triggerCompletion(bool explicitRequest)
{
	if (!m_suggest) {
		return;
	}
	const QString prefix = wordPrefix();
	const QTextCursor caret = textCursor();
	m_suggestStart = caret.position() - int(prefix.size());
	m_suggestExplicit = explicitRequest;
	const int requestId = ++m_completionRequest;
	const QList<SuggestWidget::Entry> paths = pathEntries();
	if (m_pathMode) {
		m_suggestIncomplete = false;
		openSuggest(paths, true, true);
		return;
	}
	const QString before = caret.block().text().left(caret.positionInBlock() - prefix.size());
	QString triggerCharacter;
	if (prefix.isEmpty() && !before.isEmpty()) {
		triggerCharacter = before.right(1);
	}
	// Extensions' completion providers answer first; their items join the server's.
	auto &extensions = ExtensionManager::instance();
	if (!m_filePath.isEmpty() && extensions.hasProviders(QStringLiteral("completion"), m_lang->id)) {
		QPointer<CodeEditor> self(this);
		extensions.completions(m_filePath, m_lang->id, caret.blockNumber(), caret.positionInBlock(), triggerCharacter,
			[self, requestId, explicitRequest, triggerCharacter](QList<LspCompletionItem> items, bool incomplete) {
				if (!self || requestId != self->m_completionRequest) {
					return;
				}
				QList<SuggestWidget::Entry> entries;
				for (const LspCompletionItem &item : items) {
					SuggestWidget::Entry e;
					e.item = item;
					e.source = QStringLiteral("extension");
					entries << e;
				}
				self->completeWith(entries, incomplete, explicitRequest, triggerCharacter, requestId);
			});
		return;
	}
	completeWith({}, false, explicitRequest, triggerCharacter, requestId);
}

void CodeEditor::completeWith(const QList<SuggestWidget::Entry> &extensionEntries, bool extensionIncomplete, bool explicitRequest,
	const QString &triggerCharacter, int requestId)
{
	const QTextCursor caret = textCursor();
	const QString prefix = wordPrefix();
	// After "x." / "x->" / "X::" only members belong in the list, not snippets.
	const QString beforeWord = caret.block().text().left(caret.positionInBlock() - int(prefix.size()));
	const bool memberAccess = beforeWord.endsWith(QLatin1Char('.')) || beforeWord.endsWith(QLatin1String("->")) || beforeWord.endsWith(QLatin1String("::"));
	if (m_lsp && m_lsp->isReady() && !m_filePath.isEmpty()) {
		if (m_changeTimer.isActive()) {
			m_changeTimer.stop();
			syncLsp();
		}
		QPointer<CodeEditor> self(this);
		const QStringList triggers = m_lsp->completionTriggerCharacters();
		m_lsp->requestCompletionList(m_filePath, caret.blockNumber(), caret.positionInBlock(),
			triggers.contains(triggerCharacter) ? triggerCharacter : QString(),
			[self, requestId, explicitRequest, extensionEntries, extensionIncomplete, memberAccess](QList<LspCompletionItem> items, bool incomplete) {
				if (!self || requestId != self->m_completionRequest) {
					return;
				}
				self->m_suggestIncomplete = incomplete || extensionIncomplete;
				QList<SuggestWidget::Entry> entries = extensionEntries;
				for (const LspCompletionItem &item : items) {
					SuggestWidget::Entry e;
					e.item = item;
					e.source = QStringLiteral("lsp");
					entries << e;
				}
				const bool serverHasItems = !items.isEmpty() || !extensionEntries.isEmpty();
				if (!memberAccess) {
					entries += self->snippetEntries();
				}
				if (!serverHasItems && Settings::boolValue("editor.wordBasedSuggestions")) {
					entries += self->wordEntries(self->wordPrefix());
				}
				self->openSuggestWithEngine(entries, explicitRequest, serverHasItems, requestId);
			});
		return;
	}
	m_suggestIncomplete = extensionIncomplete;
	QList<SuggestWidget::Entry> entries = extensionEntries;
	if (!memberAccess) {
		entries += snippetEntries();
	}
	if (extensionEntries.isEmpty() || Settings::boolValue("editor.wordBasedSuggestions")) {
		entries += wordEntries(prefix);
	}
	openSuggestWithEngine(entries, explicitRequest, !extensionEntries.isEmpty(), requestId);
}

void CodeEditor::showCompletions(const QList<LspCompletionItem> &items, const QString &prefix, bool explicitRequest)
{
	Q_UNUSED(prefix)
	QList<SuggestWidget::Entry> entries;
	for (const LspCompletionItem &item : items) {
		SuggestWidget::Entry e;
		e.item = item;
		e.source = QStringLiteral("lsp");
		entries << e;
	}
	m_suggestStart = textCursor().selectionStart();
	m_suggestIncomplete = false;
	openSuggest(entries, explicitRequest, true);
}

void CodeEditor::openSuggest(const QList<SuggestWidget::Entry> &entries, bool explicitRequest, bool serverItems)
{
	const QTextCursor caret = textCursor();
	// A selected snippet placeholder is being filled in, not completed.
	if (!m_snippetChoice && caret.hasSelection()) {
		dismissSuggest();
		return;
	}
	// The caret left the word the list was asked for.
	if (!m_snippetChoice && (caret.position() < m_suggestStart || caret.block() != document()->findBlock(m_suggestStart))) {
		dismissSuggest();
		return;
	}
	const QString prefix = m_snippetChoice ? QString() : suggestPrefix();
	m_lastCompletionLabels.clear();
	for (const SuggestWidget::Entry &e : entries) {
		if (e.source != QLatin1String("snippet") && e.source != QLatin1String("keyword")) {
			m_lastCompletionLabels << (e.item.insertText.isEmpty() || e.item.isSnippet ? e.item.label : e.item.insertText);
		}
	}
	m_suggest->setOptions(Settings::intValue("editor.suggest.maxVisible"), Settings::stringValue("editor.suggest.filter") == QLatin1String("contains"),
		Settings::stringValue("editor.suggestSelection"), Settings::boolValue("editor.suggest.showInlineDetails"), m_opt.suggestIcons);
	m_suggest->setEditorFont(font());
	m_suggest->setEntries(entries);
	const int count = m_suggest->filter(prefix);
	if (count == 0 || (!explicitRequest && prefix.isEmpty() && !serverItems && !m_snippetChoice)) {
		dismissSuggest();
		return;
	}
	positionSuggest();
	updateSuggestPreview();
}

void CodeEditor::positionSuggest()
{
	QTextCursor start(document());
	start.setPosition(qBound(0, m_suggestStart, document()->characterCount() - 1));
	const QRect r = cursorRect(start);
	const QPoint global = viewport()->mapToGlobal(r.topLeft());
	m_suggest->popup(QRect(global - QPoint(m_opt.suggestIcons ? 26 : 8, 0), r.size()));
}

void CodeEditor::refilterSuggest()
{
	if (!isSuggestOpen()) {
		return;
	}
	const QTextCursor caret = textCursor();
	if (caret.position() < m_suggestStart || caret.block() != document()->findBlock(m_suggestStart)) {
		dismissSuggest();
		return;
	}
	const QString span = caret.block().text().mid(m_suggestStart - caret.block().position(), caret.position() - m_suggestStart);
	for (const QChar c : span) {
		const bool pathChar = m_pathMode && (c == QLatin1Char('-') || c == QLatin1Char('.') || c == QLatin1Char(' ') || c == QLatin1Char('@'));
		if (!isWordCharacter(c) && !pathChar) {
			dismissSuggest();
			if (m_pathMode && c == QLatin1Char('/')) {
				m_suggestTimer.start(); // into the folder
			}
			return;
		}
	}
	if (m_suggestIncomplete) {
		m_requeryTimer.start();
		return;
	}
	if (m_suggest->filter(suggestPrefix()) == 0) {
		dismissSuggest();
		return;
	}
	positionSuggest();
}

bool CodeEditor::handleSuggestKey(QKeyEvent *event)
{
	if (!isSuggestOpen()) {
		return false;
	}
	const Qt::KeyboardModifiers mods = event->modifiers() & ~Qt::KeypadModifier;
	const int key = event->key();
	if (mods == Qt::NoModifier && (key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_PageUp || key == Qt::Key_PageDown)) {
		m_suggestNavigated = true; // late engine results no longer reorder the list
	}
	if (mods == Qt::NoModifier) {
		switch (key) {
		case Qt::Key_Up:
			m_suggest->moveSelection(-1);
			return true;
		case Qt::Key_Down:
			m_suggest->moveSelection(1);
			return true;
		case Qt::Key_PageUp:
			m_suggest->movePage(-1);
			return true;
		case Qt::Key_PageDown:
			m_suggest->movePage(1);
			return true;
		case Qt::Key_Escape:
			dismissSuggest();
			return true;
		case Qt::Key_Tab:
			acceptSuggestion();
			return true;
		case Qt::Key_Return:
		case Qt::Key_Enter:
			if (m_opt.acceptOnEnter) {
				acceptSuggestion();
				return true;
			}
			dismissSuggest();
			return false;
		default:
			break;
		}
	}
	if ((mods == Qt::ControlModifier || mods == Qt::MetaModifier) && key == Qt::Key_Space) {
		m_suggest->toggleDetails();
		return true;
	}
	if (key == Qt::Key_Left || key == Qt::Key_Right || key == Qt::Key_Home || key == Qt::Key_End) {
		// Moving the caret: the list follows (refilterSuggest after the move) or closes.
		QTimer::singleShot(0, this, [this] { refilterSuggest(); });
		return false;
	}
	// Commit characters: accept, then type the character.
	const QString text = event->text();
	if (text.size() == 1 && !isWordCharacter(text.front()) && Settings::boolValue("editor.acceptSuggestionOnCommitCharacter")) {
		if (const SuggestWidget::Entry *e = m_suggest->current()) {
			if (e->item.commitCharacters.contains(text)) {
				acceptSuggestion();
			}
		}
	}
	return false;
}

void CodeEditor::acceptSuggestion()
{
	const SuggestWidget::Entry *current = m_suggest ? m_suggest->current() : nullptr;
	if (!current) {
		dismissSuggest();
		return;
	}
	const SuggestWidget::Entry e = *current;
	const QString prefix = suggestPrefix();
	const bool choice = m_snippetChoice;
	dismissSuggest();
	clearGhost();
	if (choice || (textCursor().hasSelection() && inSnippet() && e.source == QLatin1String("lsp") && e.item.kind == 12)) {
		// A ${1|one,two|} choice replaces the placeholder text.
		m_snippetChoice = false;
		QTextCursor c = textCursor();
		c.insertText(e.item.insertText.isEmpty() ? e.item.label : e.item.insertText);
		setTextCursor(c);
		return;
	}
	SuggestWidget::noteAccepted(e.item.label, prefix);

	QString insert = e.item.insertText.isEmpty() ? e.item.label : e.item.insertText;
	const QTextCursor caret = textCursor();
	int start = qMin(m_suggestStart, caret.position());
	int end = caret.position();
	if (e.item.hasEdit) {
		start = qMin(start, positionFor(e.item.edit.startLine, e.item.edit.startCharacter));
		end = qMax(end, positionFor(e.item.edit.endLine, e.item.edit.endCharacter));
	} else if (Settings::stringValue("editor.suggest.insertMode") == QLatin1String("replace")) {
		const QString line = caret.block().text();
		int i = caret.positionInBlock();
		while (i < line.size() && isWordCharacter(line.at(i))) {
			++i;
		}
		end = caret.block().position() + i;
	}
	if (e.source == QLatin1String("engine") && acceptEngineEntry(e, start, end)) {
		return;
	}
	// Cursors follow the text while the edits are made.
	QTextCursor range(document());
	range.setPosition(start);
	range.setPosition(end, QTextCursor::KeepAnchor);
	QList<QTextCursor> extra;
	for (const LspTextEdit &edit : e.item.additionalEdits) {
		QTextCursor c(document());
		c.setPosition(positionFor(edit.startLine, edit.startCharacter));
		c.setPosition(positionFor(edit.endLine, edit.endCharacter), QTextCursor::KeepAnchor);
		c.setKeepPositionOnInsert(false);
		extra << c;
	}
	range.beginEditBlock();
	for (int i = 0; i < extra.size(); ++i) {
		extra[i].insertText(e.item.additionalEdits.at(i).newText);
	}
	const bool snippet = e.item.isSnippet || e.source == QLatin1String("snippet") || insert.contains(QLatin1String("${"))
		|| (e.source == QLatin1String("lsp") && insert.contains(QLatin1String("$0")));
	if (snippet) {
		range.removeSelectedText();
		range.endEditBlock();
		setTextCursor(range);
		insertSnippet(insert, 0);
	} else {
		range.insertText(insert);
		range.endEditBlock();
		setTextCursor(range);
	}
	if (m_opt.parameterHints && (insert.endsWith(QLatin1Char('(')) || textCursor().block().text().left(textCursor().positionInBlock()).endsWith(QLatin1Char('(')))) {
		requestSignatureHelp();
	}
}

void CodeEditor::updateSuggestPreview()
{
	if (!isSuggestOpen() || !Settings::boolValue("editor.suggest.preview")) {
		if (m_ghost.preview) {
			clearGhost();
		}
		return;
	}
	const SuggestWidget::Entry *e = m_suggest->current();
	const QString prefix = suggestPrefix();
	const QString insert = e ? (e->item.insertText.isEmpty() ? e->item.label : e->item.insertText) : QString();
	if (!e || e->item.isSnippet || e->source == QLatin1String("snippet") || e->item.hasEdit || !insert.startsWith(prefix) || insert.size() <= prefix.size()
		|| insert.contains(QLatin1Char('\n'))) {
		if (m_ghost.preview) {
			clearGhost();
		}
		return;
	}
	setGhost(textCursor().position(), { insert.mid(prefix.size()) }, true);
}

void CodeEditor::suggestAfterTyping(const QString &typed)
{
	if (typed.isEmpty() || isReadOnly()) {
		return;
	}
	const QChar ch = typed.back();
	const QTextCursor caret = textCursor();
	const QString before = caret.block().text().left(caret.positionInBlock());
	QStringList triggers;
	if (m_opt.triggerCharacters) {
		triggers << QStringLiteral(".") << QStringLiteral("->") << QStringLiteral("::");
		if (m_lsp && m_lsp->isReady()) {
			triggers += m_lsp->completionTriggerCharacters();
		}
	}
	bool trigger = false;
	for (const QString &t : std::as_const(triggers)) {
		if (!t.isEmpty() && !t.front().isSpace() && before.endsWith(t) && !isWordCharacter(t.back())) {
			trigger = true;
			break;
		}
	}
	if (isSuggestOpen()) {
		if (trigger) {
			m_suggestTimer.start();
			return;
		}
		refilterSuggest();
		return;
	}
	if (!trigger && ch == QLatin1Char('/') && Settings::boolValue("editor.suggest.paths")) {
		int quotes = 0;
		for (const QChar q : before) {
			quotes += q == QLatin1Char('"') || q == QLatin1Char('\'') || q == QLatin1Char('`');
		}
		trigger = quotes % 2 == 1;
	}
	if (trigger) {
		m_suggestTimer.start();
	} else if (m_opt.quickSuggestions && isWordCharacter(ch) && wordPrefix().size() >= m_opt.suggestMinChars) {
		m_suggestTimer.start();
	}
}

// ---------------------------------------------------------------------------
// Inline suggestions (ghost text)
// ---------------------------------------------------------------------------

bool CodeEditor::ghostVisible() const
{
	if (m_ghost.position < 0 || m_ghost.alternatives.isEmpty()) {
		return false;
	}
	const QTextCursor c = textCursor();
	return !c.hasSelection() && c.position() == m_ghost.position && m_extraCursors.isEmpty();
}

QString CodeEditor::ghostText() const
{
	return m_ghost.alternatives.value(m_ghost.index);
}

void CodeEditor::setGhost(int position, const QStringList &texts, bool preview)
{
	QStringList clean;
	for (const QString &t : texts) {
		if (!t.isEmpty() && !clean.contains(t)) {
			clean << t;
		}
	}
	if (clean.isEmpty()) {
		clearGhost();
		return;
	}
	m_ghost.position = position;
	m_ghost.alternatives = clean;
	m_ghost.index = 0;
	m_ghost.preview = preview;
	viewport()->update();
}

void CodeEditor::clearGhost()
{
	if (m_ghost.position < 0 && m_ghost.alternatives.isEmpty()) {
		return;
	}
	m_ghost = Ghost();
	m_ghostEngine.clear();
	viewport()->update();
}

void CodeEditor::triggerInlineSuggestion()
{
	requestInlineSuggest(true);
}

void CodeEditor::cycleInlineSuggestion(int direction)
{
	if (!ghostVisible() || m_ghost.alternatives.size() < 2) {
		return;
	}
	const int n = int(m_ghost.alternatives.size());
	m_ghost.index = ((m_ghost.index + direction) % n + n) % n;
	emit statusMessage(tr("Inline suggestion %1/%2").arg(m_ghost.index + 1).arg(n));
	viewport()->update();
}

void CodeEditor::scheduleInlineSuggest()
{
	if (!Settings::boolValue("editor.autocomplete.enabled") || !Settings::boolValue("editor.inlineSuggest.enabled") || isReadOnly()
		|| textCursor().hasSelection() || !m_extraCursors.isEmpty()) {
		return;
	}
	m_inlineTimer.start(qMax(0, Settings::intValue("editor.inlineSuggest.delay")));
	if (InlineCompletion::AiProvider::instance().isEnabled()) {
		m_aiTimer.start(qMax(100, Settings::intValue("ai.inlineSuggest.delay")));
	}
}

InlineCompletion::Context CodeEditor::inlineContext() const
{
	InlineCompletion::Context ctx;
	const QTextCursor c = textCursor();
	ctx.languageId = m_lang->id;
	ctx.before = c.block().text().left(c.positionInBlock());
	ctx.after = c.block().text().mid(c.positionInBlock());
	ctx.line = c.blockNumber();
	ctx.lines = toPlainText().split(QLatin1Char('\n'));
	int others = 0;
	for (CodeEditor *other : editorRegistry()) {
		if (other != this && other->document() != document() && other->m_lang == m_lang && others < 4) {
			ctx.others << other->toPlainText().left(300000).split(QLatin1Char('\n'));
			++others;
		}
	}
	return ctx;
}

void CodeEditor::requestInlineSuggest(bool explicitRequest)
{
	if (!hasFocus() && !explicitRequest) {
		return;
	}
	if (isSuggestOpen() && Settings::boolValue("editor.suggest.preview")) {
		return; // the suggest preview is the inline suggestion now
	}
	if (textCursor().hasSelection() || !m_extraCursors.isEmpty()) {
		return;
	}
	const int position = textCursor().position();
	const int serial = ++m_inlineSerial;
	QStringList texts;
	if (Settings::boolValue("editor.inlineSuggest.local")) {
		for (const InlineCompletion::Proposal &p : InlineCompletion::propose(inlineContext())) {
			texts << p.text;
		}
	}
	if (!texts.isEmpty()) {
		setGhost(position, texts, false);
	} else if (explicitRequest) {
		clearGhost();
	}
	requestEngineInline(explicitRequest, serial, position);
	if (explicitRequest && InlineCompletion::AiProvider::instance().isEnabled()) {
		requestAiSuggest();
	}
	// The language server's inline completions (LSP 3.18) come first when they arrive.
	if (m_lsp && m_lsp->isReady() && !m_filePath.isEmpty() && Settings::boolValue("editor.inlineSuggest.languageServer")
		&& m_lsp->hasCapability(QStringLiteral("inlineCompletionProvider"))) {
		if (m_changeTimer.isActive()) {
			m_changeTimer.stop();
			syncLsp();
		}
		const QTextCursor c = textCursor();
		QPointer<CodeEditor> self(this);
		m_lsp->requestInlineCompletion(m_filePath, c.blockNumber(), c.positionInBlock(), explicitRequest,
			[self, serial, position](QList<LspInlineCompletion> items) {
				if (self) {
					self->showInlineItems(items, serial, position);
				}
			});
	}
	// Extensions' inline completion providers.
	auto &extensions = ExtensionManager::instance();
	if (!m_filePath.isEmpty() && extensions.hasProviders(QStringLiteral("inlineCompletion"), m_lang->id)) {
		const QTextCursor c = textCursor();
		QPointer<CodeEditor> self(this);
		extensions.inlineCompletions(m_filePath, m_lang->id, c.blockNumber(), c.positionInBlock(), explicitRequest,
			[self, serial, position](QList<LspInlineCompletion> items) {
				if (self) {
					self->showInlineItems(items, serial, position);
				}
			});
	}
}

void CodeEditor::showInlineItems(const QList<LspInlineCompletion> &items, int serial, int position)
{
	if (serial != m_inlineSerial || textCursor().position() != position || items.isEmpty()) {
		return;
	}
	QStringList proposals;
	for (const LspInlineCompletion &item : items) {
		QString text = item.text;
		if (item.hasRange) {
			// The proposal replaces the range: keep what goes after the caret.
			const int start = positionFor(item.range.startLine, item.range.startCharacter);
			const int typedLength = position - start;
			if (typedLength < 0 || typedLength > text.size()) {
				continue;
			}
			QTextCursor typed(document());
			typed.setPosition(start);
			typed.setPosition(position, QTextCursor::KeepAnchor);
			if (!text.startsWith(typed.selectedText())) {
				continue;
			}
			text = text.mid(typedLength);
		}
		if (!text.isEmpty()) {
			proposals << text;
		}
	}
	if (proposals.isEmpty()) {
		return;
	}
	QStringList all = proposals;
	if (m_ghost.position == position && !m_ghost.preview) {
		for (const QString &t : std::as_const(m_ghost.alternatives)) {
			if (!all.contains(t)) {
				all << t;
			}
		}
	}
	setGhost(position, all, false);
}

void CodeEditor::requestAiSuggest()
{
	auto &ai = InlineCompletion::AiProvider::instance();
	if (!ai.isEnabled() || !hasFocus() || textCursor().hasSelection() || isReadOnly()) {
		return;
	}
	if (isSuggestOpen()) {
		return;
	}
	const QTextCursor c = textCursor();
	const QString after = c.block().text().mid(c.positionInBlock());
	static const QRegularExpression closers(QStringLiteral("^[\\s)\\]}\"'`;,>]*$"));
	if (!closers.match(after).hasMatch()) {
		return;
	}
	const int position = c.position();
	const int contextLines = qMax(10, Settings::intValue("ai.inlineSuggest.contextLines"));
	const int firstLine = qMax(0, c.blockNumber() - contextLines);
	const int startPos = document()->findBlockByNumber(firstLine).position();
	const QTextBlock lastBlock = document()->findBlockByNumber(qMin(document()->blockCount() - 1, c.blockNumber() + 40));
	const int endPos = lastBlock.position() + lastBlock.length() - 1;
	const QString text = toPlainText();
	const QString prefix = text.mid(startPos, position - startPos);
	const QString suffix = text.mid(position, qMax(0, endPos - position));
	const QString before = c.block().text().left(c.positionInBlock());
	QPointer<CodeEditor> self(this);
	ai.complete(m_lang->id, QFileInfo(m_filePath).fileName(), prefix, suffix, this, [self, position, before, after](QString result, QString error) {
		if (!self) {
			return;
		}
		if (!error.isEmpty()) {
			emit self->statusMessage(error);
			return;
		}
		if (self->textCursor().position() != position || self->isSuggestOpen()) {
			return;
		}
		result = InlineCompletion::cleanAiText(result, before, after);
		if (result.trimmed().isEmpty()) {
			return;
		}
		QStringList all { result };
		if (self->m_ghost.position == position && !self->m_ghost.preview) {
			all += self->m_ghost.alternatives;
		}
		self->setGhost(position, all, false);
	});
}

bool CodeEditor::handleGhostKey(QKeyEvent *event)
{
	const Qt::KeyboardModifiers mods = event->modifiers() & ~Qt::KeypadModifier;
	const int key = event->key();
	// Alt+\ asks for an inline suggestion; Alt+] / Alt+[ show the next / previous one.
	if (mods == Qt::AltModifier && key == Qt::Key_Backslash) {
		triggerInlineSuggestion();
		return true;
	}
	if (!ghostVisible() || m_ghost.preview) {
		return false;
	}
	if (mods == Qt::AltModifier && (key == Qt::Key_BracketRight || key == Qt::Key_BracketLeft)) {
		cycleInlineSuggestion(key == Qt::Key_BracketRight ? 1 : -1);
		return true;
	}
	if (mods == Qt::NoModifier && key == Qt::Key_Tab) {
		acceptGhost(0);
		return true;
	}
	if ((mods == Qt::ControlModifier || mods == (Qt::ControlModifier | Qt::AltModifier)) && key == Qt::Key_Right) {
		acceptGhost(mods & Qt::AltModifier ? 2 : 1);
		return true;
	}
	if (mods == Qt::NoModifier && key == Qt::Key_Escape) {
		engineGhostDismissed();
		clearGhost();
		++m_inlineSerial;
		return true;
	}
	return false;
}

void CodeEditor::acceptGhost(int mode)
{
	if (!ghostVisible()) {
		return;
	}
	const QString text = ghostText();
	QString part = text;
	if (mode == 1) {
		static const QRegularExpression word(QStringLiteral("^\\s*(?:[\\p{L}\\p{N}_$]+|[^\\s\\p{L}\\p{N}_$]+)"));
		const QRegularExpressionMatch m = word.match(text);
		part = m.hasMatch() ? m.captured() : text.left(1);
	} else if (mode == 2) {
		const int nl = int(text.indexOf(QLatin1Char('\n')));
		part = nl < 0 ? text : text.left(nl + 1);
	}
	m_ghostAccepting = true;
	QTextCursor c = textCursor();
	const int insertedAt = c.position();
	c.insertText(part);
	setTextCursor(c);
	m_ghostAccepting = false;
	if (mode == 0) {
		engineGhostAccepted(text, insertedAt);
		clearGhost();
		return;
	}
	const QString rest = text.mid(part.size());
	if (rest.isEmpty()) {
		clearGhost();
	} else {
		m_ghost.position = textCursor().position();
		m_ghost.alternatives = { rest };
		m_ghost.index = 0;
		viewport()->update();
	}
}

void CodeEditor::ghostAfterTyping(const QString &typed)
{
	if (m_ghost.position < 0) {
		if (!typed.isEmpty()) {
			scheduleInlineSuggest();
		}
		return;
	}
	if (m_ghost.preview) {
		return;
	}
	const QTextCursor c = textCursor();
	const int pos = c.position();
	if (!typed.isEmpty() && pos > m_ghost.position && document()->findBlock(m_ghost.position) == c.block()) {
		QTextCursor span(document());
		span.setPosition(m_ghost.position);
		span.setPosition(pos, QTextCursor::KeepAnchor);
		const QString done = span.selectedText();
		const QString text = ghostText();
		if (text.startsWith(done) && text.size() > done.size()) {
			// Typing what the ghost shows keeps the rest of it.
			m_ghost.position = pos;
			m_ghost.alternatives = { text.mid(done.size()) };
			m_ghost.index = 0;
			viewport()->update();
			return;
		}
	}
	clearGhost();
	if (!typed.isEmpty()) {
		scheduleInlineSuggest();
	}
}

void CodeEditor::paintGhost(QPainter &p)
{
	if (!ghostVisible()) {
		return;
	}
	const Theme &t = RYTE_THEME.theme();
	const QTextCursor caret = textCursor();
	const QRect r = cursorRect(caret);
	const QFontMetricsF fm(font());
	QColor ghost = t.color("textMuted");
	ghost.setAlphaF(qMin(1.0, ghost.alphaF() * 0.85));
	QString text = ghostText();
	text.replace(QLatin1Char('\t'), QString(m_tabSize, QLatin1Char(' ')));
	const QStringList lines = text.split(QLatin1Char('\n'));
	const qreal lineHeight = fm.lineSpacing();
	const qreal baseline = r.top() + (r.height() - fm.height()) / 2.0 + fm.ascent();
	p.save();
	p.setFont(font());
	const QString rest = caret.block().text().mid(caret.positionInBlock());
	qreal x = r.left();
	const QColor lineBg = m_opt.lineHighlight != QLatin1String("none") && m_opt.lineHighlight != QLatin1String("gutter")
		? t.color("editorLineHighlight") : t.color("editorBackground");
	if (!rest.isEmpty()) {
		// Mid-line: the ghost goes before the rest of the line, which moves right.
		const qreal restWidth = fm.horizontalAdvance(rest);
		p.fillRect(QRectF(x, r.top(), restWidth + 2, r.height()), t.color("editorBackground"));
		if (lineBg != t.color("editorBackground")) {
			p.fillRect(QRectF(x, r.top(), restWidth + 2, r.height()), lineBg);
		}
	}
	p.setPen(ghost);
	p.drawText(QPointF(x, baseline), lines.first());
	x += fm.horizontalAdvance(lines.first());
	if (!rest.isEmpty()) {
		p.setPen(t.color("editorText"));
		p.drawText(QPointF(x, baseline), rest);
	}
	if (lines.size() > 1) {
		// Following lines: drawn over the lines below, on the editor background.
		const qreal left = blockBoundingGeometry(caret.block()).translated(contentOffset()).left() + document()->documentMargin();
		const int maxLines = qMax(1, Settings::intValue("editor.inlineSuggest.maxLines"));
		const int extra = qMin(int(lines.size()) - 1, maxLines - 1);
		qreal widest = 0;
		for (int i = 1; i <= extra; ++i) {
			widest = qMax(widest, fm.horizontalAdvance(lines.at(i)));
		}
		const QRectF box(left - 2, r.bottom() + 1, qMax<qreal>(widest + 12, viewport()->width() - left), extra * lineHeight + 2);
		p.fillRect(box, t.color("editorBackground"));
		QColor edge = t.color("accent");
		edge.setAlpha(90);
		p.fillRect(QRectF(left - 4, box.top(), 2, box.height()), edge);
		p.setPen(ghost);
		for (int i = 1; i <= extra; ++i) {
			p.drawText(QPointF(left, baseline + i * lineHeight), lines.at(i));
		}
		if (extra < lines.size() - 1) {
			p.drawText(QPointF(left, baseline + (extra + 1) * lineHeight), QStringLiteral("…"));
		}
	}
	if (m_ghost.alternatives.size() > 1) {
		QFont small = font();
		small.setPointSizeF(qMax(6.0, small.pointSizeF() * 0.8));
		p.setFont(small);
		p.setPen(t.color("textMuted"));
		p.drawText(QPointF(x + fm.horizontalAdvance(rest) + 12, baseline), QStringLiteral("%1/%2").arg(m_ghost.index + 1).arg(m_ghost.alternatives.size()));
	}
	p.restore();
}
