// UI designs › layout: anchors on resize, align, distribute, arrange, containers.
#include "studio/ui/UiDocument.h"

#include "studio/ui/UiDocumentInternal.h"

#include <QJsonArray>
#include <QSet>

#include <algorithm>
#include <cmath>

using namespace UiDocument::Internal;

namespace UiDocument {

void resizeScreen(Document &doc, int width, int height)
{
	width = qBound(64, width, 8192);
	height = qBound(64, height, 8192);
	const double dw = width - doc.width;
	const double dh = height - doc.height;
	for (Element &e : doc.elements) {
		QRectF &g = e.geometry;
		if (e.anchorX == QLatin1String("right")) {
			g.translate(dw, 0);
		} else if (e.anchorX == QLatin1String("center")) {
			g.translate(dw / 2, 0);
		} else if (e.anchorX == QLatin1String("stretch")) {
			g.setWidth(qMax(1.0, g.width() + dw));
		}
		if (e.anchorY == QLatin1String("bottom")) {
			g.translate(0, dh);
		} else if (e.anchorY == QLatin1String("center")) {
			g.translate(0, dh / 2);
		} else if (e.anchorY == QLatin1String("stretch")) {
			g.setHeight(qMax(1.0, g.height() + dh));
		}
	}
	doc.width = width;
	doc.height = height;
}

namespace {

QList<int> indexes(const Document &doc, const QStringList &ids)
{
	QList<int> out;
	for (int i = 0; i < doc.elements.size(); ++i) {
		if (ids.contains(doc.elements.at(i).id)) {
			out << i;
		}
	}
	return out;
}

} // namespace

void align(Document &doc, const QStringList &ids, Align how)
{
	const QList<int> list = indexes(doc, ids);
	if (list.isEmpty()) {
		return;
	}
	QRectF box(0, 0, doc.width, doc.height);
	if (list.size() > 1) {
		box = QRectF();
		for (int i : list) {
			box = box.isNull() ? doc.elements.at(i).geometry : box.united(doc.elements.at(i).geometry);
		}
	}
	for (int i : list) {
		QRectF &g = doc.elements[i].geometry;
		switch (how) {
		case Align::Left: g.moveLeft(box.left()); break;
		case Align::HCenter: g.moveLeft(box.center().x() - g.width() / 2); break;
		case Align::Right: g.moveRight(box.right()); break;
		case Align::Top: g.moveTop(box.top()); break;
		case Align::VCenter: g.moveTop(box.center().y() - g.height() / 2); break;
		case Align::Bottom: g.moveBottom(box.bottom()); break;
		}
	}
}

bool distribute(Document &doc, const QStringList &ids, bool horizontal)
{
	QList<int> list = indexes(doc, ids);
	if (list.size() < 3) {
		return false;
	}
	const auto start = [&](int i) { return horizontal ? doc.elements.at(i).geometry.left() : doc.elements.at(i).geometry.top(); };
	const auto size = [&](int i) { return horizontal ? doc.elements.at(i).geometry.width() : doc.elements.at(i).geometry.height(); };
	std::sort(list.begin(), list.end(), [&](int a, int b) { return start(a) < start(b); });
	double total = 0;
	for (int i : list) {
		total += size(i);
	}
	const double span = start(list.last()) + size(list.last()) - start(list.first());
	const double gap = (span - total) / (list.size() - 1);
	double at = start(list.first());
	for (int i : list) {
		QRectF &g = doc.elements[i].geometry;
		horizontal ? g.moveLeft(at) : g.moveTop(at);
		at += size(i) + gap;
	}
	return true;
}

void arrange(Document &doc, const QStringList &ids, Arrange how, double gap, int columns)
{
	QList<int> list = indexes(doc, ids);
	if (list.isEmpty()) {
		return;
	}
	// Reading order: top to bottom, then left to right.
	std::sort(list.begin(), list.end(), [&](int a, int b) {
		const QRectF ga = doc.elements.at(a).geometry;
		const QRectF gb = doc.elements.at(b).geometry;
		return qFuzzyCompare(ga.top() + 1, gb.top() + 1) ? ga.left() < gb.left() : ga.top() < gb.top();
	});
	double left = doc.elements.at(list.first()).geometry.left();
	double top = doc.elements.at(list.first()).geometry.top();
	for (int i : list) {
		left = qMin(left, doc.elements.at(i).geometry.left());
		top = qMin(top, doc.elements.at(i).geometry.top());
	}
	columns = how == Arrange::Row ? int(list.size()) : how == Arrange::Column ? 1 : qMax(1, columns);
	// Grid cells are as large as the largest element, so rows and columns line up.
	double cellW = 0;
	double cellH = 0;
	for (int i : list) {
		cellW = qMax(cellW, doc.elements.at(i).geometry.width());
		cellH = qMax(cellH, doc.elements.at(i).geometry.height());
	}
	double x = left;
	double y = top;
	for (int n = 0; n < list.size(); ++n) {
		QRectF &g = doc.elements[list.at(n)].geometry;
		const int col = n % columns;
		const int row = n / columns;
		if (how == Arrange::Grid) {
			g.moveTopLeft(QPointF(left + col * (cellW + gap), top + row * (cellH + gap)));
		} else {
			g.moveTopLeft(QPointF(x, y));
			(how == Arrange::Row ? x : y) += (how == Arrange::Row ? g.width() : g.height()) + gap;
		}
	}
}

QStringList descendants(const Document &doc, const QString &id)
{
	QStringList out;
	QStringList queue { id };
	while (!queue.isEmpty()) {
		const QString parent = queue.takeFirst();
		for (const Element &e : doc.elements) {
			if (e.parentId == parent && !out.contains(e.id) && e.id != id) {
				out << e.id;
				queue << e.id;
			}
		}
	}
	return out;
}

void layoutContainers(Document &doc)
{
	// Parents that are gone, or that would put an element inside itself, are dropped.
	for (Element &e : doc.elements) {
		if (e.parentId.isEmpty()) {
			continue;
		}
		QSet<QString> seen { e.id };
		QString p = e.parentId;
		while (!p.isEmpty()) {
			const int i = indexOfId(doc, p);
			if (i < 0 || seen.contains(p)) {
				e.parentId.clear();
				break;
			}
			seen.insert(p);
			p = doc.elements.at(i).parentId;
		}
	}
	// Outer containers first, so a nested container is placed before its own children.
	const auto depth = [&](const Element &e) {
		int d = 0;
		for (QString p = e.parentId; !p.isEmpty() && d < 1000; ++d) {
			p = doc.elements.at(indexOfId(doc, p)).parentId;
		}
		return d;
	};
	QList<int> containers;
	for (int i = 0; i < doc.elements.size(); ++i) {
		if (doc.elements.at(i).layout != QLatin1String("none")) {
			containers << i;
		}
	}
	std::stable_sort(containers.begin(), containers.end(), [&](int a, int b) { return depth(doc.elements.at(a)) < depth(doc.elements.at(b)); });
	for (int c : std::as_const(containers)) {
		const Element box = doc.elements.at(c);
		const QRectF inner = box.geometry.adjusted(box.padding, box.padding, -box.padding, -box.padding);
		double x = inner.left();
		double y = inner.top();
		double lineHeight = 0;
		for (int i = 0; i < doc.elements.size(); ++i) {
			Element &child = doc.elements[i];
			if (child.parentId != box.id) {
				continue;
			}
			const QSizeF size = child.geometry.size();
			if (box.layout == QLatin1String("wrap") && x > inner.left() && x + size.width() > inner.right()) {
				x = inner.left(); // next line
				y += lineHeight + box.gap;
				lineHeight = 0;
			}
			const QPointF from = child.geometry.topLeft();
			child.geometry.moveTopLeft(QPointF(x, y));
			// A container's own children travel with it.
			const QPointF delta = child.geometry.topLeft() - from;
			if (!delta.isNull()) {
				for (const QString &id : descendants(doc, child.id)) {
					doc.elements[indexOfId(doc, id)].geometry.translate(delta);
				}
			}
			if (box.layout == QLatin1String("column")) {
				y += size.height() + box.gap;
			} else {
				x += size.width() + box.gap;
				lineHeight = qMax(lineHeight, size.height());
			}
		}
	}
}

void moveBy(Document &doc, const QStringList &ids, QPointF delta)
{
	QSet<QString> moving;
	for (const QString &id : ids) {
		moving.insert(id);
		for (const QString &d : descendants(doc, id)) {
			moving.insert(d);
		}
	}
	for (Element &e : doc.elements) {
		if (moving.contains(e.id)) {
			e.geometry.translate(delta);
		}
	}
}

QString groupIntoContainer(Document &doc, const QStringList &ids, const QString &layout)
{
	QRectF bounds;
	int first = int(doc.elements.size());
	QString commonParent;
	bool sameParent = true;
	for (int i = 0; i < doc.elements.size(); ++i) {
		const Element &e = doc.elements.at(i);
		if (!ids.contains(e.id)) {
			continue;
		}
		bounds = bounds.isNull() ? e.geometry : bounds.united(e.geometry);
		first = qMin(first, i);
		if (commonParent.isEmpty() && i == first) {
			commonParent = e.parentId;
		}
		sameParent = sameParent && e.parentId == commonParent;
	}
	if (bounds.isNull()) {
		return QString();
	}
	Element box = make(Kind::Box, {}, int(doc.elements.size()) + 1);
	box.name = QStringLiteral("container %1").arg(doc.elements.size() + 1);
	box.layout = layout;
	box.geometry = bounds.adjusted(-box.padding, -box.padding, box.padding, box.padding);
	box.background = QColor(255, 255, 255, 0);
	box.border = QColor(0x99, 0x99, 0xa6);
	box.parentId = sameParent ? commonParent : QString();
	for (Element &e : doc.elements) {
		if (ids.contains(e.id)) {
			e.parentId = box.id;
		}
	}
	doc.elements.insert(first, box); // behind its children
	layoutContainers(doc);
	return box.id;
}

} // namespace UiDocument

QPointF UiDocument::smartSnap(const QRectF &moving, const QList<QRectF> &others, double tolerance, QList<QLineF> *guides)
{
	guides->clear();
	const double xs[3] = { moving.left(), moving.center().x(), moving.right() };
	const double ys[3] = { moving.top(), moving.center().y(), moving.bottom() };
	double bestX = tolerance + 1, bestY = tolerance + 1, dx = 0, dy = 0;
	for (const QRectF &o : others) {
		const double oxs[3] = { o.left(), o.center().x(), o.right() };
		const double oys[3] = { o.top(), o.center().y(), o.bottom() };
		for (double a : xs) {
			for (double b : oxs) {
				if (std::abs(b - a) < bestX) { bestX = std::abs(b - a); dx = b - a; }
			}
		}
		for (double a : ys) {
			for (double b : oys) {
				if (std::abs(b - a) < bestY) { bestY = std::abs(b - a); dy = b - a; }
			}
		}
	}
	const QPointF shift(bestX <= tolerance ? dx : 0, bestY <= tolerance ? dy : 0);
	const QRectF moved = moving.translated(shift);
	// a line for every edge or centre that now meets, spanning both boxes
	for (const QRectF &o : others) {
		for (double a : { moved.left(), moved.center().x(), moved.right() }) {
			for (double b : { o.left(), o.center().x(), o.right() }) {
				if (bestX <= tolerance && std::abs(a - b) < 0.01) guides->append(QLineF(a, std::min(moved.top(), o.top()), a, std::max(moved.bottom(), o.bottom())));
			}
		}
		for (double a : { moved.top(), moved.center().y(), moved.bottom() }) {
			for (double b : { o.top(), o.center().y(), o.bottom() }) {
				if (bestY <= tolerance && std::abs(a - b) < 0.01) guides->append(QLineF(std::min(moved.left(), o.left()), a, std::max(moved.right(), o.right()), a));
			}
		}
	}
	return shift;
}

QJsonObject UiDocument::elementStyle(const Element &e)
{
	static const char *keys[] = { "background", "gradientTo", "gradientAngle", "borderColor", "borderWidth", "radius", "color", "fontFamily", "fontSize", "fontWeight",
		"align", "shadowBlur", "shadowY", "shadowColor", "opacity" };
	const QJsonObject all = elementToJson(e);
	QJsonObject style;
	for (const char *k : keys) {
		if (all.contains(QLatin1String(k))) style.insert(QLatin1String(k), all.value(QLatin1String(k)));
	}
	return style;
}

bool UiDocument::pasteStyle(Document &doc, const QStringList &ids, const QJsonObject &style, QString *error)
{
	QJsonArray updates;
	for (const QString &id : ids) {
		QJsonObject u = style;
		u.insert(QStringLiteral("id"), id);
		updates.append(u);
	}
	QStringList summary;
	return applyChanges(doc, QJsonObject { { QStringLiteral("update"), updates } }, &summary, error);
}
