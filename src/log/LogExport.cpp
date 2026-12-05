#include "log/LogExport.h"

#include "core/Zip.h"
#include "log/LogDiagnostics.h"

#include <QBuffer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

namespace Log::Export {

namespace {

const char *const kNames[] = { "txt", "log", "jsonl", "json", "csv", "html", "zip" };

QString csvField(const QString &s)
{
	if (!s.contains(QLatin1Char(',')) && !s.contains(QLatin1Char('"')) && !s.contains(QLatin1Char('\n')) && !s.contains(QLatin1Char('\r'))) return s;
	QString q = s;
	q.replace(QLatin1Char('"'), QStringLiteral("\"\""));
	return QLatin1Char('"') + q + QLatin1Char('"');
}

QString levelColor(Level l)
{
	switch (l) {
	case Level::Trace:
	case Level::Debug:
	case Level::Verbose: return QStringLiteral("#8a8f98");
	case Level::Notice: return QStringLiteral("#3b82c4");
	case Level::Warning: return QStringLiteral("#c58a12");
	case Level::Error: return QStringLiteral("#d0453a");
	case Level::Critical:
	case Level::Fatal: return QStringLiteral("#a1129b");
	default: return QStringLiteral("inherit");
	}
}

// Streams rows to `out` in blocks; `each` turns one event into bytes.
template<typename Each> int stream(const LogSource &source, const std::vector<int> *rows, QIODevice *out, const std::function<void(int, int)> &progress,
	const std::atomic<bool> *cancel, Each each)
{
	const int n = rows ? int(rows->size()) : source.count();
	QByteArray buffer;
	int written = 0;
	for (int k = 0; k < n; ++k) {
		if (cancel && (k & 1023) == 0 && cancel->load()) break;
		if (progress && (k % 20000) == 0) progress(k, n);
		Event e;
		if (!source.event(rows ? (*rows)[size_t(k)] : k, &e)) continue;
		buffer += each(e, written == 0);
		++written;
		if (buffer.size() > 1 << 20) {
			out->write(buffer);
			buffer.clear();
		}
	}
	out->write(buffer);
	if (progress) progress(n, n);
	return written;
}

} // namespace

QStringList formatNames()
{
	QStringList out;
	for (const char *n : kNames) out << QString::fromLatin1(n);
	return out;
}

bool formatFromName(const QString &name, Format *out)
{
	const int i = formatNames().indexOf(name.trimmed().toLower().remove(QLatin1Char('.')));
	if (i < 0) return false;
	*out = Format(i);
	return true;
}

QString extension(Format f)
{
	return QString::fromLatin1(kNames[int(f)]);
}

QString detailText(const Event &e)
{
	QString s;
	s += QStringLiteral("#%1  %2  %3  [%4]\n").arg(e.id).arg(e.timeText(QStringLiteral("iso")), QString::fromLatin1(levelName(e.level)), e.category);
	s += e.message + QLatin1Char('\n');
	const auto line = [&](const char *label, const QString &value) {
		if (!value.isEmpty()) s += QStringLiteral("  %1: %2\n").arg(QLatin1String(label), value);
	};
	line("Session", e.session);
	line("Module", e.module);
	line("Studio", e.studio);
	line("Project", e.project);
	line("Workspace", e.workspace);
	line("Process", QString::number(e.pid));
	line("Thread", QString::number(e.thread) + (e.threadName.isEmpty() ? QString() : QStringLiteral(" (") + e.threadName + QLatin1Char(')')));
	if (!e.file.isEmpty()) line("Source", e.file + QLatin1Char(':') + QString::number(e.line));
	line("Function", e.function);
	line("Error", e.errorCode);
	line("Trace", e.traceId);
	line("Span", e.spanId);
	line("Parent span", e.parentSpanId);
	if (e.related) line("Follows", QStringLiteral("#") + QString::number(e.related));
	if (!e.data.isEmpty()) s += QStringLiteral("  Data: ") + QString::fromUtf8(QJsonDocument(e.data).toJson(QJsonDocument::Compact)) + QLatin1Char('\n');
	for (const QString &frame : e.stack) s += QStringLiteral("    at ") + frame + QLatin1Char('\n');
	return s;
}

QString csvHeader()
{
	return QStringLiteral("id,time,level,category,module,studio,project,session,pid,thread,file,line,function,error,message,data\n");
}

QString csvRow(const Event &e)
{
	const QStringList f { QString::number(e.id), e.timeText(QStringLiteral("iso")), QString::fromLatin1(levelName(e.level)), e.category, e.module, e.studio, e.project,
		e.session, QString::number(e.pid), QString::number(e.thread), e.file, e.line ? QString::number(e.line) : QString(), e.function, e.errorCode, e.message,
		e.data.isEmpty() ? QString() : QString::fromUtf8(QJsonDocument(e.data).toJson(QJsonDocument::Compact)) };
	QString row;
	for (int i = 0; i < f.size(); ++i) {
		if (i) row += QLatin1Char(',');
		row += csvField(f.at(i));
	}
	return row + QLatin1Char('\n');
}

Result write(const LogSource &source, const std::vector<int> *rows, Format format, const QString &path, const QString &title,
	const std::function<void(int, int)> &progress, const std::atomic<bool> *cancel)
{
	Result r;
	if (format == Format::Zip) {
		QBuffer jsonl, log;
		jsonl.open(QIODevice::WriteOnly);
		log.open(QIODevice::WriteOnly);
		r.events = stream(source, rows, &jsonl, progress, cancel, [](const Event &e, bool) { return e.toJsonLine(); });
		stream(source, rows, &log, {}, cancel, [](const Event &e, bool) { return e.toText(QStringLiteral("iso")).toUtf8() + '\n'; });
		Zip::Writer zip;
		const QString base = QFileInfo(path).completeBaseName();
		zip.add(base + QStringLiteral(".jsonl"), jsonl.data());
		zip.add(base + QStringLiteral(".log"), log.data());
		zip.add(QStringLiteral("diagnostics.json"), QJsonDocument(Diagnostics::report()).toJson(QJsonDocument::Indented));
		r.ok = zip.save(path, &r.error);
		return r;
	}
	QSaveFile out(path);
	if (!out.open(QIODevice::WriteOnly)) {
		r.error = out.errorString();
		return r;
	}
	switch (format) {
	case Format::Text:
		out.write((title + QLatin1Char('\n') + QString(title.size(), QLatin1Char('=')) + QStringLiteral("\n\n")).toUtf8());
		r.events = stream(source, rows, &out, progress, cancel, [](const Event &e, bool) { return detailText(e).toUtf8() + '\n'; });
		break;
	case Format::Log:
		r.events = stream(source, rows, &out, progress, cancel, [](const Event &e, bool) { return e.toText(QStringLiteral("iso")).toUtf8() + '\n'; });
		break;
	case Format::Jsonl:
		r.events = stream(source, rows, &out, progress, cancel, [](const Event &e, bool) { return e.toJsonLine(); });
		break;
	case Format::Json:
		out.write("[\n");
		r.events = stream(source, rows, &out, progress, cancel,
			[](const Event &e, bool first) { return QByteArray(first ? "  " : ",\n  ") + e.toJsonLine().chopped(1); });
		out.write("\n]\n");
		break;
	case Format::Csv:
		out.write("\xEF\xBB\xBF"); // Excel reads UTF-8 with the mark
		out.write(csvHeader().toUtf8());
		r.events = stream(source, rows, &out, progress, cancel, [](const Event &e, bool) { return csvRow(e).toUtf8(); });
		break;
	case Format::Html: {
		out.write(QStringLiteral("<!DOCTYPE html>\n<html><head><meta charset=\"utf-8\"><title>%1</title><style>"
								 "body{font:13px system-ui,sans-serif;margin:16px;background:#fff;color:#222}"
								 "@media (prefers-color-scheme:dark){body{background:#1e1f22;color:#ddd}td,th{border-color:#3a3c40!important}}"
								 "table{border-collapse:collapse;width:100%}th,td{border-bottom:1px solid #e3e3e3;padding:3px 6px;text-align:left;vertical-align:top}"
								 "td.m{white-space:pre-wrap;font-family:ui-monospace,Consolas,monospace}th{position:sticky;top:0;background:inherit}"
								 "</style></head><body><h1>%1</h1><table><tr><th>#</th><th>Time</th><th>Level</th><th>Category</th><th>Module</th><th>Message</th></tr>\n")
					  .arg(title.toHtmlEscaped())
					  .toUtf8());
		r.events = stream(source, rows, &out, progress, cancel, [](const Event &e, bool) {
			QString msg = e.message.toHtmlEscaped();
			if (!e.errorCode.isEmpty()) msg += QStringLiteral(" (") + e.errorCode.toHtmlEscaped() + QLatin1Char(')');
			for (const QString &frame : e.stack) msg += QStringLiteral("\n    at ") + frame.toHtmlEscaped();
			return QStringLiteral("<tr><td>%1</td><td>%2</td><td style=\"color:%3\">%4</td><td>%5</td><td>%6</td><td class=\"m\">%7</td></tr>\n")
				.arg(e.id)
				.arg(e.timeText(QStringLiteral("local")).toHtmlEscaped(), levelColor(e.level), QString::fromLatin1(levelName(e.level)), e.category.toHtmlEscaped(),
					e.module.toHtmlEscaped(), msg)
				.toUtf8();
		});
		out.write("</table></body></html>\n");
		break;
	}
	case Format::Zip: break;
	}
	if (cancel && cancel->load()) {
		out.cancelWriting();
		r.error = QStringLiteral("Canceled");
		return r;
	}
	r.ok = out.commit();
	if (!r.ok) r.error = out.errorString();
	return r;
}

} // namespace Log::Export
