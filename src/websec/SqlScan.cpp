#include "websec/SqlScan.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrlQuery>

namespace Sql {

QStringList errorSignatures()
{
	return {
		QStringLiteral("you have an error in your sql syntax"),
		QStringLiteral("warning: mysql"),
		QStringLiteral("mysql_fetch"),
		QStringLiteral("valid mysql result"),
		QStringLiteral("mysqli"),
		QStringLiteral("pg_query"),
		QStringLiteral("postgresql"),
		QStringLiteral("unterminated quoted string"),
		QStringLiteral("sqlite3"),
		QStringLiteral("sqlite_error"),
		QStringLiteral("sqlstate"),
		QStringLiteral("ora-0"),
		QStringLiteral("quoted string not properly terminated"),
		QStringLiteral("unclosed quotation mark"),
		QStringLiteral("incorrect syntax near"),
		QStringLiteral("odbc sql server"),
		QStringLiteral("microsoft ole db"),
		QStringLiteral("syntax error at or near"),
	};
}

bool looksLikeSqlError(const QString &body)
{
	const QString low = body.toLower();
	for (const QString &sig : errorSignatures()) {
		if (low.contains(sig)) {
			return true;
		}
	}
	return false;
}

bool booleanDiffers(int baselineLen, int trueLen, int falseLen)
{
	if (baselineLen <= 0) {
		return false;
	}
	const int nearT = qMax(40, baselineLen / 50); // TRUE within ~2% of baseline
	const int farTF = qMax(60, trueLen / 20);     // FALSE at least ~5% away from TRUE
	return qAbs(trueLen - baselineLen) <= nearT && qAbs(trueLen - falseLen) >= farTF;
}

QString errorPayload(const QString &value) { return value + QStringLiteral("'"); }
QString truePayload(const QString &value) { return value + QStringLiteral("' OR '1'='1"); }
QString falsePayload(const QString &value) { return value + QStringLiteral("' AND '1'='2"); }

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
	if (QUrlQuery(target).isEmpty()) {
		emit failed(tr("The URL has no query parameters to test (add ?name=value)."));
		return;
	}
	m_target = target;
	m_network = new QNetworkAccessManager(this);
	m_network->setAutoDeleteReplies(true);
	m_next = 0;
	m_done = 0;
	m_vulnerable = 0;
	m_running = true;
	fetchBaseline(target);
}

void Scanner::stop()
{
	m_running = false;
	if (m_network) {
		m_network->deleteLater();
		m_network = nullptr;
	}
	m_probes.clear();
	m_baseline.clear();
	m_trueLen.clear();
	m_falseLen.clear();
	m_truePayload.clear();
	m_boolParam.clear();
}

void Scanner::fetchBaseline(const QUrl &target)
{
	QNetworkRequest request(target);
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	QNetworkReply *reply = m_network->get(request);
	connect(reply, &QNetworkReply::finished, this, [this, reply] {
		if (!m_running) {
			return;
		}
		m_baseline = QString::fromUtf8(reply->readAll());
		// Build probes: per param an error probe plus a TRUE/FALSE pair (bucket = group*2 [+1]).
		const auto items = QUrlQuery(m_target).queryItems(QUrl::FullyDecoded);
		int group = 0;
		for (const auto &it : items) {
			m_probes.append({ it.first, errorPayload(it.second), Verdict::ErrorBased, -1,
				withParam(m_target, items, it.first, errorPayload(it.second)) });
			m_probes.append({ it.first, truePayload(it.second), Verdict::BooleanBased, group * 2,
				withParam(m_target, items, it.first, truePayload(it.second)) });
			m_probes.append({ it.first, falsePayload(it.second), Verdict::BooleanBased, group * 2 + 1,
				withParam(m_target, items, it.first, falsePayload(it.second)) });
			++group;
		}
		if (m_probes.size() > kMaxRequests) {
			m_probes = m_probes.mid(0, kMaxRequests);
		}
		sendNext();
	});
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
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	QNetworkReply *reply = m_network->get(request);
	connect(reply, &QNetworkReply::finished, this, [this, reply, probe] {
		if (!m_running) {
			return;
		}
		const QString body = reply->error() == QNetworkReply::NoError ? QString::fromUtf8(reply->readAll()) : QString();
		if (probe.verdict == Verdict::ErrorBased) {
			if (!body.isEmpty() && looksLikeSqlError(body) && !looksLikeSqlError(m_baseline)) {
				++m_vulnerable;
				emit finding({ probe.param, probe.payload, Verdict::ErrorBased });
			}
		} else {
			// Collect the TRUE/FALSE pair per group, decide once both are in.
			const int grp = probe.bucket / 2;
			if (probe.bucket % 2 == 0) {
				m_trueLen[grp] = body.length();
				m_truePayload[grp] = probe.payload;
				m_boolParam[grp] = probe.param;
			} else {
				m_falseLen[grp] = body.length();
			}
			if (m_trueLen.contains(grp) && m_falseLen.contains(grp)) {
				if (booleanDiffers(m_baseline.length(), m_trueLen[grp], m_falseLen[grp])) {
					++m_vulnerable;
					emit finding({ m_boolParam[grp], m_truePayload[grp], Verdict::BooleanBased });
				}
				m_trueLen.remove(grp);
				m_falseLen.remove(grp);
				m_truePayload.remove(grp);
				m_boolParam.remove(grp);
			}
		}
		emit progress(++m_done, m_probes.size());
		sendNext(); // sequential: one host, one request at a time
	});
}

} // namespace Sql
