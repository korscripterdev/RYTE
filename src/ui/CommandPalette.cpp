#include "ui/CommandPalette.h"
#include "ui/ImeText.h"

#include "core/Hangul.h"
#include "core/InputSource.h"
#include "core/Settings.h"
#include "theme/ThemeManager.h"
#include "ui/Animations.h"
#include "ui/PopupGrip.h"

#include <QApplication>
#include <QKeyEvent>
#include <QScrollBar>
#include <QWheelEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QRegularExpression>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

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
		const QString text = ImeText::liveText(m_input);
		QPointer<CommandPalette> self(this);
		m_provider(text, [self, generation, text](QList<PaletteItem> items) {
			if (!self || generation != self->m_providerGeneration || !self->isVisible()) {
				return;
			}
			self->m_items = items;
			self->m_baseItems = items;
			const Provider keep = self->m_provider;
			self->m_provider = nullptr; // filter() below must not query again
			self->filter(text);
			self->m_provider = keep;
		});
	});
	connect(m_list, &QListWidget::itemClicked, this, [this] { accept(); });
	PopupGrip::attach(this, QStringLiteral("palette"));
	hide();
}

int CommandPalette::fuzzyScore(const QString &input, const QString &text)
{
	if (input.isEmpty()) {
		return 1;
	}
	// Consonants alone match syllables (ㅍㅇㅇㄱ finds "파일 열기").
	const QString pattern = Hangul::normalizePattern(input);
	int score = 0;
	int ti = 0;
	int streak = 0;
	for (int pi = 0; pi < pattern.size(); ++pi) {
		const QChar pc = pattern[pi];
		bool found = false;
		while (ti < text.size()) {
			const QChar tc = text[ti];
			++ti;
			if (Hangul::matches(pc, tc)) {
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
	m_suffixes = std::exchange(m_suffixNext, false);
	m_group = std::exchange(m_groupNext, false);
	m_suffix.clear();
	if (auto cancel = std::exchange(m_cancel, nullptr)) {
		cancel(); // an earlier question was not answered
	}
	m_provider = nullptr;
	m_items = items;
	m_baseItems = items;
	m_prefixesOn = std::exchange(m_prefixesNext, false);
	m_help = std::exchange(m_helpNext, {});
	if (!m_help.isEmpty()) {
		m_input->setToolTip(tr("Type ? to see what else you can type here"));
	}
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
	const bool english = std::exchange(m_englishNext, false);
	if (english != m_english) {
		english ? InputSource::selectEnglish(m_input) : InputSource::restore(m_input);
		m_english = english;
	}
}

void CommandPalette::reposition()
{
	QWidget *host = parentWidget();
	const QSize size = PopupGrip::remembered(QStringLiteral("palette"), QSize(640, 420), QSize(host->width() - 60, host->height() - 120));
	setGeometry((host->width() - size.width()) / 2, 56, size.width(), size.height());
}

void CommandPalette::hideEvent(QHideEvent *event)
{
	QFrame::hideEvent(event);
	if (m_english) {
		InputSource::restore(m_input);
		m_english = false;
	}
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
	if (!m_provider) {
		// "?" lists the prefixes; a prefix ("set ") asks its provider; otherwise the list given to open().
		const auto showFixed = [this](const QList<PaletteItem> &items) {
			m_items = items;
			for (int i = 0; i < m_items.size(); ++i) {
				const PaletteItem &item = m_items.at(i);
				auto *row = new QListWidgetItem(item.detail.isEmpty() ? item.label : item.label + QStringLiteral("    ") + item.detail, m_list);
				row->setData(Qt::UserRole, i);
				row->setIcon(RYTE_THEME.icon(item.icon.isEmpty() ? QStringLiteral("chevron-right") : item.icon));
				row->setToolTip(item.detail);
			}
			m_list->setCurrentRow(0);
		};
		if (text.trimmed() == QLatin1String("?") && !m_help.isEmpty()) {
			showFixed(m_help);
			return;
		}
		if (m_prefixesOn) {
			for (const auto &entry : std::as_const(m_prefixProviders)) {
				for (const QString &prefix : entry.first) {
					if (text.startsWith(prefix, Qt::CaseInsensitive)) {
						showFixed(entry.second(text.mid(prefix.size())));
						return;
					}
				}
			}
		}
		m_items = m_baseItems;
	}
	if (m_group && text.startsWith(QLatin1Char(':'))) {
		// ":" lists by group (kind), then by how well the rest matches.
		const QString query = text.mid(1).trimmed();
		QList<QPair<int, int>> scored;
		QStringList order;
		for (int i = 0; i < m_items.size(); ++i) {
			const int s = fuzzyScore(query, m_items.at(i).label);
			if (s > 0) {
				scored << qMakePair(s, i);
				if (!order.contains(m_items.at(i).group)) {
					order << m_items.at(i).group;
				}
			}
		}
		std::sort(order.begin(), order.end());
		std::stable_sort(scored.begin(), scored.end(), [&](const auto &a, const auto &b) {
			const qsizetype ga = order.indexOf(m_items.at(a.second).group);
			const qsizetype gb = order.indexOf(m_items.at(b.second).group);
			return ga != gb ? ga < gb : a.first > b.first;
		});
		QString lastGroup;
		for (int n = 0; n < scored.size() && n < Settings::intValue("workbench.commandPalette.maxItems"); ++n) {
			const PaletteItem &item = m_items.at(scored.at(n).second);
			const QString label = item.group != lastGroup ? QStringLiteral("%1    — %2").arg(item.label, item.group) : item.label;
			lastGroup = item.group;
			auto *row = new QListWidgetItem(item.detail.isEmpty() ? label : label + QStringLiteral("    ") + item.detail, m_list);
			row->setData(Qt::UserRole, scored.at(n).second);
			row->setIcon(RYTE_THEME.icon(item.icon.isEmpty() ? QStringLiteral("chevron-right") : item.icon));
		}
		m_list->setCurrentRow(0);
		return;
	}
	if (text.startsWith(QLatin1Char(':')) && m_textHandler) {
		auto *hint = new QListWidgetItem(tr("Go to line %1").arg(text.mid(1)), m_list);
		hint->setIcon(RYTE_THEME.icon(QStringLiteral("chevron-right")));
		m_list->setCurrentRow(0);
		return;
	}
	QString suffix;
	const QString query = m_suffixes ? splitSuffix(text, &suffix) : text;
	// Typed with the other keyboard layout: "vkdlf dufrl" also finds "파일 열기", "ㅐㅔ두" finds "open".
	QString other;
	if (Settings::boolValue("workbench.commandPalette.keyboardLayoutTypos") && query.size() >= 2) {
		if (Hangul::hasHangul(query)) {
			other = Hangul::toQwerty(query);
		} else if (Hangul::looksLikeQwertyKorean(query)) {
			other = Hangul::fromQwerty(query);
		}
	}
	QList<QPair<int, int>> scored;
	for (int i = 0; i < m_items.size(); ++i) {
		const PaletteItem &item = m_items.at(i);
		int s = qMax(qMax(fuzzyScore(query, item.label), fuzzyScore(query, item.alias)), fuzzyScore(query, item.detail) / 2);
		if (!other.isEmpty()) {
			// A little below a match of what was typed.
			const int converted = qMax(fuzzyScore(other, item.label), fuzzyScore(other, item.alias));
			if (converted > 0) {
				s = qMax(s, converted - 5);
			}
		}
		if (s > 0) {
			scored << qMakePair(s, i);
		}
	}
	if (!query.isEmpty()) {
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

QString CommandPalette::splitSuffix(const QString &text, QString *suffix) const
{
	// "main.cpp:42", "main.cpp:42:7", "main.cpp@run"
	static const QRegularExpression re(QStringLiteral("^(.*?)((?::\\d+(?::\\d+)?)|(?:@\\S*))$"));
	const QRegularExpressionMatch m = re.match(text);
	if (m.hasMatch() && !m.captured(1).isEmpty()) {
		*suffix = m.captured(2);
		return m.captured(1);
	}
	suffix->clear();
	return text;
}

void CommandPalette::accept()
{
	const QString text = ImeText::liveText(m_input);
	if (m_suffixes) {
		splitSuffix(text, &m_suffix);
	}
	if (text.startsWith(QLatin1Char(':')) && m_textHandler && !m_group) {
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
