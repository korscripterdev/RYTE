#include "core/EditorConfig.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QRegularExpression>
#include <QTextStream>

namespace EditorConfig {

namespace {

// EditorConfig globs: *, **, ?, [abc], [!abc], {a,b}, {1..3}.
QString globToRegex(const QString &glob)
{
	QString re;
	int braces = 0;
	for (int i = 0; i < glob.size(); ++i) {
		const QChar c = glob[i];
		if (c == QLatin1Char('*')) {
			if (i + 1 < glob.size() && glob[i + 1] == QLatin1Char('*')) {
				re += QStringLiteral(".*");
				++i;
			} else {
				re += QStringLiteral("[^/]*");
			}
		} else if (c == QLatin1Char('?')) {
			re += QStringLiteral("[^/]");
		} else if (c == QLatin1Char('[')) {
			const int close = glob.indexOf(QLatin1Char(']'), i);
			if (close < 0) {
				re += QStringLiteral("\\[");
				continue;
			}
			QString set = glob.mid(i + 1, close - i - 1);
			if (set.startsWith(QLatin1Char('!'))) {
				set[0] = QLatin1Char('^');
			}
			re += QLatin1Char('[') + set + QLatin1Char(']');
			i = close;
		} else if (c == QLatin1Char('{')) {
			const int close = glob.indexOf(QLatin1Char('}'), i);
			static const QRegularExpression range(QStringLiteral("^(-?\\d+)\\.\\.(-?\\d+)$"));
			const auto m = close > 0 ? range.match(glob.mid(i + 1, close - i - 1)) : QRegularExpressionMatch();
			if (m.hasMatch()) {
				QStringList numbers;
				const int a = m.captured(1).toInt();
				const int b = m.captured(2).toInt();
				for (int n = qMin(a, b); n <= qMax(a, b) && numbers.size() < 1000; ++n) {
					numbers << QString::number(n);
				}
				re += QLatin1Char('(') + numbers.join(QLatin1Char('|')) + QLatin1Char(')');
				i = close;
			} else {
				re += QStringLiteral("(?:");
				++braces;
			}
		} else if (c == QLatin1Char('}') && braces > 0) {
			re += QLatin1Char(')');
			--braces;
		} else if (c == QLatin1Char(',') && braces > 0) {
			re += QLatin1Char('|');
		} else {
			re += QRegularExpression::escape(QString(c));
		}
	}
	return re;
}

struct Section
{
	QString pattern;
	QList<QPair<QString, QString>> values;
};

struct File
{
	bool root = false;
	QString dir;
	QList<Section> sections;
};

File parse(const QString &path)
{
	File file;
	file.dir = QFileInfo(path).absolutePath();
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
		return file;
	}
	QTextStream in(&f);
	Section *current = nullptr;
	while (!in.atEnd()) {
		const QString line = in.readLine().trimmed();
		if (line.isEmpty() || line.startsWith(QLatin1Char('#')) || line.startsWith(QLatin1Char(';'))) {
			continue;
		}
		if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
			file.sections << Section { line.mid(1, line.size() - 2), {} };
			current = &file.sections.last();
			continue;
		}
		const int eq = line.indexOf(QLatin1Char('='));
		if (eq < 0) {
			continue;
		}
		const QString key = line.left(eq).trimmed().toLower();
		const QString value = line.mid(eq + 1).trimmed().toLower();
		if (!current) {
			if (key == QLatin1String("root")) {
				file.root = value == QLatin1String("true");
			}
			continue;
		}
		current->values << qMakePair(key, value);
	}
	return file;
}

void apply(Properties &p, const QString &key, const QString &value)
{
	const int flag = value == QLatin1String("true") ? 1 : value == QLatin1String("false") ? 0 : -1;
	if (key == QLatin1String("indent_style")) {
		p.indentStyle = value == QLatin1String("unset") ? QString() : value;
	} else if (key == QLatin1String("indent_size")) {
		p.indentSize = value == QLatin1String("tab") ? -2 : value.toInt() > 0 ? value.toInt() : -1;
	} else if (key == QLatin1String("tab_width")) {
		p.tabWidth = value.toInt() > 0 ? value.toInt() : -1;
	} else if (key == QLatin1String("end_of_line")) {
		p.endOfLine = value == QLatin1String("unset") ? QString() : value;
	} else if (key == QLatin1String("charset")) {
		p.charset = value == QLatin1String("unset") ? QString() : value;
	} else if (key == QLatin1String("trim_trailing_whitespace")) {
		p.trimTrailingWhitespace = flag;
	} else if (key == QLatin1String("insert_final_newline")) {
		p.insertFinalNewline = flag;
	} else {
		return;
	}
	p.any = true;
}

} // namespace

bool matches(const QString &pattern, const QString &relativePath)
{
	QString glob = pattern;
	// A pattern without a slash matches the file name in any folder.
	if (!glob.contains(QLatin1Char('/'))) {
		glob = QStringLiteral("**/") + glob;
	} else if (glob.startsWith(QLatin1Char('/'))) {
		glob = glob.mid(1);
	}
	const QRegularExpression re(QRegularExpression::anchoredPattern(globToRegex(glob)));
	const QString path = relativePath;
	return re.match(path).hasMatch() || (glob.startsWith(QLatin1String("**/")) && QRegularExpression(QRegularExpression::anchoredPattern(globToRegex(glob.mid(3)))).match(path).hasMatch());
}

Properties forFile(const QString &path)
{
	Properties result;
	const QString absolute = QFileInfo(path).absoluteFilePath();
	QList<File> files;
	QDir dir = QFileInfo(absolute).absoluteDir();
	for (int depth = 0; depth < 64; ++depth) {
		const QString candidate = dir.filePath(QStringLiteral(".editorconfig"));
		if (QFileInfo::exists(candidate)) {
			files.prepend(parse(candidate));
			if (files.first().root) {
				break;
			}
		}
		if (!dir.cdUp()) {
			break;
		}
	}
	// Outer files first, so nearer ones (and later sections) override.
	for (const File &file : files) {
		const QString relative = QDir(file.dir).relativeFilePath(absolute);
		for (const Section &section : file.sections) {
			if (matches(section.pattern, relative)) {
				for (const auto &v : section.values) {
					apply(result, v.first, v.second);
				}
			}
		}
	}
	if (result.indentSize == -2) {
		result.indentSize = result.tabWidth;
	}
	if (result.tabWidth < 0 && result.indentSize > 0) {
		result.tabWidth = result.indentSize;
	}
	return result;
}

} // namespace EditorConfig
