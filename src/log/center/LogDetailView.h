#pragma once

#include "log/LogTypes.h"

#include <QWidget>

class QLabel;
class QListWidget;
class QTabWidget;
class QTextBrowser;
class QTreeWidget;
class QTreeWidgetItem;

// The selected event: its fields, its structured data as a tree, its stack trace (each frame can
// open the source), related events (same trace, the event it follows), and the same event in the
// other log (private ↔ general) with the masked fields marked.
class LogDetailView : public QWidget
{
	Q_OBJECT

public:
	explicit LogDetailView(QWidget *parent = nullptr);

	void display(const Log::Event &e, const QList<std::pair<int, int>> &highlights);
	void clear();
	void setRelated(const QList<Log::Event> &events);
	void setCounterpart(const Log::Event *other, bool otherIsPrivate); // nullptr: not available
	void showCompare();
	Log::Event current() const { return m_event; }

signals:
	void openSource(const QString &file, int line);
	void selectEvent(quint64 id);

private:
	void fillData(QTreeWidgetItem *parent, const QString &key, const QJsonValue &value);

	Log::Event m_event;
	QTabWidget *m_tabs;
	QTextBrowser *m_summary;
	QTreeWidget *m_data;
	QListWidget *m_stack;
	QListWidget *m_related;
	QTreeWidget *m_compare;
	QLabel *m_compareNote;
};
