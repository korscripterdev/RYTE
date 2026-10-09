#include "data/JsonNode.h"

#include <QCoreApplication>
#include <QRegularExpression>

namespace {

constexpr int kMaxDepth = 512;

struct Parser
{
	const QString &s;
	int i = 0;
	int line = 0;
	int depth = 0;
	QString error;

	explicit Parser(const QString &text) : s(text) { }

	void skip()
	{
		while (i < s.size()) {
			const QChar c = s.at(i);
			if (c == QLatin1Char('\n')) {
				++line;
				++i;
			} else if (c.isSpace()) {
				++i;
			} else if (c == QLatin1Char('/') && i + 1 < s.size() && s.at(i + 1) == QLatin1Char('/')) {
				while (i < s.size() && s.at(i) != QLatin1Char('\n')) {
					++i;
				}
			} else if (c == QLatin1Char('/') && i + 1 < s.size() && s.at(i + 1) == QLatin1Char('*')) {
				i += 2;
				while (i + 1 < s.size() && !(s.at(i) == QLatin1Char('*') && s.at(i + 1) == QLatin1Char('/'))) {
					line += s.at(i) == QLatin1Char('\n');
					++i;
				}
				i += 2;
			} else {
				return;
			}
		}
	}

	bool string(QString *out)
	{
		++i; // opening quote
		QString v;
		while (i < s.size()) {
			const QChar c = s.at(i);
			if (c == QLatin1Char('"')) {
				++i;
				*out = v;
				return true;
			}
			if (c == QLatin1Char('\\') && i + 1 < s.size()) {
				const QChar e = s.at(i + 1);
				i += 2;
				switch (e.unicode()) {
				case 'n': v += QLatin1Char('\n'); break;
				case 't': v += QLatin1Char('\t'); break;
				case 'r': v += QLatin1Char('\r'); break;
				case 'b': v += QLatin1Char('\b'); break;
				case 'f': v += QLatin1Char('\f'); break;
				case 'u':
					v += QChar(char16_t(s.mid(i, 4).toUShort(nullptr, 16)));
					i += 4;
					break;
				default: v += e; break;
				}
				continue;
			}
			if (c == QLatin1Char('\n')) {
				error = QCoreApplication::translate("JsonTreeView", "A string is not closed before the end of the line");
				return false;
			}
			v += c;
			++i;
		}
		error = QCoreApplication::translate("JsonTreeView", "A string is not closed");
		return false;
	}

	bool value(JsonNode *node)
	{
		skip();
		if (i >= s.size()) {
			error = QCoreApplication::translate("JsonTreeView", "The text ends where a value should be");
			return false;
		}
		node->start = i;
		node->line = line;
		const QChar c = s.at(i);
		if (c == QLatin1Char('{') || c == QLatin1Char('[')) {
			// Each level is a recursive call: a deeply nested file would overflow the stack.
			if (depth >= kMaxDepth) {
				error = QCoreApplication::translate("JsonTreeView", "The JSON is nested more than %1 levels deep").arg(kMaxDepth);
				return false;
			}
			++depth;
			const bool ok = container(node, c);
			--depth;
			return ok;
		}
		return scalar(node, c);
	}

	bool container(JsonNode *node, QChar c)
	{
		const bool object = c == QLatin1Char('{');
		node->type = object ? JsonNode::Object : JsonNode::Array;
		const QChar close = object ? QLatin1Char('}') : QLatin1Char(']');
		++i;
		for (;;) {
			skip();
			if (i < s.size() && s.at(i) == close) {
				++i;
				break;
			}
			JsonNode child;
			if (object) {
				if (i >= s.size() || s.at(i) != QLatin1Char('"')) {
					error = QCoreApplication::translate("JsonTreeView", "A member name in quotes is expected");
					return false;
				}
				if (!string(&child.key)) {
					return false;
				}
				skip();
				if (i >= s.size() || s.at(i) != QLatin1Char(':')) {
					error = QCoreApplication::translate("JsonTreeView", "':' is expected after a member name");
					return false;
				}
				++i;
			} else {
				child.key = QString::number(node->children.size());
			}
			if (!value(&child)) {
				return false;
			}
			node->children << std::move(child);
			skip();
			if (i < s.size() && s.at(i) == QLatin1Char(',')) {
				++i;
				continue; // a trailing comma before the closer is fine
			}
			if (i < s.size() && s.at(i) == close) {
				++i;
				break;
			}
			error = QCoreApplication::translate("JsonTreeView", "',' or '%1' is expected").arg(close);
			return false;
		}
		node->end = i;
		return true;
	}

	bool scalar(JsonNode *node, QChar c)
	{
		if (c == QLatin1Char('"')) {
			node->type = JsonNode::String;
			if (!string(&node->scalar)) {
				return false;
			}
			node->end = i;
			return true;
		}
		static const QRegularExpression literal(QStringLiteral("\\G(-?(?:0|[1-9]\\d*)(?:\\.\\d+)?(?:[eE][-+]?\\d+)?|true|false|null)"));
		const QRegularExpressionMatch m = literal.match(s, i);
		if (!m.hasMatch()) {
			error = QCoreApplication::translate("JsonTreeView", "Unexpected character '%1'").arg(c);
			return false;
		}
		node->scalar = m.captured(1);
		node->type = node->scalar == QLatin1String("null") ? JsonNode::Null
			: (node->scalar == QLatin1String("true") || node->scalar == QLatin1String("false")) ? JsonNode::Bool : JsonNode::Number;
		i += int(m.capturedLength(1));
		node->end = i;
		return true;
	}
};

} // namespace

QString JsonNode::childPath(const QString &parent, const JsonNode &parentNode, const JsonNode &child)
{
	if (parentNode.type == JsonNode::Array) {
		return parent + QStringLiteral("[%1]").arg(child.key);
	}
	static const QRegularExpression plain(QStringLiteral("^[A-Za-z_$][A-Za-z0-9_$]*$"));
	if (plain.match(child.key).hasMatch()) {
		return parent + QLatin1Char('.') + child.key;
	}
	return parent + QStringLiteral("['%1']").arg(QString(child.key).replace(QLatin1Char('\''), QStringLiteral("\\'")));
}

bool JsonNode::parse(const QString &text, JsonNode *root, QString *error, int *errorPosition)
{
	Parser p(text);
	*root = JsonNode();
	root->key = QStringLiteral("$");
	if (!p.value(root)) {
		*error = p.error;
		*errorPosition = p.i;
		return false;
	}
	p.skip();
	if (p.i < text.size()) {
		*error = QCoreApplication::translate("JsonTreeView", "There is more text after the JSON value");
		*errorPosition = p.i;
		return false;
	}
	return true;
}
