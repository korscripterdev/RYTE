#include "completion/ranking/Ranking.h"
#include "completion/semantic/TypeSystem.h"

#include <QHash>

#include <algorithm>

namespace Completion {

CandidateRanker::CandidateRanker(const LanguageRules &rules, const CursorContext &context, const TypeResolver &types, const LearningStore *learning)
	: m_rules(rules)
	, m_context(context)
	, m_types(types)
	, m_learning(learning)
{
}

QString CandidateRanker::contextKey(const CursorContext &context)
{
	if (!context.receiverType.isEmpty()) {
		return QStringLiteral("member:") + TypeSystem::baseName(context.receiverType);
	}
	if (!context.keywordBefore.isEmpty()) {
		return QStringLiteral("after:") + context.keywordBefore;
	}
	if (!context.expectedType.isEmpty()) {
		return QStringLiteral("type:") + TypeSystem::baseName(context.expectedType);
	}
	return QStringLiteral("place:") + QString::number(int(context.place));
}

double CandidateRanker::matchScore(const QString &label) const
{
	const QString &prefix = m_context.prefix;
	if (prefix.isEmpty()) {
		return 0.5;
	}
	if (label.startsWith(prefix)) {
		return m_weights.prefixExact;
	}
	if (label.startsWith(prefix, Qt::CaseInsensitive)) {
		return m_weights.prefixCase;
	}
	return m_weights.fuzzy;
}

double CandidateRanker::typeScore(const Candidate &c) const
{
	if (m_context.expectedType.isEmpty()) {
		return 0;
	}
	QString type = c.detail;
	const qsizetype arrow = type.lastIndexOf(QStringLiteral(" → "));
	if (arrow >= 0) {
		type = type.mid(arrow + 3);
	} else if (isCallable(c.kind) || isTypeKind(c.kind) || c.kind == SymbolKind::Keyword || c.kind == SymbolKind::Unknown) {
		return 0;
	}
	const int compat = TypeSystem::compatibility(m_context.expectedType, type);
	return compat == 3 ? m_weights.typeMatch : compat == 2 ? m_weights.typeConvertible : compat == 0 ? m_weights.typeMismatch : 0;
}

double CandidateRanker::placeScore(const Candidate &c) const
{
	switch (m_context.place) {
	case CursorContext::TypeName:
		return isTypeKind(c.kind) || (c.kind == SymbolKind::Keyword && m_rules.typeKeywords.contains(c.label)) ? m_weights.placeFit : -m_weights.placeFit;
	case CursorContext::Statement:
		return c.kind == SymbolKind::Keyword && m_rules.controlKeywords.contains(c.label) ? 0.05 : 0;
	case CursorContext::Argument:
	case CursorContext::Expression:
		return c.kind == SymbolKind::Variable || c.kind == SymbolKind::Parameter || c.kind == SymbolKind::Field ? 0.06
			: c.kind == SymbolKind::Keyword && !m_rules.typeKeywords.contains(c.label) && c.label != m_rules.nullLiteral && c.label != QLatin1String("true")
				&& c.label != QLatin1String("false") && c.label != QLatin1String("this") && c.label != QLatin1String("new")
			? -0.1
			: 0;
	case CursorContext::ClassBody:
		return c.kind == SymbolKind::Keyword || isTypeKind(c.kind) ? 0.08 : 0;
	default:
		return 0;
	}
}

namespace {

double originWeight(Origin o)
{
	switch (o) {
	case Origin::Scope:
		return 0.12;
	case Origin::Member:
		return 0.16;
	case Origin::Project:
		return 0.0;
	case Origin::Keyword:
		return -0.04;
	case Origin::Synthesis:
		return 0.05;
	default:
		return 0;
	}
}

// Keeps the best of candidates that insert the same text.
void dedupe(QList<Candidate> *candidates)
{
	QHash<QString, int> best;
	QList<Candidate> out;
	for (const Candidate &c : std::as_const(*candidates)) {
		const QString key = c.insertText;
		const auto it = best.constFind(key);
		if (it == best.cend()) {
			best.insert(key, int(out.size()));
			out << c;
			continue;
		}
		Candidate &kept = out[*it];
		if (c.score > kept.score || (c.score == kept.score && c.confidence > kept.confidence)) {
			const QString detail = kept.detail;
			const QString doc = kept.documentation;
			kept = c;
			if (kept.detail.isEmpty()) {
				kept.detail = detail;
			}
			if (kept.documentation.isEmpty()) {
				kept.documentation = doc;
			}
		} else {
			if (kept.detail.isEmpty()) {
				kept.detail = c.detail;
			}
			if (kept.documentation.isEmpty()) {
				kept.documentation = c.documentation;
			}
		}
	}
	*candidates = out;
}

} // namespace

void CandidateRanker::rankList(QList<Candidate> *candidates, int limit) const
{
	const QString key = contextKey(m_context);
	for (Candidate &c : *candidates) {
		double s = c.score + matchScore(c.label) + typeScore(c) + placeScore(c) + originWeight(c.origin);
		if (m_learning) {
			s += m_learning->boost(m_rules.id, key, c);
		}
		s -= 0.002 * c.label.size();
		c.score = s;
		c.context = key;
		// List confidence: how sure the first entry is the one wanted (for auto-accept decisions).
		c.confidence = qBound(0.0, 0.3 + 0.4 * (s - 0.8), 1.0);
	}
	dedupe(candidates);
	std::stable_sort(candidates->begin(), candidates->end(), [](const Candidate &a, const Candidate &b) {
		if (a.score != b.score) {
			return a.score > b.score;
		}
		return a.label < b.label;
	});
	if (candidates->size() > limit) {
		candidates->resize(limit);
	}
}

void CandidateRanker::rankInline(QList<Candidate> *candidates, double minimumConfidence) const
{
	const QString key = contextKey(m_context);
	QList<Candidate> kept;
	for (Candidate c : std::as_const(*candidates)) {
		double conf = c.confidence;
		if (m_learning) {
			conf += 0.5 * m_learning->boost(m_rules.id, key, c);
		}
		// Expected type agreement helps a one-line prediction ("return x;").
		conf += 0.5 * typeScore(c);
		// Blocks must be surer than one line: a wrong block costs more to undo.
		const double need = minimumConfidence + (c.isMultiLine() ? 0.08 : 0);
		c.confidence = qBound(0.0, conf, 1.0);
		c.score = c.confidence;
		c.context = key;
		if (c.confidence >= need) {
			kept << c;
		}
	}
	dedupe(&kept);
	std::stable_sort(kept.begin(), kept.end(), [](const Candidate &a, const Candidate &b) { return a.confidence > b.confidence; });
	*candidates = kept;
	Q_UNUSED(m_types)
}

} // namespace Completion
