#include "log/LogReader.h"

#include "log/LogStorage.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QThread>
#include <QtEndian>

#include <algorithm>
#include <map>
#include <thread>

namespace Log {

namespace {

constexpr int kPageRows = 256;
constexpr qint64 kChunk = 4 * 1024 * 1024;

bool isAscii(const QString &s)
{
	for (QChar c : s) {
		if (c.unicode() > 0x7F) return false;
	}
	return true;
}

// Lower-case ASCII search without allocating.
bool containsLowerAscii(const QByteArray &hay, const QByteArray &needleLower)
{
	const int n = needleLower.size(), h = hay.size();
	if (n == 0) return true;
	const char first = needleLower.at(0);
	for (int i = 0; i + n <= h; ++i) {
		char c = hay.at(i);
		if (c >= 'A' && c <= 'Z') c = char(c + 32);
		if (c != first) continue;
		int j = 1;
		for (; j < n; ++j) {
			char d = hay.at(i + j);
			if (d >= 'A' && d <= 'Z') d = char(d + 32);
			if (d != needleLower.at(j)) break;
		}
		if (j == n) return true;
	}
	return false;
}

QString jsonText(const QJsonValue &v)
{
	if (v.isString()) return v.toString();
	if (v.isObject()) return QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact));
	if (v.isArray()) return QString::fromUtf8(QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact));
	return v.toVariant().toString();
}

qint64 rawTime(const QByteArray &line);

} // namespace

QByteArray rawField(const QByteArray &line, const char *key)
{
	// Our writer always writes "key":value with no spaces; values here are strings.
	QByteArray pattern;
	pattern.reserve(int(qstrlen(key)) + 4);
	pattern += '"';
	pattern += key;
	pattern += "\":\"";
	const int at = line.indexOf(pattern);
	if (at < 0) return QByteArray();
	const int start = at + pattern.size();
	int end = start;
	while (end < line.size() && line.at(end) != '"') {
		if (line.at(end) == '\\') ++end;
		++end;
	}
	return line.mid(start, end - start);
}

namespace {
qint64 rawTime(const QByteArray &line)
{
	const QByteArray t = rawField(line, "time");
	return parseIsoTime(t.constData(), int(t.size()));
}
} // namespace

// ---- LogFile ---------------------------------------------------------------------------------

bool LogFile::open(const QString &path, QString *error)
{
	m_path = path;
	m_offsets.clear();
	m_indexedTo = 0;
	m_inMemory = path.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive);
	if (m_inMemory) {
		m_data = LogStorage::readArchive(path, error);
		if (m_data.isNull()) return false;
		return indexFrom(0);
	}
	if (!QFileInfo::exists(path)) {
		if (error) *error = QStringLiteral("%1 does not exist").arg(path);
		return false;
	}
	if (!useStoredIndex()) return indexFrom(0);
	return indexFrom(m_indexedTo);
}

bool LogFile::useStoredIndex()
{
	// metadata/index/<kind>-<file>.idx next to the logs folder this file is in.
	QDir dir = QFileInfo(m_path).dir();
	for (int up = 0; up < 4 && !QFileInfo::exists(dir.filePath(QStringLiteral("metadata"))); ++up) dir.cdUp();
	const QString kind = m_path.contains(QLatin1String("/private")) ? QStringLiteral("private") : QStringLiteral("general");
	QFile idx(dir.filePath(QStringLiteral("metadata/index/") + kind + QLatin1Char('-') + QFileInfo(m_path).fileName() + QStringLiteral(".idx")));
	if (!idx.open(QIODevice::ReadOnly)) return false;
	const QByteArray data = idx.readAll();
	const qint64 fileSize = QFileInfo(m_path).size();
	const int n = int(data.size() / 8);
	if (n == 0) return false;
	std::vector<qint64> offsets(static_cast<size_t>(n));
	qint64 prev = -1;
	for (int i = 0; i < n; ++i) {
		const qint64 o = qint64(qFromLittleEndian<quint64>(reinterpret_cast<const uchar *>(data.constData()) + i * 8));
		if (o <= prev || o >= fileSize) return false; // doesn't belong to this file
		offsets[size_t(i)] = o;
		prev = o;
	}
	// The index must point at line starts.
	QFile f(m_path);
	if (!f.open(QIODevice::ReadOnly)) return false;
	for (int probe : { 0, n / 2, n - 1 }) {
		const qint64 o = offsets[size_t(probe)];
		if (o > 0) {
			f.seek(o - 1);
			if (f.read(1) != "\n") return false;
		}
		f.seek(o);
		if (f.read(1) != "{") return false;
	}
	// Up to the end of the last indexed line.
	f.seek(offsets.back());
	const QByteArray last = f.readLine();
	if (!last.endsWith('\n')) {
		offsets.pop_back();
		m_indexedTo = offsets.empty() ? 0 : offsets.back();
		if (!offsets.empty()) {
			f.seek(offsets.back());
			m_indexedTo = offsets.back() + f.readLine().size();
		}
	} else {
		m_indexedTo = offsets.back() + last.size();
	}
	m_offsets = std::move(offsets);
	return true;
}

bool LogFile::indexFrom(qint64 from)
{
	if (m_inMemory) {
		qint64 start = from;
		for (qint64 i = from; i < m_data.size(); ++i) {
			if (m_data.at(i) == '\n') {
				if (i > start) m_offsets.push_back(start);
				start = i + 1;
			}
		}
		m_indexedTo = start;
		return true;
	}
	QFile f(m_path);
	if (!f.open(QIODevice::ReadOnly)) return false;
	if (!f.seek(from)) return false;
	qint64 pos = from, lineStart = from;
	for (;;) {
		const QByteArray chunk = f.read(kChunk);
		if (chunk.isEmpty()) break;
		const char *p = chunk.constData();
		for (int i = 0; i < chunk.size(); ++i) {
			if (p[i] == '\n') {
				const qint64 end = pos + i;
				if (end > lineStart) m_offsets.push_back(lineStart);
				lineStart = end + 1;
			}
		}
		pos += chunk.size();
	}
	m_indexedTo = lineStart; // a line without its newline is still being written
	return true;
}

int LogFile::refresh()
{
	if (m_inMemory) return 0;
	const int before = count();
	const qint64 size = QFileInfo(m_path).size();
	if (size < m_indexedTo) { // replaced (repaired or rotated): start over
		m_offsets.clear();
		m_indexedTo = 0;
		indexFrom(0);
		return count() - before;
	}
	if (size > m_indexedTo) indexFrom(m_indexedTo);
	return count() - before;
}

QList<QByteArray> LogFile::rawRange(int first, int n) const
{
	QList<QByteArray> out;
	if (first < 0 || n <= 0 || first >= count()) return out;
	const int last = qMin(count(), first + n);
	const qint64 from = m_offsets[size_t(first)];
	const qint64 to = last < count() ? m_offsets[size_t(last)] : m_indexedTo;
	QByteArray block;
	if (m_inMemory) {
		block = m_data.mid(from, to - from);
	} else {
		QFile f(m_path);
		if (!f.open(QIODevice::ReadOnly) || !f.seek(from)) return out;
		block = f.read(to - from);
	}
	out.reserve(last - first);
	for (int r = first; r < last; ++r) {
		const qint64 s = m_offsets[size_t(r)] - from;
		const qint64 e = (r + 1 < last ? m_offsets[size_t(r + 1)] : to) - from;
		out << block.mid(s, e - s).trimmed();
	}
	return out;
}

QByteArray LogFile::raw(int row) const
{
	const QList<QByteArray> one = rawRange(row, 1);
	return one.isEmpty() ? QByteArray() : one.first();
}

// ---- LogSource -------------------------------------------------------------------------------

LogSource::LogSource()
{
	m_pages.setMaxCost(96); // pages of 256 events
}

bool LogSource::setFiles(const QStringList &files, QString *error)
{
	m_memory = false;
	m_events.clear();
	m_parts.clear();
	m_starts.clear();
	m_pages.clear();
	int start = 0;
	for (const QString &path : files) {
		auto part = std::make_unique<LogFile>();
		QString e;
		if (!part->open(path, &e)) {
			if (error) *error = e;
			continue;
		}
		m_starts.push_back(start);
		start += part->count();
		m_parts.push_back(std::move(part));
	}
	return !m_parts.empty() || files.isEmpty();
}

void LogSource::setEvents(const QList<Event> &events)
{
	m_memory = true;
	m_parts.clear();
	m_starts.clear();
	m_pages.clear();
	m_events = events;
	m_droppedFront = 0;
}

void LogSource::appendEvents(const QList<Event> &events, int keepAtMost)
{
	m_events += events;
	if (keepAtMost > 0 && m_events.size() > keepAtMost) {
		const int extra = int(m_events.size()) - keepAtMost;
		m_events.remove(0, extra);
		m_droppedFront += extra;
	}
}

void LogSource::removeFront(int count)
{
	count = qBound(0, count, int(m_events.size()));
	m_events.remove(0, count);
	m_droppedFront += count;
}

QStringList LogSource::files() const
{
	QStringList out;
	for (const auto &p : m_parts) out << p->path();
	return out;
}

int LogSource::count() const
{
	if (m_memory) return int(m_events.size());
	return m_parts.empty() ? 0 : m_starts.back() + m_parts.back()->count();
}

void LogSource::locate(int row, int *part, int *local) const
{
	const auto it = std::upper_bound(m_starts.begin(), m_starts.end(), row);
	const int p = int(it - m_starts.begin()) - 1;
	*part = p;
	*local = row - m_starts[size_t(p)];
}

const LogSource::Page *LogSource::page(int pageIndex) const
{
	if (Page *cached = m_pages.object(pageIndex)) return cached;
	auto *page = new Page;
	const int first = pageIndex * kPageRows, last = qMin(count(), first + kPageRows);
	page->events.reserve(last - first);
	int row = first;
	while (row < last) {
		int part, local;
		locate(row, &part, &local);
		const int take = qMin(last - row, m_parts[size_t(part)]->count() - local);
		for (const QByteArray &line : m_parts[size_t(part)]->rawRange(local, take)) {
			Event e;
			if (!Event::fromJson(QJsonDocument::fromJson(line).object(), &e)) {
				e.level = Level::Warning;
				e.category = QStringLiteral("Logging");
				e.message = QStringLiteral("(damaged line) ") + QString::fromUtf8(line.left(200));
			}
			page->events << std::move(e);
		}
		row += take;
	}
	m_pages.insert(pageIndex, page);
	return m_pages.object(pageIndex);
}

bool LogSource::event(int row, Event *out) const
{
	if (row < 0 || row >= count()) return false;
	if (m_memory) {
		*out = m_events.at(row);
		return true;
	}
	const Page *p = page(row / kPageRows);
	const int i = row % kPageRows;
	if (!p || i >= p->events.size()) return false;
	*out = p->events.at(i);
	return true;
}

QByteArray LogSource::raw(int row) const
{
	if (row < 0 || row >= count()) return QByteArray();
	if (m_memory) return m_events.at(row).toJsonLine().chopped(1);
	int part, local;
	locate(row, &part, &local);
	return m_parts[size_t(part)]->raw(local);
}

QList<QByteArray> LogSource::rawRange(int first, int n) const
{
	QList<QByteArray> out;
	const int last = qMin(count(), first + n);
	if (m_memory) {
		for (int r = qMax(0, first); r < last; ++r) out << m_events.at(r).toJsonLine().chopped(1);
		return out;
	}
	int row = qMax(0, first);
	while (row < last) {
		int part, local;
		locate(row, &part, &local);
		const int take = qMin(last - row, m_parts[size_t(part)]->count() - local);
		out += m_parts[size_t(part)]->rawRange(local, take);
		row += take;
	}
	return out;
}

int LogSource::refresh()
{
	if (m_memory || m_parts.empty()) return 0;
	const int lastPage = (count() - 1) / kPageRows;
	const int added = m_parts.back()->refresh();
	if (added) m_pages.remove(qMax(0, lastPage)); // the last page was short
	return added;
}

int LogSource::indexOfId(quint64 id) const
{
	int lo = 0, hi = count() - 1;
	while (lo <= hi) {
		const int mid = (lo + hi) / 2;
		Event e;
		if (!event(mid, &e)) return -1;
		if (e.id == id) return mid;
		if (e.id < id) {
			lo = mid + 1;
		} else {
			hi = mid - 1;
		}
	}
	return -1;
}

// ---- Query -----------------------------------------------------------------------------------

bool Query::isEmpty() const
{
	return levels == (1u << kLevelCount) - 1 && categories.isEmpty() && studios.isEmpty() && projects.isEmpty() && modules.isEmpty() && session.isEmpty()
		&& !fromMs && !toMs && text.isEmpty() && !bookmarkedOnly;
}

QString Query::compile()
{
	m_re = QRegularExpression();
	m_rawCheck = false;
	if (text.isEmpty()) return QString();
	if (regex) {
		m_re = QRegularExpression(text, caseSensitive ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption);
		if (!m_re.isValid()) return m_re.errorString();
		m_re.optimize();
		return QString();
	}
	// JSON keeps text as UTF-8 except quotes, backslashes and control characters.
	const bool plain = !text.contains(QLatin1Char('"')) && !text.contains(QLatin1Char('\\'));
	if (plain && isAscii(text)) {
		m_rawNeedle = text.toLatin1();
		if (!caseSensitive) m_rawNeedle = m_rawNeedle.toLower();
		m_rawCheck = true;
	}
	return QString();
}

bool Query::matchesRaw(const QByteArray &line) const
{
	if (levels != (1u << kLevelCount) - 1) {
		Level l;
		if (!levelFromName(QString::fromLatin1(rawField(line, "level")), &l) || !(levels & (1u << int(l)))) return false;
	}
	if (!categories.isEmpty() && !categories.contains(QString::fromUtf8(rawField(line, "category")))) return false;
	if (!studios.isEmpty() && !studios.contains(QString::fromUtf8(rawField(line, "studio")))) return false;
	if (!projects.isEmpty() && !projects.contains(QString::fromUtf8(rawField(line, "project")))) return false;
	if (!modules.isEmpty() && !modules.contains(QString::fromUtf8(rawField(line, "module")))) return false;
	if (!session.isEmpty() && QString::fromUtf8(rawField(line, "session")) != session) return false;
	if (fromMs || toMs) {
		const qint64 t = rawTime(line);
		if ((fromMs && t < fromMs) || (toMs && t > toMs)) return false;
	}
	if (bookmarkedOnly && !bookmarks.contains(QString::fromLatin1(rawField(line, "id")).toULongLong())) return false;
	if (m_rawCheck) {
		if (caseSensitive ? !line.contains(m_rawNeedle) : !containsLowerAscii(line, m_rawNeedle)) return false;
	}
	return true;
}

bool Query::textMatches(const QString &s) const
{
	if (text.isEmpty()) return true;
	if (regex) return m_re.isValid() && m_re.match(s).hasMatch();
	return s.contains(text, caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive);
}

QList<std::pair<int, int>> Query::highlights(const QString &s) const
{
	QList<std::pair<int, int>> out;
	if (text.isEmpty()) return out;
	if (regex) {
		if (!m_re.isValid()) return out;
		auto it = m_re.globalMatch(s);
		while (it.hasNext() && out.size() < 64) {
			const auto m = it.next();
			if (m.capturedLength() > 0) out.append({ int(m.capturedStart()), int(m.capturedLength()) });
		}
		return out;
	}
	const Qt::CaseSensitivity cs = caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
	for (qsizetype i = s.indexOf(text, 0, cs); i >= 0 && out.size() < 64; i = s.indexOf(text, i + text.size(), cs)) out.append({ int(i), int(text.size()) });
	return out;
}

bool Query::matches(const Event &e) const
{
	if (!(levels & (1u << int(e.level)))) return false;
	if (!categories.isEmpty() && !categories.contains(e.category)) return false;
	if (!studios.isEmpty() && !studios.contains(e.studio)) return false;
	if (!projects.isEmpty() && !projects.contains(e.project)) return false;
	if (!modules.isEmpty() && !modules.contains(e.module)) return false;
	if (!session.isEmpty() && e.session != session) return false;
	if ((fromMs && e.utcMs < fromMs) || (toMs && e.utcMs > toMs)) return false;
	if (bookmarkedOnly && !bookmarks.contains(e.id)) return false;
	if (text.isEmpty()) return true;
	if (textMatches(e.message) || textMatches(e.category) || textMatches(e.module) || textMatches(e.errorCode) || textMatches(e.function) || textMatches(e.file)) return true;
	if (!e.data.isEmpty() && textMatches(jsonText(e.data))) return true;
	for (const QString &frame : e.stack) {
		if (textMatches(frame)) return true;
	}
	return textMatches(QString::number(e.id));
}

std::vector<int> filter(const LogSource &source, const Query &query, const std::atomic<bool> *cancel, const std::function<void(int, int)> &progress)
{
	std::vector<int> rows;
	const int total = source.count();
	if (query.isEmpty()) {
		rows.resize(size_t(total));
		for (int i = 0; i < total; ++i) rows[size_t(i)] = i;
		return rows;
	}
	const bool needParse = !query.text.isEmpty();
	if (source.isMemory()) {
		for (int i = 0; i < total; ++i) {
			if (cancel && (i & 1023) == 0 && cancel->load()) break;
			Event e;
			if (source.event(i, &e) && query.matches(e)) rows.push_back(i);
		}
		if (progress) progress(total, total);
		return rows;
	}
	// Blocks of lines, spread over the processor's cores; results are joined in order.
	constexpr int kBlock = 8192;
	const int blocks = (total + kBlock - 1) / kBlock;
	std::vector<std::vector<int>> results(static_cast<size_t>(blocks));
	std::atomic<int> next { 0 }, done { 0 };
	const auto work = [&](bool reporter) {
		for (;;) {
			const int b = next++;
			if (b >= blocks || (cancel && cancel->load())) return;
			const int first = b * kBlock;
			const QList<QByteArray> lines = source.rawRange(first, kBlock);
			std::vector<int> &out = results[size_t(b)];
			for (int k = 0; k < lines.size(); ++k) {
				const QByteArray &line = lines.at(k);
				if (!query.matchesRaw(line)) continue;
				if (needParse) {
					Event e;
					if (!Event::fromJson(QJsonDocument::fromJson(line).object(), &e) || !query.matches(e)) continue;
				}
				out.push_back(first + k);
			}
			done += int(lines.size());
			if (reporter && progress) progress(done.load(), total);
		}
	};
	const int workers = blocks > 4 ? qBound(1, QThread::idealThreadCount(), 8) : 1;
	std::vector<std::thread> threads;
	for (int w = 1; w < workers; ++w) threads.emplace_back(work, false);
	work(true);
	for (auto &t : threads) t.join();
	for (const auto &r : results) rows.insert(rows.end(), r.begin(), r.end());
	if (progress) progress(total, total);
	return rows;
}

Statistics statistics(const LogSource &source, const std::vector<int> *rows, const std::atomic<bool> *cancel)
{
	Statistics s;
	std::map<qint64, int> minutes, errorMinutes;
	const int n = rows ? int(rows->size()) : source.count();
	// Rows come in increasing order: read the lines they fall in by blocks.
	constexpr int kBlock = 8192;
	int blockFirst = -1;
	QList<QByteArray> block;
	for (int k = 0; k < n; ++k) {
		if (cancel && (k & 1023) == 0 && cancel->load()) break;
		const int row = rows ? (*rows)[size_t(k)] : k;
		if (!source.isMemory() && (blockFirst < 0 || row >= blockFirst + block.size() || row < blockFirst)) {
			blockFirst = row;
			block = source.rawRange(row, kBlock);
		}
		Level level;
		QString category, module, studio;
		qint64 t = 0;
		if (source.isMemory()) {
			Event e;
			if (!source.event(row, &e)) continue;
			level = e.level;
			category = e.category;
			module = e.module;
			studio = e.studio;
			t = e.utcMs;
		} else {
			const QByteArray &line = block.at(row - blockFirst);
			if (!levelFromName(QString::fromLatin1(rawField(line, "level")), &level)) continue;
			category = QString::fromUtf8(rawField(line, "category"));
			module = QString::fromUtf8(rawField(line, "module"));
			studio = QString::fromUtf8(rawField(line, "studio"));
			t = rawTime(line);
		}
		++s.total;
		++s.byLevel[int(level)];
		++s.byCategory[category];
		if (!studio.isEmpty()) ++s.byStudio[studio];
		if (level >= Level::Warning) ++s.byModule[module.isEmpty() ? QStringLiteral("—") : module];
		const qint64 minute = t - t % 60000;
		++minutes[minute];
		if (level >= Level::Error) ++errorMinutes[minute];
		if (!s.firstMs || t < s.firstMs) s.firstMs = t;
		s.lastMs = qMax(s.lastMs, t);
	}
	for (const auto &m : minutes) s.perMinute.append({ m.first, m.second });
	for (const auto &m : errorMinutes) s.errorsPerMinute.append({ m.first, m.second });
	return s;
}

} // namespace Log
