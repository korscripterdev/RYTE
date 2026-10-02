#include "ui/HierarchyPanel.h"

#include "core/FileSearch.h"
#include "theme/ThemeManager.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

enum Roles { ItemRole = Qt::UserRole + 1, LoadedRole, PathRole, LineRole, ColumnRole };

QString kindIcon(int kind)
{
	switch (kind) {
	case 5: case 10: case 11: case 23: case 26:
		return QStringLiteral("list-tree"); // class, enum, interface, struct, type parameter
	case 6: case 9: case 12:
		return QStringLiteral("play"); // method, constructor, function
	default:
		return QStringLiteral("file-code");
	}
}

} // namespace

HierarchyPanel::HierarchyPanel(QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 4, 6, 4);
	layout->setSpacing(4);
	auto *header = new QHBoxLayout;
	m_title = new QLabel(tr("Run Show Call Hierarchy (Shift+Alt+H) or Show Type Hierarchy on a symbol."), this);
	m_title->setObjectName(QStringLiteral("Muted"));
	m_flip = new QToolButton(this);
	m_flip->setIcon(RYTE_THEME.icon(QStringLiteral("refresh")));
	m_flip->setAutoRaise(true);
	m_flip->setEnabled(false);
	header->addWidget(m_title, 1);
	header->addWidget(m_flip);
	layout->addLayout(header);
	m_tree = new QTreeWidget(this);
	m_tree->setHeaderHidden(true);
	m_tree->setIndentation(14);
	m_tree->setUniformRowHeights(true);
	layout->addWidget(m_tree, 1);

	connect(m_flip, &QToolButton::clicked, this, [this] {
		if (m_kind == QLatin1String("call")) {
			m_direction = m_direction == QLatin1String("incomingCalls") ? QStringLiteral("outgoingCalls") : QStringLiteral("incomingCalls");
		} else {
			m_direction = m_direction == QLatin1String("supertypes") ? QStringLiteral("subtypes") : QStringLiteral("supertypes");
		}
		rebuild();
	});
	connect(m_tree, &QTreeWidget::itemExpanded, this, &HierarchyPanel::loadChildren);
	connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *node) {
		const QString path = node->data(0, PathRole).toString();
		if (!path.isEmpty()) {
			emit openLocation(path, node->data(0, LineRole).toInt(), node->data(0, ColumnRole).toInt());
		}
	});
}

void HierarchyPanel::showHierarchy(LspClient *client, const QString &kind, const QString &direction, const QList<LspHierarchyItem> &roots)
{
	m_client = client;
	m_kind = kind;
	m_direction = direction;
	m_roots = roots;
	m_flip->setEnabled(true);
	rebuild();
}

void HierarchyPanel::updateTitle()
{
	const QString name = m_roots.isEmpty() ? QString() : m_roots.first().name;
	QString what;
	if (m_direction == QLatin1String("incomingCalls")) {
		what = tr("Callers of %1");
		m_flip->setToolTip(tr("Show Outgoing Calls"));
	} else if (m_direction == QLatin1String("outgoingCalls")) {
		what = tr("Calls from %1");
		m_flip->setToolTip(tr("Show Incoming Calls"));
	} else if (m_direction == QLatin1String("supertypes")) {
		what = tr("Supertypes of %1");
		m_flip->setToolTip(tr("Show Subtypes"));
	} else {
		what = tr("Subtypes of %1");
		m_flip->setToolTip(tr("Show Supertypes"));
	}
	m_title->setText(what.arg(name));
}

void HierarchyPanel::rebuild()
{
	m_tree->clear();
	m_items.clear();
	updateTitle();
	for (const LspHierarchyItem &root : std::as_const(m_roots)) {
		QTreeWidgetItem *node = addItem(nullptr, root, {});
		node->setExpanded(true);
	}
}

QTreeWidgetItem *HierarchyPanel::addItem(QTreeWidgetItem *parent, const LspHierarchyItem &item, const QList<LspLocation> &sites)
{
	auto *node = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
	const Theme &t = RYTE_THEME.theme();
	node->setText(0, item.detail.isEmpty() ? item.name : QStringLiteral("%1  —  %2").arg(item.name, item.detail));
	node->setIcon(0, RYTE_THEME.icon(kindIcon(item.kind), t.color(item.kind == 12 || item.kind == 6 ? "syntaxFunction" : "syntaxType")));
	node->setToolTip(0, FileSearch::displayPath(item.path) + QStringLiteral(":%1").arg(item.line + 1));
	node->setData(0, ItemRole, int(m_items.size()));
	node->setData(0, PathRole, item.path);
	node->setData(0, LineRole, item.line);
	node->setData(0, ColumnRole, item.character);
	m_items << item;
	// Call sites (where the call happens) as leaves.
	for (const LspLocation &site : sites) {
		auto *leaf = new QTreeWidgetItem(node);
		leaf->setText(0, tr("line %1").arg(site.line + 1) + QStringLiteral("  ") + FileSearch::displayPath(site.path));
		leaf->setForeground(0, t.color("textMuted"));
		leaf->setData(0, PathRole, site.path);
		leaf->setData(0, LineRole, site.line);
		leaf->setData(0, ColumnRole, site.character);
		leaf->setData(0, LoadedRole, true);
		leaf->setData(0, ItemRole, -1);
	}
	node->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
	return node;
}

void HierarchyPanel::loadChildren(QTreeWidgetItem *node)
{
	const int index = node->data(0, ItemRole).toInt();
	if (node->data(0, LoadedRole).toBool() || index < 0 || index >= m_items.size() || !m_client) {
		return;
	}
	node->setData(0, LoadedRole, true);
	auto *loading = new QTreeWidgetItem(node);
	loading->setText(0, tr("Loading…"));
	QPointer<HierarchyPanel> self(this);
	const QString direction = m_direction;
	QPersistentModelIndex where = m_tree->indexFromItem(node);
	m_client->requestHierarchy(direction, m_items.at(index), [self, where, direction](QList<QPair<LspHierarchyItem, QList<LspLocation>>> children) {
		if (!self || !where.isValid() || self->m_direction != direction) {
			return;
		}
		QTreeWidgetItem *parent = self->m_tree->itemFromIndex(where);
		if (!parent) {
			return;
		}
		// Remove "Loading…" (it is the first child we added).
		for (int i = parent->childCount() - 1; i >= 0; --i) {
			if (parent->child(i)->data(0, ItemRole).isNull()) {
				delete parent->takeChild(i);
			}
		}
		for (const auto &child : children) {
			self->addItem(parent, child.first, child.second);
		}
		if (children.isEmpty()) {
			auto *none = new QTreeWidgetItem(parent);
			none->setText(0, tr("No results"));
			none->setForeground(0, RYTE_THEME.theme().color("textMuted"));
			none->setData(0, ItemRole, -1);
		}
	});
}
