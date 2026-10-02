#include "editor/Emmet.h"

#include <QHash>
#include <QList>
#include <QPair>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <deque>

namespace Emmet {

namespace {

const QChar kCaret(0x1);

const QSet<QString> &selfClosing()
{
	static const QSet<QString> tags = { "area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "source", "track", "wbr" };
	return tags;
}

const QSet<QString> &knownTags()
{
	static const QSet<QString> tags = { "a", "abbr", "address", "area", "article", "aside", "audio", "b", "base", "bdi", "bdo", "blockquote", "body", "br",
		"button", "canvas", "caption", "cite", "code", "col", "colgroup", "data", "datalist", "dd", "del", "details", "dfn", "dialog", "div", "dl", "dt",
		"em", "embed", "fieldset", "figcaption", "figure", "footer", "form", "h1", "h2", "h3", "h4", "h5", "h6", "head", "header", "hgroup", "hr", "html",
		"i", "iframe", "img", "input", "ins", "kbd", "label", "legend", "li", "link", "main", "map", "mark", "menu", "meta", "meter", "nav", "noscript",
		"object", "ol", "optgroup", "option", "output", "p", "picture", "pre", "progress", "q", "s", "samp", "script", "section", "select", "slot",
		"small", "source", "span", "strong", "style", "sub", "summary", "sup", "svg", "table", "tbody", "td", "template", "textarea", "tfoot", "th",
		"thead", "time", "title", "tr", "track", "u", "ul", "var", "video", "wbr" };
	return tags;
}

// Attributes Emmet adds when they are not given.
QList<QPair<QString, QString>> defaultAttributes(const QString &tag)
{
	static const QHash<QString, QList<QPair<QString, QString>>> defaults = {
		{ "a", { { "href", "" } } },
		{ "img", { { "src", "" }, { "alt", "" } } },
		{ "input", { { "type", "text" } } },
		{ "link", { { "rel", "stylesheet" }, { "href", "" } } },
		{ "script", { { "src", "" } } },
		{ "form", { { "action", "" } } },
		{ "label", { { "for", "" } } },
		{ "iframe", { { "src", "" }, { "frameborder", "0" } } },
		{ "video", { { "src", "" } } },
		{ "audio", { { "src", "" } } },
		{ "source", { { "src", "" }, { "type", "" } } },
		{ "meta", { { "name", "" }, { "content", "" } } },
		{ "abbr", { { "title", "" } } },
		{ "option", { { "value", "" } } },
		{ "textarea", { { "name", "" }, { "id", "" }, { "cols", "30" }, { "rows", "10" } } },
		{ "select", { { "name", "" }, { "id", "" } } },
	};
	return defaults.value(tag);
}

QString implicitChild(const QString &parent)
{
	static const QHash<QString, QString> map = { { "ul", "li" }, { "ol", "li" }, { "table", "tr" }, { "tbody", "tr" }, { "thead", "tr" },
		{ "tfoot", "tr" }, { "tr", "td" }, { "select", "option" }, { "optgroup", "option" }, { "dl", "dt" }, { "em", "span" }, { "span", "span" } };
	return map.value(parent, QStringLiteral("div"));
}

QString lorem(int words)
{
	static const QStringList pool = QStringLiteral("Lorem ipsum dolor sit amet consectetur adipisicing elit Quas laboriosam voluptatem "
		"blanditiis accusantium magnam facilis tempora quis ducimus beatae nemo dolore sapiente aliquam earum incidunt deleniti aut "
		"voluptatum reprehenderit cupiditate molestias perspiciatis fugiat modi").split(QLatin1Char(' '));
	QStringList out;
	for (int i = 0; i < words; ++i) {
		out << pool[i % pool.size()];
	}
	QString text = out.join(QLatin1Char(' '));
	return text.isEmpty() ? text : text + QLatin1Char('.');
}

struct Node
{
	QString name;
	QString id;
	QStringList classes;
	QList<QPair<QString, QString>> attrs;
	QString text;
	bool hasText = false;
	int repeat = 1;
	bool group = false;
	QList<Node *> children;
};

class Parser
{
public:
	explicit Parser(const QString &s)
		: m_s(s)
	{
	}

	Node *parse(bool *ok)
	{
		Node *root = make();
		root->group = true;
		*ok = parseInto(root, m_s.size()) && m_pos == m_s.size();
		return root;
	}

private:
	Node *make()
	{
		m_pool.emplace_back();
		return &m_pool.back();
	}

	QChar peek() const { return m_pos < m_s.size() ? m_s[m_pos] : QChar(); }

	bool parseInto(Node *root, int end)
	{
		QList<Node *> parents { root };
		Node *last = nullptr;
		while (m_pos < end) {
			Node *node = nullptr;
			if (peek() == QLatin1Char('(')) {
				// A group: find the matching bracket and parse it on its own.
				int depth = 0;
				int close = -1;
				for (int i = m_pos; i < end; ++i) {
					if (m_s[i] == QLatin1Char('(')) {
						++depth;
					} else if (m_s[i] == QLatin1Char(')') && --depth == 0) {
						close = i;
						break;
					}
				}
				if (close < 0) {
					return false;
				}
				node = make();
				node->group = true;
				++m_pos;
				if (!parseInto(node, close)) {
					return false;
				}
				m_pos = close + 1;
				parseRepeat(node);
			} else {
				node = parseElement();
				if (!node) {
					return false;
				}
			}
			parents.last()->children << node;
			last = node;
			if (m_pos >= end) {
				break;
			}
			const QChar op = m_s[m_pos];
			if (op == QLatin1Char('>')) {
				++m_pos;
				parents << last;
			} else if (op == QLatin1Char('+')) {
				++m_pos;
			} else if (op == QLatin1Char('^')) {
				while (m_pos < end && m_s[m_pos] == QLatin1Char('^')) {
					++m_pos;
					if (parents.size() > 1) {
						parents.removeLast();
					}
				}
			} else {
				return false;
			}
		}
		return true;
	}

	void parseRepeat(Node *node)
	{
		if (peek() == QLatin1Char('*')) {
			++m_pos;
			int n = 0;
			while (peek().isDigit()) {
				n = n * 10 + peek().digitValue();
				++m_pos;
			}
			node->repeat = qBound(1, n, 500);
		}
	}

	QString readName()
	{
		QString out;
		while (m_pos < m_s.size() && (m_s[m_pos].isLetterOrNumber() || m_s[m_pos] == QLatin1Char('-') || m_s[m_pos] == QLatin1Char(':')
			|| m_s[m_pos] == QLatin1Char('_') || m_s[m_pos] == QLatin1Char('$') || m_s[m_pos] == QLatin1Char('@'))) {
			out += m_s[m_pos++];
		}
		return out;
	}

	Node *parseElement()
	{
		Node *node = make();
		node->name = readName();
		for (;;) {
			const QChar c = peek();
			if (c == QLatin1Char('#')) {
				++m_pos;
				node->id = readName();
			} else if (c == QLatin1Char('.')) {
				++m_pos;
				node->classes << readName();
			} else if (c == QLatin1Char('[')) {
				const int close = m_s.indexOf(QLatin1Char(']'), m_pos);
				if (close < 0) {
					return nullptr;
				}
				parseAttributes(node, m_s.mid(m_pos + 1, close - m_pos - 1));
				m_pos = close + 1;
			} else if (c == QLatin1Char('{')) {
				int depth = 0;
				int close = -1;
				for (int i = m_pos; i < m_s.size(); ++i) {
					if (m_s[i] == QLatin1Char('{')) {
						++depth;
					} else if (m_s[i] == QLatin1Char('}') && --depth == 0) {
						close = i;
						break;
					}
				}
				if (close < 0) {
					return nullptr;
				}
				node->text = m_s.mid(m_pos + 1, close - m_pos - 1);
				node->hasText = true;
				m_pos = close + 1;
			} else if (c == QLatin1Char('*')) {
				parseRepeat(node);
			} else {
				break;
			}
		}
		if (node->name.isEmpty() && node->id.isEmpty() && node->classes.isEmpty() && node->attrs.isEmpty() && !node->hasText) {
			return nullptr;
		}
		return node;
	}

	static void parseAttributes(Node *node, const QString &text)
	{
		static const QRegularExpression attr(QStringLiteral("([\\w:@-]+)(?:=(\"[^\"]*\"|'[^']*'|[^\\s\\]]*))?"));
		auto it = attr.globalMatch(text);
		while (it.hasNext()) {
			const auto m = it.next();
			QString value = m.captured(2);
			if (value.size() >= 2 && (value.startsWith(QLatin1Char('"')) || value.startsWith(QLatin1Char('\'')))) {
				value = value.mid(1, value.size() - 2);
			}
			node->attrs << qMakePair(m.captured(1), value);
		}
	}

	QString m_s;
	int m_pos = 0;
	std::deque<Node> m_pool;
};

// "$" becomes the item number, "$$" a zero-padded one.
QString numbered(const QString &text, int index, int count)
{
	if (!text.contains(QLatin1Char('$'))) {
		return text;
	}
	QString out;
	for (int i = 0; i < text.size(); ++i) {
		if (text[i] != QLatin1Char('$')) {
			out += text[i];
			continue;
		}
		int width = 0;
		while (i < text.size() && text[i] == QLatin1Char('$')) {
			++width;
			++i;
		}
		--i;
		Q_UNUSED(count);
		out += QStringLiteral("%1").arg(index, width, 10, QLatin1Char('0'));
	}
	return out;
}

void render(const Node *node, const QString &parentTag, int index, int count, int depth, const QString &unit, QStringList &lines);

void renderChildren(const Node *node, const QString &parentTag, int index, int count, int depth, const QString &unit, QStringList &lines)
{
	for (const Node *child : node->children) {
		for (int i = 1; i <= child->repeat; ++i) {
			// Numbering comes from the nearest repeated element.
			render(child, parentTag, child->repeat > 1 ? i : index, child->repeat > 1 ? child->repeat : count, depth, unit, lines);
		}
	}
}

void render(const Node *node, const QString &parentTag, int index, int count, int depth, const QString &unit, QStringList &lines)
{
	const QString indent = unit.repeated(depth);
	if (node->group) {
		renderChildren(node, parentTag, index, count, depth, unit, lines);
		return;
	}
	QString tag = numbered(node->name, index, count);
	if (tag == QLatin1String("lorem") || tag.startsWith(QLatin1String("lorem"))) {
		const int words = tag.mid(5).toInt();
		lines << indent + lorem(words > 0 ? words : 30);
		return;
	}
	if (tag.isEmpty()) {
		tag = implicitChild(parentTag);
	}
	QString attrs;
	if (!node->id.isEmpty()) {
		attrs += QStringLiteral(" id=\"%1\"").arg(numbered(node->id, index, count));
	}
	if (!node->classes.isEmpty()) {
		QStringList classes;
		for (const QString &c : node->classes) {
			classes << numbered(c, index, count);
		}
		attrs += QStringLiteral(" class=\"%1\"").arg(classes.join(QLatin1Char(' ')));
	}
	QList<QPair<QString, QString>> all = node->attrs;
	for (const auto &d : defaultAttributes(tag)) {
		bool given = false;
		for (const auto &a : node->attrs) {
			given = given || a.first == d.first;
		}
		if (!given && !(d.first == QLatin1String("id") && !node->id.isEmpty())) {
			all << d;
		}
	}
	for (const auto &a : all) {
		const QString value = numbered(a.second, index, count);
		attrs += QStringLiteral(" %1=\"%2\"").arg(a.first, value.isEmpty() ? QString(kCaret) : value);
	}
	if (selfClosing().contains(tag)) {
		lines << indent + QStringLiteral("<%1%2>").arg(tag, attrs);
		return;
	}
	const QString text = node->hasText ? numbered(node->text, index, count) : QString();
	if (node->children.isEmpty()) {
		lines << indent + QStringLiteral("<%1%2>%3</%1>").arg(tag, attrs, text.isEmpty() ? QString(kCaret) : text);
		return;
	}
	lines << indent + QStringLiteral("<%1%2>%3").arg(tag, attrs, text);
	renderChildren(node, tag, index, count, depth + 1, unit, lines);
	lines << indent + QStringLiteral("</%1>").arg(tag);
}

Expansion finish(QString text)
{
	Expansion e;
	e.cursor = int(text.indexOf(kCaret));
	text.remove(kCaret);
	e.text = text;
	if (e.cursor < 0) {
		e.cursor = int(text.size());
	}
	e.ok = true;
	return e;
}

} // namespace

bool isCssLanguage(const QString &id)
{
	return id == QLatin1String("css") || id == QLatin1String("scss") || id == QLatin1String("less") || id == QLatin1String("sass")
		|| id == QLatin1String("stylus");
}

bool isHtmlLanguage(const QString &id)
{
	return id == QLatin1String("html") || id == QLatin1String("xml") || id == QLatin1String("xhtml") || id == QLatin1String("php")
		|| id == QLatin1String("vue") || id == QLatin1String("svelte") || id == QLatin1String("jsx") || id == QLatin1String("tsx")
		|| id == QLatin1String("javascriptreact") || id == QLatin1String("typescriptreact") || id == QLatin1String("handlebars")
		|| id == QLatin1String("razor") || id == QLatin1String("markdown");
}

QString abbreviationBefore(const QString &line, bool css)
{
	// Walk back to whitespace, but not inside [] {} () which may hold spaces.
	int depth = 0;
	int start = int(line.size());
	for (int i = int(line.size()) - 1; i >= 0; --i) {
		const QChar c = line[i];
		if (c == QLatin1Char(']') || c == QLatin1Char('}') || c == QLatin1Char(')')) {
			++depth;
		} else if (c == QLatin1Char('[') || c == QLatin1Char('{') || c == QLatin1Char('(')) {
			--depth;
		} else if (depth == 0 && (c.isSpace() || (!css && (c == QLatin1Char('<') || c == QLatin1Char('"') || c == QLatin1Char('\''))))) {
			break;
		}
		start = i;
	}
	const QString abbreviation = line.mid(start);
	if (depth != 0 || abbreviation.isEmpty()) {
		return {};
	}
	if (!css) {
		// Not inside a tag: the last '<' before the abbreviation must be closed.
		const QString before = line.left(start);
		if (before.lastIndexOf(QLatin1Char('<')) > before.lastIndexOf(QLatin1Char('>'))) {
			return {};
		}
	}
	return abbreviation;
}

Expansion expandHtml(const QString &abbreviation, const QString &indentUnit, const QString &baseIndent)
{
	Expansion none;
	if (abbreviation == QLatin1String("!") || abbreviation == QLatin1String("html:5")) {
		QString text = QStringLiteral("<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n%1<meta charset=\"UTF-8\">\n"
									  "%1<meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">\n%1<title>Document</title>\n"
									  "</head>\n<body>\n%1%2\n</body>\n</html>")
						   .arg(indentUnit, QString(kCaret));
		text.replace(QLatin1Char('\n'), QLatin1Char('\n') + baseIndent);
		return finish(text);
	}
	// Plain words only expand when they are HTML tags (or lorem), like VS Code.
	static const QRegularExpression word(QStringLiteral("^[A-Za-z][\\w-]*$"));
	if (word.match(abbreviation).hasMatch() && !knownTags().contains(abbreviation.toLower()) && !abbreviation.startsWith(QLatin1String("lorem"))) {
		return none;
	}
	if (abbreviation.front().isDigit()) {
		return none;
	}
	Parser parser(abbreviation);
	bool ok = false;
	Node *root = parser.parse(&ok);
	if (!ok) {
		return none;
	}
	QStringList lines;
	renderChildren(root, QString(), 1, 1, 0, indentUnit, lines);
	if (lines.isEmpty()) {
		return none;
	}
	return finish(lines.join(QLatin1Char('\n') + baseIndent));
}

Expansion expandCss(const QString &abbreviation)
{
	Expansion none;
	static const QHash<QString, QString> properties = {
		{ "m", "margin" }, { "mt", "margin-top" }, { "mr", "margin-right" }, { "mb", "margin-bottom" }, { "ml", "margin-left" },
		{ "p", "padding" }, { "pt", "padding-top" }, { "pr", "padding-right" }, { "pb", "padding-bottom" }, { "pl", "padding-left" },
		{ "w", "width" }, { "h", "height" }, { "maw", "max-width" }, { "mah", "max-height" }, { "miw", "min-width" }, { "mih", "min-height" },
		{ "t", "top" }, { "r", "right" }, { "b", "bottom" }, { "l", "left" }, { "z", "z-index" }, { "fz", "font-size" }, { "fw", "font-weight" },
		{ "ff", "font-family" }, { "lh", "line-height" }, { "c", "color" }, { "bgc", "background-color" }, { "bg", "background" },
		{ "bd", "border" }, { "bdr", "border-right" }, { "bdl", "border-left" }, { "bdt", "border-top" }, { "bdb", "border-bottom" },
		{ "br", "border-radius" }, { "op", "opacity" }, { "d", "display" }, { "pos", "position" }, { "ta", "text-align" },
		{ "td", "text-decoration" }, { "tt", "text-transform" }, { "va", "vertical-align" }, { "ov", "overflow" }, { "cur", "cursor" },
		{ "jc", "justify-content" }, { "ai", "align-items" }, { "ac", "align-content" }, { "as", "align-self" }, { "fxd", "flex-direction" },
		{ "fxw", "flex-wrap" }, { "fx", "flex" }, { "gap", "gap" }, { "g", "gap" }, { "gtc", "grid-template-columns" }, { "gtr", "grid-template-rows" },
		{ "bxsh", "box-shadow" }, { "bxz", "box-sizing" }, { "trs", "transition" }, { "trf", "transform" }, { "fl", "float" }, { "cl", "clear" },
		{ "v", "visibility" }, { "ws", "white-space" }, { "ls", "letter-spacing" }, { "ti", "text-indent" }, { "lis", "list-style" },
		{ "ol", "outline" }, { "con", "content" }, { "fs", "font-style" },
	};
	static const QHash<QString, QString> keywords = {
		{ "n", "none" }, { "b", "block" }, { "i", "inline" }, { "ib", "inline-block" }, { "f", "flex" }, { "if", "inline-flex" }, { "g", "grid" },
		{ "a", "absolute" }, { "r", "relative" }, { "fx", "fixed" }, { "s", "static" }, { "st", "sticky" }, { "c", "center" }, { "l", "left" },
		{ "j", "justify" }, { "fs", "flex-start" }, { "fe", "flex-end" }, { "sb", "space-between" }, { "sa", "space-around" }, { "se", "space-evenly" },
		{ "h", "hidden" }, { "au", "auto" }, { "sc", "scroll" }, { "v", "visible" }, { "u", "underline" }, { "bb", "border-box" }, { "cb", "content-box" },
		{ "p", "pointer" }, { "bd", "bold" }, { "nw", "nowrap" }, { "w", "wrap" }, { "cl", "column" }, { "rw", "row" }, { "it", "italic" },
		{ "up", "uppercase" }, { "lw", "lowercase" }, { "t", "top" }, { "m", "middle" }, { "bt", "bottom" },
	};
	static const QSet<QString> unitless = { "z-index", "opacity", "line-height", "flex", "font-weight" };
	static const QRegularExpression shape(QStringLiteral("^([a-z]+)(?::([a-z-]+)|(#[0-9a-fA-F]{1,6})|(-?[\\d.]+[a-z%]*(?:-[\\d.]+[a-z%]*)*))?$"));
	const QRegularExpressionMatch m = shape.match(abbreviation);
	if (!m.hasMatch() || !properties.contains(m.captured(1))) {
		return none;
	}
	const QString property = properties.value(m.captured(1));
	QString value;
	if (!m.captured(2).isEmpty()) {
		value = keywords.value(m.captured(2), m.captured(2));
		if (property == QLatin1String("font-weight") && m.captured(2) == QLatin1String("b")) {
			value = QStringLiteral("bold");
		}
	} else if (!m.captured(3).isEmpty()) {
		value = m.captured(3);
	} else if (!m.captured(4).isEmpty()) {
		QStringList parts;
		for (QString number : m.captured(4).split(QLatin1Char('-'), Qt::SkipEmptyParts)) {
			static const QRegularExpression unit(QStringLiteral("^([\\d.]+)([a-z%]*)$"));
			const auto u = unit.match(number);
			QString suffix = u.captured(2);
			if (suffix == QLatin1String("p")) {
				suffix = QStringLiteral("%");
			} else if (suffix == QLatin1String("e")) {
				suffix = QStringLiteral("em");
			} else if (suffix == QLatin1String("r")) {
				suffix = QStringLiteral("rem");
			} else if (suffix.isEmpty() && !unitless.contains(property) && u.captured(1) != QLatin1String("0")) {
				suffix = QStringLiteral("px");
			}
			parts << u.captured(1) + suffix;
		}
		value = parts.join(QLatin1Char(' '));
		if (m.captured(4).startsWith(QLatin1Char('-'))) {
			value.prepend(QLatin1Char('-'));
		}
	}
	return finish(QStringLiteral("%1: %2;").arg(property, value.isEmpty() ? QString(kCaret) : value));
}

} // namespace Emmet
