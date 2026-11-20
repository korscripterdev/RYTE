#pragma once

#include "editor/EditorTab.h"
#include "reverse/CompilerOutput.h"

#include <QPointer>
#include <QTimer>

class CodeEditorTab;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProcess;
class QScrollArea;
class QTabWidget;

// C / C++ beside the editor, as you type: the assembly the compiler makes of it (each line tied to
// its source line in both directions) and the memory layout of every struct, with padding.
class CompilerView : public EditorTab
{
	Q_OBJECT

public:
	CompilerView(CodeEditorTab *source, int page, QWidget *parent = nullptr);
	QString filePath() const override;
	QString title() const override;
	QString iconName() const override { return QStringLiteral("cpu"); }
	void reload() override { compile(); }
	void showPage(int page);

private:
	void compile();
	void showAssembly(const QString &assembly);
	void showLayouts(const QString &dump);
	void highlightFromSource();

	QPointer<CodeEditorTab> m_source;
	QTabWidget *m_tabs;
	QLineEdit *m_flags;
	QLabel *m_status;
	QPlainTextEdit *m_asm;
	QScrollArea *m_layoutScroll;
	QList<CompilerOutput::AsmLine> m_lines;
	QPointer<QProcess> m_asmProcess;
	QPointer<QProcess> m_layoutProcess;
	QTimer m_timer;
	QString m_temp;
};
