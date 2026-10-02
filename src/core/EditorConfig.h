#pragma once

#include <QString>

// .editorconfig support (https://editorconfig.org): the files from the file's
// folder up to the one with root = true, nearer files winning.
namespace EditorConfig {

struct Properties
{
	QString indentStyle;         // "space" / "tab" / ""
	int indentSize = -1;         // -1: not set
	int tabWidth = -1;
	QString endOfLine;           // "lf" / "crlf" / "cr" / ""
	QString charset;             // "utf-8", "utf-8-bom", "latin1", "utf-16le", "utf-16be" / ""
	int trimTrailingWhitespace = -1; // -1 not set, 0 false, 1 true
	int insertFinalNewline = -1;
	bool any = false;
};

Properties forFile(const QString &path);

// Glob of an .editorconfig section, matched against the path relative to that file.
bool matches(const QString &pattern, const QString &relativePath);

} // namespace EditorConfig
