#pragma once

#include "editor/EditorTab.h"
#include "websec/ExposeScan.h"
#include "websec/InjectScan.h"
#include "websec/MisconfigScan.h"
#include "websec/SqlScan.h"
#include "websec/XssScan.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

// Hackable Studio tool: test a URL's query parameters for reflected XSS or SQL injection. One
// target, GET only, for software you own or are allowed to analyse.
class WebSecView : public EditorTab
{
	Q_OBJECT

public:
	enum Mode { Xss = 0, Sql = 1, Expose = 2, Inject = 3, Misconfig = 4 };
	explicit WebSecView(int mode = Xss, const QString &url = {}, QWidget *parent = nullptr);
	QString title() const override { return tr("Web Security Scanner"); }
	QString iconName() const override { return QStringLiteral("shield"); }
	void setMode(int mode);

private:
	void startOrStop();
	bool scanning() const;

	Xss::Scanner *m_xss;
	Sql::Scanner *m_sql;
	Expose::Scanner *m_expose;
	Inject::Scanner *m_inject;
	Misconfig::Scanner *m_misconfig;
	QComboBox *m_mode;
	QLineEdit *m_url;
	QPushButton *m_scan;
	QLabel *m_status;
	QTreeWidget *m_results;
};
