#pragma once

#include "extensions/ExtensionGallery.h"

#include <QHash>
#include <QSet>
#include <QTimer>
#include <QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QToolButton;

// The Extensions view (Ctrl+Shift+X): installed and development extensions,
// and search in the RYTE registry and Open VSX with install / update buttons.
class ExtensionsPanel : public QWidget
{
	Q_OBJECT

public:
	explicit ExtensionsPanel(QWidget *parent = nullptr);

	void focusSearch();
	void setSearch(const QString &text);
	void refresh();

	static int compareVersions(const QString &a, const QString &b);

signals:
	void detailsRequested(const QString &extensionId);
	void galleryDetailsRequested(const GalleryItem &item);
	// new, installFile, installFolder, addDevelopmentFolder, package, reload, log, openFolder
	void actionRequested(const QString &action);
	void message(const QString &text, bool error);

private:
	void rebuild();
	void runSearch();
	void addHeader(const QString &title, int count = -1);
	void addInstalled(const QString &id);
	void addGallery(const GalleryItem &item);
	void install(const GalleryItem &item, QToolButton *button);
	void checkUpdates();

	QLineEdit *m_search;
	QListWidget *m_list;
	QLabel *m_status;
	QTimer m_searchTimer;
	QList<GalleryItem> m_ryteResults;
	QList<GalleryItem> m_openVsxResults;
	QString m_ryteError;
	QString m_openVsxError;
	bool m_searching = false;
	int m_searchSerial = 0;
	QHash<QString, GalleryItem> m_updates; // installed id -> newer gallery version
	bool m_updatesChecked = false;
	QSet<QString> m_installing;
};
