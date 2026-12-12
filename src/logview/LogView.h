#pragma once

#include "editor/EditorTab.h"

class QCheckBox;
class QLabel;
class QLineEdit;
class QListView;
class QTimer;
class LogLinesModel;

// A log or any big text file, read-only, with only the lines that matter shown: words to show and
// to hide, errors and warnings only. The file is not changed; double-click opens a line in an editor.
class LogView : public EditorTab
{
	Q_OBJECT

public:
	explicit LogView(const QString &path, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("list-tree"); }
	void reload() override;

signals:
	void openLocation(const QString &path, int line);

private:
	void refilter();

	QString m_path;
	QStringList m_lines;
	QLineEdit *m_show;
	QLineEdit *m_hide;
	QCheckBox *m_problems;
	QListView *m_list;
	LogLinesModel *m_model;
	QLabel *m_status;
	QTimer *m_timer;
};
