#pragma once

#include <QString>

// A built-in Emmet: expands abbreviations like VS Code does in HTML and CSS.
//
//   HTML: ul>li.item$*3, div#main.box>h1{Title}+p, a[href=#], (header>nav)+main, !, lorem10
//   CSS:  m10 → margin: 10px;  p10-20 → padding: 10px 20px;  d:f → display: flex;  c#333 → color: #333;
namespace Emmet {

struct Expansion
{
	QString text;
	int cursor = -1; // where the caret goes in text (first empty attribute or content)
	bool ok = false;
};

// The abbreviation that ends at the end of `line` (the text before the caret), or "".
QString abbreviationBefore(const QString &line, bool css);

Expansion expandHtml(const QString &abbreviation, const QString &indentUnit, const QString &baseIndent);
Expansion expandCss(const QString &abbreviation);

bool isCssLanguage(const QString &languageId);
bool isHtmlLanguage(const QString &languageId);

} // namespace Emmet
