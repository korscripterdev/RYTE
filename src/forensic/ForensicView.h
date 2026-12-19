#pragma once

#include "editor/EditorTab.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QTreeWidget;

// Hackable Studio forensics tool: find attacks in a web access log, match YARA-subset rules against
// files, and identify or dictionary-crack a hash. All local, defensive / CTF use.
class ForensicView : public EditorTab
{
	Q_OBJECT

public:
	enum Mode { Log = 0, Yara = 1, Hash = 2, Jwt = 3 };
	explicit ForensicView(int mode = Log, QWidget *parent = nullptr);
	QString title() const override { return tr("Forensics"); }
	QString iconName() const override { return QStringLiteral("shield"); }
	void setMode(int mode);

private:
	void run();
	void runLog();
	void runYara();
	void runHash();
	void runJwt();
	void pickTargets();
	void pickWordlist();

	QComboBox *m_mode;
	QStackedWidget *m_stack;
	QPlainTextEdit *m_logText;
	QPlainTextEdit *m_rules;
	QLineEdit *m_hash;
	QPlainTextEdit *m_jwt;
	QPushButton *m_run;
	QLabel *m_status;
	QTreeWidget *m_results;
	QStringList m_targetFiles;
	QString m_wordlist;
};
