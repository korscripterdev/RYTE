#include "websec/ExposeScan.h"

#include "security/SecretScanner.h"

#include <QNetworkAccessManager>
#include <QNetworkCookie>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrlQuery>

namespace Expose {

QList<Kind> cookieIssues(const QNetworkCookie &cookie)
{
	QList<Kind> out;
	if (!cookie.isHttpOnly()) {
		out << Kind::CookieNoHttpOnly;
	}
	if (!cookie.isSecure()) {
		out << Kind::CookieNoSecure;
	}
	if (cookie.sameSitePolicy() == QNetworkCookie::SameSite::Default
		|| cookie.sameSitePolicy() == QNetworkCookie::SameSite::None) {
		out << Kind::CookieNoSameSite;
	}
	return out;
}

QStringList findSerials(const QString &text)
{
	// A licence-key shape (3+ groups of 4+ alphanumerics joined by - or _) ONLY when it directly
	// follows a serial/licence/key label. Without the label gate, normal page tokens (asset hashes,
	// minified identifiers) light up every site; the label is what makes it a real exposure.
	static const QRegularExpression re(QStringLiteral(
		"(?i)\\b(?:serial|licen[sc]e|product[ _-]?key|activation|cd-?key|reg(?:istration)?[ _-]?key|key)\\W{1,12}([A-Za-z0-9]{4,}(?:[-_][A-Za-z0-9]{4,}){2,})\\b"));
	QStringList out;
	auto it = re.globalMatch(text);
	while (it.hasNext()) {
		const QString hit = it.next().captured(1);
		if (!out.contains(hit)) {
			out << hit;
		}
		if (out.size() >= 50) { // shortcut: cap noise; raise if a page is full of real serials
			break;
		}
	}
	return out;
}

QStringList sensitiveUrlParams(const QUrl &url)
{
	static const QRegularExpression name(
		QStringLiteral("token|session|sid|auth|api[-_]?key|access[-_]?token|secret|password|passwd|pwd|key"),
		QRegularExpression::CaseInsensitiveOption);
	QStringList out;
	for (const auto &item : QUrlQuery(url).queryItems(QUrl::FullyDecoded)) {
		if (item.second.length() >= 6 && name.match(item.first).hasMatch()) {
			out << item.first;
		}
	}
	return out;
}

Scanner::Scanner(QObject *parent)
	: QObject(parent)
{
}

Scanner::~Scanner()
{
	stop();
}

void Scanner::start(const QUrl &target)
{
	stop();
	if (!target.isValid() || (target.scheme() != QLatin1String("http") && target.scheme() != QLatin1String("https"))) {
		emit failed(tr("Enter a full http:// or https:// URL."));
		return;
	}
	m_network = new QNetworkAccessManager(this);
	m_network->setAutoDeleteReplies(true);
	m_running = true;

	QNetworkRequest request(target);
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	QNetworkReply *reply = m_network->get(request);
	connect(reply, &QNetworkReply::finished, this, [this, reply, target] {
		if (!m_running) {
			return;
		}
		if (reply->error() != QNetworkReply::NoError) {
			m_running = false;
			emit failed(reply->errorString());
			return;
		}
		int issues = 0;
		// Cookies.
		const auto cookies = qvariant_cast<QList<QNetworkCookie>>(reply->header(QNetworkRequest::SetCookieHeader));
		for (const QNetworkCookie &cookie : cookies) {
			for (Kind k : cookieIssues(cookie)) {
				++issues;
				emit finding({ k, QString::fromUtf8(cookie.name()) });
			}
		}
		// Tokens / secrets in the body (reuse the file secret shapes) and the URL.
		const QString body = QString::fromUtf8(reply->readAll());
		for (const auto &f : SecretScanner::scan(body)) {
			++issues;
			emit finding({ Kind::ExposedSecret, f.name });
		}
		for (const QString &serial : findSerials(body)) {
			++issues;
			emit finding({ Kind::ExposedSerial, SecretScanner::masked(serial) });
		}
		for (const QString &param : sensitiveUrlParams(target)) {
			++issues;
			emit finding({ Kind::SecretInUrl, param });
		}
		m_running = false;
		emit progress(1, 1);
		emit finished(issues);
	});
}

void Scanner::stop()
{
	m_running = false;
	if (m_network) {
		m_network->deleteLater();
		m_network = nullptr;
	}
}

} // namespace Expose
