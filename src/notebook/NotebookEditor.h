#pragma once

#include "editor/EditorTab.h"
#include "notebook/Notebook.h"

#include <QHash>
#include <QTimer>

class CodeEditor;
class NotebookKernel;
class QComboBox;
class QFrame;
class QLabel;
class QScrollArea;
class QToolButton;
class QVBoxLayout;

// A Jupyter notebook (.ipynb) in a tab: code, Markdown and raw cells, run one at a time or all
// together in a Python kernel that keeps its variables, with text, tables (HTML), pictures,
// Markdown and errors shown under each cell. Saved in Jupyter's own format, outputs included.
//
// Keys inside a cell: Shift+Enter runs it and moves to the next one (adding a cell at the end),
// Ctrl+Enter runs it and stays, Alt+Enter runs it and inserts a cell below. Escape leaves a
// Markdown cell and shows it rendered; double-click shows the source again.
class NotebookEditor : public EditorTab
{
	Q_OBJECT

public:
	NotebookEditor(const QString &path, const QString &workspace, QWidget *parent = nullptr);
	~NotebookEditor() override;

	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("file-code"); }
	bool isModified() const override { return m_modified; }
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;

	void runAll();
	void runCell(int index);
	void interrupt();
	void restartKernel();
	void clearOutputs();
	void insertCell(int index, const QString &type);
	int cellCount() const { return m_cells.size(); }
	int currentCell() const { return m_current; }

private:
	struct Cell {
		NotebookCell data;
		QFrame *frame = nullptr;
		QLabel *prompt = nullptr;
		QComboBox *type = nullptr;
		CodeEditor *editor = nullptr;
		QLabel *rendered = nullptr; // Markdown cells, when not editing
		QVBoxLayout *outputs = nullptr;
		int runId = -1;             // kernel id while queued or running
		bool outputsDirty = false;
	};

	void load();
	void rebuild();
	QFrame *buildCell(Cell &cell);
	void setCellType(int index, const QString &type);
	void showCellOutputs(Cell &cell);
	QWidget *outputWidget(const QJsonObject &output);
	void renderMarkdown(Cell &cell, bool rendered);
	void updatePrompt(Cell &cell);
	void fitEditor(CodeEditor *editor);
	void focusCell(int index, bool editor = true);
	void moveCell(int index, int delta);
	void deleteCell(int index);
	void setModified(bool modified);
	void syncSources();
	void updateStatus();
	void ensureKernel();
	int indexOfRun(int id) const;
	int indexOfWidget(const QObject *object) const;
	bool eventFilter(QObject *watched, QEvent *event) override;

	QString m_path;
	QString m_workspace;
	Notebook m_notebook;
	QList<Cell> m_cells;
	NotebookKernel *m_kernel = nullptr;
	QScrollArea *m_scroll;
	QWidget *m_list;
	QVBoxLayout *m_listLayout;
	QLabel *m_status;
	QLabel *m_error;
	QToolButton *m_interrupt;
	QTimer m_outputTimer;
	QString m_pythonLabel;
	int m_current = 0;
	bool m_modified = false;
	bool m_canRun = true;  // false for notebooks of other languages
	bool m_broken = false; // the file could not be read: saving is refused
};
