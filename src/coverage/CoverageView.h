#pragma once

#include "coverage/Coverage.h"
#include "editor/EditorTab.h"

#include <QFileSystemWatcher>
#include <QProcessEnvironment>
#include <QTemporaryDir>

#include <memory>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProcess;
class QTabWidget;
class QTreeWidget;

// Line coverage in a tab: every file with its covered lines and percentage, the totals, and
// the program's output when RYTE ran it. The report is watched, so running the tests again
// (jest --coverage, pytest --cov, ctest + gcovr…) updates the view and the editors.
class CoverageView : public EditorTab
{
	Q_OBJECT

public:
	CoverageView(const QString &root, QWidget *parent = nullptr);
	~CoverageView() override;

	QString title() const override { return tr("Coverage"); }
	QString iconName() const override { return QStringLiteral("check"); }

	bool loadReport(const QString &path);
	// mode "run": target is a script; "module": target is a module name (e.g. pytest).
	// root: the folder whose files are traced (and the working directory).
	void runPython(const QString &python, const QProcessEnvironment &env, const QString &mode, const QString &target, const QStringList &args, const QString &root);
	const Coverage &coverage() const { return m_coverage; }
	bool showInEditors() const;
	void setShowInEditors(bool show);

signals:
	void coverageChanged(); // new data, or shown / hidden in the editors
	void openLocation(const QString &path, int line, int column); // 0-based line

private:
	void fill();
	void setMessage(const QString &text, bool error);
	void applyFilter();

	QString m_root;
	Coverage m_coverage;
	QFileSystemWatcher m_watcher;
	std::unique_ptr<QTemporaryDir> m_dir;
	QProcess *m_process = nullptr;
	QLabel *m_summary;
	QCheckBox *m_show;
	QLineEdit *m_filter;
	QTabWidget *m_tabs;
	QTreeWidget *m_table;
	QPlainTextEdit *m_output;
};
