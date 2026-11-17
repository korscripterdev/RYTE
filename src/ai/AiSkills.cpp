#include "ai/AiSkills.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

namespace AiSkills {

FrontMatter parseFrontMatter(const QString &text)
{
	FrontMatter fm;
	QString t = text;
	t.replace(QLatin1String("\r\n"), QLatin1String("\n"));
	if (!t.startsWith(QLatin1String("---\n"))) {
		fm.body = t;
		return fm;
	}
	const qsizetype end = t.indexOf(QLatin1String("\n---"), 3);
	if (end < 0) {
		fm.body = t;
		return fm;
	}
	QString lastKey;
	for (const QString &line : t.mid(4, end - 4).split(QLatin1Char('\n'))) {
		const qsizetype colon = line.indexOf(QLatin1Char(':'));
		if (!line.startsWith(QLatin1Char(' ')) && colon > 0) {
			lastKey = line.left(colon).trimmed();
			QString value = line.mid(colon + 1).trimmed();
			if (value.size() >= 2 && ((value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"'))) || (value.startsWith(QLatin1Char('\'')) && value.endsWith(QLatin1Char('\''))))) {
				value = value.mid(1, value.size() - 2);
			}
			if (value == QLatin1String("|") || value == QLatin1String(">")) {
				value.clear(); // a block follows on the indented lines
			}
			fm.fields.insert(lastKey, value);
		} else if (!lastKey.isEmpty() && line.startsWith(QLatin1Char(' '))) {
			QString &v = fm.fields[lastKey];
			v += (v.isEmpty() ? QString() : QStringLiteral(" ")) + line.trimmed();
		}
	}
	qsizetype bodyStart = end + 4;
	if (bodyStart < t.size() && t.at(bodyStart) == QLatin1Char('\n')) {
		++bodyStart;
	}
	fm.body = t.mid(bodyStart);
	return fm;
}

QStringList skillFolders(const QString &dataDir, const QString &home, const QStringList &workspace, const QStringList &extra)
{
	QStringList out;
	for (const QString &w : workspace) {
		out << w + QStringLiteral("/.ryte/skills") << w + QStringLiteral("/.claude/skills");
	}
	out << extra << dataDir + QStringLiteral("/skills") << home + QStringLiteral("/.claude/skills");
	return out;
}

QStringList commandFolders(const QString &dataDir, const QString &home, const QStringList &workspace)
{
	QStringList out;
	for (const QString &w : workspace) {
		out << w + QStringLiteral("/.ryte/commands") << w + QStringLiteral("/.claude/commands");
	}
	out << dataDir + QStringLiteral("/commands") << home + QStringLiteral("/.claude/commands");
	return out;
}

QList<Skill> loadSkills(const QStringList &folders)
{
	QList<Skill> out;
	QSet<QString> seen;
	for (const QString &folder : folders) {
		const QDir dir(folder);
		for (const QString &sub : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
			QFile f(dir.filePath(sub + QStringLiteral("/SKILL.md")));
			if (!f.open(QIODevice::ReadOnly)) {
				continue;
			}
			const FrontMatter fm = parseFrontMatter(QString::fromUtf8(f.read(512 * 1024)));
			Skill s;
			s.name = fm.fields.value(QStringLiteral("name"), sub).trimmed();
			s.description = fm.fields.value(QStringLiteral("description"));
			s.folder = dir.filePath(sub);
			s.body = fm.body;
			if (!s.name.isEmpty() && !seen.contains(s.name)) {
				seen.insert(s.name);
				out.append(s);
			}
		}
	}
	return out;
}

QList<Command> loadCommands(const QStringList &folders)
{
	QList<Command> out;
	QSet<QString> seen;
	for (const QString &folder : folders) {
		const QDir dir(folder);
		for (const QFileInfo &info : dir.entryInfoList({ QStringLiteral("*.md") }, QDir::Files, QDir::Name)) {
			QFile f(info.absoluteFilePath());
			if (!f.open(QIODevice::ReadOnly)) {
				continue;
			}
			const FrontMatter fm = parseFrontMatter(QString::fromUtf8(f.read(256 * 1024)));
			Command c;
			c.name = info.completeBaseName();
			c.description = fm.fields.value(QStringLiteral("description"));
			if (c.description.isEmpty()) {
				c.description = fm.body.section(QLatin1Char('\n'), 0, 0).trimmed().left(80);
			}
			c.body = fm.body;
			c.path = info.absoluteFilePath();
			if (!seen.contains(c.name)) {
				seen.insert(c.name);
				out.append(c);
			}
		}
	}
	return out;
}

QString expandArguments(const QString &body, const QString &args)
{
	QString out = body;
	out.replace(QLatin1String("$ARGUMENTS"), args);
	const QStringList words = args.split(QLatin1Char(' '), Qt::SkipEmptyParts);
	for (int i = 9; i >= 1; --i) {
		out.replace(QStringLiteral("$%1").arg(i), words.value(i - 1));
	}
	return out;
}

} // namespace AiSkills
