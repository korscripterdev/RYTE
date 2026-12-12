#include "terminal/SimpleTerminal.h"

#include "core/Env.h"
#include "core/Settings.h"
#include "python/PythonEnv.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QMessageBox>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBlock>
#include <QStringDecoder>
#include <QToolButton>
#include <QVBoxLayout>

SimpleTerminal::SimpleTerminal(QWidget *parent)
	: QWidget(parent)
	, m_cwd(QDir::homePath())
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 4, 6, 6);
	layout->setSpacing(4);

	m_output = new QPlainTextEdit(this);
	m_output->setReadOnly(true);
	m_output->setFrameShape(QFrame::NoFrame);
	m_output->setMaximumBlockCount(qMax(500, Settings::intValue("terminal.integrated.scrollback")));
	m_output->setObjectName(QStringLiteral("TerminalOutput"));
	m_output->setUndoRedoEnabled(false);
	layout->addWidget(m_output, 1);

	auto *row = new QHBoxLayout;
	row->setSpacing(6);
	m_prompt = new QLabel(this);
	m_input = new QLineEdit(this);
	m_input->setObjectName(QStringLiteral("TerminalInput"));
	m_input->installEventFilter(this);
	m_stop = new QToolButton(this);
	m_stop->setIcon(RYTE_THEME.icon(QStringLiteral("close"), RYTE_THEME.theme().color("error")));
	m_stop->setToolTip(tr("Stop (Ctrl+C)"));
	m_stop->setEnabled(false);
	auto *clearButton = new QToolButton(this);
	clearButton->setIcon(RYTE_THEME.icon(QStringLiteral("trash")));
	clearButton->setToolTip(tr("Clear"));
	row->addWidget(m_prompt);
	row->addWidget(m_input, 1);
	row->addWidget(m_stop);
	row->addWidget(clearButton);
	layout->addLayout(row);

	connect(m_input, &QLineEdit::returnPressed, this, &SimpleTerminal::submit);
	connect(m_stop, &QToolButton::clicked, this, &SimpleTerminal::stop);
	connect(clearButton, &QToolButton::clicked, this, &SimpleTerminal::clear);
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &SimpleTerminal::applyTheme);
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key.startsWith(QLatin1String("terminal.integrated."))) {
			applySettings();
		}
	});
	connect(m_output, &QPlainTextEdit::selectionChanged, this, [this] {
		if (Settings::boolValue("terminal.integrated.copyOnSelection") && m_output->textCursor().hasSelection()) {
			QApplication::clipboard()->setText(m_output->textCursor().selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n')));
		}
	});
	const QString startDir = Settings::stringValue("terminal.integrated.cwd");
	if (!startDir.isEmpty() && QDir(startDir).exists()) {
		m_cwd = QDir::cleanPath(startDir);
	}
	applyTheme();
	updatePrompt();
}

void SimpleTerminal::applyTheme()
{
	const Theme &t = RYTE_THEME.theme();
	QFont f = RYTE_THEME.editorFont();
	const QString family = Settings::stringValue("terminal.integrated.fontFamily");
	if (!family.isEmpty()) {
		f.setFamily(family);
	}
	const int size = Settings::intValue("terminal.integrated.fontSize");
	f.setPixelSize(size > 0 ? size : qMax(10, t.editorFontSize - 1));
	m_output->setFont(f);
	m_input->setFont(f);
	m_prompt->setFont(f);
	m_output->setStyleSheet(QStringLiteral("QPlainTextEdit#TerminalOutput { background: transparent; color: %1; }").arg(t.color("editorText").name()));
	m_input->setStyleSheet(QStringLiteral("QLineEdit#TerminalInput { background: transparent; border: none; padding: 2px; }"));
	m_prompt->setStyleSheet(QStringLiteral("color: %1; font-weight: 600;").arg(t.color("accent").name()));
	m_format = QTextCharFormat();
	m_format.setForeground(t.color("editorText"));
}

void SimpleTerminal::applySettings()
{
	m_output->setMaximumBlockCount(qMax(500, Settings::intValue("terminal.integrated.scrollback")));
	applyTheme();
}

QByteArray SimpleTerminal::encodeInput(const QString &text) const
{
	return Settings::boolValue("terminal.integrated.utf8") ? text.toUtf8() : text.toLocal8Bit();
}

bool SimpleTerminal::sendInput(const QString &text)
{
	if (!isBusy()) {
		return false;
	}
	m_process->write(encodeInput(text));
	return true;
}

void SimpleTerminal::setWorkingDirectory(const QString &dir)
{
	if (!dir.isEmpty() && QDir(dir).exists()) {
		m_cwd = QDir::cleanPath(dir);
		updatePrompt();
	}
}

void SimpleTerminal::updatePrompt()
{
	QString shown = QDir::toNativeSeparators(m_cwd);
	const QString home = QDir::toNativeSeparators(QDir::homePath());
	if (shown.startsWith(home)) {
		shown = QStringLiteral("~") + shown.mid(home.size());
	}
	if (shown.size() > 40) {
		shown = QStringLiteral("…") + shown.right(39);
	}
	m_prompt->setText(shown + QStringLiteral(" ›"));
}

QString SimpleTerminal::lastCommandOutput() const
{
	QStringList lines;
	for (QTextBlock b = m_output->document()->findBlockByNumber(qMax(0, m_outputStartBlock - 1)); b.isValid(); b = b.next()) {
		lines << b.text();
	}
	return lines.join(QLatin1Char('\n'));
}

bool SimpleTerminal::isBusy() const
{
	return m_process && m_process->state() != QProcess::NotRunning;
}

void SimpleTerminal::focusInput()
{
	m_input->setFocus();
}

void SimpleTerminal::clear()
{
	m_output->clear();
}

void SimpleTerminal::stop()
{
	if (isBusy()) {
		if (Settings::boolValue("terminal.integrated.confirmOnStop")
			&& QMessageBox::question(this, tr("Stop"), tr("Stop '%1'?").arg(m_currentCommand)) != QMessageBox::Yes) {
			return;
		}
		m_process->kill();
		appendLine(tr("^C"), RYTE_THEME.theme().color("warning"));
	}
}

bool SimpleTerminal::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_input && event->type() == QEvent::KeyPress) {
		auto *key = static_cast<QKeyEvent *>(event);
		if (key->key() == Qt::Key_C && (key->modifiers() & Qt::ControlModifier) && !m_input->hasSelectedText()) {
			stop();
			return true;
		}
		if (key->key() == Qt::Key_Up && !m_history.isEmpty()) {
			m_historyIndex = m_historyIndex < 0 ? m_history.size() - 1 : qMax(0, m_historyIndex - 1);
			m_input->setText(m_history.at(m_historyIndex));
			return true;
		}
		if (key->key() == Qt::Key_Down && m_historyIndex >= 0) {
			++m_historyIndex;
			if (m_historyIndex >= m_history.size()) {
				m_historyIndex = -1;
				m_input->clear();
			} else {
				m_input->setText(m_history.at(m_historyIndex));
			}
			return true;
		}
	}
	return QWidget::eventFilter(watched, event);
}

void SimpleTerminal::submit()
{
	const QString line = m_input->text();
	m_input->clear();
	m_historyIndex = -1;
	if (isBusy()) {
		// Forward input to the running program.
		m_process->write(encodeInput(line + QLatin1Char('\n')));
		appendLine(line, RYTE_THEME.theme().color("textMuted"));
		return;
	}
	if (line.trimmed().isEmpty()) {
		return;
	}
	if (m_history.isEmpty() || m_history.last() != line) {
		m_history << line;
		const int limit = qMax(10, Settings::intValue("terminal.integrated.historySize"));
		while (m_history.size() > limit) {
			m_history.removeFirst();
		}
	}
	runCommand(line);
}

void SimpleTerminal::runCommand(const QString &command, const QString &cwd)
{
	if (!cwd.isEmpty()) {
		setWorkingDirectory(cwd);
	}
	if (isBusy()) {
		stop();
		m_process->waitForFinished(1000);
	}

	const Theme &t = RYTE_THEME.theme();
	appendLine(m_prompt->text() + QLatin1Char(' ') + command, t.color("accent"));

	const QString trimmed = command.trimmed();
	// Built-ins that must affect this terminal rather than a child shell.
	if (trimmed == QLatin1String("clear") || trimmed == QLatin1String("cls")) {
		clear();
		return;
	}
	if (trimmed == QLatin1String("cd") || trimmed.startsWith(QLatin1String("cd ")) || trimmed.startsWith(QLatin1String("cd\t"))) {
		QString target = trimmed.mid(2).trimmed();
		if (target.startsWith(QLatin1String("/d "))) {
			target = target.mid(3).trimmed();
		}
		if (target.size() >= 2 && (target.startsWith(QLatin1Char('"')) && target.endsWith(QLatin1Char('"')))) {
			target = target.mid(1, target.size() - 2);
		}
		if (target.isEmpty() || target == QLatin1String("~")) {
			target = QDir::homePath();
		} else if (target.startsWith(QLatin1String("~/"))) {
			target = QDir::homePath() + target.mid(1);
		}
		const QString resolved = QDir::cleanPath(QDir(m_cwd).absoluteFilePath(target));
		if (QDir(resolved).exists()) {
			setWorkingDirectory(resolved);
		} else {
			appendLine(tr("cd: no such directory: %1").arg(target), t.color("error"));
		}
		return;
	}

	m_currentCommand = command;
	m_outputStartBlock = m_output->blockCount();
	m_format = QTextCharFormat();
	m_format.setForeground(t.color("editorText"));
	m_process = new QProcess(this);
	QProcessEnvironment env = Env::programEnvironment();
	if (Settings::boolValue("terminal.integrated.forceColor")) {
		env.insert(QStringLiteral("FORCE_COLOR"), QStringLiteral("1"));
		env.insert(QStringLiteral("CLICOLOR_FORCE"), QStringLiteral("1"));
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
	m_process->setProcessEnvironment(env);
	m_process->setWorkingDirectory(m_cwd);
	m_process->setProcessChannelMode(QProcess::MergedChannels);

	const QString shellSetting = Settings::stringValue("terminal.integrated.shell");
	const QStringList shellArgs = Settings::listValue("terminal.integrated.shellArgs");
	const bool utf8 = Settings::boolValue("terminal.integrated.utf8");
#ifdef Q_OS_WIN
	const bool powershell = shellSetting.contains(QLatin1String("powershell"), Qt::CaseInsensitive) || shellSetting.contains(QLatin1String("pwsh"), Qt::CaseInsensitive);
	const bool cmd = shellSetting.isEmpty() || shellSetting.endsWith(QLatin1String("cmd.exe"), Qt::CaseInsensitive) || shellSetting.compare(QLatin1String("cmd"), Qt::CaseInsensitive) == 0;
	if (powershell) {
		m_process->setProgram(shellSetting);
		const QString prefix = utf8 ? QStringLiteral("[Console]::OutputEncoding=[Text.Encoding]::UTF8; ") : QString();
		m_process->setArguments((shellArgs.isEmpty() ? QStringList { QStringLiteral("-NoLogo"), QStringLiteral("-NoProfile") } : shellArgs)
			+ QStringList { QStringLiteral("-Command"), prefix + command });
	} else if (cmd) {
		m_process->setProgram(QStringLiteral("cmd.exe"));
		const QString args = shellArgs.isEmpty() ? QStringLiteral("/d") : shellArgs.join(QLatin1Char(' '));
		m_process->setNativeArguments(utf8 ? QStringLiteral("%1 /s /c \"chcp 65001 >nul & %2\"").arg(args, command)
										   : QStringLiteral("%1 /s /c \"%2\"").arg(args, command));
	} else {
		// Another shell (Git Bash, nushell, ...): <shell> <args> -c <command>
		m_process->setProgram(shellSetting);
		m_process->setArguments((shellArgs.isEmpty() ? QStringList { QStringLiteral("-c") } : shellArgs) + QStringList { command });
	}
#else
	Q_UNUSED(utf8);
	m_process->setProgram(shellSetting.isEmpty() ? Env::defaultShell() : shellSetting);
	m_process->setArguments((shellArgs.isEmpty() ? QStringList { QStringLiteral("-lc") } : shellArgs) + QStringList { command });
#endif

	auto *timer = new QElapsedTimer;
	timer->start();
	QProcess *proc = m_process;
	connect(proc, &QProcess::readyRead, this, [this, proc] {
		appendAnsi(decodeOutput(proc->readAll()));
	});
	connect(proc, &QProcess::finished, this, [this, proc, timer, command](int code, QProcess::ExitStatus) {
		appendAnsi(decodeOutput(proc->readAll()));
		const Theme &th = RYTE_THEME.theme();
		if (Settings::boolValue("terminal.integrated.showExitCode")) {
			appendLine(tr("● exited with code %1 in %2 s").arg(code).arg(timer->elapsed() / 1000.0, 0, 'f', 2),
				code == 0 ? th.color("success") : th.color("error"));
		}
		delete timer;
		m_stop->setEnabled(false);
		proc->deleteLater();
		if (m_process == proc) {
			m_process = nullptr;
		}
		emit commandFinished(command, code);
	});
	connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart) {
			appendLine(tr("Failed to start: %1").arg(proc->errorString()), RYTE_THEME.theme().color("error"));
			m_stop->setEnabled(false);
		}
	});
	m_stop->setEnabled(true);
	proc->start();
}

QString SimpleTerminal::decodeOutput(const QByteArray &bytes)
{
	// Most tools print UTF-8, but Windows console programs (cmd's own messages,
	// older compilers) write in the system code page, e.g. CP949 for Korean.
	// Decode as UTF-8 and fall back to the local 8-bit encoding when that fails.
	QByteArray data = m_pendingBytes + bytes;
	m_pendingBytes.clear();
	// Keep an incomplete UTF-8 sequence at the end for the next chunk.
	int cut = int(data.size());
	for (int back = 1; back <= 3 && back <= data.size(); ++back) {
		const uchar c = uchar(data.at(data.size() - back));
		if ((c & 0xC0) == 0x80) {
			continue; // continuation byte
		}
		if (c >= 0xC0) {
			const int needed = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
			if (back < needed) {
				cut = int(data.size()) - back;
			}
		}
		break;
	}
	if (cut < data.size()) {
		m_pendingBytes = data.mid(cut);
		data.truncate(cut);
	}
	QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
	const QString text = utf8.decode(data);
	if (!utf8.hasError()) {
		return text;
	}
	m_pendingBytes.clear();
	return QString::fromLocal8Bit(data);
}

void SimpleTerminal::appendLine(const QString &text, const QColor &color)
{
	QTextCursor c = m_output->textCursor();
	c.movePosition(QTextCursor::End);
	if (!m_output->document()->isEmpty() && !c.block().text().isEmpty()) {
		c.insertText(QStringLiteral("\n"));
	}
	QTextCharFormat f;
	f.setForeground(color);
	c.insertText(text + QLatin1Char('\n'), f);
	m_output->setTextCursor(c);
	m_output->verticalScrollBar()->setValue(m_output->verticalScrollBar()->maximum());
}

QColor SimpleTerminal::ansiColor(int code, bool bright) const
{
	const Theme &t = RYTE_THEME.theme();
	static const char *keys[] = { "textMuted", "error", "success", "warning", "info", "syntaxKeyword", "syntaxType", "text" };
	QColor c = code == 0 && !bright ? QColor(90, 90, 100) : t.color(QString::fromLatin1(keys[qBound(0, code, 7)]));
	return bright ? c.lighter(120) : c;
}

void SimpleTerminal::appendAnsi(const QString &input)
{
	if (input.isEmpty()) {
		return;
	}
	QString text = m_pendingEscape + input;
	m_pendingEscape.clear();
	text.replace(QLatin1String("\r\n"), QLatin1String("\n"));

	QTextCursor c = m_output->textCursor();
	c.movePosition(QTextCursor::End);
	const bool atBottom = m_output->verticalScrollBar()->value() >= m_output->verticalScrollBar()->maximum() - 4;

	static const QRegularExpression esc(QStringLiteral("\x1b\\[([0-9;?]*)([A-Za-z])|\x1b\\][^\x07]*\x07"));
	int pos = 0;
	auto it = esc.globalMatch(text);
	auto flush = [&](const QString &chunk) {
		// A lone carriage return rewinds to the start of the line (progress bars).
		const QStringList parts = chunk.split(QLatin1Char('\r'));
		for (int i = 0; i < parts.size(); ++i) {
			if (i > 0) {
				c.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
				c.removeSelectedText();
			}
			if (!parts.at(i).isEmpty()) {
				c.insertText(parts.at(i), m_format);
			}
		}
	};
	while (it.hasNext()) {
		const QRegularExpressionMatch m = it.next();
		flush(text.mid(pos, m.capturedStart() - pos));
		pos = m.capturedEnd();
		if (m.captured(2) == QLatin1String("J") && m.captured(1) == QLatin1String("2")) {
			m_output->clear();
			c = m_output->textCursor();
			continue;
		}
		if (m.captured(2) != QLatin1String("m") || !Settings::boolValue("terminal.integrated.ansiColors")) {
			continue;
		}
		const QStringList codes = m.captured(1).split(QLatin1Char(';'));
		for (int i = 0; i < codes.size(); ++i) {
			const int code = codes.at(i).isEmpty() ? 0 : codes.at(i).toInt();
			if (code == 0) {
				m_format = QTextCharFormat();
				m_format.setForeground(RYTE_THEME.theme().color("editorText"));
			} else if (code == 1) {
				m_format.setFontWeight(QFont::Bold);
			} else if (code == 3) {
				m_format.setFontItalic(true);
			} else if (code == 4) {
				m_format.setFontUnderline(true);
			} else if (code == 22) {
				m_format.setFontWeight(QFont::Normal);
			} else if (code >= 30 && code <= 37) {
				m_format.setForeground(ansiColor(code - 30, false));
			} else if (code >= 90 && code <= 97) {
				m_format.setForeground(ansiColor(code - 90, true));
			} else if (code == 39) {
				m_format.setForeground(RYTE_THEME.theme().color("editorText"));
			} else if ((code == 38 || code == 48) && i + 2 < codes.size() && codes.at(i + 1) == QLatin1String("2") && i + 4 < codes.size()) {
				const QColor rgb(codes.at(i + 2).toInt(), codes.at(i + 3).toInt(), codes.at(i + 4).toInt());
				if (code == 38) {
					m_format.setForeground(rgb);
				}
				i += 4;
			} else if ((code == 38 || code == 48) && i + 2 < codes.size() && codes.at(i + 1) == QLatin1String("5")) {
				const int n = codes.at(i + 2).toInt();
				if (code == 38 && n < 16) {
					m_format.setForeground(ansiColor(n % 8, n >= 8));
				}
				i += 2;
			}
		}
	}
	QString rest = text.mid(pos);
	const int lastEsc = rest.lastIndexOf(QChar(0x1b));
	if (lastEsc >= 0 && rest.size() - lastEsc < 16) {
		m_pendingEscape = rest.mid(lastEsc);
		rest.truncate(lastEsc);
	} else if (rest.endsWith(QLatin1Char('\r'))) {
		// Might be the first half of "\r\n"; decide when the next chunk arrives.
		m_pendingEscape = QStringLiteral("\r");
		rest.chop(1);
	}
	flush(rest);
	if (atBottom) {
		m_output->verticalScrollBar()->setValue(m_output->verticalScrollBar()->maximum());
	}
}
