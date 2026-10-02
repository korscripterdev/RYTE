#include "extensions/ExtensionViews.h"

#include "extensions/ExtensionManager.h"
#include "theme/ThemeManager.h"

#include <QFileInfo>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QPointer>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

enum Role {
	HandleRole = Qt::UserRole,
	CommandRole,
	ArgsRole,
	ContextRole,
	LoadedRole,
	PathRole,
};

QIcon itemIcon(const QString &icon)
{
	if (icon.isEmpty()) {
		return QIcon();
	}
	// RYTE icon names, codicon names RYTE also has, or image files.
	if (QFileInfo(icon).isAbsolute() && !icon.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)) {
		return QIcon(icon);
	}
	return RYTE_THEME.icon(icon);
}

} // namespace

ExtensionTreeView::ExtensionTreeView(const QString &viewId, QWidget *parent)
	: QTreeWidget(parent)
	, m_viewId(viewId)
{
	setHeaderHidden(true);
	setFrameShape(QFrame::NoFrame);
	setIndentation(14);
	setUniformRowHeights(true);
	setContextMenuPolicy(Qt::CustomContextMenu);
	setStyleSheet(QStringLiteral("QTreeWidget { background: transparent; }"));
	connect(this, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem *item) {
		if (!item->data(0, LoadedRole).toBool()) {
			load(item, item->data(0, HandleRole).toString());
		}
	});
	connect(this, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
		const QString command = item->data(0, CommandRole).toString();
		if (!command.isEmpty()) {
			ExtensionManager::instance().treeExecute(m_viewId, item->data(0, HandleRole).toString(), command, item->data(0, ArgsRole).toJsonArray());
		} else if (item->childIndicatorPolicy() == QTreeWidgetItem::ShowIndicator || item->childCount() > 0) {
			item->setExpanded(!item->isExpanded());
		}
	});
	connect(this, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item) {
		if (!item->data(0, CommandRole).toString().isEmpty()) {
			emit itemActivated(item, 0);
		}
	});
	connect(this, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		QTreeWidgetItem *item = itemAt(pos);
		emit contextMenuRequested(m_viewId, item ? item->data(0, ContextRole).toString() : QString(), item ? item->data(0, HandleRole).toString() : QString(),
			viewport()->mapToGlobal(pos));
	});
	reload();
}

void ExtensionTreeView::setMessage(const QString &message)
{
	m_message = message;
	setToolTip(message);
}

void ExtensionTreeView::reload()
{
	clear();
	load(nullptr, QString());
}

void ExtensionTreeView::refresh(const QString &handle)
{
	if (handle.isEmpty()) {
		reload();
		return;
	}
	for (int i = 0; i < topLevelItemCount(); ++i) {
		if (QTreeWidgetItem *item = findHandle(topLevelItem(i), handle)) {
			// Handles are re-issued by every getChildren, so reload the parent level.
			QTreeWidgetItem *parent = item->parent();
			if (!parent) {
				reload();
				return;
			}
			qDeleteAll(parent->takeChildren());
			load(parent, parent->data(0, HandleRole).toString());
			return;
		}
	}
	reload();
}

QTreeWidgetItem *ExtensionTreeView::findHandle(QTreeWidgetItem *from, const QString &handle) const
{
	if (from->data(0, HandleRole).toString() == handle) {
		return from;
	}
	for (int i = 0; i < from->childCount(); ++i) {
		if (QTreeWidgetItem *found = findHandle(from->child(i), handle)) {
			return found;
		}
	}
	return nullptr;
}

void ExtensionTreeView::load(QTreeWidgetItem *parent, const QString &handle)
{
	QPointer<ExtensionTreeView> self(this);
	const int generation = parent ? m_generation : ++m_generation;
	if (parent) {
		parent->setData(0, LoadedRole, true);
	}
	// The parent item may be deleted while the host answers; find it again by handle.
	ExtensionManager::instance().treeChildren(m_viewId, handle, [self, handle, generation](const QJsonValue &result, const QString &) {
		if (!self || generation != self->m_generation) {
			return;
		}
		QTreeWidgetItem *target = nullptr;
		if (!handle.isEmpty()) {
			for (int i = 0; i < self->topLevelItemCount() && !target; ++i) {
				target = self->findHandle(self->topLevelItem(i), handle);
			}
			if (!target) {
				return;
			}
		}
		self->fill(target, result.toArray());
	});
}

void ExtensionTreeView::fill(QTreeWidgetItem *parent, const QJsonArray &children)
{
	if (parent) {
		qDeleteAll(parent->takeChildren());
	} else {
		clear();
	}
	for (const QJsonValue &v : children) {
		const QJsonObject o = v.toObject();
		auto *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(this);
		QString label = o.value(QStringLiteral("label")).toString();
		const QString description = o.value(QStringLiteral("description")).toString();
		item->setText(0, description.isEmpty() ? label : label + QStringLiteral("  ") + description);
		item->setToolTip(0, o.value(QStringLiteral("tooltip")).toString(label));
		item->setIcon(0, itemIcon(o.value(QStringLiteral("icon")).toString()));
		item->setData(0, HandleRole, o.value(QStringLiteral("handle")).toString());
		item->setData(0, ContextRole, o.value(QStringLiteral("contextValue")).toString());
		item->setData(0, PathRole, o.value(QStringLiteral("path")).toString());
		const QJsonObject command = o.value(QStringLiteral("command")).toObject();
		item->setData(0, CommandRole, command.value(QStringLiteral("command")).toString());
		item->setData(0, ArgsRole, command.value(QStringLiteral("args")).toArray());
		const int collapsible = o.value(QStringLiteral("collapsible")).toInt();
		if (collapsible > 0) {
			item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
			if (collapsible == 2) {
				item->setExpanded(true); // loads its children
			}
		}
	}
}

ExtensionViewPage::ExtensionViewPage(const QString &title, QWidget *parent)
	: QWidget(parent)
{
	m_layout = new QVBoxLayout(this);
	m_layout->setContentsMargins(8, 8, 8, 4);
	m_layout->setSpacing(4);
	auto *label = new QLabel(title.toUpper(), this);
	label->setObjectName(QStringLiteral("PanelTitle"));
	m_layout->addWidget(label);
}

QWidget *ExtensionViewPage::addView(const QString &viewId, const QString &name, ExtensionTreeView *tree, QWidget *titleActions)
{
	Q_UNUSED(viewId)
	auto *header = new QWidget(this);
	auto *h = new QHBoxLayout(header);
	h->setContentsMargins(0, 6, 0, 0);
	auto *toggle = new QToolButton(header);
	toggle->setObjectName(QStringLiteral("SectionHeader"));
	toggle->setText(name.toUpper());
	toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	toggle->setIcon(RYTE_THEME.icon(QStringLiteral("chevron-down")));
	toggle->setIconSize(QSize(12, 12));
	toggle->setAutoRaise(true);
	toggle->setStyleSheet(QStringLiteral("QToolButton#SectionHeader { font-weight: 600; color: %1; }").arg(RYTE_THEME.theme().color("textMuted").name()));
	h->addWidget(toggle);
	h->addStretch();
	if (titleActions) {
		titleActions->setParent(header);
		h->addWidget(titleActions);
	}
	m_layout->addWidget(header);
	tree->setParent(this);
	m_layout->addWidget(tree, 1);
	connect(toggle, &QToolButton::clicked, this, [tree, toggle] {
		tree->setVisible(!tree->isVisible());
		toggle->setIcon(RYTE_THEME.icon(tree->isVisible() ? QStringLiteral("chevron-down") : QStringLiteral("chevron-right")));
	});
	return header;
}
