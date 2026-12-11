#pragma once

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QString>

// A Jupyter notebook (nbformat 4) in memory. Fields RYTE does not use (cell and notebook
// metadata, attachments, ids) are kept and written back unchanged.
struct NotebookCell {
	QString type = QStringLiteral("code"); // "code", "markdown" or "raw"
	QString source;
	QJsonArray outputs;                    // nbformat output objects, code cells only
	QJsonValue executionCount;             // null or a number, code cells only
	QJsonObject extra;                     // every other key of the cell (metadata, id, attachments)
};

struct Notebook {
	QList<NotebookCell> cells;
	QJsonObject metadata;
	int nbformatMinor = 5;

	// An empty file gives a new notebook with one empty code cell.
	static bool parse(const QByteArray &data, Notebook *out, QString *error);
	// Jupyter's own layout (keys sorted, one-space indent, sources as lists of lines), so a
	// notebook saved here diffs cleanly against one saved by Jupyter.
	QByteArray serialize() const;
	QString language() const; // "python" unless the kernelspec or language_info says otherwise

	// Appends one output the way Jupyter does: text of a stream continues the stream before it.
	static void appendOutput(QJsonArray &outputs, const QJsonObject &output);
	// Joins a multiline string field ("text", "traceback" or a mime value) that may be a list.
	static QString joinText(const QJsonValue &value);
	static QString stripAnsi(const QString &text);
};
