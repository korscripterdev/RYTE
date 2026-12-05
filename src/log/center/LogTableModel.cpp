#include "log/center/LogTableModel.h"

#include "log/center/LogStyle.h"

#include <QCoreApplication>
#include <QFont>

#include <algorithm>

LogTableModel::LogTableModel(QObject *parent)
	: QAbstractTableModel(parent)
	, m_source(std::make_shared<Log::LogSource>())
{
}

void LogTableModel::setSource(std::shared_ptr<Log::LogSource> source)
{
	beginResetModel();
	m_source = std::move(source);
	m_rows.clear();
	m_all = true;
	m_count = m_source->count();
	endResetModel();
}

void LogTableModel::setRows(std::vector<int> rows, bool all)
{
	beginResetModel();
	m_rows = std::move(rows);
	m_all = all;
	m_count = m_source->count();
	endResetModel();
}

void LogTableModel::appendRows(const std::vector<int> &matching)
{
	if (m_all) {
		const int after = m_source->count();
		if (after > m_count) {
			beginInsertRows(QModelIndex(), m_count, after - 1);
			m_count = after;
			endInsertRows();
		}
		return;
	}
	if (matching.empty()) return;
	beginInsertRows(QModelIndex(), int(m_rows.size()), int(m_rows.size() + matching.size()) - 1);
	m_rows.insert(m_rows.end(), matching.begin(), matching.end());
	endInsertRows();
}

void LogTableModel::dropFront(int count)
{
	if (count <= 0) return;
	if (m_all) {
		count = qMin(count, m_count);
		if (count <= 0) return;
		beginRemoveRows(QModelIndex(), 0, count - 1);
		m_count -= count;
		endRemoveRows();
		return;
	}
	const auto keep = std::lower_bound(m_rows.begin(), m_rows.end(), count);
	const int removed = int(keep - m_rows.begin());
	if (removed > 0) {
		beginRemoveRows(QModelIndex(), 0, removed - 1);
		m_rows.erase(m_rows.begin(), keep);
		endRemoveRows();
	}
	for (int &r : m_rows) r -= count;
}

int LogTableModel::rowCount(const QModelIndex &parent) const
{
	if (parent.isValid()) return 0;
	return m_all ? m_count : int(m_rows.size());
}

int LogTableModel::columnCount(const QModelIndex &parent) const
{
	return parent.isValid() ? 0 : ColumnCount;
}

int LogTableModel::sourceRow(int row) const
{
	if (m_all) return row >= 0 && row < m_count ? row : -1;
	return row >= 0 && row < int(m_rows.size()) ? m_rows[size_t(row)] : -1;
}

int LogTableModel::rowOfSourceRow(int sourceRow) const
{
	if (m_all) return sourceRow >= 0 && sourceRow < m_count ? sourceRow : -1;
	const auto it = std::lower_bound(m_rows.begin(), m_rows.end(), sourceRow);
	return it != m_rows.end() && *it == sourceRow ? int(it - m_rows.begin()) : -1;
}

int LogTableModel::rowOfId(quint64 id) const
{
	const int src = m_source->indexOfId(id);
	return src < 0 ? -1 : rowOfSourceRow(src);
}

bool LogTableModel::eventAt(int row, Log::Event *out) const
{
	const int src = sourceRow(row);
	return src >= 0 && m_source->event(src, out);
}

QVariant LogTableModel::data(const QModelIndex &index, int role) const
{
	if (!index.isValid()) return QVariant();
	Log::Event e;
	if (!eventAt(index.row(), &e)) return QVariant();
	switch (role) {
	case Qt::DisplayRole:
		switch (index.column()) {
		case Time: return e.timeText(m_timeFormat);
		case Level: return QCoreApplication::translate("Log", Log::levelTitle(e.level));
		case Category: return e.category;
		case Module: return e.module;
		case Studio: return e.studio;
		case Message: {
			QString m = e.message.left(2000);
			m.replace(QLatin1Char('\n'), QStringLiteral(" ⏎ "));
			if (!e.errorCode.isEmpty()) m += QStringLiteral(" (") + e.errorCode + QLatin1Char(')');
			return m;
		}
		case Source: return e.file.isEmpty() ? QString() : e.file + QLatin1Char(':') + QString::number(e.line);
		}
		break;
	case Qt::ToolTipRole:
		if (index.column() == Message && e.message.size() > 120) return e.message.left(4000);
		break;
	case Qt::ForegroundRole:
		if (m_colorLevels && (index.column() == Level || e.level >= Log::Level::Error)) return LogStyle::levelColor(e.level);
		break;
	case Qt::FontRole:
		if (e.level >= Log::Level::Critical || m_bookmarks.contains(e.id)) {
			QFont f;
			f.setBold(true);
			return f;
		}
		break;
	case Qt::DecorationRole:
		if (index.column() == Time && m_bookmarks.contains(e.id)) return LogStyle::bookmarkIcon();
		break;
	case EventIdRole: return QVariant::fromValue(e.id);
	case LevelRole: return int(e.level);
	case BookmarkRole: return m_bookmarks.contains(e.id);
	}
	return QVariant();
}

QVariant LogTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
	if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return QVariant();
	switch (section) {
	case Time: return tr("Time");
	case Level: return tr("Severity");
	case Category: return tr("Category");
	case Module: return tr("Module");
	case Studio: return tr("Studio");
	case Message: return tr("Message");
	case Source: return tr("Source");
	}
	return QVariant();
}

void LogTableModel::setBookmarks(const QSet<quint64> &ids)
{
	m_bookmarks = ids;
	if (rowCount()) emit dataChanged(index(0, 0), index(rowCount() - 1, ColumnCount - 1), { Qt::FontRole, Qt::DecorationRole, BookmarkRole });
}

void LogTableModel::setTimestampFormat(const QString &format)
{
	m_timeFormat = format;
	if (rowCount()) emit dataChanged(index(0, Time), index(rowCount() - 1, Time));
}

void LogTableModel::setColorLevels(bool on)
{
	m_colorLevels = on;
	if (rowCount()) emit dataChanged(index(0, 0), index(rowCount() - 1, ColumnCount - 1), { Qt::ForegroundRole });
}
