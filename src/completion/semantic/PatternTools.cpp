// Token helpers for the declaration patterns: brackets, commas, modifiers, parameters.
#include "completion/semantic/PatternTools.h"
#include "completion/semantic/TypeSystem.h"

#include <QRegularExpression>

namespace Completion::Patterns {

QString Span::join(int a, int b) const
{
	a = qMax(0, a);
	b = qMin(size(), b);
	if (a >= b) {
		return QString();
	}
	return text.mid(at(a).start, at(b - 1).end() - at(a).start).toString().simplified();
}

QString cleanDoc(const QString &comment)
{
	QStringList lines;
	for (QString line : comment.split(QLatin1Char('\n'))) {
		line = line.trimmed();
		static const QRegularExpression markers(QStringLiteral("^(///?|/\\*\\*?|\\*/|\\*|#+|--+|\"\"\"|''')\\s?"));
		line.remove(markers);
		if (line.endsWith(QLatin1String("*/"))) {
			line.chop(2);
		}
		line = line.trimmed();
		// Doxygen / JSDoc tags read better as text.
		line.replace(QRegularExpression(QStringLiteral("^[@\\\\](brief|summary)\\s+")), QString());
		lines << line;
	}
	while (!lines.isEmpty() && lines.first().isEmpty()) {
		lines.removeFirst();
	}
	while (!lines.isEmpty() && lines.last().isEmpty()) {
		lines.removeLast();
	}
	return lines.join(QLatin1Char('\n'));
}

const QSet<QString> &modifiers()
{
	static const QSet<QString> words { QStringLiteral("public"), QStringLiteral("private"), QStringLiteral("protected"), QStringLiteral("internal"),
		QStringLiteral("static"), QStringLiteral("final"), QStringLiteral("virtual"), QStringLiteral("inline"), QStringLiteral("override"),
		QStringLiteral("abstract"), QStringLiteral("readonly"), QStringLiteral("volatile"), QStringLiteral("extern"), QStringLiteral("mutable"),
		QStringLiteral("explicit"), QStringLiteral("friend"), QStringLiteral("constexpr"), QStringLiteral("consteval"), QStringLiteral("export"),
		QStringLiteral("default"), QStringLiteral("async"), QStringLiteral("synchronized"), QStringLiteral("transient"), QStringLiteral("native"),
		QStringLiteral("sealed"), QStringLiteral("open"), QStringLiteral("pub"), QStringLiteral("unsafe"), QStringLiteral("declare"),
		QStringLiteral("late"), QStringLiteral("required"), QStringLiteral("lateinit"), QStringLiteral("suspend"), QStringLiteral("data"),
		QStringLiteral("Q_INVOKABLE"), QStringLiteral("Q_SLOT"), QStringLiteral("Q_SIGNAL"), QStringLiteral("[[nodiscard]]") };
	return words;
}

const QSet<QString> &classWords()
{
	static const QSet<QString> words { QStringLiteral("class"), QStringLiteral("struct"), QStringLiteral("interface"), QStringLiteral("enum"),
		QStringLiteral("union"), QStringLiteral("record"), QStringLiteral("trait"), QStringLiteral("protocol"), QStringLiteral("object"),
		QStringLiteral("namespace"), QStringLiteral("module"), QStringLiteral("mod"), QStringLiteral("impl"), QStringLiteral("extension") };
	return words;
}

const QSet<QString> &blockWords()
{
	static const QSet<QString> words { QStringLiteral("if"), QStringLiteral("else"), QStringLiteral("for"), QStringLiteral("foreach"),
		QStringLiteral("while"), QStringLiteral("do"), QStringLiteral("switch"), QStringLiteral("try"), QStringLiteral("catch"),
		QStringLiteral("finally"), QStringLiteral("loop"), QStringLiteral("match"), QStringLiteral("select"), QStringLiteral("unsafe"),
		QStringLiteral("elif"), QStringLiteral("with"), QStringLiteral("except"), QStringLiteral("defer"), QStringLiteral("guard"),
		QStringLiteral("synchronized"), QStringLiteral("using"), QStringLiteral("lock"), QStringLiteral("static_assert") };
	return words;
}

bool isIdent(const Span &s, int i)
{
	return i >= 0 && i < s.size() && (s.at(i).kind == Token::Identifier || (s.at(i).kind == Token::Keyword && s.str(i) == QLatin1String("self")));
}

// Index of the first top-level token equal to one of `what` (outside () [] <> of templates), or -1.
int findTop(const Span &s, std::initializer_list<const char *> what, int from, bool angles)
{
	int depth = 0;
	for (int i = from; i < s.size(); ++i) {
		const Token &t = s.at(i);
		const QStringView v = tokenText(s.text, t);
		if (depth == 0) {
			for (const char *w : what) {
				if (v == QLatin1String(w)) {
					return i; // brackets themselves can be searched for ("(" of a parameter list)
				}
			}
		}
		if (t.kind == Token::Open || (angles && v == QLatin1String("<"))) {
			++depth;
		} else if (t.kind == Token::Close || (angles && (v == QLatin1String(">") || v == QLatin1String(">>")))) {
			depth = qMax(0, depth - (v == QLatin1String(">>") ? 2 : 1));
		}
	}
	return -1;
}

// The matching close for the bracket at `open`.
int matching(const Span &s, int open)
{
	int depth = 0;
	for (int i = open; i < s.size(); ++i) {
		if (s.at(i).kind == Token::Open) {
			++depth;
		} else if (s.at(i).kind == Token::Close && --depth == 0) {
			return i;
		}
	}
	return s.size();
}

// Splits [a, b) at top-level commas.
QList<QPair<int, int>> splitCommas(const Span &s, int a, int b, bool angles)
{
	QList<QPair<int, int>> out;
	int depth = 0;
	int start = a;
	for (int i = a; i < b; ++i) {
		const QStringView v = tokenText(s.text, s.at(i));
		if (s.at(i).kind == Token::Open || (angles && v == QLatin1String("<"))) {
			++depth;
		} else if (s.at(i).kind == Token::Close || (angles && (v == QLatin1String(">") || v == QLatin1String(">>")))) {
			depth = qMax(0, depth - (v == QLatin1String(">>") ? 2 : 1));
		} else if (depth == 0 && v == QLatin1String(",")) {
			out << qMakePair(start, i);
			start = i + 1;
		}
	}
	if (start < b) {
		out << qMakePair(start, b);
	}
	return out;
}

// A type written before a name is plausible when it ends with a name, '>', '*', '&', ']' or '?'.
bool plausibleType(const Span &s, int a, int b, const LanguageRules &rules)
{
	if (a >= b) {
		return false;
	}
	for (int i = a; i < b; ++i) {
		const Token &t = s.at(i);
		const QString v = s.str(i);
		if (t.kind == Token::Keyword && !rules.typeKeywords.contains(v) && !modifiers().contains(v) && v != QLatin1String("const")
			&& v != QLatin1String("auto") && v != QLatin1String("unsigned") && v != QLatin1String("signed") && v != QLatin1String("struct")
			&& v != QLatin1String("var") && v != QLatin1String("typename") && v != QLatin1String("enum")) {
			return false;
		}
		if (t.kind == Token::Operator && v != QLatin1String("*") && v != QLatin1String("&") && v != QLatin1String("&&") && v != QLatin1String("::")
			&& v != QLatin1String("<") && v != QLatin1String(">") && v != QLatin1String(">>") && v != QLatin1String(".") && v != QLatin1String("?")) {
			return false;
		}
		if (t.kind == Token::String || t.kind == Token::Number) {
			return false;
		}
	}
	const QString last = s.str(b - 1);
	return s.at(b - 1).kind == Token::Identifier || s.at(b - 1).kind == Token::Keyword || last == QLatin1String(">") || last == QLatin1String(">>")
		|| last == QLatin1String("*") || last == QLatin1String("&") || last == QLatin1String("]") || last == QLatin1String("?") || last == QLatin1String("&&");
}

// Strips leading modifiers and access labels; returns the first token after them.
int skipModifiers(const Span &s, int i, Symbol *into)
{
	while (i < s.size()) {
		const QString v = s.str(i);
		if (v == QLatin1String("private") || v == QLatin1String("protected") || v == QLatin1String("public")) {
			if (into) {
				into->access = v == QLatin1String("private") ? Access::Private : v == QLatin1String("protected") ? Access::Protected : Access::Public;
			}
			++i;
			if (s.is(i, ":")) {
				++i; // C++ label
			}
			continue;
		}
		if (v == QLatin1String("static") && into) {
			into->isStatic = true;
		}
		if (modifiers().contains(v) || v.startsWith(QLatin1Char('@'))) {
			++i;
			continue;
		}
		if (v == QLatin1String("[") && s.is(i + 1, "[")) { // [[attributes]]
			i = matching(s, i) + 1;
			continue;
		}
		break;
	}
	return i;
}

// One parameter, as written: "const T &name = x", "name: T = x", "name T" (Go), "mut name: T".
Symbol parameter(const LanguageRules &rules, const Span &s, int a, int b)
{
	Symbol p;
	p.kind = SymbolKind::Parameter;
	const int eq = [&] {
		for (int i = a; i < b; ++i) {
			if (s.is(i, "=")) {
				return i;
			}
		}
		return b;
	}();
	p.signature = s.join(a, b);
	if (rules.typeBeforeName || rules.family == Family::Go) {
		// The last name is the parameter (Go: the first name, the rest is the type).
		if (rules.family == Family::Go) {
			if (isIdent(s, a)) {
				p.name = s.str(a);
				p.type = s.join(a + 1, eq);
			}
			return p;
		}
		int name = eq - 1;
		while (name > a && (s.is(name, "]") || s.is(name, "["))) {
			--name;
		}
		if (isIdent(s, name) && name > a) {
			p.name = s.str(name);
			p.type = s.join(a, name);
		}
		return p;
	}
	// name: Type (Python, TypeScript, Rust, Kotlin, Swift, PHP $name)
	int i = a;
	while (i < eq && (s.is(i, "mut") || s.is(i, "ref") || s.is(i, "*") || s.is(i, "**") || s.is(i, "...") || modifiers().contains(s.str(i)))) {
		++i;
	}
	if (isIdent(s, i)) {
		p.name = s.str(i);
		if (s.is(i + 1, ":")) {
			p.type = s.join(i + 2, eq);
		} else if (eq < b) {
			p.type = TypeSystem::literalType(s.join(eq + 1, b), rules);
		}
	}
	return p;
}

QList<Symbol> parameters(const LanguageRules &rules, const Span &s, int open, int close)
{
	QList<Symbol> out;
	for (const auto &part : splitCommas(s, open + 1, close, rules.templateBrackets)) {
		Symbol p = parameter(rules, s, part.first, part.second);
		if (!p.name.isEmpty() && p.name != QLatin1String("void")) {
			out << p;
		}
	}
	return out;
}


QString initializerType(const QString &init, const LanguageRules &rules)
{
	const QString literal = TypeSystem::literalType(init, rules);
	return literal.isEmpty() && !init.isEmpty() ? QStringLiteral("@expr:") + init : literal;
}

} // namespace Completion::Patterns
