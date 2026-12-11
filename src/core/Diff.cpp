#include "core/Diff.h"

#include <QHash>

#include <vector>

namespace Diff {

namespace {

// Edit script between a[0..n) and b[0..m) as a list of matched index pairs.
QList<QPair<int, int>> matches(const std::vector<int> &a, const std::vector<int> &b)
{
	const int n = int(a.size());
	const int m = int(b.size());
	const int max = n + m;
	QList<QPair<int, int>> result;
	if (n == 0 || m == 0) {
		return result;
	}
	// Each step keeps only the diagonals it can reach (2d + 1), so memory grows
	// with the number of differences squared; very different inputs are treated
	// as fully replaced.
	const int limit = qMin(max, 3000);
	std::vector<int> v(size_t(2 * max + 3), 0);
	const auto at = [&v, max](int k) -> int & { return v[size_t(k + max + 1)]; };
	std::vector<std::vector<int>> trace;
	int found = -1;
	for (int d = 0; d <= limit && found < 0; ++d) {
		std::vector<int> snapshot(size_t(2 * d + 1));
		for (int k = -d; k <= d; ++k) {
			snapshot[size_t(k + d)] = at(k);
		}
		trace.push_back(std::move(snapshot));
		for (int k = -d; k <= d; k += 2) {
			int x = (k == -d || (k != d && at(k - 1) < at(k + 1))) ? at(k + 1) : at(k - 1) + 1;
			int y = x - k;
			while (x < n && y < m && a[size_t(x)] == b[size_t(y)]) {
				++x;
				++y;
			}
			at(k) = x;
			if (x >= n && y >= m) {
				found = d;
				break;
			}
		}
	}
	if (found < 0) {
		return result;
	}
	// Walk back through the snapshots collecting the diagonal (matching) moves.
	int x = n;
	int y = m;
	for (int d = found; d > 0; --d) {
		const std::vector<int> &prev = trace[size_t(d)];
		const auto prevAt = [&prev, d](int k) { return prev[size_t(k + d)]; };
		const int k = x - y;
		const int prevK = (k == -d || (k != d && prevAt(k - 1) < prevAt(k + 1))) ? k + 1 : k - 1;
		const int prevX = prevAt(prevK);
		const int prevY = prevX - prevK;
		while (x > prevX && y > prevY) {
			--x;
			--y;
			result.prepend(qMakePair(x, y));
		}
		x = prevX;
		y = prevY;
	}
	while (x > 0 && y > 0) {
		--x;
		--y;
		result.prepend(qMakePair(x, y));
	}
	return result;
}

} // namespace

QList<Hunk> lines(const QStringList &left, const QStringList &right, bool ignoreTrimWhitespace)
{
	// Lines become numbers so the algorithm compares ints.
	QHash<QString, int> ids;
	const auto idOf = [&](const QString &line) {
		const QString key = ignoreTrimWhitespace ? line.trimmed() : line;
		auto it = ids.find(key);
		if (it == ids.end()) {
			it = ids.insert(key, int(ids.size()));
		}
		return it.value();
	};
	// Common prefix and suffix are skipped up front; most diffs are small.
	int prefix = 0;
	while (prefix < left.size() && prefix < right.size() && idOf(left[prefix]) == idOf(right[prefix])) {
		++prefix;
	}
	int suffix = 0;
	while (suffix < left.size() - prefix && suffix < right.size() - prefix
		&& idOf(left[left.size() - 1 - suffix]) == idOf(right[right.size() - 1 - suffix])) {
		++suffix;
	}
	std::vector<int> a;
	std::vector<int> b;
	for (int i = prefix; i < left.size() - suffix; ++i) {
		a.push_back(idOf(left[i]));
	}
	for (int i = prefix; i < right.size() - suffix; ++i) {
		b.push_back(idOf(right[i]));
	}
	QList<QPair<int, int>> same = matches(a, b);
	same << qMakePair(int(a.size()), int(b.size())); // sentinel

	QList<Hunk> hunks;
	int x = 0;
	int y = 0;
	for (const auto &match : same) {
		if (match.first > x || match.second > y) {
			hunks << Hunk { prefix + x, match.first - x, prefix + y, match.second - y };
		}
		x = match.first + 1;
		y = match.second + 1;
	}
	return hunks;
}

int mapLine(const QList<Hunk> &hunks, int line, bool leftToRight)
{
	int delta = 0;
	for (const Hunk &h : hunks) {
		const int start = leftToRight ? h.leftStart : h.rightStart;
		const int count = leftToRight ? h.leftCount : h.rightCount;
		const int otherStart = leftToRight ? h.rightStart : h.leftStart;
		const int otherCount = leftToRight ? h.rightCount : h.leftCount;
		if (line < start) {
			break;
		}
		if (line < start + count) {
			return otherStart + qMin(line - start, qMax(0, otherCount - 1));
		}
		delta = (otherStart + otherCount) - (start + count);
	}
	return line + delta;
}

void changedSpan(const QString &left, const QString &right, int *start, int *leftEnd, int *rightEnd)
{
	int s = 0;
	while (s < left.size() && s < right.size() && left[s] == right[s]) {
		++s;
	}
	int l = int(left.size());
	int r = int(right.size());
	while (l > s && r > s && left[l - 1] == right[r - 1]) {
		--l;
		--r;
	}
	*start = s;
	*leftEnd = l;
	*rightEnd = r;
}

Edit revert(const QString &left, const QString &right, const Hunk &h)
{
	const QStringList r = right.split(QLatin1Char('\n'));
	const QString original = left.split(QLatin1Char('\n')).mid(h.leftStart, h.leftCount).join(QLatin1Char('\n'));
	// Offset of the start of line n of the right side (n may be one past the last line).
	const auto at = [&r](int n) {
		int pos = 0;
		for (int i = 0; i < n && i < r.size(); ++i) pos += int(r[i].size()) + 1;
		return pos;
	};
	if (h.rightCount > 0 && h.leftCount > 0) // replaced lines
		return { at(h.rightStart), at(h.rightStart + h.rightCount) - 1, original };
	if (h.rightCount > 0) { // added lines: drop them with one line break
		if (h.rightStart + h.rightCount < r.size()) return { at(h.rightStart), at(h.rightStart + h.rightCount), {} };
		return { qMax(0, at(h.rightStart) - 1), int(right.size()), {} };
	}
	if (h.rightStart < r.size()) return { at(h.rightStart), at(h.rightStart), original + QLatin1Char('\n') }; // removed lines
	return { int(right.size()), int(right.size()), QLatin1Char('\n') + original };
}

} // namespace Diff
