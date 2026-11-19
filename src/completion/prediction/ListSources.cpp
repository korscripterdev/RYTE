#include "completion/prediction/Prediction.h"
#include "completion/semantic/TypeSystem.h"

#include <QHash>
#include <QSet>

namespace Completion::ListSources {

namespace {

bool matchesPrefix(const QString &name, const QString &prefix)
{
	if (prefix.isEmpty()) {
		return true;
	}
	if (name.startsWith(prefix, Qt::CaseInsensitive)) {
		return true;
	}
	// Camel humps and snake parts: "gNV" → getNameValue, "nv" → name_value.
	int p = 0;
	for (int i = 0; i < name.size() && p < prefix.size(); ++i) {
		const QChar c = name.at(i);
		const bool boundary = i == 0 || c.isUpper() || (i > 0 && (name.at(i - 1) == QLatin1Char('_') || name.at(i - 1) == QLatin1Char('$')));
		if (boundary && c.toLower() == prefix.at(p).toLower()) {
			++p;
		} else if (p > 0 && c.toLower() == prefix.at(p).toLower() && !boundary && name.at(i - 1).toLower() == prefix.at(p - 1).toLower()) {
			++p;
		}
	}
	return p == prefix.size() && prefix.size() >= 2 && name.at(0).toLower() == prefix.at(0).toLower();
}

} // namespace

Candidate fromSymbol(const Symbol &symbol, const SynthesisInput &in, Origin origin, const QString &type)
{
	Candidate c;
	c.label = symbol.name;
	c.insertText = symbol.name;
	c.kind = symbol.kind;
	c.origin = origin;
	c.documentation = symbol.doc;
	c.replaceBefore = int(in.context.prefix.size());
	if (isCallable(symbol.kind)) {
		c.detail = symbol.signature.isEmpty() ? symbol.name + QStringLiteral("(") + symbol.params.join(QStringLiteral(", ")) + QStringLiteral(")") : symbol.signature;
		if (!symbol.type.isEmpty() && !c.detail.contains(symbol.type)) {
			c.detail += QStringLiteral(" → ") + symbol.type;
		}
	} else {
		c.detail = type.startsWith(QLatin1Char('@')) ? QString() : type;
	}
	return c;
}

QList<Candidate> scope(const SynthesisInput &in)
{
	QList<Candidate> out;
	const QString &prefix = in.context.prefix;
	for (const ScopeQuery::Visible &v : in.types.scope().visibleAt(in.request.position)) {
		const Symbol &s = *v.symbol;
		if (s.kind == SymbolKind::Module && in.context.place == CursorContext::TypeName) {
			continue;
		}
		if (!matchesPrefix(s.name, prefix) || s.name == prefix) {
			continue;
		}
		Candidate c = fromSymbol(s, in, Origin::Scope, s.type);
		// Distance as a feature: 0 for the innermost scope.
		c.score = -0.04 * v.distance;
		out << c;
		if (in.cancel.stop() || out.size() > 400) {
			break;
		}
	}
	return out;
}

QList<Candidate> members(const SynthesisInput &in)
{
	QList<Candidate> out;
	const CursorContext &ctx = in.context;
	if (ctx.receiverType.isEmpty()) {
		return out;
	}
	const bool selfAccess = ctx.receiver == in.rules.selfName || ctx.receiver == QLatin1String("this") || ctx.receiver == QLatin1String("self");
	const bool staticAccess = ctx.accessOperator == QLatin1String("::");
	for (const Symbol &m : in.types.membersOf(ctx.receiverType)) {
		if (!matchesPrefix(m.name, ctx.prefix)) {
			continue;
		}
		// Private members only from inside the class.
		if (m.access == Access::Private && !selfAccess && ctx.className != TypeSystem::baseName(ctx.receiverType)) {
			continue;
		}
		if (staticAccess && in.rules.hasScopeOperator && !m.isStatic && m.kind != SymbolKind::EnumMember && !isTypeKind(m.kind) && ctx.function >= 0
			&& !selfAccess && ctx.className != TypeSystem::baseName(ctx.receiverType)) {
			continue;
		}
		Candidate c = fromSymbol(m, in, Origin::Member, m.type);
		c.score = m.file.isEmpty() && m.position >= 0 ? 0.05 : 0;
		out << c;
	}
	return out;
}

QList<Candidate> keywords(const SynthesisInput &in)
{
	QList<Candidate> out;
	const QString &prefix = in.context.prefix;
	if (prefix.isEmpty() || in.context.place == CursorContext::Member) {
		return out;
	}
	QSet<QString> words = in.rules.keywords;
	if (in.context.place == CursorContext::TypeName || in.context.place == CursorContext::Declaration) {
		words = in.rules.typeKeywords;
	}
	for (const QString &k : words) {
		if (k.startsWith(prefix) && k != prefix) {
			Candidate c;
			c.label = k;
			c.insertText = k;
			c.kind = SymbolKind::Keyword;
			c.origin = Origin::Keyword;
			c.replaceBefore = int(prefix.size());
			out << c;
		}
	}
	return out;
}

QList<Candidate> project(const SynthesisInput &in, const SymbolSource *index)
{
	QList<Candidate> out;
	if (!index || in.context.prefix.size() < 2 || in.context.place == CursorContext::Member) {
		return out;
	}
	for (const Symbol &s : index->withPrefix(in.rules.id, in.context.prefix, 60)) {
		if (s.file == in.request.filePath || s.name == in.context.prefix) {
			continue;
		}
		Candidate c = fromSymbol(s, in, Origin::Project, s.type);
		if (in.context.place == CursorContext::TypeName && !isTypeKind(s.kind)) {
			continue;
		}
		out << c;
	}
	return out;
}

QList<Candidate> words(const SynthesisInput &in, const QList<Token> &tokens)
{
	QList<Candidate> out;
	const QString &prefix = in.context.prefix;
	if (prefix.size() < 2) {
		return out;
	}
	// Identifier frequency in the file; the word being typed itself does not count.
	QHash<QString, int> counts;
	for (const Token &t : tokens) {
		if (t.kind != Token::Identifier || t.length <= prefix.size() || t.start == in.context.prefixStart) {
			continue;
		}
		const QStringView w = tokenText(in.request.text, t);
		if (w.startsWith(prefix, Qt::CaseInsensitive)) {
			++counts[w.toString()];
		}
		if (counts.size() > 300) {
			break;
		}
	}
	for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
		Candidate c;
		c.label = it.key();
		c.insertText = it.key();
		c.kind = SymbolKind::Unknown;
		c.origin = Origin::Scope;
		c.rule = QStringLiteral("words");
		c.replaceBefore = int(prefix.size());
		c.score = -0.2 + qMin(0.15, 0.02 * it.value());
		out << c;
	}
	return out;
}

} // namespace Completion::ListSources
