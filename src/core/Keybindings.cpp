#include "core/Keybindings.h"

#include "core/Settings.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QStandardPaths>
#include <QTimer>

namespace Keybindings {

namespace {

struct State
{
	QList<Rule> rules;
	QList<QPointer<QAction>> actions;
	QFileSystemWatcher watcher;
	bool loaded = false;
	bool writing = false;
};

State &state()
{
	static State s;
	return s;
}

QList<QKeySequence> keyList(const QAction *action, const char *property)
{
	return action->property(property).value<QList<QKeySequence>>();
}

QString commandOf(const QAction *action)
{
	return action->property("commandId").toString();
}

void save()
{
	State &s = state();
	QJsonArray array;
	for (const Rule &r : s.rules) {
		QJsonObject o;
		o.insert(QStringLiteral("key"), r.key.toString(QKeySequence::PortableText));
		o.insert(QStringLiteral("command"), (r.remove ? QStringLiteral("-") : QString()) + r.command);
		array.append(o);
	}
	s.writing = true;
	QFile f(filePath());
	if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		f.write("// Keyboard shortcuts. \"command\" is the command's English name; a leading \"-\" removes a built-in key.\n");
		f.write(QJsonDocument(array).toJson(QJsonDocument::Indented));
	}
	f.close();
	QTimer::singleShot(300, [] {
		state().writing = false;
		if (!state().watcher.files().contains(filePath())) {
			state().watcher.addPath(filePath());
		}
	});
	applyAll();
	emit notifier()->changed();
}

} // namespace

Notifier *notifier()
{
	static Notifier n;
	return &n;
}

QString filePath()
{
	const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	QDir().mkpath(dir);
	return dir + QStringLiteral("/keybindings.json");
}

void load()
{
	State &s = state();
	s.rules.clear();
	QFile f(filePath());
	if (f.open(QIODevice::ReadOnly)) {
		// Allow // comments like VS Code's keybindings.json.
		QByteArray text;
		for (const QByteArray &line : f.readAll().split('\n')) {
			if (!line.trimmed().startsWith("//")) {
				text += line + '\n';
			}
		}
		for (const QJsonValue &v : QJsonDocument::fromJson(text).array()) {
			const QJsonObject o = v.toObject();
			Rule r;
			r.key = QKeySequence(o.value(QStringLiteral("key")).toString(), QKeySequence::PortableText);
			QString command = o.value(QStringLiteral("command")).toString();
			r.remove = command.startsWith(QLatin1Char('-'));
			r.command = r.remove ? command.mid(1) : command;
			if (!r.command.isEmpty()) {
				s.rules << r;
			}
		}
	}
	if (!s.loaded) {
		s.loaded = true;
		if (!QFile::exists(filePath())) {
			QFile create(filePath());
			if (create.open(QIODevice::WriteOnly)) {
				create.write("// Keyboard shortcuts. \"command\" is the command's English name; a leading \"-\" removes a built-in key.\n[\n]\n");
			}
		}
		s.watcher.addPath(filePath());
		QObject::connect(&s.watcher, &QFileSystemWatcher::fileChanged, notifier(), [] {
			if (state().writing) {
				return;
			}
			QTimer::singleShot(150, [] {
				load();
				applyAll();
				emit notifier()->changed();
				if (!state().watcher.files().contains(filePath())) {
					state().watcher.addPath(filePath());
				}
			});
		});
	}
}

QList<Rule> rules()
{
	return state().rules;
}

QList<QKeySequence> defaultKeys(const QAction *action)
{
	return keyList(action, "defaultKeys") + keyList(action, "editorKeys");
}

QList<QKeySequence> effectiveKeys(const QAction *action)
{
	const QString id = commandOf(action);
	QList<QKeySequence> keys = defaultKeys(action);
	for (const Rule &r : state().rules) {
		if (r.command != id) {
			continue;
		}
		if (r.remove) {
			if (r.key.isEmpty()) {
				keys.clear();
			} else {
				keys.removeAll(r.key);
			}
		} else if (!keys.contains(r.key)) {
			keys << r.key;
		}
	}
	return keys;
}

bool isCustomized(const QAction *action)
{
	const QString id = commandOf(action);
	for (const Rule &r : state().rules) {
		if (r.command == id) {
			return true;
		}
	}
	return false;
}

void apply(QAction *action)
{
	State &s = state();
	if (!s.loaded) {
		load();
	}
	if (!s.actions.contains(action)) {
		s.actions << action;
	}
	const QList<QKeySequence> editorKeys = keyList(action, "editorKeys");
	const QList<QKeySequence> keys = effectiveKeys(action);
	// Editor keys stay with the editor; the action only takes the other keys.
	QList<QKeySequence> own;
	for (const QKeySequence &k : keys) {
		if (!editorKeys.contains(k)) {
			own << k;
		}
	}
	action->setShortcuts(own);
	QString text = QCoreApplication::translate("MainWindow", commandOf(action).toUtf8().constData());
	if (own.isEmpty()) {
		for (const QKeySequence &k : editorKeys) {
			if (keys.contains(k)) {
				// The menu shows the editor's key after a tab, like a real shortcut.
				text += QLatin1Char('\t') + k.toString(QKeySequence::NativeText);
				break;
			}
		}
	}
	action->setText(text);
}

void applyAll()
{
	State &s = state();
	s.actions.removeAll(nullptr);
	for (const QPointer<QAction> &a : s.actions) {
		apply(a);
	}
}

void setKeys(const QString &commandId, const QList<QKeySequence> &keys)
{
	State &s = state();
	QAction *action = nullptr;
	for (const QPointer<QAction> &a : s.actions) {
		if (a && commandOf(a) == commandId) {
			action = a;
			break;
		}
	}
	s.rules.erase(std::remove_if(s.rules.begin(), s.rules.end(), [&commandId](const Rule &r) { return r.command == commandId; }), s.rules.end());
	const QList<QKeySequence> defaults = action ? defaultKeys(action) : QList<QKeySequence>();
	for (const QKeySequence &d : defaults) {
		if (!keys.contains(d)) {
			s.rules << Rule { d, commandId, true };
		}
	}
	for (const QKeySequence &k : keys) {
		if (!defaults.contains(k) && !k.isEmpty()) {
			s.rules << Rule { k, commandId, false };
		}
	}
	save();
}

void reset(const QString &commandId)
{
	State &s = state();
	s.rules.erase(std::remove_if(s.rules.begin(), s.rules.end(), [&commandId](const Rule &r) { return r.command == commandId; }), s.rules.end());
	save();
}

bool isEditorKeySuppressed(const QKeySequence &key)
{
	for (const QPointer<QAction> &a : state().actions) {
		if (a && keyList(a, "editorKeys").contains(key) && !effectiveKeys(a).contains(key)) {
			return true;
		}
	}
	return false;
}

bool isUserKey(const QKeySequence &key)
{
	for (const Rule &r : state().rules) {
		if (!r.remove && r.key == key) {
			return true;
		}
	}
	return false;
}

QString displayText(const QString &nativeText)
{
	if (nativeText.isEmpty() || !Settings::boolValue("workbench.keyboard.koreanLabels")) {
		return nativeText;
	}
	QString text = nativeText;
	return text.replace(QLatin1Char('\\'), QChar(0x20A9));
}

QString displayText(const QKeySequence &key)
{
	return displayText(key.toString(QKeySequence::NativeText));
}

} // namespace Keybindings
