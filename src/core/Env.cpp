#include "core/Env.h"

#include <QDir>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QProcess>
#include <QStandardPaths>
#include <QtConcurrent>

namespace {

QMutex g_envMutex;
QProcessEnvironment g_env = QProcessEnvironment::systemEnvironment();
bool g_shellPathStarted = false;

QChar pathSeparator()
{
	return Env::isWindows() ? QLatin1Char(';') : QLatin1Char(':');
}

void mergePathsLocked(const QStringList &extra)
{
	QStringList paths = g_env.value(QStringLiteral("PATH")).split(pathSeparator(), Qt::SkipEmptyParts);
	bool changed = false;
	for (const QString &p : extra) {
		if (!p.isEmpty() && !paths.contains(p)) {
			paths << p;
			changed = true;
		}
	}
	if (changed) {
		const QString joined = paths.join(pathSeparator());
		g_env.insert(QStringLiteral("PATH"), joined);
		qputenv("PATH", joined.toLocal8Bit());
	}
}

} // namespace

namespace Env {

bool isWindows()
{
#ifdef Q_OS_WIN
	return true;
#else
	return false;
#endif
}

bool isMac()
{
#ifdef Q_OS_MACOS
	return true;
#else
	return false;
#endif
}

void initialize()
{
	const QString home = QDir::homePath();
	QStringList extras = {
		home + QStringLiteral("/.dotnet/tools"),
		home + QStringLiteral("/.local/bin"),
		home + QStringLiteral("/.cargo/bin"),
	};
	if (isMac()) {
		extras << QStringLiteral("/opt/homebrew/bin") << QStringLiteral("/opt/homebrew/sbin")
			   << QStringLiteral("/usr/local/bin") << QStringLiteral("/usr/local/share/dotnet")
			   << QStringLiteral("/opt/homebrew/opt/openjdk/bin") << QStringLiteral("/Library/Apple/usr/bin");
	}
	{
		QMutexLocker lock(&g_envMutex);
		const QString javaHome = g_env.value(QStringLiteral("JAVA_HOME"));
		if (!javaHome.isEmpty()) {
			extras.prepend(javaHome + QStringLiteral("/bin"));
		}
		QStringList existingExtras;
		for (const QString &p : std::as_const(extras)) {
			if (QFileInfo(p).isDir()) {
				existingExtras << QDir::toNativeSeparators(p);
			}
		}
		mergePathsLocked(existingExtras);
	}

	// Import the full login-shell PATH in the background so GUI startup never stalls on zsh/bash rc scripts.
	if (!isWindows() && !g_shellPathStarted) {
		g_shellPathStarted = true;
		const QString shellBin = defaultShell();
		(void)QtConcurrent::run([shellBin] {
			QProcess shell;
			shell.start(shellBin, { QStringLiteral("-lc"), QStringLiteral("printf %s \"$PATH\"") });
			if (shell.waitForFinished(3000)) {
				const QStringList loginPaths = QString::fromLocal8Bit(shell.readAllStandardOutput()).split(QLatin1Char(':'), Qt::SkipEmptyParts);
				QMutexLocker lock(&g_envMutex);
				mergePathsLocked(loginPaths);
			}
		});
	}
}

QProcessEnvironment environment()
{
	QMutexLocker lock(&g_envMutex);
	return g_env;
}

namespace {
QMap<QString, QString> g_profile;
}

QProcessEnvironment programEnvironment()
{
	QMutexLocker lock(&g_envMutex);
	QProcessEnvironment env = g_env;
	for (auto it = g_profile.cbegin(); it != g_profile.cend(); ++it) env.insert(it.key(), it.value());
	return env;
}

void setProfileVariables(const QMap<QString, QString> &variables)
{
	QMutexLocker lock(&g_envMutex);
	g_profile = variables;
}

QStringList searchPaths()
{
	QMutexLocker lock(&g_envMutex);
	return g_env.value(QStringLiteral("PATH")).split(pathSeparator(), Qt::SkipEmptyParts);
}

QString findTool(const QString &name)
{
	// Search PATH entries one by one so Windows "App Execution Alias" stubs
	// (0-byte python.exe / python3.exe in WindowsApps that only open the Store) are skipped.
	const QStringList dirs = searchPaths();
	for (const QString &dir : dirs) {
		const QString found = QStandardPaths::findExecutable(name, { dir });
		if (found.isEmpty()) {
			continue;
		}
		const QFileInfo fi(found);
		if (isWindows() && found.contains(QLatin1String("WindowsApps"), Qt::CaseInsensitive) && fi.size() == 0) {
			continue;
		}
		return found;
	}
	return {};
}

QString findFirstTool(const QStringList &names)
{
	for (const QString &n : names) {
		const QString found = findTool(n);
		if (!found.isEmpty()) {
			return found;
		}
	}
	return {};
}

QString defaultShell()
{
	if (isWindows()) {
		return QStringLiteral("cmd.exe");
	}
	QMutexLocker lock(&g_envMutex);
	const QString shell = g_env.value(QStringLiteral("SHELL"));
	return shell.isEmpty() ? QStringLiteral("/bin/zsh") : shell;
}

}
