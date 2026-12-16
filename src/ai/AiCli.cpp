#include "ai/AiCli.h"

#include "core/Env.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QElapsedTimer>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>
#include <algorithm>

namespace AiCli {

namespace {

struct ExecutableCache {
	struct Entry {
		QString path;
		qint64 expires;
	};
	QMutex mutex;
	QElapsedTimer clock;
	QStringList paths;
	QString cwd;
	QHash<QStringList, Entry> entries;
	ExecutableCache() { clock.start(); }
};

ExecutableCache &executableCache()
{
	static ExecutableCache cache;
	return cache;
}

QString tr(const char *text)
{
	return QCoreApplication::translate("AiCli", text);
}


bool git(const QString &dir, const QStringList &args, QString *out, QString *error, int timeoutMs = 120000)
{
	const QString tool = Env::findTool(QStringLiteral("git"));
	if (tool.isEmpty()) {
		if (error) {
			*error = tr("Git was not found");
		}
		return false;
	}
	QProcess p;
	p.setWorkingDirectory(dir);
	p.setProcessEnvironment(Env::environment());
	p.start(tool, args);
	if (!p.waitForFinished(timeoutMs)) {
		p.kill();
		if (error) {
			*error = tr("git %1 took too long").arg(args.value(0));
		}
		return false;
	}
	const QString stdOut = QString::fromUtf8(p.readAllStandardOutput());
	if (out) {
		*out = stdOut;
	}
	if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
		if (error) {
			const QString err = QString::fromUtf8(p.readAllStandardError()).trimmed();
			*error = err.isEmpty() ? stdOut.trimmed() : err;
		}
		return false;
	}
	return true;
}

QString topLevel(const QString &repo, QString *error)
{
	QString out;
	if (!git(repo, { QStringLiteral("rev-parse"), QStringLiteral("--show-toplevel") }, &out, error)) {
		if (error) {
			*error = tr("%1 is not in a Git repository").arg(QDir::toNativeSeparators(repo));
		}
		return QString();
	}
	return out.trimmed();
}

} // namespace

const QList<Cli> &all()
{
	static const QList<Cli> list {
		{ QStringLiteral("claude"), QStringLiteral("Claude Code"), { QStringLiteral("claude") }, QStringLiteral("npm install -g @anthropic-ai/claude-code"),
			QStringLiteral("https://docs.claude.com/en/docs/claude-code"), { QStringLiteral("-p"), QStringLiteral("{prompt}") } },
		{ QStringLiteral("codex"), QStringLiteral("Codex CLI"), { QStringLiteral("codex") }, QStringLiteral("npm install -g @openai/codex"),
			QStringLiteral("https://developers.openai.com/codex/cli"), { QStringLiteral("exec"), QStringLiteral("{prompt}") } },
		{ QStringLiteral("gemini"), QStringLiteral("Gemini CLI"), { QStringLiteral("gemini") }, QStringLiteral("npm install -g @google/gemini-cli"),
			QStringLiteral("https://github.com/google-gemini/gemini-cli"), { QStringLiteral("-p"), QStringLiteral("{prompt}") } },
		{ QStringLiteral("opencode"), QStringLiteral("OpenCode"), { QStringLiteral("opencode") }, QStringLiteral("npm install -g opencode-ai"),
			QStringLiteral("https://opencode.ai/docs/cli"), { QStringLiteral("run"), QStringLiteral("{prompt}") } },
		{ QStringLiteral("aider"), QStringLiteral("Aider"), { QStringLiteral("aider") }, QStringLiteral("python -m pip install aider-install && aider-install"),
			QStringLiteral("https://aider.chat/docs/"), { QStringLiteral("--message"), QStringLiteral("{prompt}") } },
		{ QStringLiteral("cursor"), QStringLiteral("Cursor CLI"), { QStringLiteral("cursor-agent") }, QStringLiteral("curl https://cursor.com/install -fsS | bash"),
			QStringLiteral("https://cursor.com/docs/cli"), { QStringLiteral("-p"), QStringLiteral("{prompt}") } },
		{ QStringLiteral("copilot"), QStringLiteral("GitHub Copilot CLI"), { QStringLiteral("copilot") }, QStringLiteral("npm install -g @github/copilot"),
			QStringLiteral("https://docs.github.com/copilot/how-tos/copilot-cli"), {} },
		{ QStringLiteral("goose"), QStringLiteral("Goose"), { QStringLiteral("goose") }, QStringLiteral("brew install block-goose-cli"),
			QStringLiteral("https://block.github.io/goose/"), { QStringLiteral("run"), QStringLiteral("--text"), QStringLiteral("{prompt}") } },
		{ QStringLiteral("kimi"), QStringLiteral("Kimi Code CLI"), { QStringLiteral("kimi") }, QStringLiteral("npm install -g @moonshot-ai/kimi-code"),
			QStringLiteral("https://www.kimi.com/code/docs/en/kimi-code-cli/getting-started"), { QStringLiteral("-p"), QStringLiteral("{prompt}") } },
		{ QStringLiteral("kiro"), QStringLiteral("Kiro CLI"), { QStringLiteral("kiro-cli") }, QStringLiteral("curl -fsSL https://cli.kiro.dev/install | bash"),
			QStringLiteral("https://kiro.dev/docs/cli"), { QStringLiteral("chat"), QStringLiteral("--no-interactive"), QStringLiteral("{prompt}") } },
		{ QStringLiteral("cline"), QStringLiteral("Cline CLI"), { QStringLiteral("cline") }, QStringLiteral("npm install -g cline"),
			QStringLiteral("https://docs.cline.bot/cline-cli/overview"), {} },
		{ QStringLiteral("continue"), QStringLiteral("Continue CLI"), { QStringLiteral("cn") }, QStringLiteral("npm install -g @continuedev/cli"),
			QStringLiteral("https://docs.continue.dev/cli/overview"), { QStringLiteral("-p"), QStringLiteral("{prompt}") } },
	};
	return list;
}

const Cli *find(const QString &id)
{
	for (const Cli &c : all()) {
		if (c.id == id) {
			return &c;
		}
	}
	return nullptr;
}

QString executable(const Cli &cli) { return executable(cli, Env::searchPaths()); }

QString executable(const Cli &cli, const QStringList &paths)
{
	auto &cache = executableCache();
	QMutexLocker lock(&cache.mutex);
	const auto cwd = std::any_of(paths.cbegin(), paths.cend(),
								 [](const QString &path) { return !path.isEmpty() && QDir::isRelativePath(path); })
						 ? QDir::currentPath()
						 : QString();
	if (cache.paths != paths || cache.cwd != cwd) {
		cache.paths = paths;
		cache.cwd = cwd;
		cache.entries.clear();
	}
	const auto now = cache.clock.elapsed();
	const auto cached = cache.entries.constFind(cli.executables);
	if (cached != cache.entries.cend() && now < cached->expires) {
		if (cached->path.isEmpty())
			return {};
		const QFileInfo file(cached->path);
		if (file.isFile() && file.isExecutable())
			return cached->path;
	}
	QString found;
	for (const auto &name : cli.executables) {
		for (const auto &dir : paths) {
			// Empty PATH entries must not make discovery depend on the current project.
			if (dir.isEmpty())
				continue;
			const auto candidate = QStandardPaths::findExecutable(name, {dir});
			if (candidate.isEmpty())
				continue;
			const QFileInfo file(candidate);
			if (Env::isWindows() && candidate.contains(QLatin1String("WindowsApps"), Qt::CaseInsensitive) &&
				file.size() == 0)
				continue;
			found = candidate;
			break;
		}
		if (!found.isEmpty())
			break;
	}
	if (cache.entries.size() >= 64)
		cache.entries.clear();
	cache.entries.insert(cli.executables, {found, now + (found.isEmpty() ? 1000 : 3000)});
	return found;
}

void invalidateExecutables()
{
	auto &cache = executableCache();
	QMutexLocker lock(&cache.mutex);
	cache.entries.clear();
}

QStringList headlessCommand(const Cli &cli, const QString &prompt)
{
	QStringList out;
	for (const QString &a : cli.headless) {
		out << (a == QLatin1String("{prompt}") ? prompt : a);
	}
	return out;
}

QString shellCommand(const QString &program, const QStringList &args, bool windows)
{
	const auto quote = [windows](const QString &a) {
		if (windows) {
			if (!a.isEmpty() && !a.contains(QRegularExpression(QStringLiteral("[\\s\"&|<>^%]")))) {
				return a;
			}
			QString q = a;
			q.replace(QLatin1Char('"'), QStringLiteral("\"\""));
			return QStringLiteral("\"%1\"").arg(q);
		}
		static const QRegularExpression safe(QStringLiteral("^[A-Za-z0-9_@%+=:,./-]+$"));
		if (safe.match(a).hasMatch()) {
			return a;
		}
		QString q = a;
		q.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
		return QStringLiteral("'%1'").arg(q);
	};
	QStringList parts { quote(program) };
	for (const QString &a : args) {
		parts << quote(a);
	}
	return parts.join(QLatin1Char(' '));
}

QList<Worktree> parseWorktreeList(const QString &porcelain)
{
	QList<Worktree> out;
	Worktree current;
	const auto flush = [&] {
		if (!current.path.isEmpty()) {
			current.agent = current.branch.startsWith(QLatin1String("ryte/"));
			out << current;
		}
		current = Worktree();
	};
	for (const QString &line : porcelain.split(QLatin1Char('\n'))) {
		if (line.startsWith(QLatin1String("worktree "))) {
			flush();
			current.path = line.mid(9);
		} else if (line.startsWith(QLatin1String("branch "))) {
			current.branch = line.mid(7).remove(QStringLiteral("refs/heads/"));
		} else if (line.trimmed().isEmpty()) {
			flush();
		}
	}
	flush();
	return out;
}

bool addAgentWorktree(const QString &repo, const QString &cliId, Worktree *out, QString *error)
{
	const QString top = topLevel(repo, error);
	if (top.isEmpty()) {
		return false;
	}
	QString head;
	if (!git(top, { QStringLiteral("rev-parse"), QStringLiteral("--verify"), QStringLiteral("HEAD") }, &head, nullptr)) {
		*error = tr("The repository has no commit yet: commit once, then agents can branch from it.");
		return false;
	}
	const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
	const QFileInfo fi(top);
	const QString folder = QDir(fi.absolutePath()).filePath(fi.fileName() + QStringLiteral("-agents/") + cliId + QLatin1Char('-') + stamp);
	const QString branch = QStringLiteral("ryte/%1-%2").arg(cliId, stamp);
	QDir().mkpath(QFileInfo(folder).absolutePath());
	if (!git(top, { QStringLiteral("worktree"), QStringLiteral("add"), QStringLiteral("-b"), branch, folder, QStringLiteral("HEAD") }, nullptr, error)) {
		return false;
	}
	*out = Worktree { folder, branch, true };
	return true;
}

QList<Worktree> worktrees(const QString &repo, QString *error)
{
	const QString top = topLevel(repo, error);
	QString out;
	if (top.isEmpty() || !git(top, { QStringLiteral("worktree"), QStringLiteral("list"), QStringLiteral("--porcelain") }, &out, error)) {
		return {};
	}
	return parseWorktreeList(out);
}

QStringList changedFiles(const QString &repo, const Worktree &w, QString *error)
{
	QStringList files;
	QString out;
	// Committed on the agent's branch since it left the current branch…
	if (git(repo, { QStringLiteral("diff"), QStringLiteral("--name-only"), QStringLiteral("HEAD...") + w.branch }, &out, error)) {
		files << out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
	}
	// …and not committed yet in its folder.
	if (git(w.path, { QStringLiteral("status"), QStringLiteral("--porcelain") }, &out, error)) {
		for (const QString &l : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
			const QString name = l.mid(3).section(QStringLiteral(" -> "), -1);
			if (!files.contains(name)) {
				files << name;
			}
		}
	}
	return files;
}

bool mergeAgent(const QString &repo, const Worktree &w, QString *message)
{
	QString out;
	QString error;
	if (git(w.path, { QStringLiteral("status"), QStringLiteral("--porcelain") }, &out, &error) && !out.trimmed().isEmpty()) {
		if (!git(w.path, { QStringLiteral("add"), QStringLiteral("-A") }, nullptr, &error)
			|| !git(w.path, { QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("Work by %1").arg(w.branch) }, nullptr, &error)) {
			*message = tr("Could not commit the agent's changes: %1").arg(error);
			return false;
		}
	}
	if (!git(repo, { QStringLiteral("merge"), QStringLiteral("--no-ff"), QStringLiteral("--no-edit"), w.branch }, &out, &error)) {
		*message = error.contains(QLatin1String("CONFLICT")) || out.contains(QLatin1String("CONFLICT"))
			? tr("The merge has conflicts: resolve them in the editor, then commit.")
			: tr("Could not merge %1: %2").arg(w.branch, error);
		return false;
	}
	*message = tr("Merged %1").arg(w.branch);
	return true;
}

bool removeAgent(const QString &repo, const Worktree &w, bool force, QString *error)
{
	QStringList args { QStringLiteral("worktree"), QStringLiteral("remove") };
	if (force) {
		args << QStringLiteral("--force");
	}
	args << w.path;
	if (!git(repo, args, nullptr, error)) {
		return false;
	}
	if (w.agent && !git(repo, { QStringLiteral("branch"), force ? QStringLiteral("-D") : QStringLiteral("-d"), w.branch }, nullptr, error)) {
		*error = tr("The folder is gone; the branch %1 stays because it has work that was not merged.").arg(w.branch);
		return false;
	}
	return true;
}

} // namespace AiCli
