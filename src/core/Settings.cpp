#include "core/Settings.h"

#include "core/Workspace.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QFileSystemWatcher>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDateTime>
#include <QDir>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

namespace Settings {

namespace {

struct State {
	QList<Definition> definitions;
	QHash<QString, int> index;
	QStringList categories;
	QJsonObject values;            // contents of settings.json
	QJsonObject workspace;         // merged workspace settings
	QStringList workspaceFiles;
	QStringList workspaceFolders;
	QString workspaceFile;
	QFileSystemWatcher workspaceWatcher;
	Notifier notifier;
	QFileSystemWatcher watcher;
	bool loaded = false;
	bool writing = false;
};

State &state()
{
	static State s;
	return s;
}

QVariant fromJson(const QJsonValue &v, const QString &type)
{
	if (type == QLatin1String("bool")) {
		return v.toBool();
	}
	if (type == QLatin1String("int")) {
		return v.toInt();
	}
	if (type == QLatin1String("double")) {
		return v.toDouble();
	}
	if (type == QLatin1String("list")) {
		QStringList out;
		if (v.isArray()) {
			for (const QJsonValue &item : v.toArray()) {
				out << item.toString();
			}
		} else if (v.isString() && !v.toString().isEmpty()) {
			out = v.toString().split(QLatin1Char(','), Qt::SkipEmptyParts);
			for (QString &s : out) {
				s = s.trimmed();
			}
		}
		return out;
	}
	if (type == QLatin1String("json")) {
		return v.toVariant();
	}
	if (v.isDouble()) {
		return QString::number(v.toDouble());
	}
	return v.toString();
}

QJsonValue toJson(const QVariant &v, const QString &type)
{
	if (type == QLatin1String("bool")) {
		return v.toBool();
	}
	if (type == QLatin1String("int")) {
		return v.toInt();
	}
	if (type == QLatin1String("double")) {
		return v.toDouble();
	}
	if (type == QLatin1String("list")) {
		return QJsonArray::fromStringList(v.toStringList());
	}
	if (type == QLatin1String("json")) {
		return QJsonValue::fromVariant(v);
	}
	return v.toString();
}

// Copies settings.json into SettingsBackups/settings-<time>.json before it changes, at most every
// 30 seconds (a slider dragged through ten values is one change), keeping the last 10.
void backupBeforeWrite()
{
	static qint64 last = 0;
	const qint64 now = QDateTime::currentSecsSinceEpoch();
	if (now - last < 30 || !QFile::exists(filePath())) {
		return;
	}
	last = now;
	const QString dir = backupFolder();
	QDir().mkpath(dir);
	QFile::copy(filePath(), QStringLiteral("%1/settings-%2.json").arg(dir, QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"))));
	QStringList files = QDir(dir).entryList({ QStringLiteral("settings-*.json") }, QDir::Files, QDir::Name);
	while (files.size() > 10) {
		QFile::remove(dir + QLatin1Char('/') + files.takeFirst());
	}
}

void write()
{
	State &s = state();
	s.writing = true;
	backupBeforeWrite();
	QSaveFile f(filePath());
	if (f.open(QIODevice::WriteOnly)) {
		f.write(QJsonDocument(s.values).toJson(QJsonDocument::Indented));
		f.commit();
	}
	QTimer::singleShot(400, [] {
		State &st = state();
		st.writing = false;
		if (!st.watcher.files().contains(filePath()) && QFile::exists(filePath())) {
			st.watcher.addPath(filePath());
		}
	});
}

// Older versions stored a few preferences in QSettings; carry them over once.
void migrate()
{
	QSettings old;
	const QList<QPair<const char *, const char *>> map = {
		{ "editor/tabSize", "editor.tabSize" },
		{ "editor/insertSpaces", "editor.insertSpaces" },
		{ "editor/wordWrap", "editor.wordWrap" },
		{ "editor/autoClose", "editor.autoClosingBrackets" },
		{ "editor/indentGuides", "editor.guides.indentation" },
		{ "editor/minimap", "editor.minimap.enabled" },
		{ "editor/wordHighlight", "editor.occurrencesHighlight" },
		{ "editor/trimTrailingWhitespace", "files.trimTrailingWhitespace" },
		{ "editor/autoSave", "files.autoSave" },
		{ "terminal/shell", "terminal.integrated.shell" },
		{ "lsp/autoInstall", "languageServers.autoInstall" },
	};
	State &s = state();
	for (const auto &[from, to] : map) {
		const QString oldKey = QString::fromLatin1(from);
		if (!old.contains(oldKey)) {
			continue;
		}
		const Definition *def = definition(QString::fromLatin1(to));
		if (!def) {
			continue;
		}
		QVariant v = old.value(oldKey);
		if (def->type == QLatin1String("bool")) {
			v = v.toBool();
		} else if (def->type == QLatin1String("int")) {
			v = v.toInt();
		} else if (def->type == QLatin1String("enum") && v.typeId() == QMetaType::Bool) {
			v = v.toBool() ? def->options.value(0).value : QStringLiteral("never");
		}
		if (v != def->defaultValue) {
			s.values.insert(def->key, toJson(v, def->type));
		}
		old.remove(oldKey);
	}
	for (const char *id : { "clangd", "python", "csharp", "java", "kotlin" }) {
		const QString oldKey = QStringLiteral("lsp/%1/path").arg(QString::fromLatin1(id));
		if (old.contains(oldKey)) {
			const QString path = old.value(oldKey).toString();
			if (!path.isEmpty()) {
				s.values.insert(QStringLiteral("languageServers.%1.path").arg(QString::fromLatin1(id)), path);
			}
			old.remove(oldKey);
		}
	}
}

} // namespace

namespace {

QJsonObject readJsonc(const QString &path)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		return QJsonObject();
	}
	return QJsonDocument::fromJson(Workspace::stripJsonComments(f.readAll())).object();
}

void mergeInto(QJsonObject &target, const QJsonObject &source)
{
	for (auto it = source.constBegin(); it != source.constEnd(); ++it) {
		if (it.key().startsWith(QLatin1Char('[')) && target.value(it.key()).isObject()) {
			QJsonObject merged = target.value(it.key()).toObject();
			const QJsonObject add = it.value().toObject();
			for (auto a = add.constBegin(); a != add.constEnd(); ++a) {
				if (!merged.contains(a.key())) {
					merged.insert(a.key(), a.value());
				}
			}
			target.insert(it.key(), merged);
		} else if (!target.contains(it.key())) {
			target.insert(it.key(), it.value());
		}
	}
}

void reloadWorkspace()
{
	State &s = state();
	QJsonObject merged;
	// The first folder wins over later ones; the .code-workspace file comes last.
	s.workspaceFiles.clear();
	for (const QString &folder : std::as_const(s.workspaceFolders)) {
		const QString path = QDir(folder).filePath(QStringLiteral(".vscode/settings.json"));
		s.workspaceFiles << path;
		mergeInto(merged, readJsonc(path));
	}
	if (!s.workspaceFile.isEmpty()) {
		s.workspaceFiles << s.workspaceFile;
		mergeInto(merged, readJsonc(s.workspaceFile).value(QStringLiteral("settings")).toObject());
	}
	const QJsonObject old = s.workspace;
	s.workspace = merged;
	if (!s.workspaceWatcher.files().isEmpty()) {
		s.workspaceWatcher.removePaths(s.workspaceWatcher.files());
	}
	for (const QString &f : std::as_const(s.workspaceFiles)) {
		if (QFileInfo::exists(f)) {
			s.workspaceWatcher.addPath(f);
		}
	}
	QSet<QString> changed;
	for (const Definition &d : std::as_const(s.definitions)) {
		if (old.value(d.key) != merged.value(d.key)) {
			changed.insert(d.key);
		}
	}
	const QJsonObject *both[] = { &old, &merged };
	for (const QJsonObject *o : both) {
		for (auto it = o->constBegin(); it != o->constEnd(); ++it) {
			if (it.key().startsWith(QLatin1Char('[')) && old.value(it.key()) != merged.value(it.key())) {
				for (const QString &k : it.value().toObject().keys()) {
					changed.insert(k);
				}
			}
		}
	}
	for (const QString &k : std::as_const(changed)) {
		emit s.notifier.changed(k);
	}
}

} // namespace

void setWorkspace(const QStringList &folders, const QString &workspaceFile)
{
	State &s = state();
	static bool connected = false;
	if (!connected) {
		connected = true;
		QObject::connect(&s.workspaceWatcher, &QFileSystemWatcher::fileChanged, &s.notifier, [] { QTimer::singleShot(150, [] { reloadWorkspace(); }); });
	}
	s.workspaceFolders = folders;
	s.workspaceFile = workspaceFile;
	reloadWorkspace();
}

QString workspaceSettingsPath()
{
	const State &s = state();
	return s.workspaceFolders.isEmpty() ? QString() : QDir(s.workspaceFolders.first()).filePath(QStringLiteral(".vscode/settings.json"));
}

bool isSetInWorkspace(const QString &key, const QString &languageId)
{
	const State &s = state();
	if (!languageId.isEmpty() && s.workspace.value(QStringLiteral("[%1]").arg(languageId)).toObject().contains(key)) {
		return true;
	}
	return s.workspace.contains(key);
}

QString backupFolder()
{
	return QFileInfo(filePath()).absolutePath() + QStringLiteral("/SettingsBackups");
}

QString filePath()
{
	const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	QDir().mkpath(dir);
	return dir + QStringLiteral("/settings.json");
}

void load()
{
	State &s = state();
	if (s.loaded) {
		return;
	}
	s.loaded = true;

	QFile schemaFile(QStringLiteral(":/settings/schema.json"));
	if (schemaFile.open(QIODevice::ReadOnly)) {
		const QJsonObject root = QJsonDocument::fromJson(schemaFile.readAll()).object();
		for (const QJsonValue &c : root.value(QStringLiteral("categories")).toArray()) {
			const QJsonObject cat = c.toObject();
			const QString category = cat.value(QStringLiteral("name")).toString();
			s.categories << category;
			for (const QJsonValue &v : cat.value(QStringLiteral("settings")).toArray()) {
				const QJsonObject o = v.toObject();
				Definition d;
				d.key = o.value(QStringLiteral("key")).toString();
				d.type = o.value(QStringLiteral("type")).toString(QStringLiteral("string"));
				d.category = category;
				d.title = o.value(QStringLiteral("title")).toString();
				d.description = o.value(QStringLiteral("description")).toString();
				d.defaultValue = fromJson(o.value(QStringLiteral("default")), d.type);
				d.minimum = o.value(QStringLiteral("min")).toDouble();
				d.maximum = o.value(QStringLiteral("max")).toDouble();
				d.step = o.value(QStringLiteral("step")).toDouble(1);
				d.restart = o.value(QStringLiteral("restart")).toBool();
				d.perLanguage = o.value(QStringLiteral("perLanguage")).toBool();
				d.secret = o.value(QStringLiteral("secret")).toBool();
				for (const QJsonValue &opt : o.value(QStringLiteral("options")).toArray()) {
					if (opt.isString()) {
						d.options << Option { opt.toString(), opt.toString() };
					} else {
						d.options << Option { opt.toObject().value(QStringLiteral("value")).toString(), opt.toObject().value(QStringLiteral("label")).toString() };
					}
				}
				s.index.insert(d.key, int(s.definitions.size()));
				s.definitions << d;
			}
		}
	}

	QFile f(filePath());
	const bool existed = f.exists();
	if (f.open(QIODevice::ReadOnly)) {
		s.values = QJsonDocument::fromJson(f.readAll()).object();
		f.close();
	}
	if (!existed) {
		migrate();
		write();
	}
	s.watcher.addPath(filePath());
	QObject::connect(&s.watcher, &QFileSystemWatcher::fileChanged, &s.notifier, [] {
		if (!state().writing) {
			QTimer::singleShot(150, [] { reloadFromDisk(); });
		}
	});
}

void reloadFromDisk()
{
	State &s = state();
	QFile f(filePath());
	if (!f.open(QIODevice::ReadOnly)) {
		return;
	}
	QJsonParseError error;
	const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &error);
	if (!doc.isObject()) {
		return; // keep the last good values while the user is mid-edit
	}
	const QJsonObject old = s.values;
	s.values = doc.object();
	if (!s.watcher.files().contains(filePath())) {
		s.watcher.addPath(filePath());
	}
	for (const Definition &d : s.definitions) {
		if (old.value(d.key) != s.values.value(d.key)) {
			emit s.notifier.changed(d.key);
		}
	}
	for (auto it = s.values.constBegin(); it != s.values.constEnd(); ++it) {
		if (it.key().startsWith(QLatin1Char('[')) && old.value(it.key()) != it.value()) {
			for (const QString &k : it.value().toObject().keys()) {
				emit s.notifier.changed(k);
			}
		}
	}
}

Notifier *notifier()
{
	return &state().notifier;
}

void setExtensionDefinitions(const QString &owner, const QList<Definition> &definitions)
{
	State &s = state();
	bool changed = false;
	for (qsizetype i = s.definitions.size() - 1; i >= 0; --i) {
		if (!owner.isEmpty() && s.definitions.at(i).owner == owner) {
			s.definitions.removeAt(i);
			changed = true;
		}
	}
	for (Definition d : definitions) {
		d.owner = owner;
		if (s.index.contains(d.key) && definition(d.key) && definition(d.key)->owner.isEmpty()) {
			continue; // never replace RYTE's own settings
		}
		s.definitions << d;
		changed = true;
	}
	if (!changed) {
		return;
	}
	s.index.clear();
	QStringList categories;
	for (int i = 0; i < s.definitions.size(); ++i) {
		const Definition &d = s.definitions.at(i);
		s.index.insert(d.key, i);
		if (!categories.contains(d.category)) {
			categories << d.category;
		}
	}
	s.categories = categories;
	emit s.notifier.definitionsChanged();
}

QJsonValue rawValue(const QString &key, const QString &languageId)
{
	State &s = state();
	if (!languageId.isEmpty()) {
		const QString block = QStringLiteral("[%1]").arg(languageId);
		if (s.workspace.value(block).toObject().contains(key)) {
			return s.workspace.value(block).toObject().value(key);
		}
		if (s.values.value(block).toObject().contains(key)) {
			return s.values.value(block).toObject().value(key);
		}
	}
	if (s.workspace.contains(key)) {
		return s.workspace.value(key);
	}
	if (s.values.contains(key)) {
		return s.values.value(key);
	}
	if (const Definition *def = definition(key)) {
		return toJson(def->defaultValue, def->type);
	}
	return QJsonValue(QJsonValue::Undefined);
}

void setRawValue(const QString &key, const QJsonValue &v, bool workspace)
{
	State &s = state();
	if (workspace) {
		const QString path = workspaceSettingsPath();
		if (path.isEmpty()) {
			return;
		}
		QJsonObject o;
		QFile in(path);
		if (in.open(QIODevice::ReadOnly)) {
			o = QJsonDocument::fromJson(Workspace::stripJsonComments(in.readAll())).object();
			in.close();
		}
		if (v.isUndefined() || v.isNull()) {
			o.remove(key);
		} else {
			o.insert(key, v);
		}
		QDir().mkpath(QFileInfo(path).absolutePath());
		QSaveFile f(path);
		if (f.open(QIODevice::WriteOnly)) {
			f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
			f.commit();
		}
		return; // the workspace watcher reloads and notifies
	}
	if (s.values.value(key) == v) {
		return;
	}
	if (v.isUndefined() || v.isNull()) {
		s.values.remove(key);
	} else {
		s.values.insert(key, v);
	}
	write();
	emit s.notifier.changed(key);
}

QStringList userKeys()
{
	State &s = state();
	QStringList keys = s.values.keys();
	for (const QString &k : s.workspace.keys()) {
		if (!keys.contains(k)) {
			keys << k;
		}
	}
	return keys;
}

const QList<Definition> &definitions()
{
	return state().definitions;
}

const Definition *definition(const QString &key)
{
	State &s = state();
	const auto it = s.index.constFind(key);
	return it == s.index.constEnd() ? nullptr : &s.definitions.at(*it);
}

QStringList categories()
{
	return state().categories;
}

QVariant value(const QString &key, const QString &languageId)
{
	State &s = state();
	const Definition *def = definition(key);
	const QString type = def ? def->type : QStringLiteral("string");
	// Language blocks beat plain values; the workspace beats the user.
	if (!languageId.isEmpty()) {
		const QString block = QStringLiteral("[%1]").arg(languageId);
		const QJsonObject workspaceLang = s.workspace.value(block).toObject();
		if (workspaceLang.contains(key)) {
			return fromJson(workspaceLang.value(key), type);
		}
		const QJsonObject lang = s.values.value(block).toObject();
		if (lang.contains(key)) {
			return fromJson(lang.value(key), type);
		}
	}
	if (s.workspace.contains(key)) {
		return fromJson(s.workspace.value(key), type);
	}
	if (s.values.contains(key)) {
		return fromJson(s.values.value(key), type);
	}
	return def ? def->defaultValue : QVariant();
}

bool boolValue(const char *key, const QString &languageId)
{
	return value(QString::fromLatin1(key), languageId).toBool();
}

int intValue(const char *key, const QString &languageId)
{
	return value(QString::fromLatin1(key), languageId).toInt();
}

double doubleValue(const char *key, const QString &languageId)
{
	return value(QString::fromLatin1(key), languageId).toDouble();
}

QString stringValue(const char *key, const QString &languageId)
{
	return value(QString::fromLatin1(key), languageId).toString();
}

QStringList listValue(const char *key, const QString &languageId)
{
	return value(QString::fromLatin1(key), languageId).toStringList();
}

void setValue(const QString &key, const QVariant &v, const QString &languageId)
{
	State &s = state();
	const Definition *def = definition(key);
	const QString type = def ? def->type : QStringLiteral("string");
	// Skip writes that change nothing (avoids feedback loops between UI state and settings).
	if (languageId.isEmpty()) {
		const QJsonValue current = s.values.value(key);
		if ((current.isUndefined() && def && v == def->defaultValue) || (!current.isUndefined() && current == toJson(v, type))) {
			return;
		}
	} else if (s.values.value(QStringLiteral("[%1]").arg(languageId)).toObject().value(key) == toJson(v, type)) {
		return;
	}
	if (languageId.isEmpty()) {
		if (def && v == def->defaultValue) {
			s.values.remove(key);
		} else {
			s.values.insert(key, toJson(v, type));
		}
	} else {
		const QString section = QStringLiteral("[%1]").arg(languageId);
		QJsonObject lang = s.values.value(section).toObject();
		lang.insert(key, toJson(v, type));
		s.values.insert(section, lang);
	}
	write();
	emit s.notifier.changed(key);
}

void reset(const QString &key, const QString &languageId)
{
	State &s = state();
	if (languageId.isEmpty()) {
		s.values.remove(key);
	} else {
		const QString section = QStringLiteral("[%1]").arg(languageId);
		QJsonObject lang = s.values.value(section).toObject();
		lang.remove(key);
		if (lang.isEmpty()) {
			s.values.remove(section);
		} else {
			s.values.insert(section, lang);
		}
	}
	write();
	emit s.notifier.changed(key);
}

bool isModified(const QString &key, const QString &languageId)
{
	State &s = state();
	if (!languageId.isEmpty()) {
		return s.values.value(QStringLiteral("[%1]").arg(languageId)).toObject().contains(key);
	}
	return s.values.contains(key);
}

QString displayTitle(const Definition &def)
{
	if (!def.owner.isEmpty()) {
		return def.title.isEmpty() ? def.key : def.title;
	}
	return QCoreApplication::translate("Settings", def.title.toUtf8().constData());
}

QString displayDescription(const Definition &def)
{
	if (!def.owner.isEmpty()) {
		return def.description;
	}
	return QCoreApplication::translate("Settings", def.description.toUtf8().constData());
}

QString displayCategory(const QString &category)
{
	return QCoreApplication::translate("Settings", category.toUtf8().constData());
}

QString displayOption(const Option &option)
{
	return QCoreApplication::translate("Settings", option.label.toUtf8().constData());
}

}
