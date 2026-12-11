// Dev containers: the open folder reopened in a Docker container described by its
// .devcontainer/devcontainer.json. The folder is mounted into the container, so files need no
// syncing; language servers, tasks, runs and terminals then start in the container (ExecTarget).

#include "ui/MainWindow.h"

#include "ai/AiCli.h"
#include "core/Env.h"
#include "docker/DevContainer.h"
#include "docker/Docker.h"
#include "remote/ExecTarget.h"
#include "terminal/TerminalPanel.h"
#include "ui/MainWindowPanels.h"
#include "ui/Toast.h"

#include <QDir>
#include <QFile>
#include <QPointer>
#include <QProcess>

namespace {

// Runs docker with its output going to the Output panel line by line, then calls `done`.
void runDocker(MainWindow *window, const QString &docker, const QStringList &args, std::function<void(int code, const QString &out)> done,
	std::function<void(const QString &)> output)
{
	auto *process = new QProcess(window);
	process->setProcessChannelMode(QProcess::MergedChannels);
	auto *all = new QString;
	QObject::connect(process, &QProcess::readyRead, process, [process, all, output] {
		const QString text = QString::fromUtf8(process->readAll());
		*all += text;
		for (const QString &line : text.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) output(line.trimmed());
	});
	QObject::connect(process, &QProcess::finished, process, [process, all, done](int code, QProcess::ExitStatus status) {
		const QString out = *all;
		delete all;
		process->deleteLater();
		done(status == QProcess::NormalExit ? code : -1, out);
	});
	QObject::connect(process, &QProcess::errorOccurred, process, [process, all, done](QProcess::ProcessError e) {
		if (e != QProcess::FailedToStart) return;
		const QString why = process->errorString();
		delete all;
		process->deleteLater();
		done(-1, why);
	});
	process->start(docker, args);
}

} // namespace

bool MainWindow::loadDevContainer(DevContainer::Config *config, QString *docker, bool quiet)
{
	if (m_root.isEmpty()) {
		if (!quiet) notify(tr("Open a folder first."), Toast::Warning);
		return false;
	}
	*docker = Docker::findTool();
	const QString file = DevContainer::configFile(m_root);
	if (file.isEmpty() || docker->isEmpty()) {
		if (!quiet) {
			notify(file.isEmpty() ? tr("This folder has no .devcontainer/devcontainer.json.") : tr("Docker was not found. Install Docker Desktop, OrbStack or Colima."),
				Toast::Warning);
		}
		return false;
	}
	QFile f(file);
	QString error;
	if (!f.open(QIODevice::ReadOnly) || !DevContainer::parse(f.readAll(), m_root, file, config, &error)) {
		if (!quiet) notify(error.isEmpty() ? f.errorString() : error, Toast::Error);
		return false;
	}
	return true;
}

void MainWindow::attachDevContainer(const DevContainer::Config &config, const QString &docker)
{
	ExecTarget::Target t;
	t.kind = ExecTarget::Target::Container;
	t.container = DevContainer::containerName(m_root);
	t.label = config.name.isEmpty() ? t.container : config.name;
	t.localRoot = QDir::cleanPath(m_root);
	t.remoteRoot = config.workspaceFolder;
	t.program = docker;
	t.base = DevContainer::execOptions(config);
	ExecTarget::setContainer(m_root, t);
	restartLanguageServersForTarget();
	updateStatus();
}

void MainWindow::reopenInContainer(bool rebuild)
{
	DevContainer::Config config;
	QString docker;
	if (!loadDevContainer(&config, &docker, false)) return;
	const QString folder = m_root;
	const QString name = DevContainer::containerName(folder);
	QPointer<MainWindow> self(this);
	const auto out = [self](const QString &line) { if (self) self->appendOutput(line); };
	showBottomTab(OutputTab);
	appendOutput(tr("Dev container: %1 (%2)").arg(config.name.isEmpty() ? name : config.name, DevContainer::configFile(folder)));
	notify(rebuild ? tr("Rebuilding the dev container…") : tr("Opening the folder in its dev container…"));

	// Each step checks the window is still on the same folder.
	const auto fail = [self](const QString &what, const QString &output) {
		if (!self) return;
		self->notify(tr("%1 failed. See Output for docker's messages.").arg(what), Toast::Error);
		if (!output.isEmpty()) self->appendOutput(output.trimmed().right(4000));
	};
	const auto attach = [self, folder, config, docker] {
		if (!self || QDir::cleanPath(self->m_root) != QDir::cleanPath(folder)) return;
		self->attachDevContainer(config, docker);
		self->notify(tr("Reopened in the dev container. Language servers, tasks, runs and Dev Container: Open Terminal now run in it."));
	};
	const auto postCreate = [self, folder, config, docker, attach, out, fail] {
		if (!self) return;
		if (config.postCreateCommand.isEmpty()) {
			attach();
			return;
		}
		self->appendOutput(QStringLiteral("$ ") + config.postCreateCommand);
		QStringList args { QStringLiteral("exec") };
		args << DevContainer::execOptions(config) << QStringLiteral("-w") << config.workspaceFolder << DevContainer::containerName(folder)
			 << QStringLiteral("sh") << QStringLiteral("-lc") << config.postCreateCommand;
		runDocker(self, docker, args, [self, attach](int code, const QString &) {
			if (self && code != 0) self->notify(tr("postCreateCommand failed (exit code %1); the container is open anyway.").arg(code), Toast::Warning);
			attach();
		}, out);
	};
	const auto create = [self, folder, config, docker, postCreate, out, fail] {
		if (!self) return;
		const auto start = [self, folder, config, docker, postCreate, out, fail](const QString &image) {
			runDocker(self, docker, DevContainer::runArguments(config, folder, image), [postCreate, fail](int code, const QString &output) {
				if (code != 0) fail(tr("Starting the container"), output);
				else postCreate();
			}, out);
		};
		if (config.dockerfile.isEmpty()) {
			start(config.image);
			return;
		}
		runDocker(self, docker, DevContainer::buildArguments(config, folder), [start, folder, fail](int code, const QString &output) {
			if (code != 0) fail(tr("Building the image"), output);
			else start(DevContainer::imageTag(folder));
		}, out);
	};
	runDocker(this, docker, { QStringLiteral("inspect"), QStringLiteral("-f"), QStringLiteral("{{.State.Running}}"), name },
		[self, docker, name, rebuild, attach, create, out, fail](int code, const QString &state) {
			if (!self) return;
			if (code != 0) { // no such container yet
				create();
			} else if (rebuild) {
				runDocker(self, docker, { QStringLiteral("rm"), QStringLiteral("-f"), name }, [create, fail](int c, const QString &o) {
					if (c != 0) fail(tr("Removing the old container"), o);
					else create();
				}, out);
			} else if (state.trimmed() == QLatin1String("true")) {
				attach();
			} else {
				runDocker(self, docker, { QStringLiteral("start"), name }, [attach, fail](int c, const QString &o) {
					if (c != 0) fail(tr("Starting the container"), o);
					else attach();
				}, out);
			}
		}, [](const QString &) {});
}

void MainWindow::reopenLocally()
{
	const ExecTarget::Target t = ExecTarget::forFolder(m_root);
	if (t.kind != ExecTarget::Target::Container) {
		notify(tr("The folder is not open in a dev container."), Toast::Warning);
		return;
	}
	ExecTarget::setContainer(m_root, {});
	restartLanguageServersForTarget();
	updateStatus();
	// The container is stopped, not removed: reopening it later is quick and keeps what was installed in it.
	QPointer<MainWindow> self(this);
	runDocker(this, t.program, { QStringLiteral("stop"), t.container }, [self](int, const QString &) {}, [](const QString &) {});
	notify(tr("Reopened locally. The dev container was stopped; Dev Container: Reopen in Container starts it again."));
}

void MainWindow::openContainerTerminal()
{
	const ExecTarget::Target t = ExecTarget::forFolder(m_root);
	if (t.kind != ExecTarget::Target::Container) {
		notify(tr("Run Dev Container: Reopen in Container first."), Toast::Warning);
		return;
	}
	QString program;
	QStringList args;
	t.command(QStringLiteral("if command -v bash >/dev/null 2>&1; then exec bash -l; else exec sh -l; fi"), m_root, true, &program, &args);
	m_terminal->runInNewTerminal(AiCli::shellCommand(program, args, Env::isWindows()), m_root, t.label);
	showBottomTab(TerminalTab);
}

void MainWindow::reattachDevContainer()
{
	// A container started for this folder earlier (in another session) is used again without asking.
	DevContainer::Config config;
	QString docker;
	if (ExecTarget::forFolder(m_root).kind == ExecTarget::Target::Container || !loadDevContainer(&config, &docker, true)) return;
	const QString folder = m_root;
	QPointer<MainWindow> self(this);
	runDocker(this, docker, { QStringLiteral("inspect"), QStringLiteral("-f"), QStringLiteral("{{.State.Running}}"), DevContainer::containerName(folder) },
		[self, folder, config, docker](int code, const QString &state) {
			if (!self || code != 0 || state.trimmed() != QLatin1String("true") || QDir::cleanPath(self->m_root) != QDir::cleanPath(folder)) return;
			self->attachDevContainer(config, docker);
			self->notify(tr("This folder's dev container is running, so its tools run in it. Dev Container: Reopen Locally switches back."));
		}, [](const QString &) {});
}
