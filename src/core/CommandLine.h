#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

// The text side of the RYTE Command System: parsing "COMMAND.FILE.SAVE_ALL arg "two words" key=value",
// naming commands, resolving short names, suggesting near misses and expanding macro scripts.
// No widgets here, so it is unit-tested on its own (tests/tst_commands.cpp).
namespace CommandLine {

struct Call {
	QString name;                 // upper case, without the optional "COMMAND." in front
	QStringList args;             // positional arguments, quotes removed
	QHash<QString, QString> named; // key=value arguments (keys lower case)
	QString error;                // set when the line can't be read (an open quote)
};

// Splits on spaces; "double" or 'single' quotes keep spaces, \" and \\ escape inside quotes.
QStringList tokenize(const QString &line, QString *error = nullptr);
Call parse(const QString &line);

// "Save All…" -> "SAVE_ALL", "Git: Pull (Rebase)" -> "GIT_PULL_REBASE". Letters of any script are kept.
QString slug(const QString &text);
// The command's name from its untranslated id: "Git: Pull" -> "GIT.PULL"; an id without a "Prefix: " goes
// under its menu's category: ("Save All", "FILE") -> "FILE.SAVE_ALL". An extension's commands go under its own
// id, so one extension can't take another's names: ("hello.run", "", "pub.hello") -> "EXT.PUB_HELLO.HELLO.RUN".
QString canonicalName(const QString &commandId, const QString &category, const QString &extensionId = QString());

// The full name `name` means among `names`: itself, else the one name ending in ".NAME", else the one
// starting with "NAME". Empty when none or several match (those go to *ambiguous).
QString resolve(const QString &name, const QStringList &names, QStringList *ambiguous = nullptr);
// Up to `max` names closest to a mistyped one (edit distance over the whole name and its last part).
QStringList suggestions(const QString &name, const QStringList &names, int max = 3);
// Names that start with the typed text, or whose last parts do; sorted.
QStringList complete(const QString &prefix, const QStringList &names, int max = 50);

// A macro script, expanded into the command lines to run (before any runs, so a mistake stops nothing half done):
//   # comment               SET name value        $name / ${name} anywhere in a line
//   REPEAT 3 ... END        IF $a == b ... ELSE ... END   (also !=)
//   FUNCTION name ... END   CALL name             BEGIN / END around a block are just a group
// Steps are capped (maxSteps) so a REPEAT or a CALL loop can't run forever.
struct Step {
	QString line;
	int lineNumber = 0; // 1-based line in the script
};
QList<Step> expand(const QString &script, QHash<QString, QString> variables, QString *error, int maxSteps = 10000);

}
