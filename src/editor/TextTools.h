#pragma once

#include <QList>
#include <QString>
#include <functional>

// Text utilities: case, encodings, hashes, inserts, lines, JSON / CSV / XML,
// numbers and Markdown. Each tool turns a piece of text into new text; the
// editor decides which text (its scope) and replaces it as one undo step.
namespace TextTools {

enum class Scope {
	Selection,           // only with a selection
	SelectionOrLine,     // the selection, else the caret line
	SelectionOrDocument, // the selection, else the whole document
	SelectionOrWord,     // the selection, else the word at the caret
	Lines,               // whole lines touched by the selection, else the document
	Insert,              // replaces the selection (usually empty) at every cursor
};

struct Context
{
	QString languageId;
	QString filePath;
	QString documentText;
	int tabSize = 4;
	bool insertSpaces = true;
	int wrapColumn = 80;
	int index = 0; // cursor number (Insert scope with several cursors)
	int count = 1;
	// Asks the user for a value; an empty QString() (null) means cancelled.
	std::function<QString(const QString &label, const QString &initial)> ask;
	std::function<void(const QString &message)> message;
	bool cancelled = false;
	bool keepSelection = true; // select the result afterwards
};

struct Tool
{
	const char *id;   // command id (English menu text, translated in the "MainWindow" context)
	const char *menu; // submenu (translated in "MainWindow")
	Scope scope;
	std::function<QString(const QString &text, Context &ctx)> run;
	const char *keys = nullptr; // default shortcut
};

const QList<Tool> &all();
QStringList menus(); // submenu names in display order

// Shared helpers.
QString evaluateMath(const QString &expression, bool *ok);
QString formatJson(const QString &text, int indent, QString *error); // keeps key order
QString minifyJson(const QString &text, QString *error);
int displayWidth(const QString &text); // East Asian wide characters count twice

} // namespace TextTools
