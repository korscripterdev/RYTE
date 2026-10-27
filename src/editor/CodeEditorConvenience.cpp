// Small things that make typing smoother: faded auto-closed brackets, blank-line
// whitespace cleanup, Ctrl+; and trailing commas, undo grouping and history, strings
// and comments that continue on Enter, typo correction, reindenting, copying with
// colors or without indentation, and smarter pasting (Markdown tables, links and web
// pages, copied files as paths, JSON as types, a paste options button).
#include "editor/CodeEditor.h"

#include "core/Settings.h"
#include "editor/JsonToCode.h"
#include "editor/MarkdownAssets.h"
#include "theme/ThemeManager.h"

#include <QAction>
#include <QApplication>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QImage>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QToolButton>
#include <QUrl>

#include <memory>

namespace {

const QLatin1String kRyteCodeMime("application/x-ryte-code");

bool isMarkdown(const CodeEditor *editor)
{
	return editor->language().id == QLatin1String("markdown");
}

QStringList localImages(const QMimeData *source)
{
	QStringList images;
	if (!source->hasUrls()) {
		return images;
	}
	for (const QUrl &url : source->urls()) {
		const QString path = url.toLocalFile();
		if (path.isEmpty() || !MarkdownAssets::isImage(path)) {
			return {};
		}
		images << path;
	}
	return images;
}

QStringList localFiles(const QMimeData *source)
{
	QStringList files;
	if (!source->hasUrls()) {
		return files;
	}
	for (const QUrl &url : source->urls()) {
		if (!url.isLocalFile() || !QFileInfo::exists(url.toLocalFile())) {
			return {};
		}
		files << url.toLocalFile();
	}
	return files;
}

int indentWidth(const QString &line, int tabSize)
{
	int width = 0;
	for (const QChar c : line) {
		if (c == QLatin1Char(' ')) {
			++width;
		} else if (c == QLatin1Char('\t')) {
			width += tabSize - width % tabSize;
		} else {
			break;
		}
	}
	return width;
}

QString stripIndent(const QString &line, int width, int tabSize)
{
	int col = 0;
	int i = 0;
	while (i < line.size() && col < width && (line[i] == QLatin1Char(' ') || line[i] == QLatin1Char('\t'))) {
		col += line[i] == QLatin1Char('\t') ? tabSize - col % tabSize : 1;
		++i;
	}
	return line.mid(i);
}

// The smallest indentation of the non-blank lines.
int commonIndent(const QStringList &lines, int tabSize)
{
	int common = INT_MAX;
	for (const QString &l : lines) {
		if (!l.trimmed().isEmpty()) {
			common = qMin(common, indentWidth(l, tabSize));
		}
	}
	return common == INT_MAX ? 0 : common;
}

// Spreadsheet cells (tab-separated, two rows or more) as a Markdown table.
QString markdownTable(const QString &text)
{
	QStringList rows = text.split(QLatin1Char('\n'));
	while (!rows.isEmpty() && rows.last().trimmed().isEmpty()) {
		rows.removeLast();
	}
	if (rows.size() < 2) {
		return {};
	}
	QList<QStringList> cells;
	qsizetype columns = -1;
	for (QString row : std::as_const(rows)) {
		row.remove(QLatin1Char('\r'));
		const QStringList c = row.split(QLatin1Char('\t'));
		if (c.size() < 2 || (columns >= 0 && c.size() != columns)) {
			return {};
		}
		columns = c.size();
		cells << c;
	}
	const auto line = [](const QStringList &c) {
		QStringList escaped;
		for (const QString &cell : c) {
			escaped << QString(cell).replace(QLatin1Char('|'), QLatin1String("\\|")).trimmed();
		}
		return QStringLiteral("| %1 |").arg(escaped.join(QStringLiteral(" | ")));
	};
	QStringList out { line(cells.first()) };
	out << QStringLiteral("|%1").arg(QString(QStringLiteral(" --- |")).repeated(columns));
	for (int i = 1; i < cells.size(); ++i) {
		out << line(cells.at(i));
	}
	return out.join(QLatin1Char('\n'));
}

// Formatted text copied from a web page or a document (not code from an editor).
bool isRichHtml(const QMimeData *source)
{
	if (!source->hasHtml() || source->hasFormat(kRyteCodeMime)) {
		return false;
	}
	static const QRegularExpression structure(QStringLiteral("<(p|h[1-6]|ul|ol|li|a\\s|strong|b>|em>|i>|table|blockquote|br)"),
		QRegularExpression::CaseInsensitiveOption);
	const QString html = source->html();
	// Code copied from other editors (VS Code, IDEs) is a <pre> or one styled <div> per line.
	if (html.contains(QLatin1String("<pre"), Qt::CaseInsensitive) || html.contains(QLatin1String("white-space: pre"), Qt::CaseInsensitive)) {
		return false;
	}
	return structure.match(html).hasMatch();
}

QString stringLiteral(const QString &text, const QString &language)
{
	QString escaped = text;
	escaped.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char('"'), QLatin1String("\\\""));
	escaped.replace(QLatin1Char('\t'), QLatin1String("\\t")).replace(QLatin1Char('\r'), QString()).replace(QLatin1Char('\n'), QLatin1String("\\n"));
	Q_UNUSED(language);
	return QLatin1Char('"') + escaped + QLatin1Char('"');
}

const QHash<QString, QString> &defaultCorrections()
{
	static const QHash<QString, QString> words = [] {
		QHash<QString, QString> w;
		const char *pairs[][2] = {
			{ "teh", "the" }, { "adn", "and" }, { "fucntion", "function" }, { "funtion", "function" }, { "fuction", "function" },
			{ "retrun", "return" }, { "reutrn", "return" }, { "retunr", "return" }, { "lenght", "length" }, { "widht", "width" },
			{ "heigth", "height" }, { "recieve", "receive" }, { "seperate", "separate" }, { "occured", "occurred" }, { "untill", "until" },
			{ "wich", "which" }, { "ture", "true" }, { "flase", "false" }, { "pritn", "print" }, { "improt", "import" },
			{ "inculde", "include" }, { "cosnt", "const" }, { "calss", "class" }, { "pubilc", "public" }, { "viod", "void" },
			{ "stirng", "string" }, { "nubmer", "number" }, { "defualt", "default" }, { "reponse", "response" }, { "requset", "request" },
			{ "udpate", "update" }, { "delte", "delete" }, { "slef", "self" }, { "whiel", "while" }, { "esle", "else" },
			{ "ehco", "echo" }, { "conosle", "console" }, { "consloe", "console" }, { "lable", "label" }, { "paramter", "parameter" },
			{ "arguement", "argument" }, { "enviroment", "environment" }, { "existance", "existence" }, { "begining", "beginning" },
		};
		for (const auto &p : pairs) {
			w.insert(QString::fromLatin1(p[0]), QString::fromLatin1(p[1]));
		}
		return w;
	}();
	return words;
}

} // namespace

void CodeEditor::setupConvenience()
{
	m_flashTimer.setSingleShot(true);
	m_flashTimer.setInterval(280);
	connect(&m_flashTimer, &QTimer::timeout, this, [this] {
		m_flash = QTextCursor();
		updateExtraSelections();
	});
	// Undo history: one entry per undo step with what changed and when.
	connect(document(), &QTextDocument::contentsChange, this, [this](int position, int removed, int added) {
		QTextCursor c(document());
		c.setPosition(qMin(position, document()->characterCount() - 1));
		m_lastChangeLine = c.blockNumber();
		m_lastEditEnd = QTextCursor(document());
		m_lastEditEnd.setPosition(qMin(position + added, document()->characterCount() - 1));
		if (added > 0) {
			c.setPosition(qMin(position + qMin(added, 60), document()->characterCount() - 1), QTextCursor::KeepAnchor);
			m_lastChangeText = c.selectedText().replace(QChar::ParagraphSeparator, QStringLiteral("⏎")).simplified();
		} else {
			m_lastChangeText = tr("deleted %n character(s)", nullptr, removed);
		}
	});
	connect(document(), &QTextDocument::undoCommandAdded, this, [this] {
		const int position = document()->availableUndoSteps();
		while (m_undoSteps.size() >= position && !m_undoSteps.isEmpty()) {
			m_undoSteps.removeLast();
		}
		m_undoSteps << UndoStep { QDateTime::currentMSecsSinceEpoch(), m_lastChangeLine, m_lastChangeText };
		while (m_undoSteps.size() > 500) {
			m_undoSteps.removeFirst();
		}
	});
	connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] {
		const int block = textCursor().blockNumber();
		if (m_lastCursorBlock >= 0 && m_lastCursorBlock != block) {
			const int left = m_lastCursorBlock;
			QTimer::singleShot(0, this, [this, left] { trimLeftWhitespaceLine(left); });
		}
		m_lastCursorBlock = block;
		// Faded closers only while you are on their line.
		m_autoClosed.removeIf([this](const QTextCursor &c) { return c.block() != textCursor().block() || c.selectedText().size() != 1; });
		if (m_pasteOptions && !m_replacingPaste
			&& (textCursor().position() < m_pasteRange.selectionStart() || textCursor().position() > m_pasteRange.selectionEnd())) {
			hidePasteOptions();
		}
	});
	connect(this, &QPlainTextEdit::textChanged, this, [this] {
		if (m_pasteOptions && !m_replacingPaste && m_pasteOptions->property("ryteArmed").toBool()) {
			hidePasteOptions();
		}
	});
}

// ---------------------------------------------------------------------------
// Typing
// ---------------------------------------------------------------------------

void CodeEditor::rememberAutoClosed(int closerPosition)
{
	if (!Settings::boolValue("editor.fadeAutoClosed")) {
		return;
	}
	QTextCursor c(document());
	c.setPosition(closerPosition);
	c.setPosition(closerPosition + 1, QTextCursor::KeepAnchor);
	m_autoClosed << c;
}

void CodeEditor::addConvenienceSelections(QList<QTextEdit::ExtraSelection> &selections)
{
	const Theme &t = RYTE_THEME.theme();
	for (const QTextCursor &c : std::as_const(m_autoClosed)) {
		if (c.selectedText().size() == 1 && c.block() == textCursor().block()) {
			QTextEdit::ExtraSelection faded;
			QColor color = t.color("editorText");
			color.setAlphaF(0.38);
			faded.format.setForeground(color);
			faded.cursor = c;
			selections << faded;
		}
	}
	if (!m_flash.isNull() && m_flash.hasSelection()) {
		QTextEdit::ExtraSelection flash;
		QColor color = t.color("accent");
		color.setAlpha(70);
		flash.format.setBackground(color);
		flash.cursor = m_flash;
		selections << flash;
	}
}

void CodeEditor::flashRange(int start, int end)
{
	if (!Settings::boolValue("editor.copyFlash")) {
		return;
	}
	m_flash = QTextCursor(document());
	m_flash.setPosition(start);
	m_flash.setPosition(end, QTextCursor::KeepAnchor);
	updateExtraSelections();
	m_flashTimer.start();
}

// Indentation the auto-indent left on a line you moved away from without typing.
void CodeEditor::trimLeftWhitespaceLine(int blockNumber)
{
	if (isReadOnly() || !m_extraCursors.isEmpty() || !Settings::boolValue("editor.trimAutoWhitespace")) {
		return;
	}
	const QTextBlock block = document()->findBlockByNumber(blockNumber);
	// Only the line you just made (Enter's indentation), never one that was in the file.
	if (!block.isValid() || block == textCursor().block() || block.text().isEmpty() || !block.text().trimmed().isEmpty()
		|| !document()->isModified() || m_lastEditEnd.isNull() || m_lastEditEnd.block() != block) {
		return;
	}
	QTextCursor c(block);
	c.joinPreviousEditBlock(); // undoing the edit that left it brings it back
	c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
	c.removeSelectedText();
	c.endEditBlock();
}

bool CodeEditor::breaksUndoGroup(const QKeyEvent *event)
{
	const QString mode = Settings::stringValue("editor.undoGrouping");
	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	const qint64 since = now - m_lastTypedAt;
	m_lastTypedAt = now;
	if (event->text().size() != 1 || mode == QLatin1String("auto") || mode.isEmpty()) {
		return false;
	}
	const QChar ch = event->text().at(0);
	if (mode == QLatin1String("word")) {
		return ch.isSpace() || (ch.isPunct() && ch != QLatin1Char('_'));
	}
	return mode == QLatin1String("pause") && since > 1000;
}

bool CodeEditor::applyAutoCorrect()
{
	if (!Settings::boolValue("editor.autoCorrect") || textCursor().hasSelection()) {
		return false;
	}
	QTextCursor c = textCursor();
	const QString text = c.block().text();
	const int end = c.positionInBlock();
	int start = end;
	while (start > 0 && text[start - 1].isLetter()) {
		--start;
	}
	if (end - start < 3 || (start > 0 && (text[start - 1].isDigit() || text[start - 1] == QLatin1Char('_')))) {
		return false;
	}
	const QString word = text.mid(start, end - start);
	QString fixed;
	for (const QString &entry : Settings::listValue("editor.autoCorrectWords")) {
		const QString from = entry.section(QLatin1Char('='), 0, 0).trimmed();
		if (from.compare(word, Qt::CaseInsensitive) == 0) {
			fixed = entry.section(QLatin1Char('='), 1).trimmed();
		}
	}
	if (fixed.isEmpty()) {
		fixed = defaultCorrections().value(word.toLower());
	}
	if (fixed.isEmpty() || fixed == word) {
		return false;
	}
	if (word.at(0).isUpper()) {
		fixed[0] = fixed.at(0).toUpper();
	}
	c.setPosition(c.block().position() + start);
	c.setPosition(c.block().position() + end, QTextCursor::KeepAnchor);
	c.beginEditBlock(); // its own undo step: Ctrl+Z brings the typed word back
	c.insertText(fixed);
	c.endEditBlock();
	return true;
}

// Enter inside a string splits it the way the language joins strings; inside a line
// comment the next line is a comment too.
bool CodeEditor::handleSmartNewline()
{
	QTextCursor c = textCursor();
	if (c.hasSelection() || !m_extraCursors.isEmpty()) {
		return false;
	}
	const QString text = c.block().text();
	const int col = c.positionInBlock();
	const QString indent = lineIndent(c.block());
	const QString id = m_lang->id;

	if (Settings::boolValue("editor.splitStrings")) {
		QChar quote;
		bool escaped = false;
		int quoteStart = -1;
		bool comment = false;
		for (int i = 0; i < col && !comment; ++i) {
			const QChar ch = text[i];
			if (!quote.isNull()) {
				if (escaped) {
					escaped = false;
				} else if (ch == QLatin1Char('\\')) {
					escaped = true;
				} else if (ch == quote) {
					quote = QChar();
				}
				continue;
			}
			if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
				quote = ch;
				quoteStart = i;
			}
			for (const QString &token : m_lang->lineComments) {
				if (!token.trimmed().isEmpty() && text.mid(i).startsWith(token.trimmed())) {
					comment = true;
				}
			}
		}
		const bool closesLater = !quote.isNull() && text.indexOf(quote, col) >= 0;
		const bool triple = quoteStart >= 0 && text.mid(quoteStart, 3) == QString(3, quote);
		if (!comment && closesLater && !triple && col > quoteStart + 1) {
			QString before;
			QString after = QString(quote);
			const QString next = QLatin1Char('\n') + indent + indentUnit();
			if (id == QLatin1String("c") || id == QLatin1String("cpp") || id == QLatin1String("objective-c")) {
				before = QString(quote);
			} else if (id == QLatin1String("python") || id == QLatin1String("ruby")) {
				before = QString(quote) + QStringLiteral(" \\");
			} else if (id == QLatin1String("php")) {
				before = QString(quote) + QStringLiteral(" .");
			} else if (id == QLatin1String("lua")) {
				before = QString(quote) + QStringLiteral(" ..");
			} else if (id == QLatin1String("rust")) {
				before = QStringLiteral("\\");
				after.clear();
			} else if (QStringList { QStringLiteral("javascript"), QStringLiteral("typescript"), QStringLiteral("javascriptreact"), QStringLiteral("typescriptreact"),
						   QStringLiteral("java"), QStringLiteral("csharp"), QStringLiteral("kotlin"), QStringLiteral("go"), QStringLiteral("dart"), QStringLiteral("swift") }
							   .contains(id)) {
				before = QString(quote) + QStringLiteral(" +");
			} else {
				before.clear();
				after.clear();
			}
			if (!before.isEmpty()) {
				c.beginEditBlock();
				c.insertText(before + next + after);
				c.endEditBlock();
				setTextCursor(c);
				return true;
			}
		}
	}

	if (Settings::boolValue("editor.continueComments") && col >= text.trimmed().size() + indent.size()) {
		const QString trimmed = text.trimmed();
		// Doc comments: "/**" or " * " lines continue with " * ".
		const bool docLine = trimmed.startsWith(QLatin1String("/**")) || trimmed == QLatin1String("*") || trimmed.startsWith(QLatin1String("* "));
		if (m_lang->blockCommentStart == QLatin1String("/*") && docLine && !trimmed.endsWith(QLatin1String("*/")) && !trimmed.endsWith(QLatin1Char(';'))) {
			const QString star = trimmed.startsWith(QLatin1String("/*")) ? QStringLiteral(" * ") : QStringLiteral("* ");
			c.beginEditBlock();
			c.insertText(QLatin1Char('\n') + indent + star);
			c.endEditBlock();
			setTextCursor(c);
			return true;
		}
		for (const QString &raw : m_lang->lineComments) {
			const QString token = raw.trimmed();
			if (token.isEmpty() || !trimmed.startsWith(token) || trimmed.startsWith(QLatin1String("#!"))) {
				continue;
			}
			c.beginEditBlock();
			if (trimmed == token) {
				// An empty comment line ends the comment.
				c.movePosition(QTextCursor::StartOfBlock);
				c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
				c.insertText(indent);
				c.insertText(QLatin1Char('\n') + indent);
			} else {
				c.insertText(QLatin1Char('\n') + indent + token + QLatin1Char(' '));
			}
			c.endEditBlock();
			setTextCursor(c);
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------
// Line commands
// ---------------------------------------------------------------------------

void CodeEditor::toggleLineEnding(QChar ch)
{
	if (isReadOnly()) {
		return;
	}
	QTextCursor c = textCursor();
	QTextBlock block = document()->findBlock(c.selectionStart());
	const QTextBlock last = document()->findBlock(c.selectionEnd());
	QTextCursor edit(document());
	edit.beginEditBlock();
	for (; block.isValid(); block = block.next()) {
		const QString text = block.text();
		int end = int(text.size());
		while (end > 0 && text[end - 1].isSpace()) {
			--end;
		}
		if (end > 0) {
			QTextCursor lc(block);
			if (text[end - 1] == ch) {
				lc.setPosition(block.position() + end - 1);
				lc.deleteChar();
			} else {
				lc.setPosition(block.position() + end);
				lc.insertText(QString(ch));
			}
		}
		if (block == last) {
			break;
		}
	}
	edit.endEditBlock();
}

void CodeEditor::toggleTrailingCommas()
{
	if (isReadOnly()) {
		return;
	}
	QTextCursor c = textCursor();
	QTextBlock block = document()->findBlock(c.selectionStart());
	const QTextBlock last = document()->findBlock(c.selectionEnd());
	// Item lines: not blank and not just a bracket.
	QList<QTextBlock> items;
	for (; block.isValid(); block = block.next()) {
		const QString t = block.text().trimmed();
		if (!t.isEmpty() && !QStringLiteral("{}[]()").contains(t) && !t.endsWith(QLatin1Char('{')) && !t.endsWith(QLatin1Char('['))
			&& !t.endsWith(QLatin1Char('('))) {
			items << block;
		}
		if (block == last) {
			break;
		}
	}
	if (items.isEmpty()) {
		return;
	}
	const bool json = m_lang->id == QLatin1String("json");
	const auto endOf = [](const QTextBlock &b) {
		const QString text = b.text();
		int end = int(text.size());
		while (end > 0 && text[end - 1].isSpace()) {
			--end;
		}
		return end;
	};
	const bool lastHasComma = items.last().text().trimmed().endsWith(QLatin1Char(','));
	QTextCursor edit(document());
	edit.beginEditBlock();
	// Every item but the last ends with a comma; the last one is toggled (never in JSON).
	for (int i = int(items.size()) - 1; i >= 0; --i) {
		const QTextBlock b = items.at(i);
		const int end = endOf(b);
		const bool has = b.text().left(end).endsWith(QLatin1Char(','));
		const bool want = i < items.size() - 1 ? true : (!json && !lastHasComma);
		QTextCursor lc(b);
		if (has && !want) {
			lc.setPosition(b.position() + end - 1);
			lc.deleteChar();
		} else if (!has && want) {
			lc.setPosition(b.position() + end);
			lc.insertText(QStringLiteral(","));
		}
	}
	edit.endEditBlock();
}

void CodeEditor::reindentSelection()
{
	if (isReadOnly()) {
		return;
	}
	QTextCursor c = textCursor();
	QTextBlock first = document()->findBlock(c.selectionStart());
	QTextBlock last = document()->findBlock(c.selectionEnd());
	if (c.hasSelection() && last.position() == c.selectionEnd() && last != first) {
		last = last.previous();
	}
	// The line above decides: same indentation, one more after an opening bracket or ':'.
	QTextBlock above = first.previous();
	while (above.isValid() && above.text().trimmed().isEmpty()) {
		above = above.previous();
	}
	QString base = above.isValid() ? lineIndent(above) : QString();
	const QString aboveText = above.isValid() ? above.text().trimmed() : QString();
	if (!aboveText.isEmpty() && (QStringLiteral("{[(:").contains(aboveText.back()) || std::any_of(m_lang->indentAfter.begin(), m_lang->indentAfter.end(), [&](const QString &s) { return aboveText.endsWith(s); }))) {
		base += indentUnit();
	}
	if (first.text().trimmed().startsWith(QLatin1Char('}')) && base.endsWith(indentUnit())) {
		base.chop(indentUnit().size());
	}
	QStringList lines;
	for (QTextBlock b = first; b.isValid(); b = b.next()) {
		lines << b.text();
		if (b == last) {
			break;
		}
	}
	const int common = commonIndent(lines, m_tabSize);
	QStringList result;
	for (const QString &l : std::as_const(lines)) {
		if (l.trimmed().isEmpty()) {
			result << QString();
			continue;
		}
		const int extra = indentWidth(l, m_tabSize) - common;
		const QString relative = m_insertSpaces ? QString(extra, QLatin1Char(' ')) : QString(extra / m_tabSize, QLatin1Char('\t'));
		result << base + relative + stripIndent(l, indentWidth(l, m_tabSize), m_tabSize);
	}
	QTextCursor edit(document());
	edit.setPosition(first.position());
	edit.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
	edit.beginEditBlock();
	edit.insertText(result.join(QLatin1Char('\n')));
	edit.endEditBlock();
}

void CodeEditor::copyWithoutIndentation()
{
	QTextCursor c = textCursor();
	if (!c.hasSelection()) {
		c.movePosition(QTextCursor::StartOfBlock);
		c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
	}
	QStringList lines = c.selectedText().split(QChar::ParagraphSeparator);
	const int common = commonIndent(lines, m_tabSize);
	for (QString &l : lines) {
		l = stripIndent(l, common, m_tabSize);
	}
	QApplication::clipboard()->setText(lines.join(QLatin1Char('\n')));
	flashRange(c.selectionStart(), c.selectionEnd());
	emit statusMessage(tr("Copied without indentation"));
}

void CodeEditor::replaceAllText(const QString &text)
{
	if (toPlainText() == text) {
		return;
	}
	const int position = textCursor().position();
	QTextCursor c(document());
	c.beginEditBlock();
	c.select(QTextCursor::Document);
	c.insertText(text);
	c.endEditBlock();
	QTextCursor keep = textCursor();
	keep.setPosition(qMin(position, document()->characterCount() - 1));
	setTextCursor(keep);
}

int CodeEditor::undoPosition() const
{
	return document()->availableUndoSteps();
}

void CodeEditor::goToUndoStep(int steps)
{
	QTextDocument *doc = document();
	while (doc->availableUndoSteps() > steps && doc->isUndoAvailable()) {
		doc->undo();
	}
	while (doc->availableUndoSteps() < steps && doc->isRedoAvailable()) {
		doc->redo();
	}
}

// ---------------------------------------------------------------------------
// Copy with colors
// ---------------------------------------------------------------------------

QString CodeEditor::htmlForRange(int start, int end) const
{
	const Theme &t = RYTE_THEME.theme();
	QString html = QStringLiteral("<pre style=\"font-family:'%1',monospace; font-size:%2pt; color:%3; background:%4; padding:8px;\">")
					   .arg(font().family())
					   .arg(font().pointSizeF())
					   .arg(t.color("editorText").name(), t.color("editorBackground").name());
	for (QTextBlock b = document()->findBlock(start); b.isValid() && b.position() <= end; b = b.next()) {
		const QString text = b.text();
		const int from = qMax(0, start - b.position());
		const int to = qMin(int(text.size()), end - b.position());
		// The highlighter's colors live in the layout, one format range at a time.
		QList<QTextLayout::FormatRange> ranges = b.layout() ? b.layout()->formats() : QList<QTextLayout::FormatRange>();
		std::sort(ranges.begin(), ranges.end(), [](const auto &a, const auto &c) { return a.start < c.start; });
		int pos = from;
		const auto plain = [&](int until) {
			if (until > pos) {
				html += text.mid(pos, until - pos).toHtmlEscaped();
				pos = until;
			}
		};
		for (const QTextLayout::FormatRange &r : std::as_const(ranges)) {
			const int rs = qMax(r.start, pos);
			const int re = qMin(r.start + r.length, to);
			if (re <= rs) {
				continue;
			}
			plain(rs);
			QString style;
			if (r.format.foreground().style() != Qt::NoBrush) {
				style += QStringLiteral("color:%1;").arg(r.format.foreground().color().name());
			}
			if (r.format.fontWeight() >= QFont::DemiBold) {
				style += QStringLiteral("font-weight:bold;");
			}
			if (r.format.fontItalic()) {
				style += QStringLiteral("font-style:italic;");
			}
			html += QStringLiteral("<span style=\"%1\">%2</span>").arg(style, text.mid(rs, re - rs).toHtmlEscaped());
			pos = re;
		}
		plain(to);
		if (b.position() + b.length() - 1 < end) {
			html += QLatin1Char('\n');
		}
	}
	return html + QStringLiteral("</pre>");
}

QMimeData *CodeEditor::createMimeDataFromSelection() const
{
	QTextCursor c = textCursor();
	auto *data = new QMimeData;
	data->setText(c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n')).replace(QChar::LineSeparator, QLatin1Char('\n')));
	data->setData(kRyteCodeMime, QByteArray("1"));
	if (Settings::boolValue("editor.copyWithSyntaxHighlighting") && c.hasSelection() && c.selectionEnd() - c.selectionStart() < 300000) {
		data->setHtml(htmlForRange(c.selectionStart(), c.selectionEnd()));
	}
	return data;
}

// ---------------------------------------------------------------------------
// Paste
// ---------------------------------------------------------------------------

bool CodeEditor::canInsertFromMimeData(const QMimeData *source) const
{
	if (source->hasImage() || !localFiles(source).isEmpty()) {
		return true;
	}
	return QPlainTextEdit::canInsertFromMimeData(source);
}

void CodeEditor::insertFromMimeData(const QMimeData *source)
{
	if (m_replacingPaste) {
		QPlainTextEdit::insertFromMimeData(source);
		return;
	}
	hidePasteOptions();
	const bool markdownFile = isMarkdown(this) && !filePath().isEmpty();
	// Images into a saved Markdown file: copied next to it and linked.
	if (markdownFile && Settings::boolValue("markdown.pasteImages")) {
		const QStringList images = localImages(source);
		if (!images.isEmpty() && insertImageLinks(images)) {
			return;
		}
		if (images.isEmpty() && !source->hasUrls() && source->hasImage()) {
			const QImage image = qvariant_cast<QImage>(source->imageData());
			QString error;
			const QString link = image.isNull() ? QString() : MarkdownAssets::linkForImage(filePath(), image, &error);
			if (!link.isEmpty()) {
				const int at = textCursor().selectionStart();
				textCursor().insertText(link);
				static const QRegularExpression target(QStringLiteral("\\(<?([^)>]+)>?\\)$"));
				const QString relative = target.match(link).captured(1);
				if (Settings::boolValue("markdown.askImageName") && !relative.isEmpty()) {
					askImageName(QFileInfo(filePath()).absoluteDir().filePath(relative), at, at + int(link.size()));
				}
				return;
			}
			if (!error.isEmpty()) {
				emit statusMessage(error);
			}
		}
	}

	QTextCursor c = textCursor();
	const int start = c.selectionStart();
	const QString selected = c.selectedText();
	const QString raw = source->text();
	QString converted;
	QString kind = QStringLiteral("text");
	const QStringList files = localFiles(source);
	if (!files.isEmpty()) {
		// Files copied in the file manager: their paths, relative to this file.
		const QString base = filePath().isEmpty() ? QString() : QFileInfo(filePath()).absolutePath();
		QStringList paths;
		for (const QString &f : files) {
			paths << (base.isEmpty() ? QDir::toNativeSeparators(f) : QDir(base).relativeFilePath(f));
		}
		converted = paths.join(QLatin1Char('\n'));
		kind = QStringLiteral("paths");
	} else if (isMarkdown(this) && Settings::boolValue("markdown.smartPaste")) {
		static const QRegularExpression url(QStringLiteral("^(https?|ftp|mailto):\\S+$"));
		if (!selected.isEmpty() && !selected.contains(QChar::ParagraphSeparator) && url.match(raw.trimmed()).hasMatch()) {
			converted = QStringLiteral("[%1](%2)").arg(selected, raw.trimmed());
			kind = QStringLiteral("link");
		} else if (const QString table = markdownTable(raw); !table.isEmpty()) {
			converted = table;
			kind = QStringLiteral("table");
		} else if (isRichHtml(source)) {
			QTextDocument doc;
			doc.setHtml(source->html());
			converted = doc.toMarkdown(QTextDocument::MarkdownDialectGitHub).trimmed();
			kind = QStringLiteral("html");
		}
	}
	// API keys, tokens and private keys are easy to paste into a file that gets committed.
	if (Settings::boolValue("editor.warnSecretPaste") && source == QApplication::clipboard()->mimeData()) {
		static const QRegularExpression secret(QStringLiteral(
			"(AKIA[0-9A-Z]{16}|sk-(?:ant-|proj-)?[A-Za-z0-9_\\-]{20,}|gh[pousr]_[A-Za-z0-9]{30,}|xox[baprs]-[A-Za-z0-9-]{10,}|AIza[0-9A-Za-z_\\-]{35}|"
			"-----BEGIN [A-Z ]*PRIVATE KEY-----|(?i:(password|passwd|secret|api[_-]?key|token)\\s*[:=]\\s*['\"]?[^\\s'\"]{8,}))"));
		if (secret.match(raw).hasMatch()) {
			emit statusMessage(tr("This looks like a password or secret key. Keep it out of files you commit."));
		}
	}
	if (!converted.isEmpty()) {
		c.insertText(converted);
		setTextCursor(c);
	} else {
		QPlainTextEdit::insertFromMimeData(source);
	}
	// Only real pastes get the options button, not drag and drop inside the editor.
	if (source == QApplication::clipboard()->mimeData()) {
		m_pasteRange = QTextCursor(document());
		m_pasteRange.setPosition(start);
		m_pasteRange.setPosition(textCursor().position(), QTextCursor::KeepAnchor);
		showPasteOptions(raw, kind);
		formatPastedRange(start, textCursor().position());
	}
}

void CodeEditor::replacePasted(const QString &text)
{
	if (m_pasteRange.isNull()) {
		return;
	}
	m_replacingPaste = true;
	const int start = m_pasteRange.selectionStart();
	QTextCursor c = m_pasteRange;
	c.beginEditBlock();
	c.insertText(text);
	c.endEditBlock();
	setTextCursor(c);
	m_pasteRange = QTextCursor(document());
	m_pasteRange.setPosition(start);
	m_pasteRange.setPosition(c.position(), QTextCursor::KeepAnchor);
	m_replacingPaste = false;
}

void CodeEditor::showPasteOptions(const QString &raw, const QString &kind)
{
	if (!Settings::boolValue("editor.pasteOptions") || raw.isEmpty() || isReadOnly()) {
		return;
	}
	struct Option
	{
		QString label;
		QString text;
	};
	QList<Option> options;
	if (kind != QLatin1String("text")) {
		options << Option { tr("Paste as Plain Text"), raw };
	}
	const bool multiLine = raw.trimmed().contains(QLatin1Char('\n'));
	if (kind == QLatin1String("text") && multiLine) {
		// Lines after the first take the indentation of the line it was pasted on.
		QStringList lines = raw.split(QLatin1Char('\n'));
		const int common = commonIndent(lines.mid(1), m_tabSize);
		const QString base = lineIndent(document()->findBlock(m_pasteRange.selectionStart()));
		for (int i = 1; i < lines.size(); ++i) {
			if (!lines[i].trimmed().isEmpty()) {
				const int extra = indentWidth(lines[i], m_tabSize) - common;
				lines[i] = base + (m_insertSpaces ? QString(extra, QLatin1Char(' ')) : QString(extra / m_tabSize, QLatin1Char('\t')))
					+ stripIndent(lines[i], indentWidth(lines[i], m_tabSize), m_tabSize);
			}
		}
		const QString adjusted = lines.join(QLatin1Char('\n'));
		if (adjusted != raw) {
			options << Option { tr("Adjust Indentation"), adjusted };
			options << Option { tr("Keep Original Indentation"), raw };
		}
	}
	if (JsonToCode::supports(m_lang->id) && JsonToCode::looksLikeJson(raw)) {
		options << Option { tr("Paste JSON as %1 Types").arg(m_lang->name), JsonToCode::convert(raw, m_lang->id) };
	}
	if (kind == QLatin1String("text") && !isMarkdown(this) && m_lang->id != QLatin1String("plaintext")) {
		options << Option { tr("Paste as String"), stringLiteral(raw, m_lang->id) };
	}
	if (options.isEmpty()) {
		return;
	}
	auto *button = new QToolButton(viewport());
	button->setObjectName(QStringLiteral("PasteOptions"));
	button->setIcon(RYTE_THEME.icon(QStringLiteral("copy")));
	button->setToolTip(tr("Paste options"));
	button->setPopupMode(QToolButton::InstantPopup);
	button->setAutoRaise(true);
	auto *menu = new QMenu(button);
	for (const Option &o : std::as_const(options)) {
		const QString text = o.text;
		menu->addAction(o.label, this, [this, text] {
			replacePasted(text);
			hidePasteOptions();
		});
	}
	button->setMenu(menu);
	QTextCursor endCursor(document());
	endCursor.setPosition(m_pasteRange.selectionEnd());
	const QRect r = cursorRect(endCursor);
	button->adjustSize();
	button->move(qMin(r.right() + 6, viewport()->width() - button->width() - 4), r.top());
	button->show();
	m_pasteOptions = button;
	// Typing goes on: the button leaves (set after the paste's own textChanged).
	QTimer::singleShot(0, button, [button] { button->setProperty("ryteArmed", true); });
	QTimer::singleShot(8000, button, [this, button] {
		if (m_pasteOptions == button && !button->menu()->isVisible()) {
			hidePasteOptions();
		}
	});
}

void CodeEditor::hidePasteOptions()
{
	if (m_pasteOptions) {
		m_pasteOptions->hide();
		m_pasteOptions->deleteLater();
	}
	m_pasteOptions = nullptr;
}

// ---------------------------------------------------------------------------
// Several cursors, dragging text, secrets and pasted image names
// ---------------------------------------------------------------------------

bool CodeEditor::pasteIntoCursors()
{
	QList<QTextCursor> all = m_extraCursors;
	all << textCursor();
	std::sort(all.begin(), all.end(), [](const QTextCursor &a, const QTextCursor &b) { return a.position() < b.position(); });
	QString text = QApplication::clipboard()->text();
	text.remove(QLatin1Char('\r'));
	QStringList lines = text.split(QLatin1Char('\n'));
	if (lines.size() > 1 && lines.last().isEmpty()) {
		lines.removeLast();
	}
	// As many lines as cursors: each cursor gets its own line; otherwise every cursor gets all of it.
	const bool spread = lines.size() == all.size();
	QTextCursor group(document());
	group.beginEditBlock();
	for (int i = 0; i < all.size(); ++i) {
		all[i].insertText(spread ? lines.at(i) : text);
	}
	group.endEditBlock();
	const QTextCursor primary = textCursor();
	m_extraCursors.clear();
	for (const QTextCursor &c : std::as_const(all)) {
		if (c.position() != primary.position()) {
			m_extraCursors << c;
		}
	}
	updateExtraSelections();
	viewport()->update();
	return true;
}

void CodeEditor::showDropMarker(const QPoint &viewportPos)
{
	if (!m_dropMarker) {
		m_dropMarker = new QWidget(viewport());
		m_dropMarker->setAttribute(Qt::WA_TransparentForMouseEvents);
		m_dropMarker->setStyleSheet(QStringLiteral("background: %1; border-radius: 1px;").arg(RYTE_THEME.theme().color("accent").name()));
	}
	const QRect r = cursorRect(cursorForPosition(viewportPos));
	m_dropMarker->setGeometry(r.left() - 1, r.top(), 3, r.height());
	m_dropMarker->show();
	m_dropMarker->raise();
}

void CodeEditor::dragMoveEvent(QDragMoveEvent *event)
{
	QPlainTextEdit::dragMoveEvent(event);
	const bool internal = event->source() == viewport() || event->source() == this;
	if (internal && (event->modifiers() & Qt::AltModifier)) {
		event->setDropAction(Qt::CopyAction); // Alt: a copy, the selection stays
		event->accept();
	}
	if (event->isAccepted()) {
		showDropMarker(event->position().toPoint());
	}
}

void CodeEditor::dragLeaveEvent(QDragLeaveEvent *event)
{
	QPlainTextEdit::dragLeaveEvent(event);
	if (m_dropMarker) {
		m_dropMarker->hide();
	}
}

void CodeEditor::dropEvent(QDropEvent *event)
{
	if (m_dropMarker) {
		m_dropMarker->hide();
	}
	const bool internal = event->source() == viewport() || event->source() == this;
	if (internal && (event->modifiers() & Qt::AltModifier)) {
		event->setDropAction(Qt::CopyAction);
	}
	QPlainTextEdit::dropEvent(event);
}

// After a screenshot is pasted into Markdown: a small field to give the file a real name.
void CodeEditor::askImageName(const QString &imagePath, int linkStart, int linkEnd)
{
	auto *field = new QLineEdit(viewport());
	field->setObjectName(QStringLiteral("ImageName"));
	field->setText(QFileInfo(imagePath).completeBaseName());
	field->setToolTip(tr("Name of the pasted image (Enter to rename, Esc to keep)"));
	field->setMinimumWidth(220);
	QTextCursor at(document());
	at.setPosition(linkEnd);
	const QRect r = cursorRect(at);
	field->adjustSize();
	field->move(qMin(r.left(), viewport()->width() - field->width() - 8), r.bottom() + 4);
	field->show();
	field->setFocus();
	field->selectAll();
	auto link = std::make_shared<QTextCursor>(document());
	link->setPosition(linkStart);
	link->setPosition(linkEnd, QTextCursor::KeepAnchor);
	QPointer<QLineEdit> guard(field);
	const auto finish = [this, guard, imagePath, link](bool rename) {
		if (!guard || !guard->isVisible()) {
			return;
		}
		QString name = guard->text().trimmed();
		guard->hide();
		guard->deleteLater();
		setFocus();
		name.remove(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")));
		if (!rename || name.isEmpty() || name == QFileInfo(imagePath).completeBaseName()) {
			return;
		}
		const QString target = QFileInfo(imagePath).absoluteDir().filePath(name + QLatin1Char('.') + QFileInfo(imagePath).suffix());
		if (QFileInfo::exists(target) || !QFile::rename(imagePath, target)) {
			emit statusMessage(tr("Could not rename the image to %1").arg(QFileInfo(target).fileName()));
			return;
		}
		QString text = link->selectedText();
		text.replace(QFileInfo(imagePath).fileName(), QFileInfo(target).fileName());
		text.replace(QStringLiteral("![%1]").arg(QFileInfo(imagePath).completeBaseName()), QStringLiteral("![%1]").arg(name));
		link->insertText(text);
	};
	connect(field, &QLineEdit::returnPressed, this, [finish] { finish(true); });
	connect(field, &QLineEdit::editingFinished, this, [finish] { finish(false); });
	auto *escape = new QAction(field);
	escape->setShortcut(Qt::Key_Escape);
	escape->setShortcutContext(Qt::WidgetShortcut);
	field->addAction(escape);
	connect(escape, &QAction::triggered, this, [finish] { finish(false); });
}
