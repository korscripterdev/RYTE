#pragma once

#include "dbclient/DbClient.h"
#include "editor/EditorTab.h"

#include <QHash>
#include <QPointer>

class CodeEditor;
class QComboBox;
class QLabel;
class QPushButton;
class QStandardItemModel;
class QTableView;
class QTreeWidget;

// A PostgreSQL or MySQL / MariaDB server: its schemas, tables and columns, an SQL editor
// (Ctrl+Enter runs the statement at the cursor or the selection) and the result grid. The rows
// of a table with a primary key can be edited and saved as UPDATE statements.
class DbView : public EditorTab
{
	Q_OBJECT

public:
	explicit DbView(QWidget *parent = nullptr);
	~DbView() override;
	QString title() const override;
	QString iconName() const override { return QStringLiteral("list-tree"); }
	bool isModified() const override { return !m_edits.isEmpty(); }
	bool save() override;
	void reload() override { loadSchema(); }
	// Opens the connection dialog; true when a connection was saved (and connected).
	bool editConnection(bool create);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void fillConnections(const QString &select);
	void connectTo(const QString &id);
	void loadSchema();
	void runSql(const QString &sql, const QString &schema = {}, const QString &table = {});
	void runAtCursor();
	void openTable(const QString &schema, const QString &table);
	void showResult(const DbResult &r, const QString &schema, const QString &table, const QStringList &keys);
	void markEdited(int row, int column, const QVariant &value);
	void revert();
	void exportCsv();
	void setStatus(const QString &text, bool error);
	bool askDiscard();

	QComboBox *m_connections;
	QPushButton *m_cancel;
	QTreeWidget *m_schema;
	CodeEditor *m_sql;
	QTableView *m_grid;
	QStandardItemModel *m_model;
	QPushButton *m_save;
	QPushButton *m_revert;
	QLabel *m_status;
	QPointer<DbClient> m_client;
	DbResult m_result;                 // what the grid shows
	QString m_tableSchema, m_table;    // set when the grid is one table's rows
	QStringList m_keys;                // its primary key columns (editing needs them)
	QHash<QPair<int, int>, QVariant> m_edits; // (row, column) → new value
	bool m_saving = false;
	bool m_filling = false; // the grid changes, not the user
};
