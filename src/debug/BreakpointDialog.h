#pragma once

#include "debug/DebugManager.h"

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;

// Edits what a breakpoint does, like VS Code's breakpoint widget: one field at a time chosen in
// a list (Expression, Hit Count, Log Message), all three kept.
class BreakpointDialog : public QDialog
{
	Q_OBJECT

public:
	enum Field { Expression, HitCount, LogMessage };
	BreakpointDialog(const Breakpoint &breakpoint, Field first, QWidget *parent = nullptr);
	Breakpoint breakpoint() const { return m_bp; }

private:
	void store();          // the edit's text into the field shown
	void load(int field);  // show another field

	Breakpoint m_bp;
	QComboBox *m_kind;
	QLineEdit *m_edit;
	QLabel *m_hint;
	int m_field = Expression;
};
