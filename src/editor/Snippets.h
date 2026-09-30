#pragma once

#include <QList>
#include <QString>

struct Snippet {
	QString prefix;
	QString description;
	QString body; // ${1:placeholder}, $1 and $0 markers, \n for new lines
};

namespace Snippets {

QList<Snippet> forLanguage(const QString &languageId); // bundled + user snippets (VS Code JSON format)
QString userSnippetsDir();

// Expands placeholders: returns the plain text and sets *cursorOffset to where the
// caret should go (first placeholder, else $0, else the end) and *selectLength to
// the length of that placeholder's default text.
QString expand(const QString &body, const QString &indent, int *cursorOffset, int *selectLength);

}
