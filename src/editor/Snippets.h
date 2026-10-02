#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

struct Snippet {
	QString prefix;
	QString description;
	QString body; // VS Code snippet syntax: $1, ${1:default}, ${1|a,b|}, $0, $TM_FILENAME, ${VAR:default}, ${1/(.*)/${1:/upcase}/}
	QString source; // file the snippet came from (empty for bundled ones)
};

struct SnippetTabstop {
	int index = 0;   // 0 is the final caret position
	int start = 0;   // offset in ExpandedSnippet::text
	int length = 0;
	QStringList choices;
};

struct ExpandedSnippet {
	QString text;
	QList<SnippetTabstop> stops; // in order of appearance; always contains a $0
};

namespace Snippets {

// Bundled + user snippets (VS Code JSON format) + .code-snippets files (global and
// the workspace's .vscode folder) whose "scope" includes the language.
QList<Snippet> forLanguage(const QString &languageId);
// The description in the UI language (bundled snippets are translated).
QString displayDescription(const Snippet &snippet);
QString userSnippetsDir();
// <workspace>/.vscode, where project snippets live.
QString workspaceSnippetsDir();
void setWorkspaceRoot(const QString &root);
// Drop cached files so the next lookup re-reads them (after saving a snippet file).
void invalidate();
// Snippet files contributed by extensions: language id (or "*" for every language,
// then the snippets' own "scope" applies) and the file.
void setExtensionSnippets(const QList<QPair<QString, QString>> &files);
bool isSnippetFile(const QString &path);

// Resolves $TM_FILENAME and friends; return a null QString for unknown variables.
using VariableResolver = std::function<QString(const QString &name)>;

// Parses a snippet body. New lines are followed by indent and every offset accounts for it.
ExpandedSnippet expand(const QString &body, const QString &indent, const VariableResolver &resolve);

// Variables that do not depend on the editor (dates, random values, UUID, workspace).
QString standardVariable(const QString &name);

}
