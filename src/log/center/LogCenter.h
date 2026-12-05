#pragma once

#include "editor/EditorTab.h"
#include "log/LogExport.h"
#include "log/LogReader.h"

#include <QFutureWatcher>

#include <atomic>
#include <memory>

class LogDetailView;
class LogFilterBar;
class LogStatsView;
class LogTableModel;
class QComboBox;
class QLabel;
class QProgressBar;
class QSplitter;
class QTableView;
class QTimer;
class QToolButton;

// Workspace › Log Center: RYTE's log, live or from earlier sessions, private or general, with
// filters, search, details, statistics, bookmarks and exports. Large logs are read page by page
// and filtered off the UI thread. The COMMAND.LOG.* commands drive the same functions.
class LogCenter : public EditorTab
{
	Q_OBJECT

public:
	explicit LogCenter(QWidget *parent = nullptr);
	~LogCenter() override;
	QString title() const override { return tr("Log Center"); }
	QString iconName() const override { return QStringLiteral("list-tree"); }
	void reload() override;

	// Live streaming.
	void setPaused(bool paused);
	bool isPaused() const { return m_paused; }
	bool isLive() const { return m_session == QLatin1String("live"); }
	void clearView(); // empties the live view (the files keep everything)

	// Filters and search.
	void search(const QString &text, bool regex, bool caseSensitive);
	void setMinimumLevel(Log::Level level);
	void setCategories(const QStringList &categories);
	void setTimeRange(qint64 fromMs, qint64 toMs);
	void resetFilters();

	// What is shown.
	bool showPrivate(bool privateLog, QString *error); // asks for consent before the private log
	bool isPrivate() const { return m_private; }
	bool openSession(const QString &id, QString *error); // "live", "current" (this session's files) or an id
	bool openLogFile(const QString &path, QString *error); // a .jsonl or an archive (.zip)
	bool compare(quint64 id, QString *error);			   // 0: the selected event
	void showStatistics(bool show);
	QString statisticsText();
	Log::Export::Result exportTo(const QString &path, Log::Export::Format format); // what the filters keep

	// For the commands and tests.
	int shownCount() const;
	int totalCount() const;
	quint64 selectedId() const;
	bool selectId(quint64 id);
	bool waitUntilIdle(int timeoutMs); // filtering and loading finished
	QString sessionShown() const { return m_session; }

	// Asks for consent to the private log; true when given (and the setting is turned on).
	static bool askPrivateConsent(QWidget *parent);

signals:
	void openSource(const QString &file, int line);
	void openPath(const QString &path);
	void message(const QString &text, bool error);

private:
	void buildToolbar();
	void buildMenu(QToolButton *more);
	void fillSessions();
	void poll();
	void applyFilter();
	void filterFinished();
	void selectionChanged();
	void updateStatus();
	void refreshStatistics();
	void loadFiles(const QStringList &files, const QString &label);
	void updateKnown();
	void toggleBookmark();
	void copySelected(bool json);
	void exportInteractive();
	void openSelectedSource();
	void showCrashReports();
	void repairLogs();
	void writeDiagnostics();
	QList<Log::Event> relatedTo(const Log::Event &e) const;
	bool counterpart(const Log::Event &e, Log::Event *out);
	QStringList sessionFiles(const QString &id, bool privateLog) const;
	void setBusy(const QString &text);

	std::shared_ptr<Log::LogSource> m_source;
	std::shared_ptr<Log::LogSource> m_other; // the other log of the same session (compare)
	QString m_otherSession;
	LogTableModel *m_model;
	QTableView *m_table;
	LogFilterBar *m_filters;
	LogDetailView *m_detail;
	LogStatsView *m_stats;
	QSplitter *m_vertical;
	QComboBox *m_sessions;
	QToolButton *m_pause;
	QToolButton *m_general;
	QToolButton *m_privateButton;
	QToolButton *m_statsButton;
	QLabel *m_status;
	QProgressBar *m_progress;
	QTimer *m_poll;
	QTimer *m_fileRefresh;

	QString m_session = QStringLiteral("live");
	bool m_private = false;
	bool m_paused = false;
	quint64 m_lastId = 0;
	Log::Query m_query;
	bool m_filtering = false;
	bool m_refilter = false;
	bool m_loading = false;
	std::shared_ptr<std::atomic<bool>> m_cancel;
	QFutureWatcher<std::vector<int>> m_filterWatcher;
	QFutureWatcher<Log::Statistics> m_statsWatcher;
	QSet<quint64> m_bookmarks;
	QStringList m_lastFiles;
};
