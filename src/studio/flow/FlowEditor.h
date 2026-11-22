#pragma once

#include "editor/EditorTab.h"
#include "studio/flow/Flow.h"

#include <memory>

class QFormLayout;
class QGraphicsScene;
class QGraphicsView;
class QLabel;
class QPlainTextEdit;
class QTabWidget;
class QTreeWidget;
class QUndoStack;
class QWidget;

// Dev Studio › Flow: a program drawn as steps and arrows (.ryflow). The same program shows as
// nested blocks, runs here step by step with breakpoints and live variables, and exports to Python.
class FlowEditor : public EditorTab
{
	Q_OBJECT

public:
	explicit FlowEditor(const QString &path, QWidget *parent = nullptr);
	~FlowEditor() override;
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("play"); }
	bool isModified() const override;
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;

	// Used by the canvas items.
	void selectNode(const QString &id);
	void moveNode(const QString &id, QPointF pos);
	void connectPorts(const QString &from, const QString &port, const QString &to);
	QString nodeAt(QPointF scenePos) const;
	bool isBreakpoint(const QString &id) const { return m_breakpoints.contains(id); }
	QString runningNode() const;
	QString errorNode() const;

	bool exportPython();

private:
	void change(const std::function<void(Flow::Graph &)> &edit); // one undo step
	void rebuild();
	void showProperties();
	void showBlocks();
	void showRun();
	void addNode(const QString &type);
	void deleteSelected();
	void run(bool stepOnly);
	void stop();

	QString m_path;
	Flow::Graph m_graph;
	QString m_selected;
	QPair<QString, QString> m_selectedEdge; // from, port
	QSet<QString> m_breakpoints;
	std::unique_ptr<Flow::Runner> m_runner;
	QUndoStack *m_undo;
	QGraphicsScene *m_scene;
	QGraphicsView *m_view;
	QTabWidget *m_side;
	QWidget *m_properties;
	QFormLayout *m_form;
	QTreeWidget *m_blocks;
	QTreeWidget *m_variables;
	QPlainTextEdit *m_output;
	QLabel *m_status;
	bool m_updating = false;
};
