#include "notebook/Notebook.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QRegularExpression>

namespace {

QString tr(const char *text)
{
	return QCoreApplication::translate("Notebook", text);
}

QJsonArray splitLines(const QString &text)
{
	QJsonArray lines;
	qsizetype start = 0;
	while (start < text.size()) {
		const qsizetype nl = text.indexOf(QLatin1Char('\n'), start);
		const qsizetype end = nl < 0 ? text.size() : nl + 1;
		lines.append(text.mid(start, end - start));
		start = end;
	}
	return lines;
}

} // namespace

QString Notebook::joinText(const QJsonValue &value)
{
	if (!value.isArray()) {
		return value.toString();
	}
	QString text;
	for (const QJsonValue &part : value.toArray()) {
		text += part.toString();
	}
	return text;
}

QString Notebook::stripAnsi(const QString &text)
{
	static const QRegularExpression ansi(QStringLiteral("\x1b\\[[0-9;?]*[A-Za-z]"));
	QString out = text;
	return out.remove(ansi);
}

bool Notebook::parse(const QByteArray &data, Notebook *out, QString *error)
{
	*out = Notebook();
	if (data.trimmed().isEmpty()) {
		out->metadata = QJsonObject {
			{ QStringLiteral("kernelspec"), QJsonObject { { QStringLiteral("display_name"), QStringLiteral("Python 3") },
												  { QStringLiteral("language"), QStringLiteral("python") },
												  { QStringLiteral("name"), QStringLiteral("python3") } } },
			{ QStringLiteral("language_info"), QJsonObject { { QStringLiteral("name"), QStringLiteral("python") } } },
		};
		out->cells.append(NotebookCell());
		return true;
	}
	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
	if (!doc.isObject()) {
		*error = tr("Not a notebook: %1").arg(parseError.errorString());
		return false;
	}
	const QJsonObject root = doc.object();
	const int major = root.value(QStringLiteral("nbformat")).toInt();
	if (major != 4) {
		*error = tr("Only notebook format 4 is supported (this file is format %1). Open it in Jupyter and save it again to upgrade it.").arg(major);
		return false;
	}
	out->nbformatMinor = root.value(QStringLiteral("nbformat_minor")).toInt(5);
	out->metadata = root.value(QStringLiteral("metadata")).toObject();
	for (const QJsonValue &value : root.value(QStringLiteral("cells")).toArray()) {
		QJsonObject json = value.toObject();
		NotebookCell cell;
		cell.type = json.take(QStringLiteral("cell_type")).toString(QStringLiteral("code"));
		cell.source = joinText(json.take(QStringLiteral("source")));
		cell.outputs = json.take(QStringLiteral("outputs")).toArray();
		cell.executionCount = json.take(QStringLiteral("execution_count"));
		if (cell.executionCount.isUndefined()) {
			cell.executionCount = QJsonValue::Null;
		}
		cell.extra = json;
		out->cells.append(cell);
	}
	return true;
}

QByteArray Notebook::serialize() const
{
	QJsonArray cellArray;
	for (const NotebookCell &cell : cells) {
		QJsonObject json = cell.extra;
		json.insert(QStringLiteral("cell_type"), cell.type);
		json.insert(QStringLiteral("source"), splitLines(cell.source));
		if (!json.contains(QStringLiteral("metadata"))) {
			json.insert(QStringLiteral("metadata"), QJsonObject());
		}
		if (cell.type == QLatin1String("code")) {
			json.insert(QStringLiteral("outputs"), cell.outputs);
			json.insert(QStringLiteral("execution_count"), cell.executionCount);
		}
		cellArray.append(json);
	}
	const QJsonObject root {
		{ QStringLiteral("cells"), cellArray },
		{ QStringLiteral("metadata"), metadata },
		{ QStringLiteral("nbformat"), 4 },
		{ QStringLiteral("nbformat_minor"), nbformatMinor },
	};
	// Qt indents with four spaces per level, Jupyter with one; JSON strings never hold a raw
	// newline, so every line's leading spaces are indentation.
	QString text = QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
	QStringList lines = text.split(QLatin1Char('\n'));
	for (QString &line : lines) {
		qsizetype spaces = 0;
		while (spaces < line.size() && line.at(spaces) == QLatin1Char(' ')) {
			++spaces;
		}
		line = QString(spaces / 4, QLatin1Char(' ')) + line.mid(spaces);
	}
	text = lines.join(QLatin1Char('\n'));
	static const QRegularExpression emptyArray(QStringLiteral("\\[\\n *\\]"));
	static const QRegularExpression emptyObject(QStringLiteral("\\{\\n *\\}"));
	text.replace(emptyArray, QStringLiteral("[]")).replace(emptyObject, QStringLiteral("{}"));
	return text.toUtf8();
}

QString Notebook::language() const
{
	QString lang = metadata.value(QStringLiteral("kernelspec")).toObject().value(QStringLiteral("language")).toString();
	if (lang.isEmpty()) {
		lang = metadata.value(QStringLiteral("language_info")).toObject().value(QStringLiteral("name")).toString();
	}
	return lang.isEmpty() ? QStringLiteral("python") : lang.toLower();
}

void Notebook::appendOutput(QJsonArray &outputs, const QJsonObject &output)
{
	if (output.value(QStringLiteral("output_type")).toString() == QLatin1String("stream") && !outputs.isEmpty()) {
		QJsonObject last = outputs.last().toObject();
		if (last.value(QStringLiteral("output_type")).toString() == QLatin1String("stream")
			&& last.value(QStringLiteral("name")) == output.value(QStringLiteral("name"))) {
			last.insert(QStringLiteral("text"), joinText(last.value(QStringLiteral("text"))) + joinText(output.value(QStringLiteral("text"))));
			outputs[outputs.size() - 1] = last;
			return;
		}
	}
	outputs.append(output);
}
