#pragma once

#include <QHash>
#include <QList>
#include <QMutex>

#include <functional>
#include <optional>

namespace Completion {

// A small thread-safe least-recently-used cache with a cost limit (entries and bytes).
template<typename Key, typename Value>
class LruCache
{
public:
	explicit LruCache(int maxEntries, qint64 maxCost = -1)
		: m_maxEntries(maxEntries)
		, m_maxCost(maxCost)
	{
	}

	std::optional<Value> get(const Key &key)
	{
		QMutexLocker lock(&m_mutex);
		const auto it = m_items.find(key);
		if (it == m_items.end()) {
			++m_misses;
			return std::nullopt;
		}
		it->stamp = ++m_clock;
		++m_hits;
		return it->value;
	}

	void put(const Key &key, const Value &value, qint64 cost = 1)
	{
		QMutexLocker lock(&m_mutex);
		const auto old = m_items.find(key);
		if (old != m_items.end()) {
			m_cost -= old->cost;
			m_items.erase(old);
		}
		if (m_maxCost >= 0 && cost > m_maxCost) {
			return; // never fits
		}
		m_items.insert(key, Item { value, cost, ++m_clock });
		m_cost += cost;
		while (m_items.size() > m_maxEntries || (m_maxCost >= 0 && m_cost > m_maxCost)) {
			auto oldest = m_items.begin();
			for (auto it = m_items.begin(); it != m_items.end(); ++it) {
				if (it->stamp < oldest->stamp) {
					oldest = it;
				}
			}
			m_cost -= oldest->cost;
			m_items.erase(oldest);
		}
	}

	void clear()
	{
		QMutexLocker lock(&m_mutex);
		m_items.clear();
		m_cost = 0;
	}

	qint64 cost() const
	{
		QMutexLocker lock(&m_mutex);
		return m_cost;
	}

	int size() const
	{
		QMutexLocker lock(&m_mutex);
		return int(m_items.size());
	}

	double hitRate() const
	{
		QMutexLocker lock(&m_mutex);
		const qint64 total = m_hits + m_misses;
		return total == 0 ? 0 : double(m_hits) / double(total);
	}

private:
	struct Item {
		Value value;
		qint64 cost = 1;
		quint64 stamp = 0;
	};
	mutable QMutex m_mutex;
	QHash<Key, Item> m_items;
	int m_maxEntries;
	qint64 m_maxCost;
	qint64 m_cost = 0;
	quint64 m_clock = 0;
	qint64 m_hits = 0;
	qint64 m_misses = 0;
};

} // namespace Completion
