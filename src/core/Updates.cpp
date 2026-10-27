#include "core/Updates.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QStringList>
#include <QUrl>

#ifndef RYTE_UPDATE_REPO
#define RYTE_UPDATE_REPO "korscripterdev/RYTE"
#endif

namespace Updates {

int compareVersions(const QString &a, const QString &b)
{
	const auto split = [](QString v) {
		v = v.trimmed();
		if (v.startsWith(QLatin1Char('v')) || v.startsWith(QLatin1Char('V'))) {
			v = v.mid(1);
		}
		const QString core = v.section(QLatin1Char('-'), 0, 0).section(QLatin1Char('+'), 0, 0);
		const QString pre = v.contains(QLatin1Char('-')) ? v.section(QLatin1Char('-'), 1).section(QLatin1Char('+'), 0, 0) : QString();
		return qMakePair(core.split(QLatin1Char('.')), pre);
	};
	const auto [coreA, preA] = split(a);
	const auto [coreB, preB] = split(b);
	for (int i = 0; i < qMax(coreA.size(), coreB.size()); ++i) {
		const int x = coreA.value(i, QStringLiteral("0")).toInt();
		const int y = coreB.value(i, QStringLiteral("0")).toInt();
		if (x != y) {
			return x < y ? -1 : 1;
		}
	}
	if (preA.isEmpty() != preB.isEmpty()) {
		return preA.isEmpty() ? 1 : -1; // 1.0.0 is newer than 1.0.0-beta
	}
	// beta.2 < beta.10: compare dot-separated parts, numbers as numbers.
	const QStringList pa = preA.split(QLatin1Char('.'));
	const QStringList pb = preB.split(QLatin1Char('.'));
	for (int i = 0; i < qMax(pa.size(), pb.size()); ++i) {
		if (i >= pa.size() || i >= pb.size()) {
			return pa.size() < pb.size() ? -1 : 1;
		}
		bool na = false;
		bool nb = false;
		const int x = pa.at(i).toInt(&na);
		const int y = pb.at(i).toInt(&nb);
		const int c = na && nb ? (x < y ? -1 : x > y ? 1 : 0) : pa.at(i).compare(pb.at(i));
		if (c != 0) {
			return c < 0 ? -1 : 1;
		}
	}
	return 0;
}

QString currentPlatform()
{
#if defined(Q_OS_MACOS)
	return QStringLiteral("mac");
#elif defined(Q_OS_WIN)
	return QStringLiteral("windows");
#else
	return QStringLiteral("linux");
#endif
}

QString repository()
{
	return QStringLiteral(RYTE_UPDATE_REPO);
}

Release parseRelease(const QJsonObject &json, const QString &platform)
{
	Release r;
	r.version = json.value(QStringLiteral("tag_name")).toString();
	if (r.version.startsWith(QLatin1Char('v')) || r.version.startsWith(QLatin1Char('V'))) {
		r.version = r.version.mid(1);
	}
	r.pageUrl = json.value(QStringLiteral("html_url")).toString();
	r.notes = json.value(QStringLiteral("body")).toString();
	r.prerelease = json.value(QStringLiteral("prerelease")).toBool();
	r.published = QDateTime::fromString(json.value(QStringLiteral("published_at")).toString(), Qt::ISODate);
	// The first asset that fits the platform, in order of preference.
	const QList<QRegularExpression> wanted = platform == QLatin1String("mac") ? QList<QRegularExpression> { QRegularExpression(QStringLiteral("\\.dmg$")) }
		: platform == QLatin1String("windows")
		? QList<QRegularExpression> { QRegularExpression(QStringLiteral("setup.*\\.exe$"), QRegularExpression::CaseInsensitiveOption),
			  QRegularExpression(QStringLiteral("windows.*\\.zip$"), QRegularExpression::CaseInsensitiveOption) }
		: QList<QRegularExpression> { QRegularExpression(QStringLiteral("\\.AppImage$")), QRegularExpression(QStringLiteral("linux.*\\.tar\\.gz$")) };
	const QJsonArray assets = json.value(QStringLiteral("assets")).toArray();
	for (const QRegularExpression &re : wanted) {
		for (const QJsonValue &a : assets) {
			if (re.match(a.toObject().value(QStringLiteral("name")).toString()).hasMatch()) {
				r.downloadUrl = a.toObject().value(QStringLiteral("browser_download_url")).toString();
				break;
			}
		}
		if (!r.downloadUrl.isEmpty()) {
			break;
		}
	}
	if (r.downloadUrl.isEmpty()) {
		r.downloadUrl = r.pageUrl;
	}
	return r;
}

Checker::Checker(QObject *parent)
	: QObject(parent)
{
}

void Checker::latest(std::function<void(Release, QString, bool)> done)
{
	QNetworkRequest request(QUrl(QStringLiteral("https://api.github.com/repos/%1/releases/latest").arg(repository())));
	request.setRawHeader("Accept", "application/vnd.github+json");
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("RYTE"));
	request.setTransferTimeout(15000);
	QNetworkReply *reply = m_network.get(request);
	connect(reply, &QNetworkReply::finished, this, [reply, done] {
		reply->deleteLater();
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		if (status == 404) {
			done({}, QString(), true);
			return;
		}
		if (reply->error() != QNetworkReply::NoError) {
			done({}, reply->errorString(), false);
			return;
		}
		done(parseRelease(QJsonDocument::fromJson(reply->readAll()).object(), currentPlatform()), QString(), false);
	});
}

} // namespace Updates
