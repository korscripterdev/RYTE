#pragma once

#include <QJsonValue>
#include <QObject>
#include <QStringList>
#include <QVariant>

// User preferences, described by resources/settings/schema.json and stored in
// settings.json in the app data folder (editable by hand, like VS Code).
// Language-specific values live under "[languageId]" objects.
namespace Settings {

struct Option {
	QString value;
	QString label;
};

struct Definition {
	QString key;
	QString type;        // bool, int, double, string, enum, color, font, list, json (any JSON value)
	QString category;
	QString title;
	QString description;
	QVariant defaultValue;
	double minimum = 0;
	double maximum = 0;
	double step = 1;
	QList<Option> options;
	bool restart = false;    // takes effect after restarting RYTE
	bool perLanguage = false; // can be overridden in "[language]" blocks
	bool secret = false;      // API keys: shown masked
	QString owner;            // extension that contributed it; empty for RYTE's own (translated) settings
	QStringList optionDescriptions; // extension enums: a description per option
};

class Notifier : public QObject
{
	Q_OBJECT
signals:
	void changed(const QString &key);
	void definitionsChanged(); // extensions added or removed settings
};

void load();
Notifier *notifier();
const QList<Definition> &definitions();
const Definition *definition(const QString &key);
QStringList categories();

QVariant value(const QString &key, const QString &languageId = QString());
bool boolValue(const char *key, const QString &languageId = QString());
int intValue(const char *key, const QString &languageId = QString());
double doubleValue(const char *key, const QString &languageId = QString());
QString stringValue(const char *key, const QString &languageId = QString());
QStringList listValue(const char *key, const QString &languageId = QString());

void setValue(const QString &key, const QVariant &value, const QString &languageId = QString());
void reset(const QString &key, const QString &languageId = QString());
bool isModified(const QString &key, const QString &languageId = QString());

// Settings contributed by an extension; replaces what that extension contributed before
// (an empty list removes them). Each category is shown after RYTE's own.
void setExtensionDefinitions(const QString &owner, const QList<Definition> &definitions);
// Any key as JSON (keys without a definition too): workspace, then user, then the default.
QJsonValue rawValue(const QString &key, const QString &languageId = QString());
void setRawValue(const QString &key, const QJsonValue &value, bool workspace = false);
QStringList userKeys(); // keys present in settings.json (for extensions reading whole sections)

QString filePath();
// Earlier versions of settings.json (SettingsBackups/settings-<time>.json, newest last).
QString backupFolder();
// Workspace settings: .vscode/settings.json of each folder and the "settings" of a
// .code-workspace file. They override the user's settings (language blocks too).
void setWorkspace(const QStringList &folders, const QString &workspaceFile);
QString workspaceSettingsPath(); // .vscode/settings.json of the first folder, or empty
bool isSetInWorkspace(const QString &key, const QString &languageId = QString());
void reloadFromDisk();

// Display strings (translated)
QString displayTitle(const Definition &def);
QString displayDescription(const Definition &def);
QString displayCategory(const QString &category);
QString displayOption(const Option &option);

}
