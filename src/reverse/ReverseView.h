#pragma once

#include "editor/EditorTab.h"
#include "reverse/BinaryFile.h"
#include "reverse/Disassembler.h"
#include "reverse/FunctionScanner.h"

#include <QFutureWatcher>
#include <memory>
#include <atomic>

#include <QHash>

class BinaryView;
class QComboBox;
class QGraphicsScene;
class QGraphicsView;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProcess;
class QTemporaryDir;
class QStackedWidget;
class QToolButton;
class QTreeWidget;

// The reversing workspace, laid out like IDA: the functions window on the left (every function the
// binary has, with start address, length and attributes; double-click to go there), and
// disassembly, control-flow graph, decompiled C and file info beside it.
class ReverseView : public EditorTab
{
	Q_OBJECT

public:
	explicit ReverseView(const QString &path, Disasm::Arch arch, QWidget *parent = nullptr);
	~ReverseView() override;
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("cpu"); }
	void reload() override;

	void goTo(quint64 address);
	void showDecompiled(); // F5

signals:
	void openHexRequested(const QString &path, qint64 offset);
	void openRequested(); // pick another file
	void runRequested(const QString &command, const QString &cwd);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	enum Page { Disassembly, Graph, Decompiled, Info };
	void load();
	void listFunctions();
	void scanFunctions();								// finds call targets and sizes on a worker thread
	void fillFunctionList(const QList<FunctionScanner::Function> &functions);
	void selectFunctionRow(quint64 address);
	void showFunction(quint64 address, bool remember);
	void showPage(Page page);
	void drawGraph();
	QByteArray read(quint64 address, int size) const;
	QString nameAt(quint64 address) const;

	QString m_path;
	Disasm::Arch m_arch;
	QByteArray m_data;
	BinaryFile::Info m_info;
	QHash<quint64, QString> m_names;
	Disasm::Function m_function;
	QHash<int, quint64> m_lineTargets; // disassembly line → branch target
	QList<quint64> m_back;
	QTemporaryDir *m_tempDir = nullptr; // the image handed to the decompiler, written on the first F5
	QString m_imageLanguage;			// language it was written for
	QProcess *m_decompiler = nullptr;
	quint64 m_decompiledAddress = 0;			   // functions to return to with Esc

	QComboBox *m_archBox;
	QLineEdit *m_goTo;
	QList<QToolButton *> m_pageButtons;
	QLineEdit *m_filter;
	QLabel *m_functionsTitle;
	QTreeWidget *m_functions;
	QFutureWatcher<QList<FunctionScanner::Function>> m_scan;
	std::shared_ptr<std::atomic_bool> m_scanCancel;
	QLabel *m_status;
	QStackedWidget *m_pages;
	QPlainTextEdit *m_listing;
	QGraphicsView *m_graphView;
	QGraphicsScene *m_scene;
	QPlainTextEdit *m_decompiled;
	BinaryView *m_infoView;
};
