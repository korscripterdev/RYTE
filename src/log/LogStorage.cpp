#include "log/LogStorage.h"

#include "core/Secrets.h"
#include "core/Zip.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <QSet>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTimeZone>
#include <QtEndian>

#include <algorithm>
#include <limits>
#include <string>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <aclapi.h>
#endif

namespace Log {

namespace {

constexpr int kMaxOpenSplitFiles = 24;
constexpr qint64 kMaintenanceMs = 10 * 60 * 1000;
constexpr qint64 kDiskCheckMs = 10 * 1000;
const char *const kKinds[2] = { "private", "general" };
const QString kKeyName = QStringLiteral("RYTE log archive key");

qint64 nowMs()
{
	return QDateTime::currentMSecsSinceEpoch();
}

QString kindDir(const QString &root, bool privateLog)
{
	return root + QStringLiteral("/full/") + QLatin1String(privateLog ? "private" : "general");
}

QString indexPath(const QString &root, const QString &jsonl)
{
	const QFileInfo fi(jsonl);
	const QString kind = fi.absolutePath().contains(QLatin1String("/private")) ? QStringLiteral("private") : QStringLiteral("general");
	return root + QStringLiteral("/metadata/index/") + kind + QLatin1Char('-') + fi.fileName() + QStringLiteral(".idx");
}

QString safeName(QString s)
{
	static const QRegularExpression bad(QStringLiteral("[^A-Za-z0-9._-]"));
	s.replace(bad, QStringLiteral("_"));
	return s.left(80);
}

QString dateOf(const Event &e)
{
	return isoTime(e.utcMs, e.utcOffsetSeconds, false, 'T', false).left(10);
}

// Readable and writable by this account only.
void restrict(const QString &path)
{
	QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
#if defined(Q_OS_WIN)
	// On Windows the permission bits above only set "read-only": replace the inherited access list
	// with one entry for the current user.
	HANDLE token = nullptr;
	if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return;
	DWORD size = 0;
	GetTokenInformation(token, TokenUser, nullptr, 0, &size);
	QByteArray buffer(int(size), 0);
	if (size && GetTokenInformation(token, TokenUser, buffer.data(), size, &size)) {
		const auto *user = reinterpret_cast<const TOKEN_USER *>(buffer.constData());
		EXPLICIT_ACCESSW access = {};
		access.grfAccessPermissions = GENERIC_ALL;
		access.grfAccessMode = SET_ACCESS;
		access.grfInheritance = NO_INHERITANCE;
		access.Trustee.TrusteeForm = TRUSTEE_IS_SID;
		access.Trustee.TrusteeType = TRUSTEE_IS_USER;
		access.Trustee.ptstrName = reinterpret_cast<LPWSTR>(user->User.Sid);
		PACL acl = nullptr;
		if (SetEntriesInAclW(1, &access, nullptr, &acl) == ERROR_SUCCESS) {
			std::wstring native = QDir::toNativeSeparators(path).toStdWString();
			SetNamedSecurityInfoW(native.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, nullptr, nullptr, acl, nullptr);
			LocalFree(acl);
		}
	}
	CloseHandle(token);
#endif
}

// A file that ended in the middle of a line (the process stopped mid-write) loses that line.
void trimPartialLine(const QString &path)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadWrite)) return;
	const qint64 size = f.size();
	if (size == 0) return;
	const qint64 tail = qMin<qint64>(size, 1 << 20);
	f.seek(size - tail);
	const QByteArray chunk = f.read(tail);
	if (chunk.endsWith('\n')) return;
	const int nl = chunk.lastIndexOf('\n');
	f.resize(nl < 0 ? size - tail : size - tail + nl + 1);
}

QString uniquePath(const QString &path)
{
	if (!QFileInfo::exists(path)) return path;
	const QFileInfo fi(path);
	for (int n = 2;; ++n) {
		const QString candidate = fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral("-") + QString::number(n) + QLatin1Char('.') + fi.suffix();
		if (!QFileInfo::exists(candidate)) return candidate;
	}
}

// The session a file belongs to: "<yyyyMMdd-HHmmss-xxxx>" from "<id>", "<id>-p3", "<id>-p3-2" or "<id>-2".
QString sessionOf(const QString &baseName)
{
	static const QRegularExpression id(QStringLiteral("^\\d{8}-\\d{6}-[0-9a-f]{4}"));
	const QRegularExpressionMatch m = id.match(baseName);
	if (m.hasMatch()) return m.captured(0);
	static const QRegularExpression part(QStringLiteral("-p\\d+(-\\d+)?$"));
	QString s = baseName;
	s.remove(part);
	return s;
}

// Writing order of a session's parts: <id>, <id>-p1, -p2 … -p10, then latest.
int partNumber(const QString &file)
{
	const QString base = QFileInfo(file).completeBaseName();
	if (base == QLatin1String("latest")) return std::numeric_limits<int>::max();
	static const QRegularExpression part(QStringLiteral("-p(\\d+)(?:-\\d+)?$"));
	const auto m = part.match(base);
	return m.hasMatch() ? m.captured(1).toInt() : 0;
}

QJsonObject readJson(const QString &path)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

void writeJson(const QString &path, const QJsonObject &o)
{
	QSaveFile f(path);
	if (f.open(QIODevice::WriteOnly)) {
		f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
		f.commit();
	}
}

} // namespace

struct LogStorage::Out {
	QFile file;
	std::unique_ptr<QFile> index;
	qint64 lastUse = 0;
	bool split = false;
	bool privateFile = false;
};

LogStorage::LogStorage() = default;

LogStorage::~LogStorage()
{
	closeAll();
}

QString LogStorage::defaultRoot()
{
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/logs");
}

QString LogStorage::sub(const QString &root, const QString &relative)
{
	return QDir::cleanPath(root + QLatin1Char('/') + relative);
}

void LogStorage::internalError(const QString &root, const QString &message)
{
	// Never through the logging engine itself: a failing disk must not loop.
	QDir().mkpath(root + QStringLiteral("/metadata"));
	QFile f(root + QStringLiteral("/metadata/logging-errors.txt"));
	if (f.size() > 1024 * 1024) f.remove();
	if (f.open(QIODevice::Append | QIODevice::Text)) {
		f.write((QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs) + QStringLiteral("  ") + message + QLatin1Char('\n')).toUtf8());
	}
}

bool LogStorage::open(const QString &session, const Options &options, QStringList *unclean, QString *error)
{
	m_options = options;
	m_session = session;
	m_root = QDir::cleanPath(options.root.isEmpty() ? defaultRoot() : options.root);
	m_stats.root = m_root;
	for (const char *dir : { "full/private/sessions", "full/private/archives", "full/general/sessions", "full/general/archives", "categories", "projects",
			 "workspaces", "crashes", "diagnostics", "performance", "recovery", "exports", "metadata/index", "metadata/running", "metadata/quarantine" }) {
		if (!QDir().mkpath(sub(m_root, QString::fromLatin1(dir)))) {
			if (error) *error = QStringLiteral("Cannot create %1").arg(sub(m_root, QString::fromLatin1(dir)));
			return false;
		}
	}
	// Sessions whose RYTE is gone without closing them.
	QDir running(sub(m_root, QStringLiteral("metadata/running")));
	QJsonArray uncleanList = readJson(sub(m_root, QStringLiteral("metadata/unclean.json"))).value(QStringLiteral("sessions")).toArray();
	for (const QString &lock : running.entryList({ QStringLiteral("*.lock") }, QDir::Files)) {
		const QString id = lock.chopped(5);
		if (id == session) continue;
		QLockFile other(running.filePath(lock));
		other.setStaleLockTime(0);
		if (other.tryLock(0)) {
			other.unlock();
			QFile::remove(running.filePath(lock));
			QFile::remove(running.filePath(id + QStringLiteral(".json")));
			if (unclean) *unclean << id;
			uncleanList.append(id);
		}
	}
	while (uncleanList.size() > 200) uncleanList.removeFirst();
	writeJson(sub(m_root, QStringLiteral("metadata/unclean.json")), QJsonObject { { "sessions", uncleanList } });
	// This session's own running marker.
	m_lock.reset(new QLockFile(running.filePath(session + QStringLiteral(".lock"))));
	m_lock->setStaleLockTime(0);
	m_lock->tryLock(0);
	writeJson(running.filePath(session + QStringLiteral(".json")),
		QJsonObject { { "session", session }, { "pid", QCoreApplication::applicationPid() }, { "started", QDateTime::currentDateTimeUtc().toString(Qt::ISODate) } });
	// latest.* belong to one RYTE at a time; another window's RYTE writes its session file directly.
	m_latestLock.reset(new QLockFile(sub(m_root, QStringLiteral("metadata/latest.lock"))));
	m_latestLock->setStaleLockTime(0);
	m_ownsLatest = m_latestLock->tryLock(0);
	if (m_ownsLatest) {
		const QString previous = readJson(sub(m_root, QStringLiteral("metadata/latest.json"))).value(QStringLiteral("session")).toString();
		if (!previous.isEmpty() && previous != session) moveLatestAway(previous);
		writeJson(sub(m_root, QStringLiteral("metadata/latest.json")), QJsonObject { { "session", session }, { "part", 0 } });
	}
	m_part = 0;
	m_day = QDate::currentDate();
	return openCurrent(error);
}

void LogStorage::moveLatestAway(const QString &previous)
{
	for (const char *kind : kKinds) {
		const QString dir = m_root + QStringLiteral("/full/") + QLatin1String(kind);
		for (const char *ext : { "jsonl", "log" }) {
			const QString latest = dir + QStringLiteral("/latest.") + QLatin1String(ext);
			if (!QFileInfo::exists(latest)) continue;
			if (QLatin1String(ext) == QLatin1String("jsonl")) trimPartialLine(latest);
			const QString target = uniquePath(dir + QStringLiteral("/sessions/") + previous + QLatin1Char('.') + QLatin1String(ext));
			if (QFile::rename(latest, target) && QLatin1String(ext) == QLatin1String("jsonl")) {
				QFile::rename(indexPath(m_root, latest), indexPath(m_root, target));
			}
		}
	}
}

QString LogStorage::currentPath(bool privateLog, bool json) const
{
	const QString dir = kindDir(m_root, privateLog);
	const QString ext = QLatin1String(json ? "jsonl" : "log");
	return m_ownsLatest ? dir + QStringLiteral("/latest.") + ext : dir + QStringLiteral("/sessions/") + m_session + QLatin1Char('.') + ext;
}

QString LogStorage::currentFile(bool privateLog, bool json) const
{
	return currentPath(privateLog, json);
}

bool LogStorage::openCurrent(QString *error)
{
	for (bool priv : { true, false }) {
		if (priv ? !m_options.privateLog : !m_options.generalLog) continue;
		for (bool json : { true, false }) {
			if (json ? !m_options.json : !m_options.text) continue;
			if (!out(currentPath(priv, json), false)) {
				if (error) *error = QStringLiteral("Cannot write %1").arg(currentPath(priv, json));
				return false;
			}
		}
	}
	return true;
}

LogStorage::Out *LogStorage::out(const QString &path, bool split)
{
	auto it = m_outs.find(path);
	if (it != m_outs.end()) {
		it.value()->lastUse = nowMs();
		if (split) {
			m_splitOrder.removeOne(path);
			m_splitOrder << path;
		}
		return it.value();
	}
	if (split && m_splitOrder.size() >= kMaxOpenSplitFiles) {
		const QString old = m_splitOrder.takeFirst();
		delete m_outs.take(old);
	}
	QDir().mkpath(QFileInfo(path).absolutePath());
	auto *o = new Out;
	o->split = split;
	o->privateFile = path.contains(QLatin1String("/full/private/"));
	o->file.setFileName(path);
	const bool existed = o->file.exists();
	if (!o->file.open(QIODevice::Append)) {
		delete o;
		return nullptr;
	}
	if (o->privateFile && !existed) restrict(path);
	if (path.endsWith(QLatin1String(".jsonl")) && !split) {
		const QString idx = indexPath(m_root, path);
		QDir().mkpath(QFileInfo(idx).absolutePath());
		// An index that doesn't match its file is rebuilt by the reader; start a fresh one for a new file.
		if (!existed) QFile::remove(idx);
		o->index.reset(new QFile(idx));
		if (!o->index->open(QIODevice::Append)) o->index.reset();
	}
	o->lastUse = nowMs();
	m_outs.insert(path, o);
	if (split) m_splitOrder << path;
	return o;
}

void LogStorage::closeAll()
{
	for (Out *o : std::as_const(m_outs)) {
		o->file.flush();
		if (o->index) o->index->flush();
		delete o;
	}
	m_outs.clear();
	m_splitOrder.clear();
}

void LogStorage::fail(const QString &what)
{
	++m_stats.writeErrors;
	if (m_errorsLogged < 20) {
		++m_errorsLogged;
		internalError(m_root, what);
	}
	if (m_stats.fallback) return;
	// Keep going in the temporary folder rather than losing everything.
	const QString fallback = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QStringLiteral("/RYTE-logs-fallback");
	if (QDir::cleanPath(fallback) == m_root) return;
	closeAll();
	m_stats.fallback = true;
	m_root = fallback;
	m_stats.root = fallback;
	m_ownsLatest = false;
	QDir().mkpath(fallback + QStringLiteral("/full/private/sessions"));
	QDir().mkpath(fallback + QStringLiteral("/full/general/sessions"));
	internalError(fallback, QStringLiteral("Writing in the fallback folder after: ") + what);
	openCurrent(nullptr);
}

void LogStorage::writeLine(Out *o, const QByteArray &line, bool index)
{
	if (index && o->index) {
		uchar buf[8];
		qToLittleEndian<quint64>(quint64(o->file.pos()), buf);
		o->index->write(reinterpret_cast<const char *>(buf), 8);
	}
	if (o->file.write(line) != line.size()) {
		fail(QStringLiteral("Write failed: %1 (%2)").arg(o->file.fileName(), o->file.errorString()));
		return;
	}
	m_stats.bytesWritten += line.size();
}

bool LogStorage::checkDisk()
{
	const qint64 now = nowMs();
	if (now - m_lastDiskCheck < kDiskCheckMs) return !m_stats.stopped;
	m_lastDiskCheck = now;
	QStorageInfo storage(m_root);
	storage.refresh();
	const qint64 available = storage.isValid() ? storage.bytesAvailable() : -1;
	const bool wasStopped = m_stats.stopped;
	m_stats.lowDisk = available >= 0 && available < m_options.lowDiskBytes;
	m_stats.stopped = available >= 0 && available < m_options.stopDiskBytes;
	if (m_stats.stopped && !wasStopped) internalError(m_root, QStringLiteral("Disk almost full (%1 bytes free): log files paused").arg(available));
	if (!m_stats.stopped && wasStopped) internalError(m_root, QStringLiteral("Disk space is back: log files resumed"));
	return !m_stats.stopped;
}

LogStorage::Out *LogStorage::outOrFallback(bool privateLog, bool json)
{
	if (Out *o = out(currentPath(privateLog, json), false)) return o;
	fail(QStringLiteral("Cannot open %1").arg(currentPath(privateLog, json)));
	return out(currentPath(privateLog, json), false); // in the fallback folder now
}

void LogStorage::write(const QList<Event> &privateEvents, const QList<Event> &generalEvents)
{
	if (!checkDisk()) return;
	const bool full = !m_stats.lowDisk;
	QList<QByteArray> generalText;
	for (bool priv : { true, false }) {
		if (priv ? !m_options.privateLog : !m_options.generalLog) continue;
		const QList<Event> &events = priv ? privateEvents : generalEvents;
		if (m_options.json) {
			if (Out *o = outOrFallback(priv, true)) {
				QByteArray chunk, index;
				chunk.reserve(events.size() * 400);
				index.reserve(events.size() * 8);
				const qint64 base = o->file.pos();
				for (const Event &e : events) {
					uchar buf[8];
					qToLittleEndian<quint64>(quint64(base + chunk.size()), buf);
					index.append(reinterpret_cast<const char *>(buf), 8);
					chunk += e.toJsonLine();
				}
				if (o->index) o->index->write(index);
				writeLine(o, chunk, false);
			}
		}
		if (m_options.text && full) {
			if (Out *o = outOrFallback(priv, false)) {
				QByteArray chunk;
				for (const Event &e : events) {
					QByteArray line = e.toText(m_options.timestampFormat).toUtf8();
					line += '\n';
					chunk += line;
					if (!priv) generalText << line;
				}
				writeLine(o, chunk, false);
			}
		}
	}
	if (full && m_options.generalLog) writeSplits(generalEvents, generalText);
	m_stats.eventsWritten += qMax(privateEvents.size(), generalEvents.size());
}

void LogStorage::writeSplits(const QList<Event> &events, const QList<QByteArray> &texts)
{
	// Grouped by file, so each file is looked up and written once per batch.
	QHash<QString, QByteArray> buckets;
	QHash<QString, QString> names; // category or project → file-safe name
	const auto safe = [&](const QString &s) -> const QString & {
		auto it = names.find(s);
		if (it == names.end()) it = names.insert(s, safeName(s));
		return it.value();
	};
	static const QSet<QString> perf { QStringLiteral("Performance"), QStringLiteral("Memory"), QStringLiteral("CPU"), QStringLiteral("GPU") };
	qint64 dayStart = 0, dayEnd = 0;
	QString date;
	for (int i = 0; i < events.size(); ++i) {
		const Event &g = events.at(i);
		const qint64 local = g.utcMs + qint64(g.utcOffsetSeconds) * 1000;
		if (local < dayStart || local >= dayEnd) {
			date = dateOf(g);
			dayStart = local - (local % 86400000);
			dayEnd = dayStart + 86400000;
		}
		const QByteArray text = i < texts.size() ? texts.at(i) : g.toText(m_options.timestampFormat).toUtf8() + '\n';
		if (m_options.categoryFiles) buckets[QStringLiteral("categories/") + safe(g.category) + QLatin1Char('/') + date + QStringLiteral(".log")] += text;
		if (m_options.projectFiles) {
			if (!g.project.isEmpty()) buckets[QStringLiteral("projects/") + safe(g.project) + QLatin1Char('/') + date + QStringLiteral(".log")] += text;
			if (!g.workspace.isEmpty()) buckets[QStringLiteral("workspaces/") + safe(g.workspace) + QLatin1Char('/') + date + QStringLiteral(".log")] += text;
		}
		if (perf.contains(g.category)) buckets[QStringLiteral("performance/") + date + QStringLiteral(".jsonl")] += g.toJsonLine();
		if (g.category == QLatin1String("Recovery") || g.category == QLatin1String("Crash")) buckets[QStringLiteral("recovery/") + date + QStringLiteral(".log")] += text;
	}
	for (auto it = buckets.cbegin(); it != buckets.cend(); ++it) {
		if (Out *o = out(m_root + QLatin1Char('/') + it.key(), true)) writeLine(o, it.value(), false);
	}
}
void LogStorage::flush()
{
	const qint64 now = nowMs();
	QList<QString> idle;
	for (auto it = m_outs.begin(); it != m_outs.end(); ++it) {
		Out *o = it.value();
		if (!o->file.flush()) fail(QStringLiteral("Flush failed: %1").arg(o->file.fileName()));
		if (o->index) o->index->flush();
		if (o->split && now - o->lastUse > 60000) idle << it.key();
	}
	for (const QString &path : idle) {
		delete m_outs.take(path);
		m_splitOrder.removeOne(path);
	}
}

void LogStorage::recordChecksum(const QString &path)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) return;
	QCryptographicHash hash(QCryptographicHash::Sha256);
	hash.addData(&f);
	const QString file = sub(m_root, QStringLiteral("metadata/checksums.json"));
	QJsonObject sums = readJson(file);
	sums.insert(QDir(m_root).relativeFilePath(path), QString::fromLatin1(hash.result().toHex()));
	// Forget files that are gone.
	for (const QString &k : sums.keys()) {
		if (!QFileInfo::exists(sub(m_root, k))) sums.remove(k);
	}
	writeJson(file, sums);
}

bool LogStorage::rotate(QString *error)
{
	const QList<QString> current { currentPath(true, true), currentPath(true, false), currentPath(false, true), currentPath(false, false) };
	for (const QString &p : current) {
		if (Out *o = m_outs.take(p)) {
			o->file.flush();
			delete o;
		}
	}
	++m_part;
	for (const QString &p : current) {
		if (!QFileInfo::exists(p) || QFileInfo(p).size() == 0) continue;
		const QFileInfo fi(p);
		const QString target = uniquePath(fi.absolutePath() + (m_ownsLatest ? QStringLiteral("/sessions/") : QStringLiteral("/")) + m_session + QStringLiteral("-p")
			+ QString::number(m_part) + QLatin1Char('.') + fi.suffix());
		if (!QFile::rename(p, target)) {
			if (error) *error = QStringLiteral("Cannot rename %1").arg(p);
			continue;
		}
		if (fi.suffix() == QLatin1String("jsonl")) QFile::rename(indexPath(m_root, p), indexPath(m_root, target));
		recordChecksum(target);
	}
	if (m_ownsLatest) writeJson(sub(m_root, QStringLiteral("metadata/latest.json")), QJsonObject { { "session", m_session }, { "part", m_part } });
	++m_stats.rotations;
	m_day = QDate::currentDate();
	const bool ok = openCurrent(error);
	if (m_options.compress) compressOld(nullptr);
	return ok;
}

void LogStorage::maintenance(bool force)
{
	if (QDate::currentDate() != m_day) {
		rotate(nullptr);
	} else {
		for (bool priv : { true, false }) {
			const QString p = currentPath(priv, true);
			if (m_outs.contains(p) && m_outs.value(p)->file.size() > m_options.maxFileBytes) {
				rotate(nullptr);
				break;
			}
		}
	}
	const qint64 now = nowMs();
	if (!force && now - m_lastMaintenance < kMaintenanceMs) return;
	m_lastMaintenance = now;
	if (m_options.compress) compressOld(nullptr);
	if (m_options.autoClean) clean(false, nullptr);
}

QByteArray LogStorage::archiveKey(bool create)
{
	// Tests (and people who manage their own keys) can give the key in the environment.
	const QByteArray env = qgetenv("RYTE_LOG_ARCHIVE_KEY");
	if (!env.isEmpty()) return env;
	QString key = Secrets::get(kKeyName);
	if (key.isEmpty() && create) {
		QByteArray bytes(32, 0);
		for (int i = 0; i < 32; i += 4) {
			const quint32 r = QRandomGenerator::system()->generate();
			memcpy(bytes.data() + i, &r, 4);
		}
		key = QString::fromLatin1(bytes.toHex());
		if (!Secrets::set(kKeyName, key)) return QByteArray();
	}
	return key.toLatin1();
}

int LogStorage::compressOld(QString *error)
{
	int count = 0;
	for (bool priv : { true, false }) {
		const QString dir = kindDir(m_root, priv);
		QDir sessions(dir + QStringLiteral("/sessions"));
		// One archive per finished session with all its parts; this session's stay readable as they are.
		QHash<QString, QStringList> groups; // session → files
		for (const QFileInfo &fi : sessions.entryInfoList({ QStringLiteral("*.jsonl"), QStringLiteral("*.log") }, QDir::Files)) {
			const QString session = sessionOf(fi.completeBaseName());
			if (session == m_session) continue;
			groups[session] << fi.absoluteFilePath();
		}
		QByteArray key;
		if (priv && m_options.encryptPrivateArchives && !groups.isEmpty()) key = archiveKey(true);
		for (auto it = groups.begin(); it != groups.end(); ++it) {
			Zip::Writer zip;
			if (!key.isEmpty()) zip.setPassword(key, Zip::Encryption::Aes256);
			for (const QString &file : it.value()) {
				QFile f(file);
				if (!f.open(QIODevice::ReadOnly)) continue;
				zip.add(QFileInfo(file).fileName(), f.readAll());
			}
			const QString target = uniquePath(dir + QStringLiteral("/archives/") + it.key() + QStringLiteral(".zip"));
			QString e;
			if (!zip.save(target, &e)) {
				if (error) *error = e;
				continue;
			}
			// Remove the originals only when the archive reads back.
			Zip::Archive check;
			bool good = check.open(target, &e);
			for (const QString &file : it.value()) good = good && !check.read(QFileInfo(file).fileName(), &e, 512LL * 1024 * 1024, key).isNull();
			if (!good) {
				QFile::remove(target);
				if (error) *error = e;
				continue;
			}
			if (priv) restrict(target);
			recordChecksum(target);
			for (const QString &file : it.value()) {
				QFile::remove(file);
				QFile::remove(indexPath(m_root, file));
			}
			++count;
		}
	}
	m_stats.compressed += count;
	return count;
}

qint64 LogStorage::folderSize(const QString &path)
{
	qint64 total = 0;
	QDirIterator it(path, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		it.next();
		total += it.fileInfo().size();
	}
	return total;
}

int LogStorage::clean(bool all, QString *error)
{
	Q_UNUSED(error);
	const QDateTime cutoff = QDateTime::currentDateTime().addDays(-qMax(1, m_options.retentionDays));
	QSet<QString> keep;
	for (bool priv : { true, false }) {
		for (bool json : { true, false }) keep.insert(QFileInfo(currentPath(priv, json)).absoluteFilePath());
	}
	QList<QFileInfo> candidates;
	for (const char *dir : { "full/private/sessions", "full/private/archives", "full/general/sessions", "full/general/archives", "categories", "projects",
			 "workspaces", "performance", "recovery", "crashes", "diagnostics", "metadata/quarantine" }) {
		QDirIterator it(sub(m_root, QString::fromLatin1(dir)), QDir::Files, QDirIterator::Subdirectories);
		while (it.hasNext()) {
			it.next();
			const QFileInfo fi = it.fileInfo();
			if (keep.contains(fi.absoluteFilePath()) || fi.completeBaseName() == m_session) continue;
			// Split files of today are still being written.
			if (fi.completeBaseName() == QDate::currentDate().toString(Qt::ISODate)) continue;
			candidates << fi;
		}
	}
	int removed = 0;
	const auto removeFile = [&](const QFileInfo &fi) {
		if (m_outs.contains(fi.absoluteFilePath())) delete m_outs.take(fi.absoluteFilePath());
		if (QFile::remove(fi.absoluteFilePath())) {
			QFile::remove(indexPath(m_root, fi.absoluteFilePath()));
			++removed;
		}
	};
	QList<QFileInfo> rest;
	for (const QFileInfo &fi : candidates) {
		const bool sessionFile = fi.absoluteFilePath().contains(QLatin1String("/full/"));
		if ((all && sessionFile) || fi.lastModified() < cutoff) {
			removeFile(fi);
		} else {
			rest << fi;
		}
	}
	// Over the size limit: the oldest go first.
	qint64 total = folderSize(m_root);
	if (total > m_options.maxTotalBytes) {
		std::sort(rest.begin(), rest.end(), [](const QFileInfo &a, const QFileInfo &b) { return a.lastModified() < b.lastModified(); });
		for (const QFileInfo &fi : rest) {
			if (total <= m_options.maxTotalBytes) break;
			total -= fi.size();
			removeFile(fi);
		}
	}
	// Empty folders under the split directories.
	for (const char *dir : { "categories", "projects", "workspaces" }) {
		QDir d(sub(m_root, QString::fromLatin1(dir)));
		for (const QString &child : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) d.rmdir(child);
	}
	m_stats.cleaned += removed;
	return removed;
}

void LogStorage::close(bool cleanExit)
{
	flush();
	QStringList files;
	for (Out *o : std::as_const(m_outs)) {
		if (!o->split) files << o->file.fileName();
	}
	closeAll();
	for (const QString &f : files) recordChecksum(f);
	if (cleanExit) {
		QDir running(sub(m_root, QStringLiteral("metadata/running")));
		QFile::remove(running.filePath(m_session + QStringLiteral(".json")));
		if (m_lock) {
			m_lock->unlock();
			m_lock.reset();
		}
	}
}

void LogStorage::markSessionCrashed(const QString &session)
{
	const QString file = sub(m_root, QStringLiteral("metadata/unclean.json"));
	QJsonArray list = readJson(file).value(QStringLiteral("sessions")).toArray();
	if (!list.contains(session)) list.append(session);
	writeJson(file, QJsonObject { { "sessions", list } });
}

void LogStorage::setOptions(const Options &options)
{
	const QString root = QDir::cleanPath(options.root.isEmpty() ? defaultRoot() : options.root);
	const bool reopen = root != m_root || options.privateLog != m_options.privateLog || options.generalLog != m_options.generalLog
		|| options.text != m_options.text || options.json != m_options.json;
	m_options = options;
	if (reopen && !m_session.isEmpty()) {
		closeAll();
		if (root != m_root && !m_stats.fallback) {
			QStringList unclean;
			open(m_session, options, &unclean, nullptr);
		} else {
			openCurrent(nullptr);
		}
	}
}

QList<LogStorage::SessionInfo> LogStorage::sessions(const QString &rootIn)
{
	const QString root = QDir::cleanPath(rootIn.isEmpty() ? defaultRoot() : rootIn);
	QHash<QString, SessionInfo> byId;
	const QString latestSession = readJson(sub(root, QStringLiteral("metadata/latest.json"))).value(QStringLiteral("session")).toString();
	const QJsonArray uncleanList = readJson(sub(root, QStringLiteral("metadata/unclean.json"))).value(QStringLiteral("sessions")).toArray();
	QSet<QString> running;
	QDir runningDir(sub(root, QStringLiteral("metadata/running")));
	for (const QString &f : runningDir.entryList({ QStringLiteral("*.json") }, QDir::Files)) running.insert(f.chopped(5));
	for (bool priv : { true, false }) {
		const QString dir = kindDir(root, priv);
		const auto add = [&](const QString &id, const QString &file, bool archive) {
			SessionInfo &s = byId[id];
			s.id = id;
			if (archive) {
				(priv ? s.privateArchive : s.generalArchive) = file;
			} else {
				(priv ? s.privateFiles : s.generalFiles) << file;
			}
			s.bytes += QFileInfo(file).size();
		};
		QDir sessionsDir(dir + QStringLiteral("/sessions"));
		QFileInfoList parts = sessionsDir.entryInfoList({ QStringLiteral("*.jsonl") }, QDir::Files, QDir::Name);
		for (const QFileInfo &fi : parts) add(sessionOf(fi.completeBaseName()), fi.absoluteFilePath(), false);
		if (QFileInfo::exists(dir + QStringLiteral("/latest.jsonl")) && !latestSession.isEmpty()) add(latestSession, dir + QStringLiteral("/latest.jsonl"), false);
		for (const QFileInfo &fi : QDir(dir + QStringLiteral("/archives")).entryInfoList({ QStringLiteral("*.zip") }, QDir::Files, QDir::Name)) {
			add(sessionOf(fi.completeBaseName()), fi.absoluteFilePath(), true);
		}
	}
	const auto byPart = [&](QStringList &files) { std::stable_sort(files.begin(), files.end(), [&](const QString &a, const QString &b) { return partNumber(a) < partNumber(b); }); };
	QList<SessionInfo> out;
	for (SessionInfo s : byId) {
		byPart(s.privateFiles);
		byPart(s.generalFiles);
		s.start = QDateTime::fromString(s.id.left(15), QStringLiteral("yyyyMMdd-HHmmss"));
		s.current = running.contains(s.id);
		s.unclean = uncleanList.contains(s.id);
		out << s;
	}
	std::sort(out.begin(), out.end(), [](const SessionInfo &a, const SessionInfo &b) { return a.id > b.id; });
	return out;
}

bool LogStorage::repair(const QString &jsonl, int *good, int *bad, QString *error)
{
	QFile in(jsonl);
	if (!in.open(QIODevice::ReadOnly)) {
		if (error) *error = in.errorString();
		return false;
	}
	QSaveFile repaired(jsonl);
	QFile quarantine(jsonl + QStringLiteral(".bad"));
	if (!repaired.open(QIODevice::WriteOnly)) {
		if (error) *error = repaired.errorString();
		return false;
	}
	int g = 0, b = 0;
	while (!in.atEnd()) {
		const QByteArray line = in.readLine();
		Event e;
		QJsonParseError pe;
		const QJsonDocument doc = QJsonDocument::fromJson(line.trimmed(), &pe);
		if (line.trimmed().isEmpty()) continue;
		if (pe.error == QJsonParseError::NoError && doc.isObject() && Event::fromJson(doc.object(), &e)) {
			repaired.write(line.endsWith('\n') ? line : line + '\n');
			++g;
		} else {
			if (!quarantine.isOpen()) quarantine.open(QIODevice::Append);
			quarantine.write(line.endsWith('\n') ? line : line + '\n');
			++b;
		}
	}
	in.close();
	if (good) *good = g;
	if (bad) *bad = b;
	if (b == 0) {
		repaired.cancelWriting();
		return true;
	}
	if (!repaired.commit()) {
		if (error) *error = repaired.errorString();
		return false;
	}
	// The line index no longer matches: the reader rebuilds it.
	const QFileInfo fi(jsonl);
	QDir dir = fi.dir();
	while (!dir.isRoot() && !QFileInfo::exists(dir.filePath(QStringLiteral("metadata")))) dir.cdUp();
	QFile::remove(indexPath(dir.absolutePath(), jsonl));
	return true;
}

QStringList LogStorage::verify(const QString &rootIn)
{
	const QString root = QDir::cleanPath(rootIn.isEmpty() ? defaultRoot() : rootIn);
	QStringList problems;
	const QJsonObject sums = readJson(sub(root, QStringLiteral("metadata/checksums.json")));
	for (auto it = sums.begin(); it != sums.end(); ++it) {
		QFile f(sub(root, it.key()));
		if (!f.exists()) continue;
		if (!f.open(QIODevice::ReadOnly)) {
			problems << it.key();
			continue;
		}
		QCryptographicHash hash(QCryptographicHash::Sha256);
		hash.addData(&f);
		if (QString::fromLatin1(hash.result().toHex()) != it.value().toString()) problems << it.key();
	}
	return problems;
}

QByteArray LogStorage::readArchive(const QString &zip, QString *error)
{
	Zip::Archive archive;
	if (!archive.open(zip, error)) return QByteArray();
	// A session's parts, in writing order, as one log.
	QStringList names;
	for (const Zip::Entry &e : archive.entries()) {
		if (e.name.endsWith(QLatin1String(".jsonl"))) names << e.name;
	}
	if (names.isEmpty()) {
		if (error) *error = QStringLiteral("No log inside %1").arg(zip);
		return QByteArray();
	}
	std::stable_sort(names.begin(), names.end(), [](const QString &a, const QString &b) { return partNumber(a) < partNumber(b); });
	QByteArray all;
	QByteArray key;
	for (const QString &name : std::as_const(names)) {
		bool needsPassword = false;
		QByteArray data = archive.read(name, error, 512LL * 1024 * 1024, key, &needsPassword);
		if (needsPassword && key.isEmpty()) {
			key = archiveKey(false);
			data = archive.read(name, error, 512LL * 1024 * 1024, key, &needsPassword);
		}
		if (data.isNull()) return QByteArray();
		if (!data.isEmpty() && !data.endsWith('\n')) data += '\n';
		all += data;
	}
	return all;
}

} // namespace Log
