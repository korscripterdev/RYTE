#include "loadtest/LoadTest.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

#include <algorithm>

namespace LoadTest {

double percentile(QList<double> sorted, double p)
{
	if (sorted.isEmpty()) {
		return 0;
	}
	const double rank = p / 100.0 * (sorted.size() - 1);
	const int lo = int(rank);
	const int hi = qMin(lo + 1, int(sorted.size()) - 1);
	return sorted.at(lo) + (sorted.at(hi) - sorted.at(lo)) * (rank - lo);
}

Summary summarize(QList<double> ms, const QHash<int, int> &statuses, double seconds)
{
	Summary s;
	std::sort(ms.begin(), ms.end());
	s.requests = ms.size();
	s.statuses = statuses;
	for (auto it = statuses.begin(); it != statuses.end(); ++it) {
		if (it.key() == 0 || it.key() >= 400) {
			s.errors += it.value();
		}
	}
	s.seconds = seconds;
	s.p50 = percentile(ms, 50);
	s.p90 = percentile(ms, 90);
	s.p99 = percentile(ms, 99);
	s.max = ms.isEmpty() ? 0 : ms.last();
	double sum = 0;
	for (double v : ms) {
		sum += v;
	}
	s.mean = ms.isEmpty() ? 0 : sum / ms.size();
	return s;
}

Runner::Runner(QObject *parent)
	: QObject(parent)
{
	m_ticker.setInterval(1000);
	connect(&m_ticker, &QTimer::timeout, this, &Runner::tick);
}

Runner::~Runner()
{
	m_running = false;
	qDeleteAll(m_users); // aborts what is in flight
}

void Runner::start(const Config &config)
{
	stop();
	qDeleteAll(m_users);
	m_users.clear();
	m_config = config;
	m_latencies.clear();
	m_statuses.clear();
	m_firstError.clear();
	m_current = Second();
	m_currentSum = 0;
	m_elapsed = 0;
	m_running = true;
	m_started = QList<QElapsedTimer>(config.users);
	// One network manager per user: each keeps its own connection, as separate clients would.
	for (int i = 0; i < config.users; ++i) {
		auto *nam = new QNetworkAccessManager;
		nam->setAutoDeleteReplies(true);
		connect(nam, &QNetworkAccessManager::finished, this, [this, i](QNetworkReply *reply) { done(reply, i); });
		m_users << nam;
	}
	m_clock.start();
	m_ticker.start();
	for (int i = 0; i < config.users; ++i) {
		send(i);
	}
}

void Runner::send(int user)
{
	if (!m_running) {
		return;
	}
	QNetworkRequest request { QUrl(m_config.url) };
	request.setTransferTimeout(m_config.timeoutMs);
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	for (const auto &h : m_config.headers) {
		request.setRawHeader(h.first, h.second);
	}
	m_started[user].start();
	m_users.at(user)->sendCustomRequest(request, m_config.method.toLatin1(), m_config.body);
}

void Runner::done(QNetworkReply *reply, int user)
{
	if (!m_running) {
		return;
	}
	const double ms = m_started.at(user).nsecsElapsed() / 1e6;
	const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
	reply->readAll();
	m_latencies << ms;
	++m_statuses[status];
	++m_current.requests;
	m_currentSum += ms;
	if (status == 0 || status >= 400) {
		++m_current.errors;
		if (m_firstError.isEmpty()) {
			m_firstError = status ? QStringLiteral("HTTP %1").arg(status) : reply->errorString();
		}
	}
	send(user);
}

void Runner::tick()
{
	++m_elapsed;
	m_current.meanMs = m_current.requests ? m_currentSum / m_current.requests : 0;
	emit second(m_current, m_elapsed);
	m_current = Second();
	m_currentSum = 0;
	if (m_elapsed >= m_config.seconds) {
		end();
	}
}

void Runner::stop()
{
	if (m_running) {
		end();
	}
}

void Runner::end()
{
	m_running = false;
	m_ticker.stop();
	for (QNetworkAccessManager *nam : std::as_const(m_users)) {
		for (QNetworkReply *r : nam->findChildren<QNetworkReply *>()) {
			r->abort();
		}
	}
	Summary s = summarize(m_latencies, m_statuses, m_clock.elapsed() / 1000.0);
	s.firstError = m_firstError;
	emit finished(s);
}

} // namespace LoadTest
