#pragma once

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
	QString type;        // bool, int, double, string, enum, color, font, list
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
};

class Notifier : public QObject
{
	Q_OBJECT
signals:
	void changed(const QString &key);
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

QString filePath();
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
