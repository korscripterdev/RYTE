#include "remote/RemoteSync.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>

namespace {

QString shellQuote(const QString &s)
{
	return QLatin1Char('\'') + QString(s).replace(QLatin1Char('\''), QLatin1String("'\\''")) + QLatin1Char('\'');
}

QString infoFile(const QString &localDir)
{
	return QFileInfo(localDir).absolutePath() + QStringLiteral("/remote.json"); // next to the mirror, never synced
}

} // namespace

RemoteSync::RemoteSync(const Remote::Host &host, const QString &remoteDir, const QString &localDir, QObject *parent)
	: QObject(parent)
	, m_host(host)
	, m_remoteDir(remoteDir)
	, m_local(QDir::cleanPath(localDir))
	, m_rsync(QStringLiteral("rsync"))
	, m_ssh(QStringLiteral("ssh"))
{
}

void RemoteSync::setPrograms(const QString &rsync, const QString &ssh)
{
	m_rsync = rsync;
	m_ssh = ssh;
}

QString RemoteSync::label() const
{
	return Remote::target(m_host) + QLatin1Char(':') + m_remoteDir;
}

QStringList RemoteSync::excludes()
{
	return { QStringLiteral(".git"), QStringLiteral("node_modules"), QStringLiteral(".venv"), QStringLiteral("venv"), QStringLiteral("__pycache__"),
		QStringLiteral(".DS_Store"), QStringLiteral(".mypy_cache"), QStringLiteral(".pytest_cache") };
}

QString RemoteSync::mirrorFor(const Remote::Host &host, const QString &remoteDir)
{
	const QByteArray key = (Remote::target(host) + QLatin1Char(':') + QString::number(host.port) + QLatin1Char(':') + remoteDir).toUtf8();
	const QString hash = QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Sha1).toHex().left(12));
	QString name = QDir::cleanPath(remoteDir).section(QLatin1Char('/'), -1);
	if (name.isEmpty() || name == QLatin1String("~") || name == QLatin1String(".")) {
		name = host.host;
	}
	return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("Remote Workspaces/%1/%2").arg(hash, name));
}

bool RemoteSync::writeInfo() const
{
	QDir().mkpath(m_local);
	QJsonObject o { { QStringLiteral("id"), m_host.id }, { QStringLiteral("name"), m_host.name }, { QStringLiteral("host"), m_host.host },
		{ QStringLiteral("port"), m_host.port }, { QStringLiteral("user"), m_host.user }, { QStringLiteral("keyFile"), m_host.keyFile },
		{ QStringLiteral("remoteDir"), m_remoteDir } };
	QSaveFile f(infoFile(m_local));
	return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson()) >= 0 && f.commit();
}

bool RemoteSync::find(const QString &localDir, Remote::Host *host, QString *remoteDir)
{
	if (localDir.isEmpty()) {
		return false;
	}
	QFile f(infoFile(QDir::cleanPath(localDir)));
	if (!f.open(QIODevice::ReadOnly)) {
		return false;
	}
	const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
	if (o.value(QStringLiteral("host")).toString().isEmpty()) {
		return false;
	}
	Remote::Host h;
	h.id = o.value(QStringLiteral("id")).toString();
	h.name = o.value(QStringLiteral("name")).toString();
	h.host = o.value(QStringLiteral("host")).toString();
	h.port = o.value(QStringLiteral("port")).toInt(22);
	h.user = o.value(QStringLiteral("user")).toString();
	h.keyFile = o.value(QStringLiteral("keyFile")).toString();
	for (const Remote::Host &saved : Remote::loadHosts()) {
		if (saved.id == h.id && saved.isSsh()) {
			h = saved; // the host was edited since (a new key, another user)
		}
	}
	*host = h;
	*remoteDir = o.value(QStringLiteral("remoteDir")).toString();
	return true;
}

QString RemoteSync::shellPath(const QString &dir)
{
	if (dir == QLatin1String("~") || dir.isEmpty()) {
		return QStringLiteral("~");
	}
	if (dir.startsWith(QLatin1String("~/"))) {
		return QStringLiteral("~/") + shellQuote(dir.mid(2));
	}
	return shellQuote(dir);
}

QStringList RemoteSync::terminalArgs() const
{
	QStringList args = Remote::sshOptions(m_host);
	if (m_host.port != 22) {
		args << QStringLiteral("-p") << QString::number(m_host.port);
	}
	args << QStringLiteral("-t") << Remote::target(m_host) << QStringLiteral("cd %1 && exec \"$SHELL\" -l").arg(shellPath(m_remoteDir));
	return args;
}

QString RemoteSync::wrapper()
{
	// rsync splits -e on spaces, so the ssh options (a key file in a folder with spaces) go in a script.
	const QString path = m_temp.filePath(QStringLiteral("ssh"));
	QStringList words { shellQuote(m_ssh) };
	for (const QString &o : Remote::sshOptions(m_host)) {
		words << shellQuote(o);
	}
	words << QStringLiteral("-o") << QStringLiteral("BatchMode=yes"); // never wait for a password nobody can type
	if (m_host.port != 22) {
		words << QStringLiteral("-p") << QString::number(m_host.port);
	}
	QFile f(path);
	if (f.open(QIODevice::WriteOnly)) {
		f.write("#!/bin/sh\nexec " + words.join(QLatin1Char(' ')).toUtf8() + " \"$@\"\n");
		f.close();
		f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
	}
	return path;
}

QString RemoteSync::rsyncRemote() const
{
	// The remote side's shell reads the path (rsync protocol 29), so its special characters are escaped.
	QString dir = m_remoteDir.isEmpty() ? QStringLiteral("~") : m_remoteDir;
	QString escaped;
	for (int i = 0; i < dir.size(); ++i) {
		const QChar c = dir.at(i);
		const bool plain = c.isLetterOrNumber() || QStringLiteral("_./-+,@%:").contains(c) || (c == QLatin1Char('~') && i == 0);
		if (!plain) {
			escaped += QLatin1Char('\\');
		}
		escaped += c;
	}
	if (!escaped.endsWith(QLatin1Char('/'))) {
		escaped += QLatin1Char('/');
	}
	return Remote::target(m_host) + QLatin1Char(':') + escaped;
}

QHash<QString, QString> RemoteSync::scanLocal() const
{
	QHash<QString, QString> out;
	const QStringList skip = excludes();
	const QDir base(m_local);
	QDirIterator it(m_local, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString path = it.next();
		const QString rel = base.relativeFilePath(path);
		bool excluded = false;
		for (const QString &part : rel.split(QLatin1Char('/'))) {
			excluded = excluded || skip.contains(part);
		}
		if (excluded) {
			continue;
		}
		const QFileInfo info = it.fileInfo();
		if (info.isDir() && !info.isSymLink()) {
			out.insert(rel + QLatin1Char('/'), QStringLiteral("d"));
		} else {
			out.insert(rel, QStringLiteral("%1 %2").arg(info.lastModified().toMSecsSinceEpoch()).arg(info.size()));
		}
	}
	return out;
}

QHash<QString, QString> RemoteSync::readManifest() const
{
	QFile f(QFileInfo(m_local).absolutePath() + QStringLiteral("/manifest.txt"));
	QHash<QString, QString> out;
	if (f.open(QIODevice::ReadOnly)) {
		for (const QString &line : QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
			const int tab = int(line.indexOf(QLatin1Char('\t')));
			if (tab > 0) {
				out.insert(line.left(tab), line.mid(tab + 1));
			}
		}
	}
	return out;
}

void RemoteSync::writeManifest(const QHash<QString, QString> &files) const
{
	QStringList lines;
	for (auto it = files.cbegin(); it != files.cend(); ++it) {
		lines << it.key() + QLatin1Char('\t') + it.value();
	}
	lines.sort();
	QSaveFile f(QFileInfo(m_local).absolutePath() + QStringLiteral("/manifest.txt"));
	if (f.open(QIODevice::WriteOnly)) {
		f.write(lines.join(QLatin1Char('\n')).toUtf8());
		f.commit();
	}
}

void RemoteSync::push()
{
	m_queue << Job::Push;
	startNext();
}

void RemoteSync::pull()
{
	m_queue << Job::Pull;
	startNext();
}

void RemoteSync::startNext()
{
	if (m_process || m_queue.isEmpty()) {
		return;
	}
	if (!m_temp.isValid()) {
		m_queue.clear();
		emit finished(true, false, tr("Could not create a temporary folder."), 0);
		return;
	}
	const Job job = m_queue.takeFirst();
	if (job == Job::Pull) {
		runRsync(job);
		return;
	}
	// Push what changed here since the last sync; what was synced then and is gone now was deleted here.
	const QHash<QString, QString> now = scanLocal();
	const QHash<QString, QString> before = readManifest();
	QStringList changed, files, dirs;
	for (auto it = now.cbegin(); it != now.cend(); ++it) {
		if (before.value(it.key()) != it.value()) {
			changed << it.key();
		}
	}
	for (auto it = before.cbegin(); it != before.cend(); ++it) {
		if (!now.contains(it.key())) {
			(it.key().endsWith(QLatin1Char('/')) ? dirs : files) << it.key();
		}
	}
	m_deleted = int(files.size() + dirs.size());
	if (m_deleted == 0) {
		runRsync(job, changed);
		return;
	}
	std::sort(dirs.begin(), dirs.end(), [](const QString &a, const QString &b) { return a.size() > b.size(); }); // deepest first
	QStringList quotedFiles, quotedDirs;
	for (const QString &f : std::as_const(files)) {
		quotedFiles << shellQuote(f);
	}
	for (const QString &d : std::as_const(dirs)) {
		quotedDirs << shellQuote(d);
	}
	// Folders go only when empty: files created on the server since stay.
	QString command = QStringLiteral("cd %1 || exit 1").arg(shellPath(m_remoteDir));
	if (!quotedFiles.isEmpty()) {
		command += QStringLiteral("; rm -f -- ") + quotedFiles.join(QLatin1Char(' '));
	}
	if (!quotedDirs.isEmpty()) {
		command += QStringLiteral("; rmdir -- ") + quotedDirs.join(QLatin1Char(' ')) + QStringLiteral(" 2>/dev/null; true");
	}
	m_process = new QProcess(this);
	connect(m_process, &QProcess::finished, this, [this, changed](int code, QProcess::ExitStatus status) {
		QProcess *p = m_process;
		m_process = nullptr;
		p->deleteLater();
		if (status != QProcess::NormalExit || code != 0) {
			m_queue.clear();
			emit finished(true, false, QString::fromUtf8(p->readAllStandardError()).trimmed(), 0);
			return;
		}
		runRsync(Job::Push, changed);
	});
	connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
		if (e == QProcess::FailedToStart) {
			QProcess *p = m_process;
			m_process = nullptr;
			p->deleteLater();
			m_queue.clear();
			emit finished(true, false, tr("ssh could not be started: %1").arg(p->errorString()), 0);
		}
	});
	m_process->start(wrapper(), { Remote::target(m_host), command });
}

void RemoteSync::runRsync(Job job, const QStringList &files)
{
	if (job == Job::Push && files.isEmpty()) {
		writeManifest(scanLocal());
		emit finished(true, true, QString(), m_deleted);
		startNext();
		return;
	}
	QStringList args { QStringLiteral("-a"), QStringLiteral("-z"), QStringLiteral("-u"), QStringLiteral("-i"), QStringLiteral("-e"), wrapper() };
	for (const QString &e : excludes()) {
		args << QStringLiteral("--exclude") << e;
	}
	QDir().mkpath(m_local);
	const QString local = m_local + QLatin1Char('/');
	if (job == Job::Push) {
		QFile list(m_temp.filePath(QStringLiteral("files")));
		if (list.open(QIODevice::WriteOnly)) {
			list.write(files.join(QLatin1Char('\n')).toUtf8() + '\n');
			list.close();
		}
		args << QStringLiteral("--files-from=") + list.fileName() << local << rsyncRemote();
	} else {
		// Files changed here since the last sync (made after the push scanned) are neither deleted nor overwritten.
		const QHash<QString, QString> now = scanLocal();
		const QHash<QString, QString> before = readManifest();
		QStringList keep;
		for (auto it = now.cbegin(); it != now.cend(); ++it) {
			if (!it.key().endsWith(QLatin1Char('/')) && before.value(it.key()) != it.value()) {
				QString pattern = it.key();
				pattern.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char('*'), QLatin1String("\\*")).replace(QLatin1Char('?'), QLatin1String("\\?")).replace(QLatin1Char('['), QLatin1String("\\["));
				keep << QLatin1Char('/') + pattern; // anchored at the top of the transfer
			}
		}
		if (!keep.isEmpty()) {
			QFile list(m_temp.filePath(QStringLiteral("keep")));
			if (list.open(QIODevice::WriteOnly)) {
				list.write(keep.join(QLatin1Char('\n')).toUtf8() + '\n');
				list.close();
				args << QStringLiteral("--exclude-from=") + list.fileName();
			}
		}
		args << QStringLiteral("--delete") << rsyncRemote() << local; // excluded files are never deleted
	}
	m_process = new QProcess(this);
	connect(m_process, &QProcess::finished, this, [this, job](int code, QProcess::ExitStatus status) {
		QProcess *p = m_process;
		m_process = nullptr;
		p->deleteLater();
		const bool push = job == Job::Push;
		if (status != QProcess::NormalExit || code != 0) {
			QString err = QString::fromUtf8(p->readAllStandardError()).trimmed();
			if (err.isEmpty()) {
				err = tr("rsync ended with exit code %1").arg(code);
			}
			m_queue.clear();
			emit finished(push, false, err, 0);
			return;
		}
		// --itemize-changes: one line a change; ">f"/"<f" sent files, "*deleting" removals, "cd" new folders.
		int changed = push ? m_deleted : 0;
		for (const QString &line : QString::fromUtf8(p->readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
			if (line.startsWith(QLatin1Char('<')) || line.startsWith(QLatin1Char('>')) || line.startsWith(QLatin1String("*deleting"))) {
				++changed;
			}
		}
		writeManifest(scanLocal());
		emit finished(push, true, QString(), changed);
		startNext();
	});
	connect(m_process, &QProcess::errorOccurred, this, [this, job](QProcess::ProcessError e) {
		if (e != QProcess::FailedToStart) {
			return;
		}
		QProcess *p = m_process;
		m_process = nullptr;
		p->deleteLater();
		m_queue.clear();
		emit finished(job == Job::Push, false, tr("rsync could not be started: %1").arg(p->errorString()), 0);
	});
	m_process->start(m_rsync, args);
}
