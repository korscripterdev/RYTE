#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

// An extension's description: ryte-extension.json, or a VS Code package.json
// (the same format; RYTE reads the parts it supports). "%key%" strings are
// looked up in package.nls.<language>.json / package.nls.json.
struct ExtensionCommand {
	QString command;
	QString title;
	QString category;
	QString icon; // RYTE icon name or a file in the extension
	QString enablement;
};

struct ExtensionKeybinding {
	QString command;
	QString key;  // Windows / Linux
	QString mac;
	QString when;
	QJsonValue args;
};

struct ExtensionMenuItem {
	QString menu;    // editor/context, explorer/context, commandPalette, view/title, view/item/context, editor/title
	QString command;
	QString when;
	QString group;
};

struct ExtensionView {
	QString id;
	QString name;
	QString container; // viewsContainers id, or "explorer"
	QString type;      // tree | webview
	QString icon;
	QString when;
};

struct ExtensionViewContainer {
	QString id;
	QString title;
	QString icon;
	QString location; // activitybar | panel
};

struct ExtensionLanguageServer {
	QString id;
	QStringList languages;
	QString command;
	QStringList args;
};

struct ExtensionManifest {
	// Identity
	QString publisher;
	QString name;
	QString id; // publisher.name, lower case
	QString displayName;
	QString description;
	QString version;
	QString icon;       // absolute path, or empty
	QString main;       // entry script (relative), empty for declarative extensions
	QString license;
	QString repository;
	QString homepage;
	QString engine;     // engines.ryte, or engines.vscode for VS Code extensions
	bool vscode = false; // came from package.json
	QStringList categories;
	QStringList keywords;
	QStringList activationEvents;
	QStringList permissions; // network, process, filesystem
	QStringList extensionDependencies;
	QString l10nFolder;      // bundle.l10n.<language>.json for ryte.l10n.t
	QJsonObject raw;         // the whole manifest, localized

	// Contributions
	QList<ExtensionCommand> commands;
	QList<ExtensionKeybinding> keybindings;
	QList<ExtensionMenuItem> menus;
	QJsonArray configuration; // [{ title, properties }]
	QJsonArray themes;        // [{ id, label, uiTheme, path }]
	QJsonArray snippets;      // [{ language, path }]
	QJsonArray languages;     // [{ id, aliases, extensions, filenames, configuration }]
	QJsonArray grammars;      // [{ language, scopeName, path }] (.xml KSyntaxHighlighting definitions or TextMate grammars)
	QJsonArray iconThemes;    // [{ id, label, path }] (file icon themes)
	QJsonObject icons;        // name -> file
	QList<ExtensionViewContainer> viewContainers;
	QList<ExtensionView> views;
	QList<ExtensionLanguageServer> languageServers;

	bool hasCode() const { return !main.isEmpty(); }

	// Reads <folder>/ryte-extension.json, or <folder>/package.json. errorMessage is
	// set (and false returned) when neither is a usable manifest.
	static bool load(const QString &folder, const QString &uiLanguage, ExtensionManifest *out, QString *errorMessage);
	static QString manifestFile(const QString &folder); // the file load() would read, or empty
};
