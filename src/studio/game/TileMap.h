#pragma once

// Painting a tilemap component's `map`: rows of characters (split by new lines or |), where
// `.` and space are empty and the entity is the top-left corner. Also the "char:value" lists
// (`colors`, `tiles`) and the `solid` characters.

#include <QHash>
#include <QPoint>
#include <QSet>
#include <QString>
#include <QStringList>

namespace TileMap {

inline QStringList rows(const QString &map)
{
	return map.isEmpty() ? QStringList() : map.split(map.contains(QLatin1Char('\n')) ? QStringLiteral("\n") : QStringLiteral("|"));
}

inline bool empty(QChar c) { return c == QLatin1Char('.') || c == QLatin1Char(' '); }

inline QChar at(const QStringList &r, int col, int row)
{
	return row >= 0 && row < r.size() && col >= 0 && col < r[row].size() && !empty(r[row][col]) ? r[row][col] : QLatin1Char('.');
}

inline QSize extent(const QStringList &r)
{
	int w = 0;
	for (const QString &s : r) w = qMax(w, int(s.size()));
	return QSize(w, int(r.size()));
}

// Writes rows back with the separator the map used; empty cells at row ends and empty rows at the end go.
inline QString join(QStringList r, const QString &original)
{
	for (QString &s : r) {
		while (!s.isEmpty() && empty(s.back())) s.chop(1);
	}
	while (!r.isEmpty() && r.back().isEmpty()) r.removeLast();
	return r.join(original.contains(QLatin1Char('\n')) ? QStringLiteral("\n") : QStringLiteral("|"));
}

inline void put(QStringList &r, int col, int row, QChar c)
{
	while (r.size() <= row) r.append(QString());
	if (r[row].size() <= col) r[row] += QString(col + 1 - r[row].size(), QLatin1Char('.'));
	r[row][col] = c;
}

// Sets one cell ('.' erases). Cells left of or above the map's corner are ignored.
inline QString paint(const QString &map, int col, int row, QChar c)
{
	if (col < 0 || row < 0) return map;
	QStringList r = rows(map);
	put(r, col, row, c);
	return join(r, map);
}

// Flood-fills the cells joined to (col, row) that hold the same character, inside the map's
// current extent (a click outside it sets one cell).
inline QString fill(const QString &map, int col, int row, QChar c)
{
	QStringList r = rows(map);
	const QSize size = extent(r);
	if (col < 0 || row < 0 || col >= size.width() || row >= size.height()) return paint(map, col, row, c);
	const QChar from = at(r, col, row);
	if (from == (empty(c) ? QLatin1Char('.') : c)) return map;
	QList<QPoint> todo { { col, row } };
	while (!todo.isEmpty()) {
		const QPoint p = todo.takeLast();
		if (p.x() < 0 || p.y() < 0 || p.x() >= size.width() || p.y() >= size.height() || at(r, p.x(), p.y()) != from) continue;
		put(r, p.x(), p.y(), c);
		todo << QPoint(p.x() + 1, p.y()) << QPoint(p.x() - 1, p.y()) << QPoint(p.x(), p.y() + 1) << QPoint(p.x(), p.y() - 1);
	}
	return join(r, map);
}

// "#:#6b4f3a =:3" → { '#': "#6b4f3a", '=': "3" }, in the order written.
inline QList<QPair<QChar, QString>> pairs(const QString &spec)
{
	QList<QPair<QChar, QString>> out;
	for (const QString &p : spec.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
		if (p.size() > 2 && p[1] == QLatin1Char(':')) out.append({ p[0], p.mid(2) });
	}
	return out;
}

inline QString setPair(const QString &spec, QChar c, const QString &value)
{
	QStringList out;
	bool done = false;
	for (const auto &[k, v] : pairs(spec)) {
		if (k == c) {
			if (!value.isEmpty()) out << QString(k) + QLatin1Char(':') + value;
			done = true;
		} else {
			out << QString(k) + QLatin1Char(':') + v;
		}
	}
	if (!done && !value.isEmpty()) out << QString(c) + QLatin1Char(':') + value;
	return out.join(QLatin1Char(' '));
}

// A character no tile uses yet (the map, the colours and the tileset list all count).
inline QChar freeChar(const QString &map, const QString &colors, const QString &tiles)
{
	static const QString candidates = QStringLiteral("#=+*%@&$ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!?^~");
	for (QChar c : candidates) {
		bool used = map.contains(c);
		for (const auto &p : pairs(colors) + pairs(tiles)) used = used || p.first == c;
		if (!used) return c;
	}
	return QChar();
}

} // namespace TileMap
