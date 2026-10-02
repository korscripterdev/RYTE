#include "ui/EditorGroup.h"

#include "core/Settings.h"
#include "editor/EditorTab.h"
#include "theme/ThemeManager.h"
#include "ui/FileDecorations.h"

#include <QPainter>
#include <QStyleOptionTab>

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

QString DecoratedTabBar::pathAt(int index) const
{
	auto *tabs = qobject_cast<QTabWidget *>(parentWidget());
	auto *tab = tabs ? qobject_cast<EditorTab *>(tabs->widget(index)) : nullptr;
	return tab ? tab->filePath() : QString();
}

void DecoratedTabBar::initStyleOption(QStyleOptionTab *option, int tabIndex) const
{
	QTabBar::initStyleOption(option, tabIndex);
	// The theme style sheet leaves the tab text color to us (see ThemeManager).
	const Theme &t = RYTE_THEME.theme();
	QColor color = (option->state & (QStyle::State_Selected | QStyle::State_MouseOver)) ? t.color("text") : t.color("textMuted");
	if (Settings::boolValue("workbench.editor.decorations.colors")) {
		const FileDecorations::Decoration d = FileDecorations::instance().forPath(pathAt(tabIndex), false);
		if (d.color.isValid()) {
			color = d.color;
			if (!(option->state & (QStyle::State_Selected | QStyle::State_MouseOver))) {
				color.setAlphaF(0.82);
			}
		}
	}
	option->palette.setColor(QPalette::WindowText, color);
	option->palette.setColor(QPalette::ButtonText, color);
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
	if (Settings::boolValue("workbench.editor.decorations.badges")) {
		size.rwidth() += FileDecorations::badgeWidth(FileDecorations::instance().forPath(pathAt(index), false), font());
	}
	return size;
}

void DecoratedTabBar::paintEvent(QPaintEvent *event)
{
	QTabBar::paintEvent(event);
	if (!Settings::boolValue("workbench.editor.decorations.badges")) {
		return;
	}
	QPainter p(this);
	for (int i = 0; i < count(); ++i) {
		const FileDecorations::Decoration d = FileDecorations::instance().forPath(pathAt(i), false);
		if (d.badge.isEmpty()) {
			continue;
		}
		QStyleOptionTab opt;
		initStyleOption(&opt, i);
		const QRect text = style()->subElementRect(QStyle::SE_TabBarTabText, &opt, this);
		const int width = qMin(text.width(), fontMetrics().horizontalAdvance(opt.text));
		const int right = text.center().x() + width / 2;
		FileDecorations::paintBadge(&p, QRect(text.left(), text.top(), right - text.left() + 1, text.height()), d, font());
	}
}

EditorGroup::EditorGroup(QWidget *parent)
	: QTabWidget(parent)
{
	setTabBar(new DecoratedTabBar(this));
}
