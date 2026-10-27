// Grammars for tst_textmate, kept out of the test file because moc can't read raw strings.
#include <QByteArray>

QByteArray toyGrammar()
{
	return R"JSON({
	"scopeName": "source.toy",
	"patterns": [
		{ "include": "#comments" },
		{ "include": "#string" },
		{ "include": "#heredoc" },
		{ "match": "\\b(if|else)\\b", "name": "keyword.control.toy" },
		{ "match": "\\b(0x\\h+|\\d+)\\b", "name": "constant.numeric.toy" },
		{ "match": "(fn)\\s+(\\w+)", "captures": { "1": { "name": "storage.type.toy" }, "2": { "name": "entity.name.function.toy" } } },
		{ "match": "(?=never)", "name": "meta.empty.toy" },
		{ "include": "#loop" }
	],
	"repository": {
		"comments": { "patterns": [
			{ "begin": "/\\*", "end": "\\*/", "name": "comment.block.toy" },
			{ "match": "//.*$", "name": "comment.line.toy" }
		] },
		"string": { "begin": "\"", "end": "\"", "name": "string.quoted.double.toy",
			"patterns": [ { "match": "\\\\.", "name": "constant.character.escape.toy" } ] },
		"heredoc": { "begin": "<<(\\w+)", "end": "^\\1$", "name": "string.unquoted.heredoc.toy", "contentName": "meta.embedded.toy" },
		"loop": { "patterns": [ { "include": "#loop2" } ] },
		"loop2": { "patterns": [ { "include": "#loop" } ] }
	}
})JSON";
}

QByteArray outerGrammar()
{
	return R"JSON({"scopeName": "source.outer",
			"patterns": [ { "begin": "\\{", "end": "\\}", "name": "meta.block.outer", "patterns": [ { "include": "source.toy" } ] } ] })JSON";
}

QByteArray badGrammar()
{
	return R"JSON({"scopeName": "source.bad",
			"patterns": [ { "match": "(?~abc)", "name": "invalid.x" }, { "match": "ok", "name": "keyword.bad" } ] })JSON";
}
