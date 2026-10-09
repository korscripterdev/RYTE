#pragma once

#include "data/JsonNode.h"
#include "editor/EditorTab.h"

#include <QPointer>
#include <QTimer>

class CodeEditorTab;
class QLabel;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

// The JSON document of an editor as a tree that follows edits: search keys and values, copy a
// value's path ($.a[0].b) or JSON, edit a scalar in place, jump to it in the source.
class JsonTreeView : public EditorTab
{
	Q_OBJECT

public:
	JsonTreeView(CodeEditorTab *source, QWidget *parent = nullptr);
	QString title() const override;
	QString iconName() const override { return QStringLiteral("list-tree"); }
	CodeEditorTab *source() const { return m_source; }

signals:
	void showLineRequested(CodeEditorTab *source, int line);

private:
	void reparse();
	void fill(QTreeWidgetItem *item, const JsonNode &node, const QString &path);
	void addChildren(QTreeWidgetItem *item);
	const JsonNode *nodeAt(const QString &path) const;
	void findNext(bool backwards);
	void reveal(const QString &path);
	void editValue(QTreeWidgetItem *item);
	QString valueText(const JsonNode &node) const;

	QPointer<CodeEditorTab> m_source;
	JsonNode m_root;
	QTreeWidget *m_tree;
	QLineEdit *m_search;
	QLabel *m_info;
	QTimer m_timer;
	QStringList m_matches;
	int m_matchIndex = -1;
	bool m_editing = false;
	bool m_valid = false;
};
