#include "git/CommitChecks.h"

#include <QFileInfo>
#include <QRegularExpression>

namespace CommitChecks {

namespace {
struct Rule {
	QStringList suffixes; // empty: every file
	QRegularExpression pattern;
	QString what;
};

const QList<Rule> &rules()
{
	static const QList<Rule> r {
		{ {}, QRegularExpression(QStringLiteral("\\b(TODO|FIXME|XXX|HACK)\\b")), QStringLiteral("TODO / FIXME") },
		{ { QStringLiteral("js"), QStringLiteral("jsx"), QStringLiteral("ts"), QStringLiteral("tsx"), QStringLiteral("mjs"), QStringLiteral("cjs"), QStringLiteral("vue"), QStringLiteral("svelte") },
			QRegularExpression(QStringLiteral("\\bconsole\\.(log|debug|trace|dir)\\s*\\(")), QStringLiteral("console.log") },
		{ { QStringLiteral("js"), QStringLiteral("jsx"), QStringLiteral("ts"), QStringLiteral("tsx"), QStringLiteral("mjs"), QStringLiteral("cjs"), QStringLiteral("vue"), QStringLiteral("svelte") },
			QRegularExpression(QStringLiteral("^\\s*debugger\\s*;?\\s*$")), QStringLiteral("debugger") },
		{ { QStringLiteral("py") }, QRegularExpression(QStringLiteral("^\\s*print\\s*\\(")), QStringLiteral("print(") },
		{ { QStringLiteral("py") }, QRegularExpression(QStringLiteral("\\b(breakpoint\\s*\\(\\)|pdb\\.set_trace\\s*\\()")), QStringLiteral("breakpoint()") },
		{ { QStringLiteral("rs") }, QRegularExpression(QStringLiteral("\\bdbg!\\s*\\(")), QStringLiteral("dbg!") },
		{ { QStringLiteral("php") }, QRegularExpression(QStringLiteral("\\b(var_dump|print_r|dd)\\s*\\(")), QStringLiteral("var_dump") },
		{ { QStringLiteral("rb") }, QRegularExpression(QStringLiteral("\\b(binding\\.pry|byebug)\\b")), QStringLiteral("binding.pry") },
	};
	return r;
}
} // namespace

QStringList leftovers(const QString &stagedDiff)
{
	static const QRegularExpression hunk(QStringLiteral("^@@ -\\d+(?:,\\d+)? \\+(\\d+)"));
	QStringList out;
	QString file, suffix;
	int line = 0;
	for (const QString &l : stagedDiff.split(QLatin1Char('\n'))) {
		if (l.startsWith(QLatin1String("+++ "))) {
			file = l.mid(4).startsWith(QLatin1String("b/")) ? l.mid(6) : QString();
			suffix = QFileInfo(file).suffix().toLower();
			continue;
		}
		if (const QRegularExpressionMatch m = hunk.match(l); m.hasMatch()) {
			line = m.captured(1).toInt();
			continue;
		}
		if (!l.startsWith(QLatin1Char('+')) || file.isEmpty()) continue;
		const QString text = l.mid(1);
		for (const Rule &r : rules()) {
			if ((r.suffixes.isEmpty() || r.suffixes.contains(suffix)) && r.pattern.match(text).hasMatch()) {
				out << QStringLiteral("%1:%2  %3  %4").arg(file).arg(line).arg(r.what, text.trimmed().left(80));
			}
		}
		++line;
	}
	return out;
}

} // namespace CommitChecks
