#pragma once

#include "lsp/LspClient.h"

#include <QPointer>
#include <QWidget>

class CodeEditorTab;
class QLineEdit;
class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

// Symbol tree of the active editor (shown in the secondary side bar).
class OutlinePanel : public QWidget
{
	Q_OBJECT

public:
	explicit OutlinePanel(QWidget *parent = nullptr);
	void setSource(CodeEditorTab *tab);
	static QString kindIcon(int kind);
	static QString kindName(int kind); // "Classes", "Functions" … (LSP SymbolKind)

private:
	void rebuild();
	void addSymbols(QTreeWidgetItem *parent, const QList<LspSymbol> &symbols, const QString &filter);
	void syncSelection();

	QPointer<CodeEditorTab> m_source;
	QLineEdit *m_filter;
	QLabel *m_empty;
	QTreeWidget *m_tree;
	QMetaObject::Connection m_symbolsConnection;
	QMetaObject::Connection m_cursorConnection;
};
