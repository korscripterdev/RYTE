#include "debug/DebugConsole.h"

#include "core/Settings.h"
#include "debug/DebugManager.h"
#include "theme/ThemeManager.h"

#include <QKeyEvent>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTextBlock>
#include <QToolButton>
#include <QHBoxLayout>
#include <QVBoxLayout>

DebugConsole::DebugConsole(QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 4, 6, 6);
	layout->setSpacing(4);
	m_output = new QPlainTextEdit(this);
	m_output->setReadOnly(true);
	m_output->setFrameShape(QFrame::NoFrame);
	m_output->setMaximumBlockCount(20000);
	m_output->setStyleSheet(QStringLiteral("background: transparent;"));
	layout->addWidget(m_output, 1);

	auto *row = new QHBoxLayout;
	m_input = new QLineEdit(this);
	m_input->setPlaceholderText(tr("Evaluate an expression while paused…"));
	m_input->installEventFilter(this);
	auto *clearButton = new QToolButton(this);
	clearButton->setIcon(RYTE_THEME.icon(QStringLiteral("trash")));
	clearButton->setToolTip(tr("Clear Console"));
	row->addWidget(m_input, 1);
	row->addWidget(clearButton);
	layout->addLayout(row);

	const auto applyFont = [this] {
		QFont f = RYTE_THEME.editorFont();
		const int size = Settings::intValue("debug.console.fontSize");
		f.setPixelSize(size > 0 ? size : qMax(10, RYTE_THEME.theme().editorFontSize - 1));
		m_output->setFont(f);
		m_input->setFont(f);
	};
	applyFont();
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, applyFont);
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [applyFont](const QString &key) {
		if (key == QLatin1String("debug.console.fontSize")) {
			applyFont();
		}
	});
	connect(m_input, &QLineEdit::returnPressed, this, &DebugConsole::submit);
	connect(clearButton, &QToolButton::clicked, this, &DebugConsole::clear);
	connect(&DebugManager::instance(), &DebugManager::output, this, &DebugConsole::append);
}

void DebugConsole::clear()
{
	m_output->clear();
}

void DebugConsole::append(const QString &category, const QString &text)
{
	const Theme &t = RYTE_THEME.theme();
	QTextCharFormat f;
	if (category == QLatin1String("stderr")) {
		f.setForeground(t.color("error"));
	} else if (category == QLatin1String("console") || category == QLatin1String("important")) {
		f.setForeground(t.color("textMuted"));
	} else {
		f.setForeground(t.color("editorText"));
	}
	const bool atBottom = m_output->verticalScrollBar()->value() >= m_output->verticalScrollBar()->maximum() - 4;
	QTextCursor c(m_output->document());
	c.movePosition(QTextCursor::End);
	QString clean = text;
	clean.remove(QLatin1Char('\r'));
	c.insertText(clean, f);
	if (atBottom) {
		m_output->verticalScrollBar()->setValue(m_output->verticalScrollBar()->maximum());
	}
}

void DebugConsole::submit()
{
	const QString expression = m_input->text().trimmed();
	if (expression.isEmpty()) {
		return;
	}
	m_history << expression;
	while (m_history.size() > qMax(10, Settings::intValue("debug.console.historySize"))) {
		m_history.removeFirst();
	}
	m_historyIndex = -1;
	m_input->clear();
	append(QStringLiteral("console"), QStringLiteral("> %1\n").arg(expression));
	DebugManager::instance().evaluate(expression, QStringLiteral("repl"), [this](QString result, int, bool ok) {
		append(ok ? QStringLiteral("stdout") : QStringLiteral("stderr"), result + QLatin1Char('\n'));
	});
}

bool DebugConsole::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_input && event->type() == QEvent::KeyPress && !m_history.isEmpty()) {
		auto *key = static_cast<QKeyEvent *>(event);
		if (key->key() == Qt::Key_Up) {
			m_historyIndex = m_historyIndex < 0 ? int(m_history.size()) - 1 : qMax(0, m_historyIndex - 1);
			m_input->setText(m_history.at(m_historyIndex));
			return true;
		}
		if (key->key() == Qt::Key_Down && m_historyIndex >= 0) {
			if (++m_historyIndex >= m_history.size()) {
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
