#include "terminal/TerminalWidget.h"

#include "core/Env.h"
#include "core/Settings.h"
#include "python/PythonEnv.h"
#include "terminal/Pty.h"
#include "terminal/SimpleTerminal.h"
#include "terminal/TerminalView.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

namespace {

// Shell integration scripts. They load the user's own startup files first and
// then report the prompt, running commands, exit codes and the current folder
// with OSC 633 sequences (the same ones VS Code uses).
const char *const kZshEnv = R"RYTE(# RYTE shell integration (zsh)
RYTE_ZDOTDIR="$ZDOTDIR"
ZDOTDIR="${RYTE_USER_ZDOTDIR:-$HOME}"
[[ -f "$ZDOTDIR/.zshenv" ]] && builtin source "$ZDOTDIR/.zshenv"
RYTE_USER_ZDOTDIR="$ZDOTDIR"
ZDOTDIR="$RYTE_ZDOTDIR"
)RYTE";

const char *const kZshProfile = R"RYTE(ZDOTDIR="$RYTE_USER_ZDOTDIR"
[[ -f "$ZDOTDIR/.zprofile" ]] && builtin source "$ZDOTDIR/.zprofile"
ZDOTDIR="$RYTE_ZDOTDIR"
)RYTE";

const char *const kZshRc = R"RYTE(# /etc/zshrc put the history next to these files; keep it in the user's folder.
if [[ "$HISTFILE" == "$RYTE_ZDOTDIR/.zsh_history" ]]; then HISTFILE="$RYTE_USER_ZDOTDIR/.zsh_history"; fi
ZDOTDIR="$RYTE_USER_ZDOTDIR"
[[ -f "$ZDOTDIR/.zshrc" ]] && builtin source "$ZDOTDIR/.zshrc"
ZDOTDIR="$RYTE_ZDOTDIR"
__ryte_ran=""
__ryte_precmd() {
	local code=$?
	if [[ -n "$__ryte_ran" ]]; then builtin printf '\e]633;D;%s\a' "$code"; fi
	__ryte_ran=""
	builtin printf '\e]633;P;Cwd=%s\a\e]633;A\a' "$PWD"
}
__ryte_preexec() {
	__ryte_ran=1
	builtin printf '\e]633;E;%s\a\e]633;C\a' "${1//[$'\n\a\e']/ }"
}
autoload -Uz add-zsh-hook
add-zsh-hook precmd __ryte_precmd
add-zsh-hook preexec __ryte_preexec
[[ -o login ]] || ZDOTDIR="$RYTE_USER_ZDOTDIR"
)RYTE";

const char *const kZshLogin = R"RYTE(ZDOTDIR="$RYTE_USER_ZDOTDIR"
[[ -f "$ZDOTDIR/.zlogin" ]] && builtin source "$ZDOTDIR/.zlogin"
)RYTE";

const char *const kBash = R"RYTE(# RYTE shell integration (bash)
if [ -n "$RYTE_LOGIN" ]; then
	[ -f /etc/profile ] && . /etc/profile
	if [ -f ~/.bash_profile ]; then . ~/.bash_profile
	elif [ -f ~/.bash_login ]; then . ~/.bash_login
	elif [ -f ~/.profile ]; then . ~/.profile
	fi
else
	[ -f ~/.bashrc ] && . ~/.bashrc
fi
unset RYTE_LOGIN
__ryte_prompt() {
	local code=$?
	if [ -n "$__ryte_ran" ]; then printf '\e]633;D;%s\a' "$code"; fi
	__ryte_ran=""
	printf '\e]633;P;Cwd=%s\a\e]633;A\a' "$PWD"
}
__ryte_preexec() {
	if [ -z "$__ryte_in_prompt" ] && [ -z "$__ryte_ran" ] && [ "$BASH_COMMAND" != "__ryte_prompt" ]; then
		__ryte_ran=1
		printf '\e]633;C\a'
	fi
}
trap '__ryte_preexec' DEBUG
PROMPT_COMMAND="__ryte_in_prompt=1; __ryte_prompt; ${PROMPT_COMMAND:+$PROMPT_COMMAND;} __ryte_in_prompt="
)RYTE";

const char *const kPowerShell = R"RYTE(# RYTE shell integration (PowerShell)
$Global:__RyteOriginalPrompt = $function:Prompt
$Global:__RyteFirst = $true
function Global:Prompt() {
	$code = if ($?) { 0 } else { if ($LASTEXITCODE) { $LASTEXITCODE } else { 1 } }
	$e = [char]27; $a = [char]7
	$out = ""
	if (-not $Global:__RyteFirst) { $out += "$e]633;D;$code$a" }
	$Global:__RyteFirst = $false
	$out += "$e]633;P;Cwd=$($ExecutionContext.SessionState.Path.CurrentLocation.ProviderPath)$a$e]633;A$a"
	$out += & $Global:__RyteOriginalPrompt
	$out += "$e]633;B$a"
	return $out
}
if (Get-Module -Name PSReadLine) {
	Set-PSReadLineKeyHandler -Chord Enter -ScriptBlock {
		[Microsoft.PowerShell.PSConsoleReadLine]::AcceptLine()
		[Console]::Write("$([char]27)]633;C$([char]7)")
	}
}
try { [Console]::OutputEncoding = [Text.Encoding]::UTF8 } catch {}
)RYTE";

QString integrationDir()
{
	const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/shell-integration");
	QDir().mkpath(dir + QStringLiteral("/zsh"));
	auto write = [](const QString &path, const char *content) {
		QFile f(path);
		const QByteArray data(content);
		if (f.open(QIODevice::ReadOnly) && f.readAll() == data) {
			return;
		}
		f.close();
		if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
			f.write(data);
		}
	};
	write(dir + QStringLiteral("/zsh/.zshenv"), kZshEnv);
	write(dir + QStringLiteral("/zsh/.zprofile"), kZshProfile);
	write(dir + QStringLiteral("/zsh/.zshrc"), kZshRc);
	write(dir + QStringLiteral("/zsh/.zlogin"), kZshLogin);
	write(dir + QStringLiteral("/bash.sh"), kBash);
	write(dir + QStringLiteral("/powershell.ps1"), kPowerShell);
	return dir;
}

QProcessEnvironment terminalEnvironment()
{
	QProcessEnvironment env = Env::environment();
	env.insert(QStringLiteral("TERM"), QStringLiteral("xterm-256color"));
	env.insert(QStringLiteral("COLORTERM"), QStringLiteral("truecolor"));
	env.insert(QStringLiteral("TERM_PROGRAM"), QStringLiteral("RYTE"));
	env.insert(QStringLiteral("TERM_PROGRAM_VERSION"), QStringLiteral(RYTE_VERSION));
	const auto isUtf8 = [](const QString &value) { return value.contains(QLatin1String("UTF-8"), Qt::CaseInsensitive) || value.contains(QLatin1String("utf8"), Qt::CaseInsensitive); };
	const QString effective = !env.value(QStringLiteral("LC_ALL")).isEmpty() ? env.value(QStringLiteral("LC_ALL"))
		: !env.value(QStringLiteral("LC_CTYPE")).isEmpty()                    ? env.value(QStringLiteral("LC_CTYPE"))
																			  : env.value(QStringLiteral("LANG"));
	if (!Env::isWindows() && !isUtf8(effective)) {
		// GUI apps on macOS start without a locale (or with "C"); then shells and vim mangle Korean text.
		env.remove(QStringLiteral("LC_ALL"));
		env.remove(QStringLiteral("LC_CTYPE"));
		// The system name can be a combination the OS has no locale for (e.g. en_KR).
		QStringList candidates { QLocale::system().name() };
		for (const QString &ui : QLocale::system().uiLanguages()) {
			candidates << QString(ui).replace(QLatin1Char('-'), QLatin1Char('_'));
		}
		candidates << QStringLiteral("en_US");
		QString name = QStringLiteral("en_US");
		for (const QString &c : std::as_const(candidates)) {
			if (c.contains(QLatin1Char('_')) && (QDir(QStringLiteral("/usr/share/locale/%1.UTF-8").arg(c)).exists() || QDir(QStringLiteral("/usr/lib/locale/%1.utf8").arg(c)).exists())) {
				name = c;
				break;
			}
		}
		env.insert(QStringLiteral("LANG"), name + QStringLiteral(".UTF-8"));
	}
	if (Settings::boolValue("terminal.integrated.forceColor")) {
		env.insert(QStringLiteral("FORCE_COLOR"), QStringLiteral("1"));
		env.insert(QStringLiteral("CLICOLOR"), QStringLiteral("1"));
	}
	env.insert(QStringLiteral("PYTHONUNBUFFERED"), QStringLiteral("1"));
	if (Settings::boolValue("terminal.integrated.utf8")) {
		env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
		env.insert(QStringLiteral("PYTHONUTF8"), QStringLiteral("1"));
	}
	if (Settings::boolValue("python.terminal.activateEnvironment")) {
		PythonEnv::activate(env, PythonEnv::interpreter());
	}
	for (const QString &entry : Settings::listValue("terminal.integrated.env")) {
		const qsizetype eq = entry.indexOf(QLatin1Char('='));
		if (eq > 0) {
			env.insert(entry.left(eq).trimmed(), entry.mid(eq + 1));
		}
	}
	// Variables of the RYTE process that would confuse a nested shell.
	env.remove(QStringLiteral("RYTE_TEST_SCRIPT"));
	return env;
}

#ifdef Q_OS_WIN
QString windowsShell()
{
	const QString setting = Settings::stringValue("terminal.integrated.shell");
	if (!setting.isEmpty()) {
		return setting;
	}
	const QString pwsh = Env::findTool(QStringLiteral("pwsh"));
	return pwsh.isEmpty() ? QStringLiteral("powershell.exe") : pwsh;
}
#endif

} // namespace

TerminalWidget::TerminalWidget(QWidget *parent)
	: QWidget(parent)
	, m_cwd(QDir::homePath())
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 4, 2, 4);
	layout->setSpacing(0);
	const QString startDir = Settings::stringValue("terminal.integrated.cwd");
	if (!startDir.isEmpty() && QDir(startDir).exists()) {
		m_cwd = QDir::cleanPath(startDir);
	}

	if (Settings::stringValue("terminal.integrated.mode") == QLatin1String("simple") || !Pty::isSupported()) {
		m_simple = new SimpleTerminal(this);
		m_simple->setWorkingDirectory(m_cwd);
		layout->addWidget(m_simple);
		connect(m_simple, &SimpleTerminal::commandFinished, this, [this](const QString &command, int code) {
			m_lastOutput = m_simple->lastCommandOutput();
			emit commandFinished(command, code);
		});
		return;
	}

	m_view = new TerminalView(this);
	m_view->setAttached(false);
	m_view->setWorkingDirectory(m_cwd);
	layout->addWidget(m_view);
	setFocusProxy(m_view);

	connect(m_view, &TerminalView::input, this, [this](const QByteArray &data) {
		if (m_pty) {
			m_pty->write(data);
		}
	});
	connect(m_view, &TerminalView::sizeChanged, this, [this](int cols, int rows) {
		if (m_pty) {
			m_pty->resize(cols, rows);
		}
	});
	connect(m_view, &TerminalView::keyPressedWhenIdle, this, [this] {
		// A finished command's terminal turns into a shell on the next key.
		if (!m_pty) {
			startShell();
		}
	});
	connect(m_view, &TerminalView::titleChanged, this, [this](const QString &title) {
		m_title = title;
		emit titleChanged(title);
	});
	connect(m_view, &TerminalView::workingDirectoryChanged, this, [this](const QString &dir) {
		if (QDir(dir).exists()) {
			m_cwd = dir;
		}
	});
	connect(m_view, &TerminalView::shellMark, this, [this](char kind, const QString &data) {
		switch (kind) {
		case 'E':
			m_shellCommand = data;
			break;
		case 'C':
			m_shellRunning = true;
			m_outputStart = m_view->cursorLine();
			m_timer.start();
			break;
		case 'D':
			if (m_shellRunning) {
				m_shellRunning = false;
				m_lastOutput = captureOutput();
				emit commandFinished(m_shellCommand, data.toInt());
			}
			m_shellCommand.clear();
			break;
		default:
			break;
		}
	});
	connect(m_view, &TerminalView::openFileRequested, this, &TerminalWidget::openFileRequested);
	connect(m_view, &TerminalView::openUrlRequested, this, &TerminalWidget::openUrlRequested);
	connect(m_view, &TerminalView::contextMenuRequested, this, &TerminalWidget::showContextMenu);
}

TerminalWidget::~TerminalWidget()
{
	delete m_pty;
}

void TerminalWidget::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	// New terminals start a shell once they are on screen, unless a command was queued for them.
	if (m_view && m_session == Session::None && !m_reservedForCommand) {
		QTimer::singleShot(0, this, [this] {
			if (m_session == Session::None && !m_reservedForCommand && isVisible()) {
				startShell();
			}
		});
	}
}

void TerminalWidget::setWorkingDirectory(const QString &dir)
{
	if (m_simple) {
		m_simple->setWorkingDirectory(dir);
		return;
	}
	if (!dir.isEmpty() && QDir(dir).exists()) {
		m_cwd = QDir::cleanPath(dir);
		if (m_session != Session::Shell) {
			m_view->setWorkingDirectory(m_cwd);
		}
	}
}

QString TerminalWidget::workingDirectory() const
{
	return m_simple ? m_simple->workingDirectory() : m_cwd;
}

bool TerminalWidget::isBusy() const
{
	if (m_simple) {
		return m_simple->isBusy();
	}
	if (!m_pty || !m_pty->isRunning()) {
		return false;
	}
	if (m_session == Session::Command) {
		return true;
	}
	return m_shellRunning || m_pty->hasForegroundJob();
}

bool TerminalWidget::canRunCommand() const
{
	if (m_simple) {
		return !m_simple->isBusy();
	}
	return !m_pty || !m_pty->isRunning();
}

QString TerminalWidget::currentCommand() const
{
	if (m_simple) {
		return m_simple->currentCommand();
	}
	if (m_session == Session::Command && m_pty && m_pty->isRunning()) {
		return m_command;
	}
	return m_shellRunning ? m_shellCommand : QString();
}

void TerminalWidget::focusInput()
{
	if (m_simple) {
		m_simple->focusInput();
		return;
	}
	if (m_session == Session::None && !m_reservedForCommand) {
		startShell();
	}
	m_view->setFocus();
}

void TerminalWidget::clear()
{
	if (m_simple) {
		m_simple->clear();
		return;
	}
	m_view->clearAll();
	if (m_session == Session::Shell && m_pty && !isBusy()) {
		m_pty->write(QByteArrayLiteral("\x0c")); // let the shell draw its prompt again
	}
}

void TerminalWidget::stop()
{
	if (m_simple) {
		m_simple->stop();
		return;
	}
	if (!m_pty || !m_pty->isRunning()) {
		return;
	}
	if (m_session == Session::Command) {
		if (Settings::boolValue("terminal.integrated.confirmOnStop")
			&& QMessageBox::question(this, tr("Stop"), tr("Stop '%1'?").arg(m_command)) != QMessageBox::Yes) {
			return;
		}
		m_pty->terminate();
	} else {
		m_pty->write(QByteArrayLiteral("\x03"));
	}
}

bool TerminalWidget::sendInput(const QString &text)
{
	if (m_simple) {
		return m_simple->sendInput(text);
	}
	if (!m_pty || !m_pty->isRunning()) {
		return false;
	}
	QString data = text;
	data.replace(QLatin1String("\r\n"), QLatin1String("\r")).replace(QLatin1Char('\n'), QLatin1Char('\r'));
	m_pty->write(data.toUtf8());
	return true;
}

void TerminalWidget::startShell()
{
	if (m_simple) {
		return;
	}
	m_reservedForCommand = false;
	startSession(Session::Shell, QString());
}

void TerminalWidget::runCommand(const QString &command, const QString &cwd)
{
	if (m_simple) {
		m_simple->runCommand(command, cwd);
		return;
	}
	if (!cwd.isEmpty() && QDir(cwd).exists()) {
		m_cwd = QDir::cleanPath(cwd);
		m_view->setWorkingDirectory(m_cwd);
	}
	if (m_pty && m_pty->isRunning()) {
		if (m_session == Session::Shell && !isBusy()) {
			// Type it into the idle shell (the panel normally gives commands their own terminal).
			QString line = command;
			if (!cwd.isEmpty()) {
				line = (Env::isWindows() ? QStringLiteral("cd \"%1\"; ") : QStringLiteral("cd '%1' && ")).arg(QDir::toNativeSeparators(m_cwd)) + command;
			}
			m_pty->write(line.toUtf8() + "\r");
			return;
		}
		m_pty->terminate();
		delete m_pty;
		m_pty = nullptr;
	}
	m_reservedForCommand = true;
	startSession(Session::Command, command);
}

bool TerminalWidget::startSession(Session kind, const QString &command)
{
	delete m_pty;
	m_pty = new Pty(this);
	const QProcessEnvironment baseEnv = terminalEnvironment();
	QProcessEnvironment env = baseEnv;
	QString program;
	QStringList args;
	const QString shellSetting = Settings::stringValue("terminal.integrated.shell");
	const QStringList shellArgs = Settings::listValue("terminal.integrated.shellArgs");
	const bool integration = Settings::boolValue("terminal.integrated.shellIntegration.enabled");

	if (kind == Session::Command) {
#ifdef Q_OS_WIN
		const bool powershell = shellSetting.contains(QLatin1String("powershell"), Qt::CaseInsensitive) || shellSetting.contains(QLatin1String("pwsh"), Qt::CaseInsensitive);
		const bool cmd = shellSetting.isEmpty() || shellSetting.endsWith(QLatin1String("cmd.exe"), Qt::CaseInsensitive) || shellSetting.compare(QLatin1String("cmd"), Qt::CaseInsensitive) == 0;
		if (powershell) {
			program = shellSetting;
			args = (shellArgs.isEmpty() ? QStringList { QStringLiteral("-NoLogo"), QStringLiteral("-NoProfile") } : shellArgs)
				+ QStringList { QStringLiteral("-Command"), QStringLiteral("[Console]::OutputEncoding=[Text.Encoding]::UTF8; ") + command };
		} else if (cmd) {
			program = QStringLiteral("cmd.exe");
			const QString flags = shellArgs.isEmpty() ? QStringLiteral("/d") : shellArgs.join(QLatin1Char(' '));
			args = { QString(QChar(1)) + QStringLiteral("%1 /s /c \"chcp 65001 >nul & %2\"").arg(flags, command) };
		} else {
			program = shellSetting;
			args = (shellArgs.isEmpty() ? QStringList { QStringLiteral("-c") } : shellArgs) + QStringList { command };
		}
#else
		program = shellSetting.isEmpty() ? Env::defaultShell() : shellSetting;
		args = (shellArgs.isEmpty() ? QStringList { QStringLiteral("-lc") } : shellArgs) + QStringList { command };
#endif
	} else {
#ifdef Q_OS_WIN
		program = windowsShell();
		args = shellArgs;
		const QString name = QFileInfo(program).baseName().toLower();
		if (integration && (name == QLatin1String("pwsh") || name == QLatin1String("powershell")) && shellArgs.isEmpty()) {
			const QString script = integrationDir() + QStringLiteral("/powershell.ps1");
			args = { QStringLiteral("-NoLogo"), QStringLiteral("-NoExit"), QStringLiteral("-Command"), QStringLiteral(". '%1'").arg(QDir::toNativeSeparators(script)) };
		} else if (name == QLatin1String("cmd") && shellArgs.isEmpty()) {
			args = { QStringLiteral("/k"), QStringLiteral("chcp 65001 >nul") };
		}
#else
		program = shellSetting.isEmpty() ? Env::defaultShell() : shellSetting;
		const QString name = QFileInfo(program).fileName();
		const bool login = Env::isMac() || Settings::boolValue("terminal.integrated.loginShell");
		args = shellArgs;
		if (integration && shellArgs.isEmpty() && name == QLatin1String("zsh")) {
			const QString dir = integrationDir();
			const QString userDir = baseEnv.value(QStringLiteral("ZDOTDIR"));
			if (!userDir.isEmpty()) {
				env.insert(QStringLiteral("RYTE_USER_ZDOTDIR"), userDir);
			}
			env.insert(QStringLiteral("ZDOTDIR"), dir + QStringLiteral("/zsh"));
			args = login ? QStringList { QStringLiteral("-l") } : QStringList { QStringLiteral("-i") };
		} else if (integration && shellArgs.isEmpty() && name == QLatin1String("bash")) {
			if (login) {
				env.insert(QStringLiteral("RYTE_LOGIN"), QStringLiteral("1"));
			}
			args = { QStringLiteral("--init-file"), integrationDir() + QStringLiteral("/bash.sh"), QStringLiteral("-i") };
		} else if (shellArgs.isEmpty() && login) {
			args = { QStringLiteral("-l") };
		}
#endif
	}

	m_session = kind;
	m_command = command;
	m_shellRunning = false;
	m_view->setReadOnlyMessage(QString());
	m_view->setWorkingDirectory(m_cwd);
	if (kind == Session::Command) {
		const Theme &t = RYTE_THEME.theme();
		// Echo the command like a prompt line.
		const QColor accent = t.color("accent");
		m_view->feed(QStringLiteral("\x1b[38;2;%1;%2;%3m> %4\x1b[0m\r\n").arg(accent.red()).arg(accent.green()).arg(accent.blue()).arg(command).toUtf8());
		m_outputStart = m_view->cursorLine();
		m_timer.start();
	}
	connect(m_pty, &Pty::dataReceived, m_view, &TerminalView::feed);
	connect(m_pty, &Pty::finished, this, &TerminalWidget::sessionFinished);
	if (!m_pty->start(program, args, m_cwd, env, m_view->columns(), m_view->rows())) {
		const QString error = m_pty->errorString();
		m_view->feed(QStringLiteral("\x1b[31m%1\x1b[0m\r\n").arg(error).toUtf8());
		delete m_pty;
		m_pty = nullptr;
		m_session = Session::None;
		m_view->setAttached(false);
		if (kind == Session::Command) {
			m_lastOutput = error;
			emit commandFinished(command, -1);
		}
		return false;
	}
	m_view->setAttached(true);
	return true;
}

QString TerminalWidget::captureOutput() const
{
	const VtScreen &screen = const_cast<TerminalView *>(m_view)->screen();
	const int from = qBound(0, m_outputStart, screen.lineCount() - 1);
	return screen.text(from, 0, screen.lineCount() - 1, screen.columns());
}

void TerminalWidget::sessionFinished(int exitCode)
{
	const Session kind = m_session;
	m_session = Session::None;
	m_view->setAttached(false);
	if (m_pty) {
		m_pty->deleteLater();
		m_pty = nullptr;
	}
	if (kind == Session::Command) {
		m_lastOutput = captureOutput();
		const Theme &t = RYTE_THEME.theme();
		if (Settings::boolValue("terminal.integrated.showExitCode")) {
			const QColor c = exitCode == 0 ? t.color("success") : t.color("error");
			const QString line = tr("● exited with code %1 in %2 s").arg(exitCode).arg(m_timer.elapsed() / 1000.0, 0, 'f', 2);
			m_view->feed(QStringLiteral("\r\n\x1b[38;2;%1;%2;%3m%4\x1b[0m\r\n").arg(c.red()).arg(c.green()).arg(c.blue()).arg(line).toUtf8());
		}
		m_view->setReadOnlyMessage(tr("Reused by the next task or run. Press any key to open a shell here."));
		const QString command = m_command;
		emit commandFinished(command, exitCode);
	} else if (kind == Session::Shell) {
		m_view->setReadOnlyMessage(tr("The shell exited with code %1. Press any key to start a new one.").arg(exitCode));
	}
}

void TerminalWidget::showContextMenu(const QPoint &globalPos)
{
	QMenu menu(this);
	QAction *copy = menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy"), this, [this] { m_view->copySelection(); });
	copy->setEnabled(m_view->hasSelection());
	menu.addAction(tr("Paste"), this, [this] { m_view->paste(QApplication::clipboard()->text()); });
	menu.addAction(tr("Select All"), this, [this] { m_view->selectAll(); });
	menu.addSeparator();
	menu.addAction(RYTE_THEME.icon(QStringLiteral("trash")), tr("Clear Terminal"), this, &TerminalWidget::clear);
	if (isBusy()) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("close")), tr("Stop"), this, &TerminalWidget::stop);
	}
	if (!m_pty) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("terminal")), tr("Start Shell"), this, &TerminalWidget::startShell);
	}
	menu.exec(globalPos);
}
