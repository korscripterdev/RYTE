#include "completion/ranking/Ranking.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>

namespace Completion {

namespace {

constexpr int kMaxEntries = 20000;

qint64 now()
{
	return QDateTime::currentSecsSinceEpoch();
}

} // namespace

bool LearningStore::looksSecret(const QString &text)
{
	static const QRegularExpression patterns(QStringLiteral(
		"(AKIA[0-9A-Z]{16}|\\bsk-[A-Za-z0-9_-]{16,}|\\bgh[pousr]_[A-Za-z0-9]{20,}|\\bxox[abpr]-[A-Za-z0-9-]{10,}|-----BEGIN [A-Z ]*PRIVATE KEY|"
		"\\bAIza[0-9A-Za-z_-]{30,}|\\beyJ[A-Za-z0-9_-]{10,}\\.[A-Za-z0-9_-]{10,}|"
		"(password|passwd|pwd|secret|token|api[_-]?key|access[_-]?key|private[_-]?key)\\s*[:=]\\s*['\"][^'\"]{4,})"),
		QRegularExpression::CaseInsensitiveOption);
	if (patterns.match(text).hasMatch()) {
		return true;
	}
	// Long random-looking runs (hex / base64 keys).
	static const QRegularExpression run(QStringLiteral("[A-Za-z0-9+/=_-]{28,}"));
	auto it = run.globalMatch(text);
	while (it.hasNext()) {
		const QString r = it.next().captured(0);
		int digits = 0;
		int upper = 0;
		int lower = 0;
		for (QChar c : r) {
			digits += c.isDigit();
			upper += c.isUpper();
			lower += c.isLower();
		}
		if (digits >= 4 && (upper + lower) >= 8 && !(upper == 0 && r.contains(QLatin1Char('_')))) {
			return true; // not a snake_case identifier
		}
	}
	return false;
}

void LearningStore::setEnabled(bool enabled)
{
	QMutexLocker lock(&m_mutex);
	m_enabled = enabled;
}

bool LearningStore::enabled() const
{
	QMutexLocker lock(&m_mutex);
	return m_enabled;
}

QString LearningStore::key(const QString &languageId, const QString &context, const Candidate &candidate)
{
	// List items by label; predictions by their rule (the text itself varies too much).
	const bool predicted = candidate.origin == Origin::Prediction || candidate.origin == Origin::Retrieval || candidate.origin == Origin::Synthesis;
	return languageId + QLatin1Char('|') + (predicted ? QStringLiteral("rule|") + candidate.rule : context + QLatin1Char('|') + candidate.label);
}

void LearningStore::accepted(const QString &languageId, const QString &context, const Candidate &candidate)
{
	QMutexLocker lock(&m_mutex);
	if (!m_enabled || looksSecret(candidate.label) || looksSecret(candidate.insertText)) {
		return;
	}
	Entry &e = m_entries[key(languageId, context, candidate)];
	e.accepted += 1;
	e.last = now();
	// The label alone too, so a name picked in one context is a little more likely elsewhere.
	if (candidate.origin != Origin::Prediction && candidate.origin != Origin::Retrieval && candidate.origin != Origin::Synthesis) {
		Entry &any = m_entries[languageId + QStringLiteral("|*|") + candidate.label];
		any.accepted += 1;
		any.last = e.last;
	}
	trimLocked();
}

void LearningStore::rejected(const QString &languageId, const QString &context, const Candidate &candidate)
{
	QMutexLocker lock(&m_mutex);
	if (!m_enabled || looksSecret(candidate.label) || looksSecret(candidate.insertText)) {
		return;
	}
	Entry &e = m_entries[key(languageId, context, candidate)];
	e.rejected += 1;
	e.last = now();
	trimLocked();
}

double LearningStore::boost(const QString &languageId, const QString &context, const Candidate &candidate) const
{
	QMutexLocker lock(&m_mutex);
	if (!m_enabled || m_entries.isEmpty()) {
		return 0;
	}
	double b = 0;
	const auto it = m_entries.constFind(key(languageId, context, candidate));
	if (it != m_entries.cend()) {
		b += 0.35 * (it->accepted - it->rejected) / (it->accepted + it->rejected + 2.0);
	}
	const auto any = m_entries.constFind(languageId + QStringLiteral("|*|") + candidate.label);
	if (any != m_entries.cend()) {
		b += 0.1 * any->accepted / (any->accepted + 3.0);
	}
	return qBound(-0.3, b, 0.4);
}

void LearningStore::trimLocked()
{
	if (m_entries.size() <= kMaxEntries) {
		return;
	}
	// Drop the least recently used fifth.
	QList<QPair<qint64, QString>> order;
	order.reserve(m_entries.size());
	for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
		order << qMakePair(it->last, it.key());
	}
	std::sort(order.begin(), order.end());
	for (int i = 0; i < order.size() / 5; ++i) {
		m_entries.remove(order.at(i).second);
	}
}

void LearningStore::clear()
{
	QMutexLocker lock(&m_mutex);
	m_entries.clear();
}

int LearningStore::size() const
{
	QMutexLocker lock(&m_mutex);
	return int(m_entries.size());
}

bool LearningStore::load(const QString &file)
{
	QFile f(file);
	if (!f.open(QIODevice::ReadOnly)) {
		return false;
	}
	const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
	if (root.value(QStringLiteral("version")).toInt() != 1) {
		return false;
	}
	QMutexLocker lock(&m_mutex);
	m_entries.clear();
	const QJsonObject entries = root.value(QStringLiteral("entries")).toObject();
	for (auto it = entries.begin(); it != entries.end(); ++it) {
		const QJsonArray a = it.value().toArray();
		if (a.size() == 3 && !looksSecret(it.key())) {
			m_entries.insert(it.key(), Entry { float(a.at(0).toDouble()), float(a.at(1).toDouble()), qint64(a.at(2).toDouble()) });
		}
	}
	trimLocked();
	return true;
}

bool LearningStore::save(const QString &file) const
{
	QJsonObject entries;
	{
		QMutexLocker lock(&m_mutex);
		for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
			entries.insert(it.key(), QJsonArray { it->accepted, it->rejected, double(it->last) });
		}
	}
	QDir().mkpath(QFileInfo(file).absolutePath());
	QSaveFile f(file);
	if (!f.open(QIODevice::WriteOnly)) {
		return false;
	}
	f.write(QJsonDocument(QJsonObject { { QStringLiteral("version"), 1 }, { QStringLiteral("entries"), entries } }).toJson(QJsonDocument::Compact));
	return f.commit();
}

} // namespace Completion
