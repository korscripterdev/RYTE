// Editor utilities: text tools, bookmarks, number increment, cursors, HTML tag
// helpers, doc comments, color / trailing whitespace / TODO decorations.
#include "editor/CodeEditor.h"

#include "core/Settings.h"
#include "editor/Emmet.h"
#include "editor/TextTools.h"
#include "theme/ThemeManager.h"
#include "ui/ColorPicker.h"
#include "editor/CssColor.h"
#include "editor/CodeHighlighter.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QFileInfo>
#include <QDir>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>

#include <memory>
#include <QTextBlock>
#include <QTextDocument>
#include <QUrl>

#include <algorithm>

namespace {

QString plain(QString text)
{
	return text.replace(QChar::ParagraphSeparator, QLatin1Char('\n')).replace(QChar::LineSeparator, QLatin1Char('\n'));
}

bool isNameChar(QChar c)
{
	return c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('-') || c == QLatin1Char(':') || c == QLatin1Char('.');
}

bool isMarkupLanguage(const QString &id)
{
	static const QStringList ids = { QStringLiteral("html"), QStringLiteral("xml"), QStringLiteral("vue"), QStringLiteral("php"),
		QStringLiteral("javascriptreact"), QStringLiteral("typescriptreact"), QStringLiteral("svg"), QStringLiteral("xhtml"), QStringLiteral("svelte"),
		QStringLiteral("astro"), QStringLiteral("xaml"), QStringLiteral("xslt"), QStringLiteral("xsl"), QStringLiteral("razor"), QStringLiteral("aspnetcorerazor") };
	return ids.contains(id);
}

bool isVoidElement(const QString &name)
{
	static const QStringList v = { QStringLiteral("area"), QStringLiteral("base"), QStringLiteral("br"), QStringLiteral("col"), QStringLiteral("embed"),
		QStringLiteral("hr"), QStringLiteral("img"), QStringLiteral("input"), QStringLiteral("link"), QStringLiteral("meta"), QStringLiteral("param"),
		QStringLiteral("source"), QStringLiteral("track"), QStringLiteral("wbr"), QStringLiteral("!doctype") };
	return v.contains(name.toLower());
}


} // namespace

// ---------------------------------------------------------------------------
// Text tools
// ---------------------------------------------------------------------------

void CodeEditor::applyTextTool(const TextTools::Tool &tool, TextTools::Context &ctx)
{
	using TextTools::Scope;
	if (isReadOnly()) {
		return;
	}
	ctx.languageId = m_lang->id;
	ctx.filePath = m_filePath;
	ctx.tabSize = m_tabSize;
	ctx.insertSpaces = m_insertSpaces;
	ctx.wrapColumn = m_opt.rulers.isEmpty() ? m_opt.wrapColumn : m_opt.rulers.first();
	ctx.documentText = toPlainText();
	// The same question is asked once for every cursor.
	QHash<QString, QString> answers;
	const auto ask = ctx.ask;
	ctx.ask = [&answers, ask](const QString &label, const QString &initial) {
		if (!answers.contains(label)) {
			answers.insert(label, ask ? ask(label, initial) : QString());
		}
		return answers.value(label);
	};

	QList<QTextCursor> cursors { textCursor() };
	const bool multi = tool.scope == Scope::Insert || tool.scope == Scope::SelectionOrWord || tool.scope == Scope::Selection;
	if (multi) {
		cursors += m_extraCursors;
	}
	std::sort(cursors.begin(), cursors.end(), [](const QTextCursor &a, const QTextCursor &b) { return a.selectionStart() < b.selectionStart(); });
	const bool wordScope = tool.menu == QLatin1String("Text Case") || tool.menu == QLatin1String("Markdown");

	QList<QTextCursor> ranges;
	for (const QTextCursor &c : std::as_const(cursors)) {
		QTextCursor r(document());
		switch (tool.scope) {
		case Scope::Selection:
			if (!c.hasSelection()) {
				continue;
			}
			r.setPosition(c.selectionStart());
			r.setPosition(c.selectionEnd(), QTextCursor::KeepAnchor);
			break;
		case Scope::SelectionOrLine:
			if (c.hasSelection()) {
				r.setPosition(c.selectionStart());
				r.setPosition(c.selectionEnd(), QTextCursor::KeepAnchor);
			} else {
				r.setPosition(c.block().position());
				r.setPosition(c.block().position() + c.block().length() - 1, QTextCursor::KeepAnchor);
			}
			break;
		case Scope::SelectionOrDocument:
			if (c.hasSelection()) {
				r.setPosition(c.selectionStart());
				r.setPosition(c.selectionEnd(), QTextCursor::KeepAnchor);
			} else {
				r.select(QTextCursor::Document);
			}
			break;
		case Scope::SelectionOrWord:
			if (c.hasSelection()) {
				r.setPosition(c.selectionStart());
				r.setPosition(c.selectionEnd(), QTextCursor::KeepAnchor);
			} else if (wordScope) {
				QTextCursor saved = textCursor();
				setTextCursor(c);
				wordUnderCursor(&r);
				setTextCursor(saved);
			} else {
				// A whole token without spaces (Base64, URLs, colors, numbers).
				const QString line = c.block().text();
				int a = c.positionInBlock();
				int b = a;
				while (a > 0 && !line.at(a - 1).isSpace() && line.at(a - 1) != QLatin1Char('"') && line.at(a - 1) != QLatin1Char('\'')) {
					--a;
				}
				while (b < line.size() && !line.at(b).isSpace() && line.at(b) != QLatin1Char('"') && line.at(b) != QLatin1Char('\'')
					&& line.at(b) != QLatin1Char(';') && line.at(b) != QLatin1Char(',')) {
					++b;
				}
				r.setPosition(c.block().position() + a);
				r.setPosition(c.block().position() + b, QTextCursor::KeepAnchor);
			}
			break;
		case Scope::Lines:
			if (c.hasSelection()) {
				const QTextBlock first = document()->findBlock(c.selectionStart());
				QTextBlock last = document()->findBlock(c.selectionEnd());
				if (last.position() == c.selectionEnd() && last != first) {
					last = last.previous();
				}
				r.setPosition(first.position());
				r.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
			} else {
				r.select(QTextCursor::Document);
			}
			break;
		case Scope::Insert:
			r.setPosition(c.selectionStart());
			r.setPosition(c.selectionEnd(), QTextCursor::KeepAnchor);
			break;
		}
		ranges << r;
	}
	if (ranges.isEmpty()) {
		if (ctx.message) {
			ctx.message(QCoreApplication::translate("TextTools", "Select some text first."));
		}
		return;
	}
	QStringList results;
	ctx.count = int(ranges.size());
	for (int i = 0; i < ranges.size(); ++i) {
		ctx.index = i;
		results << tool.run(plain(ranges.at(i).selectedText()), ctx);
		if (ctx.cancelled) {
			return;
		}
	}
	bool changed = false;
	for (int i = 0; i < ranges.size(); ++i) {
		changed = changed || results.at(i) != plain(ranges.at(i).selectedText());
	}
	if (!changed) {
		return;
	}
	QTextCursor edit(document());
	edit.beginEditBlock();
	QList<QPair<int, int>> spans;
	for (int i = int(ranges.size()) - 1; i >= 0; --i) {
		QTextCursor r = ranges.at(i);
		const int start = r.selectionStart();
		r.insertText(results.at(i));
		spans.prepend(qMakePair(start, int(results.at(i).size())));
	}
	edit.endEditBlock();
	// Positions moved for the later ranges; recompute from the front.
	int shift = 0;
	QList<QTextCursor> after;
	for (int i = 0; i < spans.size(); ++i) {
		const int start = spans.at(i).first + shift;
		QTextCursor c(document());
		c.setPosition(start);
		if (ctx.keepSelection) {
			c.setPosition(start + spans.at(i).second, QTextCursor::KeepAnchor);
		} else {
			c.setPosition(start + spans.at(i).second);
		}
		after << c;
		shift += spans.at(i).second - int(plain(ranges.at(i).selectedText()).size());
	}
	m_extraCursors.clear();
	setTextCursor(after.takeLast());
	m_extraCursors = after;
	updateExtraSelections();
}

// ---------------------------------------------------------------------------
// Bookmarks
// ---------------------------------------------------------------------------

QSet<int> CodeEditor::bookmarkLineSet() const
{
	QSet<int> lines;
	for (const QTextCursor &c : m_bookmarks) {
		lines.insert(c.blockNumber());
	}
	return lines;
}

QList<int> CodeEditor::bookmarkLines() const
{
	QList<int> lines = bookmarkLineSet().values();
	std::sort(lines.begin(), lines.end());
	return lines;
}

void CodeEditor::toggleBookmark()
{
	const int line = textCursor().blockNumber();
	for (int i = 0; i < m_bookmarks.size(); ++i) {
		if (m_bookmarks.at(i).blockNumber() == line) {
			m_bookmarks.removeAt(i);
			for (int j = int(m_bookmarkLabels.size()) - 1; j >= 0; --j) {
				if (m_bookmarkLabels.at(j).first.blockNumber() == line) {
					m_bookmarkLabels.removeAt(j);
				}
			}
			m_gutter->update();
			emit bookmarksChanged();
			return;
		}
	}
	QTextCursor c(textCursor().block());
	m_bookmarks << c;
	m_gutter->update();
	emit bookmarksChanged();
}

void CodeEditor::goToBookmark(int direction)
{
	const QList<int> lines = bookmarkLines();
	if (lines.isEmpty()) {
		emit statusMessage(tr("No bookmarks in this file. Ctrl+Alt+K adds one."));
		return;
	}
	const int current = textCursor().blockNumber();
	int target = direction > 0 ? lines.first() : lines.last();
	for (int i = 0; i < lines.size(); ++i) {
		const int l = direction > 0 ? lines.at(i) : lines.at(lines.size() - 1 - i);
		if ((direction > 0 && l > current) || (direction < 0 && l < current)) {
			target = l;
			break;
		}
	}
	goToLine(target);
}

void CodeEditor::clearBookmarks()
{
	m_bookmarks.clear();
	m_bookmarkLabels.clear();
	m_gutter->update();
	emit bookmarksChanged();
}

// ---------------------------------------------------------------------------
// Numbers, cursors, selections
// ---------------------------------------------------------------------------

void CodeEditor::incrementNumber(double delta)
{
	if (isReadOnly()) {
		return;
	}
	QTextCursor c = textCursor();
	const QString line = c.block().text();
	const int col = c.positionInBlock();
	static const QRegularExpression number(QStringLiteral("(0[xX][0-9a-fA-F]+)|(-?\\d+(?:\\.\\d+)?)"));
	auto it = number.globalMatch(line);
	QRegularExpressionMatch target;
	while (it.hasNext()) {
		const QRegularExpressionMatch m = it.next();
		if (m.capturedEnd() >= col) {
			target = m;
			break;
		}
	}
	if (!target.hasMatch()) {
		emit statusMessage(tr("No number at the cursor."));
		return;
	}
	QString text = target.captured();
	QString result;
	if (!target.captured(1).isEmpty()) {
		const qlonglong v = text.mid(2).toLongLong(nullptr, 16) + qlonglong(delta);
		result = QStringLiteral("0x") + QString::number(qMax(0LL, v), 16).toUpper().rightJustified(int(text.size()) - 2, QLatin1Char('0'));
	} else if (text.contains(QLatin1Char('.'))) {
		const int decimals = int(text.size() - text.indexOf(QLatin1Char('.')) - 1);
		result = QString::number(text.toDouble() + delta, 'f', decimals);
	} else {
		// "a-1" is a minus, not a negative number.
		if (text.startsWith(QLatin1Char('-')) && target.capturedStart() > 0 && line.at(target.capturedStart() - 1).isLetterOrNumber()) {
			text = text.mid(1);
			QRegularExpressionMatch fixed = number.match(line, target.capturedStart() + 1);
			target = fixed;
		}
		const qlonglong v = text.toLongLong() + qlonglong(delta);
		const bool padded = text.startsWith(QLatin1Char('0')) && text.size() > 1;
		result = padded ? QString::number(v).rightJustified(int(text.size()), QLatin1Char('0')) : QString::number(v);
	}
	QTextCursor edit(document());
	edit.setPosition(c.block().position() + target.capturedStart());
	edit.setPosition(c.block().position() + target.capturedEnd(), QTextCursor::KeepAnchor);
	edit.insertText(result);
	c.setPosition(edit.position());
	setTextCursor(c);
}

void CodeEditor::addCursorsToLineEnds()
{
	QTextCursor c = textCursor();
	if (!c.hasSelection()) {
		return;
	}
	const QTextBlock first = document()->findBlock(c.selectionStart());
	QTextBlock last = document()->findBlock(c.selectionEnd());
	QList<QTextCursor> ends;
	for (QTextBlock b = first; b.isValid(); b = b.next()) {
		QTextCursor e(b);
		e.movePosition(QTextCursor::EndOfBlock);
		ends << e;
		if (b == last) {
			break;
		}
	}
	m_extraCursors.clear();
	setTextCursor(ends.takeLast());
	m_extraCursors = ends;
	updateExtraSelections();
	viewport()->update();
}

void CodeEditor::removeLastCursor()
{
	if (m_extraCursors.isEmpty()) {
		return;
	}
	// The newest cursor is the main one; the previous extra one takes its place.
	setTextCursor(m_extraCursors.takeLast());
	updateExtraSelections();
	viewport()->update();
}

void CodeEditor::selectWord()
{
	QTextCursor range;
	wordUnderCursor(&range);
	if (range.hasSelection()) {
		setTextCursor(range);
	}
}

void CodeEditor::selectParagraph()
{
	QTextBlock first = textCursor().block();
	QTextBlock last = first;
	while (first.previous().isValid() && !first.previous().text().trimmed().isEmpty()) {
		first = first.previous();
	}
	while (last.next().isValid() && !last.next().text().trimmed().isEmpty()) {
		last = last.next();
	}
	QTextCursor c(document());
	c.setPosition(first.position());
	c.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
	setTextCursor(c);
}

void CodeEditor::deleteAllLeft()
{
	QTextCursor c = textCursor();
	if (c.hasSelection()) {
		c.removeSelectedText();
		return;
	}
	c.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
	c.removeSelectedText();
}

void CodeEditor::deleteAllRight()
{
	QTextCursor c = textCursor();
	if (c.hasSelection()) {
		c.removeSelectedText();
		return;
	}
	c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
	c.removeSelectedText();
}

void CodeEditor::transposeCharacters()
{
	QTextCursor c = textCursor();
	const QString line = c.block().text();
	int col = c.positionInBlock();
	if (line.size() < 2) {
		return;
	}
	if (col >= line.size()) {
		col = int(line.size()) - 1;
	}
	if (col == 0) {
		col = 1;
	}
	QTextCursor edit(document());
	edit.setPosition(c.block().position() + col - 1);
	edit.setPosition(c.block().position() + col + 1, QTextCursor::KeepAnchor);
	edit.insertText(QString(line.at(col)) + line.at(col - 1));
	c.setPosition(c.block().position() + col + 1);
	setTextCursor(c);
}

void CodeEditor::goToLastEdit()
{
	if (m_lastEdit.isNull()) {
		emit statusMessage(tr("Nothing has been edited in this file yet."));
		return;
	}
	QTextCursor c(document());
	c.setPosition(m_lastEdit.position());
	setTextCursor(c);
	centerCursor();
}

void CodeEditor::findSelection(int direction)
{
	QTextCursor c = textCursor();
	QString needle = plain(c.selectedText());
	QTextDocument::FindFlags flags;
	if (needle.isEmpty()) {
		QTextCursor range;
		needle = wordUnderCursor(&range);
		if (needle.isEmpty()) {
			return;
		}
		c = range;
		flags |= QTextDocument::FindWholeWords;
	}
	flags |= QTextDocument::FindCaseSensitively;
	if (direction < 0) {
		flags |= QTextDocument::FindBackward;
	}
	QTextCursor found = document()->find(needle, direction < 0 ? c.selectionStart() : c.selectionEnd(), flags);
	if (found.isNull()) {
		QTextCursor wrap(document());
		wrap.movePosition(direction < 0 ? QTextCursor::End : QTextCursor::Start);
		found = document()->find(needle, wrap, flags);
	}
	if (!found.isNull()) {
		setTextCursor(found);
		centerCursor();
	}
}

QString CodeEditor::pathOrUrlAtCursor(int *line) const
{
	const QTextCursor c = textCursor();
	QString token = plain(c.selectedText());
	if (token.isEmpty()) {
		const QString text = c.block().text();
		int a = c.positionInBlock();
		int b = a;
		const auto stop = [](QChar ch) { return ch.isSpace() || QStringLiteral("\"'`<>()[]{},;").contains(ch); };
		while (a > 0 && !stop(text.at(a - 1))) {
			--a;
		}
		while (b < text.size() && !stop(text.at(b))) {
			++b;
		}
		token = text.mid(a, b - a);
	}
	while (token.endsWith(QLatin1Char('.')) || token.endsWith(QLatin1Char(':'))) {
		token.chop(1);
	}
	if (token.startsWith(QLatin1String("http://")) || token.startsWith(QLatin1String("https://")) || token.startsWith(QLatin1String("file://"))) {
		return token;
	}
	if (line) {
		*line = 0;
		static const QRegularExpression lineSuffix(QStringLiteral("^(.*?):(\\d+)(?::\\d+)?$"));
		const QRegularExpressionMatch m = lineSuffix.match(token);
		if (m.hasMatch()) {
			token = m.captured(1);
			*line = m.captured(2).toInt();
		}
	}
	if (token.isEmpty()) {
		return QString();
	}
	QFileInfo info(token);
	if (info.isRelative() && !m_filePath.isEmpty()) {
		info = QFileInfo(QFileInfo(m_filePath).absoluteDir(), token);
	}
	return info.exists() ? info.absoluteFilePath() : QString();
}

// ---------------------------------------------------------------------------
// Documentation comments
// ---------------------------------------------------------------------------

void CodeEditor::insertDocComment()
{
	if (isReadOnly()) {
		return;
	}
	// The function this comment documents: the caret line or the next code line.
	QTextBlock block = textCursor().block();
	while (block.isValid() && block.text().trimmed().isEmpty()) {
		block = block.next();
	}
	if (!block.isValid()) {
		return;
	}
	QString signature = block.text();
	for (QTextBlock b = block.next(); b.isValid() && !signature.contains(QLatin1Char(')')) && signature.size() < 600; b = b.next()) {
		signature += QLatin1Char(' ') + b.text().trimmed();
	}
	QStringList params;
	const int open = int(signature.indexOf(QLatin1Char('(')));
	if (open >= 0) {
		int depth = 0;
		QString current;
		for (int i = open + 1; i < signature.size(); ++i) {
			const QChar ch = signature.at(i);
			if (ch == QLatin1Char('(') || ch == QLatin1Char('<') || ch == QLatin1Char('[') || ch == QLatin1Char('{')) {
				++depth;
			} else if (ch == QLatin1Char(')') || ch == QLatin1Char('>') || ch == QLatin1Char(']') || ch == QLatin1Char('}')) {
				if (depth == 0 && ch == QLatin1Char(')')) {
					params << current;
					break;
				}
				--depth;
			} else if (ch == QLatin1Char(',') && depth == 0) {
				params << current;
				current.clear();
				continue;
			}
			current += ch;
		}
	}
	const QString lang = m_lang->id;
	const bool nameFirst = lang == QLatin1String("python") || lang.startsWith(QLatin1String("typescript")) || lang == QLatin1String("kotlin")
		|| lang == QLatin1String("swift") || lang == QLatin1String("rust") || lang == QLatin1String("go") || lang == QLatin1String("scala")
		|| lang.startsWith(QLatin1String("javascript")) || lang == QLatin1String("php") || lang == QLatin1String("dart");
	QStringList names;
	static const QRegularExpression ident(QStringLiteral("[A-Za-z_$][\\w$]*"));
	for (QString p : std::as_const(params)) {
		p = p.section(QLatin1Char('='), 0, 0).trimmed();
		if (p.isEmpty() || p == QLatin1String("void") || p == QLatin1String("self") || p == QLatin1String("cls") || p.startsWith(QLatin1String("&self"))
			|| p == QLatin1String("this")) {
			continue;
		}
		QStringList ids;
		auto it = ident.globalMatch(p);
		while (it.hasNext()) {
			ids << it.next().captured();
		}
		if (ids.isEmpty()) {
			continue;
		}
		const bool colon = p.contains(QLatin1Char(':'));
		QString name = (nameFirst && (colon || lang == QLatin1String("python") || lang.startsWith(QLatin1String("javascript")))) ? ids.first() : ids.last();
		if (lang == QLatin1String("go")) {
			name = ids.first();
		}
		if (lang == QLatin1String("php") && p.contains(QLatin1Char('$'))) {
			name = p.mid(p.indexOf(QLatin1Char('$'))).section(QLatin1Char(' '), 0, 0);
		}
		names << name;
	}
	const QString indent = lineIndent(block);
	QString body;
	int stop = 1;
	if (lang == QLatin1String("python")) {
		const QString inner = indent + indentUnit();
		body = inner + QStringLiteral("\"\"\"${%1:Summary.}").arg(stop++);
		if (!names.isEmpty()) {
			body += QStringLiteral("\n\n") + inner + QStringLiteral("Args:");
			for (const QString &n : std::as_const(names)) {
				body += QLatin1Char('\n') + inner + indentUnit() + n + QStringLiteral(": ${%1}").arg(stop++);
			}
		}
		body += QStringLiteral("\n\n") + inner + QStringLiteral("Returns:\n") + inner + indentUnit() + QStringLiteral("${%1}\n").arg(stop++) + inner + QStringLiteral("\"\"\"$0");
		QTextCursor c(block);
		c.movePosition(QTextCursor::EndOfBlock);
		// After the signature's last line (the one ending with ':').
		QTextBlock end = block;
		while (end.isValid() && !end.text().trimmed().endsWith(QLatin1Char(':')) && end.blockNumber() - block.blockNumber() < 10) {
			end = end.next();
		}
		if (end.isValid()) {
			c = QTextCursor(end);
			c.movePosition(QTextCursor::EndOfBlock);
		}
		c.insertText(QStringLiteral("\n"));
		setTextCursor(c);
		insertSnippet(body.mid(0), 0);
		return;
	}
	if (lang == QLatin1String("rust")) {
		body = indent + QStringLiteral("/// ${%1:Summary.}").arg(stop++);
		if (!names.isEmpty()) {
			body += QLatin1Char('\n') + indent + QStringLiteral("///\n") + indent + QStringLiteral("/// # Arguments\n");
			for (const QString &n : std::as_const(names)) {
				body += indent + QStringLiteral("/// * `%1` - ${%2}\n").arg(n).arg(stop++);
			}
			body.chop(1);
		}
	} else if (lang == QLatin1String("csharp")) {
		body = indent + QStringLiteral("/// <summary>\n") + indent + QStringLiteral("/// ${%1:Summary.}\n").arg(stop++) + indent + QStringLiteral("/// </summary>");
		for (const QString &n : std::as_const(names)) {
			body += QLatin1Char('\n') + indent + QStringLiteral("/// <param name=\"%1\">${%2}</param>").arg(n).arg(stop++);
		}
		body += QLatin1Char('\n') + indent + QStringLiteral("/// <returns>${%1}</returns>").arg(stop++);
	} else if (lang == QLatin1String("go")) {
		static const QRegularExpression fn(QStringLiteral("func\\s+(?:\\([^)]*\\)\\s*)?(\\w+)"));
		body = indent + QStringLiteral("// %1 ${%2:does something.}").arg(fn.match(signature).captured(1)).arg(stop++);
	} else if (lang == QLatin1String("lua")) {
		body = indent + QStringLiteral("--- ${%1:Summary.}").arg(stop++);
		for (const QString &n : std::as_const(names)) {
			body += QLatin1Char('\n') + indent + QStringLiteral("-- @param %1 ${%2}").arg(n).arg(stop++);
		}
	} else {
		body = indent + QStringLiteral("/**\n") + indent + QStringLiteral(" * ${%1:Summary.}").arg(stop++);
		for (const QString &n : std::as_const(names)) {
			body += QLatin1Char('\n') + indent + QStringLiteral(" * @param %1 ${%2}").arg(n).arg(stop++);
		}
		if (!signature.contains(QLatin1String("void ")) && !signature.contains(QLatin1String("constructor"))) {
			body += QLatin1Char('\n') + indent + QStringLiteral(" * @returns ${%1}").arg(stop++);
		}
		body += QLatin1Char('\n') + indent + QStringLiteral(" */");
	}
	QTextCursor c(block);
	c.insertText(QStringLiteral("\n"));
	c.movePosition(QTextCursor::PreviousBlock);
	setTextCursor(c);
	insertSnippet(body, 0);
}

// ---------------------------------------------------------------------------
// HTML / XML tags
// ---------------------------------------------------------------------------

bool CodeEditor::findTagPair(int position, TagPair *pair) const
{
	const QString text = toPlainText();
	static const QRegularExpression tagRe(QStringLiteral("<!--[\\s\\S]*?-->|<(/?)([A-Za-z][\\w:.-]*)((?:\"[^\"]*\"|'[^']*'|[^'\">])*?)(/?)>"));
	struct Open
	{
		int start;
		int end;
		QString name;
	};
	QList<Open> stack;
	TagPair best;
	bool found = false;
	auto it = tagRe.globalMatch(text);
	while (it.hasNext()) {
		const QRegularExpressionMatch m = it.next();
		if (m.captured(2).isEmpty()) {
			continue; // comment
		}
		const QString name = m.captured(2);
		if (m.captured(1).isEmpty()) {
			if (m.captured(4) == QLatin1String("/") || isVoidElement(name)) {
				if (m.capturedStart() <= position && position <= m.capturedEnd() && (!found || int(m.capturedStart()) >= best.openStart)) {
					best = { int(m.capturedStart()), int(m.capturedEnd()), -1, -1, name };
					found = true;
				}
				continue;
			}
			stack << Open { int(m.capturedStart()), int(m.capturedEnd()), name };
			continue;
		}
		// A closing tag pairs with the nearest open tag of the same name.
		for (int i = int(stack.size()) - 1; i >= 0; --i) {
			if (stack.at(i).name == name) {
				const Open o = stack.at(i);
				stack.erase(stack.begin() + i, stack.end());
				if (o.start <= position && position <= m.capturedEnd() && (!found || o.start >= best.openStart)) {
					best = { o.start, o.end, int(m.capturedStart()), int(m.capturedEnd()), name };
					found = true;
				}
				break;
			}
		}
	}
	if (found && pair) {
		*pair = best;
	}
	return found;
}

void CodeEditor::htmlGoToMatchingTag()
{
	TagPair pair;
	if (!findTagPair(textCursor().position(), &pair) || pair.closeStart < 0) {
		return;
	}
	const int pos = textCursor().position();
	QTextCursor c(document());
	c.setPosition(pos >= pair.openStart && pos < pair.openEnd ? pair.closeStart + 2 : pair.openStart + 1);
	setTextCursor(c);
}

void CodeEditor::htmlRemoveTag()
{
	TagPair pair;
	if (isReadOnly() || !findTagPair(textCursor().position(), &pair)) {
		return;
	}
	QTextCursor c(document());
	c.beginEditBlock();
	if (pair.closeStart >= 0) {
		c.setPosition(pair.closeStart);
		c.setPosition(pair.closeEnd, QTextCursor::KeepAnchor);
		c.removeSelectedText();
	}
	c.setPosition(pair.openStart);
	c.setPosition(pair.openEnd, QTextCursor::KeepAnchor);
	c.removeSelectedText();
	c.endEditBlock();
}

bool CodeEditor::htmlRenameTag(const QString &name)
{
	TagPair pair;
	if (isReadOnly() || name.trimmed().isEmpty() || !findTagPair(textCursor().position(), &pair)) {
		return false;
	}
	QTextCursor c(document());
	c.beginEditBlock();
	if (pair.closeStart >= 0) {
		c.setPosition(pair.closeStart + 2);
		c.setPosition(pair.closeStart + 2 + int(pair.name.size()), QTextCursor::KeepAnchor);
		c.insertText(name.trimmed());
	}
	c.setPosition(pair.openStart + 1);
	c.setPosition(pair.openStart + 1 + int(pair.name.size()), QTextCursor::KeepAnchor);
	c.insertText(name.trimmed());
	c.endEditBlock();
	return true;
}

bool CodeEditor::emmetWrap(const QString &abbreviation)
{
	if (isReadOnly() || abbreviation.trimmed().isEmpty()) {
		return false;
	}
	QTextCursor c = textCursor();
	if (!c.hasSelection()) {
		c.select(QTextCursor::LineUnderCursor);
	}
	const QString selected = plain(c.selectedText());
	QString abbr = abbreviation.trimmed();
	const QString baseIndent = lineIndent(document()->findBlock(c.selectionStart()));
	QString result;
	if (abbr.endsWith(QLatin1Char('*'))) {
		// One element per line.
		abbr.chop(1);
		QStringList out;
		for (const QString &line : selected.split(QLatin1Char('\n'))) {
			if (line.trimmed().isEmpty()) {
				continue;
			}
			const Emmet::Expansion e = Emmet::expandHtml(abbr, indentUnit(), QString());
			if (!e.ok) {
				return false;
			}
			out << e.text.left(e.cursor) + line.trimmed() + e.text.mid(e.cursor);
		}
		result = out.join(QLatin1Char('\n') + baseIndent);
	} else {
		const Emmet::Expansion e = Emmet::expandHtml(abbr, indentUnit(), baseIndent);
		if (!e.ok) {
			return false;
		}
		QString inner = selected.trimmed();
		if (inner.contains(QLatin1Char('\n'))) {
			inner = QLatin1Char('\n') + baseIndent + indentUnit() + inner.split(QLatin1Char('\n')).join(QLatin1Char('\n') + indentUnit()) + QLatin1Char('\n') + baseIndent;
		}
		result = e.text.left(e.cursor) + inner + e.text.mid(e.cursor);
	}
	if (c.hasSelection() && document()->findBlock(c.selectionStart()).position() == c.selectionStart()) {
		result = baseIndent + result;
	}
	c.insertText(result);
	setTextCursor(c);
	return true;
}

void CodeEditor::htmlBeforeKey(QKeyEvent *event)
{
	m_linkedTag = LinkedTag();
	if (!m_opt.linkedEditing || !isMarkupLanguage(m_lang->id) || event->text().isEmpty() || textCursor().hasSelection()) {
		return;
	}
	// Caret in the name of an opening tag: remember its closing tag.
	const QTextCursor c = textCursor();
	const QString line = c.block().text();
	int start = c.positionInBlock();
	while (start > 0 && isNameChar(line.at(start - 1))) {
		--start;
	}
	if (start == 0 || line.at(start - 1) != QLatin1Char('<')) {
		return;
	}
	int end = c.positionInBlock();
	while (end < line.size() && isNameChar(line.at(end))) {
		++end;
	}
	TagPair pair;
	const int lt = c.block().position() + start - 1;
	if (!findTagPair(lt + 1, &pair) || pair.openStart != lt || pair.closeStart < 0) {
		return;
	}
	m_linkedTag.active = true;
	m_linkedTag.open = QTextCursor(document());
	m_linkedTag.open.setPosition(lt);
	m_linkedTag.close = QTextCursor(document());
	m_linkedTag.close.setPosition(pair.closeStart + 2);
	m_linkedTag.oldName = pair.name;
}

void CodeEditor::htmlAfterKey(const QString &typed)
{
	if (isReadOnly() || !isMarkupLanguage(m_lang->id)) {
		return;
	}
	if (m_linkedTag.active) {
		m_linkedTag.active = false;
		const int lt = m_linkedTag.open.position();
		const QTextBlock block = document()->findBlock(lt);
		const QString line = block.text();
		int i = lt - block.position() + 1;
		const int from = i;
		while (i < line.size() && isNameChar(line.at(i))) {
			++i;
		}
		const QString name = line.mid(from, i - from);
		if (name != m_linkedTag.oldName && !name.isEmpty()) {
			QTextCursor close(document());
			close.setPosition(m_linkedTag.close.position());
			close.setPosition(m_linkedTag.close.position() + int(m_linkedTag.oldName.size()), QTextCursor::KeepAnchor);
			if (close.selectedText() == m_linkedTag.oldName) {
				close.joinPreviousEditBlock();
				close.insertText(name);
				close.endEditBlock();
			}
		}
	}
	if (!m_opt.autoCloseTags || typed.size() != 1) {
		return;
	}
	QTextCursor c = textCursor();
	const QString before = c.block().text().left(c.positionInBlock());
	const QString after = c.block().text().mid(c.positionInBlock());
	if (typed == QLatin1String(">")) {
		static const QRegularExpression open(QStringLiteral("<([A-Za-z][\\w:.-]*)(?:\\s(?:\"[^\"]*\"|'[^']*'|[^'\"<>])*)?>$"));
		const QRegularExpressionMatch m = open.match(before);
		if (!m.hasMatch() || before.endsWith(QLatin1String("/>")) || isVoidElement(m.captured(1))) {
			return;
		}
		const QString closing = QStringLiteral("</") + m.captured(1) + QLatin1Char('>');
		if (after.startsWith(closing)) {
			return;
		}
		const int pos = c.position();
		c.joinPreviousEditBlock();
		c.insertText(closing);
		c.endEditBlock();
		c.setPosition(pos);
		setTextCursor(c);
	} else if (typed == QLatin1String("/") && before.endsWith(QLatin1String("</"))) {
		// Finish the closing tag of the innermost open element.
		TagPair pair;
		const QString text = toPlainText().left(c.position() - 2);
		static const QRegularExpression tagRe(QStringLiteral("<(/?)([A-Za-z][\\w:.-]*)(?:\"[^\"]*\"|'[^']*'|[^'\">])*?(/?)>"));
		QStringList stack;
		auto it = tagRe.globalMatch(text);
		while (it.hasNext()) {
			const QRegularExpressionMatch m = it.next();
			const QString name = m.captured(2);
			if (!m.captured(1).isEmpty()) {
				const int at = int(stack.lastIndexOf(name));
				if (at >= 0) {
					stack.erase(stack.begin() + at, stack.end());
				}
			} else if (m.captured(3).isEmpty() && !isVoidElement(name)) {
				stack << name;
			}
		}
		Q_UNUSED(pair)
		if (stack.isEmpty()) {
			return;
		}
		c.joinPreviousEditBlock();
		c.insertText(stack.last() + (after.startsWith(QLatin1Char('>')) ? QString() : QStringLiteral(">")));
		c.endEditBlock();
		setTextCursor(c);
	}
}

// ---------------------------------------------------------------------------
// Decorations: colors, trailing whitespace, TODO keywords
// ---------------------------------------------------------------------------

void CodeEditor::pickColorAtCursor()
{
	if (isReadOnly()) {
		return;
	}
	const QRegularExpression &colorRe = CssColor::pattern();
	const QTextCursor c = textCursor();
	const QString line = c.block().text();
	QRegularExpressionMatch found;
	auto it = colorRe.globalMatch(line);
	while (it.hasNext()) {
		const QRegularExpressionMatch m = it.next();
		if (m.capturedStart() <= c.positionInBlock() && c.positionInBlock() <= m.capturedEnd()) {
			found = m;
			break;
		}
	}
	const QColor initial = found.hasMatch() ? CssColor::parse(found.captured()) : QColor(Qt::white);
	const QColor picked = ColorPicker::getColor(initial.isValid() ? initial : QColor(Qt::white), this);
	if (!picked.isValid()) {
		return;
	}
	// Written the way the code under the cursor was (hex, rgb(), hsl()); a new code is hex.
	const QString text = CssColor::format(picked, found.hasMatch() ? found.captured() : QStringLiteral("#000000"));
	QTextCursor edit = textCursor();
	if (found.hasMatch()) {
		edit.setPosition(c.block().position() + found.capturedStart());
		edit.setPosition(c.block().position() + found.capturedEnd(), QTextCursor::KeepAnchor);
	}
	edit.insertText(text);
	setTextCursor(edit);
}

int CodeEditor::colorSwatchAt(const QPoint &viewportPos) const
{
	for (int i = 0; i < m_colorSwatches.size(); ++i) {
		if (m_colorSwatches.at(i).rect.contains(viewportPos)) {
			return i;
		}
	}
	return -1;
}

// Opens the color picker for a color code; the code follows the picker while you drag and
// keeps its notation (#abc, rgb(), hsl() …). Cancel puts the old code back.
void CodeEditor::editColorCode(int start, int length)
{
	if (isReadOnly()) {
		return;
	}
	QTextCursor range(document());
	range.setPosition(start);
	range.setPosition(start + length, QTextCursor::KeepAnchor);
	const QString original = range.selectedText();
	const QColor initial = CssColor::parse(original);
	if (!initial.isValid()) {
		return;
	}
	auto current = std::make_shared<QTextCursor>(range);
	auto changed = std::make_shared<bool>(false);
	const auto apply = [this, current, changed, original](const QColor &color) {
		const QString code = CssColor::format(color, original);
		if (code == current->selectedText()) {
			return;
		}
		const int from = current->selectionStart();
		if (*changed) {
			current->joinPreviousEditBlock(); // the whole pick is one undo step
		} else {
			current->beginEditBlock();
		}
		current->insertText(code);
		current->endEditBlock();
		*changed = true;
		current->setPosition(from);
		current->setPosition(from + int(code.size()), QTextCursor::KeepAnchor);
	};
	const QColor picked = ColorPicker::getColor(initial, this, tr("Color"), apply);
	if (picked.isValid()) {
		apply(picked);
	} else if (*changed) {
		const int from = current->selectionStart();
		current->joinPreviousEditBlock();
		current->insertText(original);
		current->endEditBlock();
		current->setPosition(from);
	}
	setFocus();
}

void CodeEditor::paintTextDecorations(QPainter &p, const QRect &area, bool under)
{
	if (!under) {
		m_colorSwatches.clear();
	}
	if (!m_opt.colorDecorators && !m_opt.trailingWhitespace && !m_opt.highlightTodo) {
		return;
	}
	const Theme &t = RYTE_THEME.theme();
	const QPointF offset = contentOffset();
	static const QRegularExpression todoRe(QStringLiteral("(?://|#|/\\*|\\*|--|<!--|;)\\s*.*?\\b(TODO|FIXME|HACK|XXX|BUG|NOTE)\\b"));
	const int cursorLine = textCursor().blockNumber();
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	for (QTextBlock block = firstVisibleBlock(); block.isValid(); block = block.next()) {
		const QRectF rect = blockBoundingGeometry(block).translated(offset);
		if (rect.top() > area.bottom()) {
			break;
		}
		if (!block.isVisible() || !block.layout() || rect.bottom() < area.top()) {
			continue;
		}
		QTextLayout *layout = block.layout();
		const QString text = block.text();
		const auto spanRect = [&](int from, int to) {
			const QTextLine a = layout->lineForTextPosition(from);
			if (!a.isValid()) {
				return QRectF();
			}
			const qreal x1 = a.cursorToX(from);
			const qreal x2 = a.cursorToX(to);
			return QRectF(rect.left() + x1, rect.top() + a.y(), x2 - x1, a.height());
		};
		if (under && m_opt.trailingWhitespace && block.blockNumber() != cursorLine && !text.isEmpty() && text.back().isSpace()) {
			int i = int(text.size());
			while (i > 0 && text.at(i - 1).isSpace()) {
				--i;
			}
			if (i > 0 || !Settings::boolValue("editor.trailingWhitespace.ignoreBlankLines")) {
				QColor bg = t.color("error");
				bg.setAlpha(60);
				p.fillRect(spanRect(i, int(text.size())), bg);
			}
		}
		if (under && m_opt.highlightTodo) {
			const QRegularExpressionMatch m = todoRe.match(text);
			if (m.hasMatch()) {
				QColor bg = m.captured(1) == QLatin1String("NOTE") ? t.color("info") : t.color("warning");
				bg.setAlpha(70);
				QPainterPath path;
				path.addRoundedRect(spanRect(int(m.capturedStart(1)), int(m.capturedEnd(1))).adjusted(-1, 1, 1, -1), 3, 3);
				p.fillPath(path, bg);
			}
		}
		if (!under && m_opt.colorDecorators && text.size() < 2000) {
			const qreal swatchWidth = m_highlighter ? m_highlighter->colorSwatchWidth() : 0;
			auto it = CssColor::pattern().globalMatch(text);
			while (it.hasNext()) {
				const QRegularExpressionMatch m = it.next();
				const QColor color = CssColor::parse(m.captured());
				if (!color.isValid()) {
					continue;
				}
				// A swatch in the room CodeHighlighter left before the code, like VS Code.
				const QTextLine line = layout->lineForTextPosition(int(m.capturedStart()));
				if (swatchWidth > 0 && m.capturedStart() > 0 && line.isValid()) {
					const qreal size = swatchWidth - 8;
					const qreal x = rect.left() + line.cursorToX(int(m.capturedStart())) - size - 4;
					const QRectF box(x, rect.top() + line.y() + (line.height() - size) / 2, size, size);
					// Checkerboard under see-through colors.
					if (color.alpha() < 255) {
						p.fillRect(box, Qt::white);
						const qreal half = size / 2;
						p.fillRect(QRectF(box.left(), box.top(), half, half), QColor(0xcc, 0xcc, 0xcc));
						p.fillRect(QRectF(box.left() + half, box.top() + half, half, half), QColor(0xcc, 0xcc, 0xcc));
					}
					p.fillRect(box, color);
					QColor edge = t.color("textMuted");
					edge.setAlpha(150);
					p.setPen(QPen(edge, 1));
					p.setBrush(Qt::NoBrush);
					p.drawRect(box.adjusted(0.5, 0.5, -0.5, -0.5));
					m_colorSwatches << ColorSwatch { box.adjusted(-2, -2, 2, 2), block.position() + int(m.capturedStart()), int(m.capturedLength()) };
					continue;
				}
				// A thick underline in the color, outlined so dark colors show on a dark theme.
				const QRectF r = spanRect(int(m.capturedStart()), int(m.capturedEnd()));
				const QRectF bar(r.left(), r.bottom() - 3, r.width(), 3);
				QPainterPath path;
				path.addRoundedRect(bar, 1.5, 1.5);
				p.fillPath(path, color);
				QColor edge = t.color("textMuted");
				edge.setAlpha(80);
				p.setPen(QPen(edge, 0.6));
				p.drawPath(path);
			}
		}
	}
	p.restore();
}

QColor CodeEditor::guideColor(int level, const QColor &base) const
{
	if (!m_opt.rainbowGuides) {
		return base;
	}
	static const QColor palette[] = { QColor("#ffd700"), QColor("#da70d6"), QColor("#179fff"), QColor("#3ec46d"), QColor("#ff8c42"), QColor("#4fd1c5") };
	QColor c = palette[qMax(0, level) % 6];
	c.setAlpha(RYTE_THEME.theme().dark ? 70 : 110);
	return c;
}
