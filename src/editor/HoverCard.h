#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// The hover popup's content: problems at the spot (errors first), the type or signature and a
// documentation summary, then anything else (number conversions, extension notes) — one card in
// the theme's colors instead of a plain tooltip.
namespace HoverCard {

struct Problem {
	int severity = 1; // 1 error, 2 warning, 3 info, 4 hint
	QString message;
	QString source;
	QString code;
};

struct Content {
	QList<Problem> problems;
	QString signature;	   // code: "int count(const QString &text) const"
	QString signatureLang; // language id for the code block
	QString documentation; // markdown from a language server, an extension or a doc comment
	QStringList extras;	   // number conversions, decoration hovers, …
	bool quickFixHint = false;
};

// Splits a language server's markdown hover into the leading code block (the signature) and the rest.
void splitMarkdown(const QString &markdown, QString *signature, QString *documentation);
// The first paragraph or sentence of a documentation text, with "Read more" kept out.
QString summarize(const QString &documentation, int maxChars);
// Rich text for QToolTip in the theme's colors.
QString html(const Content &content, bool summaryOnly, int maxDocChars);
bool isEmpty(const Content &content);

} // namespace HoverCard
