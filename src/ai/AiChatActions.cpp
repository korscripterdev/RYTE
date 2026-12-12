// The AI chat's actions on the user's files and shell: permissions, the change log behind the
// Changes and Terminals pages, and exporting a chat.
#include "ai/AiActions.h"
#include "ai/AiChangesView.h"
#include "ai/AiChatPanel.h"
#include "ai/AiPermissions.h"

#include "core/Settings.h"
#include "ui/ReadableBrowser.h"

#include <QActionGroup>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>

namespace {

QByteArray readBytes(const QString &path, bool *ok)
{
	QFile f(path);
	*ok = f.open(QIODevice::ReadOnly);
	return *ok ? f.readAll() : QByteArray();
}

bool writeBytes(const QString &path, const QByteArray &data, QString *error)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
		*error = f.errorString();
		return false;
	}
	return true;
}

} // namespace

int AiChatPanel::currentMessage() const
{
	int users = 0;
	for (const Ai::Message &m : std::as_const(m_messages)) {
		users += m.role == QLatin1String("user");
	}
	return users;
}

QString AiChatPanel::chatTitle() const
{
	for (const Ai::Message &m : std::as_const(m_messages)) {
		if (m.role == QLatin1String("user")) {
			return m.text.simplified().left(60);
		}
	}
	return QString();
}

bool AiChatPanel::permitted(int kind, const QString &path, bool inside, bool createdByAi, const QString &command, const QString &title, const QString &question)
{
	AiPermissions::Request r;
	r.kind = AiPermissions::Kind(kind);
	r.path = path;
	r.insideFolder = inside;
	r.createdByAi = createdByAi;
	r.command = command;
	QString reason;
	if (AiPermissions::decide(r, &reason) == AiPermissions::Decision::Run) {
		return true;
	}
	const QString text = reason.isEmpty() ? question : question + QStringLiteral("\n\n") + reason;
	return QMessageBox::question(this, title, text, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
}

void AiChatPanel::runFileTool(const Ai::ToolCall &call, std::function<void(QString, bool)> done)
{
	const QJsonObject a = call.arguments;
	bool inside = false;
	const QString path = resolvePath(a.value(QStringLiteral("path")).toString(), &inside);
	const QString native = QDir::toNativeSeparators(path);
	const bool exists = QFileInfo(path).isFile();
	bool readOk = false;
	const QByteArray before = exists ? readBytes(path, &readOk) : QByteArray();
	QString error;

	if (call.name == QLatin1String("write_file")) {
		const QByteArray after = a.value(QStringLiteral("content")).toString().toUtf8();
		const int lines = int(after.count('\n')) + 1;
		if (!permitted(int(AiPermissions::Kind::WriteFile), path, inside, false, QString(), tr("AI wants to write a file"),
				(exists ? tr("Overwrite %1 (%2 lines)?") : tr("Create %1 (%2 lines)?")).arg(native).arg(lines))) {
			done(QStringLiteral("The user declined writing this file."), true);
			return;
		}
		if (!writeBytes(path, after, &error)) {
			done(QStringLiteral("Cannot write %1: %2").arg(path, error), true);
			return;
		}
		AiActionLog::instance().recordFile(m_chatId, chatTitle(), currentMessage(), AiActionLog::Kind::Write, path, exists, before, after);
		done(QStringLiteral("Wrote %1.").arg(path), false);
		return;
	}

	if (call.name == QLatin1String("edit_file")) {
		if (!exists || !readOk) {
			done(QStringLiteral("%1 does not exist; use write_file to create it.").arg(path), true);
			return;
		}
		if (before.contains('\0')) {
			done(QStringLiteral("%1 is a binary file.").arg(path), true);
			return;
		}
		// The model writes "\n"; files with CRLF line ends keep them.
		const bool crlf = before.contains("\r\n");
		QString text = QString::fromUtf8(before);
		if (crlf) {
			text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
		}
		const QString oldText = a.value(QStringLiteral("old_text")).toString();
		const QString newText = a.value(QStringLiteral("new_text")).toString();
		const qsizetype count = oldText.isEmpty() ? 0 : text.count(oldText);
		if (count != 1) {
			done(count == 0 ? QStringLiteral("old_text was not found in %1. Read the file again and copy the text exactly.").arg(path)
							: QStringLiteral("old_text appears %1 times in %2; include more surrounding lines so it is unique.").arg(count).arg(path),
				true);
			return;
		}
		text.replace(text.indexOf(oldText), oldText.size(), newText);
		if (crlf) {
			text.replace(QStringLiteral("\n"), QStringLiteral("\r\n"));
		}
		const QByteArray after = text.toUtf8();
		const int removed = int(oldText.count(QLatin1Char('\n'))) + 1;
		const int added = int(newText.count(QLatin1Char('\n'))) + 1;
		if (!permitted(int(AiPermissions::Kind::EditFile), path, inside, false, QString(), tr("AI wants to edit a file"),
				tr("Edit %1 (replace %2 line(s) with %3)?").arg(native).arg(removed).arg(added))) {
			done(QStringLiteral("The user declined this edit."), true);
			return;
		}
		if (!writeBytes(path, after, &error)) {
			done(QStringLiteral("Cannot write %1: %2").arg(path, error), true);
			return;
		}
		AiActionLog::instance().recordFile(m_chatId, chatTitle(), currentMessage(), AiActionLog::Kind::Edit, path, true, before, after);
		done(QStringLiteral("Edited %1.").arg(path), false);
		return;
	}

	// delete_file
	if (!exists) {
		done(QStringLiteral("%1 is not a file.").arg(path), true);
		return;
	}
	bool createdByAi = false;
	for (const AiActionLog::Action &act : AiActionLog::instance().actions(m_chatId)) {
		if (act.kind == AiActionLog::Kind::Write && !act.existed && !act.reverted && act.path == path) {
			createdByAi = true;
		}
	}
	if (!permitted(int(AiPermissions::Kind::DeleteFile), path, inside, createdByAi, QString(), tr("AI wants to delete a file"), tr("Delete %1?").arg(native))) {
		done(QStringLiteral("The user declined deleting this file."), true);
		return;
	}
	if (!QFile::remove(path)) {
		done(QStringLiteral("Cannot delete %1.").arg(path), true);
		return;
	}
	AiActionLog::instance().recordFile(m_chatId, chatTitle(), currentMessage(), AiActionLog::Kind::Delete, path, true, before, QByteArray());
	done(QStringLiteral("Deleted %1.").arg(path), false);
}

void AiChatPanel::runCommandTool(const Ai::ToolCall &call, std::function<void(QString, bool)> done)
{
	const QString command = call.arguments.value(QStringLiteral("command")).toString();
	const Context c = m_context ? m_context() : Context();
	const QString folder = c.folders.value(0, QDir::homePath());
	if (!permitted(int(AiPermissions::Kind::RunCommand), folder, true, false, command, tr("AI wants to run a command"),
			tr("Run this command in %1?\n\n%2").arg(QDir::toNativeSeparators(folder), command))) {
		done(QStringLiteral("The user declined running this command."), true);
		return;
	}
	auto *p = new QProcess(this);
	p->setWorkingDirectory(folder);
	p->setProcessChannelMode(QProcess::MergedChannels);
	const QString id = AiActionLog::instance().startCommand(m_chatId, chatTitle(), currentMessage(), command, folder, p);
	auto reported = std::make_shared<bool>(false);
	const auto finish = [p, id, done, reported](int code, const QString &extra) {
		if (*reported) {
			return;
		}
		*reported = true;
		const auto a = AiActionLog::instance().action(id);
		const QString output = (a ? a->output : QString()) + extra;
		done(QStringLiteral("%1\n[exit code %2%3]").arg(output.right(30000)).arg(code).arg(a && a->stopped ? QStringLiteral(", stopped by the user") : QString()),
			code != 0);
		p->deleteLater();
	};
	// Queued: the log reads the last output first.
	connect(p, &QProcess::finished, this, [finish](int code) { finish(code, QString()); }, Qt::QueuedConnection);
	connect(p, &QProcess::errorOccurred, this, [finish, p](QProcess::ProcessError e) {
		if (e == QProcess::FailedToStart) {
			finish(-1, p->errorString());
		}
	});
	const int timeout = qMax(10, Settings::intValue("ai.chat.commandTimeout"));
	QTimer::singleShot(timeout * 1000, p, [id] { AiActionLog::instance().stopCommand(id); });
	note(tr("Running `%1` (AI Terminals shows its output).").arg(command.left(200)));
#ifdef Q_OS_WIN
	p->start(QStringLiteral("cmd.exe"), { QStringLiteral("/C"), command });
#else
	p->start(qEnvironmentVariable("SHELL", QStringLiteral("/bin/sh")), { QStringLiteral("-c"), command });
#endif
}

void AiChatPanel::showChanges()
{
	m_changes->setCurrentChat(m_chatId);
	m_stack->setCurrentWidget(m_changes);
}

void AiChatPanel::showTerminals(const QString &actionId)
{
	const auto a = actionId.isEmpty() ? std::nullopt : AiActionLog::instance().action(actionId);
	m_terminals->setCurrentChat(a ? a->chatId : m_chatId);
	if (a) {
		m_terminals->select(actionId);
	}
	m_stack->setCurrentWidget(m_terminals);
}

void AiChatPanel::openChatById(const QString &chatId)
{
	const QString path = chatsDir() + QLatin1Char('/') + chatId + QStringLiteral(".json");
	if (chatId == m_chatId) {
		m_stack->setCurrentWidget(m_view);
	} else if (QFileInfo::exists(path)) {
		openChat(path);
	} else {
		emit message(tr("That chat is not in the history any more."), true);
	}
}

void AiChatPanel::exportChat(bool json)
{
	const QString title = chatTitle().isEmpty() ? QStringLiteral("chat") : chatTitle();
	QString base = title.left(40);
	base.replace(QRegularExpression(QStringLiteral("[^\\w\\- ]")), QStringLiteral("_"));
	const QString path = QFileDialog::getSaveFileName(this, tr("Export Chat"), QDir::homePath() + QLatin1Char('/') + base + (json ? QStringLiteral(".json") : QStringLiteral(".md")),
		json ? tr("JSON (*.json)") : tr("Markdown (*.md)"));
	if (path.isEmpty()) {
		return;
	}
	QByteArray data;
	if (json) {
		QJsonArray messages;
		for (const Ai::Message &m : std::as_const(m_messages)) {
			messages.append(Ai::messageToJson(m));
		}
		const QJsonObject o { { QStringLiteral("title"), title }, { QStringLiteral("provider"), m_provider->currentData().toString() },
			{ QStringLiteral("model"), m_model->currentText() }, { QStringLiteral("exported"), QDateTime::currentDateTime().toString(Qt::ISODate) },
			{ QStringLiteral("messages"), messages }, { QStringLiteral("actions"), AiActionLog::instance().toJson(m_chatId) } };
		data = QJsonDocument(o).toJson(QJsonDocument::Indented);
	} else {
		QStringList parts { QStringLiteral("# %1").arg(title),
			QStringLiteral("*%1 · %2 · %3*").arg(m_provider->currentText(), m_model->currentText(), QLocale().toString(QDateTime::currentDateTime(), QLocale::ShortFormat)) };
		for (const Ai::Message &m : std::as_const(m_messages)) {
			if (m.role == QLatin1String("user")) {
				parts << QStringLiteral("## %1\n\n%2").arg(tr("You"), m.text);
			} else if (m.role == QLatin1String("assistant")) {
				QString t = QStringLiteral("## %1\n\n%2").arg(m_provider->currentText(), m.text);
				for (const Ai::ToolCall &c : m.toolCalls) {
					t += QStringLiteral("\n\n`%1 %2`").arg(c.name, QString::fromUtf8(QJsonDocument(c.arguments).toJson(QJsonDocument::Compact)).left(300));
				}
				parts << t;
			} else if (m.role == QLatin1String("tool")) {
				parts << QStringLiteral("> %1 %2\n>\n> ```\n> %3\n> ```").arg(m.isError ? QStringLiteral("✕") : QStringLiteral("✓"), m.toolName,
							 QString(m.text.left(2000)).replace(QLatin1Char('\n'), QStringLiteral("\n> ")));
			} else {
				parts << QStringLiteral("> %1").arg(QString(m.text).replace(QLatin1Char('\n'), QStringLiteral("\n> ")));
			}
		}
		const QString changes = AiActionLog::instance().exportMarkdown(m_chatId);
		if (!changes.isEmpty()) {
			parts << QStringLiteral("## %1\n\n%2").arg(tr("Changes and commands"), changes);
		}
		data = parts.join(QStringLiteral("\n\n")).toUtf8();
	}
	QString error;
	if (writeBytes(path, data, &error)) {
		emit message(tr("Chat exported to %1.").arg(QDir::toNativeSeparators(path)), false);
	} else {
		emit message(tr("Could not export the chat: %1").arg(error), true);
	}
}

void AiChatPanel::buildPermissionsMenu(QMenu *menu)
{
	const QList<QPair<AiPermissions::Kind, QString>> kinds { { AiPermissions::Kind::WriteFile, tr("Write files") },
		{ AiPermissions::Kind::EditFile, tr("Edit files") }, { AiPermissions::Kind::DeleteFile, tr("Delete files") },
		{ AiPermissions::Kind::RunCommand, tr("Run commands") }, { AiPermissions::Kind::RunRemote, tr("Run commands on SSH hosts") },
		{ AiPermissions::Kind::Record, tr("Record RYTE's window") } };
	const QList<QPair<AiPermissions::Mode, QString>> modes { { AiPermissions::Mode::Ask, tr("Ask every time") },
		{ AiPermissions::Mode::Auto, tr("Let RYTE judge the risk") }, { AiPermissions::Mode::Allow, tr("Allow all") } };
	for (const auto &kind : kinds) {
		QMenu *sub = menu->addMenu(kind.second);
		auto *group = new QActionGroup(sub);
		for (const auto &mode : modes) {
			if (kind.first == AiPermissions::Kind::Record && mode.first == AiPermissions::Mode::Auto) continue; // a recording always shows the screen
			QAction *action = sub->addAction(mode.second);
			action->setCheckable(true);
			group->addAction(action);
			connect(sub, &QMenu::aboutToShow, action, [action, kind, mode] { action->setChecked(AiPermissions::mode(kind.first) == mode.first); });
			connect(action, &QAction::triggered, this, [this, kind, mode, label = kind.second] {
				if (mode.first == AiPermissions::Mode::Allow
					&& QMessageBox::warning(this, tr("Allow All"),
						   tr("The AI will %1 without asking you, including mistakes it makes. Changes can be undone from the Changes page, commands cannot. "
							  "Allow all?")
							   .arg(label.toLower()),
						   QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
						!= QMessageBox::Yes) {
					return;
				}
				m_settingPermission = true;
				AiPermissions::setMode(kind.first, mode.first);
				m_settingPermission = false;
			});
		}
	}
	QMenu *studio = menu->addMenu(tr("Change Studio editors"));
	auto *studioGroup = new QActionGroup(studio);
	for (const auto &[id, label] : { std::pair { "readOnly", QT_TR_NOOP("Read only") }, std::pair { "ask", QT_TR_NOOP("Ask every time") }, std::pair { "allow", QT_TR_NOOP("Allow all") } }) {
		QAction *action = studio->addAction(tr(label));
		action->setCheckable(true);
		studioGroup->addAction(action);
		const QString value = QString::fromLatin1(id);
		connect(studio, &QMenu::aboutToShow, action, [action, value] { action->setChecked(Settings::stringValue("ai.permissions.studio") == value); });
		connect(action, &QAction::triggered, this, [value] { Settings::setValue(QStringLiteral("ai.permissions.studio"), value); });
	}
	menu->addSeparator();
	menu->addAction(tr("Give the AI Full Access…"), this, [this] {
		if (QMessageBox::warning(this, tr("Give the AI Full Access"),
				tr("The AI will write, edit and delete files, run commands (also on your SSH hosts), change Studio editors and record RYTE's window "
				   "without asking you, including mistakes it makes. File changes can be undone from the Changes page; commands and recordings "
				   "cannot. Every action is still shown in the chat and the Log Center.\n\nGive the AI full access?"),
				QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
			!= QMessageBox::Yes) {
			return;
		}
		m_settingPermission = true;
		AiPermissions::setEveryMode(AiPermissions::Mode::Allow);
		m_settingPermission = false;
		note(tr("Full access: the AI no longer asks before acting. ⋯ › Permissions › Ask Before Everything takes it back."));
	});
	menu->addAction(tr("Ask Before Everything"), this, [this] {
		m_settingPermission = true;
		AiPermissions::setEveryMode(AiPermissions::Mode::Ask);
		m_settingPermission = false;
		note(tr("The AI asks before every change, command and recording again."));
	});
	menu->addSeparator();
	menu->addAction(tr("Permission Settings…"), this, [this] { emit openSettingsRequested(QStringLiteral("ai.permissions.")); });
}

void AiChatPanel::confirmAllowAll(const QString &key)
{
	const Settings::Definition *definition = Settings::definition(key);
	if (m_settingPermission || !definition || Settings::value(key).toString() != QLatin1String("allow")) {
		return;
	}
	// "Allow all" chosen in the settings page or settings.json: warn once, and go back to "ask"
	// unless the user is sure.
	const auto answer = QMessageBox::warning(this, tr("Allow All"),
		tr("With \"%1\" set to Allow all, the AI acts without asking you, including mistakes it makes. Keep it?")
			.arg(Settings::displayTitle(*definition)),
		QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
	if (answer != QMessageBox::Yes) {
		m_settingPermission = true;
		Settings::setValue(key, QStringLiteral("ask"));
		m_settingPermission = false;
	}
}
