#include "ui/EditorGroup.h"

#include "core/Settings.h"
#include "editor/EditorTab.h"
#include "theme/ThemeManager.h"
#include "ui/FileDecorations.h"

#include <QApplication>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QLinearGradient>
#include <QPainter>
#include <QStackedWidget>
#include <QStyleOptionTab>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QWheelEvent>

namespace {

constexpr int kFixedTabWidth = 160;
constexpr int kFitMaxWidth = 280;   // longer titles are elided in the middle
constexpr int kShrinkMinWidth = 96;

bool isTransient(const QWidget *page)
{
	return page && page->property("ryteTransient").toBool();
}

QColor tabMark(const QWidget *page)
{
	return page ? page->property("ryteTabColor").value<QColor>() : QColor();
}

QColor titleColor(const QString &path, bool active)
{
	const Theme &t = RYTE_THEME.theme();
	QColor color = active ? t.color("text") : t.color("textMuted");
	if (Settings::boolValue("workbench.editor.decorations.colors")) {
		const FileDecorations::Decoration d = FileDecorations::instance().forPath(path, false);
		if (d.color.isValid()) {
			color = d.color;
			if (!active) {
				color.setAlphaF(0.82);
			}
		}
	}
	return color;
}

} // namespace

// ---------------------------------------------------------------------------
// TabStrip: the tabs of a group on as many rows as they need (wrapped tabs)
// ---------------------------------------------------------------------------

class TabStrip : public QWidget
{
public:
	explicit TabStrip(EditorGroup *group)
		: QWidget(group)
		, m_group(group)
	{
		setMouseTracking(true);
		hide();
	}

	int heightFor(int width)
	{
		layoutTabs(width);
		return m_height;
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		layoutTabs(width());
		const Theme &t = RYTE_THEME.theme();
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		for (int i = 0; i < m_rects.size(); ++i) {
			const QRect r = m_rects.at(i);
			QWidget *page = m_group->widget(i);
			const auto *tab = qobject_cast<EditorTab *>(page);
			const bool current = i == m_group->currentIndex();
			const bool hover = i == m_hover;
			if (current || hover || m_group->decoratedTabBar()->isSelected(page)) {
				QColor bg = t.color(current ? "surfaceAlt" : "hover");
				p.setPen(Qt::NoPen);
				p.setBrush(bg);
				p.drawRoundedRect(QRectF(r).adjusted(1, 2, -1, -2), 6, 6);
			}
			if (m_group->decoratedTabBar()->isSelected(page)) {
				p.setPen(QPen(t.color("accent"), 1.5));
				p.setBrush(Qt::NoBrush);
				p.drawRoundedRect(QRectF(r).adjusted(1.5, 2.5, -1.5, -2.5), 6, 6);
			}
			int x = r.left() + 8;
			if (const QColor mark = tabMark(page); mark.isValid()) {
				p.setPen(Qt::NoPen);
				p.setBrush(mark);
				p.drawEllipse(QPointF(x + 3, r.center().y() + 0.5), 3, 3);
				x += 10;
			}
			const QIcon icon = m_group->tabIcon(i);
			if (!icon.isNull()) {
				icon.paint(&p, QRect(x, r.center().y() - 8, 16, 16));
				x += 22;
			}
			QFont f = font();
			f.setItalic(isTransient(page));
			p.setFont(f);
			p.setPen(titleColor(tab ? tab->filePath() : QString(), current || hover));
			const QRect text(x, r.top(), r.right() - 24 - x, r.height());
			p.drawText(text, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(f).elidedText(m_group->tabText(i), Qt::ElideMiddle, text.width()));
			if (current || hover) {
				const QRect close = closeRect(r);
				if (close.contains(m_mouse)) {
					p.setPen(Qt::NoPen);
					p.setBrush(t.color("hover"));
					p.drawRoundedRect(QRectF(close), 4, 4);
				}
				RYTE_THEME.icon(QStringLiteral("close")).paint(&p, close.adjusted(2, 2, -2, -2));
			}
		}
	}

	void mousePressEvent(QMouseEvent *event) override
	{
		const int i = indexAt(event->position().toPoint());
		m_pressPos = event->position().toPoint();
		m_pressed = i;
		if (i < 0) {
			return;
		}
		if (event->button() == Qt::LeftButton && !closeRect(m_rects.at(i)).contains(m_pressPos)) {
			m_group->setCurrentIndex(i);
		} else if (event->button() == Qt::RightButton) {
			emit m_group->tabContextMenuRequested(i, event->globalPosition().toPoint());
		}
	}

	void mouseMoveEvent(QMouseEvent *event) override
	{
		m_mouse = event->position().toPoint();
		const int hover = indexAt(m_mouse);
		if (hover != m_hover) {
			m_hover = hover;
		}
		update();
		if ((event->buttons() & Qt::LeftButton) && m_pressed >= 0
			&& (m_mouse - m_pressPos).manhattanLength() > QApplication::startDragDistance() * 2) {
			QWidget *page = m_group->widget(m_pressed);
			m_pressed = -1;
			if (page) {
				emit m_group->tabDragRequested(page);
			}
		}
	}

	void mouseReleaseEvent(QMouseEvent *event) override
	{
		const int i = indexAt(event->position().toPoint());
		if (i >= 0 && i == m_pressed) {
			if (event->button() == Qt::MiddleButton
				|| (event->button() == Qt::LeftButton && closeRect(m_rects.at(i)).contains(event->position().toPoint()))) {
				emit m_group->tabBar()->tabCloseRequested(i);
			}
		} else if (i < 0 && event->button() == Qt::MiddleButton) {
			emit m_group->newTabRequested();
		}
		m_pressed = -1;
	}

	void mouseDoubleClickEvent(QMouseEvent *event) override
	{
		const int i = indexAt(event->position().toPoint());
		if (i < 0) {
			emit m_group->newTabRequested();
		} else {
			emit m_group->tabBarDoubleClicked(i);
		}
	}

	void leaveEvent(QEvent *) override
	{
		m_hover = -1;
		m_mouse = QPoint(-100, -100);
		update();
	}

	bool event(QEvent *event) override
	{
		if (event->type() == QEvent::ToolTip) {
			auto *help = static_cast<QHelpEvent *>(event);
			const int i = indexAt(help->pos());
			if (i >= 0) {
				const auto &provider = DecoratedTabBar::previewProvider();
				const QString tip = provider ? provider(m_group->widget(i)) : QString();
				QToolTip::showText(help->globalPos(), tip.isEmpty() ? m_group->tabToolTip(i) : tip, this, m_rects.at(i));
				return true;
			}
		}
		return QWidget::event(event);
	}

private:
	static QRect closeRect(const QRect &tab) { return QRect(tab.right() - 21, tab.center().y() - 8, 16, 16); }

	int indexAt(const QPoint &pos) const
	{
		for (int i = 0; i < m_rects.size(); ++i) {
			if (m_rects.at(i).contains(pos)) {
				return i;
			}
		}
		return -1;
	}

	void layoutTabs(int width)
	{
		const QFontMetrics fm(font());
		const int rowHeight = fm.height() + 16;
		const bool fixed = Settings::stringValue("workbench.editor.tabSizing") == QLatin1String("fixed");
		m_rects.clear();
		int x = 0;
		int y = 0;
		for (int i = 0; i < m_group->count(); ++i) {
			QFont italic = font();
			italic.setItalic(isTransient(m_group->widget(i)));
			int w = fixed ? kFixedTabWidth
						  : 8 + (m_group->tabIcon(i).isNull() ? 0 : 22) + (tabMark(m_group->widget(i)).isValid() ? 10 : 0)
							  + QFontMetrics(italic).horizontalAdvance(m_group->tabText(i)) + 30;
			w = qMin(w, qMax(80, width));
			if (x > 0 && x + w > width) {
				x = 0;
				y += rowHeight;
			}
			m_rects << QRect(x, y, w, rowHeight);
			x += w + 2;
		}
		m_height = m_rects.isEmpty() ? rowHeight : y + rowHeight;
	}

	EditorGroup *m_group;
	QList<QRect> m_rects;
	int m_height = 0;
	int m_hover = -1;
	int m_pressed = -1;
	QPoint m_pressPos;
	QPoint m_mouse { -100, -100 };
};

// ---------------------------------------------------------------------------
// DecoratedTabBar
// ---------------------------------------------------------------------------

DecoratedTabBar::DecoratedTabBar(QWidget *parent)
	: QTabBar(parent)
{
	setMouseTracking(true);
	connect(&FileDecorations::instance(), &FileDecorations::changed, this, [this] {
		if (Settings::boolValue("workbench.editor.decorations.badges")) {
			// Tab widths depend on the badge text; setting a text re-lays out the bar.
			if (count() > 0) {
				setTabText(0, tabText(0));
			}
		}
		update();
	});
}

std::function<QString(QWidget *)> &DecoratedTabBar::previewProvider()
{
	static std::function<QString(QWidget *)> provider;
	return provider;
}

QWidget *DecoratedTabBar::pageAt(int index) const
{
	auto *tabs = qobject_cast<QTabWidget *>(parentWidget());
	return tabs && index >= 0 ? tabs->widget(index) : nullptr;
}

QString DecoratedTabBar::pathAt(int index) const
{
	auto *tab = qobject_cast<EditorTab *>(pageAt(index));
	return tab ? tab->filePath() : QString();
}

QList<QWidget *> DecoratedTabBar::selectedPages() const
{
	QList<QWidget *> pages;
	for (const QPointer<QWidget> &p : m_selected) {
		if (p) {
			pages << p;
		}
	}
	return pages;
}

bool DecoratedTabBar::isSelected(QWidget *page) const
{
	return page && m_selected.contains(page) && m_selected.size() > 1;
}

void DecoratedTabBar::clearSelection()
{
	if (!m_selected.isEmpty()) {
		m_selected.clear();
		update();
		emit layoutChanged();
	}
}

void DecoratedTabBar::initStyleOption(QStyleOptionTab *option, int tabIndex) const
{
	QTabBar::initStyleOption(option, tabIndex);
	// The theme style sheet leaves the tab text color to us (see ThemeManager).
	const QColor color = titleColor(pathAt(tabIndex), option->state & (QStyle::State_Selected | QStyle::State_MouseOver));
	option->palette.setColor(QPalette::WindowText, color);
	option->palette.setColor(QPalette::ButtonText, color);
	// Preview tabs: paintEvent() draws the title in italics instead.
	if (isTransient(pageAt(tabIndex))) {
		option->text.clear();
		return;
	}
	if (Settings::stringValue("workbench.editor.tabSizing") == QLatin1String("fixed")) {
		option->text = fontMetrics().elidedText(option->text, Qt::ElideMiddle, kFixedTabWidth - 60);
	}
	// Room for the badge, drawn over these trailing spaces in paintEvent().
	if (Settings::boolValue("workbench.editor.decorations.badges")) {
		const int width = FileDecorations::badgeWidth(FileDecorations::instance().forPath(pathAt(tabIndex), false), font());
		if (width > 0) {
			const int space = qMax(1, fontMetrics().horizontalAdvance(QLatin1Char(' ')));
			option->text += QString((width + space - 1) / space, QLatin1Char(' '));
		}
	}
}

QSize DecoratedTabBar::tabSizeHint(int index) const
{
	QSize size = QTabBar::tabSizeHint(index);
	if (Settings::stringValue("workbench.editor.tabSizing") == QLatin1String("fixed")) {
		size.setWidth(kFixedTabWidth);
		return size;
	}
	if (Settings::boolValue("workbench.editor.decorations.badges")) {
		size.rwidth() += FileDecorations::badgeWidth(FileDecorations::instance().forPath(pathAt(index), false), font());
	}
	if (tabMark(pageAt(index)).isValid()) {
		size.rwidth() += 10;
	}
	size.setWidth(qMin(size.width(), kFitMaxWidth));
	return size;
}

QSize DecoratedTabBar::minimumTabSizeHint(int index) const
{
	const QString sizing = Settings::stringValue("workbench.editor.tabSizing");
	if (sizing == QLatin1String("shrink")) {
		// Tabs get narrower when the bar is full, but keep a readable part of the title.
		QSize size = QTabBar::minimumTabSizeHint(index);
		size.setWidth(qMin(tabSizeHint(index).width(), qMax(size.width(), kShrinkMinWidth)));
		return size;
	}
	// "fit" and "fixed": tabs keep their width and the bar scrolls, instead of every tab
	// shrinking to "m…p" when many files are open.
	return tabSizeHint(index);
}

void DecoratedTabBar::wheelEvent(QWheelEvent *event)
{
	// With more tabs than fit, the wheel scrolls the bar (like the scroll buttons)
	// instead of switching the current tab.
	const QList<QToolButton *> buttons = findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly);
	QToolButton *left = nullptr;
	QToolButton *right = nullptr;
	for (QToolButton *b : buttons) {
		if (b->arrowType() == Qt::LeftArrow) {
			left = b;
		} else if (b->arrowType() == Qt::RightArrow) {
			right = b;
		}
	}
	if (!left || !right || !left->isVisible()) {
		QTabBar::wheelEvent(event);
		return;
	}
	m_wheel += event->angleDelta().y() != 0 ? event->angleDelta().y() : event->angleDelta().x();
	while (qAbs(m_wheel) >= 120) {
		QToolButton *b = m_wheel > 0 ? left : right;
		if (b->isEnabled()) {
			b->click();
		}
		m_wheel += m_wheel > 0 ? -120 : 120;
	}
	event->accept();
}

void DecoratedTabBar::paintEvent(QPaintEvent *event)
{
	QTabBar::paintEvent(event);
	const Theme &t = RYTE_THEME.theme();
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	const bool badges = Settings::boolValue("workbench.editor.decorations.badges");
	for (int i = 0; i < count(); ++i) {
		QWidget *page = pageAt(i);
		const QRect tab = tabRect(i);
		QStyleOptionTab opt;
		initStyleOption(&opt, i);
		const QRect textRect = style()->subElementRect(QStyle::SE_TabBarTabText, &opt, this);
		if (isTransient(page)) {
			QFont italic = font();
			italic.setItalic(true);
			p.setFont(italic);
			p.setPen(opt.palette.color(QPalette::WindowText));
			p.drawText(textRect, Qt::AlignCenter, QFontMetrics(italic).elidedText(tabText(i), Qt::ElideMiddle, textRect.width()));
			p.setFont(font());
		}
		if (const QColor mark = tabMark(page); mark.isValid()) {
			p.setPen(Qt::NoPen);
			p.setBrush(mark);
			p.drawEllipse(QPointF(tab.left() + 7, tab.top() + 7), 3, 3);
		}
		if (isSelected(page)) {
			p.setPen(Qt::NoPen);
			p.setBrush(t.color("accent"));
			p.drawRoundedRect(QRectF(tab.left() + 6, tab.bottom() - 2, tab.width() - 12, 2), 1, 1);
		}
		if (!badges) {
			continue;
		}
		const FileDecorations::Decoration d = FileDecorations::instance().forPath(pathAt(i), false);
		if (d.badge.isEmpty()) {
			continue;
		}
		const int width = qMin(textRect.width(), fontMetrics().horizontalAdvance(opt.text));
		const int right = textRect.center().x() + width / 2;
		FileDecorations::paintBadge(&p, QRect(textRect.left(), textRect.top(), right - textRect.left() + 1, textRect.height()), d, font());
	}
	// Scrolled tabs fade out at the edges, so a half-visible tab reads as "more this way"
	// rather than as cut off.
	if (count() > 0) {
		const QColor bg = t.panelColor("editorBackground");
		QColor clear = bg;
		clear.setAlpha(0);
		constexpr int fade = 28;
		int rightEdge = width();
		for (QToolButton *b : findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly)) {
			if (b->isVisible()) {
				rightEdge = qMin(rightEdge, b->x());
			}
		}
		p.setPen(Qt::NoPen);
		if (tabRect(0).left() < 0) {
			QLinearGradient g(0, 0, fade, 0);
			g.setColorAt(0, bg);
			g.setColorAt(1, clear);
			p.fillRect(QRect(0, 0, fade, height()), g);
		}
		if (tabRect(count() - 1).right() > rightEdge) {
			QLinearGradient g(rightEdge - fade, 0, rightEdge, 0);
			g.setColorAt(0, clear);
			g.setColorAt(1, bg);
			p.fillRect(QRect(rightEdge - fade, 0, fade, height()), g);
		}
	}
}

void DecoratedTabBar::mousePressEvent(QMouseEvent *event)
{
	m_pressedPage = nullptr;
	const int index = tabAt(event->position().toPoint());
	if (event->button() == Qt::LeftButton && index >= 0) {
		QWidget *page = pageAt(index);
		// Ctrl+click adds or removes a tab, Shift+click a range (close or move them together).
		if (event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) {
			if (m_selected.isEmpty() && currentIndex() >= 0) {
				m_selected << pageAt(currentIndex());
			}
			if (event->modifiers() & Qt::ShiftModifier) {
				const int from = m_anchor >= 0 ? m_anchor : currentIndex();
				for (int i = qMin(from, index); i <= qMax(from, index); ++i) {
					if (!m_selected.contains(pageAt(i))) {
						m_selected << pageAt(i);
					}
				}
			} else if (m_selected.contains(page) && m_selected.size() > 1) {
				m_selected.removeAll(page);
			} else {
				m_selected << page;
			}
			update();
			emit layoutChanged();
			return;
		}
		if (!m_selected.contains(page)) {
			clearSelection();
		}
		m_anchor = index;
	}
	QTabBar::mousePressEvent(event);
	if (event->button() == Qt::LeftButton && index >= 0) {
		m_pressPos = event->position().toPoint();
		m_pressedPage = pageAt(index);
	}
	if (event->button() == Qt::MiddleButton) {
		m_pressPos = event->position().toPoint();
	}
}

void DecoratedTabBar::mouseMoveEvent(QMouseEvent *event)
{
	const QPoint pos = event->position().toPoint();
	// Moving along the bar reorders tabs; leaving it starts dragging the tab elsewhere.
	const int margin = qMax(12, height() / 2);
	if (m_pressedPage && (event->buttons() & Qt::LeftButton) && !rect().adjusted(-margin, -margin, margin, margin).contains(pos)) {
		QWidget *page = m_pressedPage;
		m_pressedPage = nullptr;
		// End QTabBar's own move first, or the tab stays half-dragged after the drop.
		QMouseEvent release(QEvent::MouseButtonRelease, m_pressPos, event->globalPosition(), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
		QTabBar::mouseReleaseEvent(&release);
		emit tabDragRequested(page);
		return;
	}
	QTabBar::mouseMoveEvent(event);
}

void DecoratedTabBar::mouseReleaseEvent(QMouseEvent *event)
{
	m_pressedPage = nullptr;
	if (event->button() == Qt::MiddleButton) {
		// Middle click closes a tab, or opens a new file on the empty part of the bar.
		const int index = tabAt(event->position().toPoint());
		if (index >= 0 && index == tabAt(m_pressPos)) {
			emit tabCloseRequested(index);
		} else if (index < 0) {
			emit emptyAreaMiddleClicked();
		}
		return;
	}
	QTabBar::mouseReleaseEvent(event);
}

bool DecoratedTabBar::event(QEvent *event)
{
	if (event->type() == QEvent::ToolTip) {
		auto *help = static_cast<QHelpEvent *>(event);
		const int index = tabAt(help->pos());
		if (index >= 0 && previewProvider()) {
			const QString tip = previewProvider()(pageAt(index));
			if (!tip.isEmpty()) {
				QToolTip::showText(help->globalPos(), tip, this, tabRect(index));
				return true;
			}
		}
	}
	return QTabBar::event(event);
}

void DecoratedTabBar::tabLayoutChange()
{
	QTabBar::tabLayoutChange();
	emit layoutChanged();
}

// ---------------------------------------------------------------------------
// EditorGroup
// ---------------------------------------------------------------------------

EditorGroup::EditorGroup(QWidget *parent)
	: QTabWidget(parent)
{
	m_bar = new DecoratedTabBar(this);
	setTabBar(m_bar);
	m_strip = new TabStrip(this);
	connect(m_bar, &DecoratedTabBar::tabDragRequested, this, &EditorGroup::tabDragRequested);
	connect(m_bar, &DecoratedTabBar::emptyAreaMiddleClicked, this, &EditorGroup::newTabRequested);
	connect(m_bar, &DecoratedTabBar::layoutChanged, this, &EditorGroup::scheduleRelayout);
	connect(this, &QTabWidget::currentChanged, this, &EditorGroup::scheduleRelayout);
	connect(this, &QTabWidget::tabBarDoubleClicked, this, [this](int index) {
		if (index < 0) {
			emit newTabRequested();
		}
	});
}

void EditorGroup::setWrapTabs(bool wrap)
{
	if (m_wrap == wrap) {
		return;
	}
	m_wrap = wrap;
	setTabsShown(m_tabsShown);
}

void EditorGroup::setTabsShown(bool shown)
{
	m_tabsShown = shown;
	m_bar->setVisible(shown && !m_wrap);
	m_strip->setVisible(shown && m_wrap);
	relayoutStrip();
}

void EditorGroup::setLocked(bool locked)
{
	m_locked = locked;
	setProperty("ryteLocked", locked);
}

bool EditorGroup::inTabRow(const QPoint &pos) const
{
	if (m_wrap) {
		return m_strip->isVisible() && m_strip->geometry().contains(pos);
	}
	return m_bar->isVisible() && pos.y() >= m_bar->geometry().top() && pos.y() <= m_bar->geometry().bottom();
}

void EditorGroup::mouseDoubleClickEvent(QMouseEvent *event)
{
	// The empty space between the tabs and the buttons on the right.
	if (event->button() == Qt::LeftButton && inTabRow(event->position().toPoint())) {
		emit newTabRequested();
		return;
	}
	QTabWidget::mouseDoubleClickEvent(event);
}

void EditorGroup::mouseReleaseEvent(QMouseEvent *event)
{
	if (event->button() == Qt::MiddleButton && inTabRow(event->position().toPoint())) {
		emit newTabRequested();
		return;
	}
	QTabWidget::mouseReleaseEvent(event);
}

void EditorGroup::scheduleRelayout()
{
	if (!m_wrap || m_relayoutPending) {
		if (m_wrap) {
			m_strip->update();
		}
		return;
	}
	m_relayoutPending = true;
	QTimer::singleShot(0, this, [this] {
		m_relayoutPending = false;
		relayoutStrip();
	});
}

void EditorGroup::relayoutStrip()
{
	if (!m_wrap) {
		return;
	}
	auto *stack = findChild<QStackedWidget *>(QString(), Qt::FindDirectChildrenOnly);
	QWidget *corner = cornerWidget(Qt::TopRightCorner);
	const int cornerWidth = corner ? corner->sizeHint().width() : 0;
	int top = 0;
	if (m_tabsShown) {
		const int stripWidth = qMax(100, width() - cornerWidth - 4);
		const int h = m_strip->heightFor(stripWidth);
		m_strip->setGeometry(2, 0, stripWidth, h);
		m_strip->raise();
		m_strip->update();
		if (corner) {
			corner->setGeometry(width() - cornerWidth, 0, cornerWidth, qMin(h, corner->sizeHint().height() + 6));
			corner->show();
		}
		top = h + 2;
	}
	if (stack) {
		stack->setGeometry(0, top, width(), height() - top);
	}
}

bool EditorGroup::event(QEvent *event)
{
	const bool handled = QTabWidget::event(event);
	// QTabWidget places its pages again on layout requests; the wrapped strip goes back on top.
	if (m_wrap && (event->type() == QEvent::LayoutRequest || event->type() == QEvent::StyleChange)) {
		relayoutStrip();
	}
	return handled;
}

void EditorGroup::paintEvent(QPaintEvent *)
{
	// QTabWidget in document mode draws a tab bar base line under the corner buttons;
	// the cards have no lines, so nothing is painted here.
}

void EditorGroup::resizeEvent(QResizeEvent *event)
{
	QTabWidget::resizeEvent(event);
	relayoutStrip();
}

void EditorGroup::showEvent(QShowEvent *event)
{
	QTabWidget::showEvent(event);
	relayoutStrip();
}

void EditorGroup::tabInserted(int index)
{
	QTabWidget::tabInserted(index);
	scheduleRelayout();
}

void EditorGroup::tabRemoved(int index)
{
	QTabWidget::tabRemoved(index);
	scheduleRelayout();
}
