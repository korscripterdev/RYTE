// Find in a terminal's output (Ctrl+F while the terminal has the focus), and the output as
// plain text for "Open in Editor" / "Save As".

#include "terminal/TerminalWidget.h"

#include "terminal/SimpleTerminal.h"
#include "terminal/TerminalView.h"
#include "theme/ThemeManager.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QResizeEvent>
#include <QShortcut>
#include <QToolButton>

void TerminalWidget::showFind()
{
	if (!m_view) {
		return; // the simple runner is a text box with its own find
	}
	if (!m_findBar) {
		m_findBar = new QFrame(this);
		m_findBar->setObjectName(QStringLiteral("Popup"));
		auto *layout = new QHBoxLayout(m_findBar);
		layout->setContentsMargins(8, 4, 6, 4);
		layout->setSpacing(4);
		m_findInput = new QLineEdit(m_findBar);
		m_findInput->setPlaceholderText(tr("Find in terminal"));
		m_findInput->setClearButtonEnabled(true);
		m_findInput->setMinimumWidth(200);
		m_findCase = new QToolButton(m_findBar);
		m_findCase->setText(QStringLiteral("Aa"));
		m_findCase->setCheckable(true);
		m_findCase->setToolTip(tr("Match case"));
		m_findCount = new QLabel(m_findBar);
		m_findCount->setObjectName(QStringLiteral("Muted"));
		m_findCount->setMinimumWidth(64);
		auto *previous = new QToolButton(m_findBar);
		previous->setIcon(RYTE_THEME.icon(QStringLiteral("upload")));
		previous->setToolTip(tr("Previous (Shift+Enter)"));
		auto *next = new QToolButton(m_findBar);
		next->setIcon(RYTE_THEME.icon(QStringLiteral("download")));
		next->setToolTip(tr("Next (Enter)"));
		auto *close = new QToolButton(m_findBar);
		close->setIcon(RYTE_THEME.icon(QStringLiteral("close")));
		close->setToolTip(tr("Close (Escape)"));
		layout->addWidget(m_findInput, 1);
		layout->addWidget(m_findCase);
		layout->addWidget(m_findCount);
		layout->addWidget(previous);
		layout->addWidget(next);
		layout->addWidget(close);
		const auto search = [this] {
			m_view->setSearch(m_findInput->text(), m_findCase->isChecked());
			updateFindCount();
		};
		connect(m_findInput, &QLineEdit::textChanged, this, search);
		connect(m_findCase, &QToolButton::toggled, this, search);
		// Output is read from the bottom up: Enter goes to the match above.
		connect(m_findInput, &QLineEdit::returnPressed, this, [this] {
			m_view->findNext(-1);
			updateFindCount();
		});
		connect(previous, &QToolButton::clicked, this, [this] {
			m_view->findNext(-1);
			updateFindCount();
		});
		connect(next, &QToolButton::clicked, this, [this] {
			m_view->findNext(1);
			updateFindCount();
		});
		const auto hide = [this] {
			m_findBar->hide();
			m_view->setSearch(QString(), false);
			m_view->setFocus();
		};
		connect(close, &QToolButton::clicked, this, hide);
		auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), m_findBar, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
		connect(escape, &QShortcut::activated, this, hide);
		auto *back = new QShortcut(QKeySequence(Qt::ShiftModifier | Qt::Key_Return), m_findBar, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
		connect(back, &QShortcut::activated, this, [this] {
			m_view->findNext(1);
			updateFindCount();
		});
	}
	// The selection is a good first search.
	if (m_view->hasSelection()) {
		const QString selected = m_view->selectedText();
		if (!selected.contains(QLatin1Char('\n')) && selected.size() < 200) {
			m_findInput->setText(selected);
		}
	}
	m_findBar->show();
	m_findBar->raise();
	positionFind();
	m_findInput->setFocus();
	m_findInput->selectAll();
	if (!m_findInput->text().isEmpty()) {
		m_view->setSearch(m_findInput->text(), m_findCase->isChecked());
		updateFindCount();
	}
}

void TerminalWidget::updateFindCount()
{
	if (!m_findCount || !m_view) {
		return;
	}
	const int count = m_view->matchCount();
	if (m_findInput->text().isEmpty()) {
		m_findCount->clear();
	} else if (count == 0) {
		m_findCount->setText(tr("No results"));
	} else {
		m_findCount->setText(QStringLiteral("%1 / %2").arg(m_view->currentMatch() + 1).arg(count));
	}
}

void TerminalWidget::positionFind()
{
	if (!m_findBar) {
		return;
	}
	m_findBar->adjustSize();
	const int width = qMin(m_findBar->sizeHint().width() + 60, qMax(240, this->width() - 40));
	m_findBar->resize(width, m_findBar->sizeHint().height());
	m_findBar->move(this->width() - width - 22, 6);
}

void TerminalWidget::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	if (m_findBar && m_findBar->isVisible()) {
		positionFind();
	}
}

QString TerminalWidget::contents() const
{
	if (m_view) {
		QString text = m_view->allText();
		// The screen below the last output is empty rows.
		while (text.endsWith(QLatin1Char('\n'))) {
			text.chop(1);
		}
		return text;
	}
	if (m_simple) {
		if (auto *edit = m_simple->findChild<QPlainTextEdit *>()) {
			return edit->toPlainText();
		}
	}
	return QString();
}
