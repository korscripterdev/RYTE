#include "ai/AiActions.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QUuid>

#include <algorithm>

namespace {

constexpr qint64 kMaxKeptBytes = 4 * 1024 * 1024; // larger files are logged without contents
constexpr int kMaxOutput = 200000;

QString kindName(AiActionLog::Kind k)
{
	switch (k) {
	case AiActionLog::Kind::Write:
		return QStringLiteral("write");
	case AiActionLog::Kind::Edit:
		return QStringLiteral("edit");
	case AiActionLog::Kind::Delete:
		return QStringLiteral("delete");
	case AiActionLog::Kind::Command:
		return QStringLiteral("command");
	}
	return QString();
}

AiActionLog::Kind kindFrom(const QString &s)
{
	return s == QLatin1String("edit") ? AiActionLog::Kind::Edit
		: s == QLatin1String("delete") ? AiActionLog::Kind::Delete
		: s == QLatin1String("command") ? AiActionLog::Kind::Command
										: AiActionLog::Kind::Write;
}

QJsonObject toObject(const AiActionLog::Action &a)
{
	return QJsonObject { { QStringLiteral("id"), a.id }, { QStringLiteral("chatTitle"), a.chatTitle }, { QStringLiteral("message"), a.message },
		{ QStringLiteral("kind"), kindName(a.kind) }, { QStringLiteral("time"), a.time.toString(Qt::ISODateWithMs) }, { QStringLiteral("path"), a.path },
		{ QStringLiteral("existed"), a.existed }, { QStringLiteral("before"), QString::fromLatin1(a.before.toBase64()) },
		{ QStringLiteral("after"), QString::fromLatin1(a.after.toBase64()) }, { QStringLiteral("tooLarge"), a.tooLarge },
		{ QStringLiteral("command"), a.command }, { QStringLiteral("folder"), a.folder }, { QStringLiteral("output"), a.output },
		{ QStringLiteral("exitCode"), a.exitCode }, { QStringLiteral("stopped"), a.stopped }, { QStringLiteral("reverted"), a.reverted } };
}

AiActionLog::Action fromObject(const QJsonObject &o, const QString &chatId)
{
	AiActionLog::Action a;
	a.id = o.value(QStringLiteral("id")).toString();
	a.chatId = chatId;
	a.chatTitle = o.value(QStringLiteral("chatTitle")).toString();
	a.message = o.value(QStringLiteral("message")).toInt();
	a.kind = kindFrom(o.value(QStringLiteral("kind")).toString());
	a.time = QDateTime::fromString(o.value(QStringLiteral("time")).toString(), Qt::ISODateWithMs);
	a.path = o.value(QStringLiteral("path")).toString();
	a.existed = o.value(QStringLiteral("existed")).toBool();
	a.before = QByteArray::fromBase64(o.value(QStringLiteral("before")).toString().toLatin1());
	a.after = QByteArray::fromBase64(o.value(QStringLiteral("after")).toString().toLatin1());
	a.tooLarge = o.value(QStringLiteral("tooLarge")).toBool();
	a.command = o.value(QStringLiteral("command")).toString();
	a.folder = o.value(QStringLiteral("folder")).toString();
	a.output = o.value(QStringLiteral("output")).toString();
	a.exitCode = o.value(QStringLiteral("exitCode")).toInt();
	a.stopped = o.value(QStringLiteral("stopped")).toBool();
	a.reverted = o.value(QStringLiteral("reverted")).toBool();
	return a;
}

QByteArray readAll(const QString &path, bool *ok)
{
	QFile f(path);
	*ok = f.open(QIODevice::ReadOnly);
	return *ok ? f.readAll() : QByteArray();
}

} // namespace

AiActionLog &AiActionLog::instance()
{
	static auto *log = new AiActionLog(qApp);
	return *log;
}

AiActionLog::AiActionLog(QObject *parent)
	: QObject(parent)
{
}

void AiActionLog::setDirectory(const QString &chatsDir)
{
	m_dir = chatsDir;
}

QString AiActionLog::file(const QString &chatId) const
{
	return m_dir.isEmpty() ? QString() : QDir(m_dir).filePath(chatId + QStringLiteral(".actions.json"));
}

void AiActionLog::load(const QString &chatId) const
{
	if (m_byChat.contains(chatId)) {
		return;
	}
	QList<Action> list;
	QFile f(file(chatId));
	if (f.open(QIODevice::ReadOnly)) {
		for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).array()) {
			list << fromObject(v.toObject(), chatId);
		}
	}
	m_byChat.insert(chatId, list);
}

void AiActionLog::persist(const QString &chatId) const
{
	if (file(chatId).isEmpty()) {
		return;
	}
	QDir().mkpath(m_dir);
	QSaveFile f(file(chatId));
	if (f.open(QIODevice::WriteOnly)) {
		f.write(QJsonDocument(toJson(chatId)).toJson(QJsonDocument::Compact));
		f.commit();
	}
}

QJsonArray AiActionLog::toJson(const QString &chatId) const
{
	load(chatId);
	QJsonArray out;
	for (const Action &a : m_byChat.value(chatId)) {
		out << toObject(a);
	}
	return out;
}

AiActionLog::Action *AiActionLog::find(const QString &id)
{
	for (auto it = m_byChat.begin(); it != m_byChat.end(); ++it) {
		for (Action &a : *it) {
			if (a.id == id) {
				return &a;
			}
		}
	}
	return nullptr;
}

QString AiActionLog::recordFile(const QString &chatId, const QString &chatTitle, int message, Kind kind, const QString &path, bool existed,
	const QByteArray &before, const QByteArray &after)
{
	load(chatId);
	Action a;
	a.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	a.chatId = chatId;
	a.chatTitle = chatTitle;
	a.message = message;
	a.kind = kind;
	a.time = QDateTime::currentDateTime();
	a.path = path;
	a.existed = existed;
	a.tooLarge = before.size() > kMaxKeptBytes || after.size() > kMaxKeptBytes;
	if (!a.tooLarge) {
		a.before = before;
		a.after = after;
	}
	m_byChat[chatId] << a;
	persist(chatId);
	emit changed(chatId);
	return a.id;
}

QString AiActionLog::startCommand(const QString &chatId, const QString &chatTitle, int message, const QString &command, const QString &folder, QProcess *process)
{
	load(chatId);
	Action a;
	a.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	a.chatId = chatId;
	a.chatTitle = chatTitle;
	a.message = message;
	a.kind = Kind::Command;
	a.time = QDateTime::currentDateTime();
	a.command = command;
	a.folder = folder;
	a.running = true;
	m_byChat[chatId] << a;
	m_processes.insert(a.id, process);
	const QString id = a.id;
	connect(process, &QProcess::readyRead, this, [this, id, process, chatId] {
		const QString text = QString::fromLocal8Bit(process->readAll());
		if (Action *act = find(id)) {
			act->output += text;
			if (act->output.size() > kMaxOutput) {
				act->output = act->output.right(kMaxOutput);
			}
		}
		emit commandOutput(id, text);
	});
	connect(process, &QProcess::finished, this, [this, id, chatId](int code) {
		if (Action *act = find(id)) {
			act->running = false;
			act->exitCode = code;
		}
		m_processes.remove(id);
		persist(chatId);
		emit changed(chatId);
	});
	connect(process, &QProcess::errorOccurred, this, [this, id, chatId, process](QProcess::ProcessError e) {
		if (e != QProcess::FailedToStart) {
			return;
		}
		if (Action *act = find(id)) {
			act->running = false;
			act->exitCode = -1;
			act->output += process->errorString();
		}
		persist(chatId);
		emit changed(chatId);
	});
	persist(chatId);
	emit changed(chatId);
	return id;
}

void AiActionLog::stopCommand(const QString &id)
{
	if (QProcess *p = m_processes.value(id)) {
		if (Action *a = find(id)) {
			a->stopped = true;
		}
		p->kill();
	}
}

QList<AiActionLog::Action> AiActionLog::actions(const QString &chatId) const
{
	load(chatId);
	return m_byChat.value(chatId);
}

QList<AiActionLog::Action> AiActionLog::allActions() const
{
	if (!m_dir.isEmpty()) {
		for (const QFileInfo &info : QDir(m_dir).entryInfoList({ QStringLiteral("*.actions.json") }, QDir::Files)) {
			load(info.fileName().chopped(int(QStringLiteral(".actions.json").size())));
		}
	}
	QList<Action> out;
	for (const QList<Action> &list : std::as_const(m_byChat)) {
		out += list;
	}
	std::sort(out.begin(), out.end(), [](const Action &a, const Action &b) { return a.time > b.time; });
	return out;
}

std::optional<AiActionLog::Action> AiActionLog::action(const QString &id) const
{
	for (const QList<Action> &list : std::as_const(m_byChat)) {
		for (const Action &a : list) {
			if (a.id == id) {
				return a;
			}
		}
	}
	return std::nullopt;
}

bool AiActionLog::revert(const QString &id, bool force, bool *conflict, QString *error)
{
	*conflict = false;
	Action *a = find(id);
	if (!a || !a->revertible()) {
		*error = QCoreApplication::translate("AiActionLog", "This change cannot be undone.");
		return false;
	}
	bool exists = false;
	const QByteArray now = readAll(a->path, &exists);
	// What the AI left must still be there; otherwise someone changed the file since.
	const bool expected = a->kind == Kind::Delete ? !QFileInfo::exists(a->path) : (exists && now == a->after);
	if (!expected && !force) {
		*conflict = true;
		return false;
	}
	if (a->existed) {
		QDir().mkpath(QFileInfo(a->path).absolutePath());
		QSaveFile f(a->path);
		if (!f.open(QIODevice::WriteOnly) || f.write(a->before) != a->before.size() || !f.commit()) {
			*error = QCoreApplication::translate("AiActionLog", "Could not write %1: %2").arg(QDir::toNativeSeparators(a->path), f.errorString());
			return false;
		}
	} else if (QFileInfo::exists(a->path) && !QFile::remove(a->path)) {
		*error = QCoreApplication::translate("AiActionLog", "Could not delete %1.").arg(QDir::toNativeSeparators(a->path));
		return false;
	}
	a->reverted = true;
	const QString chat = a->chatId;
	persist(chat);
	emit changed(chat);
	return true;
}

int AiActionLog::revertChat(const QString &chatId, int fromMessage, bool force, QStringList *conflicts, QStringList *errors)
{
	load(chatId);
	QList<Action> list = m_byChat.value(chatId);
	int done = 0;
	for (int i = int(list.size()) - 1; i >= 0; --i) {
		const Action &a = list.at(i);
		if (!a.revertible() || a.message < fromMessage) {
			continue;
		}
		bool conflict = false;
		QString error;
		if (revert(a.id, force, &conflict, &error)) {
			++done;
		} else if (conflict) {
			*conflicts << a.path;
		} else {
			*errors << error;
		}
	}
	return done;
}

void AiActionLog::forgetChat(const QString &chatId)
{
	m_byChat.remove(chatId);
	if (!file(chatId).isEmpty()) {
		QFile::remove(file(chatId));
	}
	emit changed(chatId);
}

QString AiActionLog::exportMarkdown(const QString &chatId) const
{
	QStringList lines;
	for (const Action &a : actions(chatId)) {
		const QString when = a.time.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
		if (a.kind == Kind::Command) {
			lines << QStringLiteral("- %1 · `%2` → exit %3%4").arg(when, a.command).arg(a.exitCode).arg(a.stopped ? QStringLiteral(" (stopped)") : QString());
			if (!a.output.isEmpty()) {
				lines << QStringLiteral("\n```text\n%1\n```").arg(a.output.right(4000).trimmed());
			}
		} else {
			lines << QStringLiteral("- %1 · %2 `%3`%4").arg(when, kindName(a.kind), QDir::toNativeSeparators(a.path), a.reverted ? QStringLiteral(" (undone)") : QString());
		}
	}
	return lines.join(QLatin1Char('\n'));
}
