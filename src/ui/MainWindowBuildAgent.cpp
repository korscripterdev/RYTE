// Build Agent: builds the project, and while it fails hands the errors to the AI chat, waits for
// its answer (it edits files with its tools, asking as Settings › AI › Permissions say) and
// builds again, up to kRounds times.
#include "ui/MainWindow.h"

#include "ai/AiChatPanel.h"
#include "core/Env.h"
#include "core/ProblemMatchers.h"
#include "core/Settings.h"
#include "project/ProjectTools.h"
#include "ui/MainWindowPanels.h"
#include "ui/Toast.h"

#include <QDir>
#include <QPlainTextEdit>
#include <QProcess>

namespace {
constexpr int kRounds = 3;
}

void MainWindow::startBuildAgent()
{
	if (m_buildAgentProcess || m_buildAgentRound > 0) {
		notify(tr("The Build Agent is already working."), Toast::Info);
		return;
	}
	if (m_root.isEmpty() || ProjectTools::commandFor(m_root, ProjectTools::Action::Build).isEmpty()) {
		notify(tr("No build system detected in this folder"), Toast::Warning);
		return;
	}
	m_buildAgentRound = 1;
	buildAgentStep();
}

void MainWindow::stopBuildAgent(const QString &why, Toast::Kind kind)
{
	disconnect(m_buildAgentWait);
	if (m_buildAgentProcess) {
		QProcess *p = m_buildAgentProcess;
		m_buildAgentProcess = nullptr;
		p->disconnect(this);
		p->kill();
		p->deleteLater();
	}
	m_buildAgentRound = 0;
	appendOutput(tr("Build Agent: %1").arg(why));
	notify(why, kind);
}

void MainWindow::buildAgentStep()
{
	saveAll();
	QString cwd;
	const QString command = ProjectTools::commandFor(m_root, ProjectTools::Action::Build, &cwd);
	if (cwd.isEmpty()) cwd = m_root;
	appendOutput(tr("Build Agent: building (round %1 of %2): %3").arg(m_buildAgentRound).arg(kRounds).arg(command));
	showBottomTab(OutputTab);
	auto *p = new QProcess(this);
	m_buildAgentProcess = p;
	p->setWorkingDirectory(cwd);
	p->setProcessEnvironment(Env::programEnvironment());
	p->setProcessChannelMode(QProcess::MergedChannels);
	auto output = std::make_shared<QString>();
	connect(p, &QProcess::readyReadStandardOutput, this, [this, p, output] {
		const QString chunk = QString::fromUtf8(p->readAllStandardOutput());
		*output += chunk;
		m_output->moveCursor(QTextCursor::End);
		m_output->insertPlainText(chunk);
	});
	connect(p, &QProcess::finished, this, [this, p, output, command, cwd](int code, QProcess::ExitStatus status) {
		m_buildAgentProcess = nullptr;
		p->deleteLater();
		if (status == QProcess::NormalExit && code == 0) {
			stopBuildAgent(m_buildAgentRound == 1 ? tr("The build passes.") : tr("The build passes after %n AI fix(es).", nullptr, m_buildAgentRound - 1), Toast::Success);
			return;
		}
		if (m_buildAgentRound > kRounds) {
			stopBuildAgent(tr("The build still fails after %1 AI fixes; stopped. The errors are in Output and Problems.").arg(kRounds), Toast::Error);
			return;
		}
		// The errors the problem matchers find, or the end of the output when they find none.
		QStringList errors;
		for (const ProblemMatchers::Problem &pr : ProblemMatchers::match(ProblemMatchers::autoDetect(), *output, cwd)) {
			if (pr.diagnostic.severity == 1 && errors.size() < 40) {
				errors << QStringLiteral("%1:%2:%3: %4").arg(QDir(m_root).relativeFilePath(pr.path)).arg(pr.diagnostic.line + 1).arg(pr.diagnostic.character + 1).arg(pr.diagnostic.message);
			}
		}
		const QString details = errors.isEmpty() ? output->right(6000) : errors.join(QLatin1Char('\n'));
		if (!Settings::boolValue("ai.enabled") || !m_aiPanel) {
			stopBuildAgent(tr("AI features are turned off in Settings › AI."), Toast::Warning);
			return;
		}
		showSidePanel(m_aiPanelIndex);
		m_aiPanel->ask(tr("Build Agent, round %1 of %2: the build command `%3` failed (exit code %4). Fix the cause in the project's files with your tools; "
						  "change only what the errors need. RYTE builds again when you finish.\n\n```\n%5\n```")
				.arg(m_buildAgentRound).arg(kRounds).arg(command).arg(code).arg(details));
		if (!m_aiPanel->isWorking()) { // no model chosen, no key, an agent busy…
			stopBuildAgent(tr("The AI chat could not start; see the chat panel."), Toast::Warning);
			return;
		}
		m_buildAgentWait = connect(m_aiPanel, &AiChatPanel::turnFinished, this, [this] {
			disconnect(m_buildAgentWait);
			if (m_buildAgentRound == 0) return; // stopped meanwhile
			++m_buildAgentRound;
			buildAgentStep();
		});
	});
	p->start(Env::isWindows() ? QStringLiteral("cmd.exe") : QStringLiteral("/bin/sh"),
		Env::isWindows() ? QStringList { QStringLiteral("/c"), command } : QStringList { QStringLiteral("-c"), command });
}
