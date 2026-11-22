#pragma once

#include <QElapsedTimer>
#include <QDateTime>
#include <QHash>
#include <QPointer>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProcess;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

// The Testing view: tests of the open folder found in the source (pytest, Go, Rust, Jest and
// Vitest) or from CTest, as framework › file › test. Run all of them, a file, one test or the
// ones that failed; each gets passed / failed / skipped, the output stays below, and
// double-clicking opens the test.
class TestingPanel : public QWidget
{
	Q_OBJECT

public:
	explicit TestingPanel(QWidget *parent = nullptr);
	void setRoot(const QString &root);
	void discover();
	void runAll();
	void runFailed();
	int failedCount() const;

signals:
	void openLocation(const QString &path, int line, int column);
	void finished(int passed, int failed, int skipped);

private:
	enum Status { Unknown, Running, Passed, Failed, Skipped };
	struct Test
	{
		QString framework; // pytest, go, cargo, jest, vitest, ctest
		QString file;      // absolute
		QString name;      // shown, and what the runner reports
		QString id;        // what selects it (pytest node id, ctest name …)
		int line = 0;
		Status status = Unknown;
		QString output;    // the output around a failure
	};
	struct Job
	{
		QString framework;
		QString program;
		QStringList arguments;
		QString folder;
		QStringList tests; // keys of the tests it runs (marked Running)
		QString moduleDir; // JUnit: the Gradle or Maven module whose reports to read
		QDateTime started;
	};
	void scanFiles();
	void discoverCTest();
	void rebuildTree();
	void setStatus(const QString &key, Status status, const QString &output = QString());
	QList<Job> jobsFor(const QStringList &keys);
	void enqueue(const QList<Job> &jobs);
	void startNext();
	void parseOutput(const Job &job, const QString &output);
	void updateSummary();
	QStringList keysUnder(QTreeWidgetItem *item) const;
	QString ctestFolder() const;

	QString m_root;
	QHash<QString, Test> m_tests; // by key "framework|file|name"
	QStringList m_order;
	QTreeWidget *m_tree;
	QLineEdit *m_filter;
	QPlainTextEdit *m_log;
	QLabel *m_summary;
	QToolButton *m_stop;
	QList<Job> m_queue;
	QPointer<QProcess> m_process;
	Job m_current;
	QString m_currentOutput;
	QElapsedTimer m_timer;
	QHash<QString, QTreeWidgetItem *> m_items;
};
