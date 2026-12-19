#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>

class QNetworkAccessManager;

// Per-parameter injection probes against a target URL: open redirect, path traversal (LFI) and
// command injection. One target, GET only, for software you own or are allowed to analyse.
namespace Inject {

enum class Kind { OpenRedirect, PathTraversal, CommandInjection };

struct Finding
{
	Kind kind = Kind::OpenRedirect;
	QString param;
	QString payload;
};

// A clearly-invalid host injected to spot open redirects.
QString redirectMarkerHost();

// Detection predicates (pure).
bool isPasswdLeak(const QString &body);          // /etc/passwd content came back
bool isCommandOutput(const QString &body);       // `id` output came back
bool isOpenRedirect(const QString &location);    // Location points at the marker host

QStringList traversalPayloads();
QStringList commandPayloads();

class Scanner : public QObject
{
	Q_OBJECT

public:
	explicit Scanner(QObject *parent = nullptr);
	~Scanner() override;

	static constexpr int kMaxRequests = 300; // shortcut: hard cap across params x probes

	void start(const QUrl &target);
	void stop();
	bool running() const { return m_running; }

signals:
	void finding(const Inject::Finding &f);
	void progress(int done, int total);
	void finished(int vulnerable);
	void failed(const QString &why);

private:
	struct Probe { Kind kind; QString param; QString payload; QUrl url; };
	void sendNext();

	QNetworkAccessManager *m_network = nullptr;
	QList<Probe> m_probes;
	int m_next = 0;
	int m_done = 0;
	int m_vulnerable = 0;
	bool m_running = false;
};

} // namespace Inject
