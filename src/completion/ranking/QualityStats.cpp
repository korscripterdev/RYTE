#include "completion/ranking/Ranking.h"

#include <algorithm>

namespace Completion {

namespace {

constexpr int kLatencySamples = 2048;

QString keyOf(const Candidate &c)
{
	return originName(c.origin) + QLatin1Char('/') + (c.rule.isEmpty() ? QStringLiteral("-") : c.rule);
}

qint64 percentile(QList<qint64> values, double p)
{
	if (values.isEmpty()) {
		return 0;
	}
	std::sort(values.begin(), values.end());
	const qsizetype index = qBound<qsizetype>(0, qsizetype(p * (values.size() - 1) + 0.5), values.size() - 1);
	return values.at(index);
}

} // namespace

void QualityStats::shown(const Candidate &candidate)
{
	QMutexLocker lock(&m_mutex);
	++m_counts[keyOf(candidate)][0];
}

void QualityStats::accepted(const Candidate &candidate)
{
	QMutexLocker lock(&m_mutex);
	++m_counts[keyOf(candidate)][1];
}

void QualityStats::rejected(const Candidate &candidate)
{
	QMutexLocker lock(&m_mutex);
	++m_counts[keyOf(candidate)][2];
}

void QualityStats::latency(qint64 ms, bool firstResult)
{
	QMutexLocker lock(&m_mutex);
	QList<qint64> &list = firstResult ? m_first : m_full;
	list << ms;
	if (list.size() > kLatencySamples) {
		list.remove(0, list.size() - kLatencySamples);
	}
}

QualityStats::Percentiles QualityStats::percentiles(bool firstResult) const
{
	QMutexLocker lock(&m_mutex);
	const QList<qint64> &list = firstResult ? m_first : m_full;
	return { percentile(list, 0.50), percentile(list, 0.95), percentile(list, 0.99), int(list.size()) };
}

QHash<QString, std::array<int, 3>> QualityStats::counts() const
{
	QMutexLocker lock(&m_mutex);
	return m_counts;
}

void QualityStats::clear()
{
	QMutexLocker lock(&m_mutex);
	m_counts.clear();
	m_full.clear();
	m_first.clear();
}

} // namespace Completion
