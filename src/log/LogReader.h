#pragma once

#include "log/LogTypes.h"

#include <QByteArray>
#include <QCache>
#include <QHash>
#include <QList>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

// Reading logs for the Log Center, the commands and exports: random access to millions of events
// through a line index (built once, kept in metadata/index/ by the writer), pages of parsed events
// in a small cache, and filters that look at the raw line before parsing it. Qt Core only.
namespace Log {

// One .jsonl log: a file (read in pieces, never held open, so the writer can rotate it) or the
// copy inside a .zip archive (kept in memory).
class LogFile
{
public:
	bool open(const QString &path, QString *error);
	QString path() const { return m_path; }
	int count() const { return int(m_offsets.size()); }
	QByteArray raw(int row) const;
	QList<QByteArray> rawRange(int first, int count) const; // one read for many lines
	int refresh(); // the file grew: index the new lines; returns how many
	qint64 size() const { return m_indexedTo; }

private:
	bool indexFrom(qint64 from);
	bool useStoredIndex();
	QString m_path;
	QByteArray m_data; // archives
	bool m_inMemory = false;
	std::vector<qint64> m_offsets; // line starts
	qint64 m_indexedTo = 0;		   // end of the last complete line
};

// A log made of parts (a session's files in order), or events in memory (the live view).
class LogSource
{
public:
	LogSource();
	bool setFiles(const QStringList &jsonlOrZip, QString *error);
	void setEvents(const QList<Event> &events); // memory mode
	void appendEvents(const QList<Event> &events, int keepAtMost);
	void removeFront(int count); // memory mode
	bool isMemory() const { return m_memory; }
	QStringList files() const;
	int count() const;
	bool event(int row, Event *out) const;
	QByteArray raw(int row) const;
	QList<QByteArray> rawRange(int first, int count) const; // across parts, few reads
	int refresh(); // files grew (the current session); returns new rows
	int indexOfId(quint64 id) const; // -1 when not there; ids increase, so binary search
	int dropped() const { return m_droppedFront; } // memory mode: rows removed from the front

private:
	struct Page {
		QList<Event> events;
	};
	const Page *page(int pageIndex) const;
	void locate(int row, int *part, int *local) const;

	bool m_memory = false;
	std::vector<std::unique_ptr<LogFile>> m_parts;
	std::vector<int> m_starts; // first row of each part
	QList<Event> m_events;
	int m_droppedFront = 0;
	mutable QCache<int, Page> m_pages;
};

// Which events to show. Level, category, studio, project, module and time are checked on the raw
// line without parsing it.
struct Query {
	quint32 levels = (1u << kLevelCount) - 1; // bit per Level
	QSet<QString> categories;				  // empty: all
	QSet<QString> studios;
	QSet<QString> projects;
	QSet<QString> modules;
	QString session; // empty: all (exports of several sessions)
	qint64 fromMs = 0, toMs = 0; // 0: open
	QString text;
	bool regex = false;
	bool caseSensitive = false;
	bool bookmarkedOnly = false;
	QSet<quint64> bookmarks;

	bool isEmpty() const;
	QString compile(); // returns an error message for a bad regular expression
	bool matchesRaw(const QByteArray &line) const; // fields that can be read without parsing
	bool matches(const Event &e) const;			   // everything (after matchesRaw)
	bool textMatches(const QString &s) const;
	QList<std::pair<int, int>> highlights(const QString &s) const; // [start, length] of each match

private:
	QRegularExpression m_re;
	QByteArray m_rawNeedle; // lower-case ASCII needle for a quick look at the raw line
	bool m_rawCheck = false;
};

// Rows of `source` that match. Runs on any thread; stops early when `cancel` is set.
std::vector<int> filter(const LogSource &source, const Query &query, const std::atomic<bool> *cancel,
	const std::function<void(int done, int total)> &progress = {});

struct Statistics {
	int total = 0;
	int byLevel[kLevelCount] = {};
	QHash<QString, int> byCategory;
	QHash<QString, int> byModule; // warnings and worse
	QHash<QString, int> byStudio;
	QList<std::pair<qint64, int>> perMinute; // minute start (ms), events
	QList<std::pair<qint64, int>> errorsPerMinute;
	qint64 firstMs = 0, lastMs = 0;
};
Statistics statistics(const LogSource &source, const std::vector<int> *rows, const std::atomic<bool> *cancel);

// Reads one field of a JSON Lines event without parsing the rest ("level", "category" …).
QByteArray rawField(const QByteArray &line, const char *key);

} // namespace Log
