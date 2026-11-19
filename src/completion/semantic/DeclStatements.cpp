// Declarations in statements: C-family typed declarations, enum members, struct fields, imports,
// Rust / Go / Kotlin / Swift bindings. Python and JS/TS are in DeclScripts.cpp.
#include "completion/semantic/PatternTools.h"
#include "completion/semantic/TypeSystem.h"

namespace Completion::Patterns {

QList<Symbol> typedDeclaration(const LanguageRules &rules, const Span &s, int start, const Scope &scope)
{
	QList<Symbol> out;
	Symbol proto;
	start = skipModifiers(s, start, &proto);
	if (start >= s.size()) {
		return out;
	}
	const QString first = s.str(start);
	if (first == QLatin1String("return") || first == QLatin1String("throw") || first == QLatin1String("delete") || first == QLatin1String("goto")
		|| first == QLatin1String("case") || first == QLatin1String("break") || first == QLatin1String("continue") || first == QLatin1String("new")
		|| first == QLatin1String("co_return") || first == QLatin1String("yield") || first == QLatin1String("await") || first == QLatin1String("else")) {
		return out;
	}
	const auto parts = splitCommas(s, start, s.size(), rules.templateBrackets);
	QString sharedType;
	for (int p = 0; p < parts.size(); ++p) {
		const int a = parts.at(p).first;
		const int b = parts.at(p).second;
		const int stop = [&] {
			for (int i = a; i < b; ++i) {
				const QString v = s.str(i);
				if (v == QLatin1String("=") || v == QLatin1String("(") || v == QLatin1String("{") || v == QLatin1String("[") || v == QLatin1String(":")) {
					return i;
				}
			}
			return b;
		}();
		int name = stop - 1;
		if (!isIdent(s, name)) {
			continue;
		}
		Symbol sym = proto;
		sym.name = s.str(name);
		if (p == 0) {
			if (!plausibleType(s, a, name, rules)) {
				return out;
			}
			sharedType = s.join(a, name);
		} else if (name > a) {
			sharedType = s.join(a, name); // "int a, *b" keeps it simple
		}
		sym.type = sharedType;
		sym.signature = s.join(start, b);
		sym.container = scope.className;
		const bool call = stop < b && s.is(stop, "(");
		if (call && (scope.kind == Scope::Class || scope.kind == Scope::File || scope.kind == Scope::Namespace)) {
			// A function declaration (prototype or member).
			sym.kind = scope.kind == Scope::Class ? SymbolKind::Method : SymbolKind::Function;
			const int close = matching(s, stop);
			sym.params.clear();
			for (const Symbol &param : parameters(rules, s, stop, close)) {
				sym.params << param.signature;
			}
			sym.isConst = close + 1 < b && s.is(close + 1, "const");
			if (s.is(name - 1, "::")) {
				sym.container = s.str(name - 2);
			}
			if (sym.name == scope.className) {
				sym.kind = SymbolKind::Constructor;
			}
			out << sym;
			return out; // "int f(), g();" is rare
		}
		sym.kind = scope.kind == Scope::Class ? SymbolKind::Field : SymbolKind::Variable;
		if (stop < b && s.is(stop, "=")) {
			const QString init = s.join(stop + 1, b);
			if (TypeSystem::normalize(sym.type) == QLatin1String("auto") || TypeSystem::normalize(sym.type) == QLatin1String("var")) {
				const QString literal = TypeSystem::literalType(init, rules);
				sym.type = literal.isEmpty() ? QStringLiteral("@expr:") + init : literal;
			}
		}
		if (stop < b && s.is(stop, "[") && !sym.type.endsWith(QLatin1String("[]"))) {
			sym.type += QStringLiteral("[]"); // int values[10]
		}
		if (sym.type.contains(QLatin1String("const")) && !sym.type.contains(QLatin1Char('*'))) {
			sym.isConst = true;
		}
		out << sym;
	}
	return out;
}

QList<Symbol> enumMembers(const Span &s, const Scope &scope)
{
	QList<Symbol> out;
	for (const auto &part : splitCommas(s, 0, s.size(), false)) {
		if (isIdent(s, part.first)) {
			Symbol m;
			m.kind = SymbolKind::EnumMember;
			m.name = s.str(part.first);
			m.container = scope.name;
			m.type = scope.name;
			m.signature = s.join(part.first, part.second);
			out << m;
		}
	}
	return out;
}

// "name: Type, other: Type" fields (Rust structs, Swift / Kotlin properties), or "Name Type" lines (Go).
QList<Symbol> fieldList(const LanguageRules &rules, const Span &s, const Scope &scope)
{
	QList<Symbol> out;
	QList<QPair<int, int>> parts;
	if (rules.family == Family::Go) {
		int start = 0;
		for (int i = 1; i <= s.size(); ++i) {
			if (i == s.size() || s.at(i).line != s.at(i - 1).line) {
				parts << qMakePair(start, i);
				start = i;
			}
		}
	} else {
		parts = splitCommas(s, 0, s.size(), true);
	}
	for (const auto &part : parts) {
		int i = part.first;
		Symbol f;
		i = skipModifiers(s, i, &f);
		if (!isIdent(s, i)) {
			continue;
		}
		f.kind = SymbolKind::Field;
		f.name = s.str(i);
		f.container = scope.className;
		f.signature = s.join(part.first, part.second);
		if (rules.family == Family::Go) {
			f.type = s.join(i + 1, part.second).section(QLatin1Char('`'), 0, 0).trimmed();
			if (f.type.isEmpty() || f.type.startsWith(QLatin1Char('('))) {
				continue; // an interface method or an embedded type
			}
		} else if (s.is(i + 1, ":")) {
			const int eq = findTop(s, { "=" }, i + 2, true);
			f.type = s.join(i + 2, eq < 0 || eq > part.second ? part.second : eq);
		} else {
			continue;
		}
		out << f;
	}
	return out;
}

QList<Symbol> statement(const LanguageRules &rules, const Span &span, const Scope &scope, QStringList *imports)
{
	QList<Symbol> out;
	if (span.isEmpty()) {
		return out;
	}
	if (scope.enumBody) {
		return enumMembers(span, scope);
	}
	const QString first = span.str(0);
	// Imports.
	if (first == QLatin1String("import") || first == QLatin1String("from") || first == QLatin1String("use") || first == QLatin1String("using")
		|| first == QLatin1String("require") || first == QLatin1String("package")) {
		if (imports && first != QLatin1String("package")) {
			imports->append(span.join(1, span.size()));
		}
		// Names the import binds: "import a as b", "from x import y, z", "import { a, b } from".
		const int as = findTop(span, { "as" });
		QList<int> names;
		if (as > 0 && isIdent(span, as + 1)) {
			names << as + 1;
		} else if (first == QLatin1String("from") || span.is(1, "{")) {
			const int importAt = findTop(span, { "import" });
			const int fromAt = findTop(span, { "from" }, 1);
			const int a = first == QLatin1String("from") ? importAt + 1 : 1;
			const int b = first == QLatin1String("from") ? span.size() : (fromAt > 0 ? fromAt : span.size());
			for (int i = a; i < b; ++i) {
				if (isIdent(span, i) && !span.is(i - 1, "as") && !span.is(i + 1, "as")) {
					names << i;
				}
			}
		} else if (first == QLatin1String("import") && isIdent(span, 1)) {
			names << (span.is(2, "from") ? 1 : span.size() - 1);
		}
		for (int i : names) {
			if (isIdent(span, i)) {
				Symbol m;
				m.kind = SymbolKind::Module;
				m.name = span.str(i);
				m.signature = span.join(0, span.size());
				out << m;
			}
		}
		return out;
	}
	switch (rules.family) {
	case Family::Python:
		return pythonStatement(rules, span, scope);
	case Family::Script:
		return scriptStatement(rules, span, scope);
	case Family::Rust: {
		if (scope.kind == Scope::Class && !span.is(0, "fn") && findTop(span, { ":" }) > 0) {
			return fieldList(rules, span, scope);
		}
		Symbol proto;
		int i = skipModifiers(span, 0, &proto);
		if (span.is(i, "let") || span.is(i, "const") || span.is(i, "static")) {
			++i;
			if (span.is(i, "mut")) {
				++i;
			}
			if (!isIdent(span, i)) {
				return out;
			}
			Symbol v = proto;
			v.kind = span.is(0, "const") || span.is(0, "static") ? SymbolKind::Constant : SymbolKind::Variable;
			v.name = span.str(i);
			v.signature = span.join(0, span.size());
			const int eq = findTop(span, { "=" }, i, true);
			if (span.is(i + 1, ":")) {
				v.type = span.join(i + 2, eq > 0 ? eq : span.size());
			} else if (eq > 0) {
				const QString init = span.join(eq + 1, span.size());
				const QString literal = TypeSystem::literalType(init, rules);
				v.type = literal.isEmpty() ? QStringLiteral("@expr:") + init : literal;
			}
			out << v;
		} else if (span.is(i, "type") && isIdent(span, i + 1)) {
			Symbol t;
			t.kind = SymbolKind::TypeAlias;
			t.name = span.str(i + 1);
			t.signature = span.join(0, span.size());
			out << t;
		}
		return out;
	}
	case Family::Go: {
		if (scope.kind == Scope::Class) {
			return fieldList(rules, span, scope);
		}
		if (span.is(0, "var") || span.is(0, "const")) {
			if (!isIdent(span, 1)) {
				return out;
			}
			Symbol v;
			v.kind = span.is(0, "const") ? SymbolKind::Constant : SymbolKind::Variable;
			v.name = span.str(1);
			const int eq = findTop(span, { "=" });
			v.type = span.join(2, eq > 0 ? eq : span.size());
			if (v.type.isEmpty() && eq > 0) {
				v.type = TypeSystem::literalType(span.join(eq + 1, span.size()), rules);
			}
			v.signature = span.join(0, span.size());
			out << v;
			return out;
		}
		const int define = findTop(span, { ":=" });
		if (define > 0) {
			const QString init = span.join(define + 1, span.size());
			const auto targets = splitCommas(span, 0, define, false);
			for (int k = 0; k < targets.size(); ++k) {
				if (targets.at(k).second - targets.at(k).first != 1 || !isIdent(span, targets.at(k).first) || span.str(targets.at(k).first) == QLatin1String("_")) {
					continue;
				}
				Symbol v;
				v.kind = SymbolKind::Variable;
				v.name = span.str(targets.at(k).first);
				v.signature = span.join(0, span.size());
				if (targets.size() == 1) {
					const QString literal = TypeSystem::literalType(init, rules);
					v.type = literal.isEmpty() ? QStringLiteral("@expr:") + init : literal;
				} else if (k == targets.size() - 1 && v.name == QLatin1String("err")) {
					v.type = QStringLiteral("error");
				}
				out << v;
			}
		}
		return out;
	}
	case Family::CLike:
		if (rules.typeBeforeName) {
			if (first == QLatin1String("typedef") || (first == QLatin1String("using") && span.is(2, "="))) {
				Symbol t;
				t.kind = SymbolKind::TypeAlias;
				t.name = first == QLatin1String("using") ? span.str(1) : span.str(span.size() - 1);
				t.type = first == QLatin1String("using") ? span.join(3, span.size()) : span.join(1, span.size() - 1);
				t.signature = span.join(0, span.size());
				out << t;
				return out;
			}
			return typedDeclaration(rules, span, 0, scope);
		}
		// Kotlin / Swift / PHP: val x: T = …, var x = …, $x = …
		if ((span.is(0, "val") || span.is(0, "var") || span.is(0, "let")) && isIdent(span, 1)) {
			Symbol v;
			v.kind = scope.kind == Scope::Class ? SymbolKind::Property : SymbolKind::Variable;
			v.name = span.str(1);
			v.container = scope.className;
			v.isConst = !span.is(0, "var");
			const int eq = findTop(span, { "=" }, 2, true);
			if (span.is(2, ":")) {
				v.type = span.join(3, eq > 0 ? eq : span.size());
			} else if (eq > 0) {
				v.type = TypeSystem::literalType(span.join(eq + 1, span.size()), rules);
			}
			v.signature = span.join(0, span.size());
			out << v;
		}
		return out;
	default:
		return out;
	}
}


} // namespace Completion::Patterns
