#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

class QNetworkAccessManager;

// Reflected-XSS reflection tester: for each query parameter of a target URL, inject a set of
// probe payloads and see whether they come back in the response unescaped. A reflection with the
// payload's markup intact is a strong sign of reflected XSS. For targets you own or are allowed
// to test only; this probes one URL, GET only, and never crawls.
namespace Xss {

enum class Verdict { NotReflected, Escaped, Vulnerable };

struct Finding
{
	QString param;
	QString payload; // the rendered payload that was injected (marker substituted)
	Verdict verdict = Verdict::NotReflected;
};

struct Mutation
{
	QString param;
	QString payload; // rendered payload (unique marker substituted in)
	QString marker;  // the unique token, searched for in the response
	QUrl url;        // target with `param` replaced by `payload`
};

// The built-in probe templates. Each contains the literal "MARK", replaced per mutation with a
// unique alphanumeric token so reflections are unambiguous.
QStringList probes();

// One mutation per (query param, probe). Empty if the URL has no query parameters.
QList<Mutation> buildMutations(const QUrl &target, const QStringList &probes);

// How a probe came back: Vulnerable if the whole payload (markup included) is in the body,
// Escaped if only the marker survived (brackets/quotes neutralised), else NotReflected.
Verdict classify(const QString &body, const QString &marker, const QString &payload);

// Sends the mutations (GET) and reports findings. Capped so it can never flood a host.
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
	void finding(const Xss::Finding &f);
	void progress(int done, int total);
	void finished(int vulnerable);
	void failed(const QString &why);

private:
	void sendNext();

	QNetworkAccessManager *m_network = nullptr;
	QList<Mutation> m_mutations;
	int m_next = 0;
	int m_done = 0;
	int m_vulnerable = 0;
	bool m_running = false;
};

} // namespace Xss
