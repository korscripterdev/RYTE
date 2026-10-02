#pragma once

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPixmap>
#include <QUrl>

#include <functional>

// An extension offered for download: from the RYTE registry (a JSON list, see
// extensions.galleryUrl) or from Open VSX (the open VS Code extension registry).
struct GalleryItem {
	QString source; // ryte | openvsx
	QString id;     // publisher.name, lower case
	QString name;
	QString publisher;
	QString displayName;
	QString description;
	QString version;
	QUrl download;
	QUrl icon;
	QUrl readme;
	QString repository;
	QString homepage;
	QString license;
	QStringList categories;
	qint64 downloads = 0;
	double rating = 0;
	bool hasCode = true; // false: themes, snippets and other declarative extensions
};

class ExtensionGallery : public QObject
{
	Q_OBJECT

public:
	static ExtensionGallery &instance();

	// Results of both registries (as they arrive; done may be called twice with partial lists).
	void search(const QString &query, std::function<void(const QList<GalleryItem> &items, const QString &source, const QString &error)> done);
	// Latest versions of installed extensions, by id (for update checks).
	void latest(const QStringList &ids, std::function<void(const QHash<QString, GalleryItem> &items)> done);
	void readme(const GalleryItem &item, std::function<void(const QString &markdown)> done);
	void icon(const QUrl &url, std::function<void(const QPixmap &pixmap)> done);

private:
	ExtensionGallery() = default;
	void registry(std::function<void(const QList<GalleryItem> &, const QString &error)> done);
	void openVsx(const QString &query, std::function<void(const QList<GalleryItem> &, const QString &error)> done);
	QNetworkReply *get(const QUrl &url);

	QNetworkAccessManager m_network;
	QList<GalleryItem> m_registry;
	qint64 m_registryTime = 0;
	QHash<QString, QPixmap> m_icons;
};
