// Snippet sessions (Tab / Shift+Tab between placeholders, mirrors, choices)
// and Tab completion. Part of CodeEditor.
#include "editor/CodeEditor.h"

#include "core/Settings.h"
#include "editor/Snippets.h"
#include "theme/ThemeManager.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QClipboard>
#include <QCompleter>
#include <QDir>
#include <QMap>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextBlock>

#include <algorithm>
#include <climits>

namespace {

bool isWordCharacter(QChar c)
{
	return c.isLetterOrNumber() || c == QLatin1Char('_');
}

} // namespace

QString CodeEditor::snippetVariable(const QString &name) const
{
	const QTextCursor c = textCursor();
	const QFileInfo fi(m_filePath);
	if (name == QLatin1String("TM_SELECTED_TEXT") || name == QLatin1String("SELECTION")) {
		return m_snippetSelection;
	}
	if (name == QLatin1String("TM_CURRENT_LINE")) {
		return c.block().text();
	}
	if (name == QLatin1String("TM_CURRENT_WORD")) {
		return wordUnderCursor();
	}
	if (name == QLatin1String("TM_LINE_INDEX")) {
		return QString::number(c.blockNumber());
	}
	if (name == QLatin1String("TM_LINE_NUMBER")) {
		return QString::number(c.blockNumber() + 1);
	}
	if (name == QLatin1String("TM_FILENAME")) {
		return m_filePath.isEmpty() ? QStringLiteral("Untitled") : fi.fileName();
	}
	if (name == QLatin1String("TM_FILENAME_BASE")) {
		return m_filePath.isEmpty() ? QStringLiteral("Untitled") : fi.completeBaseName();
	}
	if (name == QLatin1String("TM_DIRECTORY")) {
		return m_filePath.isEmpty() ? QString(QLatin1String("")) : QDir::toNativeSeparators(fi.absolutePath());
	}
	if (name == QLatin1String("TM_FILEPATH")) {
		return QDir::toNativeSeparators(m_filePath);
	}
	if (name == QLatin1String("RELATIVE_FILEPATH")) {
		const QString root = Snippets::standardVariable(QStringLiteral("WORKSPACE_FOLDER"));
		return root.isEmpty() ? QDir::toNativeSeparators(m_filePath) : QDir::toNativeSeparators(QDir(root).relativeFilePath(m_filePath));
	}
	if (name == QLatin1String("CLIPBOARD")) {
		return QApplication::clipboard()->text();
	}
	if (name == QLatin1String("LINE_COMMENT")) {
		return m_lang->lineComments.value(0, QStringLiteral("//"));
	}
	if (name == QLatin1String("BLOCK_COMMENT_START")) {
		return m_lang->blockCommentStart.isEmpty() ? QStringLiteral("/*") : m_lang->blockCommentStart;
	}
	if (name == QLatin1String("BLOCK_COMMENT_END")) {
		return m_lang->blockCommentEnd.isEmpty() ? QStringLiteral("*/") : m_lang->blockCommentEnd;
	}
	return QString();
}

void CodeEditor::insertSnippet(const QString &body, int prefixLength)
{
	// A suggestion request from before the snippet must not open over its placeholders.
	m_suggestTimer.stop();
	++m_completionRequest;
	dismissSuggest();
	endSnippet();
	QTextCursor c = textCursor();
	m_snippetSelection = c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
	const QString indent = lineIndent(c.block());
	QString normalized = body;
	normalized.replace(QLatin1Char('\t'), indentUnit());
	const ExpandedSnippet snippet = Snippets::expand(normalized, indent, [this](const QString &name) { return snippetVariable(name); });

	c.beginEditBlock();
	if (!c.hasSelection() && prefixLength > 0) {
		c.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, prefixLength);
	}
	const int start = c.selectionStart();
	c.insertText(snippet.text);
	c.endEditBlock();
	m_snippetSelection.clear();

	// Group the stops by index: 1, 2, ... then 0.
	QMap<int, SnippetStop> byIndex;
	for (const SnippetTabstop &s : snippet.stops) {
		SnippetStop &stop = byIndex[s.index];
		stop.index = s.index;
		stop.ranges << SnippetRange { start + s.start, start + s.start + s.length };
		if (stop.choices.isEmpty()) {
			stop.choices = s.choices;
		}
	}
	for (auto it = byIndex.constBegin(); it != byIndex.constEnd(); ++it) {
		if (it.key() != 0) {
			m_snippetStops << it.value();
		}
	}
	m_snippetStops << byIndex.value(0);
	m_snippetEnd = start + int(snippet.text.size());
	m_snippetStart = start;
	connect(document(), &QTextDocument::contentsChange, this, &CodeEditor::snippetContentsChanged, Qt::UniqueConnection);

	if (m_snippetStops.size() == 1) {
		// Only the final position: place the caret and finish.
		const SnippetRange r = m_snippetStops.first().ranges.first();
		endSnippet();
		QTextCursor caret = textCursor();
		caret.setPosition(r.start);
		caret.setPosition(r.end, QTextCursor::KeepAnchor);
		setTextCursor(caret);
		return;
	}
	m_snippetActive = 0;
	selectSnippetStop();
}

void CodeEditor::selectSnippetStop()
{
	if (m_snippetActive < 0 || m_snippetActive >= m_snippetStops.size()) {
		endSnippet();
		return;
	}
	const SnippetStop &stop = m_snippetStops.at(m_snippetActive);
	clearExtraCursors();
	const SnippetRange first = stop.ranges.first();
	QTextCursor c = textCursor();
	c.setPosition(first.start);
	c.setPosition(first.end, QTextCursor::KeepAnchor);
	// Mirrors are edited together through extra cursors.
	for (int i = 1; i < stop.ranges.size(); ++i) {
		QTextCursor mirror(document());
		mirror.setPosition(stop.ranges.at(i).start);
		mirror.setPosition(stop.ranges.at(i).end, QTextCursor::KeepAnchor);
		m_extraCursors << mirror;
	}
	const bool final = stop.index == 0;
	if (final) {
		endSnippet();
	}
	setTextCursor(c);
	updateExtraSelections();
	viewport()->update();
	if (!final && stop.choices.size() > 1) {
		QList<LspCompletionItem> items;
		for (const QString &choice : stop.choices) {
			LspCompletionItem item;
			item.label = item.insertText = item.filterText = choice;
			item.kind = 12; // value
			items << item;
		}
		m_snippetChoice = true;
		showCompletions(items, QString(), true);
	}
}

bool CodeEditor::snippetJump(int direction)
{
	if (m_snippetStops.isEmpty() || m_snippetActive < 0) {
		return false;
	}
	// Only while the caret is inside the snippet.
	const int pos = textCursor().position();
	if (pos < m_snippetStart || pos > m_snippetEnd) {
		endSnippet();
		return false;
	}
	const int next = m_snippetActive + direction;
	if (next < 0) {
		return true; // already at the first placeholder
	}
	m_snippetActive = next;
	m_snippetChoice = false;
	selectSnippetStop();
	return true;
}

void CodeEditor::endSnippet()
{
	if (m_snippetStops.isEmpty() && m_snippetActive < 0) {
		return;
	}
	m_snippetStops.clear();
	m_snippetActive = -1;
	m_snippetChoice = false;
	disconnect(document(), &QTextDocument::contentsChange, this, &CodeEditor::snippetContentsChanged);
	updateExtraSelections();
}

bool CodeEditor::inSnippet() const
{
	return m_snippetActive >= 0 && !m_snippetStops.isEmpty();
}

void CodeEditor::snippetContentsChanged(int from, int removed, int added)
{
	if (m_snippetStops.isEmpty() || removed == added) {
		return; // format-only changes (highlighting) are reported with removed == added
	}
	const int delta = added - removed;
	const int changeEnd = from + removed;
	auto adjust = [&](SnippetRange &r, bool active) -> bool {
		// Before the range. Typing at the start of the placeholder being edited counts as inside.
		if (changeEnd < r.start || (changeEnd == r.start && !(active && from == r.start))) {
			r.start += delta;
			r.end += delta;
			return true;
		}
		if (from >= r.start && changeEnd <= r.end) {
			if (!active && removed == 0 && from == r.end) {
				return true; // typed right after another placeholder
			}
			r.end += delta;
			return true;
		}
		return from >= r.end; // after the range; otherwise it overlaps a boundary
	};
	for (int i = 0; i < m_snippetStops.size(); ++i) {
		SnippetStop &stop = m_snippetStops[i];
		for (int j = stop.ranges.size() - 1; j >= 0; --j) {
			if (!adjust(stop.ranges[j], i == m_snippetActive)) {
				stop.ranges.removeAt(j);
			}
		}
	}
	// Nested placeholders that were typed over disappear.
	for (int i = m_snippetStops.size() - 1; i >= 0; --i) {
		if (m_snippetStops.at(i).ranges.isEmpty()) {
			if (i == m_snippetActive) {
				endSnippet();
				return;
			}
			m_snippetStops.removeAt(i);
			if (i < m_snippetActive) {
				--m_snippetActive;
			}
		}
	}
	if (changeEnd <= m_snippetStart && from < m_snippetStart) {
		m_snippetStart += delta;
	}
	if (from <= m_snippetEnd) {
		m_snippetEnd = qMax(m_snippetStart, m_snippetEnd + delta);
	}
}

void CodeEditor::appendSnippetSelections(QList<QTextEdit::ExtraSelection> &selections) const
{
	if (!inSnippet() || !Settings::boolValue("editor.snippets.highlightPlaceholders")) {
		return;
	}
	const Theme &t = RYTE_THEME.theme();
	QColor fill = t.color("accent");
	fill.setAlpha(28);
	QColor active = t.color("accent");
	active.setAlpha(55);
	for (int i = 0; i < m_snippetStops.size(); ++i) {
		const SnippetStop &stop = m_snippetStops.at(i);
		if (stop.index == 0) {
			continue;
		}
		for (const SnippetRange &r : stop.ranges) {
			QTextEdit::ExtraSelection sel;
			sel.cursor = QTextCursor(document());
			sel.cursor.setPosition(r.start);
			sel.cursor.setPosition(qMax(r.end, r.start), QTextCursor::KeepAnchor);
			if (r.end == r.start) {
				continue;
			}
			sel.format.setBackground(i == m_snippetActive ? active : fill);
			selections << sel;
		}
	}
}

// Tab with no suggestion list open: insert the best match for the word before
// the caret (editor.tabCompletion, like VS Code).
bool CodeEditor::tabComplete()
{
	// With autocomplete off, Tab still expands snippet prefixes but completes no words.
	const QString mode = Settings::boolValue("editor.autocomplete.enabled") ? Settings::stringValue("editor.tabCompletion") : QStringLiteral("onlySnippets");
	if (mode == QLatin1String("off") || textCursor().hasSelection()) {
		return false;
	}
	const QString prefix = wordPrefix();
	if (prefix.isEmpty()) {
		return false;
	}
	// Characters right after the caret that belong to the word mean we are mid-word.
	const QTextCursor c = textCursor();
	const QString line = c.block().text();
	if (c.positionInBlock() < line.size() && isWordCharacter(line.at(c.positionInBlock()))) {
		return false;
	}
	// Snippets: an exact prefix expands right away.
	const QList<Snippet> snippets = m_opt.snippets ? Snippets::forLanguage(m_lang->id) : QList<Snippet>();
	const Snippet *best = nullptr;
	int matches = 0;
	for (const Snippet &s : snippets) {
		if (s.prefix == prefix) {
			insertSnippet(s.body, int(prefix.size()));
			return true;
		}
		if (s.prefix.startsWith(prefix)) {
			++matches;
			if (!best || s.prefix.size() < best->prefix.size()) {
				best = &s;
			}
		}
	}
	// A snippet whose prefix the word starts is used only when nothing else matches.
	const auto partialSnippet = [&] {
		if (best && matches == 1) {
			insertSnippet(best->body, int(prefix.size()));
			return true;
		}
		return false;
	};
	if (mode == QLatin1String("onlySnippets") || prefix.size() < 2) {
		return partialSnippet();
	}
	// Words: the last language server suggestions, keywords and words in the document, nearest first.
	QString word = engineTabCompletion(prefix);
	for (const QString &candidate : std::as_const(m_lastCompletionLabels)) {
		if (!word.isEmpty()) {
			break;
		}
		if (candidate.size() > prefix.size() && candidate.startsWith(prefix)) {
			word = candidate;
			break;
		}
	}
	if (word.isEmpty()) {
		static const QRegularExpression wordRe(QStringLiteral("[\\p{L}_][\\p{L}\\p{N}_]*"));
		const QString text = toPlainText();
		const int caret = c.position();
		int bestDistance = INT_MAX;
		auto it = wordRe.globalMatch(text);
		while (it.hasNext()) {
			const QRegularExpressionMatch m = it.next();
			const QString w = m.captured();
			if (w.size() <= prefix.size() || !w.startsWith(prefix) || (m.capturedStart() <= caret && caret <= m.capturedEnd())) {
				continue;
			}
			const int distance = qAbs(int(m.capturedStart()) - caret);
			if (distance < bestDistance) {
				bestDistance = distance;
				word = w;
			}
		}
	}
	if (word.isEmpty()) {
		for (const QString &k : Languages::keywords(*m_lang)) {
			if (k.size() > prefix.size() && k.startsWith(prefix) && (word.isEmpty() || k.size() < word.size())) {
				word = k;
			}
		}
	}
	if (word.isEmpty()) {
		return partialSnippet();
	}
	QTextCursor edit = textCursor();
	edit.insertText(word.mid(prefix.size()));
	setTextCursor(edit);
	return true;
}
