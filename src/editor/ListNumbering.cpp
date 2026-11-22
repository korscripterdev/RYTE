#include "editor/ListNumbering.h"

#include <QRegularExpression>

#include <algorithm>

namespace ListNumbering {

namespace {

const QString kKorean = QStringLiteral("가나다라마바사아자차카타파하");

enum class Lead { Prose, Comment, String };

// A marker found on a line, before the list it belongs to decides what its letters mean.
struct Found
{
	Item item;
	QString token; // digits, letters or the Korean / circled character
	Lead lead = Lead::Prose;
	QString leadText; // the comment token, so "//" and "#" lists stay apart
	int textColumn = 0;
};

int visualColumn(const QString &line, int index)
{
	int col = 0;
	for (int i = 0; i < index && i < line.size(); ++i) {
		col = line.at(i) == QLatin1Char('\t') ? (col / 4 + 1) * 4 : col + 1;
	}
	return col;
}

int romanValue(const QString &token)
{
	static const QRegularExpression valid(QStringLiteral("^m{0,3}(cm|cd|d?c{0,3})(xc|xl|l?x{0,3})(ix|iv|v?i{0,3})$"));
	const QString t = token.toLower();
	if (t.isEmpty() || !valid.match(t).hasMatch()) {
		return 0;
	}
	const auto digit = [](QChar c) {
		switch (c.unicode()) {
		case 'i': return 1;
		case 'v': return 5;
		case 'x': return 10;
		case 'l': return 50;
		case 'c': return 100;
		case 'd': return 500;
		default: return 1000;
		}
	};
	int total = 0;
	for (int i = 0; i < t.size(); ++i) {
		const int v = digit(t.at(i));
		total += i + 1 < t.size() && v < digit(t.at(i + 1)) ? -v : v;
	}
	return total;
}

QString roman(int n)
{
	static const std::pair<int, const char *> parts[] = { { 1000, "m" }, { 900, "cm" }, { 500, "d" }, { 400, "cd" }, { 100, "c" }, { 90, "xc" },
		{ 50, "l" }, { 40, "xl" }, { 10, "x" }, { 9, "ix" }, { 5, "v" }, { 4, "iv" }, { 1, "i" } };
	QString out;
	for (const auto &[v, s] : parts) {
		while (n >= v) {
			out += QLatin1String(s);
			n -= v;
		}
	}
	return out;
}

QString alpha(int n) // 1 → a, 26 → z, 27 → aa
{
	QString out;
	while (n > 0) {
		--n;
		out.prepend(QChar(u'a' + n % 26));
		n /= 26;
	}
	return out;
}

QChar circled(int n) // 1–50
{
	if (n >= 1 && n <= 20) {
		return QChar(char16_t(0x2460 + n - 1));
	}
	if (n >= 21 && n <= 35) {
		return QChar(char16_t(0x3251 + n - 21));
	}
	return QChar(char16_t(0x32B1 + n - 36));
}

int circledValue(QChar c)
{
	const char16_t u = c.unicode();
	if (u >= 0x2460 && u <= 0x2473) {
		return u - 0x2460 + 1;
	}
	if (u >= 0x3251 && u <= 0x325F) {
		return u - 0x3251 + 21;
	}
	if (u >= 0x32B1 && u <= 0x32BF) {
		return u - 0x32B1 + 36;
	}
	return 0;
}

// Where list text may start: after indentation and quote marks in prose; after a comment token or
// inside the first string literal in code.
struct Start
{
	int index = -1;
	Lead lead = Lead::Prose;
	QString leadText;
};

QList<Start> startsOf(const QString &line, Mode mode)
{
	QList<Start> out;
	if (mode == Mode::Prose) {
		static const QRegularExpression prose(QStringLiteral("^\\s*(?:>\\s*)*"));
		out << Start { int(prose.match(line).capturedEnd()), Lead::Prose, QString() };
		return out;
	}
	static const QRegularExpression comment(QStringLiteral("^\\s*(//+!?|#+|--|;+|%+|/\\*+|\\*+(?!/)|')\\s*"));
	if (const QRegularExpressionMatch m = comment.match(line); m.hasMatch()) {
		out << Start { int(m.capturedEnd()), Lead::Comment, m.captured(1).left(2) };
	}
	// The first string literal of the line, when nothing before it is a quote.
	static const QRegularExpression string(QStringLiteral("^[^\"'`]*?(?:\\b[fFrRbBuU]{0,2})?([\"'`])\\s*"));
	if (const QRegularExpressionMatch m = string.match(line); m.hasMatch()) {
		out << Start { int(m.capturedEnd()), Lead::String, m.captured(1) };
	}
	return out;
}

bool findMarker(const QString &line, const Start &start, Found *out)
{
	const QString rest = line.mid(start.index);
	// (1) (a) (가)
	static const QRegularExpression both(QStringLiteral("^\\((\\d{1,4}|[A-Za-z]{1,6}|[가-하])\\)(?=\\s|$|[\"'`])"));
	// 1번 / 1번.
	static const QRegularExpression beon(QStringLiteral("^(\\d{1,4})번\\.?(?=\\s|$|[\"'`])"));
	// 1. 1) a. a) iv. 가.
	static const QRegularExpression plain(QStringLiteral("^(\\d{1,4}|[A-Za-z]{1,6}|[가-하])([.)])(?=\\s|$|[\"'`])"));
	Found f;
	f.lead = start.lead;
	f.leadText = start.leadText;
	f.item.start = start.index;
	QRegularExpressionMatch m;
	if (rest.isEmpty()) {
		return false;
	}
	if (const int c = circledValue(rest.at(0)); c > 0 && (rest.size() == 1 || rest.at(1).isSpace())) {
		f.token = rest.left(1);
		f.item.length = 1;
		f.item.value = c;
		f.item.style = { Kind::Circled, Punct::None };
	} else if ((m = both.match(rest)).hasMatch()) {
		f.token = m.captured(1);
		f.item.length = int(m.capturedLength());
		f.item.style.punct = Punct::BothParens;
	} else if ((m = beon.match(rest)).hasMatch()) {
		f.token = m.captured(1);
		f.item.length = int(m.capturedLength());
		f.item.style.punct = Punct::Beon;
	} else if ((m = plain.match(rest)).hasMatch()) {
		f.token = m.captured(1);
		f.item.length = int(m.capturedLength());
		f.item.style.punct = m.captured(2) == QLatin1String(".") ? Punct::Dot : Punct::Paren;
		// "2024. 3. 15." is a date, not item 2024.
		static const QRegularExpression date(QStringLiteral("^\\s*\\d{1,2}\\.(\\s|$)"));
		if (f.token.at(0).isDigit() && date.match(rest.mid(m.capturedLength())).hasMatch()) {
			return false;
		}
	} else {
		return false;
	}
	if (f.item.style.kind != Kind::Circled) {
		const QChar first = f.token.at(0);
		if (first.isDigit()) {
			f.item.style.kind = Kind::Decimal;
			f.item.value = f.token.toInt();
		} else if (kKorean.contains(first)) {
			f.item.style.kind = Kind::Korean;
			f.item.value = int(kKorean.indexOf(first)) + 1;
		} else if (f.token.size() > 1 && romanValue(f.token) == 0) {
			return false; // "ab." is a word, not a marker
		} else {
			// Letters: settled per list (i. after h. is a letter, i. ii. iii. are Roman numerals).
			f.item.style.kind = first.isUpper() ? Kind::UpperAlpha : Kind::LowerAlpha;
			f.item.value = f.token.size() == 1 ? first.toLower().unicode() - u'a' + 1 : romanValue(f.token);
			if (f.token.size() > 1) {
				f.item.style.kind = first.isUpper() ? Kind::UpperRoman : Kind::LowerRoman;
			}
		}
	}
	if (f.item.value <= 0) {
		return false;
	}
	f.item.indent = visualColumn(line, start.index);
	f.textColumn = visualColumn(line, start.index + f.item.length + 1);
	*out = f;
	return true;
}

int family(Kind k)
{
	switch (k) {
	case Kind::Decimal: return 0;
	case Kind::LowerAlpha:
	case Kind::LowerRoman: return 1;
	case Kind::UpperAlpha:
	case Kind::UpperRoman: return 2;
	case Kind::Korean: return 3;
	case Kind::Circled: return 4;
	}
	return 0;
}

struct Open
{
	List list;
	QList<Found> found;
	int indent = 0;
	int end = 0; // last line that belongs to the list
};

// Letters as Roman numerals when the list reads that way (i. ii. iii., or a lone v. after iv.).
void settleLetters(Open &o)
{
	if (family(o.found.first().item.style.kind) != 1 && family(o.found.first().item.style.kind) != 2) {
		return;
	}
	bool allRoman = true;
	for (const Found &f : std::as_const(o.found)) {
		allRoman = allRoman && romanValue(f.token) > 0;
	}
	const QString first = o.found.first().token.toLower();
	const bool startsRoman = first == QLatin1String("i") && !(o.found.size() > 1 && o.found.at(1).token.toLower() == QLatin1String("j"));
	bool multi = false;
	for (const Found &f : std::as_const(o.found)) {
		multi = multi || f.token.size() > 1;
	}
	const bool isRoman = allRoman && (startsRoman || multi);
	for (int i = 0; i < o.found.size(); ++i) {
		Item &item = o.list.items[i];
		const QString &t = o.found.at(i).token;
		const bool upper = t.at(0).isUpper();
		if (isRoman) {
			item.style.kind = upper ? Kind::UpperRoman : Kind::LowerRoman;
			item.value = romanValue(t);
		} else {
			item.style.kind = upper ? Kind::UpperAlpha : Kind::LowerAlpha;
			item.value = t.at(0).toLower().unicode() - u'a' + 1;
		}
	}
}

bool compatible(const Found &a, const Found &b)
{
	return a.lead == b.lead && a.leadText == b.leadText && a.item.style.punct == b.item.style.punct
		&& family(a.item.style.kind) == family(b.item.style.kind);
}

struct Span
{
	List list;
	int end = 0;
};

QList<Span> scan(const QStringList &lines, Mode mode)
{
	QList<Span> done;
	QList<Open> open; // innermost last
	const auto closeFrom = [&](int i) {
		while (open.size() > i) {
			Open o = open.takeLast();
			settleLetters(o);
			done << Span { o.list, o.end };
		}
	};
	bool inFence = false;
	int blanks = 0;
	bool lazyOk = false; // the line before belongs to a list item (lazy continuation in Markdown)
	static const QRegularExpression fence(QStringLiteral("^\\s*(```|~~~)"));
	static const QRegularExpression heading(QStringLiteral("^\\s{0,3}#{1,6}(\\s|$)"));
	for (int i = 0; i < lines.size(); ++i) {
		const QString &line = lines.at(i);
		if (mode == Mode::Prose && fence.match(line).hasMatch()) {
			const int col = visualColumn(line, int(line.size() - line.trimmed().size() > 0 ? line.indexOf(line.trimmed().at(0)) : 0));
			if (!inFence && (open.isEmpty() || col <= open.last().indent)) {
				closeFrom(0);
			}
			inFence = !inFence;
			blanks = 0;
			lazyOk = false;
			if (!open.isEmpty()) {
				open.last().end = i;
			}
			continue;
		}
		if (inFence) {
			if (!open.isEmpty()) {
				open.last().end = i;
			}
			continue;
		}
		if (line.trimmed().isEmpty()) {
			if (++blanks >= 2) {
				closeFrom(0);
			}
			lazyOk = false;
			continue;
		}
		Found f;
		bool isItem = false;
		if (!(mode == Mode::Prose && heading.match(line).hasMatch())) {
			for (const Start &s : startsOf(line, mode)) {
				if (findMarker(line, s, &f)) {
					f.item.line = i;
					isItem = true;
					break;
				}
			}
		}
		if (isItem) {
			while (!open.isEmpty() && open.last().indent > f.item.indent) {
				closeFrom(open.size() - 1);
			}
			if (!open.isEmpty() && open.last().indent == f.item.indent && !compatible(open.last().found.last(), f)) {
				closeFrom(open.size() - 1);
			}
			if (open.isEmpty() || open.last().indent != f.item.indent) {
				Open o;
				o.indent = f.item.indent;
				open << o;
			}
			open.last().found << f;
			open.last().list.items << f.item;
			for (Open &o : open) {
				o.end = i;
			}
			blanks = 0;
			lazyOk = true;
			continue;
		}
		// Not an item: text under an item (indented, or straight after it in Markdown), or the end.
		const int col = visualColumn(line, int(line.indexOf(line.trimmed().at(0))));
		const bool commentLine = mode == Mode::Code && !startsOf(line, mode).isEmpty() && startsOf(line, mode).first().lead == Lead::Comment;
		if (mode == Mode::Code && !commentLine) {
			closeFrom(0); // code between lines ends a list of comments or strings
		} else if (mode == Mode::Prose && lazyOk && blanks == 0) {
			// lazy continuation: stays with the innermost item
		} else {
			int keep = 0;
			while (keep < open.size() && open.at(keep).indent < col) {
				++keep;
			}
			closeFrom(keep);
		}
		for (Open &o : open) {
			o.end = i;
		}
		blanks = 0;
		lazyOk = mode == Mode::Prose && !open.isEmpty();
	}
	closeFrom(0);
	std::sort(done.begin(), done.end(), [](const Span &a, const Span &b) { return a.list.items.first().line < b.list.items.first().line; });
	return done;
}

void replaceMarker(QStringList &lines, const Item &item, const QString &text, int *changed)
{
	QString &line = lines[item.line];
	if (line.mid(item.start, item.length) != text) {
		line.replace(item.start, item.length, text);
		++*changed;
	}
}

} // namespace

QString marker(int value, Style style)
{
	QString n;
	switch (style.kind) {
	case Kind::Decimal: n = QString::number(value); break;
	case Kind::LowerAlpha: n = alpha(value); break;
	case Kind::UpperAlpha: n = alpha(value).toUpper(); break;
	case Kind::LowerRoman: n = roman(qBound(1, value, 3999)); break;
	case Kind::UpperRoman: n = roman(qBound(1, value, 3999)).toUpper(); break;
	case Kind::Korean: n = value >= 1 && value <= kKorean.size() ? QString(kKorean.at(value - 1)) : QString::number(value); break;
	case Kind::Circled: return value >= 1 && value <= 50 ? QString(circled(value)) : QStringLiteral("(%1)").arg(value);
	}
	switch (style.punct) {
	case Punct::Dot: return n + QLatin1Char('.');
	case Punct::Paren: return n + QLatin1Char(')');
	case Punct::BothParens: return QLatin1Char('(') + n + QLatin1Char(')');
	case Punct::Beon: return style.kind == Kind::Decimal ? n + QStringLiteral("번") : n + QLatin1Char('.');
	case Punct::None: return n + QLatin1Char('.');
	}
	return n;
}

Mode modeFor(const QString &languageId)
{
	static const QStringList prose { QStringLiteral("markdown"), QStringLiteral("plaintext"), QStringLiteral("text"), QStringLiteral("restructuredtext"),
		QStringLiteral("asciidoc"), QStringLiteral("org"), QStringLiteral("txt") };
	return languageId.isEmpty() || prose.contains(languageId.toLower()) ? Mode::Prose : Mode::Code;
}

QList<List> lists(const QStringList &lines, Mode mode)
{
	QList<List> out;
	for (const Span &s : scan(lines, mode)) {
		out << s.list;
	}
	return out;
}

Result renumber(const QStringList &lines, Mode mode, bool fromOne, bool includeSingle)
{
	Result r { lines, 0 };
	for (const List &list : lists(lines, mode)) {
		if (list.items.size() < 2 && !includeSingle) {
			continue;
		}
		const int first = fromOne ? 1 : list.items.first().value;
		for (int i = 0; i < list.items.size(); ++i) {
			const Item &item = list.items.at(i);
			replaceMarker(r.lines, item, marker(first + i, item.style), &r.changed);
		}
	}
	return r;
}

Result restyle(const QStringList &lines, Mode mode, Style style)
{
	Result r { lines, 0 };
	for (const List &list : lists(lines, mode)) {
		for (const Item &item : list.items) {
			replaceMarker(r.lines, item, marker(item.value, style), &r.changed);
		}
	}
	return r;
}

Result reverse(const QStringList &lines, Mode mode)
{
	Result r { lines, 0 };
	const QList<Span> spans = scan(lines, mode);
	// Outermost lists only: nested ones move with the item they belong to.
	QList<Span> outer;
	for (const Span &s : spans) {
		const int first = s.list.items.first().line;
		bool inside = false;
		for (const Span &o : spans) {
			inside = inside || (&o != &s && o.list.items.first().line < first && o.end >= first && o.list.items.first().indent < s.list.items.first().indent);
		}
		if (!inside && s.list.items.size() > 1) {
			outer << s;
		}
	}
	// From the bottom so earlier line numbers stay valid.
	for (auto it = outer.crbegin(); it != outer.crend(); ++it) {
		const Span &s = *it;
		QList<QStringList> blocks;
		for (int i = 0; i < s.list.items.size(); ++i) {
			const int from = s.list.items.at(i).line;
			int to = i + 1 < s.list.items.size() ? s.list.items.at(i + 1).line - 1 : s.end;
			while (to > from && r.lines.at(to).trimmed().isEmpty() && i + 1 == s.list.items.size()) {
				--to; // trailing blank lines stay where they are
			}
			blocks << r.lines.mid(from, to - from + 1);
		}
		const int from = s.list.items.first().line;
		int total = 0;
		for (const QStringList &b : blocks) {
			total += int(b.size());
		}
		QStringList reversed;
		for (auto b = blocks.crbegin(); b != blocks.crend(); ++b) {
			reversed += *b;
		}
		for (int i = 0; i < total; ++i) {
			r.lines[from + i] = reversed.at(i);
		}
		r.changed += int(blocks.size());
	}
	// Each reversed list is numbered in its new order, from the number it started with.
	const QList<List> after = lists(r.lines, mode);
	for (const Span &s : outer) {
		for (const List &l : after) {
			if (l.items.first().line == s.list.items.first().line) {
				const int first = s.list.items.first().value;
				for (int i = 0; i < l.items.size(); ++i) {
					int dummy = 0;
					replaceMarker(r.lines, l.items.at(i), marker(first + i, l.items.at(i).style), &dummy);
				}
			}
		}
	}
	return r;
}

QList<Problem> check(const QStringList &lines, Mode mode)
{
	QList<Problem> problems;
	for (const List &list : lists(lines, mode)) {
		if (list.items.size() < 2) {
			continue;
		}
		const Item &head = list.items.first();
		if (head.value != 1) {
			problems << Problem { head.line, marker(head.value, head.style), marker(1, head.style), true };
		}
		for (int i = 1; i < list.items.size(); ++i) {
			const Item &item = list.items.at(i);
			if (item.value != head.value + i) {
				problems << Problem { item.line, marker(item.value, item.style), marker(head.value + i, item.style), false };
			}
		}
	}
	return problems;
}

} // namespace ListNumbering
