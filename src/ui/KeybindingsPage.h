#pragma once

#include "editor/EditorTab.h"

#include <QKeySequence>
#include <QList>

class QAction;
class QLabel;
class QLineEdit;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

// Keyboard Shortcuts editor (Ctrl+K Ctrl+S), like VS Code's: every command with
// its keys, search by name or by pressing keys, and change / add / remove /
// reset a binding. Changes go to keybindings.json.
class KeybindingsPage : public EditorTab
{
	Q_OBJECT

public:
	KeybindingsPage(const QList<QAction *> &commands, QWidget *parent = nullptr);

	QString title() const override;
	QString iconName() const override { return QStringLiteral("settings"); }

signals:
	void openFileRequested(const QString &path);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void rebuild();
	void filter();
	QAction *actionOf(QTreeWidgetItem *item) const;
	void editKeys(QAction *action, bool add);
	void showMenu(const QPoint &pos);

	QList<QAction *> m_commands;
	QLineEdit *m_search;
	QToolButton *m_record;
	QLabel *m_count;
	QTreeWidget *m_tree;
	QKeySequence m_recorded;
	qint64 m_lastKeyTime = 0;
};

// Small dialog that records a key combination (up to two chords).
QKeySequence captureKeys(QWidget *parent, const QString &command, const QList<QAction *> &commands, const QAction *self);
