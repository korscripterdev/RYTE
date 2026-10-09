#include "debug/BreakpointDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

BreakpointDialog::BreakpointDialog(const Breakpoint &breakpoint, Field first, QWidget *parent)
	: QDialog(parent)
	, m_bp(breakpoint)
{
	setWindowTitle(tr("Breakpoint on Line %1").arg(breakpoint.line + 1));
	setMinimumWidth(460);
	auto *layout = new QVBoxLayout(this);
	auto *row = new QHBoxLayout;
	m_kind = new QComboBox(this);
	m_kind->addItem(tr("Expression"));
	m_kind->addItem(tr("Hit Count"));
	m_kind->addItem(tr("Log Message"));
	m_edit = new QLineEdit(this);
	m_edit->setClearButtonEnabled(true);
	row->addWidget(m_kind);
	row->addWidget(m_edit, 1);
	layout->addLayout(row);
	m_hint = new QLabel(this);
	m_hint->setObjectName(QStringLiteral("Muted"));
	m_hint->setWordWrap(true);
	layout->addWidget(m_hint);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::accepted, this, [this] {
		store();
		accept();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	m_kind->setCurrentIndex(first);
	load(first);
	connect(m_kind, &QComboBox::currentIndexChanged, this, [this](int field) {
		store();
		load(field);
	});
	m_edit->setFocus();
}

void BreakpointDialog::store()
{
	const QString text = m_edit->text().trimmed();
	if (m_field == Expression) {
		m_bp.condition = text;
	} else if (m_field == HitCount) {
		m_bp.hitCondition = text;
	} else {
		m_bp.logMessage = text;
	}
}

void BreakpointDialog::load(int field)
{
	m_field = field;
	const QSignalBlocker blocker(m_edit);
	if (field == Expression) {
		m_edit->setText(m_bp.condition);
		m_edit->setPlaceholderText(tr("Break when the expression is true, e.g. count > 10"));
		m_hint->setText(tr("The expression is evaluated by the debugger in the program's language."));
	} else if (field == HitCount) {
		m_edit->setText(m_bp.hitCondition);
		m_edit->setPlaceholderText(tr("Break after this many hits, e.g. 5"));
		m_hint->setText(tr("debugpy and lldb-dap also accept forms like >= 10 or % 3 (every third hit)."));
	} else {
		m_edit->setText(m_bp.logMessage);
		m_edit->setPlaceholderText(tr("Message to log, e.g. i = {i}, name = {user.name}"));
		m_hint->setText(tr("A logpoint prints to the Debug Console instead of stopping; expressions in { } are filled in."));
	}
}
