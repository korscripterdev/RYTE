#pragma once

#include "editor/EditorTab.h"
#include "reverse/AnalysisDb.h"
#include "reverse/BinaryDiff.h"
#include "reverse/BinaryFile.h"
#include "reverse/Disassembler.h"
#include "reverse/FunctionScanner.h"

#include <QFutureWatcher>
#include <memory>
#include <atomic>

#include <QHash>

class BinaryView;
class DapClient;
namespace Emu {
class Machine;
}
class QJsonObject;
class QKeyEvent;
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
// disassembly, control-flow graph, decompiled C, strings and file info beside it. Cross-references
// (X), names (N), comments (;), function prototypes (Y) and C types (Shift+F1) work as in IDA and
// are kept in an analysis database beside the binary.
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
	void renameHere();	   // N
	void commentHere();	   // ;
	void setPrototype();   // Y
	void showXrefs();	   // X
	void editTypes();	   // Shift+F1
	void makeSignatures(); // from this binary's named functions, for recognizing them in stripped ones
	void patchBytes();	   // the instruction on the cursor's line
	void nopHere();
	void invertCondition();
	void revertPatch();
	void savePatched(); // a copy of the file with the patches
	void compareWith(); // another build of the same program, function by function
	void toggleBreakpoint(); // F2, on the cursor's instruction
	void debugContinue();	 // F9: start, or continue
	void debugStepInto();	 // F7
	void debugStepOver();	 // F8
	void debugStepOut();	 // Ctrl+F7
	void debugPause();
	void debugStop(); // Ctrl+F2
	void emulateHere(); // Shift+F9: run the code from the cursor's instruction in the emulator, with the debug keys

signals:
	void openHexRequested(const QString &path, qint64 offset);
	void openRequested(); // pick another file
	void runRequested(const QString &command, const QString &cwd);
	void diffRequested(const QString &title, const QString &leftLabel, const QString &leftText, const QString &rightLabel, const QString &rightText);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	enum DebugState { DebugOff, DebugStarting, DebugRunning, DebugStopped };
	enum Page { Disassembly, Graph, Calls, Decompiled, Strings, Compare, Info };
	struct Comparison {
		QList<BinaryDiff::Pair> pairs;
		QList<FunctionScanner::Function> other; // the other file's functions
	};
	struct Analysis {
		FunctionScanner::Result scan;
		QList<BinaryFile::StringHit> strings;
	};
	void load();
	void listFunctions();
	void scanFunctions();								// finds call targets and sizes on a worker thread
	void fillFunctionList(const QList<FunctionScanner::Function> &functions);
	void selectFunctionRow(quint64 address);
	void showFunction(quint64 address, bool remember);
	void showPage(Page page);
	void drawGraph();
	void drawCalls(); // the shown function between its callers and the functions it calls
	QByteArray read(quint64 address, int size) const;
	QString nameAt(quint64 address) const;
	QString nameOf(quint64 address) const; // the user's name, a symbol's or an import's; empty when unnamed
	quint64 here() const;				   // what N and X act on: the selected function or string, the reference on the line, or the function
	quint64 lineAddress() const;		   // the instruction on the cursor's line, else the function
	void goToIn(quint64 function, quint64 address);
	QString loadDb(); // returns a note for the status bar
	void saveDb();
	void edited(bool names); // redraw after a change to the database, keeping the place
	void fillStrings();
	qint64 fileOffset(quint64 address, int size) const; // -1 unless all of it is in the file
	QString applyPatches();							   // the database's patches onto m_data; returns a note
	bool instructionHere(Disasm::Insn *insn);
	bool writePatch(quint64 address, const QByteArray &bytes);
	QWidget *buildComparePage();
	void fillCompare();
	void showPair(int index); // side by side in a diff tab
	QWidget *buildDebugPanel();
	void setDebugState(DebugState state, const QString &note = QString());
	void debugLog(const QString &text);
	void sendBreakpoints();
	void onDebugStopped(const QJsonObject &body);
	void loadRegisters(int frameId);
	void goToRuntime(quint64 address); // an address in the running program, slide and all
	void step(const QString &command);
	void endDebug();
	void markLines(); // breakpoints and the current instruction in the listing
	bool handleKey(QKeyEvent *event);

	QString m_path;
	Disasm::Arch m_arch;
	QByteArray m_data;
	BinaryFile::Info m_info;
	QHash<quint64, QString> m_names;
	Disasm::Function m_function;
	QHash<int, quint64> m_lineTargets; // disassembly line → branch target
	QHash<int, quint64> m_lineRefs;	   // disassembly line → data it refers to
	QHash<int, quint64> m_lineAddress; // disassembly line → instruction or block
	AnalysisDb::Db m_db;
	QString m_dbPath;	   // where the database was found or last saved
	QString m_sha256;	   // of m_data
	bool m_dbBroken = false; // unreadable on disk: never overwrite it
	QHash<quint64, QString> m_dataNames; // imported symbols' slots
	QList<FunctionScanner::Xref> m_xrefs; // sorted by target
	QList<FunctionScanner::Function> m_scanned; // the last scan's functions
	QList<BinaryFile::StringHit> m_stringHits;
	QHash<quint64, QString> m_stringAt; // address of a string's first character → text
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
	QFutureWatcher<Analysis> m_scan;
	std::shared_ptr<std::atomic_bool> m_scanCancel;
	QLabel *m_status;
	QStackedWidget *m_pages;
	QPlainTextEdit *m_listing;
	QGraphicsView *m_graphView;
	QGraphicsScene *m_scene;
	QGraphicsView *m_callView;
	QGraphicsScene *m_callScene;
	QPlainTextEdit *m_decompiled;
	QLineEdit *m_stringFilter;
	QTreeWidget *m_strings;
	BinaryView *m_infoView;
	QLabel *m_compareSummary;
	QComboBox *m_compareFilter;
	QTreeWidget *m_compareList;
	QFutureWatcher<Comparison> m_compare;
	std::shared_ptr<std::atomic_bool> m_compareCancel;
	QString m_comparePath;
	BinaryDiff::Side m_otherSide;
	QList<BinaryDiff::Pair> m_pairs;
	QList<FunctionScanner::Function> m_otherFunctions;
	QWidget *m_debugPanel;
	QToolButton *m_debugRun;
	QList<QToolButton *> m_debugControls; // step into, step over, run to return, pause, stop
	QLineEdit *m_debugArgs;
	QLabel *m_debugState;
	QTreeWidget *m_registers;
	QTreeWidget *m_stack;
	QPlainTextEdit *m_debugOutput;
	DapClient *m_dap = nullptr;
	DebugState m_debugStateValue = DebugOff;
	quint64 m_slide = 0; // where the program was loaded, less where the file asks to be
	bool m_slideKnown = false;
	int m_threadId = 0;
	quint64 m_entryBreak = 0; // a breakpoint of our own at the entry, when the user set none
	quint64 m_pc = 0;		  // the stopped instruction, as a file address
	bool m_pcValid = false;
	QHash<QString, QString> m_previousRegisters;
	// The emulator (ReverseViewEmulate.cpp): while it runs, the debug keys and panel drive it.
	enum EmuAction { EmuStep, EmuStepOver, EmuRunToReturn, EmuContinue };
	void emulate(EmuAction action);
	void showEmulator(const QString &note);
	void endEmulation();
	Emu::Machine *m_emu = nullptr;
	QMetaObject::Connection m_emuEdits;
};
