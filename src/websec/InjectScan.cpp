#include "websec/InjectScan.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrlQuery>

namespace Inject {

QString redirectMarkerHost() { return QStringLiteral("ryte-redirect.invalid"); }

bool isPasswdLeak(const QString &body)
{
	static const QRegularExpression re(QStringLiteral("root:.*?:0:0:"));
	return re.match(body).hasMatch();
}

bool isCommandOutput(const QString &body)
{
	static const QRegularExpression re(QStringLiteral("uid=\\d+\\([^)]*\\)\\s+gid=\\d+"));
	return re.match(body).hasMatch();
}

bool isOpenRedirect(const QString &location)
{
	if (location.isEmpty()) {
		return false;
	}
	return QUrl(location).host() == redirectMarkerHost();
}

QStringList traversalPayloads()
{
	return {
		QStringLiteral("../../../../../../../../etc/passwd"),
		QStringLiteral("....//....//....//....//etc/passwd"),
		QStringLiteral("/etc/passwd"),
	};
}

QStringList commandPayloads()
{
	return { QStringLiteral("; id"), QStringLiteral("| id"), QStringLiteral("$(id)"), QStringLiteral("`id`") };
}

namespace {
QUrl withParam(const QUrl &target, const QList<QPair<QString, QString>> &items, const QString &param, const QString &value)
{
	QUrlQuery q;
	for (const auto &it : items) {
		q.addQueryItem(it.first, it.first == param ? value : it.second);
	}
	QUrl url = target;
	url.setQuery(q);
	return url;
}
} // namespace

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
	const auto items = QUrlQuery(target).queryItems(QUrl::FullyDecoded);
	if (items.isEmpty()) {
		emit failed(tr("The URL has no query parameters to test (add ?name=value)."));
		return;
	}
	for (const auto &it : items) {
		m_probes.append({ Kind::OpenRedirect, it.first, QStringLiteral("https://%1/").arg(redirectMarkerHost()),
			withParam(target, items, it.first, QStringLiteral("https://%1/").arg(redirectMarkerHost())) });
		for (const QString &p : traversalPayloads()) {
			m_probes.append({ Kind::PathTraversal, it.first, p, withParam(target, items, it.first, p) });
		}
		for (const QString &p : commandPayloads()) {
			m_probes.append({ Kind::CommandInjection, it.first, it.second + p, withParam(target, items, it.first, it.second + p) });
		}
	}
	if (m_probes.size() > kMaxRequests) {
		m_probes = m_probes.mid(0, kMaxRequests);
	}
	m_network = new QNetworkAccessManager(this);
	m_network->setAutoDeleteReplies(true);
	m_next = 0;
	m_done = 0;
	m_vulnerable = 0;
	m_running = true;
	sendNext();
}

void Scanner::stop()
{
	m_running = false;
	if (m_network) {
		m_network->deleteLater();
		m_network = nullptr;
	}
	m_probes.clear();
}

void Scanner::sendNext()
{
	if (!m_running) {
		return;
	}
	if (m_next >= m_probes.size()) {
		const int vuln = m_vulnerable;
		m_running = false;
		emit finished(vuln);
		return;
	}
	const Probe probe = m_probes.at(m_next++);
	QNetworkRequest request(probe.url);
	// Open redirect must read the Location header, not follow it; others may follow safely.
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
		probe.kind == Kind::OpenRedirect ? QNetworkRequest::ManualRedirectPolicy : QNetworkRequest::NoLessSafeRedirectPolicy);
	QNetworkReply *reply = m_network->get(request);
	connect(reply, &QNetworkReply::finished, this, [this, reply, probe] {
		if (!m_running) {
			return;
		}
		bool hit = false;
		if (probe.kind == Kind::OpenRedirect) {
			hit = isOpenRedirect(QString::fromUtf8(reply->rawHeader("Location")));
		} else if (reply->error() == QNetworkReply::NoError) {
			const QString body = QString::fromUtf8(reply->readAll());
			hit = probe.kind == Kind::PathTraversal ? isPasswdLeak(body) : isCommandOutput(body);
		}
		if (hit) {
			++m_vulnerable;
			emit finding({ probe.kind, probe.param, probe.payload });
		}
		emit progress(++m_done, m_probes.size());
		sendNext();
	});
}

} // namespace Inject
