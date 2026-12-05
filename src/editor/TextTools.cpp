#include "editor/TextTools.h"

#include "editor/ListNumbering.h"

#include "core/Settings.h"

#include <QCollator>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTimeZone>
#include <QUrl>
#include <QUuid>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <algorithm>
#include <cmath>

namespace TextTools {

namespace {

QStringList splitLines(const QString &text)
{
	return text.split(QLatin1Char('\n'));
}

QStringList words(const QString &text)
{
	// camelCase, PascalCase, snake_case, kebab-case, dot.case, spaces -> words.
	QString spaced;
	for (int i = 0; i < text.size(); ++i) {
		const QChar c = text.at(i);
		if (i > 0 && c.isUpper() && (text.at(i - 1).isLower() || text.at(i - 1).isDigit()
				|| (i + 1 < text.size() && text.at(i + 1).isLower() && text.at(i - 1).isUpper()))) {
			spaced += QLatin1Char(' ');
		}
		spaced += c.isLetterOrNumber() ? c : QChar(QLatin1Char(' '));
	}
	return spaced.split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

// Applies fn to each run of word characters (keeps the punctuation between them).
QString perIdentifier(const QString &text, const std::function<QString(const QString &)> &fn)
{
	static const QRegularExpression ident(QStringLiteral("[\\p{L}\\p{N}_\\-.$/]+"));
	QString out;
	int pos = 0;
	auto it = ident.globalMatch(text);
	while (it.hasNext()) {
		const QRegularExpressionMatch m = it.next();
		out += text.mid(pos, m.capturedStart() - pos);
		out += fn(m.captured());
		pos = int(m.capturedEnd());
	}
	return out + text.mid(pos);
}

QString capitalize(const QString &w)
{
	return w.isEmpty() ? w : w.left(1).toUpper() + w.mid(1).toLower();
}

QString joinWords(const QString &text, const QString &sep, int mode)
{
	// mode 0 lower, 1 upper, 2 capitalized
	QStringList ws = words(text);
	for (QString &w : ws) {
		w = mode == 0 ? w.toLower() : mode == 1 ? w.toUpper() : capitalize(w);
	}
	return ws.join(sep);
}

QList<QStringList> parseCsv(const QString &text, QChar sep)
{
	QList<QStringList> rows;
	QStringList row;
	QString field;
	bool quoted = false;
	for (int i = 0; i < text.size(); ++i) {
		const QChar c = text.at(i);
		if (quoted) {
			if (c == QLatin1Char('"')) {
				if (i + 1 < text.size() && text.at(i + 1) == QLatin1Char('"')) {
					field += c;
					++i;
				} else {
					quoted = false;
				}
			} else {
				field += c;
			}
		} else if (c == QLatin1Char('"') && field.isEmpty()) {
			quoted = true;
		} else if (c == sep) {
			row << field;
			field.clear();
		} else if (c == QLatin1Char('\n')) {
			row << field;
			field.clear();
			if (!(row.size() == 1 && row.first().isEmpty())) {
				rows << row;
			}
			row.clear();
		} else if (c != QLatin1Char('\r')) {
			field += c;
		}
	}
	row << field;
	if (!(row.size() == 1 && row.first().isEmpty())) {
		rows << row;
	}
	return rows;
}

QString csvField(const QString &value, QChar sep)
{
	if (value.contains(sep) || value.contains(QLatin1Char('"')) || value.contains(QLatin1Char('\n'))) {
		return QLatin1Char('"') + QString(value).replace(QStringLiteral("\""), QStringLiteral("\"\"")) + QLatin1Char('"');
	}
	return value;
}

QString padTo(const QString &text, int width)
{
	return text + QString(qMax(0, width - displayWidth(text)), QLatin1Char(' '));
}

QString markdownTable(const QList<QStringList> &rowsIn)
{
	if (rowsIn.isEmpty()) {
		return QString();
	}
	QList<QStringList> rows = rowsIn;
	int columns = 0;
	for (const QStringList &r : rows) {
		columns = qMax(columns, int(r.size()));
	}
	QList<int> widths(columns, 3);
	for (QStringList &r : rows) {
		while (r.size() < columns) {
			r << QString();
		}
		for (int c = 0; c < columns; ++c) {
			r[c] = r[c].trimmed().replace(QLatin1Char('|'), QStringLiteral("\\|"));
			widths[c] = qMax(widths[c], displayWidth(r[c]));
		}
	}
	QStringList out;
	for (int i = 0; i < rows.size(); ++i) {
		QStringList cells;
		for (int c = 0; c < columns; ++c) {
			cells << padTo(rows[i][c], widths[c]);
		}
		out << QStringLiteral("| ") + cells.join(QStringLiteral(" | ")) + QStringLiteral(" |");
		if (i == 0) {
			QStringList dashes;
			for (int c = 0; c < columns; ++c) {
				dashes << QString(widths[c], QLatin1Char('-'));
			}
			out << QStringLiteral("| ") + dashes.join(QStringLiteral(" | ")) + QStringLiteral(" |");
		}
	}
	return out.join(QLatin1Char('\n'));
}

QString formatMarkdownTable(const QString &text, Context &ctx)
{
	QList<QStringList> rows;
	QList<QString> aligns;
	for (const QString &line : splitLines(text)) {
		QString l = line.trimmed();
		if (l.isEmpty()) {
			continue;
		}
		if (l.startsWith(QLatin1Char('|'))) {
			l.remove(0, 1);
		}
		if (l.endsWith(QLatin1Char('|')) && !l.endsWith(QStringLiteral("\\|"))) {
			l.chop(1);
		}
		static const QRegularExpression cellSplit(QStringLiteral("(?<!\\\\)\\|"));
		QStringList cells = l.split(cellSplit);
		static const QRegularExpression sepRow(QStringLiteral("^\\s*:?-{1,}:?\\s*$"));
		bool separator = !cells.isEmpty();
		for (const QString &c : cells) {
			separator = separator && sepRow.match(c).hasMatch();
		}
		if (separator) {
			for (const QString &c : cells) {
				const QString t = c.trimmed();
				aligns << (t.startsWith(QLatin1Char(':')) && t.endsWith(QLatin1Char(':')) ? QStringLiteral("c")
						: t.endsWith(QLatin1Char(':')) ? QStringLiteral("r") : t.startsWith(QLatin1Char(':')) ? QStringLiteral("l") : QString());
			}
			continue;
		}
		for (QString &c : cells) {
			c = c.trimmed();
		}
		rows << cells;
	}
	if (rows.isEmpty()) {
		ctx.message(QCoreApplication::translate("TextTools", "Select a Markdown table first."));
		return text;
	}
	QString table = markdownTable(rows);
	if (!aligns.isEmpty()) {
		QStringList lines = splitLines(table);
		QStringList cells = lines[1].mid(2, lines[1].size() - 4).split(QStringLiteral(" | "));
		for (int i = 0; i < cells.size() && i < aligns.size(); ++i) {
			const int w = int(cells[i].size());
			if (aligns[i] == QLatin1String("c")) {
				cells[i] = QLatin1Char(':') + QString(qMax(1, w - 2), QLatin1Char('-')) + QLatin1Char(':');
			} else if (aligns[i] == QLatin1String("r")) {
				cells[i] = QString(qMax(1, w - 1), QLatin1Char('-')) + QLatin1Char(':');
			} else if (aligns[i] == QLatin1String("l")) {
				cells[i] = QLatin1Char(':') + QString(qMax(1, w - 1), QLatin1Char('-'));
			}
		}
		lines[1] = QStringLiteral("| ") + cells.join(QStringLiteral(" | ")) + QStringLiteral(" |");
		table = lines.join(QLatin1Char('\n'));
	}
	return table;
}

QString hash(const QString &text, QCryptographicHash::Algorithm algorithm)
{
	return QString::fromLatin1(QCryptographicHash::hash(text.toUtf8(), algorithm).toHex());
}

quint32 crc32(const QByteArray &data)
{
	static quint32 table[256];
	static bool ready = false;
	if (!ready) {
		for (quint32 i = 0; i < 256; ++i) {
			quint32 c = i;
			for (int k = 0; k < 8; ++k) {
				c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
			}
			table[i] = c;
		}
		ready = true;
	}
	quint32 crc = 0xFFFFFFFFu;
	for (const char ch : data) {
		crc = table[(crc ^ quint8(ch)) & 0xFF] ^ (crc >> 8);
	}
	return crc ^ 0xFFFFFFFFu;
}

const QStringList &loremWords()
{
	static const QStringList w = QStringLiteral(
		"lorem ipsum dolor sit amet consectetur adipiscing elit sed do eiusmod tempor incididunt ut labore et dolore magna aliqua ut enim ad minim "
		"veniam quis nostrud exercitation ullamco laboris nisi ut aliquip ex ea commodo consequat duis aute irure dolor in reprehenderit in voluptate "
		"velit esse cillum dolore eu fugiat nulla pariatur excepteur sint occaecat cupidatat non proident sunt in culpa qui officia deserunt mollit "
		"anim id est laborum").split(QLatin1Char(' '));
	return w;
}

QString loremSentence(int words)
{
	QStringList out;
	auto *rng = QRandomGenerator::global();
	for (int i = 0; i < words; ++i) {
		out << loremWords().at(rng->bounded(int(loremWords().size())));
	}
	QString s = out.join(QLatin1Char(' '));
	s[0] = s[0].toUpper();
	return s + QLatin1Char('.');
}

QString randomString(int length, const QString &alphabet)
{
	QString s;
	auto *rng = QRandomGenerator::system();
	for (int i = 0; i < length; ++i) {
		s += alphabet.at(rng->bounded(int(alphabet.size())));
	}
	return s;
}

// Numbers in any base, with optional 0x / 0b / 0o prefixes and _ separators.
bool parseInteger(QString text, int base, qlonglong *value)
{
	text = text.trimmed().remove(QLatin1Char('_'));
	bool negative = text.startsWith(QLatin1Char('-'));
	if (negative) {
		text.remove(0, 1);
	}
	const QString lower = text.toLower();
	if ((base == 16 && lower.startsWith(QLatin1String("0x"))) || (base == 2 && lower.startsWith(QLatin1String("0b")))
		|| (base == 8 && lower.startsWith(QLatin1String("0o")))) {
		text = text.mid(2);
	}
	if (base == 16 && text.startsWith(QLatin1Char('#'))) {
		text = text.mid(1);
	}
	bool ok = false;
	const qlonglong v = text.toLongLong(&ok, base);
	if (ok) {
		*value = negative ? -v : v;
	}
	return ok;
}

QString convertBase(const QString &text, Context &ctx, int from, int to, const QString &prefix)
{
	return perIdentifier(text, [&](const QString &token) {
		qlonglong v = 0;
		if (!parseInteger(token, from, &v)) {
			return token;
		}
		return (v < 0 ? QStringLiteral("-") : QString()) + prefix + QString::number(qAbs(v), to).toUpper();
	}) + (ctx.cancelled ? QString() : QString());
}

QStringList numbersIn(const QString &text)
{
	QStringList out;
	static const QRegularExpression number(QStringLiteral("-?\\d+(?:[.,]\\d+)?"));
	auto it = number.globalMatch(text);
	while (it.hasNext()) {
		out << it.next().captured().replace(QLatin1Char(','), QLatin1Char('.'));
	}
	return out;
}

QString yamlScalar(const QJsonValue &v)
{
	if (v.isString()) {
		const QString s = v.toString();
		static const QRegularExpression plain(QStringLiteral("^[\\p{L}_][\\p{L}\\p{N}_ ./-]*$"));
		static const QStringList reserved = { QStringLiteral("true"), QStringLiteral("false"), QStringLiteral("null"), QStringLiteral("yes"), QStringLiteral("no") };
		if (plain.match(s).hasMatch() && !reserved.contains(s.toLower()) && !s.endsWith(QLatin1Char(' '))) {
			return s;
		}
		return QString::fromUtf8(QJsonDocument(QJsonArray { s }).toJson(QJsonDocument::Compact)).mid(1).chopped(1);
	}
	if (v.isBool()) {
		return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
	}
	if (v.isDouble()) {
		return QString::number(v.toDouble(), 'g', 15);
	}
	return QStringLiteral("null");
}

void toYaml(const QJsonValue &v, int depth, QStringList *out, const QString &lead)
{
	const QString pad(depth * 2, QLatin1Char(' '));
	if (v.isObject()) {
		const QJsonObject o = v.toObject();
		if (o.isEmpty()) {
			out->append(lead + QStringLiteral("{}"));
			return;
		}
		bool first = true;
		for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
			const QString prefix = first && !lead.isEmpty() ? lead : pad;
			first = false;
			if ((it->isObject() && !it->toObject().isEmpty()) || (it->isArray() && !it->toArray().isEmpty())) {
				out->append(prefix + it.key() + QLatin1Char(':'));
				toYaml(*it, depth + 1, out, QString());
			} else {
				out->append(prefix + it.key() + QStringLiteral(": ") + (it->isObject() ? QStringLiteral("{}") : it->isArray() ? QStringLiteral("[]") : yamlScalar(*it)));
			}
		}
	} else if (v.isArray()) {
		for (const QJsonValue &item : v.toArray()) {
			if (item.isObject() || item.isArray()) {
				toYaml(item, depth + 1, out, pad + QStringLiteral("- "));
			} else {
				out->append(pad + QStringLiteral("- ") + yamlScalar(item));
			}
		}
	} else {
		out->append(lead + yamlScalar(v));
	}
}

QString formatXml(const QString &text, Context &ctx, bool pretty)
{
	QXmlStreamReader reader(text);
	QString out;
	QXmlStreamWriter writer(&out);
	writer.setAutoFormatting(pretty);
	writer.setAutoFormattingIndent(ctx.insertSpaces ? ctx.tabSize : -1);
	const bool declaration = text.trimmed().startsWith(QLatin1String("<?xml"));
	while (!reader.atEnd()) {
		reader.readNext();
		if (reader.isStartDocument()) {
			if (declaration) {
				writer.writeStartDocument(reader.documentVersion().toString().isEmpty() ? QStringLiteral("1.0") : reader.documentVersion().toString());
			}
			continue;
		}
		if (reader.isCharacters() && reader.isWhitespace()) {
			continue;
		}
		if (reader.isEndDocument()) {
			break;
		}
		writer.writeCurrentToken(reader);
	}
	if (reader.hasError()) {
		ctx.message(QCoreApplication::translate("TextTools", "Invalid XML: %1 (line %2)").arg(reader.errorString()).arg(reader.lineNumber()));
		return text;
	}
	return out.trimmed();
}

QString formatCss(const QString &text, Context &ctx)
{
	const QString unit = ctx.insertSpaces ? QString(ctx.tabSize, QLatin1Char(' ')) : QStringLiteral("\t");
	QString out;
	int depth = 0;
	bool inString = false;
	QChar quote;
	QString line;
	const auto flush = [&] {
		const QString t = line.trimmed();
		if (!t.isEmpty()) {
			out += unit.repeated(depth) + t + QLatin1Char('\n');
		}
		line.clear();
	};
	for (int i = 0; i < text.size(); ++i) {
		const QChar c = text.at(i);
		if (inString) {
			line += c;
			if (c == quote && text.at(i - 1) != QLatin1Char('\\')) {
				inString = false;
			}
			continue;
		}
		if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
			inString = true;
			quote = c;
			line += c;
		} else if (c == QLatin1Char('{')) {
			line = line.trimmed() + QStringLiteral(" {");
			flush();
			++depth;
		} else if (c == QLatin1Char('}')) {
			flush();
			depth = qMax(0, depth - 1);
			out += unit.repeated(depth) + QStringLiteral("}\n");
			if (depth == 0) {
				out += QLatin1Char('\n');
			}
		} else if (c == QLatin1Char(';')) {
			line += c;
			flush();
		} else if (c == QLatin1Char('\n') || c == QLatin1Char('\r')) {
			line += QLatin1Char(' ');
		} else {
			line += c;
		}
	}
	flush();
	static const QRegularExpression colon(QStringLiteral("^(\\s*[\\w-]+)\\s*:\\s*"), QRegularExpression::MultilineOption);
	out.replace(colon, QStringLiteral("\\1: "));
	return out.trimmed();
}

QString minifyCss(const QString &text)
{
	QString t = text;
	static const QRegularExpression comments(QStringLiteral("/\\*[\\s\\S]*?\\*/"));
	t.remove(comments);
	static const QRegularExpression space(QStringLiteral("\\s+"));
	t.replace(space, QStringLiteral(" "));
	static const QRegularExpression around(QStringLiteral("\\s*([{}:;,>])\\s*"));
	t.replace(around, QStringLiteral("\\1"));
	t.replace(QStringLiteral(";}"), QStringLiteral("}"));
	return t.trimmed();
}

QString toggleWrap(const QString &text, const QString &marker)
{
	if (text.size() >= 2 * marker.size() && text.startsWith(marker) && text.endsWith(marker)) {
		return text.mid(marker.size(), text.size() - 2 * marker.size());
	}
	return marker + text + marker;
}

QString commentPrefix(const QString &language)
{
	static const QStringList hash = { QStringLiteral("python"), QStringLiteral("ruby"), QStringLiteral("perl"), QStringLiteral("shellscript"),
		QStringLiteral("zsh"), QStringLiteral("fish"), QStringLiteral("powershell"), QStringLiteral("yaml"), QStringLiteral("toml"), QStringLiteral("r"),
		QStringLiteral("julia"), QStringLiteral("elixir"), QStringLiteral("cmake"), QStringLiteral("makefile"), QStringLiteral("dockerfile"), QStringLiteral("nim") };
	if (hash.contains(language)) {
		return QStringLiteral("#");
	}
	if (language == QLatin1String("lua") || language == QLatin1String("sql") || language == QLatin1String("haskell")) {
		return QStringLiteral("--");
	}
	return QStringLiteral("//");
}

// "Align by" the first occurrence of a separator on each line.
QString alignOn(const QString &text, const QString &sep)
{
	QStringList lines = splitLines(text);
	int column = 0;
	for (const QString &l : lines) {
		const int at = int(l.indexOf(sep));
		if (at > 0) {
			column = qMax(column, displayWidth(l.left(at).trimmed().isEmpty() ? l.left(at) : QString(l.left(at)).remove(QRegularExpression(QStringLiteral("\\s+$")))));
		}
	}
	for (QString &l : lines) {
		const int at = int(l.indexOf(sep));
		if (at <= 0) {
			continue;
		}
		QString left = l.left(at);
		left.remove(QRegularExpression(QStringLiteral("\\s+$")));
		l = padTo(left, column) + QLatin1Char(' ') + sep + QLatin1Char(' ') + l.mid(at + sep.size()).trimmed();
	}
	return lines.join(QLatin1Char('\n'));
}

// Comments after code start in one column; Hangul and other wide characters count as two columns,
// so the comments line up in a monospace font with Korean in the code.
QString alignTrailingComments(const QString &text, const QString &languageId)
{
	static const QStringList hash = { QStringLiteral("python"), QStringLiteral("shellscript"), QStringLiteral("ruby"), QStringLiteral("yaml"), QStringLiteral("toml"),
		QStringLiteral("perl"), QStringLiteral("r"), QStringLiteral("makefile"), QStringLiteral("dockerfile"), QStringLiteral("powershell"), QStringLiteral("cmake") };
	static const QStringList dash = { QStringLiteral("sql"), QStringLiteral("lua"), QStringLiteral("haskell"), QStringLiteral("elm") };
	const QString marker = hash.contains(languageId) ? QStringLiteral("#") : dash.contains(languageId) ? QStringLiteral("--")
		: (languageId == QLatin1String("ini") || languageId == QLatin1String("asm")) ? QStringLiteral(";") : QStringLiteral("//");
	QStringList lines = splitLines(text);
	// Where the comment starts on each line (outside strings), -1 for none.
	QList<int> at;
	int column = 0;
	for (const QString &l : std::as_const(lines)) {
		int found = -1;
		QChar quote;
		for (int i = 0; i < l.size(); ++i) {
			const QChar c = l[i];
			if (!quote.isNull()) {
				if (c == QLatin1Char('\\')) {
					++i;
				} else if (c == quote) {
					quote = QChar();
				}
				continue;
			}
			if (c == QLatin1Char('"') || c == QLatin1Char('\'') || c == QLatin1Char('`')) {
				quote = c;
				continue;
			}
			if (l.mid(i, marker.size()) == marker) {
				found = i;
				break;
			}
		}
		const QString code = found > 0 ? QString(l.left(found)).remove(QRegularExpression(QStringLiteral("\\s+$"))) : QString();
		if (found > 0 && !code.trimmed().isEmpty()) {
			at << found;
			column = qMax(column, displayWidth(code));
		} else {
			at << -1;
		}
	}
	for (int i = 0; i < lines.size(); ++i) {
		if (at[i] < 0) {
			continue;
		}
		QString code = lines[i].left(at[i]);
		code.remove(QRegularExpression(QStringLiteral("\\s+$")));
		lines[i] = padTo(code, column) + QLatin1Char(' ') + lines[i].mid(at[i]);
	}
	return lines.join(QLatin1Char('\n'));
}

QString wrapParagraphs(const QString &text, int column)
{
	QStringList out;
	QStringList paragraph;
	QString indent;
	const auto flush = [&] {
		if (paragraph.isEmpty()) {
			return;
		}
		const QStringList ws = paragraph.join(QLatin1Char(' ')).split(QLatin1Char(' '), Qt::SkipEmptyParts);
		QString line = indent;
		for (const QString &w : ws) {
			if (line.size() > indent.size() && displayWidth(line) + 1 + displayWidth(w) > column) {
				out << line;
				line = indent;
			}
			line += (line.size() > indent.size() ? QStringLiteral(" ") : QString()) + w;
		}
		out << line;
		paragraph.clear();
	};
	for (const QString &l : splitLines(text)) {
		if (l.trimmed().isEmpty()) {
			flush();
			out << QString();
			continue;
		}
		if (paragraph.isEmpty()) {
			int i = 0;
			while (i < l.size() && l.at(i).isSpace()) {
				++i;
			}
			indent = l.left(i);
		}
		paragraph << l.trimmed();
	}
	flush();
	return out.join(QLatin1Char('\n'));
}

QString fullToHalf(const QString &text)
{
	QString out = text;
	for (QChar &c : out) {
		const ushort u = c.unicode();
		if (u >= 0xFF01 && u <= 0xFF5E) {
			c = QChar(u - 0xFEE0);
		} else if (u == 0x3000) {
			c = QLatin1Char(' ');
		}
	}
	return out;
}

QString halfToFull(const QString &text)
{
	QString out = text;
	for (QChar &c : out) {
		const ushort u = c.unicode();
		if (u >= 0x21 && u <= 0x7E) {
			c = QChar(u + 0xFEE0);
		} else if (u == 0x20) {
			c = QChar(0x3000);
		}
	}
	return out;
}

QString markdownToc(const QString &doc)
{
	QStringList out;
	bool fence = false;
	for (const QString &l : splitLines(doc)) {
		if (l.trimmed().startsWith(QLatin1String("```"))) {
			fence = !fence;
		}
		static const QRegularExpression heading(QStringLiteral("^(#{1,6})\\s+(.+?)\\s*#*\\s*$"));
		const QRegularExpressionMatch m = heading.match(l);
		if (fence || !m.hasMatch() || m.captured(1).size() == 1) {
			continue;
		}
		const QString title = m.captured(2);
		QString anchor = title.toLower();
		static const QRegularExpression strip(QStringLiteral("[^\\p{L}\\p{N} _-]"));
		anchor.remove(strip);
		anchor.replace(QLatin1Char(' '), QLatin1Char('-'));
		out << QString((m.captured(1).size() - 2) * 2, QLatin1Char(' ')) + QStringLiteral("- [%1](#%2)").arg(title, anchor);
	}
	return out.join(QLatin1Char('\n'));
}

QString debugStatementPattern(const QString &language)
{
	if (language == QLatin1String("python")) {
		return QStringLiteral("^\\s*(print|breakpoint|pdb\\.set_trace)\\s*\\(");
	}
	if (language.startsWith(QLatin1String("javascript")) || language.startsWith(QLatin1String("typescript")) || language == QLatin1String("vue")) {
		return QStringLiteral("^\\s*(console\\.(log|debug|info|trace|dir|table)\\s*\\(|debugger\\s*;?\\s*$)");
	}
	if (language == QLatin1String("c") || language == QLatin1String("cpp")) {
		return QStringLiteral("^\\s*(printf|std::cout|std::cerr|fprintf\\s*\\(\\s*stderr|qDebug)\\b");
	}
	if (language == QLatin1String("java") || language == QLatin1String("kotlin")) {
		return QStringLiteral("^\\s*(System\\.out\\.print|System\\.err\\.print|println\\s*\\()");
	}
	if (language == QLatin1String("csharp")) {
		return QStringLiteral("^\\s*(Console\\.Write|Debug\\.Write)");
	}
	if (language == QLatin1String("go")) {
		return QStringLiteral("^\\s*(fmt\\.Print|log\\.Print)");
	}
	if (language == QLatin1String("rust")) {
		return QStringLiteral("^\\s*(println!|dbg!|eprintln!)");
	}
	if (language == QLatin1String("php")) {
		return QStringLiteral("^\\s*(var_dump|print_r|error_log)\\s*\\(");
	}
	return QStringLiteral("^\\s*(console\\.log|print|printf|println)\\s*\\(");
}

double parseNumber(const QString &s, bool *ok)
{
	return QString(s).replace(QLatin1Char(','), QLatin1Char('.')).toDouble(ok);
}

QString trimNumber(double v)
{
	QString s = QString::number(v, 'f', 6);
	if (s.contains(QLatin1Char('.'))) {
		while (s.endsWith(QLatin1Char('0'))) {
			s.chop(1);
		}
		if (s.endsWith(QLatin1Char('.'))) {
			s.chop(1);
		}
	}
	return s;
}

} // namespace

int displayWidth(const QString &text)
{
	int w = 0;
	for (const QChar c : text) {
		const ushort u = c.unicode();
		const bool wide = (u >= 0x1100 && u <= 0x115F) || (u >= 0x2E80 && u <= 0xA4CF) || (u >= 0xAC00 && u <= 0xD7A3) || (u >= 0xF900 && u <= 0xFAFF)
			|| (u >= 0xFE30 && u <= 0xFE4F) || (u >= 0xFF00 && u <= 0xFF60) || (u >= 0xFFE0 && u <= 0xFFE6);
		w += wide ? 2 : 1;
	}
	return w;
}

// --- JSON that keeps the key order -----------------------------------------

QString formatJson(const QString &text, int indent, QString *error)
{
	QJsonParseError parse;
	QJsonDocument::fromJson(text.toUtf8(), &parse);
	if (parse.error != QJsonParseError::NoError) {
		if (error) {
			*error = parse.errorString() + QStringLiteral(" (") + QString::number(parse.offset) + QLatin1Char(')');
		}
		return text;
	}
	const QString unit = indent < 0 ? QStringLiteral("\t") : QString(indent, QLatin1Char(' '));
	QString out;
	int depth = 0;
	bool inString = false;
	for (int i = 0; i < text.size(); ++i) {
		const QChar c = text.at(i);
		if (inString) {
			out += c;
			if (c == QLatin1Char('\\') && i + 1 < text.size()) {
				out += text.at(++i);
			} else if (c == QLatin1Char('"')) {
				inString = false;
			}
			continue;
		}
		if (c.isSpace()) {
			continue;
		}
		if (c == QLatin1Char('"')) {
			inString = true;
			out += c;
		} else if (c == QLatin1Char('{') || c == QLatin1Char('[')) {
			// Empty containers stay on one line.
			int j = i + 1;
			while (j < text.size() && text.at(j).isSpace()) {
				++j;
			}
			if (j < text.size() && (text.at(j) == QLatin1Char('}') || text.at(j) == QLatin1Char(']'))) {
				out += c;
				out += text.at(j);
				i = j;
				continue;
			}
			out += c + QLatin1Char('\n') + unit.repeated(++depth);
		} else if (c == QLatin1Char('}') || c == QLatin1Char(']')) {
			out += QLatin1Char('\n') + unit.repeated(--depth) + c;
		} else if (c == QLatin1Char(',')) {
			out += QStringLiteral(",\n") + unit.repeated(depth);
		} else if (c == QLatin1Char(':')) {
			out += QStringLiteral(": ");
		} else {
			out += c;
		}
	}
	return out;
}

QString minifyJson(const QString &text, QString *error)
{
	QJsonParseError parse;
	QJsonDocument::fromJson(text.toUtf8(), &parse);
	if (parse.error != QJsonParseError::NoError) {
		if (error) {
			*error = parse.errorString();
		}
		return text;
	}
	QString out;
	bool inString = false;
	for (int i = 0; i < text.size(); ++i) {
		const QChar c = text.at(i);
		if (inString) {
			out += c;
			if (c == QLatin1Char('\\') && i + 1 < text.size()) {
				out += text.at(++i);
			} else if (c == QLatin1Char('"')) {
				inString = false;
			}
		} else if (c == QLatin1Char('"')) {
			inString = true;
			out += c;
		} else if (!c.isSpace()) {
			out += c;
		}
	}
	return out;
}

// --- Math -------------------------------------------------------------------

namespace {
struct MathParser
{
	QString s;
	int i = 0;
	bool ok = true;

	void skip()
	{
		while (i < s.size() && s.at(i).isSpace()) {
			++i;
		}
	}
	bool eat(QChar c)
	{
		skip();
		if (i < s.size() && s.at(i) == c) {
			++i;
			return true;
		}
		return false;
	}
	double expr()
	{
		double v = term();
		for (;;) {
			if (eat(QLatin1Char('+'))) {
				v += term();
			} else if (eat(QLatin1Char('-'))) {
				v -= term();
			} else {
				return v;
			}
		}
	}
	double term()
	{
		double v = power();
		for (;;) {
			if (eat(QLatin1Char('*')) || eat(QChar(0x00D7))) {
				v *= power();
			} else if (eat(QLatin1Char('/')) || eat(QChar(0x00F7))) {
				const double d = power();
				if (d == 0) {
					ok = false;
					return 0;
				}
				v /= d;
			} else if (eat(QLatin1Char('%'))) {
				v = std::fmod(v, power());
			} else {
				return v;
			}
		}
	}
	double power()
	{
		const double base = unary();
		if (eat(QLatin1Char('^'))) {
			return std::pow(base, power());
		}
		return base;
	}
	double unary()
	{
		if (eat(QLatin1Char('-'))) {
			return -unary();
		}
		if (eat(QLatin1Char('+'))) {
			return unary();
		}
		return atom();
	}
	double atom()
	{
		skip();
		if (eat(QLatin1Char('('))) {
			const double v = expr();
			if (!eat(QLatin1Char(')'))) {
				ok = false;
			}
			return v;
		}
		const int start = i;
		if (i < s.size() && (s.at(i).isDigit() || s.at(i) == QLatin1Char('.'))) {
			while (i < s.size() && (s.at(i).isDigit() || s.at(i) == QLatin1Char('.') || s.at(i) == QLatin1Char('e') || s.at(i) == QLatin1Char('E'))) {
				++i;
			}
			bool good = false;
			const double v = s.mid(start, i - start).toDouble(&good);
			ok = ok && good;
			return v;
		}
		while (i < s.size() && s.at(i).isLetter()) {
			++i;
		}
		const QString name = s.mid(start, i - start).toLower();
		if (name == QLatin1String("pi")) {
			return M_PI;
		}
		if (name == QLatin1String("e")) {
			return M_E;
		}
		if (name.isEmpty() || !eat(QLatin1Char('('))) {
			ok = false;
			return 0;
		}
		QList<double> args { expr() };
		while (eat(QLatin1Char(','))) {
			args << expr();
		}
		if (!eat(QLatin1Char(')'))) {
			ok = false;
		}
		const double a = args.first();
		if (name == QLatin1String("sqrt")) return std::sqrt(a);
		if (name == QLatin1String("abs")) return std::abs(a);
		if (name == QLatin1String("sin")) return std::sin(a);
		if (name == QLatin1String("cos")) return std::cos(a);
		if (name == QLatin1String("tan")) return std::tan(a);
		if (name == QLatin1String("log")) return std::log10(a);
		if (name == QLatin1String("ln")) return std::log(a);
		if (name == QLatin1String("exp")) return std::exp(a);
		if (name == QLatin1String("round")) return std::round(a);
		if (name == QLatin1String("floor")) return std::floor(a);
		if (name == QLatin1String("ceil")) return std::ceil(a);
		if (name == QLatin1String("min")) return *std::min_element(args.begin(), args.end());
		if (name == QLatin1String("max")) return *std::max_element(args.begin(), args.end());
		if (name == QLatin1String("pow") && args.size() == 2) return std::pow(a, args.at(1));
		ok = false;
		return 0;
	}
};
} // namespace

QString evaluateMath(const QString &expression, bool *ok)
{
	MathParser p;
	p.s = QString(expression).replace(QLatin1Char(','), QString()).trimmed();
	if (p.s.endsWith(QLatin1Char('='))) {
		p.s.chop(1);
	}
	const double v = p.expr();
	p.skip();
	*ok = p.ok && p.i == p.s.size() && std::isfinite(v);
	return *ok ? trimNumber(v) : QString();
}

// --- The tools ---------------------------------------------------------------

QStringList menus()
{
	return { QStringLiteral(QT_TRANSLATE_NOOP("MainWindow", "Text Case")), QStringLiteral(QT_TRANSLATE_NOOP("MainWindow", "Encode / Decode")),
		QStringLiteral(QT_TRANSLATE_NOOP("MainWindow", "Hash")), QStringLiteral(QT_TRANSLATE_NOOP("MainWindow", "Insert")),
		QStringLiteral(QT_TRANSLATE_NOOP("MainWindow", "Lines")), QStringLiteral(QT_TRANSLATE_NOOP("MainWindow", "Whitespace & Unicode")),
		QStringLiteral(QT_TRANSLATE_NOOP("MainWindow", "JSON / CSV / XML")), QStringLiteral(QT_TRANSLATE_NOOP("MainWindow", "Numbers & Units")),
		QStringLiteral(QT_TRANSLATE_NOOP("MainWindow", "Markdown")), QStringLiteral(QT_TRANSLATE_NOOP("MainWindow", "Numbered Items")) };
}

const QList<Tool> &all()
{
	static const QList<Tool> tools = [] {
		QList<Tool> t;
		const char *kCase = QT_TRANSLATE_NOOP("MainWindow", "Text Case");
		const char *kEncode = QT_TRANSLATE_NOOP("MainWindow", "Encode / Decode");
		const char *kHash = QT_TRANSLATE_NOOP("MainWindow", "Hash");
		const char *kInsert = QT_TRANSLATE_NOOP("MainWindow", "Insert");
		const char *kLines = QT_TRANSLATE_NOOP("MainWindow", "Lines");
		const char *kSpace = QT_TRANSLATE_NOOP("MainWindow", "Whitespace & Unicode");
		const char *kData = QT_TRANSLATE_NOOP("MainWindow", "JSON / CSV / XML");
		const char *kNum = QT_TRANSLATE_NOOP("MainWindow", "Numbers & Units");
		const char *kMd = QT_TRANSLATE_NOOP("MainWindow", "Markdown");
		using S = Scope;

		// Case
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Transform to Constant Case"), kCase, S::SelectionOrWord,
			[](const QString &s, Context &) { return perIdentifier(s, [](const QString &w) { return joinWords(w, QStringLiteral("_"), 1); }); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Transform to Dot Case"), kCase, S::SelectionOrWord,
			[](const QString &s, Context &) { return perIdentifier(s, [](const QString &w) { return joinWords(w, QStringLiteral("."), 0); }); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Transform to Path Case"), kCase, S::SelectionOrWord,
			[](const QString &s, Context &) { return perIdentifier(s, [](const QString &w) { return joinWords(w, QStringLiteral("/"), 0); }); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Transform to Train Case"), kCase, S::SelectionOrWord,
			[](const QString &s, Context &) { return perIdentifier(s, [](const QString &w) { return joinWords(w, QStringLiteral("-"), 2); }); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Transform to Flat Case"), kCase, S::SelectionOrWord,
			[](const QString &s, Context &) { return perIdentifier(s, [](const QString &w) { return joinWords(w, QString(), 0); }); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Transform to Sentence Case"), kCase, S::SelectionOrLine, [](const QString &s, Context &) {
			QString out = s.toLower();
			bool start = true;
			for (QChar &c : out) {
				if (start && c.isLetter()) {
					c = c.toUpper();
					start = false;
				} else if (c == QLatin1Char('.') || c == QLatin1Char('!') || c == QLatin1Char('?') || c == QLatin1Char('\n')) {
					start = true;
				}
			}
			return out;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Swap Case"), kCase, S::SelectionOrWord, [](const QString &s, Context &) {
			QString out = s;
			for (QChar &c : out) {
				c = c.isUpper() ? c.toLower() : c.toUpper();
			}
			return out;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Capitalize First Letter"), kCase, S::SelectionOrWord,
			[](const QString &s, Context &) { return s.isEmpty() ? s : s.left(1).toUpper() + s.mid(1); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Lowercase First Letter"), kCase, S::SelectionOrWord,
			[](const QString &s, Context &) { return s.isEmpty() ? s : s.left(1).toLower() + s.mid(1); } };

		// Encode / decode
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Base64 Encode"), kEncode, S::SelectionOrLine,
			[](const QString &s, Context &) { return QString::fromLatin1(s.toUtf8().toBase64()); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Base64 Decode"), kEncode, S::SelectionOrLine, [](const QString &s, Context &ctx) {
			const auto r = QByteArray::fromBase64Encoding(s.trimmed().toLatin1(), QByteArray::Base64Encoding | QByteArray::AbortOnBase64DecodingErrors);
			const auto u = r ? r : QByteArray::fromBase64Encoding(s.trimmed().toLatin1(), QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
			if (!u) {
				ctx.message(QCoreApplication::translate("TextTools", "The text is not valid Base64."));
				return s;
			}
			return QString::fromUtf8(*u);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "URL Encode"), kEncode, S::SelectionOrWord,
			[](const QString &s, Context &) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "URL Decode"), kEncode, S::SelectionOrWord,
			[](const QString &s, Context &) { return QUrl::fromPercentEncoding(QString(s).replace(QLatin1Char('+'), QLatin1Char(' ')).toLatin1()); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "HTML Escape"), kEncode, S::SelectionOrLine, [](const QString &s, Context &) {
			return QString(s).toHtmlEscaped().replace(QLatin1Char('\''), QStringLiteral("&#39;"));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "HTML Unescape"), kEncode, S::SelectionOrLine, [](const QString &s, Context &) {
			QString out = s;
			static const QRegularExpression numeric(QStringLiteral("&#(x?)([0-9a-fA-F]+);"));
			QRegularExpressionMatch m;
			while ((m = numeric.match(out)).hasMatch()) {
				const uint code = m.captured(2).toUInt(nullptr, m.captured(1).isEmpty() ? 10 : 16);
				out.replace(m.capturedStart(), m.capturedLength(), QString::fromUcs4(reinterpret_cast<const char32_t *>(&code), 1));
			}
			return out.replace(QStringLiteral("&lt;"), QStringLiteral("<")).replace(QStringLiteral("&gt;"), QStringLiteral(">"))
				.replace(QStringLiteral("&quot;"), QStringLiteral("\"")).replace(QStringLiteral("&apos;"), QStringLiteral("'"))
				.replace(QStringLiteral("&nbsp;"), QString(QChar(0xA0))).replace(QStringLiteral("&amp;"), QStringLiteral("&"));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Escape as JSON String"), kEncode, S::SelectionOrLine, [](const QString &s, Context &) {
			return QString::fromUtf8(QJsonDocument(QJsonArray { s }).toJson(QJsonDocument::Compact)).mid(1).chopped(1);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Unescape JSON String"), kEncode, S::SelectionOrLine, [](const QString &s, Context &ctx) {
			QString body = s.trimmed();
			if (!(body.startsWith(QLatin1Char('"')) && body.endsWith(QLatin1Char('"')) && body.size() >= 2)) {
				body = QLatin1Char('"') + body + QLatin1Char('"');
			}
			const QJsonDocument d = QJsonDocument::fromJson((QLatin1Char('[') + body + QLatin1Char(']')).toUtf8());
			if (!d.isArray()) {
				ctx.message(QCoreApplication::translate("TextTools", "The text is not a valid JSON string."));
				return s;
			}
			return d.array().first().toString();
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Escape Unicode (\\uXXXX)"), kEncode, S::SelectionOrLine, [](const QString &s, Context &) {
			QString out;
			for (const QChar c : s) {
				out += c.unicode() < 0x80 ? QString(c) : QStringLiteral("\\u%1").arg(uint(c.unicode()), 4, 16, QLatin1Char('0'));
			}
			return out;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Unescape Unicode (\\uXXXX)"), kEncode, S::SelectionOrLine, [](const QString &s, Context &) {
			QString out = s;
			static const QRegularExpression esc(QStringLiteral("\\\\[uU]\\{?([0-9a-fA-F]{4,6})\\}?"));
			QRegularExpressionMatch m;
			int from = 0;
			while ((m = esc.match(out, from)).hasMatch()) {
				const uint code = m.captured(1).toUInt(nullptr, 16);
				const QString ch = QString::fromUcs4(reinterpret_cast<const char32_t *>(&code), 1);
				out.replace(m.capturedStart(), m.capturedLength(), ch);
				from = int(m.capturedStart() + ch.size());
			}
			return out;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Hex Encode"), kEncode, S::SelectionOrLine,
			[](const QString &s, Context &) { return QString::fromLatin1(s.toUtf8().toHex(' ')); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Hex Decode"), kEncode, S::SelectionOrLine, [](const QString &s, Context &ctx) {
			QString hex = s;
			hex.remove(QRegularExpression(QStringLiteral("(0x|\\\\x|[\\s,:])")));
			if (hex.size() % 2 || hex.contains(QRegularExpression(QStringLiteral("[^0-9a-fA-F]")))) {
				ctx.message(QCoreApplication::translate("TextTools", "The text is not valid hexadecimal."));
				return s;
			}
			return QString::fromUtf8(QByteArray::fromHex(hex.toLatin1()));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "ROT13"), kEncode, S::SelectionOrLine, [](const QString &s, Context &) {
			QString out = s;
			for (QChar &c : out) {
				const ushort u = c.unicode();
				if (u >= 'a' && u <= 'z') {
					c = QChar('a' + (u - 'a' + 13) % 26);
				} else if (u >= 'A' && u <= 'Z') {
					c = QChar('A' + (u - 'A' + 13) % 26);
				}
			}
			return out;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Escape Regular Expression"), kEncode, S::SelectionOrLine,
			[](const QString &s, Context &) { return QRegularExpression::escape(s); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Decode JWT"), kEncode, S::SelectionOrWord, [](const QString &s, Context &ctx) {
			const QStringList parts = s.trimmed().split(QLatin1Char('.'));
			if (parts.size() < 2) {
				ctx.message(QCoreApplication::translate("TextTools", "The text is not a JSON Web Token."));
				return s;
			}
			QStringList out;
			for (int i = 0; i < 2; ++i) {
				const auto bytes = QByteArray::fromBase64Encoding(parts.at(i).toLatin1(), QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
				const QJsonDocument d = QJsonDocument::fromJson(bytes ? *bytes : QByteArray());
				if (d.isNull()) {
					ctx.message(QCoreApplication::translate("TextTools", "The text is not a JSON Web Token."));
					return s;
				}
				out << QString::fromUtf8(d.toJson(QJsonDocument::Indented)).trimmed();
			}
			return out.join(QLatin1Char('\n'));
		} };

		// Hash (replaces the selection with the digest)
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "MD5 Hash"), kHash, S::Selection, [](const QString &s, Context &) { return hash(s, QCryptographicHash::Md5); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "SHA-1 Hash"), kHash, S::Selection, [](const QString &s, Context &) { return hash(s, QCryptographicHash::Sha1); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "SHA-256 Hash"), kHash, S::Selection, [](const QString &s, Context &) { return hash(s, QCryptographicHash::Sha256); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "SHA-512 Hash"), kHash, S::Selection, [](const QString &s, Context &) { return hash(s, QCryptographicHash::Sha512); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "SHA3-256 Hash"), kHash, S::Selection, [](const QString &s, Context &) { return hash(s, QCryptographicHash::Sha3_256); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "CRC32 Checksum"), kHash, S::Selection,
			[](const QString &s, Context &) { return QStringLiteral("%1").arg(crc32(s.toUtf8()), 8, 16, QLatin1Char('0')); } };

		// Insert
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Insert UUID"), kInsert, S::Insert, [](const QString &, Context &ctx) {
			ctx.keepSelection = false;
			const QString u = QUuid::createUuid().toString(QUuid::WithoutBraces);
			return Settings::boolValue("textTools.uuidUppercase") ? u.toUpper() : u;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Insert Date and Time (ISO 8601)"), kInsert, S::Insert, [](const QString &, Context &ctx) {
			ctx.keepSelection = false;
			return QDateTime::currentDateTime().toOffsetFromUtc(QDateTime::currentDateTime().offsetFromUtc()).toString(Qt::ISODate);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Insert Date"), kInsert, S::Insert, [](const QString &, Context &ctx) {
			ctx.keepSelection = false;
			return QDate::currentDate().toString(Settings::stringValue("textTools.dateFormat"));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Insert Time"), kInsert, S::Insert, [](const QString &, Context &ctx) {
			ctx.keepSelection = false;
			return QTime::currentTime().toString(Settings::stringValue("textTools.timeFormat"));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Insert Unix Timestamp"), kInsert, S::Insert, [](const QString &, Context &ctx) {
			ctx.keepSelection = false;
			return QString::number(QDateTime::currentSecsSinceEpoch());
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Insert Unix Timestamp (Milliseconds)"), kInsert, S::Insert, [](const QString &, Context &ctx) {
			ctx.keepSelection = false;
			return QString::number(QDateTime::currentMSecsSinceEpoch());
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Insert Random Number"), kInsert, S::Insert, [](const QString &, Context &ctx) {
			ctx.keepSelection = false;
			const int lo = Settings::intValue("textTools.randomMin");
			const int hi = qMax(lo, Settings::intValue("textTools.randomMax"));
			return QString::number(QRandomGenerator::global()->bounded(qint64(lo), qint64(hi) + 1));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Insert Random String"), kInsert, S::Insert, [](const QString &, Context &ctx) {
			ctx.keepSelection = false;
			return randomString(qMax(1, Settings::intValue("textTools.randomLength")),
				QStringLiteral("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Insert Strong Password"), kInsert, S::Insert, [](const QString &, Context &ctx) {
			ctx.keepSelection = false;
			return randomString(qMax(8, Settings::intValue("textTools.randomLength")),
				QStringLiteral("abcdefghijkmnopqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789!@#$%^&*-_=+?"));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Insert Lorem Ipsum Sentence"), kInsert, S::Insert, [](const QString &, Context &ctx) {
			ctx.keepSelection = false;
			return loremSentence(8 + QRandomGenerator::global()->bounded(8));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Insert Lorem Ipsum Paragraph"), kInsert, S::Insert, [](const QString &, Context &ctx) {
			ctx.keepSelection = false;
			QStringList sentences;
			for (int i = 0; i < 5; ++i) {
				sentences << loremSentence(8 + QRandomGenerator::global()->bounded(10));
			}
			return QStringLiteral("Lorem ipsum dolor sit amet, ") + sentences.join(QLatin1Char(' ')).mid(0, 1).toLower() + sentences.join(QLatin1Char(' ')).mid(1);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Insert Sequence Numbers"), kInsert, S::Insert, [](const QString &, Context &ctx) {
			ctx.keepSelection = false;
			if (ctx.index == 0 && ctx.count > 1) {
				const QString start = ctx.ask(QCoreApplication::translate("TextTools", "First number (and optional step, like 10 5):"), QStringLiteral("1"));
				if (start.isNull()) {
					ctx.cancelled = true;
					return QString();
				}
				ctx.documentText = start; // remembered for the next cursors
			}
			const QStringList parts = (ctx.count > 1 ? ctx.documentText : QStringLiteral("1")).split(QLatin1Char(' '), Qt::SkipEmptyParts);
			const qlonglong first = parts.value(0, QStringLiteral("1")).toLongLong();
			const qlonglong step = parts.value(1, QStringLiteral("1")).toLongLong();
			return QString::number(first + step * ctx.index);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Insert File Name"), kInsert, S::Insert, [](const QString &, Context &ctx) {
			ctx.keepSelection = false;
			return QFileInfo(ctx.filePath).fileName();
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Insert File Path"), kInsert, S::Insert, [](const QString &, Context &ctx) {
			ctx.keepSelection = false;
			return QDir::toNativeSeparators(ctx.filePath);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Unix Timestamp to Date"), kInsert, S::SelectionOrWord, [](const QString &s, Context &ctx) {
			bool ok = false;
			const qlonglong v = s.trimmed().toLongLong(&ok);
			if (!ok) {
				ctx.message(QCoreApplication::translate("TextTools", "Select a Unix timestamp first."));
				return s;
			}
			const QDateTime dt = v > 100000000000LL ? QDateTime::fromMSecsSinceEpoch(v) : QDateTime::fromSecsSinceEpoch(v);
			return dt.toString(Qt::ISODate);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Date to Unix Timestamp"), kInsert, S::Selection, [](const QString &s, Context &ctx) {
			QDateTime dt = QDateTime::fromString(s.trimmed(), Qt::ISODate);
			if (!dt.isValid()) {
				dt = QDateTime::fromString(s.trimmed(), Qt::RFC2822Date);
			}
			if (!dt.isValid()) {
				ctx.message(QCoreApplication::translate("TextTools", "Select a date like 2026-10-02T12:30:00 first."));
				return s;
			}
			return QString::number(dt.toSecsSinceEpoch());
		} };

		// Lines
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Sort Lines (Ignore Case)"), kLines, S::Lines, [](const QString &s, Context &) {
			QStringList l = splitLines(s);
			std::stable_sort(l.begin(), l.end(), [](const QString &a, const QString &b) { return a.compare(b, Qt::CaseInsensitive) < 0; });
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Sort Lines Naturally (Numbers in Order)"), kLines, S::Lines, [](const QString &s, Context &) {
			QStringList l = splitLines(s);
			QCollator collator;
			collator.setNumericMode(true);
			collator.setCaseSensitivity(Qt::CaseInsensitive);
			std::stable_sort(l.begin(), l.end(), [&](const QString &a, const QString &b) { return collator.compare(a, b) < 0; });
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Sort Lines by Length"), kLines, S::Lines, [](const QString &s, Context &) {
			QStringList l = splitLines(s);
			std::stable_sort(l.begin(), l.end(), [](const QString &a, const QString &b) { return displayWidth(a) < displayWidth(b); });
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Shuffle Lines"), kLines, S::Lines, [](const QString &s, Context &) {
			QStringList l = splitLines(s);
			std::shuffle(l.begin(), l.end(), *QRandomGenerator::global());
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Remove Empty Lines"), kLines, S::Lines, [](const QString &s, Context &) {
			QStringList l = splitLines(s);
			l.removeIf([](const QString &x) { return x.trimmed().isEmpty(); });
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Collapse Blank Lines"), kLines, S::Lines, [](const QString &s, Context &) {
			QStringList out;
			for (const QString &l : splitLines(s)) {
				if (l.trimmed().isEmpty() && !out.isEmpty() && out.last().trimmed().isEmpty()) {
					continue;
				}
				out << l;
			}
			return out.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Number Lines"), kLines, S::Lines, [](const QString &s, Context &) {
			QStringList l = splitLines(s);
			const int width = int(QString::number(l.size()).size());
			for (int i = 0; i < l.size(); ++i) {
				l[i] = QStringLiteral("%1. ").arg(i + 1, width) + l[i];
			}
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Add Prefix to Lines…"), kLines, S::Lines, [](const QString &s, Context &ctx) {
			const QString p = ctx.ask(QCoreApplication::translate("TextTools", "Text to add at the start of each line:"), QString());
			if (p.isNull()) {
				ctx.cancelled = true;
				return s;
			}
			QStringList l = splitLines(s);
			for (QString &x : l) {
				x = p + x;
			}
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Add Suffix to Lines…"), kLines, S::Lines, [](const QString &s, Context &ctx) {
			const QString p = ctx.ask(QCoreApplication::translate("TextTools", "Text to add at the end of each line:"), QString());
			if (p.isNull()) {
				ctx.cancelled = true;
				return s;
			}
			QStringList l = splitLines(s);
			for (QString &x : l) {
				x += p;
			}
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Wrap Lines in Quotes"), kLines, S::Lines, [](const QString &s, Context &) {
			QStringList l = splitLines(s);
			for (QString &x : l) {
				if (!x.trimmed().isEmpty()) {
					int i = 0;
					while (i < x.size() && x.at(i).isSpace()) {
						++i;
					}
					x = x.left(i) + QLatin1Char('"') + x.mid(i).replace(QLatin1Char('"'), QStringLiteral("\\\"")) + QLatin1Char('"');
				}
			}
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Join Lines With…"), kLines, S::Lines, [](const QString &s, Context &ctx) {
			const QString sep = ctx.ask(QCoreApplication::translate("TextTools", "Separator:"), QStringLiteral(", "));
			if (sep.isNull()) {
				ctx.cancelled = true;
				return s;
			}
			QStringList l = splitLines(s);
			for (QString &x : l) {
				x = x.trimmed();
			}
			l.removeIf([](const QString &x) { return x.isEmpty(); });
			return l.join(sep);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Split Line At…"), kLines, S::SelectionOrLine, [](const QString &s, Context &ctx) {
			const QString sep = ctx.ask(QCoreApplication::translate("TextTools", "Split at:"), QStringLiteral(","));
			if (sep.isNull() || sep.isEmpty()) {
				ctx.cancelled = true;
				return s;
			}
			int i = 0;
			while (i < s.size() && s.at(i).isSpace()) {
				++i;
			}
			const QString indent = s.left(i);
			QStringList parts = s.mid(i).split(sep);
			for (QString &p : parts) {
				p = indent + p.trimmed();
			}
			return parts.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Delete Lines Containing…"), kLines, S::Lines, [](const QString &s, Context &ctx) {
			const QString needle = ctx.ask(QCoreApplication::translate("TextTools", "Delete the lines that contain:"), QString());
			if (needle.isNull() || needle.isEmpty()) {
				ctx.cancelled = true;
				return s;
			}
			QStringList l = splitLines(s);
			l.removeIf([&](const QString &x) { return x.contains(needle); });
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Keep Lines Containing…"), kLines, S::Lines, [](const QString &s, Context &ctx) {
			const QString needle = ctx.ask(QCoreApplication::translate("TextTools", "Keep only the lines that contain:"), QString());
			if (needle.isNull() || needle.isEmpty()) {
				ctx.cancelled = true;
				return s;
			}
			QStringList l = splitLines(s);
			l.removeIf([&](const QString &x) { return !x.contains(needle); });
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Delete Debug Statements"), kLines, S::Lines, [](const QString &s, Context &ctx) {
			const QRegularExpression re(debugStatementPattern(ctx.languageId));
			QStringList l = splitLines(s);
			const qsizetype before = l.size();
			l.removeIf([&](const QString &x) { return re.match(x).hasMatch(); });
			ctx.message(QCoreApplication::translate("TextTools", "Deleted %n line(s).", nullptr, int(before - l.size())));
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Count Duplicate Lines"), kLines, S::Lines, [](const QString &s, Context &) {
			QStringList order;
			QHash<QString, int> counts;
			for (const QString &l : splitLines(s)) {
				if (!counts.contains(l)) {
					order << l;
				}
				counts[l] += 1;
			}
			std::stable_sort(order.begin(), order.end(), [&](const QString &a, const QString &b) { return counts.value(a) > counts.value(b); });
			QStringList out;
			for (const QString &l : order) {
				out << QStringLiteral("%1\t%2").arg(counts.value(l)).arg(l);
			}
			return out.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Align by Equals Sign"), kLines, S::Lines, [](const QString &s, Context &) { return alignOn(s, QStringLiteral("=")); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Align Trailing Comments"), kLines, S::Lines, [](const QString &s, Context &ctx) {
			return alignTrailingComments(s, ctx.languageId);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Align by…"), kLines, S::Lines, [](const QString &s, Context &ctx) {
			const QString sep = ctx.ask(QCoreApplication::translate("TextTools", "Align the lines at:"), QStringLiteral(":"));
			if (sep.isNull() || sep.isEmpty()) {
				ctx.cancelled = true;
				return s;
			}
			return alignOn(s, sep);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Reverse Characters"), kLines, S::SelectionOrLine, [](const QString &s, Context &) {
			QString out;
			for (auto it = s.crbegin(); it != s.crend(); ++it) {
				out += *it;
			}
			return out;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Reverse Words"), kLines, S::SelectionOrLine, [](const QString &s, Context &) {
			QStringList w = s.split(QLatin1Char(' '), Qt::SkipEmptyParts);
			std::reverse(w.begin(), w.end());
			return w.join(QLatin1Char(' '));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Sort Words"), kLines, S::SelectionOrLine, [](const QString &s, Context &) {
			QStringList w = s.split(QRegularExpression(QStringLiteral("[\\s,]+")), Qt::SkipEmptyParts);
			QCollator collator;
			collator.setNumericMode(true);
			std::sort(w.begin(), w.end(), [&](const QString &a, const QString &b) { return collator.compare(a, b) < 0; });
			return w.join(s.contains(QLatin1Char(',')) ? QStringLiteral(", ") : QStringLiteral(" "));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Wrap Paragraphs at Ruler"), kLines, S::Lines,
			[](const QString &s, Context &ctx) { return wrapParagraphs(s, qMax(20, ctx.wrapColumn)); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Unwrap Paragraphs"), kLines, S::Lines, [](const QString &s, Context &) {
			return wrapParagraphs(s, 1000000);
		} };

		// Whitespace & Unicode
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Trim Leading Whitespace"), kSpace, S::Lines, [](const QString &s, Context &) {
			QStringList l = splitLines(s);
			for (QString &x : l) {
				int i = 0;
				while (i < x.size() && x.at(i).isSpace()) {
					++i;
				}
				x = x.mid(i);
			}
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Trim Whitespace on Both Sides"), kSpace, S::Lines, [](const QString &s, Context &) {
			QStringList l = splitLines(s);
			for (QString &x : l) {
				x = x.trimmed();
			}
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Collapse Spaces"), kSpace, S::SelectionOrLine, [](const QString &s, Context &) {
			QStringList l = splitLines(s);
			for (QString &x : l) {
				int i = 0;
				while (i < x.size() && x.at(i).isSpace()) {
					++i;
				}
				x = x.left(i) + x.mid(i).simplified();
			}
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Normalize Unicode (NFC)"), kSpace, S::SelectionOrDocument,
			[](const QString &s, Context &) { return s.normalized(QString::NormalizationForm_C); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Remove Accents"), kSpace, S::SelectionOrLine, [](const QString &s, Context &) {
			QString out;
			for (const QChar c : s.normalized(QString::NormalizationForm_D)) {
				if (c.category() != QChar::Mark_NonSpacing) {
					out += c;
				}
			}
			return out.normalized(QString::NormalizationForm_C);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Full-Width to Half-Width"), kSpace, S::SelectionOrLine, [](const QString &s, Context &) { return fullToHalf(s); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Half-Width to Full-Width"), kSpace, S::Selection, [](const QString &s, Context &) { return halfToFull(s); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Straighten Quotes"), kSpace, S::SelectionOrDocument, [](const QString &s, Context &) {
			QString out = s;
			out.replace(QChar(0x2018), QLatin1Char('\'')).replace(QChar(0x2019), QLatin1Char('\'')).replace(QChar(0x201C), QLatin1Char('"'))
				.replace(QChar(0x201D), QLatin1Char('"')).replace(QChar(0x2013), QLatin1Char('-')).replace(QChar(0x2014), QStringLiteral("--"))
				.replace(QChar(0x2026), QStringLiteral("...")).replace(QChar(0x00A0), QLatin1Char(' '));
			return out;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Remove Invisible Characters"), kSpace, S::SelectionOrDocument, [](const QString &s, Context &ctx) {
			QString out;
			int removed = 0;
			for (const QChar c : s) {
				const ushort u = c.unicode();
				if (u == 0x200B || u == 0x200C || u == 0x200D || u == 0xFEFF || u == 0x2060 || u == 0x00AD || (c.category() == QChar::Other_Control && u != '\n' && u != '\t')) {
					++removed;
					continue;
				}
				out += c;
			}
			ctx.message(QCoreApplication::translate("TextTools", "Removed %n invisible character(s).", nullptr, removed));
			return out;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Show Character Codes"), kSpace, S::SelectionOrWord, [](const QString &s, Context &ctx) {
			QStringList codes;
			for (const char32_t u : s.left(40).toUcs4()) {
				codes << QStringLiteral("U+%1").arg(quint32(u), 4, 16, QLatin1Char('0')).toUpper();
			}
			ctx.message(codes.join(QLatin1Char(' ')));
			return s;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Selection Statistics"), kSpace, S::SelectionOrDocument, [](const QString &s, Context &ctx) {
			const qsizetype lines = s.count(QLatin1Char('\n')) + 1;
			const qsizetype wordCount = s.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts).size();
			const qsizetype bytes = s.toUtf8().size();
			ctx.message(QCoreApplication::translate("TextTools", "%1 lines, %2 words, %3 characters, %4 bytes (UTF-8)").arg(lines).arg(wordCount).arg(s.size()).arg(bytes));
			return s;
		} };

		// JSON / CSV / XML
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Format JSON"), kData, S::SelectionOrDocument, [](const QString &s, Context &ctx) {
			QString error;
			const QString out = formatJson(s, ctx.insertSpaces ? ctx.tabSize : -1, &error);
			if (!error.isEmpty()) {
				ctx.message(QCoreApplication::translate("TextTools", "Invalid JSON: %1").arg(error));
			}
			return out;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Minify JSON"), kData, S::SelectionOrDocument, [](const QString &s, Context &ctx) {
			QString error;
			const QString out = minifyJson(s, &error);
			if (!error.isEmpty()) {
				ctx.message(QCoreApplication::translate("TextTools", "Invalid JSON: %1").arg(error));
			}
			return out;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Sort JSON Keys"), kData, S::SelectionOrDocument, [](const QString &s, Context &ctx) {
			QJsonParseError e;
			const QJsonDocument d = QJsonDocument::fromJson(s.toUtf8(), &e);
			if (d.isNull()) {
				ctx.message(QCoreApplication::translate("TextTools", "Invalid JSON: %1").arg(e.errorString()));
				return s;
			}
			QString error;
			return formatJson(QString::fromUtf8(d.toJson(QJsonDocument::Compact)), ctx.insertSpaces ? ctx.tabSize : -1, &error);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "JSON to YAML"), kData, S::SelectionOrDocument, [](const QString &s, Context &ctx) {
			QJsonParseError e;
			const QJsonDocument d = QJsonDocument::fromJson(s.toUtf8(), &e);
			if (d.isNull()) {
				ctx.message(QCoreApplication::translate("TextTools", "Invalid JSON: %1").arg(e.errorString()));
				return s;
			}
			QStringList out;
			toYaml(d.isObject() ? QJsonValue(d.object()) : QJsonValue(d.array()), 0, &out, QString());
			return out.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "CSV to Markdown Table"), kData, S::SelectionOrDocument, [](const QString &s, Context &) {
			const QChar sep = s.count(QLatin1Char('\t')) > s.count(QLatin1Char(',')) ? QLatin1Char('\t') : s.count(QLatin1Char(';')) > s.count(QLatin1Char(',')) ? QLatin1Char(';') : QLatin1Char(',');
			return markdownTable(parseCsv(s, sep));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "CSV to JSON"), kData, S::SelectionOrDocument, [](const QString &s, Context &ctx) {
			const QChar sep = s.count(QLatin1Char('\t')) > s.count(QLatin1Char(',')) ? QLatin1Char('\t') : s.count(QLatin1Char(';')) > s.count(QLatin1Char(',')) ? QLatin1Char(';') : QLatin1Char(',');
			const QList<QStringList> rows = parseCsv(s, sep);
			if (rows.size() < 2) {
				ctx.message(QCoreApplication::translate("TextTools", "The CSV needs a header row and at least one data row."));
				return s;
			}
			QJsonArray array;
			for (int r = 1; r < rows.size(); ++r) {
				QJsonObject o;
				for (int c = 0; c < rows.first().size(); ++c) {
					const QString v = rows[r].value(c);
					bool isNumber = false;
					const double n = v.toDouble(&isNumber);
					o.insert(rows.first().at(c), isNumber ? QJsonValue(n) : QJsonValue(v));
				}
				array << o;
			}
			return QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Indented)).trimmed();
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "JSON to CSV"), kData, S::SelectionOrDocument, [](const QString &s, Context &ctx) {
			const QJsonDocument d = QJsonDocument::fromJson(s.toUtf8());
			if (!d.isArray()) {
				ctx.message(QCoreApplication::translate("TextTools", "Select a JSON array of objects first."));
				return s;
			}
			QStringList keys;
			for (const QJsonValue &v : d.array()) {
				for (const QString &k : v.toObject().keys()) {
					if (!keys.contains(k)) {
						keys << k;
					}
				}
			}
			QStringList out;
			QStringList header;
			for (const QString &k : keys) {
				header << csvField(k, QLatin1Char(','));
			}
			out << header.join(QLatin1Char(','));
			for (const QJsonValue &v : d.array()) {
				QStringList row;
				for (const QString &k : keys) {
					const QJsonValue cell = v.toObject().value(k);
					row << csvField(cell.isString() ? cell.toString() : cell.isUndefined() || cell.isNull() ? QString()
							: QString::fromUtf8(QJsonDocument(QJsonArray { cell }).toJson(QJsonDocument::Compact)).mid(1).chopped(1), QLatin1Char(','));
				}
				out << row.join(QLatin1Char(','));
			}
			return out.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "TSV to CSV"), kData, S::SelectionOrDocument, [](const QString &s, Context &) {
			QStringList out;
			for (const QStringList &row : parseCsv(s, QLatin1Char('\t'))) {
				QStringList cells;
				for (const QString &c : row) {
					cells << csvField(c, QLatin1Char(','));
				}
				out << cells.join(QLatin1Char(','));
			}
			return out.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "CSV to TSV"), kData, S::SelectionOrDocument, [](const QString &s, Context &) {
			QStringList out;
			for (const QStringList &row : parseCsv(s, QLatin1Char(','))) {
				out << row.join(QLatin1Char('\t'));
			}
			return out.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Format XML"), kData, S::SelectionOrDocument, [](const QString &s, Context &ctx) { return formatXml(s, ctx, true); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Minify XML"), kData, S::SelectionOrDocument, [](const QString &s, Context &ctx) { return formatXml(s, ctx, false); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Format CSS"), kData, S::SelectionOrDocument, [](const QString &s, Context &ctx) { return formatCss(s, ctx); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Minify CSS"), kData, S::SelectionOrDocument, [](const QString &s, Context &) { return minifyCss(s); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Uppercase SQL Keywords"), kData, S::SelectionOrDocument, [](const QString &s, Context &) {
			static const QRegularExpression keyword(QStringLiteral(
				"\\b(select|from|where|and|or|not|insert|into|values|update|set|delete|create|table|drop|alter|add|join|left|right|inner|outer|full|on|"
				"group|by|order|having|limit|offset|as|distinct|union|all|in|is|null|like|between|exists|case|when|then|else|end|primary|key|foreign|"
				"references|index|view|default|asc|desc|count|sum|avg|min|max|with|returning|begin|commit|rollback)\\b"),
				QRegularExpression::CaseInsensitiveOption);
			QString out;
			int pos = 0;
			bool inString = false;
			QChar quote;
			QString chunk;
			for (int i = 0; i <= s.size(); ++i) {
				const QChar c = i < s.size() ? s.at(i) : QChar();
				if (!inString && (c == QLatin1Char('\'') || c == QLatin1Char('"') || i == s.size())) {
					chunk = s.mid(pos, i - pos);
					QString upper;
					int last = 0;
					auto it = keyword.globalMatch(chunk);
					while (it.hasNext()) {
						const QRegularExpressionMatch m = it.next();
						upper += chunk.mid(last, m.capturedStart() - last) + m.captured().toUpper();
						last = int(m.capturedEnd());
					}
					out += upper + chunk.mid(last);
					pos = i;
					if (i < s.size()) {
						inString = true;
						quote = c;
					}
				} else if (inString && c == quote) {
					inString = false;
					out += s.mid(pos, i - pos + 1);
					pos = i + 1;
				}
			}
			return out;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Query String to JSON"), kData, S::SelectionOrLine, [](const QString &s, Context &) {
			QString q = s.trimmed();
			if (q.contains(QLatin1Char('?'))) {
				q = q.section(QLatin1Char('?'), 1);
			}
			QJsonObject o;
			for (const QString &pair : q.split(QLatin1Char('&'), Qt::SkipEmptyParts)) {
				const QString key = QUrl::fromPercentEncoding(pair.section(QLatin1Char('='), 0, 0).toUtf8());
				const QString value = QUrl::fromPercentEncoding(QString(pair.section(QLatin1Char('='), 1)).replace(QLatin1Char('+'), QLatin1Char(' ')).toUtf8());
				o.insert(key, value);
			}
			return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Indented)).trimmed();
		} };

		// Numbers & units
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Evaluate Math Expression"), kNum, S::SelectionOrLine, [](const QString &s, Context &ctx) {
			bool ok = false;
			const QString r = evaluateMath(s, &ok);
			if (!ok) {
				ctx.message(QCoreApplication::translate("TextTools", "Could not calculate \"%1\".").arg(s.left(60)));
				return s;
			}
			return s.trimmed().endsWith(QLatin1Char('=')) ? s.trimmed() + QLatin1Char(' ') + r : r;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Sum and Average of Numbers"), kNum, S::SelectionOrDocument, [](const QString &s, Context &ctx) {
			const QStringList nums = numbersIn(s);
			double sum = 0;
			double lo = 0;
			double hi = 0;
			for (int i = 0; i < nums.size(); ++i) {
				const double v = nums.at(i).toDouble();
				sum += v;
				lo = i == 0 ? v : qMin(lo, v);
				hi = i == 0 ? v : qMax(hi, v);
			}
			ctx.message(nums.isEmpty() ? QCoreApplication::translate("TextTools", "No numbers in the selection.")
									   : QCoreApplication::translate("TextTools", "%1 numbers: sum %2, average %3, min %4, max %5").arg(nums.size()).arg(trimNumber(sum), trimNumber(sum / nums.size()), trimNumber(lo), trimNumber(hi)));
			return s;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Decimal to Hexadecimal"), kNum, S::SelectionOrWord,
			[](const QString &s, Context &ctx) { return convertBase(s, ctx, 10, 16, QStringLiteral("0x")); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Hexadecimal to Decimal"), kNum, S::SelectionOrWord,
			[](const QString &s, Context &ctx) { return convertBase(s, ctx, 16, 10, QString()); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Decimal to Binary"), kNum, S::SelectionOrWord,
			[](const QString &s, Context &ctx) { return convertBase(s, ctx, 10, 2, QStringLiteral("0b")); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Binary to Decimal"), kNum, S::SelectionOrWord,
			[](const QString &s, Context &ctx) { return convertBase(s, ctx, 2, 10, QString()); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Decimal to Octal"), kNum, S::SelectionOrWord,
			[](const QString &s, Context &ctx) { return convertBase(s, ctx, 10, 8, QStringLiteral("0o")); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Octal to Decimal"), kNum, S::SelectionOrWord,
			[](const QString &s, Context &ctx) { return convertBase(s, ctx, 8, 10, QString()); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Pixels to rem"), kNum, S::SelectionOrLine, [](const QString &s, Context &) {
			const double base = qMax(1.0, Settings::doubleValue("textTools.remBase"));
			QString out = s;
			static const QRegularExpression px(QStringLiteral("(-?\\d+(?:\\.\\d+)?)px\\b"));
			QRegularExpressionMatch m;
			int from = 0;
			while ((m = px.match(out, from)).hasMatch()) {
				const QString r = trimNumber(m.captured(1).toDouble() / base) + QStringLiteral("rem");
				out.replace(m.capturedStart(), m.capturedLength(), r);
				from = int(m.capturedStart() + r.size());
			}
			return out;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "rem to Pixels"), kNum, S::SelectionOrLine, [](const QString &s, Context &) {
			const double base = qMax(1.0, Settings::doubleValue("textTools.remBase"));
			QString out = s;
			static const QRegularExpression rem(QStringLiteral("(-?\\d+(?:\\.\\d+)?)r?em\\b"));
			QRegularExpressionMatch m;
			int from = 0;
			while ((m = rem.match(out, from)).hasMatch()) {
				const QString r = trimNumber(m.captured(1).toDouble() * base) + QStringLiteral("px");
				out.replace(m.capturedStart(), m.capturedLength(), r);
				from = int(m.capturedStart() + r.size());
			}
			return out;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Hex Color to RGB"), kNum, S::SelectionOrWord, [](const QString &s, Context &ctx) {
			QString h = s.trimmed();
			if (h.startsWith(QLatin1Char('#'))) {
				h = h.mid(1);
			}
			if (h.size() == 3 || h.size() == 4) {
				QString full;
				for (const QChar c : h) {
					full += QString(2, c);
				}
				h = full;
			}
			bool ok = false;
			const uint v = h.toUInt(&ok, 16);
			if (!ok || (h.size() != 6 && h.size() != 8)) {
				ctx.message(QCoreApplication::translate("TextTools", "Select a color like #1e90ff first."));
				return s;
			}
			if (h.size() == 8) {
				return QStringLiteral("rgba(%1, %2, %3, %4)").arg((v >> 24) & 0xFF).arg((v >> 16) & 0xFF).arg((v >> 8) & 0xFF).arg(trimNumber((v & 0xFF) / 255.0));
			}
			return QStringLiteral("rgb(%1, %2, %3)").arg((v >> 16) & 0xFF).arg((v >> 8) & 0xFF).arg(v & 0xFF);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "RGB to Hex Color"), kNum, S::SelectionOrLine, [](const QString &s, Context &ctx) {
			static const QRegularExpression rgb(QStringLiteral("rgba?\\(\\s*(\\d+)\\s*,\\s*(\\d+)\\s*,\\s*(\\d+)\\s*(?:,\\s*([\\d.]+)\\s*)?\\)"));
			QString out = s;
			QRegularExpressionMatch m;
			int from = 0;
			bool any = false;
			while ((m = rgb.match(out, from)).hasMatch()) {
				QString hex = QStringLiteral("#%1%2%3").arg(m.captured(1).toInt(), 2, 16, QLatin1Char('0')).arg(m.captured(2).toInt(), 2, 16, QLatin1Char('0')).arg(m.captured(3).toInt(), 2, 16, QLatin1Char('0'));
				if (!m.captured(4).isEmpty()) {
					hex += QStringLiteral("%1").arg(qRound(m.captured(4).toDouble() * 255), 2, 16, QLatin1Char('0'));
				}
				out.replace(m.capturedStart(), m.capturedLength(), hex);
				from = int(m.capturedStart() + hex.size());
				any = true;
			}
			if (!any) {
				ctx.message(QCoreApplication::translate("TextTools", "Select a color like rgb(30, 144, 255) first."));
			}
			return out;
		} };

		// Markdown
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Toggle Bold"), kMd, S::SelectionOrWord, [](const QString &s, Context &) { return toggleWrap(s, QStringLiteral("**")); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Toggle Italic"), kMd, S::SelectionOrWord, [](const QString &s, Context &) { return toggleWrap(s, QStringLiteral("*")); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Toggle Strikethrough"), kMd, S::SelectionOrWord, [](const QString &s, Context &) { return toggleWrap(s, QStringLiteral("~~")); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Toggle Inline Code"), kMd, S::SelectionOrWord, [](const QString &s, Context &) { return toggleWrap(s, QStringLiteral("`")); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Insert Link"), kMd, S::Insert, [](const QString &s, Context &ctx) {
			const QString url = ctx.ask(QCoreApplication::translate("TextTools", "Link address:"), QStringLiteral("https://"));
			if (url.isNull()) {
				ctx.cancelled = true;
				return s;
			}
			ctx.keepSelection = false;
			return QStringLiteral("[%1](%2)").arg(s.isEmpty() ? url : s, url);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Insert Image"), kMd, S::Insert, [](const QString &s, Context &ctx) {
			const QString url = ctx.ask(QCoreApplication::translate("TextTools", "Image path or address:"), QString());
			if (url.isNull()) {
				ctx.cancelled = true;
				return s;
			}
			ctx.keepSelection = false;
			return QStringLiteral("![%1](%2)").arg(s, url);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Increase Heading Level"), kMd, S::Lines, [](const QString &s, Context &) {
			QStringList l = splitLines(s);
			for (QString &x : l) {
				if (x.trimmed().isEmpty()) {
					continue;
				}
				x = x.startsWith(QLatin1Char('#')) ? (x.startsWith(QLatin1String("######")) ? x : QLatin1Char('#') + x) : QStringLiteral("# ") + x;
			}
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Decrease Heading Level"), kMd, S::Lines, [](const QString &s, Context &) {
			QStringList l = splitLines(s);
			for (QString &x : l) {
				if (x.startsWith(QLatin1String("# "))) {
					x = x.mid(2);
				} else if (x.startsWith(QLatin1Char('#'))) {
					x = x.mid(1);
				}
			}
			return l.join(QLatin1Char('\n'));
		} };
		const auto listToggle = [](const QString &s, const std::function<QString(int)> &marker, const QRegularExpression &existing) {
			QStringList l = splitLines(s);
			bool all = true;
			for (const QString &x : l) {
				all = all && (x.trimmed().isEmpty() || existing.match(x).hasMatch());
			}
			int n = 0;
			for (QString &x : l) {
				if (x.trimmed().isEmpty()) {
					continue;
				}
				const QRegularExpressionMatch m = existing.match(x);
				if (all) {
					x = m.captured(1) + x.mid(m.capturedEnd());
				} else {
					static const QRegularExpression anyMarker(QStringLiteral("^(\\s*)(?:[-*+]\\s+\\[[ xX]\\]\\s+|[-*+]\\s+|\\d+[.)]\\s+)?"));
					const QRegularExpressionMatch a = anyMarker.match(x);
					x = a.captured(1) + marker(++n) + x.mid(a.capturedEnd());
				}
			}
			return l.join(QLatin1Char('\n'));
		};
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Toggle Bullet List"), kMd, S::Lines, [listToggle](const QString &s, Context &) {
			static const QRegularExpression re(QStringLiteral("^(\\s*)[-*+]\\s+(?!\\[[ xX]\\])"));
			return listToggle(s, [](int) { return QStringLiteral("- "); }, re);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Toggle Numbered List"), kMd, S::Lines, [listToggle](const QString &s, Context &) {
			static const QRegularExpression re(QStringLiteral("^(\\s*)\\d+[.)]\\s+"));
			return listToggle(s, [](int n) { return QStringLiteral("%1. ").arg(n); }, re);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Toggle Task List"), kMd, S::Lines, [listToggle](const QString &s, Context &) {
			static const QRegularExpression re(QStringLiteral("^(\\s*)[-*+]\\s+\\[[ xX]\\]\\s+"));
			return listToggle(s, [](int) { return QStringLiteral("- [ ] "); }, re);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Toggle Task Done"), kMd, S::Lines, [](const QString &s, Context &) {
			QStringList l = splitLines(s);
			static const QRegularExpression box(QStringLiteral("^(\\s*[-*+]\\s+\\[)([ xX])(\\])"));
			for (QString &x : l) {
				const QRegularExpressionMatch m = box.match(x);
				if (m.hasMatch()) {
					x.replace(m.capturedStart(2), 1, m.captured(2) == QLatin1String(" ") ? QStringLiteral("x") : QStringLiteral(" "));
				}
			}
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Insert Table…"), kMd, S::Insert, [](const QString &, Context &ctx) {
			const QString size = ctx.ask(QCoreApplication::translate("TextTools", "Columns and rows (for example 3x2):"), QStringLiteral("3x2"));
			if (size.isNull()) {
				ctx.cancelled = true;
				return QString();
			}
			ctx.keepSelection = false;
			const int columns = qBound(1, size.section(QLatin1Char('x'), 0, 0).trimmed().toInt(), 20);
			const int rows = qBound(1, size.section(QLatin1Char('x'), 1, 1).trimmed().toInt(), 100);
			QList<QStringList> table;
			QStringList header;
			for (int c = 0; c < columns; ++c) {
				header << QCoreApplication::translate("TextTools", "Column %1").arg(c + 1);
			}
			table << header;
			for (int r = 0; r < rows; ++r) {
				table << QStringList(columns, QString());
			}
			return markdownTable(table);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Format Table"), kMd, S::Selection, [](const QString &s, Context &ctx) { return formatMarkdownTable(s, ctx); } };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Insert Table of Contents"), kMd, S::Insert, [](const QString &, Context &ctx) {
			ctx.keepSelection = false;
			const QString toc = markdownToc(ctx.documentText);
			if (toc.isEmpty()) {
				ctx.message(QCoreApplication::translate("TextTools", "The document has no ## headings yet."));
			}
			return toc;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Toggle Quote"), kMd, S::Lines, [](const QString &s, Context &) {
			QStringList l = splitLines(s);
			bool all = true;
			for (const QString &x : l) {
				all = all && (x.trimmed().isEmpty() || x.startsWith(QLatin1Char('>')));
			}
			for (QString &x : l) {
				if (all) {
					x = x.startsWith(QLatin1String("> ")) ? x.mid(2) : x.mid(1);
				} else if (!x.trimmed().isEmpty()) {
					x = QStringLiteral("> ") + x;
				}
			}
			return l.join(QLatin1Char('\n'));
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Markdown: Wrap in Code Block"), kMd, S::Lines, [](const QString &s, Context &ctx) {
			const QString language = ctx.ask(QCoreApplication::translate("TextTools", "Language of the code (optional):"), QString());
			if (language.isNull()) {
				ctx.cancelled = true;
				return s;
			}
			return QStringLiteral("```") + language.trimmed() + QLatin1Char('\n') + s + QStringLiteral("\n```");
		} };

		// Comment helpers
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Insert Comment Banner"), kInsert, S::Insert, [](const QString &s, Context &ctx) {
			const QString title = ctx.ask(QCoreApplication::translate("TextTools", "Banner text:"), s);
			if (title.isNull()) {
				ctx.cancelled = true;
				return s;
			}
			ctx.keepSelection = false;
			const QString c = commentPrefix(ctx.languageId);
			const QString rule = c + QLatin1Char(' ') + QString(qMax(10, ctx.wrapColumn - 4), QLatin1Char('-'));
			return rule + QLatin1Char('\n') + c + QLatin1Char(' ') + title + QLatin1Char('\n') + rule;
		} };
		// Numbered items (1. 2. 3., a) b), (i), 가., ①, 1번): renumber after a delete, check, restyle, reverse.
		const char *kNumbered = QT_TRANSLATE_NOOP("MainWindow", "Numbered Items");
		const auto numbered = [](const ListNumbering::Result &r, Context &ctx, const QString &text) {
			if (r.changed == 0) {
				ctx.message(QCoreApplication::translate("TextTools", "The numbers are already in order."));
				return text;
			}
			return r.lines.join(QLatin1Char('\n'));
		};
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Numbered Items: Renumber from 1"), kNumbered, S::Lines, [numbered](const QString &s, Context &ctx) {
			return numbered(ListNumbering::renumber(splitLines(s), ListNumbering::modeFor(ctx.languageId), true), ctx, s);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Numbered Items: Renumber Keeping the First Number"), kNumbered, S::Lines, [numbered](const QString &s, Context &ctx) {
			return numbered(ListNumbering::renumber(splitLines(s), ListNumbering::modeFor(ctx.languageId), false), ctx, s);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Numbered Items: Check Numbering"), kNumbered, S::Lines, [](const QString &s, Context &ctx) {
			const QList<ListNumbering::Problem> problems = ListNumbering::check(splitLines(s), ListNumbering::modeFor(ctx.languageId));
			if (problems.isEmpty()) {
				ctx.message(QCoreApplication::translate("TextTools", "Every numbered list counts 1, 2, 3 without gaps."));
				return s;
			}
			QStringList lines;
			for (const ListNumbering::Problem &p : problems.mid(0, 12)) {
				lines << (p.start ? QCoreApplication::translate("TextTools", "Line %1: the list starts at %2").arg(p.line + 1).arg(p.found)
								  : QCoreApplication::translate("TextTools", "Line %1: %2 where %3 belongs").arg(p.line + 1).arg(p.found, p.expected));
			}
			if (problems.size() > 12) {
				// The count is kept in a variable: lupdate 6.8 never finishes on int(x.size() - 12) inside translate().
				const int more = int(problems.size()) - 12;
				lines << QCoreApplication::translate("TextTools", "…and %n more", nullptr, more);
			}
			ctx.message(lines.join(QLatin1Char('\n')) + QLatin1Char('\n') + QCoreApplication::translate("TextTools", "Numbered Items: Renumber fixes them."));
			return s;
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Numbered Items: Change Style…"), kNumbered, S::Lines, [numbered](const QString &s, Context &ctx) {
			const QString answer = ctx.ask(QCoreApplication::translate("TextTools", "Style: 1.  1)  (1)  a.  A.  i.  I.  가.  ①  1번"), QStringLiteral("1."));
			if (answer.isNull()) {
				ctx.cancelled = true;
				return s;
			}
			using ListNumbering::Kind;
			using ListNumbering::Punct;
			const QString a = answer.trimmed();
			ListNumbering::Style style;
			style.punct = a.startsWith(QLatin1Char('(')) ? Punct::BothParens : a.endsWith(QLatin1Char(')')) ? Punct::Paren : a.endsWith(QStringLiteral("번")) ? Punct::Beon : Punct::Dot;
			const QString core = QString(a).remove(QLatin1Char('(')).remove(QLatin1Char(')')).remove(QLatin1Char('.')).remove(QStringLiteral("번"));
			if (core == QLatin1String("a")) style.kind = Kind::LowerAlpha;
			else if (core == QLatin1String("A")) style.kind = Kind::UpperAlpha;
			else if (core == QLatin1String("i")) style.kind = Kind::LowerRoman;
			else if (core == QLatin1String("I")) style.kind = Kind::UpperRoman;
			else if (core == QStringLiteral("가")) style.kind = Kind::Korean;
			else if (core == QStringLiteral("①")) style = { Kind::Circled, Punct::None };
			else if (core != QLatin1String("1")) {
				ctx.message(QCoreApplication::translate("TextTools", "Type one of the styles shown, for example (1) or 가."));
				ctx.cancelled = true;
				return s;
			}
			return numbered(ListNumbering::restyle(splitLines(s), ListNumbering::modeFor(ctx.languageId), style), ctx, s);
		} };
		t << Tool { QT_TRANSLATE_NOOP("MainWindow", "Numbered Items: Reverse Order"), kNumbered, S::Lines, [numbered](const QString &s, Context &ctx) {
			return numbered(ListNumbering::reverse(splitLines(s), ListNumbering::modeFor(ctx.languageId)), ctx, s);
		} };
		return t;
	}();
	return tools;
}

} // namespace TextTools
