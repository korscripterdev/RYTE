#pragma once

#include "editor/EditorTab.h"
#include "project/Snapshots.h"

class QLabel;
class QListWidget;
class QPushButton;
class QTreeWidget;

// Workspace › Recovery Center: the project's snapshots, what changed since each one, and putting
// single files or the whole project back (after saving the current state). Long work runs off the
// UI thread.
class RecoveryCenter : public EditorTab
{
	Q_OBJECT

public:
	explicit RecoveryCenter(const QString &root, QWidget *parent = nullptr);
	QString title() const override { return tr("Recovery Center"); }
	QString iconName() const override { return QStringLiteral("restart"); }
	void reload() override { refresh(); }

signals:
	void diffRequested(const QString &title, const QString &leftLabel, const QString &leftText, const QString &path, const QString &rightLabel, const QString &rightText);
	void message(const QString &text, bool error);

private:
	void refresh();
	void showChanges();
	void createCheckpoint();
	void restoreSelected(bool all);
	void deleteSnapshot();
	void runVerify();
	QString selectedId() const;
	void setBusy(bool busy, const QString &text = QString());

	QString m_root;
	QListWidget *m_snapshots;
	QTreeWidget *m_changes;
	QLabel *m_status;
	QList<QPushButton *> m_buttons;
	Snapshots::Snapshot m_current;
};
