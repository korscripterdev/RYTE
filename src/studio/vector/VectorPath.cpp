#include "studio/vector/VectorPath.h"

#include <QDomElement>
#include <QRegularExpression>
#include <QtMath>

namespace VectorPath {

namespace {

// Path data numbers: "1.5.5" is 1.5 and .5, "-1-2" is -1 and -2, flags may be packed ("a1 1 0 01 5 5").
struct Reader
{
	const QString &s;
	int i = 0;

	void skip()
	{
		while (i < s.size() && (s[i].isSpace() || s[i] == QLatin1Char(','))) {
			++i;
		}
	}
	bool atEnd()
	{
		skip();
		return i >= s.size();
	}
	bool atNumber()
	{
		skip();
		return i < s.size() && (s[i].isDigit() || s[i] == QLatin1Char('-') || s[i] == QLatin1Char('+') || s[i] == QLatin1Char('.'));
	}
	bool number(double *out)
	{
		skip();
		const int start = i;
		if (i < s.size() && (s[i] == QLatin1Char('-') || s[i] == QLatin1Char('+'))) {
			++i;
		}
		bool digits = false, dot = false;
		while (i < s.size() && (s[i].isDigit() || (s[i] == QLatin1Char('.') && !dot))) {
			dot = dot || s[i] == QLatin1Char('.');
			digits = digits || s[i].isDigit();
			++i;
		}
		if (digits && i < s.size() && (s[i] == QLatin1Char('e') || s[i] == QLatin1Char('E'))) {
			int j = i + 1;
			if (j < s.size() && (s[j] == QLatin1Char('-') || s[j] == QLatin1Char('+'))) {
				++j;
			}
			if (j < s.size() && s[j].isDigit()) {
				i = j;
				while (i < s.size() && s[i].isDigit()) {
					++i;
				}
			}
		}
		bool ok = false;
		*out = s.mid(start, i - start).toDouble(&ok);
		return digits && ok;
	}
	bool flag(bool *out)
	{
		skip();
		if (i < s.size() && (s[i] == QLatin1Char('0') || s[i] == QLatin1Char('1'))) {
			*out = s[i++] == QLatin1Char('1');
			return true;
		}
		return false;
	}
	bool point(QPointF *out)
	{
		double x = 0, y = 0;
		if (!number(&x) || !number(&y)) {
			return false;
		}
		*out = QPointF(x, y);
		return true;
	}
};

double angle(const QPointF &u, const QPointF &v)
{
	return std::atan2(u.x() * v.y() - u.y() * v.x(), u.x() * v.x() + u.y() * v.y());
}

// SVG arc (endpoint form) as cubic curves of at most 90° each (SVG 1.1, appendix F.6).
void arcToCubic(Path &out, const QPointF &from, double rx, double ry, double rotation, bool large, bool sweep, const QPointF &to)
{
	if (from == to) {
		return;
	}
	rx = std::abs(rx);
	ry = std::abs(ry);
	if (rx == 0 || ry == 0) {
		out << Seg { 'L', {}, {}, to };
		return;
	}
	const double phi = qDegreesToRadians(rotation);
	const double cs = std::cos(phi), sn = std::sin(phi);
	const double dx2 = (from.x() - to.x()) / 2, dy2 = (from.y() - to.y()) / 2;
	const double x1 = cs * dx2 + sn * dy2, y1 = -sn * dx2 + cs * dy2;
	const double lambda = x1 * x1 / (rx * rx) + y1 * y1 / (ry * ry);
	if (lambda > 1) {
		rx *= std::sqrt(lambda);
		ry *= std::sqrt(lambda);
	}
	const double num = rx * rx * ry * ry - rx * rx * y1 * y1 - ry * ry * x1 * x1;
	const double den = rx * rx * y1 * y1 + ry * ry * x1 * x1;
	const double coef = (large == sweep ? -1 : 1) * std::sqrt(qMax(0.0, num / den));
	const double cxp = coef * rx * y1 / ry, cyp = -coef * ry * x1 / rx;
	const double cx = cs * cxp - sn * cyp + (from.x() + to.x()) / 2, cy = sn * cxp + cs * cyp + (from.y() + to.y()) / 2;
	const double theta1 = angle({ 1, 0 }, { (x1 - cxp) / rx, (y1 - cyp) / ry });
	double dtheta = angle({ (x1 - cxp) / rx, (y1 - cyp) / ry }, { (-x1 - cxp) / rx, (-y1 - cyp) / ry });
	if (!sweep && dtheta > 0) {
		dtheta -= 2 * M_PI;
	} else if (sweep && dtheta < 0) {
		dtheta += 2 * M_PI;
	}
	const int n = qMax(1, int(std::ceil(std::abs(dtheta) / (M_PI / 2) - 1e-9)));
	const double delta = dtheta / n;
	const double k = 4.0 / 3.0 * std::tan(delta / 4);
	const auto at = [&](double t) { return QPointF(cx + rx * std::cos(t) * cs - ry * std::sin(t) * sn, cy + rx * std::cos(t) * sn + ry * std::sin(t) * cs); };
	const auto slope = [&](double t) { return QPointF(-rx * std::sin(t) * cs - ry * std::cos(t) * sn, -rx * std::sin(t) * sn + ry * std::cos(t) * cs); };
	for (int i = 0; i < n; ++i) {
		const double t1 = theta1 + i * delta, t2 = t1 + delta;
		out << Seg { 'C', at(t1) + k * slope(t1), at(t2) - k * slope(t2), i == n - 1 ? to : at(t2) };
	}
}

QString num(double v)
{
	const double r = std::round(v * 1000) / 1000;
	return QString::number(r == 0 ? 0.0 : r, 'g', 12);
}

QString pt(const QPointF &p)
{
	return num(p.x()) + QLatin1Char(',') + num(p.y());
}

double attr(const QDomElement &e, const char *name, double fallback = 0)
{
	QString v = e.attribute(QLatin1String(name)).trimmed();
	v.remove(QStringLiteral("px"));
	bool ok = false;
	const double d = v.toDouble(&ok);
	return ok ? d : fallback;
}

} // namespace

Path fromPainterPath(const QPainterPath &pp)
{
	Path out;
	int start = -1;
	const auto close = [&] {
		if (start >= 0 && out.size() - start > 1 && out.last().p == out[start].p) {
			out << Seg { 'Z', {}, {}, out[start].p };
		}
	};
	for (int i = 0; i < pp.elementCount(); ++i) {
		const QPainterPath::Element e = pp.elementAt(i);
		if (e.isMoveTo()) {
			close();
			start = int(out.size());
			out << Seg { 'M', {}, {}, e };
		} else if (e.isLineTo()) {
			out << Seg { 'L', {}, {}, e };
		} else if (e.isCurveTo() && i + 2 < pp.elementCount()) {
			out << Seg { 'C', e, pp.elementAt(i + 1), pp.elementAt(i + 2) };
			i += 2;
		}
	}
	close();
	return out;
}

namespace {

QTransform viewport(const QDomElement &svg)
{
	const double x = attr(svg, "x"), y = attr(svg, "y");
	const QTransform shift = QTransform::fromTranslate(x, y);
	const QString wText = svg.attribute(QStringLiteral("width")), hText = svg.attribute(QStringLiteral("height"));
	static const QRegularExpression sep(QStringLiteral("[\\s,]+"));
	const QStringList vb = svg.attribute(QStringLiteral("viewBox")).trimmed().split(sep, Qt::SkipEmptyParts);
	const double w = attr(svg, "width", -1), h = attr(svg, "height", -1);
	if (vb.size() != 4 || w <= 0 || h <= 0 || wText.contains(QLatin1Char('%')) || hText.contains(QLatin1Char('%'))) {
		return shift; // shortcut: percentage sizes need the parent viewport; only the offset is followed
	}
	const QRectF box(vb[0].toDouble(), vb[1].toDouble(), vb[2].toDouble(), vb[3].toDouble());
	if (box.width() <= 0 || box.height() <= 0) {
		return shift;
	}
	const QString par = svg.attribute(QStringLiteral("preserveAspectRatio"));
	double sx = w / box.width(), sy = h / box.height(), ox = x, oy = y;
	if (!par.startsWith(QLatin1String("none"))) {
		sx = sy = par.contains(QLatin1String("slice")) ? qMax(sx, sy) : qMin(sx, sy);
		const double ax = par.contains(QLatin1String("xMin")) ? 0 : par.contains(QLatin1String("xMax")) ? 1 : 0.5;
		const double ay = par.contains(QLatin1String("YMin")) ? 0 : par.contains(QLatin1String("YMax")) ? 1 : 0.5;
		ox += (w - box.width() * sx) * ax;
		oy += (h - box.height() * sy) * ay;
	}
	return QTransform::fromTranslate(-box.x(), -box.y()) * QTransform::fromScale(sx, sy) * QTransform::fromTranslate(ox, oy);
}

} // namespace

namespace {

// The direct children of a <text>, grouped into lines.
QList<QList<QDomNode>> lineNodes(const QDomElement &text)
{
	QList<QList<QDomNode>> lines;
	for (QDomNode n = text.firstChild(); !n.isNull(); n = n.nextSibling()) {
		const QDomElement e = n.toElement();
		const bool tspan = !e.isNull() && e.tagName() == QLatin1String("tspan");
		if (!tspan && !n.isText()) {
			continue;
		}
		if (n.isText() && n.nodeValue().trimmed().isEmpty() && (lines.isEmpty() || n.nextSibling().isNull() || n.nextSibling().toElement().hasAttribute(QStringLiteral("dy"))
				|| n.nextSibling().toElement().hasAttribute(QStringLiteral("y")))) {
			continue; // indentation between line tspans
		}
		const bool newLine = tspan && (e.hasAttribute(QStringLiteral("dy")) || e.hasAttribute(QStringLiteral("y")));
		if (lines.isEmpty() || (newLine && !lines.last().isEmpty())) {
			lines.append(QList<QDomNode>());
		}
		lines.last() << n;
	}
	return lines;
}

QString nodeText(const QDomNode &n)
{
	return n.isText() ? n.nodeValue() : n.toElement().text();
}

void setNodeText(QDomNode n, const QString &value)
{
	if (n.isText()) {
		n.setNodeValue(value);
		return;
	}
	while (!n.firstChild().isNull()) {
		n.removeChild(n.firstChild());
	}
	n.appendChild(n.ownerDocument().createTextNode(value));
}

} // namespace

QString textLines(const QDomElement &text)
{
	QStringList out;
	for (const QList<QDomNode> &line : lineNodes(text)) {
		QString s;
		for (const QDomNode &n : line) {
			s += nodeText(n);
		}
		out << s.simplified();
	}
	return out.join(QLatin1Char('\n'));
}

void setTextLines(QDomElement &text, const QString &value)
{
	const QStringList wanted = value.split(QLatin1Char('\n'));
	QList<QList<QDomNode>> lines = lineNodes(text);
	if (lines.isEmpty()) {
		lines.append({ text.appendChild(text.ownerDocument().createTextNode(QString())) });
	}
	for (int i = 0; i < wanted.size(); ++i) {
		if (i < lines.size()) {
			QString now;
			for (const QDomNode &n : lines[i]) {
				now += nodeText(n);
			}
			if (now.simplified() == wanted[i].simplified()) {
				continue; // untouched: every run keeps its style
			}
			setNodeText(lines[i].first(), wanted[i]); // shortcut: a changed line keeps only its first run's style
			for (int k = 1; k < lines[i].size(); ++k) {
				text.removeChild(lines[i][k]);
			}
			lines[i] = { lines[i].first() };
			continue;
		}
		// A new line under the last one, styled like it.
		const QDomElement above = lines.last().first().toElement();
		QDomElement line = text.ownerDocument().createElement(QStringLiteral("tspan"));
		if (!above.isNull() && above.tagName() == QLatin1String("tspan")) {
			const QDomNamedNodeMap attrs = above.attributes();
			for (int a = 0; a < attrs.count(); ++a) {
				line.setAttribute(attrs.item(a).toAttr().name(), attrs.item(a).toAttr().value());
			}
			line.removeAttribute(QStringLiteral("y"));
			line.removeAttribute(QStringLiteral("id"));
		}
		if (!line.hasAttribute(QStringLiteral("x"))) {
			line.setAttribute(QStringLiteral("x"), text.attribute(QStringLiteral("x"), QStringLiteral("0")).section(QLatin1Char(' '), 0, 0));
		}
		line.setAttribute(QStringLiteral("dy"), QStringLiteral("1.2em"));
		line.appendChild(text.ownerDocument().createTextNode(wanted[i]));
		text.appendChild(line);
		lines.append({ line });
	}
	for (int i = int(wanted.size()); i < lines.size(); ++i) {
		for (const QDomNode &n : lines[i]) {
			text.removeChild(n);
		}
	}
}

QTransform elementTransform(const QDomElement &e)
{
	QTransform t;
	const QDomElement root = e.ownerDocument().documentElement();
	for (QDomElement n = e; !n.isNull() && n != root; n = n.parentNode().toElement()) {
		t = t * parseTransform(n.attribute(QStringLiteral("transform")));
		if (n.tagName() == QLatin1String("svg")) {
			t = t * viewport(n);
		}
	}
	return t;
}

Path parse(const QString &d, bool *ok)
{
	Path out;
	Reader r { d };
	QPointF cur, start, lastC2, lastQ;
	char prev = 0;
	QChar cmd;
	bool good = true;
	while (good && !r.atEnd()) {
		if (r.s[r.i].isLetter()) {
			cmd = r.s[r.i++];
		} else if (cmd.isNull() || cmd.toUpper() == QLatin1Char('Z')) {
			good = false; // numbers with no command
			break;
		}
		const bool rel = cmd.isLower();
		const char c = char(cmd.toUpper().toLatin1());
		const QPointF base = rel ? cur : QPointF();
		QPointF a, b, p;
		double x = 0;
		switch (c) {
		case 'Z':
			out << Seg { 'Z', {}, {}, start };
			cur = start;
			break;
		case 'M':
			if (!(good = r.point(&p))) {
				break;
			}
			cur = start = base + p;
			out << Seg { 'M', {}, {}, cur };
			cmd = rel ? QLatin1Char('l') : QLatin1Char('L'); // further pairs are lines
			break;
		case 'L':
			if ((good = r.point(&p))) {
				cur = base + p;
				out << Seg { 'L', {}, {}, cur };
			}
			break;
		case 'H':
		case 'V':
			if ((good = r.number(&x))) {
				cur = c == 'H' ? QPointF(rel ? cur.x() + x : x, cur.y()) : QPointF(cur.x(), rel ? cur.y() + x : x);
				out << Seg { 'L', {}, {}, cur };
			}
			break;
		case 'C':
		case 'S':
			if (c == 'C') {
				good = r.point(&a) && r.point(&b) && r.point(&p);
				a += base;
			} else {
				good = r.point(&b) && r.point(&p);
				a = (prev == 'C' || prev == 'S') ? 2 * cur - lastC2 : cur;
			}
			if (good) {
				lastC2 = base + b;
				cur = base + p;
				out << Seg { 'C', a, lastC2, cur };
			}
			break;
		case 'Q':
		case 'T':
			if (c == 'Q') {
				good = r.point(&a) && r.point(&p);
				a += base;
			} else {
				good = r.point(&p);
				a = (prev == 'Q' || prev == 'T') ? 2 * cur - lastQ : cur;
			}
			if (good) {
				lastQ = a;
				cur = base + p;
				out << Seg { 'Q', a, {}, cur };
			}
			break;
		case 'A': {
			double rx = 0, ry = 0, rot = 0;
			bool large = false, sweep = false;
			if ((good = r.number(&rx) && r.number(&ry) && r.number(&rot) && r.flag(&large) && r.flag(&sweep) && r.point(&p))) {
				arcToCubic(out, cur, rx, ry, rot, large, sweep, base + p);
				cur = base + p;
			}
			break;
		}
		default:
			good = false;
		}
		prev = c;
	}
	if (ok) {
		*ok = good && (out.isEmpty() || out.first().op == 'M');
	}
	return good ? out : Path();
}

QString write(const Path &path)
{
	QStringList parts;
	for (const Seg &s : path) {
		switch (s.op) {
		case 'M': parts << QLatin1Char('M') + pt(s.p); break;
		case 'L': parts << QLatin1Char('L') + pt(s.p); break;
		case 'Q': parts << QLatin1Char('Q') + pt(s.c1) + QLatin1Char(' ') + pt(s.p); break;
		case 'C': parts << QLatin1Char('C') + pt(s.c1) + QLatin1Char(' ') + pt(s.c2) + QLatin1Char(' ') + pt(s.p); break;
		case 'Z': parts << QStringLiteral("Z"); break;
		}
	}
	return parts.join(QLatin1Char(' '));
}

QPainterPath painterPath(const Path &path)
{
	QPainterPath pp;
	for (const Seg &s : path) {
		switch (s.op) {
		case 'M': pp.moveTo(s.p); break;
		case 'L': pp.lineTo(s.p); break;
		case 'Q': pp.quadTo(s.c1, s.p); break;
		case 'C': pp.cubicTo(s.c1, s.c2, s.p); break;
		case 'Z': pp.closeSubpath(); break;
		}
	}
	return pp;
}

QTransform parseTransform(const QString &text)
{
	static const QRegularExpression item(QStringLiteral("(matrix|translate|scale|rotate|skewX|skewY)\\s*\\(([^)]*)\\)"));
	static const QRegularExpression sep(QStringLiteral("[\\s,]+"));
	QTransform total;
	for (auto it = item.globalMatch(text); it.hasNext();) {
		const QRegularExpressionMatch m = it.next();
		QList<double> v;
		for (const QString &n : m.captured(2).trimmed().split(sep, Qt::SkipEmptyParts)) {
			v << n.toDouble();
		}
		const QString name = m.captured(1);
		QTransform t;
		if (name == QLatin1String("matrix") && v.size() == 6) {
			t = QTransform(v[0], v[1], v[2], v[3], v[4], v[5]);
		} else if (name == QLatin1String("translate") && !v.isEmpty()) {
			t = QTransform::fromTranslate(v[0], v.value(1));
		} else if (name == QLatin1String("scale") && !v.isEmpty()) {
			t = QTransform::fromScale(v[0], v.size() > 1 ? v[1] : v[0]);
		} else if (name == QLatin1String("rotate") && !v.isEmpty()) {
			const QPointF c(v.value(1), v.value(2));
			t = QTransform::fromTranslate(-c.x(), -c.y()) * QTransform().rotate(v[0]) * QTransform::fromTranslate(c.x(), c.y());
		} else if (name == QLatin1String("skewX") && !v.isEmpty()) {
			t = QTransform(1, 0, std::tan(qDegreesToRadians(v[0])), 1, 0, 0);
		} else if (name == QLatin1String("skewY") && !v.isEmpty()) {
			t = QTransform(1, std::tan(qDegreesToRadians(v[0])), 0, 1, 0, 0);
		}
		total = t * total; // "A B": B applies first
	}
	return total;
}

bool isShape(const QString &tag)
{
	static const QStringList shapes { QStringLiteral("path"), QStringLiteral("rect"), QStringLiteral("circle"), QStringLiteral("ellipse"), QStringLiteral("line"),
		QStringLiteral("polyline"), QStringLiteral("polygon") };
	return shapes.contains(tag);
}

QStringList geometryAttributes(const QString &tag)
{
	if (tag == QLatin1String("rect")) {
		return { QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("width"), QStringLiteral("height"), QStringLiteral("rx"), QStringLiteral("ry") };
	}
	if (tag == QLatin1String("circle")) {
		return { QStringLiteral("cx"), QStringLiteral("cy"), QStringLiteral("r") };
	}
	if (tag == QLatin1String("ellipse")) {
		return { QStringLiteral("cx"), QStringLiteral("cy"), QStringLiteral("rx"), QStringLiteral("ry") };
	}
	if (tag == QLatin1String("line")) {
		return { QStringLiteral("x1"), QStringLiteral("y1"), QStringLiteral("x2"), QStringLiteral("y2") };
	}
	if (tag == QLatin1String("polyline") || tag == QLatin1String("polygon")) {
		return { QStringLiteral("points") };
	}
	return { QStringLiteral("d") };
}

bool fromShape(const QDomElement &e, Path *out)
{
	const QString tag = e.tagName();
	QPainterPath pp;
	if (tag == QLatin1String("path")) {
		bool ok = false;
		*out = parse(e.attribute(QStringLiteral("d")), &ok);
		return ok;
	}
	if (tag == QLatin1String("rect")) {
		const QRectF r(attr(e, "x"), attr(e, "y"), attr(e, "width"), attr(e, "height"));
		double rx = attr(e, "rx", -1), ry = attr(e, "ry", -1);
		rx = rx < 0 ? qMax(0.0, ry) : rx;
		ry = ry < 0 ? rx : ry;
		if (rx > 0 || ry > 0) {
			pp.addRoundedRect(r, qMin(rx, r.width() / 2), qMin(ry, r.height() / 2));
		} else {
			pp.addRect(r);
		}
		*out = fromPainterPath(pp);
		return true;
	}
	if (tag == QLatin1String("circle") || tag == QLatin1String("ellipse")) {
		const double rx = tag == QLatin1String("circle") ? attr(e, "r") : attr(e, "rx");
		const double ry = tag == QLatin1String("circle") ? attr(e, "r") : attr(e, "ry");
		pp.addEllipse(QPointF(attr(e, "cx"), attr(e, "cy")), rx, ry);
		*out = fromPainterPath(pp);
		return true;
	}
	if (tag == QLatin1String("line")) {
		*out = { Seg { 'M', {}, {}, QPointF(attr(e, "x1"), attr(e, "y1")) }, Seg { 'L', {}, {}, QPointF(attr(e, "x2"), attr(e, "y2")) } };
		return true;
	}
	if (tag == QLatin1String("polyline") || tag == QLatin1String("polygon")) {
		Reader r { e.attribute(QStringLiteral("points")) };
		Path p;
		QPointF q;
		while (r.atNumber() && r.point(&q)) {
			p << Seg { p.isEmpty() ? 'M' : 'L', {}, {}, q };
		}
		if (tag == QLatin1String("polygon") && !p.isEmpty()) {
			p << Seg { 'Z', {}, {}, p.first().p };
		}
		*out = p;
		return !p.isEmpty();
	}
	return false;
}

void moveNode(Path &path, int seg, const QPointF &delta)
{
	if (seg < 0 || seg >= path.size() || path[seg].op == 'Z') {
		return;
	}
	const QPointF old = path[seg].p;
	path[seg].p += delta;
	if (path[seg].op == 'C') {
		path[seg].c2 += delta;
	}
	if (seg + 1 < path.size() && path[seg + 1].op == 'C') {
		path[seg + 1].c1 += delta;
	}
	if (path[seg].op == 'M') {
		// The subpath's closing Z returns to the moved start, and a last node drawn onto the start moves with it.
		for (int i = seg + 1; i < path.size() && path[i].op != 'M'; ++i) {
			if (path[i].op == 'Z' && path[i].p == old) {
				path[i].p = path[seg].p;
				if (path[i - 1].op != 'M' && path[i - 1].p == old) {
					path[i - 1].p += delta;
					if (path[i - 1].op == 'C') {
						path[i - 1].c2 += delta;
					}
				}
			}
		}
	}
}

void deleteNode(Path &path, int seg)
{
	if (seg < 0 || seg >= path.size() || path[seg].op == 'Z') {
		return;
	}
	if (path[seg].op == 'M' && seg + 1 < path.size() && path[seg + 1].op != 'M' && path[seg + 1].op != 'Z') {
		path[seg + 1].op = 'M'; // the next node starts the subpath
	}
	path.removeAt(seg);
	// A subpath left with only its start (and Z) is gone.
	for (int i = 0; i < path.size();) {
		if (path[i].op == 'M' && (i + 1 >= path.size() || path[i + 1].op == 'M' || path[i + 1].op == 'Z')) {
			path.removeAt(i);
			if (i < path.size() && path[i].op == 'Z') {
				path.removeAt(i);
			}
		} else {
			++i;
		}
	}
}

void translate(Path &path, const QPointF &delta)
{
	for (Seg &s : path) {
		s.c1 += delta;
		s.c2 += delta;
		s.p += delta;
	}
}

} // namespace VectorPath
