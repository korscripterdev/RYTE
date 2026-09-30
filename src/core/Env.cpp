#include "core/Env.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace {

QProcessEnvironment g_env = QProcessEnvironment::systemEnvironment();

QChar pathSeparator()
{
	return Env::isWindows() ? QLatin1Char(';') : QLatin1Char(':');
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
	QStringList paths = g_env.value(QStringLiteral("PATH")).split(pathSeparator(), Qt::SkipEmptyParts);

	if (!isWindows()) {
		QProcess shell;
		shell.start(defaultShell(), { QStringLiteral("-lc"), QStringLiteral("printf %s \"$PATH\"") });
		if (shell.waitForFinished(3000)) {
			const QStringList loginPaths = QString::fromLocal8Bit(shell.readAllStandardOutput()).split(QLatin1Char(':'), Qt::SkipEmptyParts);
			for (const QString &p : loginPaths) {
				if (!paths.contains(p)) {
					paths << p;
				}
			}
		}
	}

	const QString home = QDir::homePath();
	QStringList extras = {
		home + QStringLiteral("/.dotnet/tools"),
		home + QStringLiteral("/.local/bin"),
	};
	if (isMac()) {
		extras << QStringLiteral("/opt/homebrew/bin") << QStringLiteral("/usr/local/bin")
			   << QStringLiteral("/usr/local/share/dotnet") << QStringLiteral("/opt/homebrew/opt/openjdk/bin");
	}
	const QString javaHome = g_env.value(QStringLiteral("JAVA_HOME"));
	if (!javaHome.isEmpty()) {
		extras.prepend(javaHome + QStringLiteral("/bin"));
	}
	for (const QString &p : extras) {
		if (!paths.contains(p) && QFileInfo(p).isDir()) {
			paths << QDir::toNativeSeparators(p);
		}
	}
	g_env.insert(QStringLiteral("PATH"), paths.join(pathSeparator()));
	qputenv("PATH", paths.join(pathSeparator()).toLocal8Bit());
}

QProcessEnvironment environment()
{
	return g_env;
}

QStringList searchPaths()
{
	return g_env.value(QStringLiteral("PATH")).split(pathSeparator(), Qt::SkipEmptyParts);
}

QString findTool(const QString &name)
{
	// Search PATH entries one by one so Windows "App Execution Alias" stubs
	// (0-byte python.exe / python3.exe in WindowsApps that only open the Store) are skipped.
	for (const QString &dir : searchPaths()) {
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
	const QString shell = g_env.value(QStringLiteral("SHELL"));
	return shell.isEmpty() ? QStringLiteral("/bin/zsh") : shell;
}

}
