#include "websec/XssScan.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrlQuery>

namespace Xss {

QStringList probes()
{
	// Classic reflected-XSS vectors across the common contexts (raw HTML, attribute, tag).
	return {
		QStringLiteral("<MARK>"),
		QStringLiteral("\"><svg/onload=MARK>"),
		QStringLiteral("'><script>MARK</script>"),
		QStringLiteral("<img src=x onerror=MARK>"),
		QStringLiteral("\" autofocus onfocus=MARK x=\""),
		QStringLiteral("</title><script>MARK</script>"),
		QStringLiteral("<MARK/>"),
	};
}

QList<Mutation> buildMutations(const QUrl &target, const QStringList &probeList)
{
	QList<Mutation> out;
	QUrlQuery query(target);
	const auto items = query.queryItems(QUrl::FullyDecoded);
	int n = 0;
	for (const auto &item : items) {
		for (const QString &probe : probeList) {
			const QString marker = QStringLiteral("rx%1z").arg(n++);
			QString payload = probe;
			payload.replace(QStringLiteral("MARK"), marker);
			QUrlQuery mutated;
			for (const auto &other : items) {
				mutated.addQueryItem(other.first, other.first == item.first ? payload : other.second);
			}
			QUrl url = target;
			url.setQuery(mutated);
			out.append({ item.first, payload, marker, url });
		}
	}
	return out;
}

Verdict classify(const QString &body, const QString &marker, const QString &payload)
{
	if (!body.contains(marker)) {
		return Verdict::NotReflected;
	}
	// The whole payload — angle brackets, quotes and all — came back verbatim: the markup was
	// not neutralised, so an injected script/handler would land in the page.
	// shortcut: verbatim reflection, not proof of execution (CSP/context may still block it);
	// upgrade to a headless-browser exec check if false positives matter.
	if (body.contains(payload)) {
		return Verdict::Vulnerable;
	}
	return Verdict::Escaped;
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
	m_mutations = buildMutations(target, probes());
	if (m_mutations.isEmpty()) {
		emit failed(tr("The URL has no query parameters to test (add ?name=value)."));
		return;
	}
	if (m_mutations.size() > kMaxRequests) {
		m_mutations = m_mutations.mid(0, kMaxRequests);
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
	m_mutations.clear();
}

void Scanner::sendNext()
{
	if (!m_running) {
		return;
	}
	if (m_next >= m_mutations.size()) {
		const int vuln = m_vulnerable;
		m_running = false;
		emit finished(vuln);
		return;
	}
	const Mutation mutation = m_mutations.at(m_next++);
	QNetworkRequest request(mutation.url);
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	QNetworkReply *reply = m_network->get(request);
	connect(reply, &QNetworkReply::finished, this, [this, reply, mutation] {
		if (!m_running) {
			return;
		}
		const QString body = QString::fromUtf8(reply->readAll());
		const Verdict verdict = reply->error() == QNetworkReply::NoError
			? classify(body, mutation.marker, mutation.payload)
			: Verdict::NotReflected;
		if (verdict == Verdict::Vulnerable) {
			++m_vulnerable;
		}
		if (verdict != Verdict::NotReflected) {
			emit finding({ mutation.param, mutation.payload, verdict });
		}
		emit progress(++m_done, m_mutations.size());
		sendNext(); // sequential: one host, one request at a time
	});
}

} // namespace Xss
