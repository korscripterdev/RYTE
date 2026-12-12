#include "http/HttpRequest.h"

#include "core/EnvProfiles.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QUuid>

namespace {

const QRegularExpression &requestLine()
{
	static const QRegularExpression re(QStringLiteral("^(GET|POST|PUT|PATCH|DELETE|HEAD|OPTIONS|TRACE|CONNECT)\\s+(\\S+)(?:\\s+HTTP/[\\d.]+)?\\s*$"),
		QRegularExpression::CaseInsensitiveOption);
	return re;
}

bool isComment(const QString &line)
{
	const QString t = line.trimmed();
	return t.startsWith(QLatin1Char('#')) || t.startsWith(QLatin1String("//"));
}

QString dotenvValue(const QString &dir, const QString &name)
{
	// The environment profile chosen for this folder or one above it (.env.dev, .env.prod …) wins.
	for (QDir d(dir);;) {
		if (const QString profile = EnvProfiles::active(d.path()); !profile.isEmpty()) {
			const QMap<QString, QString> vars = EnvProfiles::variables(d.path(), profile);
			if (vars.contains(name)) return vars.value(name);
			break;
		}
		if (!d.cdUp()) break;
	}
	QFile f(QDir(dir).filePath(QStringLiteral(".env")));
	if (!f.open(QIODevice::ReadOnly)) {
		return QString();
	}
	for (const QString &line : QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
		const QString t = line.trimmed();
		if (t.startsWith(name + QLatin1Char('='))) {
			QString v = t.mid(name.size() + 1).trimmed();
			if (v.size() >= 2 && (v.startsWith(QLatin1Char('"')) || v.startsWith(QLatin1Char('\''))) && v.endsWith(v.at(0))) {
				v = v.mid(1, v.size() - 2);
			}
			return v;
		}
	}
	return QString();
}

QString substitute(QString text, const QHash<QString, QString> &variables, const QString &dir)
{
	static const QRegularExpression placeholder(QStringLiteral("\\{\\{\\s*([^}]+?)\\s*\\}\\}"));
	for (int guard = 0; guard < 10 && text.contains(QLatin1String("{{")); ++guard) {
		QString out;
		qsizetype last = 0;
		bool changed = false;
		auto it = placeholder.globalMatch(text);
		while (it.hasNext()) {
			const QRegularExpressionMatch m = it.next();
			const QString expr = m.captured(1);
			const QStringList parts = expr.split(QLatin1Char(' '), Qt::SkipEmptyParts);
			QString value;
			bool known = true;
			if (expr == QLatin1String("$timestamp")) {
				value = QString::number(QDateTime::currentSecsSinceEpoch());
			} else if (expr == QLatin1String("$isoTimestamp") || expr == QLatin1String("$datetime iso8601")) {
				value = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
			} else if (expr == QLatin1String("$uuid") || expr == QLatin1String("$guid")) {
				value = QUuid::createUuid().toString(QUuid::WithoutBraces);
			} else if (parts.value(0) == QLatin1String("$randomInt") && parts.size() >= 3) {
				const int low = parts.at(1).toInt();
				const int high = parts.at(2).toInt();
				value = QString::number(high > low ? QRandomGenerator::global()->bounded(low, high) : low);
			} else if (parts.value(0) == QLatin1String("$processEnv") && parts.size() >= 2) {
				value = qEnvironmentVariable(parts.at(1).toLocal8Bit().constData());
			} else if (parts.value(0) == QLatin1String("$dotenv") && parts.size() >= 2) {
				value = dotenvValue(dir, parts.at(1));
			} else if (variables.contains(expr)) {
				value = variables.value(expr);
			} else {
				known = false;
			}
			out += text.mid(last, m.capturedStart() - last) + (known ? value : m.captured(0));
			last = m.capturedEnd();
			changed = changed || known;
		}
		out += text.mid(last);
		text = out;
		if (!changed) {
			break;
		}
	}
	return text;
}

QString shellQuoted(const QString &text)
{
	return QLatin1Char('\'') + QString(text).replace(QLatin1Char('\''), QStringLiteral("'\\''")) + QLatin1Char('\'');
}

// Splits a shell command line into words (quotes, backslashes, line continuations).
QStringList shellWords(const QString &command)
{
	QStringList words;
	QString word;
	bool inWord = false;
	QChar quote;
	for (int i = 0; i < command.size(); ++i) {
		const QChar c = command.at(i);
		if (!quote.isNull()) {
			if (c == quote) {
				quote = QChar();
			} else if (c == QLatin1Char('\\') && quote == QLatin1Char('"') && i + 1 < command.size()) {
				word += command.at(++i);
			} else {
				word += c;
			}
			continue;
		}
		if (c == QLatin1Char('\'') || c == QLatin1Char('"')) {
			quote = c;
			inWord = true;
		} else if (c == QLatin1Char('\\') && i + 1 < command.size()) {
			const QChar next = command.at(++i);
			if (next != QLatin1Char('\n') && next != QLatin1Char('\r')) {
				word += next;
				inWord = true;
			}
		} else if (c == QLatin1Char('^') && i + 1 < command.size() && (command.at(i + 1) == QLatin1Char('\n') || command.at(i + 1) == QLatin1Char('\r'))) {
			++i; // Windows cmd line continuation
		} else if (c.isSpace()) {
			if (inWord) {
				words << word;
				word.clear();
				inWord = false;
			}
		} else {
			word += c;
			inWord = true;
		}
	}
	if (inWord) {
		words << word;
	}
	return words;
}

} // namespace

// ---------------------------------------------------------------------------
// Parsing
// ---------------------------------------------------------------------------

HttpRequest HttpRequest::at(const QString &text, int line, const QString &filePath)
{
	HttpRequest r;
	// Windows line endings: the \r would end up in header values and the body.
	const QStringList lines = QString(text).remove(QLatin1Char('\r')).split(QLatin1Char('\n'));
	const QString dir = QFileInfo(filePath).absolutePath();
	int from = 0;
	int to = int(lines.size());
	for (int i = qMin(line, int(lines.size()) - 1); i >= 0; --i) {
		if (lines.at(i).trimmed().startsWith(QLatin1String("###"))) {
			from = i + 1;
			if (i == line) {
				break; // on the separator itself: the request below it
			}
			break;
		}
	}
	for (int i = qMax(from, line + 1); i < lines.size(); ++i) {
		if (lines.at(i).trimmed().startsWith(QLatin1String("###"))) {
			to = i;
			break;
		}
	}
	if (from > 0) {
		r.name = lines.at(from - 1).trimmed().mid(3).trimmed();
	}
	// File variables (@name = value), each may use the ones before it.
	QHash<QString, QString> variables;
	static const QRegularExpression variable(QStringLiteral("^\\s*@([A-Za-z_][\\w.-]*)\\s*=\\s*(.*?)\\s*$"));
	for (int i = 0; i < to; ++i) {
		const QRegularExpressionMatch m = variable.match(lines.at(i));
		if (m.hasMatch()) {
			variables.insert(m.captured(1), substitute(m.captured(2), variables, dir));
		}
	}
	static const QRegularExpression nameComment(QStringLiteral("^\\s*(?:#|//)\\s*@name\\s+(\\S+)"));
	int i = from;
	for (; i < to; ++i) {
		const QString l = lines.at(i);
		if (const QRegularExpressionMatch m = nameComment.match(l); m.hasMatch()) {
			r.name = m.captured(1);
			continue;
		}
		if (l.trimmed().isEmpty() || isComment(l) || variable.match(l).hasMatch()) {
			continue;
		}
		break;
	}
	if (i >= to) {
		r.error = QCoreApplication::translate("HttpClient", "No request here: write a line like GET https://example.com");
		return r;
	}
	r.line = i;
	const QString first = substitute(lines.at(i).trimmed(), variables, dir);
	if (const QRegularExpressionMatch m = requestLine().match(first); m.hasMatch()) {
		r.method = m.captured(1).toUpper();
		r.url = m.captured(2);
	} else if (first.startsWith(QLatin1String("http://")) || first.startsWith(QLatin1String("https://"))) {
		r.url = first.section(QLatin1Char(' '), 0, 0);
	} else {
		r.error = QCoreApplication::translate("HttpClient", "The first line of a request is METHOD URL, e.g. POST https://api.example.com/items");
		return r;
	}
	++i;
	// Query lines that continue the URL (?a=1 / &b=2), then headers until an empty line.
	for (; i < to && (lines.at(i).trimmed().startsWith(QLatin1Char('?')) || lines.at(i).trimmed().startsWith(QLatin1Char('&'))); ++i) {
		r.url += substitute(lines.at(i).trimmed(), variables, dir);
	}
	for (; i < to; ++i) {
		const QString l = lines.at(i);
		if (l.trimmed().isEmpty()) {
			++i;
			break;
		}
		if (isComment(l)) {
			continue;
		}
		const int colon = int(l.indexOf(QLatin1Char(':')));
		if (colon > 0) {
			r.headers << qMakePair(l.left(colon).trimmed(), substitute(l.mid(colon + 1).trimmed(), variables, dir));
		}
	}
	QStringList body;
	for (; i < to; ++i) {
		body << lines.at(i);
	}
	while (!body.isEmpty() && body.last().trimmed().isEmpty()) {
		body.removeLast();
	}
	// "< ./file.json" sends that file.
	if (body.size() == 1 && body.first().trimmed().startsWith(QLatin1Char('<'))) {
		QFile f(QDir(dir).filePath(body.first().trimmed().mid(1).trimmed()));
		if (f.open(QIODevice::ReadOnly)) {
			r.body = f.readAll();
		} else {
			r.error = QCoreApplication::translate("HttpClient", "Could not read the body file %1").arg(f.fileName());
		}
	} else {
		r.body = substitute(body.join(QLatin1Char('\n')), variables, dir).toUtf8();
	}
	return r;
}

QString HttpRequest::toCurl() const
{
	QStringList parts { QStringLiteral("curl") };
	if (method != QLatin1String("GET") || !body.isEmpty()) {
		parts << QStringLiteral("-X") << method;
	}
	parts << shellQuoted(url);
	for (const auto &h : headers) {
		parts << QStringLiteral("-H") << shellQuoted(h.first + QStringLiteral(": ") + h.second);
	}
	if (!body.isEmpty()) {
		parts << QStringLiteral("--data-raw") << shellQuoted(QString::fromUtf8(body));
	}
	return parts.join(QLatin1Char(' '));
}

QString HttpRequest::fromCurl(const QString &command)
{
	const QStringList words = shellWords(command);
	if (words.isEmpty() || !words.first().endsWith(QLatin1String("curl"))) {
		return QString();
	}
	QString method;
	QString url;
	QStringList headers;
	QString body;
	for (int i = 1; i < words.size(); ++i) {
		const QString w = words.at(i);
		const auto next = [&]() { return i + 1 < words.size() ? words.at(++i) : QString(); };
		if (w == QLatin1String("-X") || w == QLatin1String("--request")) {
			method = next().toUpper();
		} else if (w == QLatin1String("-H") || w == QLatin1String("--header")) {
			headers << next();
		} else if (w == QLatin1String("-d") || w == QLatin1String("--data") || w == QLatin1String("--data-raw") || w == QLatin1String("--data-binary")
			|| w == QLatin1String("--data-ascii")) {
			body += (body.isEmpty() ? QString() : QStringLiteral("&")) + next();
		} else if (w == QLatin1String("--json")) {
			body = next();
			headers << QStringLiteral("Content-Type: application/json") << QStringLiteral("Accept: application/json");
		} else if (w == QLatin1String("-u") || w == QLatin1String("--user")) {
			headers << QStringLiteral("Authorization: Basic ") + QString::fromLatin1(next().toUtf8().toBase64());
		} else if (w == QLatin1String("-A") || w == QLatin1String("--user-agent")) {
			headers << QStringLiteral("User-Agent: ") + next();
		} else if (w == QLatin1String("-b") || w == QLatin1String("--cookie")) {
			headers << QStringLiteral("Cookie: ") + next();
		} else if (w == QLatin1String("--url")) {
			url = next();
		} else if (w.startsWith(QLatin1Char('-'))) {
			// Flags that take a value, so the value isn't taken for the URL.
			static const QStringList withValue = { QStringLiteral("-o"), QStringLiteral("--output"), QStringLiteral("-m"), QStringLiteral("--max-time"),
				QStringLiteral("--connect-timeout"), QStringLiteral("-e"), QStringLiteral("--referer"), QStringLiteral("-x"), QStringLiteral("--proxy") };
			if (withValue.contains(w)) {
				next();
			}
		} else if (url.isEmpty()) {
			url = w;
		}
	}
	if (url.isEmpty()) {
		return QString();
	}
	if (method.isEmpty()) {
		method = body.isEmpty() ? QStringLiteral("GET") : QStringLiteral("POST");
	}
	QString out = method + QLatin1Char(' ') + url + QLatin1Char('\n');
	for (const QString &h : std::as_const(headers)) {
		out += h + QLatin1Char('\n');
	}
	if (!body.isEmpty()) {
		const QJsonDocument json = QJsonDocument::fromJson(body.toUtf8());
		out += QLatin1Char('\n') + (json.isNull() ? body : QString::fromUtf8(json.toJson(QJsonDocument::Indented)).trimmed()) + QLatin1Char('\n');
	}
	return out;
}
