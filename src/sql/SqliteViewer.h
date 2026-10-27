#pragma once

#include "editor/EditorTab.h"

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSqlQueryModel;
class QSqlTableModel;
class QTabWidget;
class QTableView;
class QTreeWidget;

// A SQLite database file: its tables and views with row counts, the rows of one (filter with a
// WHERE clause, edit and save or revert), its CREATE statement, and an SQL box (Ctrl+Enter runs
// the statement at the cursor or the selection).
class SqliteViewer : public EditorTab
{
	Q_OBJECT

public:
	explicit SqliteViewer(const QString &path, QWidget *parent = nullptr);
	~SqliteViewer() override;
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("list-tree"); }
	bool isModified() const override;
	bool save() override;
	void reload() override;
	static bool isDatabase(const QString &path); // the "SQLite format 3" header

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void loadSchema();
	void openTable(const QString &name, bool view);
	void applyFilter();
	void runSql();
	void setEditing(bool on);

	QString m_path;
	QString m_connection;
	QTreeWidget *m_objects;
	QTabWidget *m_tabs;
	QLineEdit *m_where;
	QPushButton *m_edit;
	QPushButton *m_saveRows;
	QPushButton *m_revert;
	QTableView *m_rows;
	QSqlTableModel *m_table = nullptr;
	QPlainTextEdit *m_structure;
	QPlainTextEdit *m_sql;
	QTableView *m_results;
	QSqlQueryModel *m_resultModel = nullptr;
	QLabel *m_status;
	QString m_current;
};
