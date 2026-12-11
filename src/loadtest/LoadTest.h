#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <QTimer>

class QNetworkAccessManager;
class QNetworkReply;

// A load test: `users` virtual users each send the request again as soon as the answer comes,
// for `seconds`. Every second the view gets that second's numbers; at the end, percentiles.
namespace LoadTest {

struct Config
{
	QString method = QStringLiteral("GET");
	QString url;
	QList<QPair<QByteArray, QByteArray>> headers;
	QByteArray body;
	int users = 10;
	int seconds = 30;
	int timeoutMs = 10000;
};

struct Second
{
	int requests = 0;
	int errors = 0; // network errors and 4xx / 5xx
	double meanMs = 0;
};

struct Summary
{
	int requests = 0;
	int errors = 0;
	double seconds = 0;
	double p50 = 0, p90 = 0, p99 = 0, max = 0, mean = 0;
	QHash<int, int> statuses; // 0 = no answer
	QString firstError;
};

double percentile(QList<double> sortedMs, double p); // sortedMs must be sorted
Summary summarize(QList<double> latenciesMs, const QHash<int, int> &statuses, double seconds);

class Runner : public QObject
{
	Q_OBJECT

public:
	explicit Runner(QObject *parent = nullptr);
	~Runner() override;
	void start(const Config &config);
	void stop();
	bool running() const { return m_running; }

signals:
	void second(const LoadTest::Second &s, int elapsed);
	void finished(const LoadTest::Summary &summary);

private:
	void send(int user);
	void done(QNetworkReply *reply, int user);
	void tick();
	void end();

	Config m_config;
	QList<QNetworkAccessManager *> m_users;
	QList<QElapsedTimer> m_started;
	QList<double> m_latencies;
	QHash<int, int> m_statuses;
	QString m_firstError;
	Second m_current;
	double m_currentSum = 0;
	QElapsedTimer m_clock;
	QTimer m_ticker;
	int m_elapsed = 0;
	bool m_running = false;
};

} // namespace LoadTest
