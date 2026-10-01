#include "python/PythonEnv.h"

#include "core/Env.h"
#include "core/Settings.h"
#include "lsp/LanguageServers.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>

#include <algorithm>

namespace PythonEnv {

namespace {

QString binary(const QString &envDir)
{
	return Env::isWindows() ? envDir + QStringLiteral("/Scripts/python.exe") : envDir + QStringLiteral("/bin/python");
}

QString condaBinary(const QString &envDir)
{
	return Env::isWindows() ? envDir + QStringLiteral("/python.exe") : envDir + QStringLiteral("/bin/python");
}

QString workspaceOr(const QString &workspace)
{
	return workspace.isEmpty() ? LanguageServers::instance().workspace() : workspace;
}

QString selectionKey(const QString &workspace)
{
	QString key = QDir::cleanPath(workspace);
	key.replace(QLatin1Char('/'), QLatin1Char('|')); // QSettings treats '/' as a group separator
	return QStringLiteral("python/selected/") + (key.isEmpty() ? QStringLiteral("(none)") : key);
}

QStringList condaRoots()
{
	const QString home = QDir::homePath();
	QStringList roots;
	for (const char *name : { "miniconda3", "anaconda3", "miniforge3", "mambaforge", "micromamba", ".conda" }) {
		roots << home + QLatin1Char('/') + QLatin1String(name);
	}
	if (Env::isWindows()) {
		const QString local = qEnvironmentVariable("LOCALAPPDATA");
		const QString programData = qEnvironmentVariable("ProgramData");
		for (const char *name : { "miniconda3", "anaconda3", "miniforge3" }) {
			roots << local + QLatin1Char('/') + QLatin1String(name) << programData + QLatin1Char('/') + QLatin1String(name);
		}
	} else {
		roots << QStringLiteral("/opt/miniconda3") << QStringLiteral("/opt/anaconda3") << QStringLiteral("/opt/homebrew/Caskroom/miniconda/base");
	}
	const QString prefix = qEnvironmentVariable("CONDA_PREFIX");
	if (!prefix.isEmpty()) {
		roots << prefix;
	}
	return roots;
}

QMutex &cacheMutex()
{
	static QMutex mutex;
	return mutex;
}

QHash<QString, QString> &versionCache()
{
	static QHash<QString, QString> cache;
	return cache;
}

QString probeVersion(const QString &python)
{
	QProcess p;
	p.start(python, { QStringLiteral("-c"), QStringLiteral("import sys; print('%d.%d.%d' % sys.version_info[:3])") });
	if (!p.waitForFinished(4000)) {
		p.kill();
		return QString();
	}
	return p.exitCode() == 0 ? QString::fromUtf8(p.readAllStandardOutput()).trimmed() : QString();
}

} // namespace

Notifier *notifier()
{
	static Notifier n;
	return &n;
}

QString environmentDir(const QString &python)
{
	QDir dir = QFileInfo(python).absoluteDir();
	// venv: <env>/Scripts/python.exe or <env>/bin/python with pyvenv.cfg in <env>
	QDir parent = dir;
	if (parent.cdUp() && QFileInfo::exists(parent.filePath(QStringLiteral("pyvenv.cfg")))) {
		return parent.absolutePath();
	}
	// conda: <env>/python.exe (Windows) or <env>/bin/python with conda-meta in <env>
	if (QFileInfo::exists(dir.filePath(QStringLiteral("conda-meta")))) {
		return dir.absolutePath();
	}
	if (QFileInfo::exists(parent.filePath(QStringLiteral("conda-meta")))) {
		return parent.absolutePath();
	}
	return QString();
}

QList<Interpreter> discover(const QString &workspaceIn, bool withVersions)
{
	const QString workspace = workspaceOr(workspaceIn);
	QList<Interpreter> result;
	QSet<QString> seen;
	const auto add = [&](const QString &path, const QString &kind, const QString &name) {
		if (path.isEmpty()) {
			return;
		}
		const QFileInfo fi(path);
		if (!fi.exists() || fi.size() == 0) {
			return; // missing, or a 0-byte Windows Store alias
		}
		const QString canonical = fi.canonicalFilePath().isEmpty() ? fi.absoluteFilePath() : fi.canonicalFilePath();
		const QString key = Env::isWindows() ? canonical.toLower() : canonical;
		if (seen.contains(key)) {
			return;
		}
		seen.insert(key);
		result << Interpreter { QDir::cleanPath(fi.absoluteFilePath()), QString(), kind, name };
	};

	// Workspace virtual environments.
	if (!workspace.isEmpty()) {
		for (const QString &folder : Settings::listValue("python.venvFolders")) {
			const QString env = QDir(workspace).filePath(folder.trimmed());
			add(binary(env), QStringLiteral("venv"), folder.trimmed());
		}
		// Any other folder in the workspace that looks like a venv.
		const QFileInfoList children = QDir(workspace).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
		for (const QFileInfo &child : children) {
			if (QFileInfo::exists(child.filePath() + QStringLiteral("/pyvenv.cfg"))) {
				add(binary(child.filePath()), QStringLiteral("venv"), child.fileName());
			}
		}
	}

	const QString configured = Settings::stringValue("python.defaultInterpreterPath");
	if (!configured.isEmpty()) {
		const QString resolved = QFileInfo(configured).isAbsolute() ? configured : Env::findTool(configured);
		add(resolved, environmentDir(resolved).isEmpty() ? QStringLiteral("global") : QStringLiteral("venv"), QString());
	}

	// Conda base and environments.
	if (Settings::boolValue("python.searchConda")) {
		for (const QString &root : condaRoots()) {
			if (!QFileInfo::exists(root + QStringLiteral("/conda-meta"))) {
				continue;
			}
			add(condaBinary(root), QStringLiteral("conda"), QStringLiteral("base"));
			const QFileInfoList envs = QDir(root + QStringLiteral("/envs")).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
			for (const QFileInfo &env : envs) {
				add(condaBinary(env.filePath()), QStringLiteral("conda"), env.fileName());
			}
		}
	}

	// pyenv versions.
	const QString pyenv = QDir::homePath() + (Env::isWindows() ? QStringLiteral("/.pyenv/pyenv-win/versions") : QStringLiteral("/.pyenv/versions"));
	for (const QFileInfo &v : QDir(pyenv).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
		add(Env::isWindows() ? v.filePath() + QStringLiteral("/python.exe") : v.filePath() + QStringLiteral("/bin/python"), QStringLiteral("pyenv"), v.fileName());
	}

	// Interpreters on PATH and in the usual install locations.
	for (const char *name : { "python3", "python" }) {
		add(Env::findTool(QString::fromLatin1(name)), QStringLiteral("global"), QString());
	}
	if (Env::isWindows()) {
		// The py launcher knows every registered installation.
		const QString py = Env::findTool(QStringLiteral("py"));
		if (!py.isEmpty()) {
			QProcess p;
			p.start(py, { QStringLiteral("-0p") });
			if (p.waitForFinished(4000)) {
				static const QRegularExpression line(QStringLiteral("([A-Za-z]:\\\\.*python[w]?\\.exe)\\s*$"), QRegularExpression::CaseInsensitiveOption);
				for (const QString &l : QString::fromLocal8Bit(p.readAllStandardOutput()).split(QLatin1Char('\n'))) {
					const auto m = line.match(l.trimmed());
					if (m.hasMatch()) {
						add(QDir::fromNativeSeparators(m.captured(1)), QStringLiteral("global"), QString());
					}
				}
			}
		}
		const QString programs = qEnvironmentVariable("LOCALAPPDATA") + QStringLiteral("/Programs/Python");
		for (const QFileInfo &v : QDir(programs).entryInfoList({ QStringLiteral("Python*") }, QDir::Dirs)) {
			add(v.filePath() + QStringLiteral("/python.exe"), QStringLiteral("global"), QString());
		}
	} else {
		for (const char *path : { "/opt/homebrew/bin/python3", "/usr/local/bin/python3", "/usr/bin/python3" }) {
			add(QString::fromLatin1(path), QStringLiteral("global"), QString());
		}
		QDirIterator frameworks(QStringLiteral("/Library/Frameworks/Python.framework/Versions"), QDir::Dirs | QDir::NoDotAndDotDot);
		while (frameworks.hasNext()) {
			add(frameworks.next() + QStringLiteral("/bin/python3"), QStringLiteral("global"), QString());
		}
	}

	if (withVersions) {
		for (Interpreter &i : result) {
			i.version = version(i.path);
		}
		// Drop entries that could not run (broken venvs, stubs).
		result.erase(std::remove_if(result.begin(), result.end(), [](const Interpreter &i) { return i.version.isEmpty(); }), result.end());
	}
	return result;
}

QString interpreter(const QString &workspaceIn)
{
	const QString workspace = workspaceOr(workspaceIn);
	const QString selected = QSettings().value(selectionKey(workspace)).toString();
	if (!selected.isEmpty() && QFileInfo::exists(selected)) {
		return selected;
	}
	const QString configured = Settings::stringValue("python.defaultInterpreterPath");
	if (!configured.isEmpty()) {
		const QString resolved = QFileInfo(configured).isAbsolute() ? configured : Env::findTool(configured);
		if (!resolved.isEmpty() && QFileInfo::exists(resolved)) {
			return resolved;
		}
	}
	if (!workspace.isEmpty()) {
		for (const QString &folder : Settings::listValue("python.venvFolders")) {
			const QString candidate = binary(QDir(workspace).filePath(folder.trimmed()));
			if (QFileInfo::exists(candidate)) {
				return candidate;
			}
		}
	}
	return Env::findFirstTool(Env::isWindows()
			? QStringList { QStringLiteral("python"), QStringLiteral("py"), QStringLiteral("python3") }
			: QStringList { QStringLiteral("python3"), QStringLiteral("python") });
}

void select(const QString &workspaceIn, const QString &path)
{
	const QString workspace = workspaceOr(workspaceIn);
	QSettings().setValue(selectionKey(workspace), path);
	emit notifier()->interpreterChanged(workspace, path);
}

QString version(const QString &python)
{
	if (python.isEmpty()) {
		return QString();
	}
	{
		QMutexLocker lock(&cacheMutex());
		const auto it = versionCache().constFind(python);
		if (it != versionCache().constEnd()) {
			return it.value();
		}
	}
	const QString v = probeVersion(python);
	QMutexLocker lock(&cacheMutex());
	versionCache().insert(python, v);
	return v;
}

QString label(const QString &python)
{
	if (python.isEmpty()) {
		return QString();
	}
	QString v;
	{
		QMutexLocker lock(&cacheMutex());
		v = versionCache().value(python);
	}
	const QString env = environmentDir(python);
	QString text = v.isEmpty() ? QStringLiteral("Python") : QStringLiteral("Python ") + v;
	if (!env.isEmpty()) {
		const bool conda = QFileInfo::exists(env + QStringLiteral("/conda-meta"));
		text += QStringLiteral(" ('%1': %2)").arg(QFileInfo(env).fileName(), conda ? QStringLiteral("conda") : QStringLiteral("venv"));
	}
	return text;
}

void activate(QProcessEnvironment &env, const QString &python)
{
	if (python.isEmpty()) {
		return;
	}
	const QString sep = Env::isWindows() ? QStringLiteral(";") : QStringLiteral(":");
	const QString envDir = environmentDir(python);
	QStringList prepend;
	const QString binDir = QDir::toNativeSeparators(QFileInfo(python).absolutePath());
	prepend << binDir;
	if (Env::isWindows() && !envDir.isEmpty() && QFileInfo::exists(envDir + QStringLiteral("/conda-meta"))) {
		// conda on Windows keeps tools in Scripts and Library\bin.
		prepend << QDir::toNativeSeparators(envDir + QStringLiteral("/Scripts")) << QDir::toNativeSeparators(envDir + QStringLiteral("/Library/bin"));
	} else if (Env::isWindows() && envDir.isEmpty()) {
		prepend << QDir::toNativeSeparators(QFileInfo(python).absolutePath() + QStringLiteral("/Scripts"));
	}
	const QString pathKey = Env::isWindows() && env.contains(QStringLiteral("Path")) ? QStringLiteral("Path") : QStringLiteral("PATH");
	env.insert(pathKey, prepend.join(sep) + sep + env.value(pathKey));
	if (!envDir.isEmpty()) {
		if (QFileInfo::exists(envDir + QStringLiteral("/conda-meta"))) {
			env.insert(QStringLiteral("CONDA_PREFIX"), QDir::toNativeSeparators(envDir));
			env.insert(QStringLiteral("CONDA_DEFAULT_ENV"), QFileInfo(envDir).fileName());
		} else {
			env.insert(QStringLiteral("VIRTUAL_ENV"), QDir::toNativeSeparators(envDir));
		}
		env.remove(QStringLiteral("PYTHONHOME"));
	}
}

} // namespace PythonEnv
