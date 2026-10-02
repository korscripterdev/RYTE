#include "extensions/ExtensionGallery.h"

#include "core/Settings.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QUrlQuery>

#include <memory>

namespace {

QString openVsxBase()
{
	QString base = Settings::stringValue("extensions.openVsxUrl").trimmed();
	if (base.isEmpty()) {
		base = QStringLiteral("https://open-vsx.org");
	}
	while (base.endsWith(QLatin1Char('/'))) {
		base.chop(1);
	}
	return base;
}

GalleryItem fromOpenVsx(const QJsonObject &o)
{
	GalleryItem g;
	g.source = QStringLiteral("openvsx");
	g.publisher = o.value(QStringLiteral("namespace")).toString();
	g.name = o.value(QStringLiteral("name")).toString();
	g.id = (g.publisher + QLatin1Char('.') + g.name).toLower();
	g.displayName = o.value(QStringLiteral("displayName")).toString(g.name);
	if (g.displayName.isEmpty()) {
		g.displayName = g.name;
	}
	g.description = o.value(QStringLiteral("description")).toString();
	g.version = o.value(QStringLiteral("version")).toString();
	const QJsonObject files = o.value(QStringLiteral("files")).toObject();
	g.download = QUrl(files.value(QStringLiteral("download")).toString());
	g.icon = QUrl(files.value(QStringLiteral("icon")).toString());
	g.readme = QUrl(files.value(QStringLiteral("readme")).toString());
	g.repository = o.value(QStringLiteral("repository")).toString();
	g.homepage = o.value(QStringLiteral("homepage")).toString();
	g.license = o.value(QStringLiteral("license")).toString();
	g.downloads = qint64(o.value(QStringLiteral("downloadCount")).toDouble());
	g.rating = o.value(QStringLiteral("averageRating")).toDouble();
	for (const QJsonValue &c : o.value(QStringLiteral("categories")).toArray()) {
		g.categories << c.toString();
	}
	// Open VSX lists themes and language packs with these categories; they need no code.
	g.hasCode = !(g.categories.contains(QStringLiteral("Themes")) || g.categories.contains(QStringLiteral("Snippets")));
	return g;
}

} // namespace

ExtensionGallery &ExtensionGallery::instance()
{
	static ExtensionGallery gallery;
	return gallery;
}

QNetworkReply *ExtensionGallery::get(const QUrl &url)
{
	QNetworkRequest request(url);
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	request.setTransferTimeout(20000);
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("RYTE/%1").arg(QStringLiteral(RYTE_VERSION)));
	request.setRawHeader("Accept", "application/json");
	return m_network.get(request);
}

void ExtensionGallery::registry(std::function<void(const QList<GalleryItem> &, const QString &)> done)
{
	// The registry is small; keep it for ten minutes.
	if (!m_registry.isEmpty() && QDateTime::currentMSecsSinceEpoch() - m_registryTime < 600000) {
		done(m_registry, QString());
		return;
	}
	const QUrl url(Settings::stringValue("extensions.galleryUrl").trimmed());
	if (!url.isValid() || url.isEmpty()) {
		done({}, QString());
		return;
	}
	QNetworkReply *reply = get(url);
	connect(reply, &QNetworkReply::finished, this, [this, reply, url, done] {
		reply->deleteLater();
		if (reply->error() != QNetworkReply::NoError) {
			done({}, reply->errorString());
			return;
		}
		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
		const QJsonArray list = doc.isArray() ? doc.array() : doc.object().value(QStringLiteral("extensions")).toArray();
		QList<GalleryItem> items;
		for (const QJsonValue &v : list) {
			const QJsonObject o = v.toObject();
			GalleryItem g;
			g.source = QStringLiteral("ryte");
			g.publisher = o.value(QStringLiteral("publisher")).toString();
			g.name = o.value(QStringLiteral("name")).toString();
			g.id = o.value(QStringLiteral("id")).toString((g.publisher + QLatin1Char('.') + g.name)).toLower();
			g.displayName = o.value(QStringLiteral("displayName")).toString(g.name);
			g.description = o.value(QStringLiteral("description")).toString();
			g.version = o.value(QStringLiteral("version")).toString();
			// Relative links are relative to the registry file.
			g.download = url.resolved(QUrl(o.value(QStringLiteral("download")).toString()));
			if (o.contains(QStringLiteral("icon"))) {
				g.icon = url.resolved(QUrl(o.value(QStringLiteral("icon")).toString()));
			}
			if (o.contains(QStringLiteral("readme"))) {
				g.readme = url.resolved(QUrl(o.value(QStringLiteral("readme")).toString()));
			}
			g.repository = o.value(QStringLiteral("repository")).toString();
			g.homepage = o.value(QStringLiteral("homepage")).toString();
			g.license = o.value(QStringLiteral("license")).toString();
			g.downloads = qint64(o.value(QStringLiteral("downloads")).toDouble());
			for (const QJsonValue &c : o.value(QStringLiteral("categories")).toArray()) {
				g.categories << c.toString();
			}
			g.hasCode = o.value(QStringLiteral("hasCode")).toBool(true);
			if (!g.id.isEmpty() && g.download.isValid()) {
				items << g;
			}
		}
		m_registry = items;
		m_registryTime = QDateTime::currentMSecsSinceEpoch();
		done(items, QString());
	});
}

void ExtensionGallery::openVsx(const QString &query, std::function<void(const QList<GalleryItem> &, const QString &)> done)
{
	QUrl url(openVsxBase() + QStringLiteral("/api/-/search"));
	QUrlQuery q;
	q.addQueryItem(QStringLiteral("query"), query);
	q.addQueryItem(QStringLiteral("size"), QStringLiteral("30"));
	q.addQueryItem(QStringLiteral("sortBy"), query.isEmpty() ? QStringLiteral("downloadCount") : QStringLiteral("relevance"));
	url.setQuery(q);
	QNetworkReply *reply = get(url);
	connect(reply, &QNetworkReply::finished, this, [reply, done] {
		reply->deleteLater();
		if (reply->error() != QNetworkReply::NoError) {
			done({}, reply->errorString());
			return;
		}
		QList<GalleryItem> items;
		for (const QJsonValue &v : QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("extensions")).toArray()) {
			items << fromOpenVsx(v.toObject());
		}
		done(items, QString());
	});
}

void ExtensionGallery::search(const QString &query, std::function<void(const QList<GalleryItem> &, const QString &, const QString &)> done)
{
	registry([query, done](const QList<GalleryItem> &all, const QString &error) {
		const QString q = query.trimmed().toLower();
		QList<GalleryItem> matches;
		for (const GalleryItem &g : all) {
			const QString haystack = (g.id + QLatin1Char(' ') + g.displayName + QLatin1Char(' ') + g.description + QLatin1Char(' ') + g.categories.join(QLatin1Char(' '))).toLower();
			if (q.isEmpty() || haystack.contains(q)) {
				matches << g;
			}
		}
		done(matches, QStringLiteral("ryte"), error);
	});
	if (Settings::boolValue("extensions.openVsx")) {
		openVsx(query.trimmed(), [done](const QList<GalleryItem> &items, const QString &error) { done(items, QStringLiteral("openvsx"), error); });
	}
}

void ExtensionGallery::latest(const QStringList &ids, std::function<void(const QHash<QString, GalleryItem> &)> done)
{
	auto result = std::make_shared<QHash<QString, GalleryItem>>();
	auto remaining = std::make_shared<int>(1 + (Settings::boolValue("extensions.openVsx") ? int(ids.size()) : 0));
	const auto finish = [result, remaining, done] {
		if (--*remaining == 0) {
			done(*result);
		}
	};
	registry([ids, result, finish](const QList<GalleryItem> &all, const QString &) {
		for (const GalleryItem &g : all) {
			if (ids.contains(g.id)) {
				result->insert(g.id, g);
			}
		}
		finish();
	});
	if (!Settings::boolValue("extensions.openVsx")) {
		return;
	}
	for (const QString &id : ids) {
		const QString ns = id.section(QLatin1Char('.'), 0, 0);
		const QString name = id.section(QLatin1Char('.'), 1);
		QNetworkReply *reply = get(QUrl(openVsxBase() + QStringLiteral("/api/%1/%2").arg(ns, name)));
		connect(reply, &QNetworkReply::finished, this, [reply, result, finish] {
			reply->deleteLater();
			if (reply->error() == QNetworkReply::NoError) {
				const GalleryItem g = fromOpenVsx(QJsonDocument::fromJson(reply->readAll()).object());
				if (!g.id.isEmpty() && !result->contains(g.id)) {
					result->insert(g.id, g);
				}
			}
			finish();
		});
	}
}

void ExtensionGallery::readme(const GalleryItem &item, std::function<void(const QString &)> done)
{
	if (!item.readme.isValid() || item.readme.isEmpty()) {
		if (item.source == QLatin1String("openvsx")) {
			// Search results leave the readme out; the extension's own record has it.
			QNetworkReply *reply = get(QUrl(openVsxBase() + QStringLiteral("/api/%1/%2").arg(item.publisher, item.name)));
			connect(reply, &QNetworkReply::finished, this, [this, reply, done] {
				reply->deleteLater();
				const GalleryItem full = fromOpenVsx(QJsonDocument::fromJson(reply->readAll()).object());
				if (full.readme.isValid() && !full.readme.isEmpty()) {
					readme(full, done);
				} else {
					done(QString());
				}
			});
			return;
		}
		done(QString());
		return;
	}
	QNetworkReply *reply = get(item.readme);
	connect(reply, &QNetworkReply::finished, this, [reply, done] {
		reply->deleteLater();
		done(reply->error() == QNetworkReply::NoError ? QString::fromUtf8(reply->readAll()) : QString());
	});
}

void ExtensionGallery::icon(const QUrl &url, std::function<void(const QPixmap &)> done)
{
	if (!url.isValid() || url.isEmpty()) {
		done(QPixmap());
		return;
	}
	const QString key = url.toString();
	if (m_icons.contains(key)) {
		done(m_icons.value(key));
		return;
	}
	QNetworkReply *reply = get(url);
	connect(reply, &QNetworkReply::finished, this, [this, reply, key, done] {
		reply->deleteLater();
		QPixmap pm;
		if (reply->error() == QNetworkReply::NoError) {
			pm.loadFromData(reply->readAll());
		}
		m_icons.insert(key, pm);
		done(pm);
	});
}
