#include "remote/Remote.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

namespace Remote {

namespace {

QString hostsFile()
{
	const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
	return QDir(dir).filePath(QStringLiteral("remote-hosts.json"));
}

QString protocolName(Protocol p)
{
	return p == Protocol::Ftp ? QStringLiteral("ftp") : p == Protocol::Ftps ? QStringLiteral("ftps") : QStringLiteral("ssh");
}

} // namespace

QList<Host> loadHosts()
{
	QFile f(hostsFile());
	QList<Host> out;
	if (!f.open(QIODevice::ReadOnly)) {
		return out;
	}
	for (const QJsonValue &v : QJsonDocument::fromJson(f.read(1024 * 1024)).array()) {
		const QJsonObject o = v.toObject();
		Host h;
		h.id = o.value(QStringLiteral("id")).toString();
		h.name = o.value(QStringLiteral("name")).toString();
		const QString p = o.value(QStringLiteral("protocol")).toString();
		h.protocol = p == QLatin1String("ftp") ? Protocol::Ftp : p == QLatin1String("ftps") ? Protocol::Ftps : Protocol::Ssh;
		h.host = o.value(QStringLiteral("host")).toString();
		h.port = o.value(QStringLiteral("port")).toInt(defaultPort(h.protocol));
		h.user = o.value(QStringLiteral("user")).toString();
		h.keyFile = o.value(QStringLiteral("keyFile")).toString();
		h.remoteDir = o.value(QStringLiteral("remoteDir")).toString();
		if (!h.id.isEmpty() && !h.host.isEmpty()) {
			out << h;
		}
	}
	return out;
}

bool saveHosts(const QList<Host> &hosts)
{
	QJsonArray a;
	for (const Host &h : hosts) {
		// No password field: passwords stay in the keychain or are typed into the terminal.
		a.append(QJsonObject { { QStringLiteral("id"), h.id }, { QStringLiteral("name"), h.name }, { QStringLiteral("protocol"), protocolName(h.protocol) },
			{ QStringLiteral("host"), h.host }, { QStringLiteral("port"), h.port }, { QStringLiteral("user"), h.user },
			{ QStringLiteral("keyFile"), h.keyFile }, { QStringLiteral("remoteDir"), h.remoteDir } });
	}
	QDir().mkpath(QFileInfo(hostsFile()).absolutePath());
	QSaveFile f(hostsFile());
	return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(a).toJson()) >= 0 && f.commit();
}

QString newId()
{
	return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

int defaultPort(Protocol p)
{
	return p == Protocol::Ssh ? 22 : 21;
}

bool parseAddress(const QString &text, Host *h)
{
	static const QRegularExpression re(QStringLiteral("^\\s*(?:([^@\\s]+)@)?([A-Za-z0-9._\\-]+|\\[[0-9a-fA-F:]+\\])(?::(\\d{1,5}))?\\s*$"));
	const QRegularExpressionMatch m = re.match(text);
	if (!m.hasMatch()) {
		return false;
	}
	const int port = m.captured(3).isEmpty() ? h->port : m.captured(3).toInt();
	if (port < 1 || port > 65535) {
		return false; // nothing changed
	}
	if (!m.captured(1).isEmpty()) {
		h->user = m.captured(1);
	}
	h->host = m.captured(2);
	h->port = port;
	return true;
}

bool sharedLogins()
{
#ifdef Q_OS_WIN
	return false;
#else
	return true;
#endif
}

QString target(const Host &h)
{
	return h.user.isEmpty() ? h.host : h.user + QLatin1Char('@') + h.host;
}

QStringList sshOptions(const Host &h)
{
	QStringList a;
	if (!h.keyFile.isEmpty()) {
		a << QStringLiteral("-i") << h.keyFile;
	}
	if (sharedLogins()) {
		// One login per host for ten minutes after the last use; %C is a short hash of the connection.
		a << QStringLiteral("-o") << QStringLiteral("ControlMaster=auto") << QStringLiteral("-o")
		  << QStringLiteral("ControlPath=%1/ryte-ssh-%C").arg(QDir::tempPath()) << QStringLiteral("-o") << QStringLiteral("ControlPersist=10m");
	}
	return a;
}

QStringList sshArgs(const Host &h)
{
	QStringList a = sshOptions(h);
	if (h.port != 22) {
		a << QStringLiteral("-p") << QString::number(h.port);
	}
	a << target(h);
	return a;
}

QStringList sftpArgs(const Host &h)
{
	QStringList a { QStringLiteral("-b"), QStringLiteral("-") };
	a << sshOptions(h);
	// Never wait for a password nobody can type: the login happens in the terminal (or with a key).
	a << QStringLiteral("-o") << QStringLiteral("BatchMode=yes");
	if (h.port != 22) {
		a << QStringLiteral("-P") << QString::number(h.port);
	}
	a << target(h);
	return a;
}

QString sftpCommand(const QString &verb, const QStringList &paths)
{
	QStringList parts { verb };
	for (const QString &p : paths) {
		QString q = p;
		q.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('"'), QStringLiteral("\\\""));
		parts << QLatin1Char('"') + q + QLatin1Char('"');
	}
	return parts.join(QLatin1Char(' '));
}

QString ftpUrl(const Host &h, const QString &path, bool directory)
{
	QUrl url;
	url.setScheme(h.protocol == Protocol::Ftps ? QStringLiteral("ftps") : QStringLiteral("ftp"));
	url.setHost(h.host);
	if (h.port != 21) {
		url.setPort(h.port);
	}
	QString p = path.startsWith(QLatin1Char('/')) ? path : QLatin1Char('/') + path;
	if (directory && !p.endsWith(QLatin1Char('/'))) {
		p += QLatin1Char('/');
	}
	url.setPath(p);
	return url.toString(QUrl::FullyEncoded);
}

QStringList curlBase(const Host &h, const QString &netrcFile)
{
	QStringList a { QStringLiteral("--silent"), QStringLiteral("--show-error"), QStringLiteral("--connect-timeout"), QStringLiteral("20") };
	if (!netrcFile.isEmpty()) {
		a << QStringLiteral("--netrc-file") << netrcFile;
	}
	if (h.protocol == Protocol::Ftp) {
		a << QStringLiteral("--ssl"); // TLS when the server offers it
	}
	return a;
}

QString netrc(const Host &h, const QString &password)
{
	const auto token = [](QString s) {
		s.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('"'), QStringLiteral("\\\""));
		return QLatin1Char('"') + s + QLatin1Char('"');
	};
	return QStringLiteral("machine %1 login %2 password %3\n").arg(h.host, token(h.user.isEmpty() ? QStringLiteral("anonymous") : h.user), token(password));
}

QList<Entry> parseListing(const QString &text)
{
	// "drwxr-xr-x    2 user  group   4096 Nov 22 12:00 name" (the group may be missing)
	static const QRegularExpression unixLine(
		QStringLiteral("^([\\-dlcbps])([rwxsStT\\-]{9})[+@.]?\\s+(?:\\d+|\\?)\\s+\\S+(?:\\s+\\S+)?\\s+(\\d+)\\s+(\\w{3}\\s+\\d{1,2}\\s+(?:\\d{1,2}:\\d{2}|\\d{4}))\\s(.+)$"));
	// "11-22-26  12:00PM       <DIR>          name" / "11-22-26  12:00PM   1234 name"
	static const QRegularExpression dosLine(QStringLiteral("^(\\d{2}-\\d{2}-\\d{2,4}\\s+\\d{1,2}:\\d{2}[AaPp][Mm])\\s+(<DIR>|\\d+)\\s+(.+)$"));
	QList<Entry> out;
	for (QString line : text.split(QLatin1Char('\n'))) {
		line = line.trimmed();
		if (line.isEmpty() || line.startsWith(QLatin1String("total ")) || line.startsWith(QLatin1String("sftp>"))) {
			continue;
		}
		Entry e;
		QRegularExpressionMatch m = unixLine.match(line);
		if (m.hasMatch()) {
			e.isDir = m.captured(1) == QLatin1String("d");
			e.isLink = m.captured(1) == QLatin1String("l");
			e.permissions = m.captured(1) + m.captured(2);
			e.size = m.captured(3).toLongLong();
			e.modified = m.captured(4).simplified();
			e.name = m.captured(5);
			if (e.isLink) {
				e.name = e.name.section(QStringLiteral(" -> "), 0, 0);
			}
		} else if ((m = dosLine.match(line)).hasMatch()) {
			e.modified = m.captured(1).simplified();
			e.isDir = m.captured(2) == QLatin1String("<DIR>");
			e.size = e.isDir ? -1 : m.captured(2).toLongLong();
			e.name = m.captured(3);
		} else {
			continue;
		}
		if (e.isDir) {
			e.size = -1;
		}
		if (e.name != QLatin1String(".") && e.name != QLatin1String("..")) {
			out << e;
		}
	}
	return out;
}

QString joinPath(const QString &dir, const QString &name)
{
	if (dir.isEmpty() || dir == QLatin1String(".")) {
		return name;
	}
	return dir.endsWith(QLatin1Char('/')) ? dir + name : dir + QLatin1Char('/') + name;
}

QString parentPath(const QString &dir)
{
	if (dir.isEmpty() || dir == QLatin1String("/")) {
		return dir;
	}
	QString d = dir;
	while (d.size() > 1 && d.endsWith(QLatin1Char('/'))) {
		d.chop(1);
	}
	const int slash = int(d.lastIndexOf(QLatin1Char('/')));
	return slash <= 0 ? (d.startsWith(QLatin1Char('/')) ? QStringLiteral("/") : QStringLiteral(".")) : d.left(slash);
}

} // namespace Remote
