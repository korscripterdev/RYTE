#pragma once

#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QUrl>

class QNetworkAccessManager;

// Passive(-ish) misconfiguration checks for a site: missing security headers, permissive CORS,
// exposed sensitive files (.git, .env, backups), and an expiring/expired TLS certificate. One
// target, GET only, for software you own or are allowed to analyse.
namespace Misconfig {

enum class Kind {
	MissingHeader,
	CorsReflectsOrigin,
	CorsWildcardCreds,
	SensitiveFile,
	CertExpired,
	CertExpiringSoon,
};

struct Finding
{
	Kind kind = Kind::MissingHeader;
	QString subject; // header name, path, or days-to-expiry — shown as-is, not translated
};

// Security headers (canonical names) that are absent. `present` is lowercased header names.
QStringList missingSecurityHeaders(const QSet<QString> &present, bool https);

// CORS verdicts from the response's Access-Control-* headers for a probe Origin.
bool corsReflectsOrigin(const QString &acao, const QString &probeOrigin);
bool corsWildcardWithCreds(const QString &acao, const QString &acac);

// A sensitive path to probe and whether its 200 body really looks like that file (not an error page).
QStringList sensitivePaths();
bool sensitiveFileLooksReal(const QString &path, const QString &body);

// The Origin header sent to detect reflective CORS.
QString probeOrigin();

class Scanner : public QObject
{
	Q_OBJECT

public:
	explicit Scanner(QObject *parent = nullptr);
	~Scanner() override;

	void start(const QUrl &target);
	void stop();
	bool running() const { return m_running; }

signals:
	void finding(const Misconfig::Finding &f);
	void progress(int done, int total);
	void finished(int issues);
	void failed(const QString &why);

private:
	void probeFiles();
	void maybeFinish();

	QNetworkAccessManager *m_network = nullptr;
	QUrl m_target;
	int m_filesPending = 0;
	int m_issues = 0;
	int m_done = 0;
	int m_total = 1;
	bool m_running = false;
};

} // namespace Misconfig
