#include "remote/ExecTarget.h"

#include "remote/Remote.h"
#include "remote/RemoteSync.h"

#include <QDir>
#include <QHash>
#include <QUrl>

namespace ExecTarget {

namespace {

bool &enabled()
{
	static bool on = true;
	return on;
}

QHash<QString, QString> &sshRoots()
{
	static QHash<QString, QString> roots;
	return roots;
}

QHash<QString, Target> &containers()
{
	static QHash<QString, Target> map;
	return map;
}

// The folder itself or a path inside it ("/a/b" is not inside "/a/bc").
bool inside(const QString &path, const QString &root)
{
	return path == root || path.startsWith(root + QLatin1Char('/'));
}

QString uriPrefix(const QString &path)
{
	return QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded);
}

} // namespace

QString shellQuote(const QString &text)
{
	return QLatin1Char('\'') + QString(text).replace(QLatin1Char('\''), QLatin1String("'\\''")) + QLatin1Char('\'');
}

QString Target::toRemote(const QString &localPath) const
{
	const QString p = QDir::cleanPath(localPath);
	return active() && inside(p, localRoot) ? remoteRoot + p.mid(localRoot.size()) : localPath;
}

QString Target::toLocal(const QString &remotePath) const
{
	const QString p = QDir::cleanPath(remotePath);
	return active() && inside(p, remoteRoot) ? localRoot + p.mid(remoteRoot.size()) : remotePath;
}

void Target::command(const QString &shellCommand, const QString &cwd, bool interactive, QString *outProgram, QStringList *args) const
{
	const QString dir = toRemote(cwd.isEmpty() ? localRoot : cwd);
	*outProgram = program;
	if (kind == Ssh) {
		// ssh joins its arguments into one line for the remote login shell.
		*args = base;
		args->insert(args->size() - 1, interactive ? QStringLiteral("-t") : QStringLiteral("-T"));
		*args << QStringLiteral("cd %1 && %2").arg(shellQuote(dir), shellCommand);
	} else {
		*args = QStringList { QStringLiteral("exec"), QStringLiteral("-i") };
		if (interactive) *args << QStringLiteral("-t");
		*args << base << QStringLiteral("-w") << dir << container << QStringLiteral("sh") << QStringLiteral("-lc") << shellCommand;
	}
}

QByteArray Target::mapUris(const QByteArray &json, bool toRemoteSide) const
{
	if (!active()) return json;
	const QByteArray here = uriPrefix(localRoot).toUtf8(), there = uriPrefix(remoteRoot).toUtf8();
	const QByteArray &from = toRemoteSide ? here : there, &to = toRemoteSide ? there : here;
	// Replace "file:///root" only where the folder name ends: followed by '/' or the closing quote.
	QByteArray out;
	out.reserve(json.size());
	qsizetype i = 0;
	for (qsizetype at; (at = json.indexOf(from, i)) >= 0; i = at + from.size()) {
		const char next = at + from.size() < json.size() ? json[at + from.size()] : '\0';
		out += json.mid(i, at - i);
		out += next == '/' || next == '"' ? to : from;
	}
	out += json.mid(i);
	return out;
}

QString Target::mapOutput(const QString &text) const
{
	if (!active()) return text;
	QString out = text;
	// Only whole path starts: "/srv/app/x" but not "/srv/application".
	const QString from = remoteRoot + QLatin1Char('/');
	return out.replace(from, localRoot + QLatin1Char('/'));
}

Target forFolder(const QString &localRoot)
{
	Target t;
	const QString root = QDir::cleanPath(localRoot);
	t.localRoot = root;
	if (root.isEmpty() || !enabled()) return t;
	if (containers().contains(root)) return containers().value(root);
	Remote::Host host;
	QString dir;
	// An empty known root: asking the host failed, so the tools run here.
	if (sshRoots().contains(root) && sshRoots().value(root).isEmpty()) return t;
	if (RemoteSync::find(root, &host, &dir)) {
		t.kind = Target::Ssh;
		t.label = Remote::target(host) + QLatin1Char(':') + dir;
		t.remoteRoot = sshRoots().value(root);
		t.program = QStringLiteral("ssh");
		t.base = Remote::sshArgs(host);
	}
	return t;
}

void setEnabled(bool on)
{
	enabled() = on;
}

void setSshRoot(const QString &localRoot, const QString &remoteRoot)
{
	sshRoots().insert(QDir::cleanPath(localRoot), remoteRoot.isEmpty() ? QString() : QDir::cleanPath(remoteRoot));
}

void setContainer(const QString &localRoot, const Target &target)
{
	if (target.kind == Target::Container) containers().insert(QDir::cleanPath(localRoot), target);
	else containers().remove(QDir::cleanPath(localRoot));
}

} // namespace ExecTarget
