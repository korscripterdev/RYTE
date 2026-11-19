#pragma once

#include <QDeadlineTimer>

#include <atomic>
#include <memory>

namespace Completion {

// Shared by a request and the code working on it: the request is dropped when the user types on
// (cancel()) or when the time budget runs out. Loops check stop() often and return what they have.
class Cancellation
{
public:
	explicit Cancellation(int budgetMs = 1000)
		: m_deadline(budgetMs)
		, m_flag(std::make_shared<std::atomic_bool>(false))
	{
	}

	void cancel() { *m_flag = true; }
	bool cancelled() const { return m_flag->load(std::memory_order_relaxed); }
	bool expired() const { return m_deadline.hasExpired(); }
	bool stop() const { return cancelled() || expired(); }
	qint64 remainingMs() const { return m_deadline.remainingTime(); }
	// A stricter limit for one stage (the quick first pass), never past the request's own deadline.
	Cancellation stage(int budgetMs) const
	{
		Cancellation c(*this);
		if (budgetMs < c.m_deadline.remainingTime()) {
			c.m_deadline = QDeadlineTimer(budgetMs);
		}
		return c;
	}

private:
	QDeadlineTimer m_deadline;
	std::shared_ptr<std::atomic_bool> m_flag;
};

} // namespace Completion
