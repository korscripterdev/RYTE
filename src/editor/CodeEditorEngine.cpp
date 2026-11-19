// The offline completion engine in the editor: its candidates join the suggestion list and the
// ghost text, Tab uses its best name, and hovers without a language server show its declarations.
// The engine runs on worker threads; answers for an older caret or document version are dropped.
#include "editor/CodeEditor.h"
#include "editor/CompletionBridge.h"

#include "core/Settings.h"

#include <QJsonObject>
#include <QRegularExpression>
#include <QTextBlock>

namespace {

int lspKind(Completion::SymbolKind kind)
{
	using K = Completion::SymbolKind;
	switch (kind) {
	case K::Variable:
	case K::Parameter:
		return 6;
	case K::Field:
		return 5;
	case K::Property:
		return 10;
	case K::Function:
		return 3;
	case K::Method:
		return 2;
	case K::Constructor:
		return 4;
	case K::Class:
		return 7;
	case K::Struct:
		return 22;
	case K::Enum:
		return 13;
	case K::EnumMember:
		return 20;
	case K::Interface:
		return 8;
	case K::Namespace:
	case K::Module:
		return 9;
	case K::Constant:
		return 21;
	case K::Keyword:
		return 14;
	case K::TypeAlias:
		return 25;
	case K::Macro:
		return 3;
	default:
		return 1;
	}
}

} // namespace

bool CodeEditor::engineActive() const
{
	return m_lang && CompletionBridge::enabledFor(m_lang->id) && !isReadOnly();
}

Completion::Request CodeEditor::engineRequest(Completion::Mode mode, bool explicitRequest) const
{
	Completion::Request r;
	r.languageId = m_lang->id;
	r.filePath = m_filePath.isEmpty() ? QStringLiteral("untitled:%1").arg(quintptr(document()), 0, 16) : m_filePath;
	r.text = toPlainText();
	r.position = textCursor().position();
	r.version = document()->revision();
	r.mode = mode;
	r.explicitRequest = explicitRequest;
	r.maxLines = qMax(1, Settings::intValue("editor.inlineSuggest.maxLines"));
	r.indentUnit = indentUnit();
	r.projectRoot = CompletionBridge::service().projectRoot();
	return r;
}

void CodeEditor::openSuggestWithEngine(const QList<SuggestWidget::Entry> &entries, bool explicitRequest, bool serverItems, int requestId)
{
	m_engineOpening = true;
	openSuggest(entries, explicitRequest, serverItems);
	m_engineOpening = false;
	m_engineList = EngineList();
	m_suggestNavigated = false;
	if (!engineActive() || !CompletionBridge::listEnabled() || m_pathMode || m_snippetChoice || isComposing() || !m_extraCursors.isEmpty()) {
		return;
	}
	m_engineList.requestId = requestId;
	m_engineList.base = entries;
	m_engineList.explicitRequest = explicitRequest;
	m_engineList.serverItems = serverItems;
	m_engineList.request = engineRequest(Completion::Mode::List, explicitRequest);
	m_engineList.ticket = CompletionBridge::service().request(m_engineList.request);
}

void CodeEditor::requestEngineInline(bool explicitRequest, int serial, int position)
{
	m_engineInline = EngineInline();
	if (!engineActive() || !CompletionBridge::inlineEnabled() || isComposing() || !m_extraCursors.isEmpty() || textCursor().hasSelection()) {
		return;
	}
	m_engineInline.serial = serial;
	m_engineInline.position = position;
	m_engineInline.request = engineRequest(Completion::Mode::Inline, explicitRequest);
	m_engineInline.ticket = CompletionBridge::service().request(m_engineInline.request);
}

void CodeEditor::engineResult(int ticket, const Completion::Result &result)
{
	if (ticket == m_engineList.ticket && ticket >= 0) {
		engineListResult(result);
	} else if (ticket == m_engineInline.ticket && ticket >= 0) {
		engineInlineResult(result);
	}
}

void CodeEditor::engineListResult(const Completion::Result &result)
{
	// Stale: the user typed on (a new request replaced this one) or moved away.
	if (m_engineList.requestId != m_completionRequest || result.version != document()->revision() || textCursor().position() != result.position
		|| isComposing()) {
		return;
	}
	// The user is choosing in the list already: don't reorder it under them.
	if (isSuggestOpen() && m_suggestNavigated) {
		return;
	}
	QSet<QString> serverLabels;
	for (const SuggestWidget::Entry &e : std::as_const(m_engineList.base)) {
		if (e.source == QLatin1String("lsp") || e.source == QLatin1String("extension")) {
			serverLabels.insert(e.item.label);
		}
	}
	m_engineCandidates.clear();
	QList<SuggestWidget::Entry> engineEntries;
	QSet<QString> engineLabels;
	const int count = int(result.candidates.size());
	for (int i = 0; i < count; ++i) {
		const Completion::Candidate &c = result.candidates.at(i);
		if (serverLabels.contains(c.label) || engineLabels.contains(c.label)) {
			continue; // the language server's item is better informed
		}
		SuggestWidget::Entry e;
		e.source = QStringLiteral("engine");
		e.item.label = c.label;
		// Generated code is found by its keyword ("for", "switch", "getName"), not by the names in it.
		e.item.filterText = c.origin == Completion::Origin::Synthesis ? c.label.section(QRegularExpression(QStringLiteral("[\\s(]")), 0, 0) : c.label;
		e.item.insertText = c.insertText;
		e.item.detail = c.detail;
		e.item.documentation = c.documentation;
		e.item.kind = c.origin == Completion::Origin::Synthesis ? 15 : lspKind(c.kind);
		e.item.raw = QJsonObject { { QStringLiteral("engineIndex"), int(m_engineCandidates.size()) } };
		// Ties of the fuzzy filter go to the engine's order (0..8 points).
		e.boost = qBound(0, int(8.0 * (count - i) / qMax(1, count)), 8);
		engineLabels.insert(c.label);
		m_engineCandidates << c;
		engineEntries << e;
	}
	if (engineEntries.isEmpty()) {
		return;
	}
	// After "x." / "x->" / "X::" only members make sense: snippets and keywords go.
	const QTextCursor caret = textCursor();
	const QString beforeWord = caret.block().text().left(qMax(0, m_suggestStart - caret.block().position()));
	const bool memberAccess = beforeWord.endsWith(QLatin1Char('.')) || beforeWord.endsWith(QLatin1String("->")) || beforeWord.endsWith(QLatin1String("::"));
	QList<SuggestWidget::Entry> merged;
	for (const SuggestWidget::Entry &e : std::as_const(m_engineList.base)) {
		if ((e.source == QLatin1String("word") || e.source == QLatin1String("keyword")) && engineLabels.contains(e.item.label)) {
			continue; // the engine's entry has the kind, the type and the documentation
		}
		if (memberAccess && (e.source == QLatin1String("snippet") || e.source == QLatin1String("keyword"))) {
			continue;
		}
		merged << e;
	}
	merged += engineEntries;
	const int ticket = m_engineList.ticket;
	m_engineOpening = true;
	openSuggest(merged, m_engineList.explicitRequest, true);
	m_engineOpening = false;
	m_engineList.ticket = result.partial ? ticket : -1; // the final answer may still refine a partial one
	for (const Completion::Candidate &c : std::as_const(m_engineCandidates)) {
		CompletionBridge::service().shown(c);
	}
}

void CodeEditor::engineInlineResult(const Completion::Result &result)
{
	if (m_engineInline.serial != m_inlineSerial || textCursor().position() != m_engineInline.position || result.version != document()->revision()
		|| isComposing() || (isSuggestOpen() && Settings::boolValue("editor.suggest.preview")) || textCursor().hasSelection()) {
		return;
	}
	const QTextCursor caret = textCursor();
	const QString before = caret.block().text().left(caret.positionInBlock());
	QStringList proposals;
	for (const Completion::Candidate &c : result.candidates) {
		// Ghost text only extends what is typed; replacements stay in the list.
		if (c.replaceBefore > before.size() || !c.insertText.startsWith(before.right(c.replaceBefore))) {
			continue;
		}
		const QString text = c.insertText.mid(c.replaceBefore);
		if (text.isEmpty() || proposals.contains(text)) {
			continue;
		}
		proposals << text;
		m_ghostEngine.insert(text, c);
	}
	if (proposals.isEmpty()) {
		return;
	}
	QStringList all = proposals;
	if (m_ghost.position == m_engineInline.position && !m_ghost.preview) {
		for (const QString &t : std::as_const(m_ghost.alternatives)) {
			if (!all.contains(t)) {
				all << t;
			}
		}
	}
	const QHash<QString, Completion::Candidate> keep = m_ghostEngine;
	setGhost(m_engineInline.position, all, false);
	m_ghostEngine = keep;
	CompletionBridge::service().shown(m_ghostEngine.value(proposals.first()));
	if (!result.partial) {
		m_engineInline.ticket = -1;
	}
}

bool CodeEditor::acceptEngineEntry(const SuggestWidget::Entry &entry, int start, int end)
{
	const int index = entry.item.raw.value(QStringLiteral("engineIndex")).toInt(-1);
	if (index < 0 || index >= m_engineCandidates.size()) {
		return false;
	}
	const Completion::Candidate c = m_engineCandidates.at(index);
	// The candidate may replace more than the word (e.g. "Class::name" for a method definition).
	const int caretPos = textCursor().position();
	start = qMin(start, qMax(0, caretPos - c.replaceBefore));
	QTextCursor range(document());
	range.setPosition(start);
	range.setPosition(end, QTextCursor::KeepAnchor);
	range.beginEditBlock(); // one undo step
	range.insertText(c.insertText);
	range.endEditBlock();
	if (c.caretOffset >= 0 && c.caretOffset <= c.insertText.size()) {
		range.setPosition(start + c.caretOffset);
	}
	setTextCursor(range);
	CompletionBridge::service().accepted(m_engineList.request, c);
	return true;
}

void CodeEditor::engineGhostAccepted(const QString &text, int insertedAt)
{
	const auto it = m_ghostEngine.constFind(text);
	if (it == m_ghostEngine.cend()) {
		return;
	}
	const Completion::Candidate c = *it;
	if (c.caretOffset >= 0 && c.caretOffset <= c.insertText.size()) {
		// insertText starts replaceBefore characters before where the ghost was inserted.
		QTextCursor caret = textCursor();
		caret.setPosition(qBound(0, insertedAt - c.replaceBefore + c.caretOffset, document()->characterCount() - 1));
		setTextCursor(caret);
	}
	CompletionBridge::service().accepted(m_engineInline.request, c);
}

void CodeEditor::engineGhostDismissed()
{
	if (!ghostVisible()) {
		return;
	}
	const auto it = m_ghostEngine.constFind(ghostText());
	if (it != m_ghostEngine.cend()) {
		CompletionBridge::service().rejected(m_engineInline.request, *it);
	}
}

QString CodeEditor::engineTabCompletion(const QString &prefix)
{
	if (!engineActive() || !Settings::boolValue("completion.engine.tab") || (m_lsp && m_lsp->isReady()) || isComposing() || !m_extraCursors.isEmpty()) {
		return QString();
	}
	Completion::Request r = engineRequest(Completion::Mode::List, true);
	r.budgetMs = 150; // Tab must answer at once
	const Completion::Result result = CompletionBridge::service().completeNow(r);
	for (const Completion::Candidate &c : result.candidates) {
		if (c.label.size() > prefix.size() && c.label.startsWith(prefix) && c.insertText == c.label && !c.isMultiLine()) {
			CompletionBridge::service().accepted(r, c);
			return c.label;
		}
	}
	return QString();
}

void CodeEditor::localHoverInfo(const QTextCursor &at, QString *signature, QString *documentation) const
{
	if (!engineActive() || !Settings::boolValue("editor.hover.engine")) {
		return;
	}
	Completion::Request r = engineRequest(Completion::Mode::List, false);
	r.position = at.position();
	const auto d = CompletionBridge::service().describe(r);
	if (!d) {
		return;
	}
	const Completion::Symbol &s = d->symbol;
	QString sig = s.signature.isEmpty() ? s.name : s.signature;
	const QString type = d->resolvedType.startsWith(QLatin1Char('@')) ? QString() : d->resolvedType;
	if (!type.isEmpty() && !sig.contains(type) && !Completion::isCallable(s.kind)) {
		// The inferred type of "auto x = …" / "x = …".
		sig = Completion::rulesFor(m_lang->id).typeBeforeName ? type + QLatin1Char(' ') + s.name : s.name + QStringLiteral(": ") + type;
	}
	if (!s.container.isEmpty() && !sig.contains(s.container)) {
		sig = QStringLiteral("(%1) ").arg(s.container) + sig;
	}
	*signature = sig;
	*documentation = s.doc;
}
