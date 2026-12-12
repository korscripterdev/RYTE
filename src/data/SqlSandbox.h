#pragma once
#include "editor/EditorTab.h"
class QPlainTextEdit; class QTableWidget; class QLabel; class QProcess; class QTimer;
class SqlSandbox : public EditorTab
{
	Q_OBJECT
public:
	explicit SqlSandbox(const QString &query, QWidget *parent=nullptr);
	QString title() const override {return tr("SQL Sandbox");}
	QString iconName() const override {return QStringLiteral("database");}
private:
	void run();
	QString m_database;
	QPlainTextEdit *m_query;
	QTableWidget *m_results;
	QLabel *m_status;
	QProcess *m_process=nullptr;
	QTimer *m_debounce;
};
