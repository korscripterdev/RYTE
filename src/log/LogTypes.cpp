#include "log/LogTypes.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimeZone>

#include <cstdio>

namespace Log {

namespace {
const char *const kNames[kLevelCount] = { "TRACE", "DEBUG", "VERBOSE", "INFO", "NOTICE", "WARNING", "ERROR", "CRITICAL", "FATAL" };

// Days since 1970-01-01 ↔ civil date (proleptic Gregorian), after Howard Hinnant.
qint64 daysFromCivil(qint64 y, unsigned m, unsigned d)
{
	y -= m <= 2;
	const qint64 era = (y >= 0 ? y : y - 399) / 400;
	const unsigned yoe = unsigned(y - era * 400);
	const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + qint64(doe) - 719468;
}

void civilFromDays(qint64 z, qint64 *y, unsigned *m, unsigned *d)
{
	z += 719468;
	const qint64 era = (z >= 0 ? z : z - 146096) / 146097;
	const unsigned doe = unsigned(z - era * 146097);
	const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	const unsigned mp = (5 * doy + 2) / 153;
	*d = doy - (153 * mp + 2) / 5 + 1;
	*m = mp < 10 ? mp + 3 : mp - 9;
	*y = qint64(yoe) + era * 400 + (*m <= 2);
}

int digits(const char *s, int n, bool *ok)
{
	int v = 0;
	for (int i = 0; i < n; ++i) {
		if (s[i] < '0' || s[i] > '9') {
			*ok = false;
			return 0;
		}
		v = v * 10 + (s[i] - '0');
	}
	return v;
}
const char *const kTitles[kLevelCount] = { QT_TRANSLATE_NOOP("Log", "Trace"), QT_TRANSLATE_NOOP("Log", "Debug"), QT_TRANSLATE_NOOP("Log", "Verbose"),
	QT_TRANSLATE_NOOP("Log", "Info"), QT_TRANSLATE_NOOP("Log", "Notice"), QT_TRANSLATE_NOOP("Log", "Warning"), QT_TRANSLATE_NOOP("Log", "Error"),
	QT_TRANSLATE_NOOP("Log", "Critical"), QT_TRANSLATE_NOOP("Log", "Fatal") };
} // namespace

QString isoTime(qint64 utcMs, int offsetSeconds, bool utc, char sep, bool withZone)
{
	const qint64 local = utcMs + (utc ? 0 : qint64(offsetSeconds) * 1000);
	qint64 days = local / 86400000, rest = local % 86400000;
	if (rest < 0) {
		rest += 86400000;
		--days;
	}
	qint64 y;
	unsigned m, d;
	civilFromDays(days, &y, &m, &d);
	const int ms = int(rest % 1000), sec = int(rest / 1000 % 60), min = int(rest / 60000 % 60), hour = int(rest / 3600000);
	char buf[40];
	int n = snprintf(buf, sizeof buf, "%04lld-%02u-%02u%c%02d:%02d:%02d.%03d", static_cast<long long>(y), m, d, sep, hour, min, sec, ms);
	if (withZone) {
		if (utc) {
			buf[n++] = 'Z';
		} else {
			const int off = qAbs(offsetSeconds) / 60;
			n += snprintf(buf + n, sizeof buf - size_t(n), "%c%02d:%02d", offsetSeconds < 0 ? '-' : '+', off / 60, off % 60);
		}
	}
	return QString::fromLatin1(buf, n);
}

qint64 parseIsoTime(const char *s, int len, bool *okOut)
{
	bool ok = len >= 19 && s[4] == '-' && s[7] == '-' && (s[10] == 'T' || s[10] == ' ') && s[13] == ':' && s[16] == ':';
	const int y = ok ? digits(s, 4, &ok) : 0, mo = ok ? digits(s + 5, 2, &ok) : 0, d = ok ? digits(s + 8, 2, &ok) : 0;
	const int h = ok ? digits(s + 11, 2, &ok) : 0, mi = ok ? digits(s + 14, 2, &ok) : 0, se = ok ? digits(s + 17, 2, &ok) : 0;
	int i = 19, ms = 0;
	if (ok && i < len && s[i] == '.') {
		int scale = 100;
		for (++i; i < len && s[i] >= '0' && s[i] <= '9'; ++i) {
			ms += (s[i] - '0') * scale;
			scale /= 10;
		}
	}
	int offset = 0;
	if (ok && i < len) {
		if (s[i] == 'Z') {
			++i;
		} else if ((s[i] == '+' || s[i] == '-') && i + 6 <= len && s[i + 3] == ':') {
			const int oh = digits(s + i + 1, 2, &ok), om = digits(s + i + 4, 2, &ok);
			offset = (s[i] == '-' ? -1 : 1) * (oh * 60 + om) * 60;
			i += 6;
		} else {
			ok = false;
		}
	}
	ok = ok && mo >= 1 && mo <= 12 && d >= 1 && d <= 31 && i == len;
	if (okOut) *okOut = ok;
	if (!ok) return 0;
	return (daysFromCivil(y, unsigned(mo), unsigned(d)) * 86400 + h * 3600 + mi * 60 + se - offset) * 1000 + ms;
}
const char *levelName(Level level)
{
	const int i = int(level);
	return i >= 0 && i < kLevelCount ? kNames[i] : "INFO";
}

const char *levelTitle(Level level)
{
	const int i = int(level);
	return i >= 0 && i < kLevelCount ? kTitles[i] : kTitles[int(Level::Info)];
}

QStringList levelNames()
{
	QStringList out;
	for (const char *n : kNames) out << QString::fromLatin1(n);
	return out;
}

bool levelFromName(const QString &name, Level *out)
{
	const QString n = name.trimmed().toUpper();
	for (int i = 0; i < kLevelCount; ++i) {
		if (n == QLatin1String(kNames[i])) {
			*out = Level(i);
			return true;
		}
	}
	if (n == QLatin1String("WARN")) {
		*out = Level::Warning;
		return true;
	}
	if (n == QLatin1String("ERR")) {
		*out = Level::Error;
		return true;
	}
	if (n == QLatin1String("CRIT")) {
		*out = Level::Critical;
		return true;
	}
	bool ok = false;
	const int number = n.toInt(&ok);
	if (ok && number >= 0 && number < kLevelCount) {
		*out = Level(number);
		return true;
	}
	return false;
}

QJsonObject Event::toJson() const
{
	QJsonObject o;
	o.insert(QStringLiteral("id"), QString::number(id));
	o.insert(QStringLiteral("session"), session);
	o.insert(QStringLiteral("time"), isoTime(utcMs, 0, true));
	o.insert(QStringLiteral("utcOffset"), utcOffsetSeconds);
	o.insert(QStringLiteral("mono"), QString::number(monotonicNs));
	o.insert(QStringLiteral("level"), QString::fromLatin1(levelName(level)));
	o.insert(QStringLiteral("category"), category);
	if (!module.isEmpty()) o.insert(QStringLiteral("module"), module);
	if (!studio.isEmpty()) o.insert(QStringLiteral("studio"), studio);
	if (!project.isEmpty()) o.insert(QStringLiteral("project"), project);
	if (!workspace.isEmpty()) o.insert(QStringLiteral("workspace"), workspace);
	o.insert(QStringLiteral("pid"), pid);
	o.insert(QStringLiteral("thread"), QString::number(thread));
	if (!threadName.isEmpty()) o.insert(QStringLiteral("threadName"), threadName);
	if (!file.isEmpty()) {
		o.insert(QStringLiteral("file"), file);
		o.insert(QStringLiteral("line"), line);
	}
	if (!function.isEmpty()) o.insert(QStringLiteral("function"), function);
	o.insert(QStringLiteral("message"), message);
	if (!data.isEmpty()) o.insert(QStringLiteral("data"), data);
	if (!errorCode.isEmpty()) o.insert(QStringLiteral("error"), errorCode);
	if (!stack.isEmpty()) o.insert(QStringLiteral("stack"), QJsonArray::fromStringList(stack));
	if (!traceId.isEmpty()) o.insert(QStringLiteral("trace"), traceId);
	if (!spanId.isEmpty()) o.insert(QStringLiteral("span"), spanId);
	if (!parentSpanId.isEmpty()) o.insert(QStringLiteral("parentSpan"), parentSpanId);
	if (related) o.insert(QStringLiteral("related"), QString::number(related));
	return o;
}

namespace {

void appendEscaped(QByteArray &out, const QString &s)
{
	out += '"';
	const QByteArray u = s.toUtf8();
	for (const char ch : u) {
		const uchar c = uchar(ch);
		switch (c) {
		case '"': out += "\\\""; break;
		case '\\': out += "\\\\"; break;
		case '\n': out += "\\n"; break;
		case '\r': out += "\\r"; break;
		case '\t': out += "\\t"; break;
		case '\b': out += "\\b"; break;
		case '\f': out += "\\f"; break;
		default:
			if (c < 0x20) {
				char buf[8];
				snprintf(buf, sizeof buf, "\\u%04x", c);
				out += buf;
			} else {
				out += ch;
			}
		}
	}
	out += '"';
}

void field(QByteArray &out, const char *key, const QString &value)
{
	out += ",\"";
	out += key;
	out += "\":";
	appendEscaped(out, value);
}

void number(QByteArray &out, const char *key, qint64 value)
{
	out += ",\"";
	out += key;
	out += "\":";
	out += QByteArray::number(value);
}

} // namespace

QByteArray Event::toJsonLine() const
{
	QByteArray out;
	out.reserve(256 + message.size() * 2);
	out += "{\"id\":\"";
	out += QByteArray::number(id);
	out += '"';
	field(out, "session", session);
	field(out, "time", isoTime(utcMs, 0, true));
	number(out, "utcOffset", utcOffsetSeconds);
	field(out, "mono", QString::number(monotonicNs));
	out += ",\"level\":\"";
	out += levelName(level);
	out += '"';
	field(out, "category", category);
	if (!module.isEmpty()) field(out, "module", module);
	if (!studio.isEmpty()) field(out, "studio", studio);
	if (!project.isEmpty()) field(out, "project", project);
	if (!workspace.isEmpty()) field(out, "workspace", workspace);
	number(out, "pid", pid);
	field(out, "thread", QString::number(thread));
	if (!threadName.isEmpty()) field(out, "threadName", threadName);
	if (!file.isEmpty()) {
		field(out, "file", file);
		number(out, "line", line);
	}
	if (!function.isEmpty()) field(out, "function", function);
	if (!errorCode.isEmpty()) field(out, "error", errorCode);
	if (!traceId.isEmpty()) field(out, "trace", traceId);
	if (!spanId.isEmpty()) field(out, "span", spanId);
	if (!parentSpanId.isEmpty()) field(out, "parentSpan", parentSpanId);
	if (related) field(out, "related", QString::number(related));
	field(out, "message", message);
	if (!data.isEmpty()) {
		out += ",\"data\":";
		out += QJsonDocument(data).toJson(QJsonDocument::Compact);
	}
	if (!stack.isEmpty()) {
		out += ",\"stack\":[";
		for (int i = 0; i < stack.size(); ++i) {
			if (i) out += ',';
			appendEscaped(out, stack.at(i));
		}
		out += ']';
	}
	out += "}\n";
	return out;
}

bool Event::fromJson(const QJsonObject &o, Event *out)
{
	bool ok = false;
	const quint64 id = o.value(QStringLiteral("id")).toString().toULongLong(&ok);
	if (!ok || !o.contains(QStringLiteral("message"))) {
		return false;
	}
	Event e;
	e.id = id;
	e.session = o.value(QStringLiteral("session")).toString();
	const QByteArray time = o.value(QStringLiteral("time")).toString().toLatin1();
	bool timeOk = false;
	e.utcMs = parseIsoTime(time.constData(), int(time.size()), &timeOk);
	if (!timeOk) {
		const QDateTime t = QDateTime::fromString(QString::fromLatin1(time), Qt::ISODateWithMs);
		e.utcMs = t.isValid() ? t.toMSecsSinceEpoch() : 0;
	}
	e.utcOffsetSeconds = o.value(QStringLiteral("utcOffset")).toInt();
	e.monotonicNs = o.value(QStringLiteral("mono")).toString().toLongLong();
	levelFromName(o.value(QStringLiteral("level")).toString(), &e.level);
	e.category = o.value(QStringLiteral("category")).toString();
	e.module = o.value(QStringLiteral("module")).toString();
	e.studio = o.value(QStringLiteral("studio")).toString();
	e.project = o.value(QStringLiteral("project")).toString();
	e.workspace = o.value(QStringLiteral("workspace")).toString();
	e.pid = qint64(o.value(QStringLiteral("pid")).toDouble());
	e.thread = o.value(QStringLiteral("thread")).toString().toULongLong();
	e.threadName = o.value(QStringLiteral("threadName")).toString();
	e.file = o.value(QStringLiteral("file")).toString();
	e.line = o.value(QStringLiteral("line")).toInt();
	e.function = o.value(QStringLiteral("function")).toString();
	e.message = o.value(QStringLiteral("message")).toString();
	e.data = o.value(QStringLiteral("data")).toObject();
	e.errorCode = o.value(QStringLiteral("error")).toString();
	for (const QJsonValue &v : o.value(QStringLiteral("stack")).toArray()) e.stack << v.toString();
	e.traceId = o.value(QStringLiteral("trace")).toString();
	e.spanId = o.value(QStringLiteral("span")).toString();
	e.parentSpanId = o.value(QStringLiteral("parentSpan")).toString();
	e.related = o.value(QStringLiteral("related")).toString().toULongLong();
	*out = std::move(e);
	return true;
}

QString Event::timeText(const QString &format) const
{
	if (format.isEmpty() || format == QLatin1String("iso")) return isoTime(utcMs, utcOffsetSeconds, false);
	if (format == QLatin1String("utc")) return isoTime(utcMs, 0, true);
	if (format == QLatin1String("local")) return isoTime(utcMs, utcOffsetSeconds, false, ' ', false);
	return QDateTime::fromMSecsSinceEpoch(utcMs, QTimeZone::UTC).toOffsetFromUtc(utcOffsetSeconds).toString(format);
}

QString Event::toText(const QString &format) const
{
	QString s = timeText(format);
	s += QLatin1Char(' ');
	s += QString::fromLatin1(levelName(level)).leftJustified(8, QLatin1Char(' '));
	s += QLatin1Char(' ');
	s += QLatin1Char('[') + category + QLatin1Char(']');
	if (!module.isEmpty()) s += QLatin1Char(' ') + module;
	s += QStringLiteral(" #") + QString::number(id) + QStringLiteral(" — ") + message;
	if (!errorCode.isEmpty()) s += QStringLiteral(" (") + errorCode + QLatin1Char(')');
	if (!file.isEmpty()) s += QStringLiteral("  @") + file + QLatin1Char(':') + QString::number(line);
	for (const QString &frame : stack) s += QStringLiteral("\n    at ") + frame;
	return s;
}

} // namespace Log
