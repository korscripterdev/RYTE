#pragma once

#include "codemap/CodeMap.h"
#include "editor/EditorTab.h"

class CallGraph3D;
class QGraphicsView;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTabWidget;
class QTreeWidget;

// The project as pictures and lists: the class hierarchy, who calls a function and what it
// calls, which files a file imports and is imported by, the most complex functions and the
// functions nothing names. Double-click anything to open it.
class CodeMapView : public EditorTab
{
	Q_OBJECT

public:
	explicit CodeMapView(const QString &root, QWidget *parent = nullptr);
	QString title() const override { return tr("Code Map"); }
	QString iconName() const override { return QStringLiteral("codemap"); }
	void reload() override { analyze(); }

signals:
	void openLocation(const QString &path, int line);

private:
	void analyze();
	void fill();
	void drawClasses();
	void drawCalls();
	void drawFiles();

	QString m_root;
	bool m_compiler = false;
	CodeMap::Map m_map;
	QPushButton *m_analyze;
	QLineEdit *m_filter;
	QLabel *m_status;
	QTabWidget *m_tabs;
	QGraphicsView *m_classes;
	QListWidget *m_functionList;
	QGraphicsView *m_calls;
	QListWidget *m_fileList;
	QGraphicsView *m_files;
	CallGraph3D *m_calls3d;
	QTreeWidget *m_complexity;
	QTreeWidget *m_unused;
};
