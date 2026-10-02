#include "git/GitService.h"

#include "core/Settings.h"

#include "core/Env.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>

GitService &GitService::instance()
{
	static GitService service;
	return service;
}

GitService::GitService()
{
	m_refreshTimer.setSingleShot(true);
	m_refreshTimer.setInterval(350);
	connect(&m_refreshTimer, &QTimer::timeout, this, &GitService::refresh);
	connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
		if (Settings::boolValue("git.autoRefresh")) {
			scheduleRefresh();
		}
	});
	connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
		if (Settings::boolValue("git.autoRefresh")) {
			scheduleRefresh();
		}
	});
	connect(&m_fetchTimer, &QTimer::timeout, this, [this] {
		if (m_isRepo && !m_upstream.isEmpty()) {
			run({ QStringLiteral("fetch"), QStringLiteral("--prune") }, [this](bool, const QString &) { refresh(); }, true);
		}
	});
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key.startsWith(QLatin1String("git."))) {
			applySettings();
		}
	});
	applySettings();
}

void GitService::applySettings()
{
	if (Settings::boolValue("git.autofetch")) {
		m_fetchTimer.start(qMax(30, Settings::intValue("git.autofetchPeriod")) * 1000);
	} else {
		m_fetchTimer.stop();
	}
	refresh();
}

QString GitService::gitExecutable() const
{
	if (!Settings::boolValue("git.enabled")) {
		return QString();
	}
	const QString configured = Settings::stringValue("git.path");
	if (!configured.isEmpty() && QFileInfo::exists(configured)) {
		return configured;
	}
	return Env::findTool(QStringLiteral("git"));
}

bool GitService::gitAvailable() const
{
	return !gitExecutable().isEmpty();
}

void GitService::setRoot(const QString &path)
{
	m_root = QDir::cleanPath(path);
	m_files.clear();
	m_statusByPath.clear();
	m_branch.clear();
	m_isRepo = false;
	if (!m_watcher.files().isEmpty()) {
		m_watcher.removePaths(m_watcher.files());
	}
	if (!m_watcher.directories().isEmpty()) {
		m_watcher.removePaths(m_watcher.directories());
	}
	emit statusChanged();
	refresh();
}

void GitService::watchRepository()
{
	const QString gitDir = m_root + QStringLiteral("/.git");
	for (const QString &p : { gitDir + QStringLiteral("/index"), gitDir + QStringLiteral("/HEAD") }) {
		if (QFileInfo::exists(p) && !m_watcher.files().contains(p)) {
			m_watcher.addPath(p);
		}
	}
	if (QFileInfo(gitDir + QStringLiteral("/refs/heads")).isDir() && !m_watcher.directories().contains(gitDir + QStringLiteral("/refs/heads"))) {
		m_watcher.addPath(gitDir + QStringLiteral("/refs/heads"));
	}
	if (!m_watcher.directories().contains(m_root)) {
		m_watcher.addPath(m_root);
	}
}

void GitService::scheduleRefresh()
{
	m_refreshTimer.start();
}

QChar GitService::statusFor(const QString &absolutePath) const
{
#ifdef Q_OS_WIN
	return m_statusByPath.value(QDir::cleanPath(absolutePath).toLower());
#else
	return m_statusByPath.value(QDir::cleanPath(absolutePath));
#endif
}

void GitService::run(const QStringList &args, Callback callback, bool quiet)
{
	const QString git = gitExecutable();
	if (git.isEmpty() || m_root.isEmpty()) {
		if (callback) {
			callback(false, tr("git was not found on PATH"));
		}
		return;
	}
	auto *proc = new QProcess(this);
	QProcessEnvironment env = Env::environment();
	env.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
	env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
	proc->setProcessEnvironment(env);
	proc->setWorkingDirectory(m_root);
	if (!quiet) {
		emit output(QStringLiteral("> git %1").arg(args.join(QLatin1Char(' '))));
		if (m_running++ == 0) {
			emit busyChanged(true);
		}
	}
	connect(proc, &QProcess::finished, this, [this, proc, callback, quiet](int code, QProcess::ExitStatus status) {
		const QByteArray out = proc->readAllStandardOutput();
		const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
		const bool ok = status == QProcess::NormalExit && code == 0;
		if (!quiet) {
			const QString text = (QString::fromUtf8(out).trimmed() + QLatin1Char('\n') + err).trimmed();
			if (!text.isEmpty()) {
				emit output(text);
			}
			if (--m_running == 0) {
				emit busyChanged(false);
			}
		}
		proc->deleteLater();
		if (callback) {
			callback(ok, ok ? QString::fromUtf8(out) : (err.isEmpty() ? QString::fromUtf8(out) : err));
		}
	});
	proc->start(git, args);
}

void GitService::refresh()
{
	if (m_root.isEmpty()) {
		return;
	}
	// --no-optional-locks keeps status from rewriting .git/index, which would re-trigger the watcher.
	run({ QStringLiteral("--no-optional-locks"), QStringLiteral("status"), QStringLiteral("--porcelain=v1"), QStringLiteral("-b"), QStringLiteral("-z"),
			Settings::stringValue("git.untrackedChanges") == QLatin1String("hidden") ? QStringLiteral("--untracked-files=no") : QStringLiteral("--untracked-files=all") },
		[this](bool ok, const QString &out) {
			const bool wasRepo = m_isRepo;
			m_isRepo = ok;
			if (ok) {
				parseStatus(out.toUtf8());
				watchRepository();
			} else {
				m_files.clear();
				m_statusByPath.clear();
				m_branch.clear();
			}
			Q_UNUSED(wasRepo);
			emit statusChanged();
		},
		true);
}

void GitService::parseStatus(const QByteArray &data)
{
	m_files.clear();
	m_statusByPath.clear();
	m_upstream.clear();
	m_ahead = m_behind = 0;

	const QList<QByteArray> entries = data.split('\0');
	for (int i = 0; i < entries.size(); ++i) {
		const QString entry = QString::fromUtf8(entries.at(i));
		if (entry.isEmpty()) {
			continue;
		}
		if (entry.startsWith(QLatin1String("## "))) {
			QString head = entry.mid(3);
			static const QRegularExpression aheadRe(QStringLiteral("ahead (\\d+)"));
			static const QRegularExpression behindRe(QStringLiteral("behind (\\d+)"));
			m_ahead = aheadRe.match(head).captured(1).toInt();
			m_behind = behindRe.match(head).captured(1).toInt();
			const int bracket = head.indexOf(QLatin1String(" ["));
			if (bracket >= 0) {
				head = head.left(bracket);
			}
			if (head.startsWith(QLatin1String("No commits yet on "))) {
				head = head.mid(18);
			}
			const int dots = head.indexOf(QLatin1String("..."));
			if (dots >= 0) {
				m_upstream = head.mid(dots + 3);
				head = head.left(dots);
			}
			m_branch = head;
			continue;
		}
		if (entry.size() < 4) {
			continue;
		}
		GitFileStatus st;
		st.index = entry.at(0);
		st.worktree = entry.at(1);
		st.path = entry.mid(3);
		if (st.index == QLatin1Char('R') || st.index == QLatin1Char('C')) {
			st.origPath = QString::fromUtf8(entries.value(++i));
		}
		m_files << st;

		QChar display = st.isUntracked() ? QLatin1Char('?') : (st.worktree != QLatin1Char(' ') ? st.worktree : st.index);
		if (st.isConflicted()) {
			display = QLatin1Char('U');
		}
		QString abs = QDir::cleanPath(m_root + QLatin1Char('/') + st.path);
#ifdef Q_OS_WIN
		abs = abs.toLower();
#endif
		m_statusByPath.insert(abs, display);
		// Propagate a "modified" marker to parent folders.
		QString parent = QFileInfo(abs).path();
		QString rootKey = m_root;
#ifdef Q_OS_WIN
		rootKey = rootKey.toLower();
#endif
		while (parent.size() > rootKey.size() && !m_statusByPath.contains(parent)) {
			m_statusByPath.insert(parent, QLatin1Char('*'));
			parent = QFileInfo(parent).path();
		}
	}
}

void GitService::stage(const QStringList &paths)
{
	run(QStringList { QStringLiteral("add"), QStringLiteral("--") } + paths, [this](bool, const QString &) { refresh(); });
}

void GitService::unstage(const QStringList &paths)
{
	run(QStringList { QStringLiteral("reset"), QStringLiteral("-q"), QStringLiteral("HEAD"), QStringLiteral("--") } + paths,
		[this, paths](bool ok, const QString &) {
			if (!ok) {
				// No HEAD yet (fresh repository): remove from the index instead.
				run(QStringList { QStringLiteral("rm"), QStringLiteral("--cached"), QStringLiteral("-q"), QStringLiteral("--") } + paths,
					[this](bool, const QString &) { refresh(); });
				return;
			}
			refresh();
		});
}

void GitService::discard(const QStringList &paths)
{
	run(QStringList { QStringLiteral("restore"), QStringLiteral("--worktree"), QStringLiteral("--") } + paths, [this](bool, const QString &) { refresh(); });
}

void GitService::commit(const QString &message, bool amend)
{
	QStringList args { QStringLiteral("commit"), QStringLiteral("-m"), message };
	if (amend) {
		args << QStringLiteral("--amend");
	}
	run(args, [this](bool ok, const QString &out) {
		emit operationFinished(tr("Commit"), ok, out.trimmed().section(QLatin1Char('\n'), 0, 0));
		refresh();
		const QString after = Settings::stringValue("git.postCommitCommand");
		if (ok && after == QLatin1String("push")) {
			push();
		} else if (ok && after == QLatin1String("sync")) {
			pullThenPush();
		}
	});
}

void GitService::push()
{
	QStringList args { QStringLiteral("push") };
	if (m_upstream.isEmpty() && !m_branch.isEmpty()) {
		args << QStringLiteral("-u") << QStringLiteral("origin") << m_branch;
	}
	run(args, [this](bool ok, const QString &out) {
		emit operationFinished(tr("Push"), ok, ok ? tr("Pushed %1").arg(m_branch) : out.trimmed());
		refresh();
	});
}

void GitService::pull()
{
	run({ QStringLiteral("pull"), Settings::boolValue("git.pullRebase") ? QStringLiteral("--rebase") : QStringLiteral("--ff-only") }, [this](bool ok, const QString &out) {
		emit operationFinished(tr("Pull"), ok, out.trimmed().section(QLatin1Char('\n'), -1));
		refresh();
	});
}

void GitService::pullThenPush()
{
	run({ QStringLiteral("pull"), Settings::boolValue("git.pullRebase") ? QStringLiteral("--rebase") : QStringLiteral("--ff-only") }, [this](bool ok, const QString &out) {
		if (!ok) {
			emit operationFinished(tr("Pull"), false, out.trimmed().section(QLatin1Char('\n'), -1));
			refresh();
			return;
		}
		push();
	});
}

void GitService::fetch()
{
	run({ QStringLiteral("fetch"), QStringLiteral("--all"), QStringLiteral("--prune") }, [this](bool ok, const QString &out) {
		emit operationFinished(tr("Fetch"), ok, ok ? tr("Fetched") : out.trimmed());
		refresh();
	});
}

void GitService::init()
{
	run({ QStringLiteral("init") }, [this](bool ok, const QString &out) {
		emit operationFinished(tr("Initialize repository"), ok, out.trimmed());
		refresh();
	});
}

void GitService::clone(const QString &url, const QString &directory, Callback callback)
{
	const QString previous = m_root;
	m_root = QFileInfo(directory).absolutePath();
	QDir().mkpath(m_root);
	run({ QStringLiteral("clone"), QStringLiteral("--progress"), url, directory }, [this, previous, callback](bool ok, const QString &out) {
		m_root = previous;
		if (callback) {
			callback(ok, out);
		}
	});
}

void GitService::checkout(const QString &branch, bool create)
{
	QStringList args { QStringLiteral("checkout") };
	if (create) {
		args << QStringLiteral("-b");
	}
	args << branch;
	run(args, [this, branch](bool ok, const QString &out) {
		emit operationFinished(tr("Checkout"), ok, ok ? tr("Switched to %1").arg(branch) : out.trimmed());
		refresh();
	});
}

void GitService::branches(std::function<void(QStringList, QString)> callback)
{
	run({ QStringLiteral("branch"), QStringLiteral("--format=%(refname:short)") }, [this, callback](bool, const QString &out) {
		callback(out.split(QLatin1Char('\n'), Qt::SkipEmptyParts), m_branch);
	}, true);
}

void GitService::diff(const QString &path, bool staged, std::function<void(QString)> callback)
{
	QStringList args { QStringLiteral("diff") };
	if (staged) {
		args << QStringLiteral("--cached");
	}
	args << QStringLiteral("--") << path;
	run(args, [this, path, callback](bool, const QString &out) {
		if (!out.trimmed().isEmpty()) {
			callback(out);
			return;
		}
		// Untracked file: show it as an addition.
		run({ QStringLiteral("diff"), QStringLiteral("--no-index"), QStringLiteral("--"), QStringLiteral("/dev/null"), path },
			[callback](bool, const QString &o) { callback(o); }, true);
	}, true);
}

void GitService::showFile(const QString &revision, const QString &absolutePath, std::function<void(bool, QByteArray)> callback)
{
	const QString git = gitExecutable();
	if (git.isEmpty() || m_root.isEmpty()) {
		callback(false, {});
		return;
	}
	const QString relative = QDir(m_root).relativeFilePath(absolutePath);
	auto *proc = new QProcess(this);
	proc->setProcessEnvironment(Env::environment());
	proc->setWorkingDirectory(m_root);
	connect(proc, &QProcess::finished, this, [proc, callback](int code, QProcess::ExitStatus status) {
		const bool ok = status == QProcess::NormalExit && code == 0;
		callback(ok, ok ? proc->readAllStandardOutput() : QByteArray());
		proc->deleteLater();
	});
	proc->start(git, { QStringLiteral("show"), revision + QLatin1Char(':') + relative });
}

void GitService::blame(const QString &absolutePath, std::function<void(QHash<int, GitBlameLine>)> callback)
{
	const QString relative = QDir(m_root).relativeFilePath(absolutePath);
	run({ QStringLiteral("--no-optional-locks"), QStringLiteral("blame"), QStringLiteral("--porcelain"), QStringLiteral("--"), relative },
		[callback](bool ok, const QString &out) {
			QHash<int, GitBlameLine> lines;
			if (!ok) {
				callback(lines);
				return;
			}
			// Porcelain: "<hash> <orig> <final> [<count>]", then headers the first time a commit appears, then "\t<line>".
			QHash<QString, GitBlameLine> commits;
			QString hash;
			int finalLine = 0;
			for (const QString &row : out.split(QLatin1Char('\n'))) {
				if (row.startsWith(QLatin1Char('\t'))) {
					lines.insert(finalLine - 1, commits.value(hash));
					continue;
				}
				const QStringList parts = row.split(QLatin1Char(' '));
				if (parts.size() >= 3 && parts[0].size() == 40) {
					hash = parts[0];
					finalLine = parts[2].toInt();
					if (!commits.contains(hash)) {
						commits[hash].hash = hash;
					}
				} else if (row.startsWith(QLatin1String("author "))) {
					commits[hash].author = row.mid(7);
				} else if (row.startsWith(QLatin1String("author-time "))) {
					commits[hash].time = QDateTime::fromSecsSinceEpoch(row.mid(12).toLongLong());
				} else if (row.startsWith(QLatin1String("summary "))) {
					commits[hash].summary = row.mid(8);
				}
			}
			callback(lines);
		},
		true);
}

void GitService::stash(const QString &message, bool includeUntracked)
{
	QStringList args { QStringLiteral("stash"), QStringLiteral("push") };
	if (includeUntracked) {
		args << QStringLiteral("--include-untracked");
	}
	if (!message.isEmpty()) {
		args << QStringLiteral("-m") << message;
	}
	run(args, [this](bool ok, const QString &out) {
		emit operationFinished(tr("Stash"), ok, out.trimmed());
		refresh();
	});
}

void GitService::stashList(std::function<void(QStringList)> callback)
{
	run({ QStringLiteral("stash"), QStringLiteral("list") }, [callback](bool, const QString &out) {
		callback(out.split(QLatin1Char('\n'), Qt::SkipEmptyParts));
	}, true);
}

void GitService::stashApply(const QString &ref, bool pop)
{
	run({ QStringLiteral("stash"), pop ? QStringLiteral("pop") : QStringLiteral("apply"), ref }, [this](bool ok, const QString &out) {
		emit operationFinished(tr("Stash"), ok, out.trimmed());
		refresh();
	});
}

void GitService::stashDrop(const QString &ref)
{
	run({ QStringLiteral("stash"), QStringLiteral("drop"), ref }, [this](bool ok, const QString &out) {
		emit operationFinished(tr("Stash"), ok, out.trimmed());
	});
}

void GitService::log(const QString &absolutePath, int count, std::function<void(QList<GitCommit>)> callback)
{
	const QString relative = QDir(m_root).relativeFilePath(absolutePath);
	run({ QStringLiteral("log"), QStringLiteral("--follow"), QStringLiteral("-n"), QString::number(count),
			QStringLiteral("--format=%H%x1f%an%x1f%at%x1f%s"), QStringLiteral("--"), relative },
		[callback](bool ok, const QString &out) {
			QList<GitCommit> commits;
			if (ok) {
				for (const QString &line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
					const QStringList f = line.split(QChar(0x1f));
					if (f.size() >= 4) {
						commits << GitCommit { f[0], f[1], QDateTime::fromSecsSinceEpoch(f[2].toLongLong()), f[3] };
					}
				}
			}
			callback(commits);
		},
		true);
}

void GitService::remotes(std::function<void(QString)> callback)
{
	run({ QStringLiteral("remote"), QStringLiteral("-v") }, [callback](bool, const QString &out) { callback(out); }, true);
}

void GitService::addRemote(const QString &name, const QString &url)
{
	run({ QStringLiteral("remote"), QStringLiteral("add"), name, url }, [this, name, url](bool ok, const QString &out) {
		if (!ok && out.contains(QLatin1String("already exists"))) {
			run({ QStringLiteral("remote"), QStringLiteral("set-url"), name, url }, [this, name](bool ok2, const QString &out2) {
				emit operationFinished(tr("Remote"), ok2, ok2 ? tr("Updated remote %1").arg(name) : out2);
			});
			return;
		}
		emit operationFinished(tr("Remote"), ok, ok ? tr("Added remote %1").arg(name) : out);
	});
}
