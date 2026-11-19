// Block headers: "for (…)", "class A : B", "int f(int x) const", "def f(x):", lambdas.
#include "completion/semantic/PatternTools.h"
#include "completion/semantic/TypeSystem.h"

namespace Completion::Patterns {

// Loop variables of "for (T x : xs)", "for x in xs", "for (const [k, v] of m)", "for i, x := range xs".
QList<Symbol> loopVariables(const LanguageRules &rules, const Span &s, int from, int to)
{
	QList<Symbol> out;
	int split = -1;
	for (int i = from; i < to; ++i) {
		const QString v = s.str(i);
		if (v == QLatin1String(":") || v == QLatin1String("in") || v == QLatin1String("of") || v == QLatin1String(":=")) {
			split = i;
			break;
		}
		if (v == QLatin1String(";")) {
			break;
		}
	}
	if (split < 0) {
		// "for (int i = 0; …)": the first clause is a declaration.
		int semi = from;
		while (semi < to && !s.is(semi, ";")) {
			++semi;
		}
		Span clause { s.text, s.tokens, s.from + from, s.from + semi };
		Scope block;
		block.kind = Scope::Block;
		return statement(rules, clause, block, nullptr);
	}
	QString iterable = s.join(split + 1, to);
	if (s.is(split, ":=") && s.is(split + 1, "range")) {
		iterable = s.join(split + 2, to);
	}
	// Names before the split; a type before them in typed languages.
	QList<int> names;
	for (int i = from; i < split; ++i) {
		if (isIdent(s, i)) {
			names << i;
		}
	}
	if (names.isEmpty()) {
		return out;
	}
	const bool keyValue = s.is(split, ":=") || (rules.family == Family::Go);
	const bool destructured = names.size() > 1 && !rules.typeBeforeName;
	for (int k = 0; k < names.size(); ++k) {
		Symbol v;
		v.kind = SymbolKind::Variable;
		v.name = s.str(names.at(k));
		if (rules.typeBeforeName && k == names.size() - 1 && names.at(k) > from) {
			v.type = s.join(from, names.at(k)); // "const auto &item"
			if (TypeSystem::normalize(v.type) == QLatin1String("auto") || TypeSystem::normalize(v.type) == QLatin1String("var")) {
				v.type = QStringLiteral("@elem:") + iterable;
			}
		} else if (rules.typeBeforeName) {
			continue; // part of the type
		} else if (keyValue && k == 0 && names.size() == 2) {
			v.type = QStringLiteral("int"); // Go index
		} else if (!destructured || k == names.size() - 1) {
			v.type = QStringLiteral("@elem:") + iterable;
		}
		v.signature = s.join(from, to);
		out << v;
	}
	return out;
}

// Declarations "Type name = …", possibly several "Type a, b = 2".
Header header(const LanguageRules &rules, const Span &span, const Scope &outer)
{
	Header h;
	if (span.isEmpty()) {
		return h;
	}
	Symbol proto;
	const int start = skipModifiers(span, 0, &proto);
	const QString first = span.str(qMin(start, span.size() - 1));
	const QString last = span.str(span.size() - 1);
	// Lambdas, initializers and arrow functions: the statement continues after the block.
	if (last == QLatin1String("=") || last == QLatin1String("=>") || last == QLatin1String("(") || last == QLatin1String(",") || last == QLatin1String("return")
		|| findTop(span, { "=", ":=" }) >= 0 || first == QLatin1String("return") || (rules.family == Family::Script && last == QLatin1String(":"))) {
		h.continues = true;
		h.kind = Scope::Block;
		h.name = QStringLiteral("lambda");
		const int arrow = findTop(span, { "=>" });
		const int open = arrow > 0 && span.is(arrow - 1, ")") ? [&] {
			int depth = 0;
			for (int i = arrow - 1; i >= 0; --i) {
				if (span.at(i).kind == Token::Close) {
					++depth;
				} else if (span.at(i).kind == Token::Open && --depth == 0) {
					return i;
				}
			}
			return -1;
		}()
														: -1;
		if (open >= 0) {
			h.inner = parameters(rules, span, open, arrow - 1);
		} else {
			// C++ lambda "[&](int x) mutable {": the last parenthesized list.
			const int close = span.size() - 1;
			if (span.is(close, ")") || (close > 0 && (span.is(close - 1, ")")))) {
				for (int i = close; i >= 0; --i) {
					if (span.is(i, "(")) {
						h.inner = parameters(rules, span, i, matching(span, i));
						break;
					}
				}
			}
		}
		return h;
	}
	// Blocks of control statements.
	if (blockWords().contains(first) || (first == QLatin1String("let") && rules.family == Family::Rust)) {
		h.kind = Scope::Block;
		h.name = first;
		if (first == QLatin1String("for") || first == QLatin1String("foreach")) {
			int from = start + 1;
			int to = span.size();
			if (span.is(from, "(")) {
				to = matching(span, from);
				++from;
			}
			if (span.is(from, "await")) {
				++from;
			}
			h.inner = loopVariables(rules, span, from, to);
		} else if (first == QLatin1String("catch") && span.is(start + 1, "(")) {
			const Symbol p = parameter(rules, span, start + 2, matching(span, start + 1));
			if (!p.name.isEmpty()) {
				Symbol v = p;
				v.kind = SymbolKind::Variable;
				h.inner << v;
			}
		} else if ((first == QLatin1String("if") || first == QLatin1String("while")) && span.is(start + 1, "let")) {
			// if let Some(x) = expr
			for (int i = start + 2; i < span.size() && !span.is(i, "="); ++i) {
				if (isIdent(span, i) && !span.is(i + 1, "(") && !span.str(i).front().isUpper()) {
					Symbol v;
					v.kind = SymbolKind::Variable;
					v.name = span.str(i);
					h.inner << v;
				}
			}
		} else if (first == QLatin1String("with") || first == QLatin1String("except") || first == QLatin1String("using")) {
			const int as = findTop(span, { "as" });
			if (as > 0 && isIdent(span, as + 1)) {
				Symbol v;
				v.kind = SymbolKind::Variable;
				v.name = span.str(as + 1);
				v.type = first == QLatin1String("except") ? span.join(start + 1, as) : QStringLiteral("@expr:") + span.join(start + 1, as);
				h.inner << v;
			}
		} else if (first == QLatin1String("if") && rules.family == Family::Go) {
			const int semi = findTop(span, { ";" });
			if (semi > 0) {
				Span init { span.text, span.tokens, span.from + start + 1, span.from + semi };
				h.inner = statement(rules, init, outer, nullptr);
			}
		}
		return h;
	}
	// Classes, namespaces, impl blocks.
	int classAt = -1;
	for (int i = start; i < span.size(); ++i) {
		const QString v = span.str(i);
		if (classWords().contains(v) || (rules.family == Family::Go && v == QLatin1String("type"))) {
			classAt = i;
			break;
		}
		if (span.at(i).kind == Token::Open) {
			break;
		}
	}
	if (classAt >= 0) {
		const QString keyword = span.str(classAt);
		int nameAt = classAt + 1;
		if (span.is(nameAt, "class") || span.is(nameAt, "struct")) {
			++nameAt; // enum class / enum struct
		}
		if (keyword == QLatin1String("impl")) {
			// impl<T> Trait for Type<T> → Type
			const int forAt = findTop(span, { "for" }, classAt, true);
			nameAt = forAt > 0 ? forAt + 1 : classAt + 1;
			if (span.is(nameAt, "<")) {
				int depth = 0;
				for (; nameAt < span.size(); ++nameAt) {
					depth += span.is(nameAt, "<") - span.is(nameAt, ">");
					if (depth == 0) {
						++nameAt;
						break;
					}
				}
			}
		}
		while (nameAt < span.size() && !isIdent(span, nameAt)) {
			++nameAt;
		}
		h.kind = keyword == QLatin1String("namespace") || keyword == QLatin1String("module") || keyword == QLatin1String("mod") ? Scope::Namespace : Scope::Class;
		h.name = isIdent(span, nameAt) ? span.str(nameAt) : QString();
		h.enumBody = keyword == QLatin1String("enum");
		if (!h.name.isEmpty() && keyword != QLatin1String("impl") && keyword != QLatin1String("extension")) {
			Symbol c;
			c.name = h.name;
			c.kind = keyword == QLatin1String("struct") || (rules.family == Family::Go && span.is(nameAt + 1, "struct")) ? SymbolKind::Struct
				: keyword == QLatin1String("enum")																			? SymbolKind::Enum
				: keyword == QLatin1String("interface") || keyword == QLatin1String("trait") || keyword == QLatin1String("protocol")
					|| (rules.family == Family::Go && span.is(nameAt + 1, "interface"))
				? SymbolKind::Interface
				: h.kind == Scope::Namespace ? SymbolKind::Namespace
											 : SymbolKind::Class;
			c.signature = span.join(0, span.size());
			c.container = outer.className;
			h.symbols << c;
		}
		return h;
	}
	// Functions: a name followed by a parameter list at the top level.
	const int open = findTop(span, { "(" }, start, rules.templateBrackets && rules.typeBeforeName);
	if (open > 0) {
		int nameAt = open - 1;
		if (span.is(nameAt, ">") && rules.templateBrackets) { // generic function "fn f<T>(" / "T Foo<T>("
			int depth = 0;
			for (; nameAt > start; --nameAt) {
				depth += span.is(nameAt, ">") - span.is(nameAt, "<");
				if (depth == 0) {
					--nameAt;
					break;
				}
			}
		}
		// Go method receiver: func (r *T) name(
		Symbol receiver;
		if (rules.family == Family::Go && span.is(start, "func") && span.is(start + 1, "(")) {
			const int close = matching(span, start + 1);
			receiver = parameter(rules, span, start + 2, close);
			const int nextOpen = findTop(span, { "(" }, close + 1);
			if (nextOpen < 0) {
				return h;
			}
			return [&] {
				Span rest = span;
				Header g = header(rules, Span { span.text, span.tokens, span.from + close + 1, span.to }, outer);
				Q_UNUSED(rest)
				g.owner = TypeSystem::baseName(receiver.type);
				for (Symbol &s : g.symbols) {
					s.container = g.owner;
					s.kind = SymbolKind::Method;
				}
				receiver.kind = SymbolKind::Parameter;
				g.inner.prepend(receiver);
				return g;
			}();
		}
		if (!isIdent(span, nameAt)) {
			return h; // "if (", "operator()(": not handled
		}
		const QString name = span.str(nameAt);
		const int close = matching(span, open);
		Symbol f;
		f.name = name;
		f.kind = outer.kind == Scope::Class ? SymbolKind::Method : SymbolKind::Function;
		f.container = outer.className;
		f.isStatic = proto.isStatic;
		f.access = proto.access;
		if (span.is(nameAt - 1, "::")) {
			f.container = span.str(nameAt - 2);
			f.kind = SymbolKind::Method;
		}
		if (f.name == f.container) {
			f.kind = SymbolKind::Constructor;
		}
		// Return type: before the name (C family), after "->" / ":" (Rust, Swift, TypeScript, Kotlin, Python handled below).
		int typeStart = start;
		while (typeStart < nameAt && (span.is(typeStart, "function") || span.is(typeStart, "fn") || span.is(typeStart, "func") || span.is(typeStart, "fun")
										 || span.is(typeStart, "def") || span.is(typeStart, "template") || span.is(typeStart, "async"))) {
			++typeStart;
		}
		if (span.is(typeStart, "<")) { // template<…>
			int depth = 0;
			for (; typeStart < nameAt; ++typeStart) {
				depth += span.is(typeStart, "<") - span.is(typeStart, ">");
				if (depth == 0) {
					++typeStart;
					break;
				}
			}
		}
		int typeEnd = nameAt;
		if (span.is(nameAt - 1, "::")) {
			typeEnd = nameAt - 2; // "int Class::method(" → int
		}
		if (rules.typeBeforeName && typeEnd > typeStart) {
			f.type = span.join(typeStart, typeEnd);
		}
		const int arrow = findTop(span, { "->", ":" }, close + 1);
		if (arrow > close && !rules.typeBeforeName) {
			const int whereAt = findTop(span, { "where", "throws" }, arrow + 1);
			f.type = span.join(arrow + 1, whereAt > 0 ? whereAt : span.size());
		} else if (arrow > close && rules.typeBeforeName && span.is(arrow, "->")) {
			f.type = span.join(arrow + 1, span.size()); // auto f() -> T
		}
		if (rules.family == Family::Go && close + 1 < span.size()) {
			f.type = span.join(close + 1, span.size()); // func f() (int, error)
		}
		f.isConst = close + 1 < span.size() && span.is(close + 1, "const");
		const QList<Symbol> params = parameters(rules, span, open, close);
		for (const Symbol &p : params) {
			f.params << p.signature;
		}
		f.signature = span.join(0, span.size());
		h.kind = Scope::Function;
		h.name = name;
		h.owner = f.container;
		h.returnType = f.type;
		h.symbols << f;
		h.inner = params;
		// Python methods: "self" is the class.
		for (Symbol &p : h.inner) {
			if ((p.name == QLatin1String("self") || p.name == QLatin1String("cls")) && !f.container.isEmpty()) {
				p.type = f.container;
			}
		}
		return h;
	}
	h.kind = Scope::Block;
	return h;
}

} // namespace Completion::Patterns
