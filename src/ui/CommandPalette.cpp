#include "ui/CommandPalette.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"
#include "ui/Animations.h"

#include <QApplication>
#include <QKeyEvent>
#include <QScrollBar>
#include <QWheelEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

CommandPalette::CommandPalette(QWidget *parent)
	: QFrame(parent)
{
	setObjectName(QStringLiteral("Popup"));
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 8);
	layout->setSpacing(6);
	m_input = new QLineEdit(this);
	m_list = new QListWidget(this);
	m_list->setUniformItemSizes(true);
	m_list->setIconSize(QSize(16, 16));
	m_list->setFocusPolicy(Qt::NoFocus);
	layout->addWidget(m_input);
	layout->addWidget(m_list, 1);

	m_input->installEventFilter(this);
	parent->installEventFilter(this);
	// Wheel over the palette must scroll its list, never the editor underneath.
	qApp->installEventFilter(this);
	connect(m_input, &QLineEdit::textChanged, this, &CommandPalette::filter);
	m_providerTimer = new QTimer(this);
	m_providerTimer->setSingleShot(true);
	m_providerTimer->setInterval(150);
	connect(m_providerTimer, &QTimer::timeout, this, [this] {
		if (!m_provider) {
			return;
		}
		const int generation = ++m_providerGeneration;
		const QString text = m_input->text();
		QPointer<CommandPalette> self(this);
		m_provider(text, [self, generation, text](QList<PaletteItem> items) {
			if (!self || generation != self->m_providerGeneration || !self->isVisible()) {
				return;
			}
			self->m_items = items;
			const Provider keep = self->m_provider;
			self->m_provider = nullptr; // filter() below must not query again
			self->filter(text);
			self->m_provider = keep;
		});
	});
	connect(m_list, &QListWidget::itemClicked, this, [this] { accept(); });
	hide();
}

int CommandPalette::fuzzyScore(const QString &pattern, const QString &text)
{
	if (pattern.isEmpty()) {
		return 1;
	}
	int score = 0;
	int ti = 0;
	int streak = 0;
	for (int pi = 0; pi < pattern.size(); ++pi) {
		const QChar pc = pattern[pi].toLower();
		bool found = false;
		while (ti < text.size()) {
			const QChar tc = text[ti].toLower();
			++ti;
			if (tc == pc) {
				found = true;
				++streak;
				score += 2 + streak * 3;
				if (ti == 1 || !text[ti - 2].isLetterOrNumber()) {
					score += 8; // word start
				}
				break;
			}
			streak = 0;
		}
		if (!found) {
			return 0;
		}
	}
	return score + qMax(0, 40 - text.size() / 2);
}

void CommandPalette::openDynamic(const QString &placeholder, Provider provider, const QString &initialText)
{
	if (auto cancel = std::exchange(m_cancel, nullptr)) {
		cancel(); // an earlier question was not answered
	}
	open({}, placeholder, initialText);
	m_provider = std::move(provider);
	m_providerTimer->start(0);
}

void CommandPalette::open(const QList<PaletteItem> &items, const QString &placeholder, const QString &initialText)
{
	if (auto cancel = std::exchange(m_cancel, nullptr)) {
		cancel(); // an earlier question was not answered
	}
	m_provider = nullptr;
	m_items = items;
	m_input->setPlaceholderText(placeholder);
	m_input->blockSignals(true);
	m_input->setText(initialText);
	m_input->blockSignals(false);
	filter(initialText);
	reposition();
	const bool wasVisible = isVisible();
	raise();
	if (!wasVisible) {
		Anim::popIn(this, -14, Anim::ms("animation.palette", 200));
	}
	m_input->setFocus();
}

void CommandPalette::reposition()
{
	QWidget *host = parentWidget();
	const int w = qMin(640, host->width() - 60);
	const int h = qMin(420, host->height() - 120);
	setGeometry((host->width() - w) / 2, 56, w, h);
}

void CommandPalette::hideEvent(QHideEvent *event)
{
	QFrame::hideEvent(event);
	if (auto cancel = std::exchange(m_cancel, nullptr)) {
		QTimer::singleShot(0, this, cancel);
	}
}

void CommandPalette::dismiss()
{
	if (isVisible()) {
		Anim::fadeOut(this, Anim::ms("animation.palette", 120));
	}
}

void CommandPalette::filter(const QString &text)
{
	if (m_provider) {
		m_providerTimer->start();
	}
	m_list->clear();
	if (text.startsWith(QLatin1Char(':')) && m_textHandler) {
		auto *hint = new QListWidgetItem(tr("Go to line %1").arg(text.mid(1)), m_list);
		hint->setIcon(RYTE_THEME.icon(QStringLiteral("chevron-right")));
		m_list->setCurrentRow(0);
		return;
	}
	QList<QPair<int, int>> scored;
	for (int i = 0; i < m_items.size(); ++i) {
		const PaletteItem &item = m_items.at(i);
		const int s = qMax(qMax(fuzzyScore(text, item.label), fuzzyScore(text, item.alias)), fuzzyScore(text, item.detail) / 2);
		if (s > 0) {
			scored << qMakePair(s, i);
		}
	}
	if (!text.isEmpty()) {
		std::stable_sort(scored.begin(), scored.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
	}
	const Theme &t = RYTE_THEME.theme();
	for (int n = 0; n < scored.size() && n < Settings::intValue("workbench.commandPalette.maxItems"); ++n) {
		const PaletteItem &item = m_items.at(scored.at(n).second);
		auto *row = new QListWidgetItem(item.detail.isEmpty() ? item.label : item.label + QStringLiteral("    ") + item.detail, m_list);
		row->setData(Qt::UserRole, scored.at(n).second);
		row->setIcon(RYTE_THEME.icon(item.icon.isEmpty() ? QStringLiteral("chevron-right") : item.icon));
		row->setToolTip(item.detail);
		Q_UNUSED(t);
	}
	m_list->setCurrentRow(0);
}

void CommandPalette::accept()
{
	const QString text = m_input->text();
	if (text.startsWith(QLatin1Char(':')) && m_textHandler) {
		hide();
		m_textHandler(text);
		return;
	}
	QListWidgetItem *current = m_list->currentItem();
	if (!current) {
		return;
	}
	const int index = current->data(Qt::UserRole).toInt();
	m_cancel = nullptr;
	hide();
	if (index >= 0 && index < m_items.size() && m_items.at(index).run) {
		m_items.at(index).run();
	}
}

bool CommandPalette::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() == QEvent::Wheel && isVisible() && watched->isWidgetType()) {
		auto *wheel = static_cast<QWheelEvent *>(event);
		auto *target = static_cast<QWidget *>(watched);
		const bool inside = rect().contains(mapFromGlobal(wheel->globalPosition().toPoint()));
		const bool ours = target == m_list->viewport() || target == m_list->verticalScrollBar() || m_list->verticalScrollBar()->isAncestorOf(target);
		if (inside && !ours) {
			if (target->window() == window()) {
				QApplication::sendEvent(m_list->verticalScrollBar(), event);
			}
			return true;
		}
		if (inside) {
			return false;
		}
	}
	if (watched == parentWidget() && event->type() == QEvent::Resize && isVisible()) {
		reposition();
	}
	if (watched == m_input && event->type() == QEvent::KeyPress) {
		auto *key = static_cast<QKeyEvent *>(event);
		switch (key->key()) {
		case Qt::Key_Escape:
			dismiss();
			return true;
		case Qt::Key_Return:
		case Qt::Key_Enter:
			accept();
			return true;
		case Qt::Key_Down:
			m_list->setCurrentRow(qMin(m_list->count() - 1, m_list->currentRow() + 1));
			return true;
		case Qt::Key_Up:
			m_list->setCurrentRow(qMax(0, m_list->currentRow() - 1));
			return true;
		case Qt::Key_PageDown:
			m_list->setCurrentRow(qMin(m_list->count() - 1, m_list->currentRow() + 10));
			return true;
		case Qt::Key_PageUp:
			m_list->setCurrentRow(qMax(0, m_list->currentRow() - 10));
			return true;
		default:
			break;
		}
	}
	if (watched == m_input && event->type() == QEvent::FocusOut && isVisible()) {
		// Close when clicking elsewhere, but not while interacting with the list.
		if (!m_list->underMouse()) {
			dismiss();
		}
	}
	return QFrame::eventFilter(watched, event);
}
