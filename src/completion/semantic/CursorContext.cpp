#include "completion/semantic/CursorContext.h"
#include "completion/semantic/TypeSystem.h"

#include <QRegularExpression>

namespace Completion {

bool isWordChar(QChar c)
{
	return c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('$');
}

CursorAnalyzer::CursorAnalyzer(const LanguageRules &rules, const FileModel &model, const QList<Token> &tokens, const TypeResolver &types)
	: m_rules(rules)
	, m_model(model)
	, m_tokens(tokens)
	, m_types(types)
{
}

CursorContext CursorAnalyzer::analyze(QStringView text, int position) const
{
	CursorContext c;
	position = qBound(0, position, int(text.size()));
	int start = position;
	while (start > 0 && isWordChar(text.at(start - 1))) {
		--start;
	}
	c.prefix = text.mid(start, position - start).toString();
	c.prefixStart = start;
	int after = position;
	while (after < text.size() && isWordChar(text.at(after))) {
		++after;
	}
	c.suffixWord = text.mid(position, after - position).toString();
	const qsizetype lineStart = text.lastIndexOf(QLatin1Char('\n'), position - 1) + 1;
	qsizetype lineEnd = text.indexOf(QLatin1Char('\n'), position);
	if (lineEnd < 0) {
		lineEnd = text.size();
	}
	c.linePrefix = text.mid(lineStart, position - lineStart).toString();
	c.lineSuffix = text.mid(position, lineEnd - position).toString();
	for (QChar ch : c.linePrefix) {
		if (ch != QLatin1Char(' ') && ch != QLatin1Char('\t')) {
			break;
		}
		c.indent += ch;
	}
	c.line = int(text.left(lineStart).count(QLatin1Char('\n')));
	c.atLineStart = c.linePrefix.left(start - lineStart).trimmed().isEmpty();
	for (qsizetype end = lineStart - 1; end > 0;) {
		const qsizetype begin = text.lastIndexOf(QLatin1Char('\n'), end - 1) + 1;
		const QString line = text.mid(begin, end - begin).toString();
		if (!line.trimmed().isEmpty()) {
			c.previousLine = line;
			break;
		}
		end = begin - 1;
	}
	const QString prevTrim = c.previousLine.trimmed();
	c.afterOpenBlock = prevTrim.endsWith(QLatin1Char('{')) || (m_rules.indentBlocks && prevTrim.endsWith(QLatin1Char(':')));

	const Lexer::Place place = Lexer::placeAt(m_tokens, text, start);
	if (place == Lexer::InString) {
		c.place = CursorContext::InString;
		return c;
	}
	if (place == Lexer::InComment) {
		c.place = CursorContext::InComment;
		return c;
	}
	const ScopeQuery &scopes = m_types.scope();
	c.scope = m_model.scopeAt(position);
	c.function = scopes.functionAt(position);
	c.className = scopes.classAt(position);
	if (c.function >= 0) {
		c.returnType = m_model.scopes.at(c.function).returnType;
	}
	// The word before the prefix.
	int k = start;
	while (k > lineStart && text.at(k - 1).isSpace()) {
		--k;
	}
	int w = k;
	while (w > lineStart && isWordChar(text.at(w - 1))) {
		--w;
	}
	c.keywordBefore = text.mid(w, k - w).toString();
	if (!m_rules.isKeyword(c.keywordBefore)) {
		c.keywordBefore.clear();
	}
	findReceiver(text, &c);
	if (!c.receiver.isEmpty()) {
		c.place = CursorContext::Member;
		c.receiverType = m_types.typeOf(c.receiver, position);
	} else if (c.keywordBefore == QLatin1String("import") || c.keywordBefore == QLatin1String("from") || c.keywordBefore == QLatin1String("use")
		|| c.linePrefix.trimmed().startsWith(QLatin1String("#include"))) {
		c.place = CursorContext::Import;
	} else if (c.keywordBefore == QLatin1String("new") || c.linePrefix.left(start - lineStart).trimmed().endsWith(QLatin1String("->"))
		|| (!m_rules.typeBeforeName && c.linePrefix.left(start - lineStart).trimmed().endsWith(QLatin1Char(':'))
			&& c.linePrefix.left(start - lineStart).contains(QRegularExpression(QStringLiteral("\\b(let|const|var|val|fn|def|function)\\b|\\w\\s*\\(.*:"))))) {
		c.place = CursorContext::TypeName;
	} else if (c.keywordBefore == QLatin1String("let") || c.keywordBefore == QLatin1String("var") || c.keywordBefore == QLatin1String("const")
		|| c.keywordBefore == QLatin1String("val") || c.keywordBefore == QLatin1String("def") || c.keywordBefore == QLatin1String("fn")
		|| c.keywordBefore == QLatin1String("class") || c.keywordBefore == QLatin1String("struct") || c.keywordBefore == QLatin1String("func")) {
		c.place = CursorContext::Declaration;
	} else if (m_model.scopes.at(c.scope).kind == Scope::Class && c.atLineStart) {
		c.place = CursorContext::ClassBody;
	} else if (c.atLineStart) {
		c.place = CursorContext::Statement;
	} else {
		c.place = CursorContext::Expression;
	}
	findCall(text, start, &c);
	if (c.place == CursorContext::Expression && !c.callee.isEmpty()) {
		c.place = CursorContext::Argument;
	}
	findExpectedType(text, &c);
	return c;
}

void CursorAnalyzer::findReceiver(QStringView text, CursorContext *c) const
{
	int i = c->prefixStart;
	QString op;
	if (i >= 1 && text.at(i - 1) == QLatin1Char('.')) {
		op = QStringLiteral(".");
	} else if (i >= 2 && (text.mid(i - 2, 2) == QLatin1String("->") || text.mid(i - 2, 2) == QLatin1String("::") || text.mid(i - 2, 2) == QLatin1String("?."))) {
		op = text.mid(i - 2, 2).toString();
	}
	if (op.isEmpty() || (op == QLatin1String("->") && !m_rules.hasPointers && m_rules.family != Family::Other && m_rules.id != QLatin1String("php"))) {
		return;
	}
	if (op == QLatin1String(".") && i >= 2 && text.at(i - 2).isDigit()) {
		return; // "3." is a number
	}
	// Walk back over a member chain: names, calls (…) and indexes […].
	int j = i - int(op.size());
	int depth = 0;
	const int limit = qMax(0, j - 400);
	while (j > limit) {
		const QChar ch = text.at(j - 1);
		if (ch == QLatin1Char(')') || ch == QLatin1Char(']')) {
			++depth;
		} else if (ch == QLatin1Char('(') || ch == QLatin1Char('[')) {
			if (depth == 0) {
				break;
			}
			--depth;
		} else if (depth == 0 && !isWordChar(ch) && ch != QLatin1Char('.') && !(ch == QLatin1Char('>') && j >= 2 && text.at(j - 2) == QLatin1Char('-'))
			&& !(ch == QLatin1Char('-') && text.at(j) == QLatin1Char('>')) && !(ch == QLatin1Char(':') && ((j >= 2 && text.at(j - 2) == QLatin1Char(':')) || text.at(j) == QLatin1Char(':')))
			&& ch != QLatin1Char('?') && ch != QLatin1Char('!')) {
			break;
		} else if (depth == 0 && ch == QLatin1Char('\n')) {
			break;
		}
		--j;
	}
	c->receiver = text.mid(j, i - int(op.size()) - j).toString().trimmed();
	c->accessOperator = op;
}

void CursorAnalyzer::findCall(QStringView text, int position, CursorContext *c) const
{
	// The innermost unclosed "(" before the caret on the last few lines.
	int depth = 0;
	int commas = 0;
	const int limit = qMax(0, position - 600);
	for (int i = position - 1; i >= limit; --i) {
		const QChar ch = text.at(i);
		if (ch == QLatin1Char(')') || ch == QLatin1Char(']') || ch == QLatin1Char('}')) {
			++depth;
		} else if (ch == QLatin1Char('[') || ch == QLatin1Char('{')) {
			if (depth == 0) {
				return; // inside a list / block literal
			}
			--depth;
		} else if (ch == QLatin1Char('(')) {
			if (depth > 0) {
				--depth;
				continue;
			}
			int e = i;
			while (e > 0 && text.at(e - 1).isSpace()) {
				--e;
			}
			int s = e;
			while (s > 0 && (isWordChar(text.at(s - 1)) || text.at(s - 1) == QLatin1Char('.') || text.at(s - 1) == QLatin1Char(':')
								|| (text.at(s - 1) == QLatin1Char('>') && s >= 2 && text.at(s - 2) == QLatin1Char('-')) || text.at(s - 1) == QLatin1Char('-'))) {
				--s;
			}
			const QString callee = text.mid(s, e - s).toString();
			const QString last = callee.section(QRegularExpression(QStringLiteral("\\.|->|::")), -1);
			if (last.isEmpty() || m_rules.isKeyword(last)) {
				return; // "if (", "while ("
			}
			c->callee = callee;
			c->argumentIndex = commas;
			return;
		} else if (ch == QLatin1Char(',') && depth == 0) {
			++commas;
		} else if (ch == QLatin1Char(';') && depth == 0) {
			return;
		}
	}
}

void CursorAnalyzer::findExpectedType(QStringView text, CursorContext *c) const
{
	const int position = c->prefixStart;
	const QString before = c->linePrefix.left(c->linePrefix.size() - c->prefix.size());
	const QString trimmed = before.trimmed();
	if (c->keywordBefore == QLatin1String("return") || trimmed == QLatin1String("return")) {
		c->expectedType = c->returnType;
		return;
	}
	if (trimmed.endsWith(QLatin1String("if (")) || trimmed.endsWith(QLatin1String("while (")) || trimmed == QLatin1String("if") || trimmed == QLatin1String("while")
		|| trimmed.endsWith(QLatin1String("&&")) || trimmed.endsWith(QLatin1String("||")) || trimmed.endsWith(QLatin1Char('!'))) {
		c->expectedType = m_rules.family == Family::Python ? QStringLiteral("bool") : m_rules.family == Family::Script ? QStringLiteral("boolean") : QStringLiteral("bool");
		return;
	}
	// "Type name = |", "name: Type = |", "name = |" (the existing variable's type).
	static const QRegularExpression assign(QStringLiteral("([A-Za-z_$][\\w$]*(?:\\s*\\.\\s*[A-Za-z_$][\\w$]*)*)\\s*(?::\\s*([^=]+?))?\\s*(?<![=!<>+\\-*/])=\\s*$"));
	const QRegularExpressionMatch m = assign.match(before);
	if (m.hasMatch()) {
		c->assignedName = m.captured(1).section(QLatin1Char('.'), -1).trimmed();
		if (!m.captured(2).trimmed().isEmpty()) {
			c->expectedType = m.captured(2).trimmed();
			return;
		}
		// The symbol just declared on this line, or an existing one.
		for (int i = int(m_model.symbols.size()) - 1; i >= 0; --i) {
			const Symbol &s = m_model.symbols.at(i);
			if (s.name == c->assignedName && s.position <= position && m_model.symbolEnd.value(i) >= position - c->prefix.size() - 1) {
				const QString t = TypeSystem::normalize(s.type);
				if (!t.startsWith(QLatin1Char('@')) && t != QLatin1String("auto") && t != QLatin1String("var")) {
					c->expectedType = s.type;
				}
				return;
			}
		}
		const QString t = m_types.typeOf(m.captured(1), position);
		if (!t.isEmpty()) {
			c->expectedType = t;
		}
		return;
	}
	// Comparisons: "x == |" expects x's type.
	static const QRegularExpression compare(QStringLiteral("([A-Za-z_$][\\w$.]*)\\s*(==|!=|===|!==|<=|>=|<|>)\\s*$"));
	const QRegularExpressionMatch cm = compare.match(before);
	if (cm.hasMatch()) {
		c->expectedType = m_types.typeOf(cm.captured(1), position);
		return;
	}
	// Arguments: the parameter's declared type.
	if (!c->callee.isEmpty() && c->argumentIndex >= 0) {
		const QString name = c->callee.section(QRegularExpression(QStringLiteral("\\.|->|::")), -1);
		QList<Symbol> candidates;
		if (c->callee.contains(QLatin1Char('.')) || c->callee.contains(QLatin1String("->"))) {
			const QString owner = c->callee.left(c->callee.size() - name.size()).remove(QRegularExpression(QStringLiteral("(\\.|->|::)$")));
			for (const Symbol &s : m_types.membersOf(m_types.typeOf(owner, position))) {
				if (s.name == name) {
					candidates << s;
				}
			}
		} else if (const Symbol *s = m_types.scope().find(name, position)) {
			candidates << *s;
		}
		for (const Symbol &f : candidates) {
			if (c->argumentIndex < f.params.size()) {
				const QString p = f.params.at(c->argumentIndex);
				// "const T &name" → T; "name: T" → T.
				const qsizetype colon = p.indexOf(QLatin1Char(':'));
				QString type = colon > 0 && !m_rules.typeBeforeName ? p.mid(colon + 1) : p.section(QRegularExpression(QStringLiteral("\\s*[A-Za-z_]\\w*\\s*(=.*)?$")), 0, 0);
				type = type.section(QLatin1Char('='), 0, 0).trimmed();
				if (!type.isEmpty()) {
					c->expectedType = type;
				}
				return;
			}
		}
	}
	Q_UNUSED(text)
}

} // namespace Completion
