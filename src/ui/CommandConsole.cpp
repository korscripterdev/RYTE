#include "ui/CommandConsole.h"

#include "core/CommandLine.h"
#include "theme/ThemeManager.h"
#include "ui/CommandSystem.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QClipboard>
#include <QCompleter>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QFontDatabase>
#include <QStringListModel>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QVBoxLayout>

CommandConsole::CommandConsole(QWidget *parent)
	: QWidget(parent)
	, m_output(new QPlainTextEdit(this))
	, m_filter(new QLineEdit(this))
	, m_input(new QLineEdit(this))
	, m_status(new QLabel(this))
	, m_completer(new QCompleter(this))
	, m_model(new QStringListModel(this))
{
	setObjectName(QStringLiteral("CommandConsole"));
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 2, 0, 0);
	layout->setSpacing(2);
	m_filter->setObjectName(QStringLiteral("CommandConsoleFilter"));
	m_filter->setPlaceholderText(tr("Filter the results"));
	m_filter->setClearButtonEnabled(true);
	m_output->setObjectName(QStringLiteral("CommandConsoleOutput"));
	m_output->setReadOnly(true);
	m_output->setFrameShape(QFrame::NoFrame);
	m_output->setMaximumBlockCount(5000);
	m_output->setStyleSheet(QStringLiteral("background: transparent;"));
	m_output->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
	m_input->setObjectName(QStringLiteral("CommandConsoleInput"));
	m_input->setPlaceholderText(tr("Type a command, e.g. COMMAND.HELP (Tab completes, ↑ ↓ history, Esc stops a macro)"));
	m_input->setFont(m_output->font());
	m_status->setObjectName(QStringLiteral("CommandConsoleStatus"));
	m_status->setStyleSheet(QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("textMuted").name()));
	layout->addWidget(m_filter);
	layout->addWidget(m_output, 1);
	layout->addWidget(m_status);
	layout->addWidget(m_input);

	m_completer->setModel(m_model);
	m_completer->setCaseSensitivity(Qt::CaseInsensitive);
	m_completer->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
	m_completer->setWidget(m_input);
	connect(m_completer, qOverload<const QString &>(&QCompleter::activated), this, [this](const QString &text) { m_input->setText(text); });
	m_input->installEventFilter(this);
	connect(m_input, &QLineEdit::returnPressed, this, &CommandConsole::submit);
	connect(m_input, &QLineEdit::textEdited, this, &CommandConsole::validate);
	connect(m_filter, &QLineEdit::textChanged, this, &CommandConsole::render);
	setFocusProxy(m_input);
}

void CommandConsole::setSystem(CommandSystem *system)
{
	m_system = system;
	connect(system, &CommandSystem::output, this, [this](const QString &text, bool error) { print(text, error ? 2 : 1); });
	connect(system, &CommandSystem::scriptProgress, this, [this](int done, int total, const QString &label) {
		m_status->setText(total == 0 ? QString() : tr("%1: step %2 of %3 (Esc stops)").arg(label).arg(done).arg(total));
	});
	print(tr("RYTE Command Console. COMMAND.HELP lists the commands, COMMAND.GUI.INSPECT numbers what is on screen."), 1);
}

void CommandConsole::focusInput()
{
	m_input->setFocus(Qt::ShortcutFocusReason);
	m_input->selectAll();
}

void CommandConsole::setInput(const QString &text)
{
	m_input->setText(text);
	validate(text);
}

void CommandConsole::print(const QString &text, int kind)
{
	m_entries << Entry { text, kind };
	while (m_entries.size() > 3000) {
		m_entries.removeFirst();
	}
	if (m_filter->text().isEmpty() || text.contains(m_filter->text(), Qt::CaseInsensitive)) {
		paint(m_entries.last());
	}
}

void CommandConsole::paint(const Entry &e)
{
	QTextCharFormat format;
	const Theme &t = RYTE_THEME.theme();
	format.setForeground(e.kind == 0 ? t.color("accent") : e.kind == 2 ? t.color("error") : t.color("editorText"));
	QTextCursor c(m_output->document());
	c.movePosition(QTextCursor::End);
	if (!m_output->document()->isEmpty()) {
		c.insertBlock();
	}
	c.insertText(e.kind == 0 ? QStringLiteral("> ") + e.text : e.text, format);
	m_output->verticalScrollBar()->setValue(m_output->verticalScrollBar()->maximum());
}

void CommandConsole::clear()
{
	m_entries.clear();
	m_output->clear();
}

void CommandConsole::render()
{
	m_output->clear();
	const QString filter = m_filter->text();
	for (const Entry &e : std::as_const(m_entries)) {
		if (filter.isEmpty() || e.text.contains(filter, Qt::CaseInsensitive)) {
			paint(e);
		}
	}
}

void CommandConsole::validate(const QString &text)
{
	if (!m_system) {
		return;
	}
	const CommandLine::Call call = CommandLine::parse(text);
	QPalette p = m_input->palette();
	p.setColor(QPalette::Text, RYTE_THEME.theme().color("editorText"));
	if (!call.error.isEmpty()) {
		m_status->setText(call.error);
		p.setColor(QPalette::Text, RYTE_THEME.theme().color("error"));
	} else if (!call.name.isEmpty() && !m_inBlock) {
		QStringList near;
		const QString full = m_system->resolveName(call.name, &near);
		if (full.isEmpty() && text.contains(QLatin1Char(' '))) {
			p.setColor(QPalette::Text, RYTE_THEME.theme().color("error"));
			m_status->setText(near.isEmpty() ? tr("Unknown command") : tr("Unknown command. Did you mean %1?").arg(near.join(QStringLiteral(", "))));
		} else {
			m_status->setText(full.isEmpty() || full == call.name ? QString() : QStringLiteral("→ COMMAND.") + full);
		}
	} else {
		m_status->clear();
	}
	m_input->setPalette(p);
	const QStringList options = m_system->completions(text);
	m_model->setStringList(options);
	if (!options.isEmpty() && !text.isEmpty() && options.first().compare(text, Qt::CaseInsensitive) != 0) {
		m_completer->complete();
	} else {
		m_completer->popup()->hide();
	}
}

void CommandConsole::submit()
{
	const QString line = m_input->text();
	m_completer->popup()->hide();
	m_input->clear();
	m_historyIndex = -1;
	if (!m_system || line.trimmed().isEmpty()) {
		return;
	}
	const QString name = CommandLine::parse(line).name;
	if (name == QLatin1String("BEGIN") && !m_inBlock) {
		m_inBlock = true;
		m_block = { line };
		print(line, 0);
		m_status->setText(tr("Collecting a block: type COMMAND.END to run it"));
		return;
	}
	if (m_inBlock) {
		m_block << line;
		print(QStringLiteral("  ") + line, 0);
		const auto opens = std::count_if(m_block.cbegin(), m_block.cend(), [](const QString &l) {
			const QString n = CommandLine::parse(l).name;
			return n == QLatin1String("BEGIN") || n == QLatin1String("REPEAT") || n == QLatin1String("IF") || n == QLatin1String("FUNCTION");
		});
		const auto ends = std::count_if(m_block.cbegin(), m_block.cend(), [](const QString &l) { return CommandLine::parse(l).name == QLatin1String("END"); });
		if (name == QLatin1String("END") && opens == ends) {
			m_inBlock = false;
			m_status->clear();
			m_system->runScript(m_block.join(QLatin1Char('\n')), tr("Block"));
		}
		return;
	}
	print(line, 0);
	const CommandSystem::Result r = m_system->execute(line);
	if (!r.text.isEmpty()) {
		print(r.text, r.ok ? 1 : 2);
	}
}

bool CommandConsole::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_input && event->type() == QEvent::KeyPress && m_system) {
		auto *key = static_cast<QKeyEvent *>(event);
		if (key->matches(QKeySequence::Paste)) {
			const QString text = QApplication::clipboard()->text();
			if (text.contains(QLatin1Char('\n'))) {
				// Several lines pasted: run them as one macro.
				print(text.trimmed(), 0);
				m_system->runScript(text, tr("Pasted lines"));
				return true;
			}
		}
		const QStringList history = m_system->history();
		switch (key->key()) {
		case Qt::Key_Up:
		case Qt::Key_Down:
			if (m_completer->popup()->isVisible() || history.isEmpty()) {
				return false;
			}
			m_historyIndex = qBound(-1, m_historyIndex + (key->key() == Qt::Key_Up ? 1 : -1), int(history.size()) - 1);
			m_input->setText(m_historyIndex < 0 ? QString() : history.at(m_historyIndex));
			return true;
		case Qt::Key_Tab: {
			const QStringList options = m_system->completions(m_input->text());
			if (!options.isEmpty()) {
				m_input->setText(options.size() == 1 ? options.first() + QLatin1Char(' ') : options.first());
				validate(m_input->text());
			}
			return true;
		}
		case Qt::Key_Escape:
			if (m_system->scriptRunning()) {
				m_system->cancelScript();
				return true;
			}
			if (m_inBlock) {
				m_inBlock = false;
				m_block.clear();
				m_status->setText(tr("Block discarded"));
				return true;
			}
			return false;
		default:
			break;
		}
	}
	return QWidget::eventFilter(watched, event);
}
