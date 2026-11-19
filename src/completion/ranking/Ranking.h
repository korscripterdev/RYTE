#pragma once

#include "completion/semantic/CursorContext.h"

#include <QHash>
#include <QMutex>

#include <array>

namespace Completion {

// What the user accepted and dismissed, per language and context, so the names and predictions
// they pick rise. Local only; never contains text that looks like a secret.
class LearningStore
{
public:
	void setEnabled(bool enabled);
	bool enabled() const;
	void accepted(const QString &languageId, const QString &context, const Candidate &candidate);
	void rejected(const QString &languageId, const QString &context, const Candidate &candidate);
	// A boost in [-0.3, 0.4] from earlier choices.
	double boost(const QString &languageId, const QString &context, const Candidate &candidate) const;
	void clear();
	bool load(const QString &file);
	bool save(const QString &file) const;
	int size() const;

	// Text that must never be learned: keys, tokens, passwords, long random strings.
	static bool looksSecret(const QString &text);

private:
	struct Entry {
		float accepted = 0;
		float rejected = 0;
		qint64 last = 0; // seconds since epoch
	};
	static QString key(const QString &languageId, const QString &context, const Candidate &candidate);
	void trimLocked();

	mutable QMutex m_mutex;
	QHash<QString, Entry> m_entries;
	bool m_enabled = true;
};

// Shown / accepted / dismissed counts per origin and rule, and latency percentiles: the local
// quality statistics the settings page and the tests read.
class QualityStats
{
public:
	void shown(const Candidate &candidate);
	void accepted(const Candidate &candidate);
	void rejected(const Candidate &candidate);
	void latency(qint64 ms, bool firstResult);
	struct Percentiles {
		qint64 p50 = 0;
		qint64 p95 = 0;
		qint64 p99 = 0;
		int samples = 0;
	};
	Percentiles percentiles(bool firstResult) const;
	// "origin/rule" → {shown, accepted, rejected}
	QHash<QString, std::array<int, 3>> counts() const;
	void clear();

private:
	mutable QMutex m_mutex;
	QHash<QString, std::array<int, 3>> m_counts;
	QList<qint64> m_full;  // ring buffers of recent latencies
	QList<qint64> m_first;
};

// Orders candidates: how well the name matches the typed prefix, scope distance, expected type,
// what the user picked before, the kind of place; then removes duplicates and calibrates the
// confidence of ghost text candidates.
class CandidateRanker
{
public:
	struct Weights {
		double prefixExact = 1.0;
		double prefixCase = 0.85;
		double fuzzy = 0.55;
		double typeMatch = 0.3;
		double typeConvertible = 0.12;
		double typeMismatch = -0.25;
		double placeFit = 0.15;
	};
	CandidateRanker(const LanguageRules &rules, const CursorContext &context, const TypeResolver &types, const LearningStore *learning);
	void rankList(QList<Candidate> *candidates, int limit) const;
	void rankInline(QList<Candidate> *candidates, double minimumConfidence) const;
	// The context key learning uses (receiver type, keyword before, place).
	static QString contextKey(const CursorContext &context);

private:
	double matchScore(const QString &label) const;
	double typeScore(const Candidate &candidate) const;
	double placeScore(const Candidate &candidate) const;

	const LanguageRules &m_rules;
	const CursorContext &m_context;
	const TypeResolver &m_types;
	const LearningStore *m_learning;
	Weights m_weights;
};

} // namespace Completion
