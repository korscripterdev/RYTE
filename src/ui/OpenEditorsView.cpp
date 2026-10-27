#include "ui/OpenEditorsView.h"

#include "core/Settings.h"
#include "editor/EditorTab.h"
#include "theme/ThemeManager.h"
#include "ui/FileActions.h"
#include "ui/FileDecorations.h"

#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QStyledItemDelegate>

namespace {

enum Roles { TabRole = Qt::UserRole + 1, DetailRole, ModifiedRole, HeaderRole, PathRole };

constexpr int kCloseZone = 22;

// Title, then the folder in a muted color, and a close mark on hover.
class Delegate : public QStyledItemDelegate
{
public:
	using QStyledItemDelegate::QStyledItemDelegate;

	void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		QStyleOptionViewItem opt = option;
		initStyleOption(&opt, index);
		const Theme &t = RYTE_THEME.theme();
		const QWidget *view = opt.widget;
		view->style()->drawPrimitive(QStyle::PE_PanelItemViewItem, &opt, p, view);
		if (index.data(HeaderRole).toBool()) {
			p->setPen(t.color("textMuted"));
			QFont f = opt.font;
			f.setBold(true);
			p->setFont(f);
			p->drawText(opt.rect.adjusted(8, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, opt.text);
			return;
		}
		QRect r = opt.rect.adjusted(6, 0, -kCloseZone, 0);
		// Problems / git status: colored title and a badge before the close mark.
		const QString path = index.data(PathRole).toString();
		const FileDecorations::Decoration d = FileDecorations::instance().forPath(path, false);
		if (Settings::boolValue("explorer.decorations.badges")) {
			r.setRight(r.right() - FileDecorations::paintBadge(p, r, d, opt.font));
		}
		const QIcon icon = qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
		icon.paint(p, QRect(r.left(), r.center().y() - 8, 16, 16));
		r.setLeft(r.left() + 22);
		p->setFont(opt.font);
		p->setPen(d.color.isValid() ? d.color : t.color("text"));
		const QString title = opt.text;
		const QFontMetrics fm(opt.font);
		const QString shownTitle = fm.elidedText(title, Qt::ElideRight, r.width());
		p->drawText(r, Qt::AlignVCenter | Qt::AlignLeft, shownTitle);
		const int used = fm.horizontalAdvance(shownTitle) + 8;
		if (used < r.width()) {
			p->setPen(t.color("textMuted"));
			p->drawText(r.adjusted(used, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft,
				fm.elidedText(index.data(DetailRole).toString(), Qt::ElideMiddle, r.width() - used));
		}
		// Unsaved: a dot; hover: a close mark (the dot turns into × like VS Code).
		const QRect close(opt.rect.right() - kCloseZone + 4, opt.rect.center().y() - 7, 14, 14);
		const bool hover = opt.state & QStyle::State_MouseOver;
		if (hover) {
			p->drawPixmap(close, RYTE_THEME.pixmap(QStringLiteral("close"), 14, t.color("text")));
		} else if (index.data(ModifiedRole).toBool()) {
			p->setRenderHint(QPainter::Antialiasing);
			p->setPen(Qt::NoPen);
			p->setBrush(t.color("text"));
			p->drawEllipse(QRectF(close).center(), 3.5, 3.5);
		}
	}

	QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		QSize s = QStyledItemDelegate::sizeHint(option, index);
		s.setHeight(qMax(s.height(), 24));
		return s;
	}
};

} // namespace

OpenEditorsView::OpenEditorsView(QWidget *parent)
	: QListWidget(parent)
{
	setFrameShape(QFrame::NoFrame);
	setItemDelegate(new Delegate(this));
	setMouseTracking(true);
	setUniformItemSizes(true);
	connect(&FileDecorations::instance(), &FileDecorations::changed, viewport(), qOverload<>(&QWidget::update));
	connect(this, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
		if (auto *tab = reinterpret_cast<EditorTab *>(item->data(TabRole).value<quintptr>())) {
			emit activateRequested(tab);
		}
	});
}

void OpenEditorsView::setItems(const QList<Item> &items, int groupCount)
{
	clear();
	int group = -1;
	for (const Item &i : items) {
		if (groupCount > 1 && i.group != group) {
			group = i.group;
			auto *header = new QListWidgetItem(tr("GROUP %1").arg(group + 1), this);
			header->setData(HeaderRole, true);
			header->setFlags(Qt::ItemIsEnabled);
		}
		auto *item = new QListWidgetItem(i.themedIcon.isNull() ? RYTE_THEME.icon(i.icon) : i.themedIcon, i.title, this);
		item->setData(TabRole, QVariant::fromValue(quintptr(i.tab)));
		item->setData(DetailRole, i.detail);
		item->setData(ModifiedRole, i.modified);
		item->setData(PathRole, i.tab ? i.tab->filePath() : QString());
		item->setToolTip(i.detail);
		if (i.active) {
			setCurrentItem(item);
		}
	}
}

EditorTab *OpenEditorsView::tabAt(const QPoint &pos) const
{
	QListWidgetItem *item = itemAt(pos);
	return item ? reinterpret_cast<EditorTab *>(item->data(TabRole).value<quintptr>()) : nullptr;
}

void OpenEditorsView::mouseReleaseEvent(QMouseEvent *event)
{
	EditorTab *tab = tabAt(event->position().toPoint());
	const bool onClose = event->position().x() >= viewport()->width() - kCloseZone;
	if (tab && (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && onClose))) {
		emit closeRequested(tab);
		return;
	}
	QListWidget::mouseReleaseEvent(event);
}

void OpenEditorsView::contextMenuEvent(QContextMenuEvent *event)
{
	EditorTab *tab = tabAt(event->pos());
	if (!tab) {
		return;
	}
	QMenu menu(this);
	menu.addAction(tr("Save"), this, [this, tab] { emit saveRequested(tab); });
	menu.addSeparator();
	menu.addAction(RYTE_THEME.icon(QStringLiteral("close")), tr("Close"), this, [this, tab] { emit closeRequested(tab); });
	menu.addAction(tr("Close Others"), this, [this, tab] { emit closeOthersRequested(tab); });
	menu.addAction(tr("Close All"), this, [this] { emit closeAllRequested(); });
	if (!tab->filePath().isEmpty()) {
		menu.addSeparator();
		const QString path = tab->filePath();
		menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy Path"), this, [path] { FileActions::copyPath(path); });
		menu.addAction(FileActions::revealLabel(), this, [path] { FileActions::reveal(path); });
	}
	menu.exec(event->globalPos());
}
