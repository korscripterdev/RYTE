#pragma once

#include "editor/EditorTab.h"

#include <QHash>
#include <functional>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QScrollArea;
class QCheckBox;
class QVBoxLayout;

// Settings editor generated from resources/settings/schema.json: search,
// categories, per-language overrides, reset to default and settings.json.
class SettingsPage : public EditorTab
{
	Q_OBJECT

public:
	explicit SettingsPage(QWidget *parent = nullptr);
	QString title() const override { return tr("Settings"); }
	QString iconName() const override { return QStringLiteral("settings"); }

	// Shows only the settings matching a search, e.g. "@modified" or "editor.font".
	void search(const QString &text);

signals:
	void settingsChanged();
	void restartRequested();
	void openFileRequested(const QString &path);
	// "Where is this used?": the part of the window the setting changes.
	void whereUsedRequested(const QString &key);
	// A value was changed here; before is what it was (and whether it was set at all), for Undo.
	void settingCommitted(const QString &key, const QVariant &before, bool wasSet, const QString &languageId);

private:
	struct Row {
		QWidget *widget = nullptr;
		QWidget *control = nullptr;
		QLabel *modified = nullptr;
		QWidget *reset = nullptr;
		QString key;
		QString category;
		QString haystack; // lower-case search text
		bool perLanguage = false;
		std::function<void()> refresh;
	};

	void buildRows(QVBoxLayout *layout);
	void rebuildRows(); // extensions added or removed settings
	QWidget *createControl(Row &row);
	void refreshRow(Row &row);
	void applyFilter();
	QString scope() const; // "" = user settings, otherwise a language id

	QLineEdit *m_search = nullptr;
	QComboBox *m_scope = nullptr;
	QCheckBox *m_modifiedOnly = nullptr;
	QListWidget *m_categories = nullptr;
	QScrollArea *m_scroll = nullptr;
	QLabel *m_count = nullptr;
	QList<Row> m_rows;
	QHash<QString, QWidget *> m_headers;
	bool m_updating = false;
	bool m_scrollingFromList = false;
	void syncCategoryToScroll();
	void rebuildRecent();
	QWidget *m_recentBar = nullptr;
};
