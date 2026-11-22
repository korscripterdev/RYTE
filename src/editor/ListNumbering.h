#pragma once

// Numbered items in text: find the lists (1. 2. 3., a) b) c), (i) (ii), 가. 나., ① ②, 1번 2번) and
// renumber them after an item was deleted or moved, check them, change their style or reverse them.
//
// Only list markers change, never the rest of a line. In code, only lines that are comments, or whose
// first string literal starts with a marker (print("2. ...")), take part, so code itself is never touched.
#include <QList>
#include <QString>
#include <QStringList>

namespace ListNumbering {

enum class Kind { Decimal, LowerAlpha, UpperAlpha, LowerRoman, UpperRoman, Korean, Circled };
enum class Punct { Dot, Paren, BothParens, Beon, None }; // 1.  1)  (1)  1번  ①

struct Style
{
	Kind kind = Kind::Decimal;
	Punct punct = Punct::Dot;
};

// What the text is: Markdown and plain text use every line; code only comments and string literals.
enum class Mode { Prose, Code };

struct Item
{
	int line = 0;   // index in the lines given
	int indent = 0; // column of the marker (nesting)
	int value = 0;  // 1-based number the marker stands for
	int start = 0;  // marker position in the line
	int length = 0; // marker length (without the space after it)
	Style style;
};

// A run of items at one nesting level that belong together.
struct List
{
	QList<Item> items;
};

QList<List> lists(const QStringList &lines, Mode mode);

struct Result
{
	QStringList lines;
	int changed = 0; // markers rewritten
};

// From 1, or from the first item's number. Lists of one item are left alone unless `includeSingle`.
Result renumber(const QStringList &lines, Mode mode, bool fromOne, bool includeSingle = false);
// Every list in the given style, numbers kept.
Result restyle(const QStringList &lines, Mode mode, Style style);
// Items (with their continuation lines) in reverse order, renumbered from the first number.
Result reverse(const QStringList &lines, Mode mode);
// Skipped, repeated or out-of-order numbers, and lists that don't start at 1.
struct Problem
{
	int line = 0;     // index in the lines given
	QString found;    // "3."
	QString expected; // "2."
	bool start = false; // the first item of a list that starts elsewhere than 1
};
QList<Problem> check(const QStringList &lines, Mode mode);

QString marker(int value, Style style); // "3.", "c)", "(iii)", "다.", "③", "3번"
Mode modeFor(const QString &languageId);

} // namespace ListNumbering
