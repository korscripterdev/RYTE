#pragma once

#include "ai/AiActions.h"

#include <QWidget>

class QComboBox;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

// What the AI changed, chat by chat: every file written, edited or deleted and every command,
// with a diff of each file change, undo for one change, a whole chat or everything from one
// message on, and a jump to the chat that made it.
class AiChangesView : public QWidget
{
	Q_OBJECT

public:
	explicit AiChangesView(QWidget *parent = nullptr);
	void setCurrentChat(const QString &chatId);
	void refresh();

signals:
	void diffRequested(const QString &title, const QString &leftLabel, const QString &leftText, const QString &path, const QString &rightLabel,
		const QString &rightText);
	void openFileRequested(const QString &path);
	void openChatRequested(const QString &chatId);
	void showOutputRequested(const QString &actionId); // commands: their terminal log
	void message(const QString &text, bool error);

private:
	void showDiff(const AiActionLog::Action &a);
	void undo(const QString &id);
	void undoChat(const QString &chatId, int fromMessage);
	void contextMenu(const QPoint &pos);
	QString selectedId() const;

	QString m_chatId;
	QComboBox *m_scope;
	QTreeWidget *m_tree;
	QPushButton *m_undoChat;
	QLabel *m_summary;
};

// The commands the AI ran in one chat, running and finished, with their live output and a Stop
// button for the running ones.
class AiTerminalsView : public QWidget
{
	Q_OBJECT

public:
	explicit AiTerminalsView(QWidget *parent = nullptr);
	void setCurrentChat(const QString &chatId);
	void select(const QString &actionId);
	void refresh();

private:
	void showSelected();

	QString m_chatId;
	QListWidget *m_list;
	QPlainTextEdit *m_log;
	QPushButton *m_stop;
	QLabel *m_info;
};
