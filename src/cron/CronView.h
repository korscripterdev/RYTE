#pragma once

#include "cron/Cron.h"
#include "editor/EditorTab.h"

#include <functional>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;

// Scheduled jobs: a cron expression explained with its next runs, the crontab of this computer
// or an SSH host to read and edit, and the systemd timers there.
class CronView : public EditorTab
{
	Q_OBJECT

public:
	explicit CronView(QWidget *parent = nullptr);
	QString title() const override { return tr("Scheduled Jobs"); }
	QString iconName() const override { return QStringLiteral("clock"); }
	void reload() override { load(); }

signals:
	void openLocation(const QString &path, int line);

private:
	void explain();
	void load();
	void loadTimers();
	void fillTable();
	void tableEdited(int row, int column);
	void saveCrontab();
	void openTimerUnit();
	// Runs a command here or, for an SSH host, on it; `done` gets exit code, stdout, stderr.
	void run(const QString &command, const QByteArray &input, std::function<void(int, const QString &, const QString &)> done);
	bool local() const;

	QLineEdit *m_expression;
	QLabel *m_meaning;
	QComboBox *m_machine;
	QTableWidget *m_table;
	QPushButton *m_save;
	QLabel *m_status;
	QPlainTextEdit *m_timers;
	QList<Cron::Line> m_lines;
	bool m_filling = false;
	bool m_dirty = false;
};
