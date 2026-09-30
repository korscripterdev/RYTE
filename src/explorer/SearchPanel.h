#pragma once

#include <QFutureWatcher>
#include <QWidget>

class QLineEdit;
class QLabel;
class QToolButton;
class QTreeWidget;

struct SearchHit {
	QString path;
	int line = 0;
	int column = 0;
	QString text;
};

class SearchPanel : public QWidget
{
	Q_OBJECT

public:
	explicit SearchPanel(QWidget *parent = nullptr);
	void setRoot(const QString &root) { m_root = root; }
	void focusSearch();

signals:
	void openLocation(const QString &path, int line, int column);

private:
	void runSearch();
	void showResults();

	QString m_root;
	QLineEdit *m_query;
	QLineEdit *m_include;
	QToolButton *m_case;
	QToolButton *m_regex;
	QLabel *m_summary;
	QTreeWidget *m_results;
	QFutureWatcher<QList<SearchHit>> m_watcher;
	int m_generation = 0;
};
