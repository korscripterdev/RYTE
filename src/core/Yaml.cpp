#include "core/Yaml.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>

namespace Yaml {

namespace {

int indentOf(const QString &line)
{
	int i = 0;
	while (i < line.size() && line.at(i) == QLatin1Char(' ')) {
		++i;
	}
	return i;
}

// The line without its comment, trimmed at the end; quotes keep their '#'.
QString stripComment(const QString &s)
{
	QChar quote;
	for (int i = 0; i < s.size(); ++i) {
		const QChar c = s.at(i);
		if (!quote.isNull()) {
			if (c == quote) {
				quote = QChar();
			}
		} else if ((c == QLatin1Char('"') || c == QLatin1Char('\'')) && (i == 0 || s.at(i - 1).isSpace() || QStringLiteral("[{,:-").contains(s.at(i - 1)))) {
			quote = c;
		} else if (c == QLatin1Char('#') && (i == 0 || s.at(i - 1).isSpace())) {
			return s.left(i).trimmed();
		}
	}
	return s.trimmed();
}

bool blank(const QString &line)
{
	const QString t = line.trimmed();
	return t.isEmpty() || t.startsWith(QLatin1Char('#'));
}

bool isItem(const QString &c)
{
	return c == QLatin1String("-") || c.startsWith(QLatin1String("- "));
}

QJsonValue plain(const QString &raw)
{
	const QString t = raw.trimmed();
	if (t.isEmpty() || t == QLatin1String("~") || t.compare(QLatin1String("null"), Qt::CaseInsensitive) == 0) {
		return QJsonValue();
	}
	if (t.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0) {
		return true;
	}
	if (t.compare(QLatin1String("false"), Qt::CaseInsensitive) == 0) {
		return false;
	}
	static const QRegularExpression number(QStringLiteral("^[-+]?(\\d+\\.?\\d*|\\.\\d+)([eE][-+]?\\d+)?$"));
	if (number.match(t).hasMatch()) {
		return t.toDouble();
	}
	return t;
}

QString unquote(const QString &s, int *end)
{
	const QChar q = s.at(0);
	QString out;
	int i = 1;
	for (; i < s.size(); ++i) {
		const QChar c = s.at(i);
		if (q == QLatin1Char('\'') && c == q) {
			if (i + 1 < s.size() && s.at(i + 1) == q) {
				out += q;
				++i;
				continue;
			}
			break;
		}
		if (q == QLatin1Char('"') && c == QLatin1Char('\\') && i + 1 < s.size()) {
			const QChar e = s.at(++i);
			switch (e.unicode()) {
			case 'n': out += QLatin1Char('\n'); break;
			case 't': out += QLatin1Char('\t'); break;
			case 'r': out += QLatin1Char('\r'); break;
			case '0': out += QChar(0); break;
			case 'u':
				out += QChar(s.mid(i + 1, 4).toUShort(nullptr, 16));
				i += 4;
				break;
			default: out += e;
			}
			continue;
		}
		if (q == QLatin1Char('"') && c == q) {
			break;
		}
		out += c;
	}
	if (end) {
		*end = i + 1;
	}
	return out;
}

// [a, b] and {k: v}, nested.
struct Flow
{
	QString s;
	int i = 0;
	QString error;

	void ws()
	{
		while (i < s.size() && s.at(i).isSpace()) {
			++i;
		}
	}
	QString word(const QString &stops)
	{
		const int start = i;
		while (i < s.size() && !stops.contains(s.at(i))) {
			++i;
		}
		return s.mid(start, i - start).trimmed();
	}
	QJsonValue value(const QString &stops)
	{
		ws();
		if (i >= s.size()) {
			return QJsonValue();
		}
		const QChar c = s.at(i);
		if (c == QLatin1Char('[')) {
			++i;
			QJsonArray a;
			ws();
			while (i < s.size() && s.at(i) != QLatin1Char(']')) {
				a.append(value(QStringLiteral(",]")));
				ws();
				if (i < s.size() && s.at(i) == QLatin1Char(',')) {
					++i;
					ws();
				}
			}
			if (i >= s.size()) {
				error = QStringLiteral("unclosed [");
			}
			++i;
			return a;
		}
		if (c == QLatin1Char('{')) {
			++i;
			QJsonObject o;
			ws();
			while (i < s.size() && s.at(i) != QLatin1Char('}')) {
				QString key;
				if (s.at(i) == QLatin1Char('"') || s.at(i) == QLatin1Char('\'')) {
					int end = 0;
					key = unquote(s.mid(i), &end);
					i += end;
					word(QStringLiteral(":,}"));
				} else {
					key = word(QStringLiteral(":,}"));
				}
				QJsonValue v;
				if (i < s.size() && s.at(i) == QLatin1Char(':')) {
					++i;
					v = value(QStringLiteral(",}"));
				}
				o.insert(key, v);
				ws();
				if (i < s.size() && s.at(i) == QLatin1Char(',')) {
					++i;
					ws();
				}
			}
			if (i >= s.size()) {
				error = QStringLiteral("unclosed {");
			}
			++i;
			return o;
		}
		if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
			int end = 0;
			const QString v = unquote(s.mid(i), &end);
			i += end;
			return v;
		}
		return plain(word(stops));
	}
};

int depth(const QString &s)
{
	int d = 0;
	QChar quote;
	for (const QChar c : s) {
		if (!quote.isNull()) {
			if (c == quote) {
				quote = QChar();
			}
		} else if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
			quote = c;
		} else if (c == QLatin1Char('[') || c == QLatin1Char('{')) {
			++d;
		} else if (c == QLatin1Char(']') || c == QLatin1Char('}')) {
			--d;
		}
	}
	return d;
}

// "key: rest" with the colon outside quotes and brackets, followed by a space or the end.
bool splitKey(const QString &c, QString *key, QString *rest)
{
	int i = 0;
	if (c.startsWith(QLatin1Char('"')) || c.startsWith(QLatin1Char('\''))) {
		int end = 0;
		*key = unquote(c, &end);
		i = end;
		while (i < c.size() && c.at(i) == QLatin1Char(' ')) {
			++i;
		}
		if (i >= c.size() || c.at(i) != QLatin1Char(':')) {
			return false;
		}
		*rest = c.mid(i + 1).trimmed();
		return true;
	}
	if (c.startsWith(QLatin1Char('[')) || c.startsWith(QLatin1Char('{'))) {
		return false;
	}
	for (; i < c.size(); ++i) {
		if (c.at(i) == QLatin1Char(':') && (i + 1 == c.size() || c.at(i + 1) == QLatin1Char(' '))) {
			*key = c.left(i).trimmed();
			*rest = c.mid(i + 1).trimmed();
			return true;
		}
	}
	return false;
}

struct Parser
{
	QStringList lines;
	int i = 0;
	QString error;

	void skip()
	{
		while (i < lines.size() && blank(lines.at(i))) {
			++i;
		}
	}
	QString content(int index) const
	{
		const QString &l = lines.at(index);
		return stripComment(l.mid(indentOf(l)));
	}

	QJsonValue node(int minIndent)
	{
		skip();
		if (i >= lines.size() || indentOf(lines.at(i)) < minIndent) {
			return QJsonValue();
		}
		const int ind = indentOf(lines.at(i));
		const QString c = content(i);
		QString key, rest;
		if (isItem(c)) {
			return sequence(ind);
		}
		if (splitKey(c, &key, &rest)) {
			return mapping(ind);
		}
		++i;
		return scalar(c, ind);
	}

	// A value written after "key:" or "- " on the same line.
	QJsonValue scalar(QString text, int ind)
	{
		if (text.startsWith(QLatin1Char('|')) || text.startsWith(QLatin1Char('>'))) {
			return block(ind, text);
		}
		if (text.startsWith(QLatin1Char('[')) || text.startsWith(QLatin1Char('{'))) {
			while (depth(text) > 0 && i < lines.size()) {
				text += QLatin1Char(' ') + content(i++);
			}
			Flow f { text };
			const QJsonValue v = f.value(QString());
			if (!f.error.isEmpty() && error.isEmpty()) {
				error = QStringLiteral("line %1: %2").arg(i).arg(f.error);
			}
			return v;
		}
		if (text.startsWith(QLatin1Char('"')) || text.startsWith(QLatin1Char('\''))) {
			// A quoted string may go on over several lines.
			const QChar q = text.at(0);
			auto closed = [q](const QString &t) {
				int end = 0;
				unquote(t, &end);
				return end <= t.size() && t.at(end - 1) == q && end > 1;
			};
			while (!closed(text) && i < lines.size()) {
				text += QLatin1Char(' ') + lines.at(i++).trimmed();
			}
			return unquote(text, nullptr);
		}
		// A plain scalar continues on more-indented lines.
		while (i < lines.size() && !blank(lines.at(i)) && indentOf(lines.at(i)) > ind) {
			QString k, r;
			const QString next = content(i);
			if (isItem(next) || splitKey(next, &k, &r)) {
				break;
			}
			text += QLatin1Char(' ') + next;
			++i;
		}
		return plain(text);
	}

	QJsonValue block(int ind, const QString &header)
	{
		const bool folded = header.startsWith(QLatin1Char('>'));
		const bool keep = header.contains(QLatin1Char('+'));
		const bool strip = header.contains(QLatin1Char('-'));
		QStringList body;
		int blockIndent = -1;
		while (i < lines.size()) {
			const QString &l = lines.at(i);
			if (l.trimmed().isEmpty()) {
				body << QString();
				++i;
				continue;
			}
			const int li = indentOf(l);
			if (li <= ind) {
				break;
			}
			if (blockIndent < 0) {
				blockIndent = li;
			}
			body << l.mid(qMin(li, blockIndent));
			++i;
		}
		int trailing = 0;
		while (!body.isEmpty() && body.last().isEmpty()) {
			body.removeLast();
			++trailing;
		}
		QString text;
		if (folded) {
			for (int k = 0; k < body.size(); ++k) {
				if (body.at(k).isEmpty()) {
					text += QLatin1Char('\n');
				} else {
					if (k > 0 && !body.at(k - 1).isEmpty() && !text.endsWith(QLatin1Char('\n'))) {
						text += QLatin1Char(' ');
					}
					text += body.at(k);
				}
			}
		} else {
			text = body.join(QLatin1Char('\n'));
		}
		if (!strip && !body.isEmpty()) {
			text += QLatin1Char('\n');
		}
		if (keep) {
			text += QString(trailing, QLatin1Char('\n'));
		}
		return text;
	}

	QJsonValue mapping(int ind)
	{
		QJsonObject o;
		while (true) {
			skip();
			if (i >= lines.size() || indentOf(lines.at(i)) != ind) {
				break;
			}
			const QString c = content(i);
			QString key, rest;
			if (isItem(c)) {
				break;
			}
			if (!splitKey(c, &key, &rest)) {
				if (error.isEmpty()) {
					error = QStringLiteral("line %1: expected \"key: value\"").arg(i + 1);
				}
				++i;
				continue;
			}
			++i;
			QJsonValue v;
			if (rest.isEmpty()) {
				skip();
				if (i < lines.size()) {
					const int next = indentOf(lines.at(i));
					if (next > ind) {
						v = node(ind + 1);
					} else if (next == ind && isItem(content(i))) {
						v = sequence(ind);
					}
				}
			} else {
				v = scalar(rest, ind);
			}
			o.insert(key, v);
		}
		return o;
	}

	QJsonValue sequence(int ind)
	{
		QJsonArray a;
		while (true) {
			skip();
			if (i >= lines.size() || indentOf(lines.at(i)) != ind) {
				break;
			}
			const QString c = content(i);
			if (!isItem(c)) {
				break;
			}
			const QString rest = c.mid(1).trimmed();
			if (rest.isEmpty()) {
				++i;
				a.append(node(ind + 1));
				continue;
			}
			const int offset = ind + c.indexOf(rest, 1);
			QString key, value;
			if (isItem(rest)) {
				lines[i] = QString(offset, QLatin1Char(' ')) + rest;
				a.append(sequence(offset));
			} else if (splitKey(rest, &key, &value)) {
				lines[i] = QString(offset, QLatin1Char(' ')) + rest;
				a.append(mapping(offset));
			} else {
				++i;
				a.append(scalar(rest, ind));
			}
		}
		return a;
	}
};

} // namespace

QJsonValue parse(const QString &text, QString *error)
{
	Parser p;
	p.lines = QString(text).replace(QLatin1String("\r\n"), QLatin1String("\n")).replace(QLatin1Char('\t'), QLatin1String("  ")).split(QLatin1Char('\n'));
	// A leading "---" starts the (single) document.
	p.skip();
	if (p.i < p.lines.size() && p.lines.at(p.i).trimmed() == QLatin1String("---")) {
		++p.i;
	}
	const QJsonValue v = p.node(0);
	p.skip();
	if (p.error.isEmpty() && p.i < p.lines.size() && p.lines.at(p.i).trimmed() != QLatin1String("---") && p.lines.at(p.i).trimmed() != QLatin1String("...")) {
		p.error = QStringLiteral("line %1: unexpected indentation").arg(p.i + 1);
	}
	if (error) {
		*error = p.error;
	}
	return v;
}

} // namespace Yaml
