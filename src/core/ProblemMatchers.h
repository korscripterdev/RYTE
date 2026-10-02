#pragma once

#include "lsp/LspClient.h"

#include <QJsonValue>
#include <QList>
#include <QRegularExpression>
#include <QString>

// Problem matchers turn build / tool output into problems, like VS Code's
// "problemMatcher" in tasks.json: a name ("$gcc"), an object with "pattern"
// (one regexp or several lines, the last may "loop"), or a list of both.
//
// Built-in: $gcc, $msCompile, $tsc, $eslint-compact, $eslint-stylish, $go,
// $rustc, $python, $javac, $kotlinc, $cmake, $dotnet (= $msCompile).
namespace ProblemMatchers {

struct Pattern {
	QRegularExpression regexp;
	int file = 0;
	int location = 0; // "line" or "line,col" or "line,col,endLine,endCol"
	int line = 0;
	int column = 0;
	int endLine = 0;
	int endColumn = 0;
	int severity = 0;
	int code = 0;
	int message = 0;
	bool loop = false;
};

struct Matcher {
	QString name;          // "$gcc" or the owner
	QString owner;
	QString source;        // shown in the Problems panel
	QString severity;      // default when the pattern has none: error / warning / info
	QString fileLocation;  // absolute, relative, autoDetect
	QString base;          // for relative / autoDetect; empty = the command's folder
	QList<Pattern> patterns;
	bool python = false;   // tracebacks need their own reader
};

struct Problem {
	QString path;
	LspDiagnostic diagnostic;
};

QStringList builtinNames();
// value: the "problemMatcher" property of a task. ${workspaceFolder} in fileLocation is replaced by root.
QList<Matcher> parse(const QJsonValue &value, const QString &root, QString *error = nullptr);
// Matchers used for output of Run / build commands that have no task.
QList<Matcher> autoDetect();
QList<Problem> match(const QList<Matcher> &matchers, const QString &output, const QString &cwd);

}
