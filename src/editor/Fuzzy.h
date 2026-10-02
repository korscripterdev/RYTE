#pragma once

#include <QList>
#include <QString>

// Fuzzy matching like VS Code's suggest widget: the pattern's characters must
// appear in order; matches at the start of the word, at word boundaries
// (camelCase humps, after _ - . /) and in a row score higher.
namespace Fuzzy {

struct Match
{
	bool ok = false;
	int score = 0;
	QList<int> positions; // matched character indexes in the word
};

// firstAnywhere: the first character may match inside a word (the "contains" filter).
Match match(const QString &pattern, const QString &word, bool firstAnywhere = false);

} // namespace Fuzzy
