#pragma once

#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QObject>
#include <QPointer>

#include <optional>

class QProcess;

// Everything the AI chat changed or ran, per chat: files written, edited and deleted (with the
// content before and after, for diffs and to undo them) and commands with their output. Saved
// next to the chat ("<chat>.actions.json") so it survives restarts.
class AiActionLog : public QObject
{
	Q_OBJECT

public:
	enum class Kind { Write, Edit, Delete, Command };

	struct Action {
		QString id;
		QString chatId;
		QString chatTitle;
		int message = 0; // index of the user message the action answered
		Kind kind = Kind::Write;
		QDateTime time;
		// Files
		QString path;
		bool existed = false;	// the file was there before
		QByteArray before;
		QByteArray after;
		bool tooLarge = false;	// contents not kept: cannot be undone
		// Commands
		QString command;
		QString folder;
		QString output;
		int exitCode = 0;
		bool running = false;
		bool stopped = false;
		// Both
		bool reverted = false;

		bool isFile() const { return kind != Kind::Command; }
		bool revertible() const { return isFile() && !tooLarge && !reverted; }
	};

	static AiActionLog &instance();
	void setDirectory(const QString &chatsDir);

	// Records a file change; `before` is read by the caller before changing the file.
	QString recordFile(const QString &chatId, const QString &chatTitle, int message, Kind kind, const QString &path, bool existed, const QByteArray &before,
		const QByteArray &after);
	// Starts a command; output and the exit code arrive through the returned process.
	QString startCommand(const QString &chatId, const QString &chatTitle, int message, const QString &command, const QString &folder, QProcess *process);
	void stopCommand(const QString &id);

	QList<Action> actions(const QString &chatId) const;
	QList<Action> allActions() const; // every chat, newest first
	std::optional<Action> action(const QString &id) const;

	// Undo. A file changed again since the AI touched it is only restored when `force` is set;
	// `conflict` reports it. Returns false with `error` when it could not be done.
	bool revert(const QString &id, bool force, bool *conflict, QString *error);
	// Undoes the chat's file changes made for message >= fromMessage, newest first.
	int revertChat(const QString &chatId, int fromMessage, bool force, QStringList *conflicts, QStringList *errors);

	void forgetChat(const QString &chatId);
	QString exportMarkdown(const QString &chatId) const;
	QJsonArray toJson(const QString &chatId) const;

signals:
	void changed(const QString &chatId);
	void commandOutput(const QString &id, const QString &text); // live logs

private:
	explicit AiActionLog(QObject *parent = nullptr);
	void load(const QString &chatId) const;
	void persist(const QString &chatId) const;
	Action *find(const QString &id);
	QString file(const QString &chatId) const;

	QString m_dir;
	mutable QHash<QString, QList<Action>> m_byChat;
	QHash<QString, QPointer<QProcess>> m_processes;
};
