#pragma once

#include <QList>
#include <QString>

// A JSON value with where it sits in the text (comments and trailing commas are allowed, like
// in VS Code's settings files).
struct JsonNode
{
	enum Type { Object, Array, String, Number, Bool, Null };
	Type type = Null;
	QString key;      // member name, or the index in an array
	QString scalar;   // decoded string / the number, true, false or null as written
	int start = 0;    // the value's characters in the document
	int end = 0;
	int line = 0;
	QList<JsonNode> children;
	static bool parse(const QString &text, JsonNode *root, QString *error, int *errorPosition);
	// The JSONPath of a child: $.a, $[0], $['odd key'].
	static QString childPath(const QString &parent, const JsonNode &parentNode, const JsonNode &child);
};
