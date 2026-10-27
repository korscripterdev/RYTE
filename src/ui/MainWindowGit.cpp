// Git conveniences: what to do after a commit, a summary of what a pull brought, switching
// branches with local changes, what a push sends, recent and remote branches in the branch
// picker, stashes with their diff, explanations for failed sign-ins, a warning about changes
// left uncommitted for long, and progress of long Git operations in the status bar.
#include "ui/MainWindow.h"

#include "core/Env.h"
#include "core/Settings.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "editor/Languages.h"
#include "git/GitPanel.h"
#include "git/GitService.h"
#include "theme/ThemeManager.h"
#include "ui/CommandPalette.h"
#include "ui/MainWindowPanels.h"
#include "ui/Toast.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QSplitter>
#include <QUrl>
#include <QVBoxLayout>

namespace {

// Why a push / pull / fetch / clone could not sign in, and what to do about it.
struct AuthProblem
{
	QString explanation;
	QString fix;     // a command to copy, if one helps
	QString helpUrl;
};

AuthProblem authProblem(const QString &output)
{
	const QString o = output.toLower();
	if (o.contains(QLatin1String("permission denied (publickey)")) || o.contains(QLatin1String("no supported authentication methods"))) {
		return { MainWindow::tr("The server didn't accept an SSH key. This computer may have no SSH key yet, or the key isn't added to your account (GitHub › Settings › SSH and GPG keys)."),
			QStringLiteral("ssh-keygen -t ed25519 -C \"you@example.com\""), QStringLiteral("https://docs.github.com/authentication/connecting-to-github-with-ssh") };
	}
	if (o.contains(QLatin1String("host key verification failed"))) {
		return { MainWindow::tr("SSH doesn't know this server yet. Connect once in the terminal and answer \"yes\" to trust it."),
			QStringLiteral("ssh -T git@github.com"), QString() };
	}
	if (o.contains(QLatin1String("support for password authentication was removed")) || o.contains(QLatin1String("invalid username or password"))
		|| o.contains(QLatin1String("authentication failed"))) {
		return { MainWindow::tr("The password was refused. GitHub and most hosts need a personal access token (or GitHub CLI sign-in) instead of your account password; a saved token may also have expired."),
			QStringLiteral("gh auth login"), QStringLiteral("https://docs.github.com/authentication/keeping-your-account-and-data-secure/managing-your-personal-access-tokens") };
	}
	if (o.contains(QLatin1String("could not read username")) || o.contains(QLatin1String("terminal prompts disabled"))) {
		return { MainWindow::tr("Git needs a user name and token, but RYTE can't ask for them here. Sign in once in the terminal (or with GitHub CLI) so a credential helper remembers it."),
			QStringLiteral("gh auth login"), QString() };
	}
	if (o.contains(QLatin1String("the requested url returned error: 403")) || (o.contains(QLatin1String("permission to ")) && o.contains(QLatin1String("denied")))) {
		return { MainWindow::tr("Signed in, but this account may not write to the repository (403). Check that you are a collaborator, or that the token has the \"repo\" scope."),
			QString(), QString() };
	}
	if (o.contains(QLatin1String("repository not found"))) {
		return { MainWindow::tr("The repository wasn't found. Check the remote address, or sign in: private repositories look missing without access."),
			QStringLiteral("git remote -v"), QString() };
	}
	if (o.contains(QLatin1String("could not resolve host")) || o.contains(QLatin1String("network is unreachable")) || o.contains(QLatin1String("connection timed out"))) {
		return { MainWindow::tr("The server can't be reached. Check the network connection (or a proxy / VPN)."), QString(), QString() };
	}
	return {};
}

} // namespace

void MainWindow::wireGitFeatures()
{
	auto &git = GitService::instance();
	connect(&git, &GitService::committed, this, [this](const QString &subject) {
		if (Settings::stringValue("git.postCommitCommand") != QLatin1String("none") || !Settings::boolValue("git.suggestAfterCommit")) {
			notify(tr("Committed: %1").arg(subject), Toast::Success);
			return;
		}
		notify(tr("Committed: %1").arg(subject), Toast::Success,
			{ { tr("Push"), [this] { pushWithSummary(); } }, { tr("Sync"), [] { GitService::instance().pullThenPush(); } } });
	});
	connect(&git, &GitService::pulled, this, &MainWindow::showPullSummary);
	connect(&git, &GitService::checkoutBlocked, this, &MainWindow::resolveBlockedCheckout);
	connect(&git, &GitService::progress, this, [this](const QString &operation, int percent) {
		setProgress(QStringLiteral("git"), percent, tr("Git: %1").arg(operation));
	});
	connect(&git, &GitService::busyChanged, this, [this](bool busy) {
		if (busy) {
			beginProgress(QStringLiteral("git"), tr("Git…"));
		} else {
			endProgress(QStringLiteral("git"));
		}
	});
	connect(m_git, &GitPanel::pushRequested, this, &MainWindow::pushWithSummary);
}

void MainWindow::gitOperationFinished(const QString &op, bool ok, const QString &msg)
{
	// A successful commit ("[main 1a2b3c4] subject") is announced by committed() with its buttons.
	if (ok && op == GitService::tr("Commit") && msg.startsWith(QLatin1Char('['))) {
		return;
	}
	if (ok) {
		notify(QStringLiteral("%1: %2").arg(op, msg.isEmpty() ? tr("done") : msg), Toast::Success);
		return;
	}
	const AuthProblem problem = authProblem(msg);
	QList<Toast::Action> actions;
	if (!problem.fix.isEmpty()) {
		const QString fix = problem.fix;
		actions << Toast::Action { tr("Copy \"%1\"").arg(fix), [fix] { QApplication::clipboard()->setText(fix); } };
	}
	if (!problem.helpUrl.isEmpty()) {
		const QString url = problem.helpUrl;
		actions << Toast::Action { tr("How to Fix"), [url] { QDesktopServices::openUrl(QUrl(url)); } };
	}
	actions << Toast::Action { tr("Show Output"), [this] { showBottomTab(OutputTab); } };
	const QString detail = msg.isEmpty() ? tr("failed") : msg.section(QLatin1Char('\n'), -1).left(200);
	notify(problem.explanation.isEmpty() ? QStringLiteral("%1: %2").arg(op, detail) : QStringLiteral("%1: %2").arg(op, problem.explanation), Toast::Error, actions);
}

void MainWindow::showPullSummary(const QString &from, const QString &to)
{
	auto &git = GitService::instance();
	QPointer<MainWindow> self(this);
	git.run({ QStringLiteral("rev-list"), QStringLiteral("--count"), from + QStringLiteral("..") + to }, [self, from, to](bool, const QString &count) {
		if (!self) {
			return;
		}
		GitService::instance().run({ QStringLiteral("diff"), QStringLiteral("--name-only"), from, to }, [self, from, to, count](bool, const QString &names) {
			if (!self) {
				return;
			}
			const QStringList files = names.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
			const int commits = count.trimmed().toInt();
			self->notify(tr("Pulled %n commit(s)", nullptr, commits) + QStringLiteral(", ") + tr("%n file(s) changed", nullptr, int(files.size())), Toast::Success,
				{ { tr("Show Files"), [self, files, from] {
					if (!self) {
						return;
					}
					const QString root = GitService::instance().root();
					QList<PaletteItem> items;
					for (const QString &f : files) {
						const QString path = QDir(root).filePath(f);
						items << PaletteItem { QFileInfo(f).fileName(), QFileInfo(f).path() == QLatin1String(".") ? QString() : QFileInfo(f).path(),
							QStringLiteral("file"), [self, path, from] {
								if (!self) {
									return;
								}
								// Before the pull ↔ now.
								GitService::instance().showFile(from, path, [self, path](bool ok, QByteArray before) {
									if (!self) {
										return;
									}
									if (!ok || !QFileInfo::exists(path)) {
										self->openFile(path);
										return;
									}
									QFile now(path);
									if (!now.open(QIODevice::ReadOnly)) {
										self->openFile(path);
										return;
									}
									const QString name = QFileInfo(path).fileName();
									self->openDiff(tr("%1 (pulled changes)").arg(name), tr("%1 before the pull").arg(name), QString::fromUtf8(before), path, name,
										QString::fromUtf8(now.readAll()), true);
								});
							} };
					}
					self->m_palette->open(items, tr("Files changed by the pull"));
				} } });
		}, true);
	}, true);
}

void MainWindow::resolveBlockedCheckout(const QString &branch, const QString &message)
{
	QMessageBox box(QMessageBox::Question, tr("Switch to %1").arg(branch), tr("Your changes to some files would be overwritten by switching to %1.").arg(branch),
		QMessageBox::NoButton, this);
	QString files;
	for (const QString &line : message.split(QLatin1Char('\n'))) {
		if (line.startsWith(QLatin1Char('\t'))) {
			files += line.trimmed() + QLatin1Char('\n');
		}
	}
	box.setInformativeText(tr("Stash them (put them aside, bring them back later with Git: Pop Stash), or carry them over to %1.").arg(branch));
	if (!files.isEmpty()) {
		box.setDetailedText(files);
	}
	QPushButton *stash = box.addButton(tr("Stash and Switch"), QMessageBox::AcceptRole);
	QPushButton *carry = box.addButton(tr("Bring Changes Along"), QMessageBox::ActionRole);
	box.addButton(QMessageBox::Cancel);
	box.setDefaultButton(stash);
	box.exec();
	if (box.clickedButton() == stash) {
		GitService::instance().checkoutWith(branch, true);
	} else if (box.clickedButton() == carry) {
		GitService::instance().checkoutWith(branch, false);
	}
}

void MainWindow::pushWithSummary()
{
	auto &git = GitService::instance();
	if (!Settings::boolValue("git.showPushSummary")) {
		git.push();
		return;
	}
	QPointer<MainWindow> self(this);
	git.outgoing([self](QStringList commits, QString target) {
		if (!self) {
			return;
		}
		if (commits.isEmpty()) {
			GitService::instance().push(); // nothing new: push tells it (or sets the upstream)
			return;
		}
		QDialog dialog(self);
		dialog.setWindowTitle(tr("Push"));
		auto *layout = new QVBoxLayout(&dialog);
		auto *text = new QLabel(tr("Push %n commit(s) to %1?", nullptr, int(commits.size())).arg(target), &dialog);
		layout->addWidget(text);
		auto *list = new QListWidget(&dialog);
		for (const QString &c : commits) {
			auto *item = new QListWidgetItem(RYTE_THEME.icon(QStringLiteral("git")), c, list);
			item->setToolTip(c);
		}
		layout->addWidget(list, 1);
		auto *dontAsk = new QCheckBox(tr("Push without this summary from now on"), &dialog);
		layout->addWidget(dontAsk);
		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
		buttons->addButton(tr("Push"), QDialogButtonBox::AcceptRole)->setDefault(true);
		layout->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
		dialog.resize(460, qMin(420, 150 + int(commits.size()) * 22));
		if (dialog.exec() == QDialog::Accepted) {
			if (dontAsk->isChecked()) {
				Settings::setValue(QStringLiteral("git.showPushSummary"), false);
			}
			GitService::instance().push();
		}
	});
}

// The branch picker: recently used branches first, then remote branches to check out.
void MainWindow::checkoutPicker()
{
	QPointer<MainWindow> self(this);
	GitService::instance().branches([self](QStringList branches, QString current) {
		if (!self) {
			return;
		}
		GitService::instance().remoteOnlyBranches([self, branches, current](QStringList remotes) {
			if (!self) {
				return;
			}
			QList<PaletteItem> items;
			items << PaletteItem { tr("+ Create New Branch…"), QString(), QStringLiteral("plus"), [self] {
				if (!self) {
					return;
				}
				const QString name = self->askText(tr("Branch name"), QString());
				if (!name.trimmed().isEmpty()) {
					GitService::instance().checkout(name.trimmed(), true);
				}
			} };
			for (const QString &b : branches) {
				const QString name = b.trimmed();
				if (!name.isEmpty()) {
					items << PaletteItem { name, name == current ? tr("current") : QString(), QStringLiteral("branch"), [name] { GitService::instance().checkout(name); } };
				}
			}
			for (const QString &r : remotes) {
				items << PaletteItem { r, tr("remote branch: check out as %1").arg(r.section(QLatin1Char('/'), 1)), QStringLiteral("download"),
					[r] { GitService::instance().checkoutRemote(r); } };
			}
			self->m_palette->open(items, tr("Select a branch to checkout"));
		});
	});
}

// Stashes with their changes: pick one on the left, see the diff on the right.
void MainWindow::showStashes()
{
	QPointer<MainWindow> self(this);
	GitService::instance().stashList([self](QStringList stashes) {
		if (!self) {
			return;
		}
		if (stashes.isEmpty()) {
			self->notify(tr("There are no stashes"), Toast::Info);
			return;
		}
		auto *dialog = new QDialog(self);
		dialog->setAttribute(Qt::WA_DeleteOnClose);
		dialog->setWindowTitle(tr("Stashes"));
		auto *layout = new QVBoxLayout(dialog);
		auto *split = new QSplitter(Qt::Horizontal, dialog);
		auto *list = new QListWidget(split);
		auto *diff = new CodeEditor(split);
		diff->setLanguage(Languages::byId(QStringLiteral("diff")));
		diff->setReadOnly(true);
		diff->applyTheme();
		diff->applySettings();
		diff->setMinimapVisible(false);
		split->addWidget(list);
		split->addWidget(diff);
		split->setSizes({ 260, 640 });
		layout->addWidget(split, 1);
		for (const QString &s : stashes) {
			auto *item = new QListWidgetItem(s.section(QLatin1Char(':'), 1).trimmed(), list);
			item->setData(Qt::UserRole, s.section(QLatin1Char(':'), 0, 0));
			item->setToolTip(s);
		}
		auto *buttons = new QHBoxLayout;
		auto *apply = new QPushButton(tr("Apply"), dialog);
		auto *pop = new QPushButton(tr("Pop"), dialog);
		pop->setObjectName(QStringLiteral("Primary"));
		auto *drop = new QPushButton(RYTE_THEME.icon(QStringLiteral("trash")), tr("Drop"), dialog);
		auto *close = new QPushButton(tr("Close"), dialog);
		buttons->addWidget(apply);
		buttons->addWidget(pop);
		buttons->addWidget(drop);
		buttons->addStretch();
		buttons->addWidget(close);
		layout->addLayout(buttons);
		const auto current = [list] { return list->currentItem() ? list->currentItem()->data(Qt::UserRole).toString() : QString(); };
		QObject::connect(list, &QListWidget::currentRowChanged, dialog, [list, diff] {
			if (!list->currentItem()) {
				return;
			}
			const QString ref = list->currentItem()->data(Qt::UserRole).toString();
			QPointer<CodeEditor> target(diff);
			GitService::instance().run({ QStringLiteral("stash"), QStringLiteral("show"), QStringLiteral("-p"), QStringLiteral("--include-untracked"), ref },
				[target](bool ok, const QString &out) {
					if (target) {
						target->setPlainText(ok ? out : out.trimmed());
					}
				},
				true);
		});
		QObject::connect(apply, &QPushButton::clicked, dialog, [dialog, current] {
			GitService::instance().stashApply(current(), false);
			dialog->close();
		});
		QObject::connect(pop, &QPushButton::clicked, dialog, [dialog, current] {
			GitService::instance().stashApply(current(), true);
			dialog->close();
		});
		QObject::connect(drop, &QPushButton::clicked, dialog, [dialog, current] {
			if (QMessageBox::question(dialog, tr("Drop Stash"), tr("Delete %1 for good?").arg(current())) == QMessageBox::Yes) {
				GitService::instance().stashDrop(current());
				dialog->close();
			}
		});
		QObject::connect(close, &QPushButton::clicked, dialog, &QDialog::close);
		dialog->resize(960, 560);
		dialog->show();
		list->setCurrentRow(0);
	});
}

// Before closing: many changes that have waited long for a commit.
bool MainWindow::confirmUncommittedOnClose()
{
	auto &git = GitService::instance();
	const int threshold = Settings::intValue("git.warnUncommittedFiles");
	if (threshold <= 0 || !git.isRepository() || git.files().size() < threshold) {
		return true;
	}
	QProcess log;
	log.setWorkingDirectory(git.root());
	log.start(Env::findTool(QStringLiteral("git")), { QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--format=%ct") });
	log.waitForFinished(1500);
	const qint64 last = QString::fromUtf8(log.readAllStandardOutput()).trimmed().toLongLong();
	const qint64 days = last > 0 ? QDateTime::fromSecsSinceEpoch(last).daysTo(QDateTime::currentDateTime()) : 0;
	if (last > 0 && days < 1) {
		return true;
	}
	QMessageBox box(QMessageBox::Warning, tr("Uncommitted Changes"),
		last > 0 ? tr("%n file(s) have uncommitted changes, and the last commit was %1 day(s) ago.", nullptr, int(git.files().size())).arg(days)
				 : tr("%n file(s) have uncommitted changes and nothing is committed yet.", nullptr, int(git.files().size())),
		QMessageBox::NoButton, this);
	box.setInformativeText(tr("They stay on disk, but a commit keeps a version you can go back to."));
	QPushButton *commit = box.addButton(tr("Commit First"), QMessageBox::RejectRole);
	box.addButton(tr("Close Anyway"), QMessageBox::AcceptRole);
	QCheckBox dontAsk(tr("Don't warn me again"));
	box.setCheckBox(&dontAsk);
	box.exec();
	if (dontAsk.isChecked()) {
		Settings::setValue(QStringLiteral("git.warnUncommittedFiles"), 0);
	}
	if (box.clickedButton() == commit) {
		showSidePanel(GitPanelIndex);
		return false;
	}
	return true;
}
