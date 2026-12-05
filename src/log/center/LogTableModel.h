#pragma once

#include "log/LogReader.h"

#include <QAbstractTableModel>
#include <QSet>

#include <memory>
#include <vector>

// The Log Center's list: rows of a LogSource (all, or those a filter kept). Events are read when a
// row is drawn, so millions of rows cost only their row numbers.
class LogTableModel : public QAbstractTableModel
{
	Q_OBJECT

public:
	enum Column { Time, Level, Category, Module, Studio, Message, Source, ColumnCount };
	enum Role { EventIdRole = Qt::UserRole + 1, LevelRole, BookmarkRole };

	explicit LogTableModel(QObject *parent = nullptr);

	// Takes the source; `rows` empty with `all` true shows every row.
	void setSource(std::shared_ptr<Log::LogSource> source);
	std::shared_ptr<Log::LogSource> source() const { return m_source; }
	void setRows(std::vector<int> rows, bool all);
	bool showsAll() const { return m_all; }
	const std::vector<int> &rows() const { return m_rows; }
	// New rows at the end of the source (live view or a growing file); `matching` are those to show.
	void appendRows(const std::vector<int> &matching);
	// The source dropped `count` rows from its front (the live view keeps a limited number).
	void dropFront(int count);

	int rowCount(const QModelIndex &parent = QModelIndex()) const override;
	int columnCount(const QModelIndex &parent = QModelIndex()) const override;
	QVariant data(const QModelIndex &index, int role) const override;
	QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

	bool eventAt(int row, Log::Event *out) const; // a model row
	int sourceRow(int row) const;
	int rowOfSourceRow(int sourceRow) const; // -1 when filtered out
	int rowOfId(quint64 id) const;

	void setBookmarks(const QSet<quint64> &ids);
	QString timestampFormat() const { return m_timeFormat; }
	void setTimestampFormat(const QString &format);
	void setColorLevels(bool on);

private:
	std::shared_ptr<Log::LogSource> m_source;
	std::vector<int> m_rows;
	bool m_all = true;
	int m_count = 0; // rows shown when all are (the source can grow before the view is told)
	QSet<quint64> m_bookmarks;
	QString m_timeFormat = QStringLiteral("local");
	bool m_colorLevels = true;
};
