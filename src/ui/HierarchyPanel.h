#pragma once

#include "lsp/LspClient.h"

#include <QPointer>
#include <QWidget>

class QLabel;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

// Call hierarchy (incoming / outgoing calls) and type hierarchy (supertypes /
// subtypes) of a symbol, from the language server. Children load when a node
// is expanded; double-click opens a place, call sites are listed under calls.
class HierarchyPanel : public QWidget
{
	Q_OBJECT

public:
	explicit HierarchyPanel(QWidget *parent = nullptr);

	// kind: "call" or "type"; direction: incomingCalls, outgoingCalls, supertypes or subtypes.
	void showHierarchy(LspClient *client, const QString &kind, const QString &direction, const QList<LspHierarchyItem> &roots);

signals:
	void openLocation(const QString &path, int line, int column);

private:
	void rebuild();
	QTreeWidgetItem *addItem(QTreeWidgetItem *parent, const LspHierarchyItem &item, const QList<LspLocation> &sites);
	void loadChildren(QTreeWidgetItem *node);
	void updateTitle();

	QPointer<LspClient> m_client;
	QString m_kind;
	QString m_direction;
	QList<LspHierarchyItem> m_roots;
	QLabel *m_title;
	QToolButton *m_flip;
	QTreeWidget *m_tree;
	QList<LspHierarchyItem> m_items; // indexed by the item's data role
};
