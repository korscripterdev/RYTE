#include "ports/Ports.h"

#include "core/Env.h"

#include <QRegularExpression>

#include <algorithm>

namespace Ports {

namespace {
// One row per (pid, port); IPv4 and IPv6 sockets of the same program join their addresses.
void add(QList<Listener> &out, qint64 pid, const QString &process, const QString &user, const QString &address, int port)
{
	for (Listener &l : out) {
		if (l.pid == pid && l.port == port) {
			if (!l.addresses.contains(address)) l.addresses << address;
			return;
		}
	}
	out.append({ port, pid, process, user, { address } });
}

void sort(QList<Listener> &out)
{
	std::sort(out.begin(), out.end(), [](const Listener &a, const Listener &b) { return a.port != b.port ? a.port < b.port : a.pid < b.pid; });
}

// "*:3000", "127.0.0.1:8080", "[::1]:5173" → address and port.
bool split(const QString &name, QString *address, int *port)
{
	const int colon = name.lastIndexOf(QLatin1Char(':'));
	if (colon <= 0) return false;
	bool ok = false;
	*port = name.mid(colon + 1).toInt(&ok);
	*address = name.left(colon);
	return ok && *port > 0;
}
} // namespace

QList<Listener> parseLsof(const QString &output)
{
	QList<Listener> out;
	qint64 pid = 0;
	QString process, user;
	for (const QString &line : output.split(QLatin1Char('\n'))) {
		if (line.isEmpty()) continue;
		const QChar field = line.at(0);
		const QString value = line.mid(1).trimmed();
		if (field == QLatin1Char('p')) {
			pid = value.toLongLong();
			process.clear();
			user.clear();
		} else if (field == QLatin1Char('c')) {
			process = value;
		} else if (field == QLatin1Char('L')) {
			user = value;
		} else if (field == QLatin1Char('n')) {
			QString address;
			int port = 0;
			if (pid > 0 && split(value.section(QLatin1String("->"), 0, 0), &address, &port)) add(out, pid, process, user, address, port);
		}
	}
	sort(out);
	return out;
}

QList<Listener> parseNetstat(const QString &output, const QHash<qint64, QString> &names)
{
	QList<Listener> out;
	static const QRegularExpression space(QStringLiteral("\\s+"));
	for (const QString &line : output.split(QLatin1Char('\n'))) {
		const QStringList f = line.trimmed().split(space, Qt::SkipEmptyParts);
		// TCP  0.0.0.0:3000  0.0.0.0:0  LISTENING  1234
		if (f.size() < 5 || f[0].compare(QLatin1String("TCP"), Qt::CaseInsensitive) != 0 || f[3] != QLatin1String("LISTENING")) continue;
		QString address;
		int port = 0;
		const qint64 pid = f[4].toLongLong();
		if (split(f[1], &address, &port)) add(out, pid, names.value(pid), QString(), address, port);
	}
	sort(out);
	return out;
}

QHash<qint64, QString> parseTasklist(const QString &csv)
{
	QHash<qint64, QString> names;
	for (const QString &line : csv.split(QLatin1Char('\n'))) {
		// "node.exe","1234","Console","1","45,000 K"
		const QStringList f = line.trimmed().split(QStringLiteral("\",\""));
		if (f.size() < 2) continue;
		QString name = f[0];
		name.remove(0, name.startsWith(QLatin1Char('"')) ? 1 : 0);
		const qint64 pid = f[1].toLongLong();
		if (pid > 0) names.insert(pid, name);
	}
	return names;
}

QString listProgram()
{
	return Env::isWindows() ? QStringLiteral("netstat") : QStringLiteral("lsof");
}

QStringList listArguments()
{
	if (Env::isWindows()) return { QStringLiteral("-ano"), QStringLiteral("-p"), QStringLiteral("tcp") };
	return { QStringLiteral("-nP"), QStringLiteral("-iTCP"), QStringLiteral("-sTCP:LISTEN"), QStringLiteral("-F"), QStringLiteral("pcLn") };
}

QString killProgram()
{
	return Env::isWindows() ? QStringLiteral("taskkill") : QStringLiteral("kill");
}

QStringList killArguments(qint64 pid, bool force)
{
	if (Env::isWindows()) {
		QStringList a { QStringLiteral("/PID"), QString::number(pid) };
		if (force) a << QStringLiteral("/F");
		return a;
	}
	return { force ? QStringLiteral("-KILL") : QStringLiteral("-TERM"), QString::number(pid) };
}

QString replaceEnvPort(const QString &text,int before,int after)
{
	if(before<1||before>65535||after<1||after>65535)return text;
	QStringList lines=text.split(QLatin1Char('\n'));
	const QRegularExpression pattern(QStringLiteral("^(\\s*(?:export\\s+)?([A-Za-z_]\\w*)\\s*=\\s*)([\"']?)([0-9]+)\\3(\\s*(?:#.*)?)$"));
	for(auto &line:lines){const auto match=pattern.match(line);if(match.hasMatch()&&match.captured(2).toUpper().split(QLatin1Char('_')).contains(QStringLiteral("PORT"))&&match.captured(4).toInt()==before)line=match.captured(1)+match.captured(3)+QString::number(after)+match.captured(3)+match.captured(5);}
	return lines.join(QLatin1Char('\n'));
}

} // namespace Ports
