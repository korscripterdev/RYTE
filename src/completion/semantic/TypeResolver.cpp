#include "completion/semantic/TypeResolver.h"
#include "completion/semantic/TypeSystem.h"

#include <QRegularExpression>
#include <QSet>

#include <optional>

namespace Completion {

namespace {

constexpr int kMaxDepth = 6;

// One step of a member chain: "name", "name(…)", "[…]".
struct Step {
	QString name;
	bool call = false;
	int indexes = 0; // number of [] after it
};

// "a.b(x, y)[0]->c" → a, b(), [0], c. Returns empty when the text is not a plain chain.
QList<Step> splitChain(const QString &expression)
{
	QList<Step> steps;
	const QString e = expression.trimmed();
	int i = 0;
	const int n = int(e.size());
	while (i < n) {
		if (e.at(i).isSpace()) {
			++i;
			continue;
		}
		if (e.at(i) == QLatin1Char('.') || e.mid(i, 2) == QLatin1String("->") || e.mid(i, 2) == QLatin1String("::") || e.mid(i, 2) == QLatin1String("?.")) {
			i += e.at(i) == QLatin1Char('.') ? 1 : 2;
			continue;
		}
		if (e.at(i).isLetter() || e.at(i) == QLatin1Char('_') || e.at(i) == QLatin1Char('$')) {
			Step s;
			const int start = i;
			while (i < n && (e.at(i).isLetterOrNumber() || e.at(i) == QLatin1Char('_') || e.at(i) == QLatin1Char('$'))) {
				++i;
			}
			s.name = e.mid(start, i - start);
			steps << s;
			continue;
		}
		if ((e.at(i) == QLatin1Char('(') || e.at(i) == QLatin1Char('[')) && !steps.isEmpty()) {
			const QChar open = e.at(i);
			const QChar close = open == QLatin1Char('(') ? QLatin1Char(')') : QLatin1Char(']');
			int depth = 0;
			for (; i < n; ++i) {
				if (e.at(i) == open) {
					++depth;
				} else if (e.at(i) == close && --depth == 0) {
					++i;
					break;
				}
			}
			if (open == QLatin1Char('(')) {
				steps.last().call = true;
			} else {
				++steps.last().indexes;
			}
			continue;
		}
		if (e.at(i) == QLatin1Char('!') || e.at(i) == QLatin1Char('?') || e.at(i) == QLatin1Char('*') || e.at(i) == QLatin1Char('&')) {
			++i; // Kotlin/Swift "!!", "?", deref and address-of do not change the member set
			continue;
		}
		return {}; // operators, literals: not a chain
	}
	return steps;
}

} // namespace

TypeResolver::TypeResolver(const LanguageRules &rules, const FileModel &model, const SymbolSource *project)
	: m_rules(rules)
	, m_model(model)
	, m_project(project)
	, m_scope(model)
{
}

QString TypeResolver::typeOf(const QString &expression, int offset) const
{
	return typeOfChain(expression, offset, 0);
}

QString TypeResolver::typeOfSymbol(const Symbol &symbol, int offset) const
{
	if (isCallable(symbol.kind) || isTypeKind(symbol.kind)) {
		return symbol.type;
	}
	return resolve(symbol.type, offset, 0);
}

QString TypeResolver::resolve(const QString &type, int offset, int depth) const
{
	if (depth > kMaxDepth) {
		return QString();
	}
	if (type.startsWith(QLatin1String("@expr:"))) {
		return typeOfChain(type.mid(6), offset, depth + 1);
	}
	if (type.startsWith(QLatin1String("@elem:"))) {
		const QString container = typeOfChain(type.mid(6), offset, depth + 1);
		return TypeSystem::elementType(container, m_rules);
	}
	return type;
}

QString TypeResolver::typeOfChain(const QString &expression, int offset, int depth) const
{
	if (depth > kMaxDepth) {
		return QString();
	}
	const QString literal = TypeSystem::literalType(expression, m_rules);
	if (!literal.isEmpty()) {
		return literal;
	}
	const QList<Step> steps = splitChain(expression);
	if (steps.isEmpty()) {
		return QString();
	}
	QString type;
	const Step &head = steps.first();
	if (head.name == m_rules.selfName || head.name == QLatin1String("self") || head.name == QLatin1String("this")) {
		type = m_scope.classAt(offset);
	} else if (const Symbol *local = m_scope.find(head.name, offset)) {
		if (isTypeKind(local->kind)) {
			type = head.call ? local->name : local->name; // Foo(…) constructs, Foo.x is static access
		} else if (isCallable(local->kind)) {
			type = head.call ? local->type : QString();
		} else {
			type = resolve(local->type, local->position >= 0 ? local->position : offset, depth + 1);
		}
	} else if (const auto declared = typeDeclaration(head.name)) {
		type = declared->name;
	} else if (m_project) {
		const QList<Symbol> found = m_project->lookup(m_rules.id, head.name, 1);
		if (!found.isEmpty()) {
			type = isCallable(found.first().kind) ? (head.call ? found.first().type : QString()) : found.first().type;
		}
	}
	for (int k = 0; k < head.indexes; ++k) {
		type = TypeSystem::elementType(type, m_rules);
	}
	for (int i = 1; i < steps.size() && !type.isEmpty(); ++i) {
		type = memberType(type, steps.at(i).name, steps.at(i).call, depth + 1);
		for (int k = 0; k < steps.at(i).indexes; ++k) {
			type = TypeSystem::elementType(type, m_rules);
		}
	}
	return TypeSystem::normalize(type);
}

QString TypeResolver::memberType(const QString &ownerType, const QString &member, bool call, int depth) const
{
	if (depth > kMaxDepth) {
		return QString();
	}
	for (const Symbol &m : membersOf(ownerType, 2000)) {
		if (m.name != member) {
			continue;
		}
		if (isCallable(m.kind) && !call) {
			return QString(); // a method reference, not its result
		}
		QString t = m.type;
		// Generic element access: vector<Item>::front() → Item, Option<T>::unwrap() → T.
		if (t == QLatin1String("T") || t == QLatin1String("@elem")) {
			t = TypeSystem::elementType(ownerType, m_rules);
		} else if (t == QLatin1String("@self")) {
			t = ownerType;
		}
		return resolve(t, m.position >= 0 ? m.position : 0, depth + 1);
	}
	return QString();
}

QList<Symbol> TypeResolver::membersOf(const QString &type, int limit) const
{
	QList<Symbol> out;
	QSet<QString> seen;
	collectMembers(TypeSystem::normalize(type), &out, &seen, 0, limit);
	return out;
}

void TypeResolver::collectMembers(const QString &typeName, QList<Symbol> *out, QSet<QString> *seen, int depth, int limit) const
{
	if (typeName.isEmpty() || depth > 4 || out->size() >= limit) {
		return;
	}
	const QString base = typeName.endsWith(QLatin1String("[]")) && m_rules.family == Family::Script ? QStringLiteral("Array") : TypeSystem::baseName(typeName);
	if (seen->contains(QStringLiteral("type:") + base)) {
		return;
	}
	seen->insert(QStringLiteral("type:") + base);
	const auto add = [&](const Symbol &s) {
		if (out->size() < limit && !seen->contains(s.name)) {
			seen->insert(s.name);
			*out << s;
		}
	};
	for (const Symbol *s : m_model.membersOf(base)) {
		add(*s);
	}
	if (m_project) {
		for (const Symbol &s : m_project->members(m_rules.id, base, limit)) {
			add(s);
		}
	}
	for (const Symbol &s : builtinMembers(m_rules, base)) {
		add(s);
	}
	if (const auto declared = typeDeclaration(base)) {
		for (const QString &b : basesOf(*declared)) {
			collectMembers(b, out, seen, depth + 1, limit);
		}
	}
}

std::optional<Symbol> TypeResolver::typeDeclaration(const QString &name) const
{
	if (name.isEmpty()) {
		return std::nullopt;
	}
	for (const Symbol &s : m_model.symbols) {
		if (s.name == name && isTypeKind(s.kind)) {
			return s;
		}
	}
	if (m_project) {
		for (const Symbol &s : m_project->lookup(m_rules.id, name, 4)) {
			if (isTypeKind(s.kind)) {
				return s;
			}
		}
	}
	return std::nullopt;
}

QStringList TypeResolver::basesOf(const Symbol &classSymbol) const
{
	// "class A : public B, C", "class A extends B implements C", "class A(B, C):", "struct A: B".
	QString sig = classSymbol.signature;
	const qsizetype nameAt = sig.indexOf(QRegularExpression(QStringLiteral("\\b%1\\b").arg(QRegularExpression::escape(classSymbol.name))));
	if (nameAt < 0) {
		return {};
	}
	sig = sig.mid(nameAt + classSymbol.name.size());
	static const QRegularExpression lead(QStringLiteral("^\\s*(<[^>]*>)?\\s*(:|extends|implements|\\()"));
	if (!lead.match(sig).hasMatch()) {
		return {};
	}
	sig.remove(QRegularExpression(QStringLiteral("\\b(public|private|protected|virtual|extends|implements|final)\\b")));
	QStringList out;
	static const QRegularExpression name(QStringLiteral("[A-Za-z_][\\w:.]*"));
	auto it = name.globalMatch(sig);
	while (it.hasNext() && out.size() < 6) {
		const QString n = it.next().captured(0).section(QLatin1String("::"), -1).section(QLatin1Char('.'), -1);
		if (n != QLatin1String("object") && n != QLatin1String("Object") && n != classSymbol.name) {
			out << n;
		}
	}
	return out;
}

} // namespace Completion
