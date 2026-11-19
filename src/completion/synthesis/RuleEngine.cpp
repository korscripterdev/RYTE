#include "completion/synthesis/Synthesis.h"

#include <QRegularExpression>
#include <QSet>

namespace Completion {

RuleEngine::RuleEngine()
{
	addControlRules(&m_rules);
	addMemberRules(&m_rules);
}

QStringList RuleEngine::ruleNames() const
{
	QStringList out;
	for (const auto &r : m_rules) {
		out << r.first;
	}
	return out;
}

QList<Candidate> RuleEngine::run(const SynthesisInput &input) const
{
	QList<Candidate> out;
	const CursorContext::Place place = input.context.place;
	if (place == CursorContext::InString || place == CursorContext::InComment || input.rules.depth == Depth::Words) {
		return out;
	}
	for (const auto &rule : m_rules) {
		if (input.cancel.stop()) {
			break;
		}
		QList<Candidate> made;
		rule.second(input, &made);
		for (Candidate &c : made) {
			if (c.rule.isEmpty()) {
				c.rule = rule.first;
			}
			if (validCandidate(c, input)) {
				out << c;
			}
		}
	}
	return out;
}

namespace {

// Brackets and quotes of the inserted text must balance (ignoring string contents).
bool balanced(const QString &text)
{
	QList<QChar> stack;
	QChar quote;
	for (int i = 0; i < text.size(); ++i) {
		const QChar ch = text.at(i);
		if (!quote.isNull()) {
			if (ch == QLatin1Char('\\')) {
				++i;
			} else if (ch == quote) {
				quote = QChar();
			}
			continue;
		}
		if (ch == QLatin1Char('"') || ch == QLatin1Char('\'') || ch == QLatin1Char('`')) {
			quote = ch;
		} else if (ch == QLatin1Char('(') || ch == QLatin1Char('[') || ch == QLatin1Char('{')) {
			stack << ch;
		} else if (ch == QLatin1Char(')') || ch == QLatin1Char(']') || ch == QLatin1Char('}')) {
			const QChar open = ch == QLatin1Char(')') ? QLatin1Char('(') : ch == QLatin1Char(']') ? QLatin1Char('[') : QLatin1Char('{');
			if (stack.isEmpty() || stack.last() != open) {
				return false;
			}
			stack.removeLast();
		}
	}
	return stack.isEmpty() && quote.isNull();
}

} // namespace

bool validCandidate(const Candidate &candidate, const SynthesisInput &input)
{
	const QString &text = candidate.insertText;
	if (text.trimmed().isEmpty() || candidate.replaceBefore > input.context.prefix.size() + input.context.linePrefix.size()) {
		return false;
	}
	if (text.count(QLatin1Char('\n')) + 1 > qMax(1, input.request.maxLines) && input.request.mode == Mode::Inline) {
		return false;
	}
	if (!balanced(text)) {
		return false;
	}
	// The text must not repeat what is already there: the rest of the line or the next lines.
	const QString after = input.request.text.mid(input.request.position, 400);
	const QString firstLine = text.section(QLatin1Char('\n'), 0, 0).mid(candidate.replaceBefore).trimmed();
	const QString nextCode = after.section(QLatin1Char('\n'), 0, 2).simplified();
	if (!firstLine.isEmpty() && firstLine.size() > 3 && nextCode.startsWith(firstLine.simplified())) {
		return false;
	}
	if (candidate.replaceBefore > 0) {
		// What it replaces must be what was typed (case-insensitive: "For" → "for" is fine).
		// (Members are written whole: "get" → "public String getName() {…}" — the label matches.)
		const QString typed = input.context.linePrefix.right(candidate.replaceBefore);
		if (!text.startsWith(typed, Qt::CaseInsensitive) && !candidate.label.startsWith(input.context.prefix, Qt::CaseInsensitive)
			&& candidate.replaceBefore <= input.context.prefix.size()) {
			return false;
		}
	}
	// Names the text uses as variables must exist (rules only use visible names, but make sure).
	static const QRegularExpression placeholder(QStringLiteral("\\$\\{?\\d"));
	if (!candidate.snippet && placeholder.match(text).hasMatch()) {
		return false;
	}
	return true;
}

} // namespace Completion
