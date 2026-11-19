// Declarations in Python, JavaScript and TypeScript statements.
#include "completion/semantic/PatternTools.h"
#include "completion/semantic/TypeSystem.h"

namespace Completion::Patterns {

QList<Symbol> pythonStatement(const LanguageRules &rules, const Span &span, const Scope &scope)
{
	QList<Symbol> out;
	// self.name = …, name: T = …, name = …
	int i = 0;
	bool field = false;
	if (span.is(0, "self") && span.is(1, ".") && isIdent(span, 2)) {
		i = 2;
		field = true;
	}
	if (!isIdent(span, i)) {
		return out;
	}
	const int eq = findTop(span, { "=" });
	const int colon = span.is(i + 1, ":") ? i + 1 : -1;
	if (eq != i + 1 && colon < 0) {
		// "a, b = …"
		if (eq > 0 && i == 0) {
			for (const auto &part : splitCommas(span, 0, eq, false)) {
				if (part.second - part.first == 1 && isIdent(span, part.first)) {
					Symbol v;
					v.kind = SymbolKind::Variable;
					v.name = span.str(part.first);
					v.signature = span.join(0, span.size());
					out << v;
				}
			}
		}
		return out;
	}
	Symbol v;
	v.name = span.str(i);
	v.kind = field || scope.kind == Scope::Class ? SymbolKind::Field : SymbolKind::Variable;
	v.container = field || scope.kind == Scope::Class ? scope.className : QString();
	v.signature = span.join(0, span.size());
	if (colon > 0) {
		v.type = span.join(colon + 1, eq > 0 ? eq : span.size());
	} else {
		const QString init = span.join(eq + 1, span.size());
		const QString literal = TypeSystem::literalType(init, rules);
		v.type = literal.isEmpty() ? QStringLiteral("@expr:") + init : literal;
	}
	v.isConst = v.name.size() > 1 && v.name == v.name.toUpper();
	out << v;
	return out;
}

QList<Symbol> scriptStatement(const LanguageRules &rules, const Span &span, const Scope &scope)
{
	QList<Symbol> out;
	Symbol proto;
	int i = skipModifiers(span, 0, &proto);
	if (span.is(i, "let") || span.is(i, "const") || span.is(i, "var")) {
		const bool isConst = span.is(i, "const");
		for (const auto &part : splitCommas(span, i + 1, span.size(), rules.templateBrackets)) {
			int n = part.first;
			if (!isIdent(span, n)) {
				continue; // destructuring: { a, b } = …
			}
			Symbol v = proto;
			v.kind = scope.kind == Scope::Class ? SymbolKind::Field : SymbolKind::Variable;
			v.name = span.str(n);
			v.isConst = isConst;
			v.signature = span.join(0, part.second);
			int eq = -1;
			for (int k = n + 1; k < part.second; ++k) {
				if (span.is(k, "=")) {
					eq = k;
					break;
				}
			}
			if (span.is(n + 1, ":")) {
				v.type = span.join(n + 2, eq > 0 ? eq : part.second);
			} else if (eq > 0) {
				const QString init = span.join(eq + 1, part.second);
				const QString literal = TypeSystem::literalType(init, rules);
				v.type = literal.isEmpty() ? QStringLiteral("@expr:") + init : literal;
			}
			out << v;
		}
		return out;
	}
	// this.name = … (fields set in methods), name = … / name: T (class fields).
	if (span.is(i, "this") && span.is(i + 1, ".") && isIdent(span, i + 2) && span.is(i + 3, "=")) {
		Symbol f;
		f.kind = SymbolKind::Field;
		f.name = span.str(i + 2);
		f.container = scope.className;
		const QString init = span.join(i + 4, span.size());
		const QString literal = TypeSystem::literalType(init, rules);
		f.type = literal.isEmpty() ? QStringLiteral("@expr:") + init : literal;
		f.signature = span.join(0, span.size());
		out << f;
		return out;
	}
	if (scope.kind == Scope::Class && isIdent(span, i)) {
		Symbol f = proto;
		f.name = span.str(i);
		f.container = scope.className;
		f.signature = span.join(0, span.size());
		if (span.is(i + 1, "(")) {
			f.kind = SymbolKind::Method; // interface / abstract method
			const int close = matching(span, i + 1);
			const int colon = findTop(span, { ":" }, close + 1);
			f.type = colon > 0 ? span.join(colon + 1, span.size()) : QString();
		} else if (span.is(i + 1, ":") || span.is(i + 1, "=") || span.is(i + 1, "?")) {
			f.kind = SymbolKind::Field;
			const int colon = span.is(i + 1, "?") ? i + 2 : i + 1;
			const int eq = findTop(span, { "=" }, i + 1);
			if (span.is(colon, ":")) {
				f.type = span.join(colon + 1, eq > 0 ? eq : span.size());
			} else if (eq > 0) {
				f.type = TypeSystem::literalType(span.join(eq + 1, span.size()), rules);
			}
		} else {
			return out;
		}
		out << f;
	}
	return out;
}

} // namespace Completion::Patterns
