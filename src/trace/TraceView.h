#pragma once

#include "editor/EditorTab.h"
#include "trace/Trace.h"

#include <QProcessEnvironment>

#include <memory>

class QLabel;
class QListWidget;
class QPlainTextEdit;
class QProcess;
class QPushButton;
class QSlider;
class QTemporaryDir;
class QTreeWidget;

// Time-travel debugging for Python: records every line a program runs with its local variables
// into a .trace, then lets you drag back and forth through the run; the editor follows the line.
class TraceView : public EditorTab
{
	Q_OBJECT

public:
	explicit TraceView(QWidget *parent = nullptr);
	~TraceView() override;
	QString title() const override;
	QString iconName() const override { return QStringLiteral("clock"); }
	QString filePath() const override { return m_path; }

	void record(const QString &python, const QProcessEnvironment &env, const QString &script);
	bool openTrace(const QString &path);
	void goTo(int step);
	int current() const { return m_step; }
	const Trace &trace() const { return m_trace; }

signals:
	void showLine(const QString &path, int line); // 0-based

private:
	void loaded();
	void saveAs();

	Trace m_trace;
	QString m_path;   // the saved .trace, empty while it is only in the temporary folder
	QString m_source; // where the loaded trace is on disk
	int m_step = -1;
	std::unique_ptr<QTemporaryDir> m_dir;
	QProcess *m_process = nullptr;
	QLabel *m_status;
	QSlider *m_slider;
	QListWidget *m_steps;
	QTreeWidget *m_locals;
	QPlainTextEdit *m_output;
	QPushButton *m_save;
};
