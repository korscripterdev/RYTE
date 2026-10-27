// Convenience edits and moves, part 3: cycling quotes, changing the brackets or quotes
// around the cursor, toggling values, surround templates, keyboard macros, subword moves,
// scrolling without moving the cursor, fold levels, focus mode, number hovers, code images
// and named bookmarks.

#include "editor/CodeEditor.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"

#include <QDateTime>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextDocument>

#include <climits>

namespace {

bool isWordCharacter(QChar ch)
{
	return ch.isLetterOrNumber() || ch == QLatin1Char('_');
}

QString leadingWhitespace(const QString &text)
{
	int n = 0;
	while (n < text.size() && (text[n] == QLatin1Char(' ') || text[n] == QLatin1Char('\t'))) {
		++n;
	}
	return text.left(n);
}

// Text that goes into a snippet body literally.
QString escapeSnippet(QString text)
{
	text.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
	text.replace(QLatin1Char('$'), QStringLiteral("\\$"));
	text.replace(QLatin1Char('}'), QStringLiteral("\\}"));
	return text;
}

// Same spelling style as the word that is replaced: TRUE → FALSE, True → False.
QString matchCase(const QString &word, const QString &like)
{
	if (like.size() > 1 && like == like.toUpper() && like != like.toLower()) {
		return word.toUpper();
	}
	if (!like.isEmpty() && like.at(0).isUpper()) {
		return word.left(1).toUpper() + word.mid(1);
	}
	return word;
}

// Keyboard macros are shared by every editor, like VS Code's single recording.
struct MacroStep
{
	int key = 0;
	Qt::KeyboardModifiers modifiers;
	QString text;
	bool commit = false; // text committed by an input method (Korean, Japanese …)
};
QList<MacroStep> g_macro;
QList<MacroStep> g_recording;
bool g_recordingOn = false;

} // namespace

// ---------------------------------------------------------------------------
// Quotes and surrounding pairs
// ---------------------------------------------------------------------------

bool CodeEditor::quotesAround(int start, int end, int *open, int *close, bool strict) const
{
	const QTextBlock block = document()->findBlock(start);
	if (block != document()->findBlock(end)) {
		return false;
	}
	const QString line = block.text();
	const int s = start - block.position();
	const int e = end - block.position();
	int from = -1;
	QChar quote;
	for (int i = 0; i < line.size(); ++i) {
		const QChar ch = line[i];
		if (from >= 0) {
			if (ch == QLatin1Char('\\')) {
				++i;
				continue;
			}
			if (ch != quote) {
				continue;
			}
			const bool inside = strict ? (from < s && i >= e) : (from <= s && i + 1 >= e);
			if (inside) {
				*open = block.position() + from;
				*close = block.position() + i;
				return true;
			}
			from = -1;
		} else if (ch == QLatin1Char('"') || ch == QLatin1Char('\'') || ch == QLatin1Char('`')) {
			// An apostrophe inside a word (don't, it's) does not open a string.
			if (ch == QLatin1Char('\'') && i > 0 && line[i - 1].isLetter() && i + 1 < line.size() && line[i + 1].isLetter()) {
				continue;
			}
			quote = ch;
			from = i;
		}
	}
	return false;
}

bool CodeEditor::pairAround(int start, int end, int *open, int *close, bool strict) const
{
	int bo = -1;
	int bc = -1;
	int qo = -1;
	int qc = -1;
	const bool brackets = enclosingBrackets(start, end, &bo, &bc);
	const bool quotes = quotesAround(start, end, &qo, &qc, strict);
	if (!brackets && !quotes) {
		return false;
	}
	// The innermost of the two.
	if (quotes && (!brackets || qo > bo)) {
		*open = qo;
		*close = qc;
	} else {
		*open = bo;
		*close = bc;
	}
	return true;
}

void CodeEditor::cycleQuotes()
{
	if (isReadOnly()) {
		return;
	}
	const QTextCursor c = textCursor();
	int open = 0;
	int close = 0;
	if (!quotesAround(c.selectionStart(), c.selectionEnd(), &open, &close)) {
		emit statusMessage(tr("Put the cursor inside a quoted string"));
		return;
	}
	static const QStringList backtickLanguages = { QStringLiteral("javascript"), QStringLiteral("javascriptreact"), QStringLiteral("typescript"),
		QStringLiteral("typescriptreact"), QStringLiteral("vue"), QStringLiteral("svelte"), QStringLiteral("go"), QStringLiteral("markdown"),
		QStringLiteral("shellscript"), QStringLiteral("zsh") };
	const QString order = backtickLanguages.contains(m_lang->id) ? QStringLiteral("'\"`") : QStringLiteral("'\"");
	const QTextBlock block = document()->findBlock(open);
	const QString line = block.text();
	const QChar old = line[open - block.position()];
	const qsizetype index = order.indexOf(old);
	const QChar next = order[(index + 1) % order.size()];
	const QString inner = line.mid(open - block.position() + 1, close - open - 1);
	// The old quote no longer needs a backslash, the new one does.
	QString converted;
	for (int i = 0; i < inner.size(); ++i) {
		const QChar ch = inner[i];
		if (ch == QLatin1Char('\\') && i + 1 < inner.size()) {
			if (inner[i + 1] == old) {
				converted += old;
			} else {
				converted += ch;
				converted += inner[i + 1];
			}
			++i;
		} else if (ch == next) {
			converted += QLatin1Char('\\');
			converted += ch;
		} else {
			converted += ch;
		}
	}
	const int caret = c.position() - open;
	QTextCursor edit(document());
	edit.setPosition(open);
	edit.setPosition(close + 1, QTextCursor::KeepAnchor);
	edit.insertText(next + converted + next);
	QTextCursor after(document());
	after.setPosition(qMin(open + caret, open + int(converted.size()) + 1));
	setTextCursor(after);
}

QString CodeEditor::surroundingPair() const
{
	const QTextCursor c = textCursor();
	int open = 0;
	int close = 0;
	if (!pairAround(c.selectionStart(), c.selectionEnd(), &open, &close)) {
		return QString();
	}
	return QString(document()->characterAt(open)) + document()->characterAt(close);
}

bool CodeEditor::changeSurroundingPair(const QString &pair)
{
	if (isReadOnly()) {
		return false;
	}
	const QTextCursor c = textCursor();
	int open = 0;
	int close = 0;
	if (!pairAround(c.selectionStart(), c.selectionEnd(), &open, &close)) {
		emit statusMessage(tr("There are no brackets or quotes around the cursor"));
		return false;
	}
	QTextCursor edit(document());
	edit.beginEditBlock();
	// The closing one first, so the opening position stays where it is.
	edit.setPosition(close);
	edit.setPosition(close + 1, QTextCursor::KeepAnchor);
	edit.insertText(pair.size() == 2 ? QString(pair.at(1)) : QString());
	edit.setPosition(open);
	edit.setPosition(open + 1, QTextCursor::KeepAnchor);
	edit.insertText(pair.size() == 2 ? QString(pair.at(0)) : QString());
	edit.endEditBlock();
	return true;
}

void CodeEditor::selectInsidePair()
{
	QTextCursor c = textCursor();
	int open = 0;
	int close = 0;
	const int s = c.selectionStart();
	const int e = c.selectionEnd();
	if (!pairAround(s, e, &open, &close)) {
		emit statusMessage(tr("There are no brackets or quotes around the cursor"));
		return;
	}
	QTextCursor result(document());
	if (s == open + 1 && e == close) {
		// Already the inside: take the pair too.
		result.setPosition(open);
		result.setPosition(close + 1, QTextCursor::KeepAnchor);
	} else if (s == open && e == close + 1) {
		// Already the whole pair: the inside of the next one out.
		if (!pairAround(open, close + 1, &open, &close, true)) {
			return;
		}
		result.setPosition(open + 1);
		result.setPosition(close, QTextCursor::KeepAnchor);
	} else {
		result.setPosition(open + 1);
		result.setPosition(close, QTextCursor::KeepAnchor);
	}
	setTextCursor(result);
}

// ---------------------------------------------------------------------------
// Toggle value, duplicate and comment, surround with
// ---------------------------------------------------------------------------

void CodeEditor::toggleValue()
{
	if (isReadOnly()) {
		return;
	}
	QTextCursor c = textCursor();
	const QTextBlock block = c.block();
	const QString line = block.text();
	const int col = c.positionInBlock();
	// Operators at the cursor: the longer ones first, so "===" is not read as "==".
	static const QList<QPair<QString, QString>> operators = {
		{ QStringLiteral("==="), QStringLiteral("!==") }, { QStringLiteral("!=="), QStringLiteral("===") },
		{ QStringLiteral("=="), QStringLiteral("!=") }, { QStringLiteral("!="), QStringLiteral("==") },
		{ QStringLiteral("&&"), QStringLiteral("||") }, { QStringLiteral("||"), QStringLiteral("&&") },
		{ QStringLiteral("<="), QStringLiteral(">=") }, { QStringLiteral(">="), QStringLiteral("<=") },
		{ QStringLiteral("+="), QStringLiteral("-=") }, { QStringLiteral("-="), QStringLiteral("+=") },
		{ QStringLiteral("++"), QStringLiteral("--") }, { QStringLiteral("--"), QStringLiteral("++") },
	};
	static const QString operatorChars = QStringLiteral("=!<>&|+-");
	if (!c.hasSelection()) {
		for (const auto &op : operators) {
			const int n = int(op.first.size());
			for (int st = qMax(0, col - n); st <= col && st + n <= line.size(); ++st) {
				if (line.mid(st, n) != op.first) {
					continue;
				}
				if ((st > 0 && operatorChars.contains(line[st - 1])) || (st + n < line.size() && operatorChars.contains(line[st + n]))) {
					continue;
				}
				QTextCursor edit(block);
				edit.setPosition(block.position() + st);
				edit.setPosition(block.position() + st + n, QTextCursor::KeepAnchor);
				edit.insertText(op.second);
				return;
			}
		}
	}
	// Words: the built-in cycles, then the user's ("a,b" or "a,b,c").
	static const QStringList builtIn = {
		QStringLiteral("true,false"), QStringLiteral("yes,no"), QStringLiteral("on,off"), QStringLiteral("enable,disable"),
		QStringLiteral("enabled,disabled"), QStringLiteral("show,hide"), QStringLiteral("visible,hidden"), QStringLiteral("open,close"),
		QStringLiteral("opened,closed"), QStringLiteral("left,right"), QStringLiteral("top,bottom"), QStringLiteral("up,down"),
		QStringLiteral("width,height"), QStringLiteral("min,max"), QStringLiteral("minimum,maximum"), QStringLiteral("first,last"),
		QStringLiteral("start,stop"), QStringLiteral("begin,end"), QStringLiteral("before,after"), QStringLiteral("get,set"),
		QStringLiteral("add,remove"), QStringLiteral("public,protected,private"), QStringLiteral("push,pop"), QStringLiteral("read,write"),
		QStringLiteral("lock,unlock"), QStringLiteral("light,dark"), QStringLiteral("horizontal,vertical"), QStringLiteral("row,column"),
		QStringLiteral("rows,columns"), QStringLiteral("in,out"), QStringLiteral("input,output"), QStringLiteral("prev,next"),
		QStringLiteral("previous,next"), QStringLiteral("asc,desc"), QStringLiteral("ascending,descending"), QStringLiteral("increase,decrease"),
		QStringLiteral("increment,decrement"), QStringLiteral("inc,dec"), QStringLiteral("load,save"), QStringLiteral("success,failure"),
		QStringLiteral("allow,deny"), QStringLiteral("accept,reject"), QStringLiteral("and,or"), QStringLiteral("let,const"),
		QStringLiteral("참,거짓"), QStringLiteral("예,아니요"),
	};
	QTextCursor range = c;
	QString word = c.hasSelection() ? c.selectedText() : wordUnderCursor(&range);
	if (word.isEmpty()) {
		emit statusMessage(tr("Nothing to toggle here (true/false, on/off, == / != …)"));
		return;
	}
	const QStringList cycles = Settings::listValue("editor.toggleValues") + builtIn;
	for (const QString &cycle : cycles) {
		const QStringList values = cycle.split(QLatin1Char(','), Qt::SkipEmptyParts);
		for (int i = 0; i < values.size(); ++i) {
			if (values.at(i).trimmed().compare(word, Qt::CaseInsensitive) == 0) {
				const QString next = values.at((i + 1) % values.size()).trimmed();
				const int start = range.selectionStart();
				range.insertText(matchCase(next, word));
				QTextCursor after(document());
				after.setPosition(start);
				after.setPosition(start + int(next.size()), QTextCursor::KeepAnchor);
				setTextCursor(c.hasSelection() ? after : QTextCursor(range));
				return;
			}
		}
	}
	emit statusMessage(tr("Nothing to toggle here (true/false, on/off, == / != …)"));
}

void CodeEditor::duplicateAndComment()
{
	if (isReadOnly()) {
		return;
	}
	const QTextCursor c = textCursor();
	QTextBlock first = document()->findBlock(c.selectionStart());
	QTextBlock last = document()->findBlock(c.selectionEnd());
	if (c.hasSelection() && last != first && c.selectionEnd() == last.position()) {
		last = last.previous();
	}
	QStringList lines;
	for (QTextBlock b = first; b.isValid(); b = b.next()) {
		lines << b.text();
		if (b == last) {
			break;
		}
	}
	const QString token = m_lang->lineComments.value(0).trimmed();
	QStringList commented;
	if (!token.isEmpty()) {
		// The comment goes at the smallest indentation, like Toggle Line Comment.
		int column = INT_MAX;
		for (const QString &l : std::as_const(lines)) {
			if (!l.trimmed().isEmpty()) {
				column = qMin(column, int(leadingWhitespace(l).size()));
			}
		}
		const QString mark = token + (m_opt.commentSpace ? QStringLiteral(" ") : QString());
		for (const QString &l : std::as_const(lines)) {
			commented << (l.trimmed().isEmpty() ? l : l.left(column) + mark + l.mid(column));
		}
	} else if (!m_lang->blockCommentStart.isEmpty()) {
		commented = lines;
		const QString indent = leadingWhitespace(commented.first());
		commented.first() = indent + m_lang->blockCommentStart + QLatin1Char(' ') + commented.first().mid(indent.size());
		commented.last() += QLatin1Char(' ') + m_lang->blockCommentEnd;
	} else {
		commented = lines;
	}
	const QString before = commented.join(QLatin1Char('\n'));
	const int shift = int(before.size()) + 1;
	const int anchor = c.anchor() + shift;
	const int position = c.position() + shift;
	QTextCursor edit(document());
	edit.beginEditBlock();
	edit.setPosition(first.position());
	edit.insertText(before + QLatin1Char('\n'));
	edit.endEditBlock();
	QTextCursor after(document());
	after.setPosition(anchor);
	after.setPosition(position, QTextCursor::KeepAnchor);
	setTextCursor(after);
}

QList<CodeEditor::SurroundTemplate> CodeEditor::surroundTemplates() const
{
	const QString id = m_lang->id;
	QList<SurroundTemplate> list;
	const auto add = [&list](const QString &name, const QString &body) { list << SurroundTemplate { name, body }; };
	static const QStringList braceLanguages = { QStringLiteral("c"), QStringLiteral("cpp"), QStringLiteral("objective-c"), QStringLiteral("objective-cpp"),
		QStringLiteral("csharp"), QStringLiteral("java"), QStringLiteral("kotlin"), QStringLiteral("groovy"), QStringLiteral("javascript"),
		QStringLiteral("javascriptreact"), QStringLiteral("typescript"), QStringLiteral("typescriptreact"), QStringLiteral("dart"), QStringLiteral("php"),
		QStringLiteral("scala"), QStringLiteral("swift"), QStringLiteral("rust"), QStringLiteral("go"), QStringLiteral("zig") };
	if (braceLanguages.contains(id)) {
		const bool parens = id != QLatin1String("go") && id != QLatin1String("rust") && id != QLatin1String("swift");
		const QString cond = parens ? QStringLiteral("(${1:condition})") : QStringLiteral("${1:condition}");
		add(QStringLiteral("if"), QStringLiteral("if %1 {\n$SEL\n}$0").arg(cond));
		add(QStringLiteral("if … else"), QStringLiteral("if %1 {\n$SEL\n} else {\n\t$0\n}").arg(cond));
		if (id == QLatin1String("go")) {
			add(QStringLiteral("for"), QStringLiteral("for ${1:i := 0; i < n; i++} {\n$SEL\n}$0"));
		} else if (id == QLatin1String("rust")) {
			add(QStringLiteral("for"), QStringLiteral("for ${1:item} in ${2:items} {\n$SEL\n}$0"));
			add(QStringLiteral("loop"), QStringLiteral("loop {\n$SEL\n}$0"));
		} else if (id == QLatin1String("swift")) {
			add(QStringLiteral("for"), QStringLiteral("for ${1:item} in ${2:items} {\n$SEL\n}$0"));
		} else if (id.startsWith(QLatin1String("javascript")) || id.startsWith(QLatin1String("typescript"))) {
			add(QStringLiteral("for … of"), QStringLiteral("for (const ${1:item} of ${2:items}) {\n$SEL\n}$0"));
		} else if (id == QLatin1String("kotlin")) {
			add(QStringLiteral("for"), QStringLiteral("for (${1:item} in ${2:items}) {\n$SEL\n}$0"));
		} else {
			add(QStringLiteral("for"), QStringLiteral("for (${1:int i = 0; i < n; ++i}) {\n$SEL\n}$0"));
		}
		if (id != QLatin1String("rust")) {
			add(QStringLiteral("while"), QStringLiteral("while %1 {\n$SEL\n}$0").arg(cond));
		}
		if (id == QLatin1String("cpp") || id == QLatin1String("objective-cpp")) {
			add(QStringLiteral("try … catch"), QStringLiteral("try {\n$SEL\n} catch (${1:const std::exception &e}) {\n\t$0\n}"));
		} else if (id == QLatin1String("java") || id == QLatin1String("groovy") || id == QLatin1String("scala")) {
			add(QStringLiteral("try … catch"), QStringLiteral("try {\n$SEL\n} catch (${1:Exception e}) {\n\t$0\n}"));
		} else if (id == QLatin1String("csharp")) {
			add(QStringLiteral("try … catch"), QStringLiteral("try\n{\n$SEL\n}\ncatch (${1:Exception ex})\n{\n\t$0\n}"));
		} else if (id == QLatin1String("kotlin")) {
			add(QStringLiteral("try … catch"), QStringLiteral("try {\n$SEL\n} catch (${1:e: Exception}) {\n\t$0\n}"));
		} else if (id == QLatin1String("swift")) {
			add(QStringLiteral("do … catch"), QStringLiteral("do {\n$SEL\n} catch {\n\t$0\n}"));
		} else if (id == QLatin1String("dart")) {
			add(QStringLiteral("try … catch"), QStringLiteral("try {\n$SEL\n} catch (${1:e}) {\n\t$0\n}"));
		} else if (id == QLatin1String("php")) {
			add(QStringLiteral("try … catch"), QStringLiteral("try {\n$SEL\n} catch (${1:\\\\Exception \\$e}) {\n\t$0\n}"));
		} else if (id.startsWith(QLatin1String("javascript")) || id.startsWith(QLatin1String("typescript"))) {
			add(QStringLiteral("try … catch"), QStringLiteral("try {\n$SEL\n} catch (${1:error}) {\n\t$0\n}"));
		}
		add(QStringLiteral("{ }"), QStringLiteral("{\n$SEL\n}$0"));
		if (id == QLatin1String("cpp") || id == QLatin1String("c")) {
			add(QStringLiteral("#if 0"), QStringLiteral("#if ${1:0}\n$SELRAW\n#endif$0"));
			add(QStringLiteral("#pragma region"), QStringLiteral("#pragma region ${1:name}\n$SELRAW\n#pragma endregion$0"));
		} else if (id == QLatin1String("csharp")) {
			add(QStringLiteral("#region"), QStringLiteral("#region ${1:name}\n$SELRAW\n#endregion$0"));
		} else if (id.startsWith(QLatin1String("javascript")) || id.startsWith(QLatin1String("typescript"))) {
			add(QStringLiteral("#region"), QStringLiteral("// #region ${1:name}\n$SELRAW\n// #endregion$0"));
			add(QStringLiteral("function"), QStringLiteral("function ${1:name}(${2}) {\n$SEL\n}$0"));
		}
	} else if (id == QLatin1String("python")) {
		add(QStringLiteral("if"), QStringLiteral("if ${1:condition}:\n$SEL\n$0"));
		add(QStringLiteral("if … else"), QStringLiteral("if ${1:condition}:\n$SEL\nelse:\n\t${0:pass}"));
		add(QStringLiteral("for"), QStringLiteral("for ${1:item} in ${2:items}:\n$SEL\n$0"));
		add(QStringLiteral("while"), QStringLiteral("while ${1:condition}:\n$SEL\n$0"));
		add(QStringLiteral("try … except"), QStringLiteral("try:\n$SEL\nexcept ${1:Exception} as ${2:e}:\n\t${0:raise}"));
		add(QStringLiteral("with"), QStringLiteral("with ${1:open(path)} as ${2:f}:\n$SEL\n$0"));
		add(QStringLiteral("def"), QStringLiteral("def ${1:name}(${2}):\n$SEL\n$0"));
	} else if (id == QLatin1String("shellscript") || id == QLatin1String("zsh")) {
		add(QStringLiteral("if"), QStringLiteral("if [ ${1:condition} ]; then\n$SEL\nfi$0"));
		add(QStringLiteral("for"), QStringLiteral("for ${1:item} in ${2:list}; do\n$SEL\ndone$0"));
		add(QStringLiteral("while"), QStringLiteral("while ${1:condition}; do\n$SEL\ndone$0"));
		add(QStringLiteral("function"), QStringLiteral("${1:name}() {\n$SEL\n}$0"));
	} else if (id == QLatin1String("powershell")) {
		add(QStringLiteral("if"), QStringLiteral("if (${1:condition}) {\n$SEL\n}$0"));
		add(QStringLiteral("foreach"), QStringLiteral("foreach (${1:\\$item} in ${2:\\$items}) {\n$SEL\n}$0"));
		add(QStringLiteral("try … catch"), QStringLiteral("try {\n$SEL\n} catch {\n\t$0\n}"));
	} else if (id == QLatin1String("lua")) {
		add(QStringLiteral("if"), QStringLiteral("if ${1:condition} then\n$SEL\nend$0"));
		add(QStringLiteral("for"), QStringLiteral("for ${1:i = 1, n} do\n$SEL\nend$0"));
		add(QStringLiteral("function"), QStringLiteral("local function ${1:name}(${2})\n$SEL\nend$0"));
	} else if (id == QLatin1String("ruby")) {
		add(QStringLiteral("if"), QStringLiteral("if ${1:condition}\n$SEL\nend$0"));
		add(QStringLiteral("each"), QStringLiteral("${1:items}.each do |${2:item}|\n$SEL\nend$0"));
		add(QStringLiteral("begin … rescue"), QStringLiteral("begin\n$SEL\nrescue ${1:StandardError} => ${2:e}\n\t$0\nend"));
	} else if (m_lang->markup || id == QLatin1String("vue") || id == QLatin1String("svelte")) {
		add(QStringLiteral("<div>"), QStringLiteral("<${1:div}>\n$SEL\n</${1:div}>$0"));
		add(QStringLiteral("<span>"), QStringLiteral("<${1:span}>$SELRAW</${1:span}>$0"));
		add(QStringLiteral("<a>"), QStringLiteral("<a href=\"${1}\">$SELRAW</a>$0"));
		add(QStringLiteral("<!-- -->"), QStringLiteral("<!--\n$SELRAW\n-->$0"));
	} else if (id == QLatin1String("markdown")) {
		add(QStringLiteral("```"), QStringLiteral("```${1}\n$SELRAW\n```$0"));
		add(QStringLiteral("<details>"), QStringLiteral("<details>\n<summary>${1:Details}</summary>\n\n$SELRAW\n\n</details>$0"));
	} else if (id == QLatin1String("css") || id == QLatin1String("scss") || id == QLatin1String("less")) {
		add(QStringLiteral("@media"), QStringLiteral("@media (${1:max-width: 600px}) {\n$SEL\n}$0"));
		add(QStringLiteral("selector { }"), QStringLiteral("${1:.selector} {\n$SEL\n}$0"));
	}
	// Block comments work in every language that has them.
	if (!m_lang->blockCommentStart.isEmpty() && !m_lang->markup) {
		add(tr("Block Comment"), escapeSnippet(m_lang->blockCommentStart) + QStringLiteral("\n$SELRAW\n") + escapeSnippet(m_lang->blockCommentEnd) + QStringLiteral("$0"));
	}
	return list;
}

void CodeEditor::surroundWith(const SurroundTemplate &surround)
{
	if (isReadOnly()) {
		return;
	}
	const QTextCursor c = textCursor();
	QTextBlock first = document()->findBlock(c.selectionStart());
	QTextBlock last = document()->findBlock(c.selectionEnd());
	if (c.hasSelection() && last != first && c.selectionEnd() == last.position()) {
		last = last.previous();
	}
	const QString base = leadingWhitespace(first.text());
	QStringList inner;
	QStringList raw;
	for (QTextBlock b = first; b.isValid(); b = b.next()) {
		QString text = b.text();
		text = text.startsWith(base) ? text.mid(base.size()) : text.mid(leadingWhitespace(text).size());
		raw << escapeSnippet(text);
		inner << (text.isEmpty() ? QString() : QLatin1Char('\t') + escapeSnippet(text));
		if (b == last) {
			break;
		}
	}
	QString body = surround.body;
	body.replace(QStringLiteral("$SELRAW"), raw.join(QLatin1Char('\n')));
	body.replace(QStringLiteral("$SEL"), inner.join(QLatin1Char('\n')));
	// The snippet replaces the lines from the first one's indentation on (the cursor's block
	// gives the indentation of the snippet's other lines).
	QTextCursor range(document());
	range.setPosition(last.position() + last.length() - 1);
	range.setPosition(first.position() + int(base.size()), QTextCursor::KeepAnchor);
	setTextCursor(range);
	insertSnippet(body, 0);
}

// ---------------------------------------------------------------------------
// Keyboard macros
// ---------------------------------------------------------------------------

bool CodeEditor::toggleMacroRecording()
{
	if (!g_recordingOn) {
		g_recording.clear();
		g_recordingOn = true;
		return true;
	}
	g_recordingOn = false;
	if (!g_recording.isEmpty()) {
		g_macro = g_recording;
	}
	return false;
}

bool CodeEditor::isRecordingMacro()
{
	return g_recordingOn;
}

int CodeEditor::macroLength()
{
	return int(g_macro.size());
}

void CodeEditor::recordMacroKey(const QKeyEvent *event)
{
	if (!g_recordingOn || m_playingMacro) {
		return;
	}
	const int key = event->key();
	if (key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Meta || key == 0 || key == Qt::Key_unknown) {
		return;
	}
	g_recording << MacroStep { key, event->modifiers(), event->text(), false };
}

void CodeEditor::recordMacroText(const QString &text)
{
	if (g_recordingOn && !m_playingMacro && !text.isEmpty()) {
		g_recording << MacroStep { 0, Qt::NoModifier, text, true };
	}
}

void CodeEditor::playMacro()
{
	if (isReadOnly()) {
		return;
	}
	if (g_macro.isEmpty()) {
		emit statusMessage(tr("No macro yet: start recording, type in the editor, then stop recording."));
		return;
	}
	dismissSuggest();
	clearGhost();
	m_playingMacro = true;
	// One undo step for the whole replay.
	QTextCursor group(document());
	group.beginEditBlock();
	for (const MacroStep &step : std::as_const(g_macro)) {
		if (step.commit) {
			QInputMethodEvent ime;
			ime.setCommitString(step.text);
			inputMethodEvent(&ime);
		} else {
			QKeyEvent press(QEvent::KeyPress, step.key, step.modifiers, step.text);
			keyPressEvent(&press);
		}
		dismissSuggest();
	}
	group.endEditBlock();
	m_playingMacro = false;
	clearGhost();
}

// ---------------------------------------------------------------------------
// Moving: subwords, scrolling, the cursor line's place on screen
// ---------------------------------------------------------------------------

int CodeEditor::subwordBoundary(int position, bool forward) const
{
	const QTextBlock block = document()->findBlock(position);
	const QString text = block.text();
	int i = position - block.position();
	enum Kind { Space, Lower, Upper, Digit, Underscore, Other };
	const auto kind = [](QChar ch) {
		if (ch.isSpace()) {
			return Space;
		}
		if (ch == QLatin1Char('_')) {
			return Underscore;
		}
		if (ch.isDigit()) {
			return Digit;
		}
		if (ch.isUpper()) {
			return Upper;
		}
		if (ch.isLetter()) {
			return Lower; // lower case and letters without case (한글)
		}
		return Other;
	};
	if (forward) {
		if (i >= text.size()) {
			return block.next().isValid() ? block.next().position() : position;
		}
		while (i < text.size() && kind(text[i]) == Space) {
			++i;
		}
		if (i < text.size() && kind(text[i]) == Other) {
			while (i < text.size() && kind(text[i]) == Other) {
				++i;
			}
			return block.position() + i;
		}
		while (i < text.size() && kind(text[i]) == Underscore) {
			++i;
		}
		if (i < text.size()) {
			const Kind k = kind(text[i]);
			if (k == Upper) {
				int j = i;
				while (j < text.size() && kind(text[j]) == Upper) {
					++j;
				}
				if (j - i == 1) {
					// "Parser": one capital, then its lower case letters.
					while (j < text.size() && kind(text[j]) == Lower) {
						++j;
					}
				} else if (j < text.size() && kind(text[j]) == Lower) {
					--j; // "HTMLParser": stop before the "P" of "Parser"
				}
				i = j;
			} else if (k == Lower || k == Digit) {
				while (i < text.size() && kind(text[i]) == k) {
					++i;
				}
			}
		}
		return block.position() + i;
	}
	if (i <= 0) {
		return block.previous().isValid() ? block.previous().position() + block.previous().length() - 1 : position;
	}
	while (i > 0 && kind(text[i - 1]) == Space) {
		--i;
	}
	if (i > 0 && kind(text[i - 1]) == Other) {
		while (i > 0 && kind(text[i - 1]) == Other) {
			--i;
		}
		return block.position() + i;
	}
	while (i > 0 && kind(text[i - 1]) == Underscore) {
		--i;
	}
	if (i > 0) {
		const Kind k = kind(text[i - 1]);
		if (k == Lower) {
			while (i > 0 && kind(text[i - 1]) == Lower) {
				--i;
			}
			if (i > 0 && kind(text[i - 1]) == Upper) {
				--i; // the capital that starts the part
			}
		} else if (k == Upper || k == Digit) {
			while (i > 0 && kind(text[i - 1]) == k) {
				--i;
			}
		}
	}
	return block.position() + i;
}

void CodeEditor::moveSubword(bool forward, bool select)
{
	QTextCursor c = textCursor();
	c.setPosition(subwordBoundary(c.position(), forward), select ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
	setTextCursor(c);
}

void CodeEditor::deleteSubword(bool forward)
{
	if (isReadOnly()) {
		return;
	}
	QTextCursor c = textCursor();
	if (!c.hasSelection()) {
		c.setPosition(subwordBoundary(c.position(), forward), QTextCursor::KeepAnchor);
	}
	c.removeSelectedText();
	setTextCursor(c);
}

void CodeEditor::scrollByLines(int lines)
{
	QScrollBar *bar = verticalScrollBar();
	bar->setValue(bar->value() + lines);
	// The cursor stays on screen, like VS Code: it moves to the edge it would leave.
	const QTextCursor c = textCursor();
	if (c.hasSelection() || !m_extraCursors.isEmpty()) {
		return;
	}
	const QRect r = cursorRect();
	const int lineHeight = qMax(1, fontMetrics().lineSpacing());
	const int margin = (m_opt.surroundingLines + 1) * lineHeight;
	if (r.top() < 0 || r.bottom() > viewport()->height()) {
		const int y = r.top() < 0 ? margin - lineHeight / 2 : viewport()->height() - margin + lineHeight / 2;
		QTextCursor moved = cursorForPosition(QPoint(qMax(0, r.left()), qBound(0, y, viewport()->height() - 1)));
		setTextCursor(moved);
	}
}

void CodeEditor::cycleCursorLinePosition()
{
	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	m_cursorLinePosition = now - m_cursorLinePositionAt < 1500 ? (m_cursorLinePosition + 1) % 3 : 0;
	m_cursorLinePositionAt = now;
	if (m_cursorLinePosition == 0) {
		centerCursor();
		return;
	}
	const int lineHeight = qMax(1, fontMetrics().lineSpacing());
	const QRect r = cursorRect();
	QScrollBar *bar = verticalScrollBar();
	if (m_cursorLinePosition == 1) {
		bar->setValue(bar->value() + r.top() / lineHeight - m_opt.surroundingLines);
	} else {
		bar->setValue(bar->value() + (r.bottom() - viewport()->height()) / lineHeight + 1 + m_opt.surroundingLines);
	}
}

// ---------------------------------------------------------------------------
// Folding by level, comments and around the cursor
// ---------------------------------------------------------------------------

void CodeEditor::foldLevel(int level)
{
	QList<int> ends; // where the regions around the current line end
	QList<QTextBlock> targets;
	for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
		while (!ends.isEmpty() && b.blockNumber() > ends.last()) {
			ends.removeLast();
		}
		if (!isFoldable(b)) {
			continue;
		}
		const QTextBlock end = foldEnd(b);
		if (!end.isValid()) {
			continue;
		}
		if (ends.size() + 1 == level) {
			targets << b;
		}
		ends << end.blockNumber();
	}
	for (const QTextBlock &b : std::as_const(targets)) {
		if (!isFolded(b)) {
			toggleFold(b);
		}
	}
	if (targets.isEmpty()) {
		emit statusMessage(tr("Nothing is nested %n level(s) deep here", nullptr, level));
	}
}

void CodeEditor::foldBlockComments()
{
	QStringList starts;
	if (!m_lang->blockCommentStart.isEmpty()) {
		starts << m_lang->blockCommentStart;
	}
	if (m_lang->id == QLatin1String("python")) {
		starts << QStringLiteral("\"\"\"") << QStringLiteral("'''");
	}
	int folded = 0;
	for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
		const QString text = b.text().trimmed();
		bool comment = false;
		for (const QString &s : std::as_const(starts)) {
			comment = comment || text.startsWith(s);
		}
		if (comment && b.isVisible() && !isFolded(b) && isFoldable(b)) {
			toggleFold(b);
			++folded;
		}
	}
	if (folded == 0) {
		emit statusMessage(tr("There are no block comments to fold"));
	}
}

void CodeEditor::foldAllExceptCursor()
{
	unfoldAll();
	const int line = textCursor().blockNumber();
	for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
		if (!b.isVisible() || isFolded(b) || !isFoldable(b)) {
			continue;
		}
		const QTextBlock end = foldEnd(b);
		if (!end.isValid() || (line >= b.blockNumber() && line <= end.blockNumber())) {
			continue; // the regions holding the cursor stay open
		}
		toggleFold(b);
	}
}

void CodeEditor::toggleFoldAtCursor()
{
	const int line = textCursor().blockNumber();
	QTextBlock b = textCursor().block();
	for (int guard = 0; b.isValid() && guard < 5000; b = b.previous(), ++guard) {
		const QTextBlock end = foldEnd(b);
		if (end.isValid() && end.blockNumber() >= line) {
			toggleFold(b);
			return;
		}
	}
}

void CodeEditor::goToEnclosingBlock()
{
	const QTextBlock current = textCursor().block();
	const int line = current.blockNumber();
	for (QTextBlock b = current.previous(); b.isValid() && line - b.blockNumber() < 20000; b = b.previous()) {
		if (!isFoldable(b)) {
			continue;
		}
		const QTextBlock end = foldEnd(b);
		if (end.isValid() && end.blockNumber() >= line) {
			QTextCursor c(b);
			c.movePosition(QTextCursor::NextCharacter, QTextCursor::MoveAnchor, int(leadingWhitespace(b.text()).size()));
			setTextCursor(c);
			ensureCursorVisible();
			return;
		}
	}
	// Without folding regions: the opening brace around the cursor.
	int open = 0;
	int close = 0;
	const int pos = textCursor().position();
	if (enclosingBrackets(pos, pos, &open, &close)) {
		QTextCursor c(document());
		c.setPosition(open);
		setTextCursor(c);
		ensureCursorVisible();
		return;
	}
	emit statusMessage(tr("The cursor is not inside a block"));
}

bool CodeEditor::goToChange(int direction)
{
	if (m_lineChanges.isEmpty()) {
		return false;
	}
	// The first line of each run of changed lines.
	QList<int> lines = m_lineChanges.keys();
	std::sort(lines.begin(), lines.end());
	QList<int> starts;
	for (int i = 0; i < lines.size(); ++i) {
		if (i == 0 || lines.at(i) != lines.at(i - 1) + 1) {
			starts << lines.at(i);
		}
	}
	const int line = textCursor().blockNumber();
	int target = direction > 0 ? starts.first() : starts.last();
	if (direction > 0) {
		for (int s : std::as_const(starts)) {
			if (s > line) {
				target = s;
				break;
			}
		}
	} else {
		// From inside a change, the start of the change before it.
		int currentStart = line;
		while (m_lineChanges.contains(currentStart - 1)) {
			--currentStart;
		}
		for (int i = int(starts.size()) - 1; i >= 0; --i) {
			if (starts.at(i) < (m_lineChanges.contains(line) ? currentStart : line)) {
				target = starts.at(i);
				break;
			}
		}
	}
	goToLine(target);
	return true;
}

bool CodeEditor::goToError(int direction)
{
	QList<LspDiagnostic> errors;
	for (const LspDiagnostic &d : std::as_const(m_diagnostics)) {
		if (d.severity == 1) {
			errors << d;
		}
	}
	if (errors.isEmpty()) {
		return false;
	}
	std::sort(errors.begin(), errors.end(), [](const LspDiagnostic &a, const LspDiagnostic &b) {
		return a.line != b.line ? a.line < b.line : a.character < b.character;
	});
	const int line = textCursor().blockNumber();
	LspDiagnostic target = direction > 0 ? errors.first() : errors.last();
	if (direction > 0) {
		for (const LspDiagnostic &d : std::as_const(errors)) {
			if (d.line > line) {
				target = d;
				break;
			}
		}
	} else {
		for (int i = int(errors.size()) - 1; i >= 0; --i) {
			if (errors.at(i).line < line) {
				target = errors.at(i);
				break;
			}
		}
	}
	goToLine(target.line, target.character);
	showProblemPeek(target);
	return true;
}

void CodeEditor::setCursors(const QList<QTextCursor> &cursors)
{
	if (cursors.isEmpty()) {
		return;
	}
	setTextCursor(cursors.first());
	m_extraCursors = cursors.mid(1);
	updateExtraSelections();
	viewport()->update();
	const QTextCursor c = textCursor();
	emit cursorInfoChanged(c.blockNumber() + 1, c.positionInBlock() + 1, int(c.selectedText().size()), cursorCount());
}

// ---------------------------------------------------------------------------
// Code image, focus mode, number hovers, named bookmarks, format on paste
// ---------------------------------------------------------------------------

QImage CodeEditor::codeImage(int start, int end) const
{
	const Theme &t = RYTE_THEME.theme();
	QTextDocument doc;
	doc.setDocumentMargin(0);
	doc.setDefaultFont(font());
	QString html = htmlForRange(start, end);
	// The window around the code is drawn below, not by the <pre>.
	html.replace(QStringLiteral(" padding:8px;"), QString());
	doc.setHtml(html);
	doc.setTextWidth(doc.idealWidth());
	const qreal pad = 28;
	const QSizeF size(doc.idealWidth() + 2 * pad, doc.size().height() + 2 * pad);
	const qreal ratio = 2.0;
	QImage image((size * ratio).toSize(), QImage::Format_ARGB32_Premultiplied);
	image.setDevicePixelRatio(ratio);
	image.fill(Qt::transparent);
	QPainter p(&image);
	p.setRenderHint(QPainter::Antialiasing);
	QPainterPath shape;
	shape.addRoundedRect(QRectF(QPointF(0, 0), size), 12, 12);
	p.fillPath(shape, t.color("editorBackground"));
	QColor border = t.color("editorText");
	border.setAlphaF(0.12);
	p.setPen(QPen(border, 1));
	p.drawPath(shape);
	p.translate(pad, pad);
	doc.drawContents(&p);
	p.end();
	return image;
}

bool CodeEditor::focusRange(int *firstLine, int *lastLine) const
{
	const QTextBlock current = textCursor().block();
	const bool prose = m_lang->id == QLatin1String("markdown") || m_lang->id == QLatin1String("plaintext") || m_lang->markup;
	if (!prose) {
		// The innermost block of three lines or more around the cursor.
		QTextBlock b = current;
		for (int guard = 0; b.isValid() && guard < 5000; b = b.previous(), ++guard) {
			const QTextBlock end = foldEnd(b);
			if (end.isValid() && end.blockNumber() >= current.blockNumber() && end.blockNumber() - b.blockNumber() >= 2) {
				*firstLine = b.blockNumber();
				*lastLine = end.blockNumber();
				// A "{" on a line of its own belongs to the line above (the function's signature).
				if (b.text().trimmed() == QLatin1String("{") && b.previous().isValid() && !b.previous().text().trimmed().isEmpty()) {
					*firstLine = b.previous().blockNumber();
				}
				// A fold keeps its closing "}" outside; the focus includes it.
				const QTextBlock after = end.next();
				const QString closing = after.text().trimmed();
				if (after.isValid() && !closing.isEmpty() && closing.size() <= 3 && !isWordCharacter(closing.at(0))) {
					*lastLine = after.blockNumber();
				}
				return true;
			}
		}
	}
	// The paragraph: lines up to the blank lines around the cursor.
	if (current.text().trimmed().isEmpty()) {
		*firstLine = *lastLine = current.blockNumber();
		return true;
	}
	QTextBlock a = current;
	while (a.previous().isValid() && !a.previous().text().trimmed().isEmpty()) {
		a = a.previous();
	}
	QTextBlock z = current;
	while (z.next().isValid() && !z.next().text().trimmed().isEmpty()) {
		z = z.next();
	}
	*firstLine = a.blockNumber();
	*lastLine = z.blockNumber();
	return true;
}

void CodeEditor::paintFocusDim(QPainter &p)
{
	if (!m_focusMode || !m_extraCursors.isEmpty()) {
		return;
	}
	int first = 0;
	int last = 0;
	if (!focusRange(&first, &last)) {
		return;
	}
	const QTextBlock a = document()->findBlockByNumber(first);
	const QTextBlock z = document()->findBlockByNumber(last);
	const qreal top = blockBoundingGeometry(a).translated(contentOffset()).top();
	const qreal bottom = blockBoundingGeometry(z).translated(contentOffset()).bottom();
	QColor dim = RYTE_THEME.theme().color("editorBackground");
	dim.setAlphaF(qBound(0.0, Settings::doubleValue("editor.focusMode.dimming"), 0.95));
	if (top > 0) {
		p.fillRect(QRectF(0, 0, viewport()->width(), top), dim);
	}
	if (bottom < viewport()->height()) {
		p.fillRect(QRectF(0, bottom, viewport()->width(), viewport()->height() - bottom), dim);
	}
}

QString CodeEditor::numberInfo(const QTextCursor &at) const
{
	const QString line = at.block().text();
	const int col = at.positionInBlock();
	const auto numberChar = [](QChar ch) { return ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('\''); };
	int s = col;
	int e = col;
	while (s > 0 && numberChar(line[s - 1])) {
		--s;
	}
	while (e < line.size() && numberChar(line[e])) {
		++e;
	}
	QString token = line.mid(s, e - s);
	if (token.isEmpty() || !token.at(0).isDigit() || (e < line.size() && line[e] == QLatin1Char('.'))
		|| (s > 0 && line[s - 1] == QLatin1Char('.'))) {
		return QString(); // not a number, or a decimal fraction
	}
	token.remove(QLatin1Char('_'));
	token.remove(QLatin1Char('\''));
	static const QRegularExpression re(QStringLiteral("^(0[xX][0-9a-fA-F]+|0[bB][01]+|0[oO][0-7]+|[0-9]+)([uUlLnNzZ]*)$"));
	const QRegularExpressionMatch m = re.match(token);
	if (!m.hasMatch()) {
		return QString();
	}
	const QString digits = m.captured(1);
	bool ok = false;
	quint64 value = 0;
	const QString lower = digits.toLower();
	static const QStringList legacyOctal = { QStringLiteral("c"), QStringLiteral("cpp"), QStringLiteral("objective-c"), QStringLiteral("java"),
		QStringLiteral("go"), QStringLiteral("php") };
	if (lower.startsWith(QLatin1String("0x"))) {
		value = digits.mid(2).toULongLong(&ok, 16);
	} else if (lower.startsWith(QLatin1String("0b"))) {
		value = digits.mid(2).toULongLong(&ok, 2);
	} else if (lower.startsWith(QLatin1String("0o"))) {
		value = digits.mid(2).toULongLong(&ok, 8);
	} else if (digits.size() > 1 && digits.startsWith(QLatin1Char('0')) && legacyOctal.contains(m_lang->id)) {
		value = digits.toULongLong(&ok, 8);
	} else {
		value = digits.toULongLong(&ok, 10);
	}
	if (!ok || (value < 10 && !lower.startsWith(QLatin1String("0x")) && !lower.startsWith(QLatin1String("0b")))) {
		return QString(); // single digits say nothing new
	}
	QString binary = QString::number(value, 2);
	for (int i = int(binary.size()) - 4; i > 0; i -= 4) {
		binary.insert(i, QLatin1Char('_'));
	}
	QStringList lines;
	QString decimal = QString::number(value);
	for (int i = int(decimal.size()) - 3; i > 0; i -= 3) {
		decimal.insert(i, QLatin1Char(','));
	}
	lines << tr("Decimal: %1").arg(decimal)
		  << tr("Hex: 0x%1").arg(QString::number(value, 16).toUpper())
		  << tr("Binary: 0b%1").arg(binary)
		  << tr("Octal: 0o%1").arg(QString::number(value, 8));
	if (value >= 32 && value < 0x110000 && !(value >= 0xD800 && value < 0xE000) && value != 127) {
		const char32_t code = char32_t(value);
		const QString ch = QString::fromUcs4(&code, 1);
		if (!ch.isEmpty() && ch.at(0).isPrint()) {
			lines << tr("Character: %1 (U+%2)").arg(ch, QStringLiteral("%1").arg(value, 4, 16, QLatin1Char('0')).toUpper());
		}
	}
	return lines.join(QLatin1Char('\n'));
}

QString CodeEditor::bookmarkLabel(int line) const
{
	for (const auto &label : m_bookmarkLabels) {
		if (label.first.blockNumber() == line) {
			return label.second;
		}
	}
	return QString();
}

void CodeEditor::setBookmarkLabel(int line, const QString &label)
{
	for (int i = int(m_bookmarkLabels.size()) - 1; i >= 0; --i) {
		if (m_bookmarkLabels.at(i).first.blockNumber() == line) {
			m_bookmarkLabels.removeAt(i);
		}
	}
	const QTextBlock block = document()->findBlockByNumber(line);
	if (!label.trimmed().isEmpty() && block.isValid()) {
		if (!bookmarkLineSet().contains(line)) {
			m_bookmarks << QTextCursor(block);
		}
		m_bookmarkLabels << qMakePair(QTextCursor(block), label.trimmed());
	}
	m_gutter->update();
	emit bookmarksChanged();
}

void CodeEditor::formatPastedRange(int start, int end)
{
	if (!Settings::boolValue("editor.formatOnPaste", m_lang->id) || !m_lsp || !m_lsp->isReady() || m_filePath.isEmpty()
		|| !m_lsp->hasCapability(QStringLiteral("documentRangeFormattingProvider")) || end <= start) {
		return;
	}
	syncLsp();
	const QTextBlock a = document()->findBlock(start);
	const QTextBlock b = document()->findBlock(end);
	QPointer<CodeEditor> self(this);
	const int serial = m_editSerial;
	m_lsp->requestRangeFormatting(m_filePath, a.blockNumber(), 0, b.blockNumber(), b.length() - 1, m_tabSize, m_insertSpaces,
		[self, serial](QList<LspTextEdit> edits) {
			// Typing after the paste wins over a late answer.
			if (self && !edits.isEmpty() && self->m_editSerial == serial) {
				self->applyEdits(edits);
			}
		});
}

void CodeEditor::fixAll()
{
	if (!m_lsp || !m_lsp->isReady() || m_filePath.isEmpty()) {
		emit statusMessage(tr("This needs a running language server"));
		return;
	}
	syncLsp();
	const int last = document()->blockCount() - 1;
	QPointer<CodeEditor> self(this);
	m_lsp->requestCodeActions(m_filePath, 0, 0, last, document()->lastBlock().length() - 1, m_diagnostics, [self](QList<LspCodeAction> actions) {
		if (!self) {
			return;
		}
		for (const LspCodeAction &a : actions) {
			if (a.kind.startsWith(QLatin1String("source.fixAll"))) {
				if (!a.edit.isEmpty()) {
					emit self->workspaceEditReady(a.edit);
				}
				if (!a.command.isEmpty() && self->m_lsp) {
					self->m_lsp->executeCommand(a.command);
				}
				emit self->statusMessage(tr("Fixed what the language server can fix automatically"));
				return;
			}
		}
		emit self->statusMessage(tr("The language server has no automatic fixes for this file. Ctrl+. shows fixes one at a time."));
	});
}
