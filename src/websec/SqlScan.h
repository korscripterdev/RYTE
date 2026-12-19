#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

class QNetworkAccessManager;

// SQL-injection tester: for each query parameter of a target URL, probe for (1) error-based SQLi
// (a broken-quote payload makes the page spill a database error) and (2) boolean-blind SQLi (a
// TRUE condition returns the normal page, a FALSE one returns a different page). One URL, GET only,
// for software you own or are allowed to analyse.
namespace Sql {

enum class Verdict { ErrorBased, BooleanBased };

struct Finding
{
	QString param;
	QString payload;
	Verdict verdict = Verdict::ErrorBased;
};

// Common database error fragments, matched case-insensitively.
QStringList errorSignatures();

// True if the body carries a database error fragment it would not normally show.
bool looksLikeSqlError(const QString &body);

// Boolean-blind heuristic: the TRUE page resembles the baseline while the FALSE page differs.
// shortcut: response-length only; dynamic pages can false-positive — upgrade to content similarity
// or time-based probing if that bites.
bool booleanDiffers(int baselineLen, int trueLen, int falseLen);

// The value appended to a parameter to break out of / extend a SQL string.
QString errorPayload(const QString &value);
QString truePayload(const QString &value);
QString falsePayload(const QString &value);

class Scanner : public QObject
{
	Q_OBJECT

public:
	explicit Scanner(QObject *parent = nullptr);
	~Scanner() override;

	static constexpr int kMaxRequests = 200; // shortcut: hard cap; raise if a page has many params

	void start(const QUrl &target);
	void stop();
	bool running() const { return m_running; }

signals:
	void finding(const Sql::Finding &f);
	void progress(int done, int total);
	void finished(int vulnerable);
	void failed(const QString &why);

private:
	struct Probe { QString param; QString payload; Verdict verdict; int bucket; QUrl url; };
	void fetchBaseline(const QUrl &target);
	void sendNext();

	QNetworkAccessManager *m_network = nullptr;
	QUrl m_target;
	QString m_baseline;
	QList<Probe> m_probes;
	// per boolean group, collected across the TRUE/FALSE pair before deciding
	QHash<int, int> m_trueLen;
	QHash<int, int> m_falseLen;
	QHash<int, QString> m_truePayload;
	QHash<int, QString> m_boolParam;
	int m_next = 0;
	int m_done = 0;
	int m_vulnerable = 0;
	bool m_running = false;
};

} // namespace Sql
