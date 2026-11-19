// Control flow rules: loops over containers, guards after nullable values, error checks, switch
// over enums, return values, try blocks.
#include "completion/semantic/TypeSystem.h"
#include "completion/synthesis/Synthesis.h"

#include <QRegularExpression>

namespace Completion {

namespace {

bool typedPrefix(const CursorContext &c, const char *word, int minimum)
{
	const QString w = QString::fromLatin1(word);
	return c.prefix.size() >= minimum && w.startsWith(c.prefix) && c.atLineStart;
}

// The candidate text for a block: header + body; the caret goes to the first body line.
Candidate blockCandidate(const SynthesisInput &in, const QString &rule, const QString &header, const QStringList &body, double confidence)
{
	const CursorContext &c = in.context;
	Candidate cand;
	cand.origin = Origin::Synthesis;
	cand.rule = rule;
	cand.kind = SymbolKind::Keyword;
	cand.insertText = Template::block(in.rules, header, body.isEmpty() ? QStringList { QString() } : body, c.indent, in.request.indentUnit);
	cand.label = header.trimmed();
	cand.replaceBefore = int(c.prefix.size());
	cand.confidence = confidence;
	const qsizetype firstBody = cand.insertText.indexOf(QLatin1Char('\n'));
	if (firstBody > 0) {
		const qsizetype end = cand.insertText.indexOf(QLatin1Char('\n'), firstBody + 1);
		cand.caretOffset = int(end < 0 ? cand.insertText.size() : end);
	}
	return cand;
}

QString loopHeader(const SynthesisInput &in, const QString &item, const QString &container, const QString &elementType)
{
	const LanguageRules &r = in.rules;
	const QString id = r.id;
	switch (r.family) {
	case Family::Python:
		return QStringLiteral("for %1 in %2").arg(item, container);
	case Family::Script:
		return QStringLiteral("for (const %1 of %2)").arg(item, container);
	case Family::Rust:
		return QStringLiteral("for %1 in &%2").arg(item, container);
	case Family::Go:
		return QStringLiteral("for _, %1 := range %2").arg(item, container);
	case Family::Lua:
		return QStringLiteral("for _, %1 in ipairs(%2) do").arg(item, container);
	case Family::Ruby:
		return QStringLiteral("%1.each do |%2|").arg(container, item);
	default:
		break;
	}
	if (id == QLatin1String("csharp")) {
		return QStringLiteral("foreach (var %1 in %2)").arg(item, container);
	}
	if (id == QLatin1String("php")) {
		return QStringLiteral("foreach (%1 as %2)").arg(container, item.startsWith(QLatin1Char('$')) ? item : QStringLiteral("$") + item);
	}
	if (id == QLatin1String("kotlin")) {
		return QStringLiteral("for (%1 in %2)").arg(item, container);
	}
	if (id == QLatin1String("swift")) {
		return QStringLiteral("for %1 in %2").arg(item, container);
	}
	if (id == QLatin1String("java")) {
		return QStringLiteral("for (%1 %2 : %3)").arg(elementType.isEmpty() ? QStringLiteral("var") : elementType, item, container);
	}
	if (id == QLatin1String("c")) {
		return QString(); // no range loops in C
	}
	return QStringLiteral("for (const auto &%1 : %2)").arg(item, container);
}

void forEachRule(const SynthesisInput &in, QList<Candidate> *out)
{
	const CursorContext &c = in.context;
	if (c.place != CursorContext::Statement || !(typedPrefix(c, "for", 3) || typedPrefix(c, "foreach", 4)) || c.function < 0) {
		return;
	}
	const auto visible = in.types.scope().visibleAt(in.request.position);
	int rank = 0;
	for (const Constraints::Pick &p : Constraints::variables(in, QStringLiteral("@container"), 3)) {
		const QString container = p.symbol->name;
		const QString item = Template::unique(Template::singular(container), visible);
		const QString header = loopHeader(in, item, container, TypeSystem::elementType(p.type, in.rules));
		if (header.isEmpty()) {
			continue;
		}
		// The loop's own header carries "do" / "|x|" for Lua / Ruby; blocks add "end".
		Candidate cand = blockCandidate(in, QStringLiteral("forEach"), header, {}, 0.62 - 0.12 * rank);
		cand.detail = p.type;
		*out << cand;
		++rank;
	}
}

// After "T *p = …;" / "x, err := …" / "x = d.get(…)": the check that usually follows.
void guardRule(const SynthesisInput &in, QList<Candidate> *out)
{
	const CursorContext &c = in.context;
	if (c.place != CursorContext::Statement || c.function < 0 || !(c.prefix.isEmpty() || typedPrefix(c, "if", 1))) {
		return;
	}
	if (c.prefix.isEmpty() && in.request.mode != Mode::Inline) {
		return;
	}
	// The last variable declared on the line above (a blank line in between is fine).
	const Symbol *last = nullptr;
	for (int i = int(in.model.symbols.size()) - 1; i >= 0; --i) {
		const Symbol &s = in.model.symbols.at(i);
		if (s.line >= c.line) {
			continue;
		}
		if (s.line < c.line - 2) {
			break;
		}
		if (s.kind == SymbolKind::Variable && in.model.symbolScope.at(i) == c.scope) {
			last = &s;
			break;
		}
	}
	if (!last) {
		return;
	}
	const QString type = in.types.typeOfSymbol(*last, last->position);
	const QString ret = TypeSystem::defaultValue(c.returnType, in.rules);
	const QString end = Template::statementEnd(in.rules);
	const QString returnLine = QStringLiteral("return") + (ret.isEmpty() ? QString() : QStringLiteral(" ") + ret) + end;
	if (in.rules.family == Family::Go && last->name == QLatin1String("err")) {
		// Zero values for every result but the error.
		QStringList values;
		QString results = c.returnType.trimmed();
		if (results.startsWith(QLatin1Char('(')) && results.endsWith(QLatin1Char(')'))) {
			results = results.mid(1, results.size() - 2);
		}
		for (const QString &r : results.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
			const QString t = r.trimmed().section(QLatin1Char(' '), -1);
			if (t == QLatin1String("error")) {
				values << QStringLiteral("err");
			} else {
				const QString zero = TypeSystem::defaultValue(t, in.rules);
				values << (zero.isEmpty() ? (TypeSystem::isNumeric(t) ? QStringLiteral("0") : TypeSystem::isString(t) ? QStringLiteral("\"\"") : t + QStringLiteral("{}")) : zero);
			}
		}
		const QString line = values.isEmpty() ? QStringLiteral("return") : QStringLiteral("return ") + values.join(QStringLiteral(", "));
		*out << blockCandidate(in, QStringLiteral("errorCheck"), QStringLiteral("if err != nil"), { line }, 0.86);
		return;
	}
	const bool pointer = TypeSystem::isPointer(type) || TypeSystem::baseName(type).startsWith(QLatin1String("optional"))
		|| TypeSystem::baseName(type) == QLatin1String("Optional") || type.endsWith(QLatin1Char('?'));
	const bool pyGet = in.rules.family == Family::Python && last->type.contains(QRegularExpression(QStringLiteral("\\.(get|find|search|match)\\(")));
	const bool jsFind = in.rules.family == Family::Script && last->type.contains(QRegularExpression(QStringLiteral("\\.(find|get|querySelector|getElementById)\\(")));
	if (!(pointer || pyGet || jsFind)) {
		return;
	}
	QString header;
	switch (in.rules.family) {
	case Family::Python:
		header = QStringLiteral("if %1 is None").arg(last->name);
		break;
	case Family::Script:
		header = QStringLiteral("if (!%1)").arg(last->name);
		break;
	default:
		if (in.rules.id == QLatin1String("cpp") || in.rules.id == QLatin1String("c") || in.rules.id.startsWith(QLatin1String("objective"))) {
			header = QStringLiteral("if (!%1)").arg(last->name);
		} else if (in.rules.id == QLatin1String("swift")) {
			header = QStringLiteral("guard let %1 = %1 else").arg(last->name);
		} else {
			header = QStringLiteral("if (%1 == %2)").arg(last->name, in.rules.nullLiteral);
		}
	}
	*out << blockCandidate(in, QStringLiteral("nullGuard"), header, { in.rules.family == Family::Python ? QStringLiteral("return") + (ret.isEmpty() ? QString() : QStringLiteral(" ") + ret) : returnLine }, 0.7);
}

void switchRule(const SynthesisInput &in, QList<Candidate> *out)
{
	const CursorContext &c = in.context;
	const bool rust = in.rules.family == Family::Rust;
	if (c.place != CursorContext::Statement || c.function < 0 || !(typedPrefix(c, rust ? "match" : "switch", 3))) {
		return;
	}
	for (const ScopeQuery::Visible &v : in.types.scope().visibleAt(in.request.position)) {
		const Symbol &s = *v.symbol;
		if (s.kind != SymbolKind::Variable && s.kind != SymbolKind::Parameter && s.kind != SymbolKind::Field) {
			continue;
		}
		const QString type = TypeSystem::baseName(in.types.typeOfSymbol(s, s.position));
		const auto decl = in.types.typeDeclaration(type);
		if (!decl || decl->kind != SymbolKind::Enum) {
			continue;
		}
		QStringList members;
		for (const Symbol &m : in.types.membersOf(type)) {
			if (m.kind == SymbolKind::EnumMember) {
				members << m.name;
			}
		}
		if (members.isEmpty() || members.size() > 40) {
			continue;
		}
		const bool scoped = rust || decl->signature.contains(QLatin1String("enum class")) || decl->signature.contains(QLatin1String("enum struct"))
			|| in.rules.id == QLatin1String("csharp") || in.rules.id == QLatin1String("swift");
		QStringList body;
		for (const QString &m : members) {
			const QString name = scoped ? (in.rules.id == QLatin1String("swift") ? QStringLiteral(".") + m : type + (rust || in.rules.hasScopeOperator ? QStringLiteral("::") : QStringLiteral(".")) + m) : m;
			if (rust) {
				body << QStringLiteral("%1 => {}").arg(name) + QLatin1Char(',');
			} else {
				body << QStringLiteral("case %1:").arg(name) << in.request.indentUnit + QStringLiteral("break;");
			}
		}
		Candidate cand = blockCandidate(in, QStringLiteral("switchEnum"), (rust ? QStringLiteral("match %1") : QStringLiteral("switch (%1)")).arg(s.name), body, 0.72);
		cand.detail = type;
		*out << cand;
		return;
	}
}

// "return |" with a known return type: the closest compatible variable, else the default value.
void returnRule(const SynthesisInput &in, QList<Candidate> *out)
{
	const CursorContext &c = in.context;
	if (in.request.mode != Mode::Inline || c.keywordBefore != QLatin1String("return") || !c.prefix.isEmpty() || c.returnType.isEmpty()
		|| !c.lineSuffix.trimmed().isEmpty()) {
		return;
	}
	const QString end = Template::statementEnd(in.rules);
	const QList<Constraints::Pick> picks = Constraints::variables(in, c.returnType, 1);
	Candidate cand;
	cand.origin = Origin::Synthesis;
	cand.rule = QStringLiteral("returnValue");
	if (!picks.isEmpty() && TypeSystem::compatibility(c.returnType, picks.first().type) == 3) {
		cand.insertText = picks.first().symbol->name + end;
		cand.confidence = 0.66;
	} else {
		const QString value = TypeSystem::defaultValue(c.returnType, in.rules);
		if (value.isEmpty()) {
			return;
		}
		cand.insertText = value + end;
		cand.confidence = 0.4;
	}
	cand.label = cand.insertText;
	cand.detail = c.returnType;
	*out << cand;
}

void tryRule(const SynthesisInput &in, QList<Candidate> *out)
{
	const CursorContext &c = in.context;
	if (c.place != CursorContext::Statement || c.function < 0 || !typedPrefix(c, "try", 3)) {
		return;
	}
	const QString unit = in.request.indentUnit;
	QString text;
	switch (in.rules.family) {
	case Family::Python:
		text = QStringLiteral("try:\n%1%2pass\n%1except Exception as error:\n%1%2raise").arg(c.indent, unit);
		break;
	case Family::Script:
		text = QStringLiteral("try {\n%1%2\n%1} catch (error) {\n%1%2console.error(error);\n%1}").arg(c.indent, unit);
		break;
	case Family::CLike:
		if (in.rules.id == QLatin1String("cpp")) {
			text = QStringLiteral("try {\n%1%2\n%1} catch (const std::exception &error) {\n%1}").arg(c.indent, unit);
		} else if (in.rules.id == QLatin1String("java") || in.rules.id == QLatin1String("csharp")) {
			text = QStringLiteral("try {\n%1%2\n%1} catch (Exception error) {\n%1}").arg(c.indent, unit);
		}
		break;
	default:
		break;
	}
	if (text.isEmpty()) {
		return;
	}
	Candidate cand;
	cand.origin = Origin::Synthesis;
	cand.rule = QStringLiteral("tryBlock");
	cand.insertText = text;
	cand.label = QStringLiteral("try");
	cand.replaceBefore = int(c.prefix.size());
	cand.confidence = 0.45;
	const qsizetype firstBody = text.indexOf(QLatin1Char('\n'));
	cand.caretOffset = int(text.indexOf(QLatin1Char('\n'), firstBody + 1));
	if (in.rules.family == Family::Python) {
		cand.caretOffset = int(text.indexOf(QLatin1String("pass")) + 4);
	}
	*out << cand;
}

} // namespace

void addControlRules(QList<QPair<QString, SynthesisRule>> *rules)
{
	*rules << qMakePair(QStringLiteral("forEach"), SynthesisRule(forEachRule)) << qMakePair(QStringLiteral("guard"), SynthesisRule(guardRule))
		   << qMakePair(QStringLiteral("switchEnum"), SynthesisRule(switchRule)) << qMakePair(QStringLiteral("returnValue"), SynthesisRule(returnRule))
		   << qMakePair(QStringLiteral("tryBlock"), SynthesisRule(tryRule));
}

} // namespace Completion
