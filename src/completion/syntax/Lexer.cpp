#include "completion/syntax/Lexer.h"

#include <algorithm>

namespace Completion {

namespace {

bool identStart(QChar c)
{
	return c.isLetter() || c == QLatin1Char('_') || c == QLatin1Char('$');
}

bool identPart(QChar c)
{
	return c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('$');
}

bool startsWith(QStringView text, int i, const QString &what)
{
	return !what.isEmpty() && text.mid(i).startsWith(what);
}

// Longest operators first.
const char *const kOperators[] = { ">>>=", "<<=", ">>=", "...", "===", "!==", "<=>", "**=", "//=", "->", "::", "=>", "==", "!=", "<=", ">=", "&&", "||",
	"++", "--", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<", ">>", ":=", "**", "//", "?.", "??" };

} // namespace

Lexer::Lexer(const LanguageRules &rules)
	: m_rules(rules)
{
}

QList<Token> Lexer::tokenize(QStringView text, int firstLine, int maxTokens) const
{
	QList<Token> out;
	const int n = int(text.size());
	int i = 0;
	int line = firstLine;
	int depth = 0;
	bool lineStart = true;
	const bool python = m_rules.family == Family::Python;
	const bool cPreprocessor = m_rules.id == QLatin1String("c") || m_rules.id == QLatin1String("cpp") || m_rules.id.startsWith(QLatin1String("objective"));
	const auto push = [&](Token::Kind kind, int start, int length) {
		Token t;
		t.kind = kind;
		t.start = start;
		t.length = length;
		t.line = line;
		t.depth = depth;
		out.append(t);
	};
	while (i < n && out.size() < maxTokens) {
		const QChar c = text.at(i);
		if (c == QLatin1Char('\n')) {
			if (python && depth == 0) {
				push(Token::Newline, i, 1);
			}
			++line;
			++i;
			lineStart = true;
			continue;
		}
		if (c.isSpace()) {
			++i;
			continue;
		}
		const int start = i;
		// Preprocessor lines (C family): one token up to the line end (with continuations).
		if (lineStart && cPreprocessor && c == QLatin1Char('#')) {
			while (i < n && text.at(i) != QLatin1Char('\n')) {
				if (text.at(i) == QLatin1Char('\\') && i + 1 < n && text.at(i + 1) == QLatin1Char('\n')) {
					i += 2;
					++line;
					continue;
				}
				++i;
			}
			push(Token::Preprocessor, start, i - start);
			continue;
		}
		lineStart = false;
		// Comments.
		bool comment = false;
		for (const QString &lc : m_rules.lineComments) {
			if (startsWith(text, i, lc) && !(python && lc == QLatin1String("//"))) {
				while (i < n && text.at(i) != QLatin1Char('\n')) {
					++i;
				}
				push(Token::Comment, start, i - start);
				comment = true;
				break;
			}
		}
		if (comment) {
			continue;
		}
		if (startsWith(text, i, m_rules.blockCommentStart)) {
			const int close = int(text.mid(i + m_rules.blockCommentStart.size()).indexOf(m_rules.blockCommentEnd));
			const int end = close < 0 ? n : i + int(m_rules.blockCommentStart.size()) + close + int(m_rules.blockCommentEnd.size());
			for (int k = i; k < end; ++k) {
				line += text.at(k) == QLatin1Char('\n');
			}
			Token t;
			t.kind = Token::Comment;
			t.start = start;
			t.length = end - start;
			t.line = line;
			t.depth = depth;
			out.append(t);
			i = end;
			continue;
		}
		// Strings: triple quotes (Python), template strings, normal quotes ending at the line end.
		if (python && (startsWith(text, i, QStringLiteral("\"\"\"")) || startsWith(text, i, QStringLiteral("'''")))) {
			const QString quote = text.mid(i, 3).toString();
			const int close = int(text.mid(i + 3).indexOf(quote));
			const int end = close < 0 ? n : i + 3 + close + 3;
			const int startLine = line;
			for (int k = i; k < end; ++k) {
				line += text.at(k) == QLatin1Char('\n');
			}
			Token t;
			t.kind = Token::String;
			t.start = start;
			t.length = end - start;
			t.line = startLine;
			t.depth = depth;
			out.append(t);
			i = end;
			continue;
		}
		bool quoted = false;
		for (const QString &q : m_rules.stringQuotes) {
			if (c != q.at(0)) {
				continue;
			}
			const bool multiLine = q == QLatin1String("`");
			// Rust lifetimes / chars: 'a is a lifetime, not a string.
			if (m_rules.family == Family::Rust && c == QLatin1Char('\'') && i + 2 < n && text.at(i + 2) != QLatin1Char('\'')
				&& !(text.at(i + 1) == QLatin1Char('\\'))) {
				break;
			}
			++i;
			while (i < n && text.at(i) != c && (multiLine || text.at(i) != QLatin1Char('\n'))) {
				if (text.at(i) == QLatin1Char('\\') && i + 1 < n) {
					++i;
				}
				line += text.at(i) == QLatin1Char('\n');
				++i;
			}
			if (i < n && text.at(i) == c) {
				++i;
			}
			push(Token::String, start, i - start);
			quoted = true;
			break;
		}
		if (quoted) {
			continue;
		}
		if (identStart(c)) {
			while (i < n && identPart(text.at(i))) {
				++i;
			}
			const QString word = text.mid(start, i - start).toString();
			push(m_rules.keywords.contains(word) ? Token::Keyword : Token::Identifier, start, i - start);
			continue;
		}
		if (c.isDigit() || (c == QLatin1Char('.') && i + 1 < n && text.at(i + 1).isDigit())) {
			while (i < n && (text.at(i).isLetterOrNumber() || text.at(i) == QLatin1Char('.') || text.at(i) == QLatin1Char('_')
							|| text.at(i) == QLatin1Char('\''))) {
				++i;
			}
			push(Token::Number, start, i - start);
			continue;
		}
		if (c == QLatin1Char('(') || c == QLatin1Char('[') || c == QLatin1Char('{')) {
			push(Token::Open, start, 1);
			++depth;
			++i;
			continue;
		}
		if (c == QLatin1Char(')') || c == QLatin1Char(']') || c == QLatin1Char('}')) {
			depth = qMax(0, depth - 1);
			push(Token::Close, start, 1);
			++i;
			continue;
		}
		if (c == QLatin1Char(',') || c == QLatin1Char(';')) {
			push(Token::Separator, start, 1);
			++i;
			continue;
		}
		int length = 1;
		for (const char *op : kOperators) {
			if (text.mid(i).startsWith(QLatin1String(op))) {
				length = int(qstrlen(op));
				break;
			}
		}
		push(Token::Operator, start, length);
		i += length;
	}
	return out;
}

Lexer::Place Lexer::placeAt(const QList<Token> &tokens, QStringView text, int offset)
{
	const int index = tokenBefore(tokens, offset + 1);
	if (index < 0) {
		return Code;
	}
	const Token &t = tokens.at(index);
	const bool inside = offset > t.start && offset < t.end();
	if (t.kind == Token::Comment) {
		if (inside) {
			return InComment;
		}
		// Right after a line comment's last character: still in it; after "*/": code.
		const QStringView body = tokenText(text, t);
		if (offset == t.end() && !body.endsWith(QLatin1String("*/")) && !body.endsWith(QLatin1String("]]"))) {
			return InComment;
		}
		return Code;
	}
	if (t.kind == Token::String) {
		if (inside) {
			return InString;
		}
		// An unterminated string (its last character is not its opening quote).
		const QStringView body = tokenText(text, t);
		if (offset == t.end() && (body.size() == 1 || body.back() != body.front())) {
			return InString;
		}
	}
	return Code;
}

int Lexer::tokenBefore(const QList<Token> &tokens, int offset)
{
	// Tokens are sorted by start: the last one that starts before offset.
	auto it = std::upper_bound(tokens.cbegin(), tokens.cend(), offset - 1, [](int value, const Token &t) { return value < t.start; });
	if (it == tokens.cbegin()) {
		return -1;
	}
	return int(std::distance(tokens.cbegin(), it)) - 1;
}

} // namespace Completion
