#pragma once

#include <QFutureWatcher>
#include <QHash>
#include <QRegularExpression>
#include <QWidget>

#include <functional>

class QLineEdit;
class QLabel;
class QToolButton;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

struct SearchHit {
	QString path;
	int line = 0;
	int column = 0;
	int length = 0;
	QString text;
};

// Search (and replace) in the files of the open folder: match case, whole word,
// regular expressions with $1 groups in the replacement, files to include and
// to exclude.
class SearchPanel : public QWidget
{
	Q_OBJECT

public:
	explicit SearchPanel(QWidget *parent = nullptr);
	void setRoot(const QString &root) { m_root = root; }
	void focusSearch();
	void focusReplace();
	void setQuery(const QString &text);

	// The text of files open in editors (with unsaved edits), searched instead of the disk.
	void setOpenTextsProvider(std::function<QHash<QString, QString>()> provider) { m_openTexts = std::move(provider); }

signals:
	void openLocation(const QString &path, int line, int column);
	// New contents for files; MainWindow puts open files into their editors and writes the rest.
	void replaceRequested(const QHash<QString, QString> &contents);

private:
	void runSearch();
	void showResults();
	QRegularExpression pattern() const;
	QString replacementFor(const QRegularExpressionMatch &match) const;
	void replace(const QStringList &paths, int onlyLine = -1, int onlyColumn = -1);
	void showMenu(const QPoint &pos);

	QString m_root;
	QLineEdit *m_query;
	QLineEdit *m_replace;
	QWidget *m_replaceRow;
	QLineEdit *m_include;
	QLineEdit *m_exclude;
	QToolButton *m_toggleReplace;
	QToolButton *m_case;
	QToolButton *m_word;
	QToolButton *m_regex;
	QPushButton *m_replaceAll;
	QLabel *m_summary;
	QTreeWidget *m_results;
	QFutureWatcher<QList<SearchHit>> m_watcher;
	std::function<QHash<QString, QString>()> m_openTexts;
	QStringList m_resultFiles;
};
