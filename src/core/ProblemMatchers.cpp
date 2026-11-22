#include "core/ProblemMatchers.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>

namespace ProblemMatchers {

namespace {

Pattern pattern(const char *regexp, std::initializer_list<std::pair<const char *, int>> groups, bool loop = false)
{
	Pattern p;
	p.regexp = QRegularExpression(QString::fromUtf8(regexp));
	for (const auto &[name, index] : groups) {
		const QByteArray n(name);
		if (n == "file") p.file = index;
		else if (n == "location") p.location = index;
		else if (n == "line") p.line = index;
		else if (n == "column") p.column = index;
		else if (n == "endLine") p.endLine = index;
		else if (n == "endColumn") p.endColumn = index;
		else if (n == "severity") p.severity = index;
		else if (n == "code") p.code = index;
		else if (n == "message") p.message = index;
	}
	p.loop = loop;
	return p;
}

Matcher builtin(const QString &name)
{
	Matcher m;
	m.name = name;
	m.owner = name.mid(1);
	m.source = name.mid(1);
	m.severity = QStringLiteral("error");
	m.fileLocation = QStringLiteral("autoDetect");
	if (name == QLatin1String("$gcc")) {
		m.source = QStringLiteral("gcc");
		m.patterns << pattern(R"re(^(.*?):(\d+):(\d*):?\s+(?:fatal\s+)?(warning|error|note):\s+(.*)$)re",
			{ { "file", 1 }, { "line", 2 }, { "column", 3 }, { "severity", 4 }, { "message", 5 } });
	} else if (name == QLatin1String("$msCompile") || name == QLatin1String("$dotnet")) {
		m.source = name == QLatin1String("$dotnet") ? QStringLiteral("dotnet") : QStringLiteral("cpp");
		m.fileLocation = QStringLiteral("autoDetect");
		m.patterns << pattern(R"re(^(?:\s*\d+>)?(\S.*?)(?:\((\d+|\d+,\d+|\d+,\d+,\d+,\d+)\))?\s*:\s+(?:\w+\s+)?(error|warning|info)\s+(\w{1,2}\d+)?\s*:\s*(.*)$)re",
			{ { "file", 1 }, { "location", 2 }, { "severity", 3 }, { "code", 4 }, { "message", 5 } });
	} else if (name == QLatin1String("$tsc")) {
		m.source = QStringLiteral("ts");
		m.patterns << pattern(R"re(^([^\s].*)[\(:](\d+)[,:](\d+)(?:\):\s+|\s+-\s+)(error|warning|info)\s+TS(\d+)\s*:\s*(.*)$)re",
			{ { "file", 1 }, { "line", 2 }, { "column", 3 }, { "severity", 4 }, { "code", 5 }, { "message", 6 } });
	} else if (name == QLatin1String("$eslint-compact")) {
		m.source = QStringLiteral("eslint");
		m.patterns << pattern(R"re(^(.+):\sline\s(\d+),\scol\s(\d+),\s(Error|Warning|Info)\s-\s(.+)\s\((.+)\)$)re",
			{ { "file", 1 }, { "line", 2 }, { "column", 3 }, { "severity", 4 }, { "message", 5 }, { "code", 6 } });
	} else if (name == QLatin1String("$eslint-stylish")) {
		m.source = QStringLiteral("eslint");
		m.patterns << pattern(R"re(^((?:[a-zA-Z]:)*[./\\]*[^\s:]+\.\w+)$)re", { { "file", 1 } });
		m.patterns << pattern(R"re(^\s+(\d+):(\d+)\s+(error|warning|info)\s+(.+?)(?:\s\s+(.*))?$)re",
			{ { "line", 1 }, { "column", 2 }, { "severity", 3 }, { "message", 4 }, { "code", 5 } }, true);
	} else if (name == QLatin1String("$go")) {
		m.source = QStringLiteral("go");
		m.patterns << pattern(R"re(^([^:\s]*: )?((?:[a-zA-Z]:)?[^:\s]+\.go):(\d+)(?::(\d+))?: (.*)$)re",
			{ { "file", 2 }, { "line", 3 }, { "column", 4 }, { "message", 5 } });
	} else if (name == QLatin1String("$rustc")) {
		m.source = QStringLiteral("rustc");
		m.patterns << pattern(R"re(^(warning|error)(?:\[(.*?)\])?: (.*)$)re", { { "severity", 1 }, { "code", 2 }, { "message", 3 } });
		m.patterns << pattern(R"re(^\s*-->\s+(.*?):(\d+):(\d+)$)re", { { "file", 1 }, { "line", 2 }, { "column", 3 } });
	} else if (name == QLatin1String("$javac")) {
		m.source = QStringLiteral("javac");
		m.patterns << pattern(R"re(^(.+\.java):(\d+): (error|warning): (.*)$)re", { { "file", 1 }, { "line", 2 }, { "severity", 3 }, { "message", 4 } });
	} else if (name == QLatin1String("$kotlinc")) {
		m.source = QStringLiteral("kotlin");
		m.patterns << pattern(R"re(^(e|w|error|warning): (?:file://)?(.+?\.kts?):(\d+):(\d+):? (.*)$)re",
			{ { "severity", 1 }, { "file", 2 }, { "line", 3 }, { "column", 4 }, { "message", 5 } });
	} else if (name == QLatin1String("$maven")) {
		// "[ERROR] /src/App.java:[12,5] cannot find symbol" (maven-compiler-plugin); the
		// kotlin-maven-plugin's "[ERROR] /src/App.kt: (12, 5) …" is $maven-kotlin.
		m.source = QStringLiteral("maven");
		m.patterns << pattern(R"re(^\[(ERROR|WARNING)\]\s+(?:file://)?(.+?\.(?:java|kts?|scala|groovy)):\[(\d+),(\d+)\]\s+(.*)$)re",
			{ { "severity", 1 }, { "file", 2 }, { "line", 3 }, { "column", 4 }, { "message", 5 } });
	} else if (name == QLatin1String("$maven-kotlin")) {
		// A matcher's patterns are consecutive lines, so this one-line form is a matcher of its own.
		m.source = QStringLiteral("maven");
		m.patterns << pattern(R"re(^\[(ERROR|WARNING)\]\s+(?:file://)?(.+?\.(?:java|kts?)):\s*\((\d+),\s*(\d+)\)\s+(.*)$)re",
			{ { "severity", 1 }, { "file", 2 }, { "line", 3 }, { "column", 4 }, { "message", 5 } });
	} else if (name == QLatin1String("$cmake")) {
		m.source = QStringLiteral("cmake");
		m.patterns << pattern(R"re(^CMake (Error|Warning)(?: \(dev\))? at (.+?):(\d+) \((.*)\):?$)re",
			{ { "severity", 1 }, { "file", 2 }, { "line", 3 }, { "message", 4 } });
	} else if (name == QLatin1String("$python")) {
		m.source = QStringLiteral("python");
		m.python = true;
	} else {
		m.patterns.clear();
		m.name.clear();
	}
	return m;
}

int severityOf(const QString &text, const QString &fallback)
{
	for (const QString &candidate : { text, fallback }) {
		const QString s = candidate.toLower();
		if (s.startsWith(QLatin1String("err")) || s == QLatin1String("e") || s == QLatin1String("fatal")) {
			return 1;
		}
		if (s.startsWith(QLatin1String("warn")) || s == QLatin1String("w")) {
			return 2;
		}
		if (s.startsWith(QLatin1String("info")) || s == QLatin1String("note") || s == QLatin1String("i")) {
			return 3;
		}
		if (s == QLatin1String("hint")) {
			return 4;
		}
	}
	return 1;
}

QString resolvePath(const Matcher &m, QString file, const QString &cwd)
{
	file = file.trimmed();
	if (file.startsWith(QLatin1String("file://"))) {
		file = file.mid(7);
	}
	const QString base = m.base.isEmpty() ? cwd : m.base;
	if (m.fileLocation == QLatin1String("absolute")) {
		return QDir::cleanPath(file);
	}
	if (m.fileLocation == QLatin1String("relative")) {
		return QDir::cleanPath(QDir(base).absoluteFilePath(file));
	}
	// autoDetect
	if (QFileInfo(file).isAbsolute() && QFileInfo::exists(file)) {
		return QDir::cleanPath(file);
	}
	const QString relative = QDir::cleanPath(QDir(base).absoluteFilePath(file));
	return QFileInfo::exists(relative) || !QFileInfo(file).isAbsolute() ? relative : QDir::cleanPath(file);
}

// Data captured from one line by one pattern.
struct Captured {
	QString file, severity, code, message;
	int line = 0, column = 0, endLine = 0, endColumn = 0;
};

void capture(const Pattern &p, const QRegularExpressionMatch &m, Captured &c)
{
	auto group = [&m](int index) { return index > 0 ? m.captured(index) : QString(); };
	if (p.file) {
		c.file = group(p.file);
	}
	if (p.location) {
		const QStringList parts = group(p.location).split(QLatin1Char(','));
		if (!parts.value(0).isEmpty()) {
			c.line = parts.value(0).toInt();
		}
		c.column = parts.value(1).toInt();
		c.endLine = parts.value(2).toInt();
		c.endColumn = parts.value(3).toInt();
	}
	if (p.line && !group(p.line).isEmpty()) {
		c.line = group(p.line).toInt();
	}
	if (p.column && !group(p.column).isEmpty()) {
		c.column = group(p.column).toInt();
	}
	if (p.endLine && !group(p.endLine).isEmpty()) {
		c.endLine = group(p.endLine).toInt();
	}
	if (p.endColumn && !group(p.endColumn).isEmpty()) {
		c.endColumn = group(p.endColumn).toInt();
	}
	if (p.severity && !group(p.severity).isEmpty()) {
		c.severity = group(p.severity);
	}
	if (p.code && !group(p.code).isEmpty()) {
		c.code = group(p.code);
	}
	if (p.message && !group(p.message).isEmpty()) {
		c.message = group(p.message).trimmed();
	}
}

Problem makeProblem(const Matcher &m, const Captured &c, const QString &cwd)
{
	Problem p;
	p.path = resolvePath(m, c.file, cwd);
	LspDiagnostic &d = p.diagnostic;
	d.line = qMax(0, c.line - 1);
	d.character = qMax(0, c.column - 1);
	d.endLine = c.endLine > 0 ? c.endLine - 1 : d.line;
	d.endCharacter = c.endColumn > 0 ? c.endColumn - 1 : (c.column > 0 ? d.character + 1 : 1000);
	d.severity = severityOf(c.severity, m.severity);
	d.message = c.code.isEmpty() ? c.message : QStringLiteral("%1 [%2]").arg(c.message, c.code);
	d.source = m.source.isEmpty() ? m.owner : m.source;
	return p;
}

void matchPython(const Matcher &m, const QStringList &lines, const QString &cwd, QList<Problem> &out)
{
	static const QRegularExpression frame(QString::fromUtf8(R"re(^\s*File "(.+?)", line (\d+))re"));
	static const QRegularExpression error(QString::fromUtf8(R"re(^([A-Za-z_][\w.]*(?:Error|Exception|Warning|Exit|Interrupt|Iteration))(?::\s*(.*))?$)re"));
	Captured last;
	bool inTraceback = false;
	for (const QString &line : lines) {
		const QRegularExpressionMatch f = frame.match(line);
		if (f.hasMatch()) {
			last = Captured();
			last.file = f.captured(1);
			last.line = f.captured(2).toInt();
			inTraceback = true;
			continue;
		}
		if (!inTraceback) {
			continue;
		}
		const QRegularExpressionMatch e = error.match(line);
		if (e.hasMatch() && !last.file.isEmpty() && !last.file.startsWith(QLatin1Char('<'))) {
			last.message = e.captured(2).isEmpty() ? e.captured(1) : e.captured(1) + QStringLiteral(": ") + e.captured(2);
			last.severity = e.captured(1).endsWith(QLatin1String("Warning")) ? QStringLiteral("warning") : QStringLiteral("error");
			out << makeProblem(m, last, cwd);
			inTraceback = false;
			last = Captured();
		}
	}
}

} // namespace

QStringList builtinNames()
{
	return { QStringLiteral("$gcc"), QStringLiteral("$msCompile"), QStringLiteral("$tsc"), QStringLiteral("$eslint-compact"), QStringLiteral("$eslint-stylish"),
		QStringLiteral("$go"), QStringLiteral("$rustc"), QStringLiteral("$python"), QStringLiteral("$javac"), QStringLiteral("$kotlinc"), QStringLiteral("$maven"), QStringLiteral("$maven-kotlin"),
		QStringLiteral("$cmake"), QStringLiteral("$dotnet") };
}

QList<Matcher> parse(const QJsonValue &value, const QString &root, QString *error)
{
	QList<Matcher> out;
	if (value.isArray()) {
		for (const QJsonValue &v : value.toArray()) {
			out += parse(v, root, error);
		}
		return out;
	}
	if (value.isString()) {
		const Matcher m = builtin(value.toString());
		if (m.name.isEmpty()) {
			if (error) {
				*error = QStringLiteral("unknown problem matcher %1").arg(value.toString());
			}
		} else {
			out << m;
		}
		return out;
	}
	if (!value.isObject()) {
		return out;
	}
	const QJsonObject o = value.toObject();
	Matcher m;
	// "base": "$gcc" extends a built-in.
	if (o.contains(QStringLiteral("base"))) {
		m = builtin(o.value(QStringLiteral("base")).toString());
	}
	if (m.severity.isEmpty()) {
		m.severity = QStringLiteral("error");
	}
	if (m.fileLocation.isEmpty()) {
		m.fileLocation = QStringLiteral("relative");
	}
	m.owner = o.value(QStringLiteral("owner")).toString(m.owner.isEmpty() ? QStringLiteral("task") : m.owner);
	m.source = o.value(QStringLiteral("source")).toString(m.source.isEmpty() ? m.owner : m.source);
	m.severity = o.value(QStringLiteral("severity")).toString(m.severity);
	const QJsonValue location = o.value(QStringLiteral("fileLocation"));
	auto substitute = [&root](QString s) { return s.replace(QLatin1String("${workspaceFolder}"), root).replace(QLatin1String("${workspaceRoot}"), root); };
	if (location.isString()) {
		m.fileLocation = location.toString();
	} else if (location.isArray()) {
		const QJsonArray a = location.toArray();
		m.fileLocation = a.at(0).toString();
		m.base = substitute(a.at(1).toString());
	}
	if (m.fileLocation == QLatin1String("relative") && m.base.isEmpty()) {
		m.base = root;
	}
	const QJsonValue patternValue = o.value(QStringLiteral("pattern"));
	QJsonArray patterns;
	if (patternValue.isArray()) {
		patterns = patternValue.toArray();
	} else if (patternValue.isObject()) {
		patterns.append(patternValue);
	} else if (patternValue.isString()) {
		// A named pattern ("$gcc") reuses that matcher's patterns.
		const Matcher named = builtin(patternValue.toString());
		m.patterns = named.patterns;
		m.python = named.python;
	}
	if (!patterns.isEmpty()) {
		m.patterns.clear();
		m.python = false;
	}
	for (int pi = 0; pi < patterns.size(); ++pi) {
		const QJsonObject po = patterns.at(pi).toObject();
		Pattern p;
		p.regexp = QRegularExpression(po.value(QStringLiteral("regexp")).toString());
		if (!p.regexp.isValid()) {
			if (error) {
				*error = QStringLiteral("invalid regexp: %1").arg(p.regexp.errorString());
			}
			return out;
		}
		const bool last = pi == patterns.size() - 1;
		auto index = [&po](const char *key, int fallback) { return po.value(QLatin1String(key)).toInt(fallback); };
		// VS Code defaults for a single-line pattern: file 1, line 2, column 3, message 5.
		const bool single = patterns.size() == 1;
		p.file = index("file", single ? 1 : 0);
		p.location = index("location", 0);
		p.line = index("line", single && !p.location ? 2 : 0);
		p.column = index("column", single && !p.location ? 3 : 0);
		p.endLine = index("endLine", 0);
		p.endColumn = index("endColumn", 0);
		p.severity = index("severity", 0);
		p.code = index("code", 0);
		p.message = index("message", single || last ? 5 : 0);
		if (!po.contains(QStringLiteral("message")) && single) {
			p.message = 5;
		}
		p.loop = po.value(QStringLiteral("loop")).toBool();
		m.patterns << p;
	}
	m.name = m.owner;
	if (!m.patterns.isEmpty() || m.python) {
		out << m;
	}
	return out;
}

QList<Matcher> autoDetect()
{
	QList<Matcher> out;
	for (const char *name : { "$gcc", "$msCompile", "$tsc", "$rustc", "$python", "$javac", "$kotlinc", "$maven", "$maven-kotlin", "$go", "$cmake" }) {
		out << builtin(QString::fromLatin1(name));
	}
	return out;
}

QList<Problem> match(const QList<Matcher> &matchers, const QString &output, const QString &cwd)
{
	QList<Problem> out;
	QStringList lines = output.split(QLatin1Char('\n'));
	for (QString &l : lines) {
		if (l.endsWith(QLatin1Char('\r'))) {
			l.chop(1);
		}
	}
	QSet<QString> seen;
	for (const Matcher &m : matchers) {
		QList<Problem> found;
		if (m.python) {
			matchPython(m, lines, cwd, found);
		}
		const int n = int(m.patterns.size());
		for (int i = 0; n > 0 && i < lines.size(); ++i) {
			// Match the patterns on consecutive lines; the last may loop.
			Captured c;
			int j = i;
			bool ok = true;
			for (int k = 0; k < n - 1; ++k, ++j) {
				const QRegularExpressionMatch match = j < lines.size() ? m.patterns[k].regexp.match(lines[j]) : QRegularExpressionMatch();
				if (!match.hasMatch()) {
					ok = false;
					break;
				}
				capture(m.patterns[k], match, c);
			}
			if (!ok) {
				continue;
			}
			const Pattern &lastPattern = m.patterns[n - 1];
			bool any = false;
			while (j < lines.size()) {
				const QRegularExpressionMatch match = lastPattern.regexp.match(lines[j]);
				if (!match.hasMatch()) {
					break;
				}
				Captured each = c;
				capture(lastPattern, match, each);
				if (!each.file.isEmpty() && (each.line > 0 || each.message.size() > 0)) {
					found << makeProblem(m, each, cwd);
				}
				any = true;
				++j;
				if (!lastPattern.loop) {
					break;
				}
			}
			if (any) {
				i = j - 1;
			}
		}
		for (const Problem &p : std::as_const(found)) {
			// gcc's "note:" lines and duplicates from several matchers are dropped.
			if (p.diagnostic.severity >= 3 && m.name == QLatin1String("$gcc")) {
				continue;
			}
			const QString key = QStringLiteral("%1|%2|%3|%4").arg(p.path).arg(p.diagnostic.line).arg(p.diagnostic.character).arg(p.diagnostic.message);
			if (!seen.contains(key)) {
				seen.insert(key);
				out << p;
			}
		}
	}
	return out;
}

}
