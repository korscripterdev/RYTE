#pragma once

#include "log/LogReader.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QDateTimeEdit;
class QLineEdit;
class QMenu;
class QTimer;
class QToolButton;

// The Log Center's filters: levels, categories, studio, project, time range, and the search
// (text or regular expression, matching case or not). Emits changed() a moment after the last edit.
class LogFilterBar : public QWidget
{
	Q_OBJECT

public:
	explicit LogFilterBar(QWidget *parent = nullptr);

	Log::Query query() const; // compiled
	QString error() const { return m_error; }

	void setSearch(const QString &text, bool regex, bool caseSensitive);
	void setMinimumLevel(Log::Level level);
	void setLevels(quint32 mask);
	void setCategories(const QStringList &categories); // empty: all
	void setTimeRange(qint64 fromMs, qint64 toMs);	   // 0: open
	void setBookmarkedOnly(bool on);
	void reset();
	// What the menus offer (from the log being shown).
	void setKnown(const QStringList &categories, const QStringList &studios, const QStringList &projects);
	void focusSearch();
	bool isPending() const; // an edit waits for its moment to apply

signals:
	void changed();

private:
	void schedule();
	void updateCategoryButton();

	QToolButton *m_levelButton;
	QMenu *m_levelMenu;
	QToolButton *m_categoryButton;
	QMenu *m_categoryMenu;
	QComboBox *m_studio;
	QComboBox *m_project;
	QCheckBox *m_useTime;
	QDateTimeEdit *m_from;
	QDateTimeEdit *m_to;
	QLineEdit *m_search;
	QToolButton *m_regex;
	QToolButton *m_case;
	QToolButton *m_bookmarked;
	QTimer *m_timer;
	quint32 m_levels = (1u << Log::kLevelCount) - 1;
	QStringList m_knownCategories;
	QSet<QString> m_categories;
	QString m_error;
};
