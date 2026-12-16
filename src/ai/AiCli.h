#pragma once

// AI coding CLIs (Claude Code, Codex, Gemini CLI, OpenCode, Aider, Cursor, Copilot, Goose, Kimi,
// Kiro, Cline, Continue): find them, start each in its own terminal so every feature of the CLI —
// its skills, MCP servers, slash commands, settings — works as in a normal terminal, and keep
// several agents apart with a Git worktree each, so they never edit the same files at once.
#include <QList>
#include <QString>
#include <QStringList>

namespace AiCli {

struct Cli
{
	QString id;
	QString name;
	QStringList executables; // the first one found is used
	QString install;         // the command that installs it
	QString docs;            // where its own documentation is
	// One question without the interactive screen: the command line with "{prompt}" where the
	// prompt goes. Empty when the CLI has no such mode RYTE could confirm.
	QStringList headless;
};

const QList<Cli> &all();
const Cli *find(const QString &id);
QString executable(const Cli &cli); // empty when not installed
// Explicit PATH for toolchain callers. Shared bounded cache; PATH changes,
// deletion and expiry invalidate it. Failed lookups live for at most one second.
QString executable(const Cli &cli, const QStringList &paths);
void invalidateExecutables(); // after an install or an explicit connection refresh
// The headless command line for `prompt`, or empty.
QStringList headlessCommand(const Cli &cli, const QString &prompt);
// A shell-safe command line for the terminal (POSIX or Windows quoting).
QString shellCommand(const QString &program, const QStringList &args, bool windows);

// ---- Git worktrees: one folder and branch per agent -------------------------------------------

struct Worktree
{
	QString path;
	QString branch;  // "ryte/claude-20261122-1530"
	bool agent = false; // made by RYTE for an agent
};

// "<parent>/<repo>-agents/<cli>-<time>", on a new branch "ryte/<cli>-<time>" from HEAD.
bool addAgentWorktree(const QString &repo, const QString &cliId, Worktree *out, QString *error);
QList<Worktree> worktrees(const QString &repo, QString *error = nullptr);
// Files the agent changed: committed on its branch since it started, plus uncommitted ones.
QStringList changedFiles(const QString &repo, const Worktree &w, QString *error = nullptr);
// Commits what the agent left uncommitted, then merges its branch into the repo's current branch.
// Stops (and says so) on conflicts, leaving them for the merge editor.
bool mergeAgent(const QString &repo, const Worktree &w, QString *message);
// Removes the folder and its branch; refuses while it has uncommitted changes unless `force`.
bool removeAgent(const QString &repo, const Worktree &w, bool force, QString *error);

// Parses `git worktree list --porcelain`.
QList<Worktree> parseWorktreeList(const QString &porcelain);

} // namespace AiCli
