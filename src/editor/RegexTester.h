#pragma once

#include "editor/EditorTab.h"

class QCheckBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QTreeWidget;

// Regular expressions, live: every match in the test text is highlighted as you type the pattern,
// with its groups listed and the replacement previewed (PCRE2, the same engine as Find).
class RegexTester : public EditorTab
{
	Q_OBJECT

public:
	explicit RegexTester(const QString &pattern = QString(), const QString &text = QString(), QWidget *parent = nullptr);
	QString title() const override { return tr("Regex Tester"); }
	QString iconName() const override { return QStringLiteral("search"); }

private:
	void run();

	QLineEdit *m_pattern;
	QLineEdit *m_replace;
	QCheckBox *m_ignoreCase;
	QCheckBox *m_multiline;
	QCheckBox *m_dotAll;
	QCheckBox *m_extended;
	QLabel *m_status;
	QPlainTextEdit *m_text;
	QTreeWidget *m_matches;
	QPlainTextEdit *m_result;
};
