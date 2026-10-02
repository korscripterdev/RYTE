#include "editor/Fuzzy.h"

#include <QVarLengthArray>

namespace Fuzzy {

namespace {

bool isBoundary(const QString &word, int j)
{
	if (j == 0) {
		return true;
	}
	const QChar prev = word.at(j - 1);
	const QChar cur = word.at(j);
	if (!prev.isLetterOrNumber()) {
		return true;
	}
	if (cur.isUpper() && prev.isLower()) {
		return true; // camelCase hump
	}
	return cur.isDigit() != prev.isDigit();
}

} // namespace

Match match(const QString &pattern, const QString &word, bool firstAnywhere)
{
	Match result;
	const int n = int(pattern.size());
	const int m = int(qMin<qsizetype>(word.size(), 160));
	if (n == 0) {
		result.ok = true;
		return result;
	}
	if (n > m) {
		return result;
	}
	constexpr int None = -1000000;
	// best[i][j]: best score with pattern[i] matched at word[j]; from[i][j]: where pattern[i-1] matched.
	QVarLengthArray<int, 2048> best(n * m);
	QVarLengthArray<int, 2048> from(n * m);
	QVarLengthArray<bool, 160> boundary(m);
	for (int j = 0; j < m; ++j) {
		boundary[j] = isBoundary(word, j);
	}
	for (int i = 0; i < n; ++i) {
		const QChar pc = pattern.at(i);
		const QChar pl = pc.toLower();
		// Running maximum of best[i-1][0 .. j-2] (a gap before j).
		int runMax = None;
		int runFrom = -1;
		for (int j = 0; j < m; ++j) {
			int &cell = best[i * m + j];
			cell = None;
			from[i * m + j] = -1;
			if (i > 0 && j >= 2 && best[(i - 1) * m + j - 2] > runMax) {
				runMax = best[(i - 1) * m + j - 2];
				runFrom = j - 2;
			}
			const QChar wc = word.at(j);
			if (wc.toLower() != pl) {
				continue;
			}
			int bonus = 1;
			if (wc == pc) {
				bonus += 1;
			}
			if (j == 0) {
				bonus += 8;
			} else if (boundary[j]) {
				bonus += 6;
			}
			if (i == 0) {
				if (!firstAnywhere && !boundary[j]) {
					continue; // the first character has to start a word part
				}
				cell = bonus - (j > 0 ? 2 : 0);
				continue;
			}
			// Right after the previous character, or after a gap.
			const int consecutive = j >= 1 ? best[(i - 1) * m + j - 1] : None;
			if (consecutive > None) {
				cell = consecutive + bonus + 5;
				from[i * m + j] = j - 1;
			}
			if (runMax > None && runMax + bonus - 1 > cell) {
				cell = runMax + bonus - 1;
				from[i * m + j] = runFrom;
			}
		}
	}
	int bestJ = -1;
	int bestScore = None;
	for (int j = 0; j < m; ++j) {
		if (best[(n - 1) * m + j] > bestScore) {
			bestScore = best[(n - 1) * m + j];
			bestJ = j;
		}
	}
	if (bestJ < 0 || bestScore <= None) {
		return result;
	}
	result.ok = true;
	result.score = bestScore;
	result.positions.resize(n);
	for (int i = n - 1, j = bestJ; i >= 0; --i) {
		result.positions[i] = j;
		j = from[i * m + j];
	}
	if (word.startsWith(pattern, Qt::CaseInsensitive)) {
		result.score += 10;
		if (word.size() == pattern.size()) {
			result.score += 20;
		}
	}
	return result;
}

} // namespace Fuzzy
