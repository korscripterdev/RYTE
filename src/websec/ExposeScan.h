#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkCookie;

// Fetches a URL once and flags credentials it exposes: cookies missing protective flags, provider
// tokens/keys/secrets in the response body (reused SecretScanner shapes), serial/licence keys, and
// sensitive tokens sitting in the URL itself. Read-only, for software you own or may analyse.
namespace Expose {

enum class Kind {
	CookieNoHttpOnly,
	CookieNoSecure,
	CookieNoSameSite,
	ExposedSecret,
	ExposedSerial,
	SecretInUrl,
};

struct Finding
{
	Kind kind = Kind::ExposedSecret;
	QString subject; // cookie name, secret name, the serial, or URL param — shown as-is, not translated
};

// Missing protective flags on one cookie.
QList<Kind> cookieIssues(const QNetworkCookie &cookie);

// Serial / licence-key shapes: groups of 4+ alphanumerics joined by - or _ (e.g. ABCD-1234-EFGH-5678).
QStringList findSerials(const QString &text);

// Query-parameter names that look like they carry a token/secret, when they have a real value.
QStringList sensitiveUrlParams(const QUrl &url);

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
	void finding(const Expose::Finding &f);
	void progress(int done, int total);
	void finished(int issues);
	void failed(const QString &why);

private:
	QNetworkAccessManager *m_network = nullptr;
	bool m_running = false;
};

} // namespace Expose
