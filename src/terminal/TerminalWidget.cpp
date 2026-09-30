#include "terminal/TerminalWidget.h"

#include "core/Env.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSettings>
#include <QTextBlock>
#include <QToolButton>
#include <QVBoxLayout>

TerminalWidget::TerminalWidget(QWidget *parent)
	: QWidget(parent)
	, m_cwd(QDir::homePath())
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 4, 6, 6);
	layout->setSpacing(4);

	m_output = new QPlainTextEdit(this);
	m_output->setReadOnly(true);
	m_output->setFrameShape(QFrame::NoFrame);
	m_output->setMaximumBlockCount(20000);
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

	connect(m_input, &QLineEdit::returnPressed, this, &TerminalWidget::submit);
	connect(m_stop, &QToolButton::clicked, this, &TerminalWidget::stop);
	connect(clearButton, &QToolButton::clicked, this, &TerminalWidget::clear);
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &TerminalWidget::applyTheme);
	applyTheme();
	updatePrompt();
}

void TerminalWidget::applyTheme()
{
	const Theme &t = RYTE_THEME.theme();
	QFont f = RYTE_THEME.editorFont();
	f.setPixelSize(qMax(10, t.editorFontSize - 1));
	m_output->setFont(f);
	m_input->setFont(f);
	m_prompt->setFont(f);
	m_output->setStyleSheet(QStringLiteral("QPlainTextEdit#TerminalOutput { background: transparent; color: %1; }").arg(t.color("editorText").name()));
	m_input->setStyleSheet(QStringLiteral("QLineEdit#TerminalInput { background: transparent; border: none; padding: 2px; }"));
	m_prompt->setStyleSheet(QStringLiteral("color: %1; font-weight: 600;").arg(t.color("accent").name()));
	m_format = QTextCharFormat();
	m_format.setForeground(t.color("editorText"));
}

void TerminalWidget::setWorkingDirectory(const QString &dir)
{
	if (!dir.isEmpty() && QDir(dir).exists()) {
		m_cwd = QDir::cleanPath(dir);
		updatePrompt();
	}
}

void TerminalWidget::updatePrompt()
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

bool TerminalWidget::isBusy() const
{
	return m_process && m_process->state() != QProcess::NotRunning;
}

void TerminalWidget::focusInput()
{
	m_input->setFocus();
}

void TerminalWidget::clear()
{
	m_output->clear();
}

void TerminalWidget::stop()
{
	if (isBusy()) {
		m_process->kill();
		appendLine(tr("^C"), RYTE_THEME.theme().color("warning"));
	}
}

bool TerminalWidget::eventFilter(QObject *watched, QEvent *event)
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

void TerminalWidget::submit()
{
	const QString line = m_input->text();
	m_input->clear();
	m_historyIndex = -1;
	if (isBusy()) {
		// Forward input to the running program.
		m_process->write((line + QLatin1Char('\n')).toLocal8Bit());
		appendLine(line, RYTE_THEME.theme().color("textMuted"));
		return;
	}
	if (line.trimmed().isEmpty()) {
		return;
	}
	if (m_history.isEmpty() || m_history.last() != line) {
		m_history << line;
	}
	runCommand(line);
}

void TerminalWidget::runCommand(const QString &command, const QString &cwd)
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
	m_format = QTextCharFormat();
	m_format.setForeground(t.color("editorText"));
	m_process = new QProcess(this);
	QProcessEnvironment env = Env::environment();
	env.insert(QStringLiteral("FORCE_COLOR"), QStringLiteral("1"));
	env.insert(QStringLiteral("CLICOLOR_FORCE"), QStringLiteral("1"));
	env.insert(QStringLiteral("PYTHONUNBUFFERED"), QStringLiteral("1"));
	env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
	m_process->setProcessEnvironment(env);
	m_process->setWorkingDirectory(m_cwd);
	m_process->setProcessChannelMode(QProcess::MergedChannels);

	const QString shellSetting = QSettings().value(QStringLiteral("terminal/shell")).toString();
#ifdef Q_OS_WIN
	if (shellSetting.contains(QLatin1String("powershell"), Qt::CaseInsensitive) || shellSetting.contains(QLatin1String("pwsh"), Qt::CaseInsensitive)) {
		m_process->setProgram(shellSetting);
		m_process->setArguments({ QStringLiteral("-NoLogo"), QStringLiteral("-NoProfile"), QStringLiteral("-Command"), command });
	} else {
		m_process->setProgram(QStringLiteral("cmd.exe"));
		m_process->setNativeArguments(QStringLiteral("/d /s /c \"chcp 65001 >nul & %1\"").arg(command));
	}
#else
	m_process->setProgram(shellSetting.isEmpty() ? Env::defaultShell() : shellSetting);
	m_process->setArguments({ QStringLiteral("-lc"), command });
#endif

	auto *timer = new QElapsedTimer;
	timer->start();
	QProcess *proc = m_process;
	connect(proc, &QProcess::readyRead, this, [this, proc] {
		appendAnsi(QString::fromUtf8(proc->readAll()));
	});
	connect(proc, &QProcess::finished, this, [this, proc, timer, command](int code, QProcess::ExitStatus) {
		appendAnsi(QString::fromUtf8(proc->readAll()));
		const Theme &th = RYTE_THEME.theme();
		appendLine(tr("● exited with code %1 in %2 s").arg(code).arg(timer->elapsed() / 1000.0, 0, 'f', 2),
			code == 0 ? th.color("success") : th.color("error"));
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

void TerminalWidget::appendLine(const QString &text, const QColor &color)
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

QColor TerminalWidget::ansiColor(int code, bool bright) const
{
	const Theme &t = RYTE_THEME.theme();
	static const char *keys[] = { "textMuted", "error", "success", "warning", "info", "syntaxKeyword", "syntaxType", "text" };
	QColor c = code == 0 && !bright ? QColor(90, 90, 100) : t.color(QString::fromLatin1(keys[qBound(0, code, 7)]));
	return bright ? c.lighter(120) : c;
}

void TerminalWidget::appendAnsi(const QString &input)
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
		QString clean = chunk;
		clean.remove(QLatin1Char('\r'));
		if (!clean.isEmpty()) {
			c.insertText(clean, m_format);
		}
	};
	while (it.hasNext()) {
		const QRegularExpressionMatch m = it.next();
		flush(text.mid(pos, m.capturedStart() - pos));
		pos = m.capturedEnd();
		if (m.captured(2) != QLatin1String("m")) {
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
	}
	flush(rest);
	if (atBottom) {
		m_output->verticalScrollBar()->setValue(m_output->verticalScrollBar()->maximum());
	}
}
