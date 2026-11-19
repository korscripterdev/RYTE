// Retrieval of similar code: lines of the project that start the way the current line does.
#include "completion/prediction/Prediction.h"

#include <QSet>

namespace Completion::Predictors {

QList<Candidate> retrieval(const SynthesisInput &in, const SymbolSource *index)
{
	QList<Candidate> out;
	const CursorContext &c = in.context;
	const QString current = c.linePrefix.trimmed();
	if (!index || current.size() < 5 || !c.lineSuffix.trimmed().isEmpty() || c.place == CursorContext::InComment) {
		return out;
	}
	QSet<QString> seen;
	const QStringList lines = index->linesStartingWith(in.rules.id, current, 6);
	for (int i = 0; i < lines.size(); ++i) {
		const QString &line = lines.at(i);
		QString rest = line.mid(current.size());
		if (c.linePrefix.endsWith(QLatin1Char(' ')) && rest.startsWith(QLatin1Char(' '))) {
			rest = rest.mid(1);
		}
		if (rest.trimmed().isEmpty() || seen.contains(rest)) {
			continue;
		}
		seen.insert(rest);
		Candidate cand;
		cand.origin = Origin::Retrieval;
		cand.rule = QStringLiteral("projectLine");
		cand.insertText = c.prefix + rest;
		cand.replaceBefore = int(c.prefix.size());
		cand.label = line;
		// More typed context → more confident; the most used match first.
		cand.confidence = qBound(0.15, 0.25 + 0.015 * qMin(int(current.size()), 30) - 0.06 * i, 0.7);
		out << cand;
	}
	return out;
}

} // namespace Completion::Predictors
