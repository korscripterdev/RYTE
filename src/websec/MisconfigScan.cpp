#include "websec/MisconfigScan.h"

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSslCertificate>
#include <QSslConfiguration>

namespace Misconfig {

QString probeOrigin() { return QStringLiteral("https://ryte-cors.invalid"); }

QStringList missingSecurityHeaders(const QSet<QString> &present, bool https)
{
	struct H { const char *lower; const char *name; bool httpsOnly; };
	static const H headers[] = {
		{ "content-security-policy", "Content-Security-Policy", false },
		{ "x-frame-options", "X-Frame-Options", false },
		{ "x-content-type-options", "X-Content-Type-Options", false },
		{ "referrer-policy", "Referrer-Policy", false },
		{ "strict-transport-security", "Strict-Transport-Security", true },
	};
	QStringList missing;
	for (const H &h : headers) {
		if (h.httpsOnly && !https) {
			continue;
		}
		if (!present.contains(QString::fromLatin1(h.lower))) {
			missing << QString::fromLatin1(h.name);
		}
	}
	return missing;
}

bool corsReflectsOrigin(const QString &acao, const QString &probe)
{
	return !acao.isEmpty() && acao.trimmed() == probe;
}

bool corsWildcardWithCreds(const QString &acao, const QString &acac)
{
	return acao.trimmed() == QLatin1String("*") && acac.trimmed().compare(QLatin1String("true"), Qt::CaseInsensitive) == 0;
}

QStringList sensitivePaths()
{
	return {
		QStringLiteral("/.git/HEAD"),
		QStringLiteral("/.git/config"),
		QStringLiteral("/.env"),
		QStringLiteral("/.svn/entries"),
		QStringLiteral("/backup.zip"),
		QStringLiteral("/backup.sql"),
		QStringLiteral("/config.php.bak"),
		QStringLiteral("/.DS_Store"),
	};
}

bool sensitiveFileLooksReal(const QString &path, const QString &body)
{
	if (body.isEmpty()) {
		return false;
	}
	const QString head = body.left(256).toLower();
	if (head.contains(QLatin1String("<!doctype html")) || head.contains(QLatin1String("<html"))) {
		return false; // a styled 404 page, not the file
	}
	if (path.endsWith(QLatin1String(".git/HEAD"))) {
		return body.contains(QLatin1String("ref:"));
	}
	if (path.endsWith(QLatin1String(".git/config"))) {
		return body.contains(QLatin1String("[core]"));
	}
	if (path.endsWith(QLatin1String(".env"))) {
		static const QRegularExpression kv(QStringLiteral("(?m)^[A-Z0-9_]+="));
		return kv.match(body).hasMatch();
	}
	return true; // 200 + non-HTML for backups and the rest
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
	m_target = target;
	m_network = new QNetworkAccessManager(this);
	m_network->setAutoDeleteReplies(true);
	m_issues = 0;
	m_done = 0;
	m_total = 1 + sensitivePaths().size();
	m_running = true;

	QNetworkRequest request(target);
	request.setRawHeader("Origin", probeOrigin().toUtf8());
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
		// Headers present.
		QSet<QString> present;
		for (const QByteArray &h : reply->rawHeaderList()) {
			present.insert(QString::fromLatin1(h).toLower());
		}
		for (const QString &h : missingSecurityHeaders(present, target.scheme() == QLatin1String("https"))) {
			++m_issues;
			emit finding({ Kind::MissingHeader, h });
		}
		// CORS.
		const QString acao = QString::fromUtf8(reply->rawHeader("Access-Control-Allow-Origin"));
		const QString acac = QString::fromUtf8(reply->rawHeader("Access-Control-Allow-Credentials"));
		if (corsReflectsOrigin(acao, probeOrigin())) {
			++m_issues;
			emit finding({ Kind::CorsReflectsOrigin, acao });
		} else if (corsWildcardWithCreds(acao, acac)) {
			++m_issues;
			emit finding({ Kind::CorsWildcardCreds, acao });
		}
		// TLS certificate.
		if (target.scheme() == QLatin1String("https")) {
			const QSslCertificate cert = reply->sslConfiguration().peerCertificate();
			if (!cert.isNull()) {
				const QDateTime expiry = cert.expiryDate();
				const qint64 days = QDateTime::currentDateTimeUtc().daysTo(expiry);
				if (days < 0) {
					++m_issues;
					emit finding({ Kind::CertExpired, expiry.toString(Qt::ISODate) });
				} else if (days <= 14) {
					++m_issues;
					emit finding({ Kind::CertExpiringSoon, QString::number(days) });
				}
			}
		}
		emit progress(++m_done, m_total);
		probeFiles();
	});
}

void Scanner::probeFiles()
{
	const QUrl base = m_target;
	const QString origin = base.scheme() + QStringLiteral("://") + base.authority();
	const QStringList paths = sensitivePaths();
	m_filesPending = paths.size();
	for (const QString &path : paths) {
		QNetworkRequest request(QUrl(origin + path));
		request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
		QNetworkReply *reply = m_network->get(request);
		connect(reply, &QNetworkReply::finished, this, [this, reply, path] {
			if (m_running) {
				const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
				if (status == 200 && sensitiveFileLooksReal(path, QString::fromUtf8(reply->readAll()))) {
					++m_issues;
					emit finding({ Kind::SensitiveFile, path });
				}
				emit progress(++m_done, m_total);
			}
			--m_filesPending;
			maybeFinish();
		});
	}
}

void Scanner::maybeFinish()
{
	if (m_running && m_filesPending <= 0) {
		const int issues = m_issues;
		m_running = false;
		emit finished(issues);
	}
}

void Scanner::stop()
{
	m_running = false;
	if (m_network) {
		m_network->deleteLater();
		m_network = nullptr;
	}
	m_filesPending = 0;
}

} // namespace Misconfig
