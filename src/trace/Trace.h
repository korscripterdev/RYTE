#pragma once

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

// A recorded run of a Python program, step by step: which line ran, in which function, how deep
// in calls, and the local variables (as repr text) right before that line ran. Saved as a
// `.trace` file (one JSON object per line) so a run can be stepped forwards and backwards later.
// shortcut: Python only and values are repr text, not objects; recording stops after
// kMaxSteps lines. A native recorder (rr, lldb's reverse step) would be needed for C/C++.
struct TraceStep
{
	QString file;
	int line = 0;
	QString function;
	int depth = 0;
	QString event; // "line", "return" (value in returnValue) or "exception"
	QString returnValue;
	QList<QPair<QString, QString>> locals;
};

struct Trace
{
	static constexpr int kMaxSteps = 100000;
	QString script;
	QList<TraceStep> steps;
	bool truncated = false;
	QString error; // the program's uncaught exception, if any

	bool load(const QString &path, QString *problem);
	static QByteArray pythonRecorder(); // run as: python recorder.py <out.trace> <script> [args]
	// The step where `name` last changed before `step` (or -1): "who set this?"
	int lastChange(int step, const QString &name) const;
	int lastException() const; // -1 when nothing was raised
};
