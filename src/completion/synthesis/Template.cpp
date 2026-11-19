#include "completion/synthesis/Synthesis.h"
#include "completion/semantic/TypeSystem.h"

#include <QSet>

namespace Completion {

namespace Template {

QString block(const LanguageRules &rules, const QString &header, const QStringList &body, const QString &indent, const QString &unit)
{
	QStringList lines;
	const bool braces = !rules.indentBlocks && rules.family != Family::Lua && rules.family != Family::Ruby;
	lines << header + (braces ? QStringLiteral(" {") : rules.indentBlocks ? QStringLiteral(":") : QString());
	for (const QString &b : body) {
		lines << indent + unit + b; // an empty body line is indented too: the caret goes there
	}
	if (braces) {
		lines << indent + QStringLiteral("}");
	} else if (rules.family == Family::Lua || rules.family == Family::Ruby) {
		lines << indent + QStringLiteral("end");
	}
	return lines.join(QLatin1Char('\n'));
}

QString statementEnd(const LanguageRules &rules)
{
	return rules.statementEnd;
}

QString singular(const QString &plural)
{
	static const QHash<QString, QString> irregular { { QStringLiteral("children"), QStringLiteral("child") },
		{ QStringLiteral("people"), QStringLiteral("person") }, { QStringLiteral("men"), QStringLiteral("man") },
		{ QStringLiteral("indices"), QStringLiteral("index") }, { QStringLiteral("data"), QStringLiteral("item") },
		{ QStringLiteral("criteria"), QStringLiteral("criterion") } };
	QString base = plural;
	// m_items → items, self.items → items
	base = base.section(QLatin1Char('.'), -1).section(QLatin1String("->"), -1);
	base = bareName(base);
	const QString lower = base.toLower();
	if (irregular.contains(lower)) {
		return irregular.value(lower);
	}
	// fooList / fooArray / fooVec → foo
	for (const char *suffix : { "List", "Array", "Vec", "Set", "s_list" }) {
		const QString s = QString::fromLatin1(suffix);
		if (base.endsWith(s) && base.size() > s.size()) {
			return base.left(base.size() - s.size());
		}
	}
	if (lower.endsWith(QLatin1String("ies")) && base.size() > 3) {
		return base.left(base.size() - 3) + QStringLiteral("y");
	}
	if ((lower.endsWith(QLatin1String("ses")) || lower.endsWith(QLatin1String("xes")) || lower.endsWith(QLatin1String("ches"))
			|| lower.endsWith(QLatin1String("shes")))
		&& base.size() > 4) {
		return base.left(base.size() - 2);
	}
	if (lower.endsWith(QLatin1Char('s')) && !lower.endsWith(QLatin1String("ss")) && base.size() > 2) {
		return base.left(base.size() - 1);
	}
	return QStringLiteral("item");
}

QString unique(const QString &name, const QList<ScopeQuery::Visible> &visible)
{
	QSet<QString> taken;
	for (const auto &v : visible) {
		taken.insert(v.symbol->name);
	}
	if (!taken.contains(name)) {
		return name;
	}
	for (int i = 2; i < 100; ++i) {
		const QString n = name + QString::number(i);
		if (!taken.contains(n)) {
			return n;
		}
	}
	return name;
}

QString bareName(const QString &field)
{
	QString n = field;
	if (n.startsWith(QLatin1String("m_")) && n.size() > 2) {
		n = n.mid(2);
	} else if (n.startsWith(QLatin1Char('_')) && n.size() > 1) {
		n = n.mid(1);
	} else if (n.endsWith(QLatin1Char('_')) && n.size() > 1) {
		n.chop(1);
	} else if (n.size() > 1 && n.at(0) == QLatin1Char('m') && n.at(1).isUpper()) {
		n = n.mid(1);
		n[0] = n.at(0).toLower(); // mWidth → width
	}
	return n;
}

QString capitalized(const QString &name)
{
	if (name.isEmpty()) {
		return name;
	}
	return name.at(0).toUpper() + name.mid(1);
}

QString memberPrefix(const FileModel &model)
{
	int m = 0;
	int underscore = 0;
	int plain = 0;
	for (const Symbol &s : model.symbols) {
		if (s.kind != SymbolKind::Field) {
			continue;
		}
		if (s.name.startsWith(QLatin1String("m_"))) {
			++m;
		} else if (s.name.startsWith(QLatin1Char('_'))) {
			++underscore;
		} else {
			++plain;
		}
	}
	if (m > plain && m >= underscore) {
		return QStringLiteral("m_");
	}
	if (underscore > plain) {
		return QStringLiteral("_");
	}
	return QString();
}

QString escapeSnippet(const QString &text)
{
	QString out = text;
	out.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
	out.replace(QLatin1Char('$'), QLatin1String("\\$"));
	out.replace(QLatin1Char('}'), QLatin1String("\\}"));
	return out;
}

} // namespace Template

namespace Constraints {

QList<Pick> variables(const SynthesisInput &in, const QString &expected, int limit)
{
	QList<Pick> out;
	const bool wantContainer = expected == QLatin1String("@container");
	for (const ScopeQuery::Visible &v : in.types.scope().visibleAt(in.request.position)) {
		const Symbol &s = *v.symbol;
		if (s.kind != SymbolKind::Variable && s.kind != SymbolKind::Parameter && s.kind != SymbolKind::Field && s.kind != SymbolKind::Property
			&& s.kind != SymbolKind::Constant) {
			continue;
		}
		const QString type = in.types.typeOfSymbol(s, s.position >= 0 ? s.position : in.request.position);
		int score = 0;
		if (wantContainer) {
			// Untyped code: a plural name with an unknown type is most likely a collection.
			const bool plural = type.isEmpty() && in.rules.depth != Depth::Words && s.name.size() > 3
				&& s.name.endsWith(QLatin1Char('s')) && !s.name.endsWith(QLatin1String("ss")) && Template::singular(s.name) != QLatin1String("item");
			if (!TypeSystem::isContainer(type, in.rules) && !plural) {
				continue;
			}
			score = plural ? 6 : 10;
		} else if (!expected.isEmpty()) {
			const int c = TypeSystem::compatibility(expected, type);
			if (c <= 1) {
				continue; // unknown or incompatible: never generated
			}
			score = c * 5;
		}
		score -= v.distance; // closer scopes first
		if (s.position >= 0 && s.position <= in.request.position) {
			score += qMax(0, 4 - (in.request.position - s.position) / 400); // recently declared
		}
		out << Pick { &s, type, score };
	}
	std::stable_sort(out.begin(), out.end(), [](const Pick &a, const Pick &b) { return a.score > b.score; });
	return out.mid(0, limit);
}

} // namespace Constraints

} // namespace Completion
