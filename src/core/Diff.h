#pragma once

#include <QList>
#include <QStringList>

// Line diff (Myers' O(ND) algorithm) for the diff editor.
namespace Diff {

// A changed region: lines [leftStart, leftStart + leftCount) were replaced by
// [rightStart, rightStart + rightCount). A count of 0 is a pure insert/delete.
struct Hunk
{
	int leftStart = 0;
	int leftCount = 0;
	int rightStart = 0;
	int rightCount = 0;
};

QList<Hunk> lines(const QStringList &left, const QStringList &right, bool ignoreTrimWhitespace = false);

// Maps a line of the left side to the matching line of the right side (and back).
int mapLine(const QList<Hunk> &hunks, int line, bool leftToRight);

// The differing middle of two lines: [start, leftEnd) and [start, rightEnd).
void changedSpan(const QString &left, const QString &right, int *start, int *leftEnd, int *rightEnd);

} // namespace Diff
