// GitHub: pull requests and issues of the origin repository, checking out a pull request, and
// starting a new one on github.com.

#include "ui/MainWindow.h"

#include "git/GitHub.h"
#include "git/GitHubView.h"
#include "git/GitService.h"
#include "ui/CommandPalette.h"
#include "ui/Toast.h"

#include <QDesktopServices>
#include <QInputDialog>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QUrl>

void MainWindow::buildGitHubCommands(QMenu *git)
{
	QMenu *github = git->addMenu(tr("GitHub"));
	addCommand(github, QT_TR_NOOP("GitHub: Pull Requests…"), QKeySequence(), [this] { gitHubPicker(true); }, QStringLiteral("branch"));
	addCommand(github, QT_TR_NOOP("GitHub: Issues…"), QKeySequence(), [this] { gitHubPicker(false); }, QStringLiteral("info"));
	addCommand(github, QT_TR_NOOP("GitHub: Open Pull Request or Issue by Number…"), QKeySequence(), [this] {
		withGitHubRepo([this](const GitHub::Repo &repo) {
			bool ok = false;
			const int number = QInputDialog::getInt(this, tr("Open Pull Request or Issue"), tr("Number"), 1, 1, 10000000, 1, &ok);
			if (ok) {
				openGitHubItem(repo, number);
			}
		});
	});
	addCommand(github, QT_TR_NOOP("GitHub: Create Pull Request…"), QKeySequence(), [this] { createPullRequest(); }, QStringLiteral("add"));
	addCommand(github, QT_TR_NOOP("GitHub: Open Repository in Browser"), QKeySequence(), [this] {
		withGitHubRepo([](const GitHub::Repo &repo) { QDesktopServices::openUrl(QUrl(repo.webUrl())); });
	}, QStringLiteral("external"));
}

void MainWindow::withGitHubRepo(std::function<void(GitHub::Repo)> then)
{
	auto &g = GitService::instance();
	if (!g.isRepository()) {
		notify(tr("The open folder is not a Git repository"), Toast::Warning);
		return;
	}
	QPointer<MainWindow> self(this);
	g.run({ QStringLiteral("remote"), QStringLiteral("get-url"), QStringLiteral("origin") }, [self, then](bool ok, const QString &out) {
		if (!self) {
			return;
		}
		const GitHub::Repo repo = GitHub::parseRemote(out.trimmed());
		if (!ok || !repo.isValid()) {
			self->notify(tr("The 'origin' remote is not a GitHub repository"), Toast::Warning);
			return;
		}
		then(repo);
	}, true);
}

void MainWindow::gitHubPicker(bool pullRequests)
{
	withGitHubRepo([this, pullRequests](const GitHub::Repo &repo) {
		if (!m_github) {
			m_github = new GitHub::Client(this);
		}
		notify(pullRequests ? tr("Loading pull requests of %1/%2…").arg(repo.owner, repo.name) : tr("Loading issues of %1/%2…").arg(repo.owner, repo.name));
		QPointer<MainWindow> self(this);
		m_github->list(repo, pullRequests, [self, repo, pullRequests](const QList<GitHub::Item> &items, const QString &error) {
			if (!self) {
				return;
			}
			if (!error.isEmpty()) {
				self->notify(tr("GitHub: %1").arg(error), Toast::Error);
				return;
			}
			if (items.isEmpty()) {
				self->notify(pullRequests ? tr("%1/%2 has no open pull requests").arg(repo.owner, repo.name)
										  : tr("%1/%2 has no open issues").arg(repo.owner, repo.name));
				return;
			}
			QList<PaletteItem> list;
			for (const GitHub::Item &item : items) {
				QStringList detail { QStringLiteral("#%1").arg(item.number), item.author };
				if (item.pullRequest) {
					detail << (item.draft ? tr("draft") : QString()) << item.headRef;
				}
				if (!item.labels.isEmpty()) {
					detail << item.labels.join(QStringLiteral(", "));
				}
				detail.removeAll(QString());
				const int number = item.number;
				list << PaletteItem { item.title, detail.join(QStringLiteral(" · ")), pullRequests ? QStringLiteral("branch") : QStringLiteral("info"),
					[self, repo, number, pullRequests] {
						if (self) {
							self->openGitHubItem(repo, number, pullRequests);
						}
					},
					QStringLiteral("#%1").arg(number) };
			}
			self->m_palette->open(list, pullRequests ? tr("Pull requests of %1/%2").arg(repo.owner, repo.name) : tr("Issues of %1/%2").arg(repo.owner, repo.name));
		});
	});
}

void MainWindow::openGitHubItem(const GitHub::Repo &repo, int number, bool pullRequest)
{
	for (EditorTab *tab : allTabs()) {
		if (auto *view = qobject_cast<GitHubView *>(tab); view && view->number() == number && view->repo().owner == repo.owner && view->repo().name == repo.name) {
			if (QTabWidget *g = groupOf(view)) {
				g->setCurrentWidget(view);
			}
			view->reload();
			return;
		}
	}
	auto *view = new GitHubView(repo, number, pullRequest);
	connect(view, &GitHubView::checkoutRequested, this, &MainWindow::checkoutPullRequest);
	addTab(view, true);
}

void MainWindow::checkoutPullRequest(int number, const QString &headRef)
{
	Q_UNUSED(headRef);
	auto &g = GitService::instance();
	const QString branch = QStringLiteral("pr-%1").arg(number);
	if (g.branch() == branch) {
		// Already on it: bring in what was pushed since.
		g.run({ QStringLiteral("pull"), QStringLiteral("--ff-only"), QStringLiteral("origin"), QStringLiteral("pull/%1/head").arg(number) },
			[this, branch](bool ok, const QString &out) { notify(ok ? tr("Updated %1").arg(branch) : out.trimmed(), ok ? Toast::Success : Toast::Error); });
		return;
	}
	notify(tr("Fetching pull request #%1…").arg(number));
	QPointer<MainWindow> self(this);
	g.run({ QStringLiteral("fetch"), QStringLiteral("origin"), QStringLiteral("+pull/%1/head:refs/heads/%2").arg(number).arg(branch) },
		[self, branch](bool ok, const QString &out) {
			if (!self) {
				return;
			}
			if (!ok) {
				self->notify(out.trimmed(), Toast::Error);
				return;
			}
			GitService::instance().checkout(branch, false);
		});
}

void MainWindow::createPullRequest()
{
	withGitHubRepo([this](const GitHub::Repo &repo) {
		auto &g = GitService::instance();
		const QString branch = g.branch();
		if (branch.isEmpty() || branch == QLatin1String("HEAD")) {
			notify(tr("Switch to a branch first; a pull request needs one"), Toast::Warning);
			return;
		}
		const QString compare = repo.webUrl() + QStringLiteral("/compare/") + QString::fromUtf8(QUrl::toPercentEncoding(branch)) + QStringLiteral("?expand=1");
		QPointer<MainWindow> self(this);
		// Commits that are not on GitHub yet (or no upstream at all) have to be pushed first.
		g.run({ QStringLiteral("rev-list"), QStringLiteral("--count"), QStringLiteral("@{u}..HEAD") }, [self, branch, compare](bool hasUpstream, const QString &out) {
			if (!self) {
				return;
			}
			const int ahead = out.trimmed().toInt();
			if (hasUpstream && ahead == 0) {
				QDesktopServices::openUrl(QUrl(compare));
				return;
			}
			const QString question = hasUpstream ? tr("%n commit(s) on %1 are not on GitHub yet. Push them and open the pull request page?", nullptr, ahead).arg(branch)
												 : tr("%1 is not on GitHub yet. Push it to origin and open the pull request page?").arg(branch);
			if (QMessageBox::question(self, tr("Create Pull Request"), question) != QMessageBox::Yes) {
				return;
			}
			QStringList args { QStringLiteral("push") };
			if (!hasUpstream) {
				args << QStringLiteral("-u") << QStringLiteral("origin") << branch;
			}
			self->notify(tr("Pushing %1…").arg(branch));
			GitService::instance().run(args, [self, compare](bool ok, const QString &pushOut) {
				if (!self) {
					return;
				}
				if (!ok) {
					self->notify(pushOut.trimmed(), Toast::Error);
					return;
				}
				QDesktopServices::openUrl(QUrl(compare));
			});
		}, true);
	});
}
