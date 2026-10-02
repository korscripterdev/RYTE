#pragma once

#include "editor/EditorTab.h"
#include "extensions/ExtensionGallery.h"

class QLabel;
class QHBoxLayout;
class QTabWidget;
class QTextBrowser;

// An extension's page: README, what it contributes, changelog and details,
// with install / enable / uninstall buttons. For installed extensions and for
// registry results.
class ExtensionDetails : public EditorTab
{
	Q_OBJECT

public:
	explicit ExtensionDetails(const QString &extensionId, QWidget *parent = nullptr);
	ExtensionDetails(const GalleryItem &item, QWidget *parent = nullptr);

	QString title() const override;
	QString iconName() const override { return QStringLiteral("extensions"); }
	QString extensionId() const { return m_id; }

signals:
	void message(const QString &text, bool error);
	void openFileRequested(const QString &path);
	void settingsRequested(const QString &extensionId);

private:
	void build();
	void refresh();
	void showMarkdown(QTextBrowser *view, const QString &markdown, const QString &baseFolder);

	QString m_id;
	bool m_gallery = false;
	GalleryItem m_item;
	QLabel *m_icon = nullptr;
	QLabel *m_name = nullptr;
	QLabel *m_meta = nullptr;
	QLabel *m_description = nullptr;
	QHBoxLayout *m_buttons = nullptr;
	QTabWidget *m_tabs = nullptr;
	QTextBrowser *m_readme = nullptr;
	QTextBrowser *m_contributions = nullptr;
	QTextBrowser *m_changelog = nullptr;
	QTextBrowser *m_info = nullptr;
	bool m_installing = false;
};
