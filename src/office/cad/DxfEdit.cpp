#include "office/cad/Dxf.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLineF>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTransform>

#include <cmath>

namespace Dxf {

namespace {

constexpr double kPi = 3.14159265358979323846;

QPointF onCircle(QPointF c, double r, double degrees)
{
	const double a = degrees * kPi / 180;
	return c + QPointF(r * std::cos(a), r * std::sin(a));
}

double segmentDistance(QPointF p, QPointF a, QPointF b)
{
	const QPointF d = b - a;
	const double len2 = d.x() * d.x() + d.y() * d.y();
	double t = len2 > 0 ? ((p.x() - a.x()) * d.x() + (p.y() - a.y()) * d.y()) / len2 : 0;
	t = qBound(0.0, t, 1.0);
	const QPointF q = a + d * t;
	return std::hypot(p.x() - q.x(), p.y() - q.y());
}

// Ellipses as points, for drawing, picking and writing R12.
QList<QPointF> ellipsePoints(const Entity &e, int steps = 96)
{
	QList<QPointF> out;
	const double major = std::hypot(e.majorAxis.x(), e.majorAxis.y());
	const double angle = std::atan2(e.majorAxis.y(), e.majorAxis.x());
	double sweep = e.endAngle - e.startAngle;
	if (sweep <= 0) {
		sweep += 360;
	}
	for (int i = 0; i <= steps; ++i) {
		const double t = (e.startAngle + sweep * i / steps) * kPi / 180;
		const double x = major * std::cos(t), y = major * e.ratio * std::sin(t);
		out << e.center + QPointF(x * std::cos(angle) - y * std::sin(angle), x * std::sin(angle) + y * std::cos(angle));
	}
	return out;
}

bool angleInArc(double a, double start, double end)
{
	a = std::fmod(a + 720, 360);
	start = std::fmod(start + 720, 360);
	end = std::fmod(end + 720, 360);
	return start <= end ? (a >= start && a <= end) : (a >= start || a <= end);
}

QString num(double v)
{
	QString s = QString::number(v, 'f', 6);
	while (s.contains(QLatin1Char('.')) && (s.endsWith(QLatin1Char('0')) || s.endsWith(QLatin1Char('.')))) {
		s.chop(1);
	}
	return s == QLatin1String("-0") ? QStringLiteral("0") : s;
}

void transformPoints(Entity &e, const QTransform &t)
{
	for (QPointF &p : e.points) {
		p = t.map(p);
	}
	e.center = t.map(e.center);
}

} // namespace

QByteArray write(const Drawing &d)
{
	QString out;
	const auto g = [&out](int code, const QString &value) { out += QString::number(code) + QLatin1Char('\n') + value + QLatin1Char('\n'); };
	g(0, QStringLiteral("SECTION"));
	g(2, QStringLiteral("HEADER"));
	g(9, QStringLiteral("$ACADVER"));
	g(1, QStringLiteral("AC1009"));
	g(9, QStringLiteral("$INSUNITS"));
	g(70, QStringLiteral("4")); // millimetres
	g(0, QStringLiteral("ENDSEC"));

	QStringList layers = d.layers;
	for (const Entity &e : d.entities) {
		if (!e.layer.isEmpty() && !layers.contains(e.layer)) {
			layers << e.layer;
		}
	}
	if (!layers.contains(QStringLiteral("0"))) {
		layers.prepend(QStringLiteral("0"));
	}
	g(0, QStringLiteral("SECTION"));
	g(2, QStringLiteral("TABLES"));
	g(0, QStringLiteral("TABLE"));
	g(2, QStringLiteral("LTYPE"));
	g(70, QStringLiteral("1"));
	g(0, QStringLiteral("LTYPE"));
	g(2, QStringLiteral("CONTINUOUS"));
	g(70, QStringLiteral("0"));
	g(3, QStringLiteral("Solid line"));
	g(72, QStringLiteral("65"));
	g(73, QStringLiteral("0"));
	g(40, QStringLiteral("0.0"));
	g(0, QStringLiteral("ENDTAB"));
	g(0, QStringLiteral("TABLE"));
	g(2, QStringLiteral("LAYER"));
	g(70, QString::number(layers.size()));
	for (const QString &l : layers) {
		g(0, QStringLiteral("LAYER"));
		g(2, l);
		g(70, QStringLiteral("0"));
		g(62, QString::number(qBound(1, d.layerColors.value(l, 7), 255)));
		g(6, QStringLiteral("CONTINUOUS"));
	}
	g(0, QStringLiteral("ENDTAB"));
	g(0, QStringLiteral("ENDSEC"));

	g(0, QStringLiteral("SECTION"));
	g(2, QStringLiteral("ENTITIES"));
	for (const Entity &e : d.entities) {
		const QString layer = e.layer.isEmpty() ? QStringLiteral("0") : e.layer;
		const auto head = [&](const char *type) {
			g(0, QString::fromLatin1(type));
			g(8, layer);
			if (e.color != 256) {
				g(62, QString::number(e.color));
			}
		};
		const auto point = [&](int code, QPointF p) {
			g(code, num(p.x()));
			g(code + 10, num(p.y()));
			g(code + 20, QStringLiteral("0"));
		};
		switch (e.kind) {
		case Entity::Line:
			head("LINE");
			point(10, e.points.value(0));
			point(11, e.points.value(1));
			break;
		case Entity::Circle:
			head("CIRCLE");
			point(10, e.center);
			g(40, num(e.radius));
			break;
		case Entity::Arc:
			head("ARC");
			point(10, e.center);
			g(40, num(e.radius));
			g(50, num(e.startAngle));
			g(51, num(e.endAngle));
			break;
		case Entity::Point:
			head("POINT");
			point(10, e.points.value(0));
			break;
		case Entity::Text: {
			const QStringList lines = e.text.split(QLatin1Char('\n'));
			for (int i = 0; i < lines.size(); ++i) {
				head("TEXT");
				point(10, e.points.value(0) - QPointF(0, i * e.height * 1.4));
				g(40, num(e.height));
				g(1, lines[i]);
			}
			break;
		}
		case Entity::Polyline:
		case Entity::Ellipse: {
			const QList<QPointF> pts = e.kind == Entity::Ellipse ? ellipsePoints(e) : e.points;
			head("POLYLINE");
			g(66, QStringLiteral("1"));
			point(10, QPointF());
			g(70, (e.closed && e.kind == Entity::Polyline) ? QStringLiteral("1") : QStringLiteral("0"));
			for (const QPointF &p : pts) {
				g(0, QStringLiteral("VERTEX"));
				g(8, layer);
				point(10, p);
			}
			g(0, QStringLiteral("SEQEND"));
			g(8, layer);
			break;
		}
		}
	}
	g(0, QStringLiteral("ENDSEC"));
	g(0, QStringLiteral("EOF"));
	return out.toUtf8();
}

bool save(const QString &path, const Drawing &d, QString *error, const QString &dwgConverter)
{
	if (QFileInfo(path).suffix().compare(QLatin1String("dwg"), Qt::CaseInsensitive) == 0) {
		QTemporaryDir tmp;
		const QString dxf = tmp.filePath(QFileInfo(path).completeBaseName() + QStringLiteral(".dxf"));
		return save(dxf, d, error) && dxfToDwg(dxf, path, dwgConverter, error);
	}
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(write(d)) < 0 || !f.commit()) {
		*error = f.errorString();
		return false;
	}
	return true;
}

QRectF bounds(const Entity &e)
{
	switch (e.kind) {
	case Entity::Circle:
		return QRectF(e.center - QPointF(e.radius, e.radius), QSizeF(2 * e.radius, 2 * e.radius));
	case Entity::Arc: {
		QRectF r(onCircle(e.center, e.radius, e.startAngle), onCircle(e.center, e.radius, e.endAngle));
		r = r.normalized();
		for (int q = 0; q < 360; q += 90) {
			if (angleInArc(q, e.startAngle, e.endAngle)) {
				r = r.united(QRectF(onCircle(e.center, e.radius, q), QSizeF(0, 0)));
			}
		}
		return r;
	}
	case Entity::Ellipse: {
		const QList<QPointF> pts = ellipsePoints(e, 48);
		QRectF r(pts.value(0), QSizeF(0, 0));
		for (const QPointF &p : pts) {
			r = r.united(QRectF(p, QSizeF(0, 0)));
		}
		return r;
	}
	case Entity::Text: {
		const QStringList lines = e.text.split(QLatin1Char('\n'));
		int longest = 0;
		for (const QString &l : lines) {
			longest = qMax(longest, int(l.size()));
		}
		const QPointF p = e.points.value(0);
		return QRectF(p.x(), p.y() - (lines.size() - 1) * e.height * 1.4, qMax(1, longest) * e.height * 0.6, lines.size() * e.height * 1.4);
	}
	default: {
		QRectF r(e.points.value(0), QSizeF(0, 0));
		for (const QPointF &p : e.points) {
			r = r.united(QRectF(p, QSizeF(0, 0)));
		}
		return r;
	}
	}
}

void updateBounds(Drawing &d)
{
	QRectF r;
	bool first = true;
	for (const Entity &e : d.entities) {
		const QRectF b = bounds(e);
		r = first ? b : r.united(b);
		first = false;
	}
	d.bounds = r;
}

double distance(const Entity &e, QPointF p)
{
	switch (e.kind) {
	case Entity::Line:
		return segmentDistance(p, e.points.value(0), e.points.value(1));
	case Entity::Circle:
		return std::fabs(std::hypot(p.x() - e.center.x(), p.y() - e.center.y()) - e.radius);
	case Entity::Arc: {
		const double a = std::atan2(p.y() - e.center.y(), p.x() - e.center.x()) * 180 / kPi;
		if (angleInArc(a, e.startAngle, e.endAngle)) {
			return std::fabs(std::hypot(p.x() - e.center.x(), p.y() - e.center.y()) - e.radius);
		}
		const QPointF s = onCircle(e.center, e.radius, e.startAngle), t = onCircle(e.center, e.radius, e.endAngle);
		return qMin(std::hypot(p.x() - s.x(), p.y() - s.y()), std::hypot(p.x() - t.x(), p.y() - t.y()));
	}
	case Entity::Polyline:
	case Entity::Ellipse: {
		const QList<QPointF> pts = e.kind == Entity::Ellipse ? ellipsePoints(e, 64) : e.points;
		double best = 1e300;
		for (qsizetype i = 0; i + 1 < pts.size(); ++i) {
			best = qMin(best, segmentDistance(p, pts[i], pts[i + 1]));
		}
		if (e.closed && pts.size() > 2) {
			best = qMin(best, segmentDistance(p, pts.last(), pts.first()));
		}
		if (pts.size() == 1) {
			best = std::hypot(p.x() - pts[0].x(), p.y() - pts[0].y());
		}
		return best;
	}
	case Entity::Point: {
		const QPointF q = e.points.value(0);
		return std::hypot(p.x() - q.x(), p.y() - q.y());
	}
	case Entity::Text:
		return bounds(e).contains(p) ? 0 : 1e300;
	}
	return 1e300;
}

void translate(Entity &e, QPointF delta)
{
	for (QPointF &p : e.points) {
		p += delta;
	}
	e.center += delta;
}

void rotate(Entity &e, QPointF origin, double degrees)
{
	QTransform t;
	t.translate(origin.x(), origin.y());
	t.rotate(degrees);
	t.translate(-origin.x(), -origin.y());
	transformPoints(e, t);
	if (e.kind == Entity::Arc || e.kind == Entity::Ellipse) {
		if (e.kind == Entity::Arc) {
			e.startAngle = std::fmod(e.startAngle + degrees + 720, 360);
			e.endAngle = std::fmod(e.endAngle + degrees + 720, 360);
		}
	}
	if (e.kind == Entity::Ellipse) {
		QTransform r;
		r.rotate(degrees);
		e.majorAxis = r.map(e.majorAxis);
	}
}

void scale(Entity &e, QPointF origin, double factor)
{
	QTransform t;
	t.translate(origin.x(), origin.y());
	t.scale(factor, factor);
	t.translate(-origin.x(), -origin.y());
	transformPoints(e, t);
	e.radius *= std::fabs(factor);
	e.height *= std::fabs(factor);
	e.majorAxis *= factor;
}

void mirror(Entity &e, QPointF a, QPointF b)
{
	const double angle = std::atan2(b.y() - a.y(), b.x() - a.x()) * 180 / kPi;
	QTransform t;
	t.translate(a.x(), a.y());
	t.rotate(angle);
	t.scale(1, -1);
	t.rotate(-angle);
	t.translate(-a.x(), -a.y());
	transformPoints(e, t);
	if (e.kind == Entity::Arc) {
		const double s = std::fmod(2 * angle - e.endAngle + 720, 360), en = std::fmod(2 * angle - e.startAngle + 720, 360);
		e.startAngle = s;
		e.endAngle = en;
	}
	if (e.kind == Entity::Ellipse) {
		QTransform r;
		r.rotate(angle);
		r.scale(1, -1);
		r.rotate(-angle);
		e.majorAxis = r.map(e.majorAxis);
		const double s = 360 - e.endAngle, en = 360 - e.startAngle;
		e.startAngle = s;
		e.endAngle = en;
	}
}

QList<QPointF> snapPoints(const Entity &e)
{
	QList<QPointF> out;
	switch (e.kind) {
	case Entity::Line:
		out << e.points.value(0) << e.points.value(1) << (e.points.value(0) + e.points.value(1)) / 2;
		break;
	case Entity::Circle:
		out << e.center;
		for (int q = 0; q < 360; q += 90) {
			out << onCircle(e.center, e.radius, q);
		}
		break;
	case Entity::Arc:
		out << e.center << onCircle(e.center, e.radius, e.startAngle) << onCircle(e.center, e.radius, e.endAngle);
		break;
	case Entity::Polyline:
		for (qsizetype i = 0; i < e.points.size(); ++i) {
			out << e.points[i];
			if (i + 1 < e.points.size()) {
				out << (e.points[i] + e.points[i + 1]) / 2;
			}
		}
		break;
	case Entity::Ellipse:
		out << e.center << e.center + e.majorAxis << e.center - e.majorAxis;
		break;
	case Entity::Point:
	case Entity::Text:
		out << e.points.value(0);
		break;
	}
	return out;
}

double length(const Entity &e)
{
	switch (e.kind) {
	case Entity::Line:
		return QLineF(e.points.value(0), e.points.value(1)).length();
	case Entity::Circle:
		return 2 * kPi * e.radius;
	case Entity::Arc: {
		double sweep = e.endAngle - e.startAngle;
		if (sweep <= 0) {
			sweep += 360;
		}
		return kPi * e.radius * sweep / 180;
	}
	case Entity::Polyline:
	case Entity::Ellipse: {
		const QList<QPointF> pts = e.kind == Entity::Ellipse ? ellipsePoints(e, 256) : e.points;
		double l = 0;
		for (qsizetype i = 0; i + 1 < pts.size(); ++i) {
			l += QLineF(pts[i], pts[i + 1]).length();
		}
		if (e.closed && pts.size() > 2) {
			l += QLineF(pts.last(), pts.first()).length();
		}
		return l;
	}
	default:
		return 0;
	}
}

double area(const Entity &e)
{
	if (e.kind == Entity::Circle) {
		return kPi * e.radius * e.radius;
	}
	if (e.kind == Entity::Ellipse) {
		return kPi * std::hypot(e.majorAxis.x(), e.majorAxis.y()) * std::hypot(e.majorAxis.x(), e.majorAxis.y()) * e.ratio;
	}
	if (e.kind == Entity::Polyline && e.closed && e.points.size() > 2) {
		double a = 0;
		for (qsizetype i = 0; i < e.points.size(); ++i) {
			const QPointF &p = e.points[i], &q = e.points[(i + 1) % e.points.size()];
			a += p.x() * q.y() - q.x() * p.y();
		}
		return std::fabs(a) / 2;
	}
	return 0;
}

QString describe(const Entity &e)
{
	const auto tr = [](const char *t) { return QCoreApplication::translate("Dxf", t); };
	switch (e.kind) {
	case Entity::Line:
		return tr("Line, length %1").arg(num(length(e)));
	case Entity::Circle:
		return tr("Circle, radius %1, area %2").arg(num(e.radius), num(area(e)));
	case Entity::Arc:
		return tr("Arc, radius %1, %2° to %3°").arg(num(e.radius), num(e.startAngle), num(e.endAngle));
	case Entity::Polyline:
		return e.closed ? tr("Closed polyline, %1 points, perimeter %2, area %3").arg(e.points.size()).arg(num(length(e)), num(area(e)))
						: tr("Polyline, %1 points, length %2").arg(e.points.size()).arg(num(length(e)));
	case Entity::Ellipse:
		return tr("Ellipse");
	case Entity::Point:
		return tr("Point (%1, %2)").arg(num(e.points.value(0).x()), num(e.points.value(0).y()));
	case Entity::Text:
		return tr("Text \"%1\"").arg(e.text.left(40));
	}
	return QString();
}

// ---- DWG ------------------------------------------------------------------------------------

QString dwgVersion(const QByteArray &head)
{
	static const QList<QPair<QByteArray, const char *>> versions {
		{ "AC1009", "AutoCAD R11/R12" }, { "AC1012", "AutoCAD R13" }, { "AC1014", "AutoCAD R14" }, { "AC1015", "AutoCAD 2000–2002" },
		{ "AC1018", "AutoCAD 2004–2006" }, { "AC1021", "AutoCAD 2007–2009" }, { "AC1024", "AutoCAD 2010–2012" }, { "AC1027", "AutoCAD 2013–2017" },
		{ "AC1032", "AutoCAD 2018–2025" },
	};
	for (const auto &v : versions) {
		if (head.startsWith(v.first)) {
			return QString::fromUtf8(v.second);
		}
	}
	return QString();
}

QString findDwgConverter(const QString &configuredPath, QString *kind)
{
	const QString configured = configuredPath.trimmed();
	if (!configured.isEmpty() && QFileInfo(configured).isExecutable()) {
		*kind = QFileInfo(configured).baseName().contains(QLatin1String("ODA"), Qt::CaseInsensitive) ? QStringLiteral("oda") : QStringLiteral("libredwg");
		return configured;
	}
	QString oda = QStandardPaths::findExecutable(QStringLiteral("ODAFileConverter"));
#ifdef Q_OS_WIN
	if (oda.isEmpty()) {
		for (const QString &base : { qEnvironmentVariable("ProgramFiles"), qEnvironmentVariable("ProgramFiles(x86)") }) {
			QDirIterator it(base + QStringLiteral("/ODA"), { QStringLiteral("ODAFileConverter.exe") }, QDir::Files, QDirIterator::Subdirectories);
			if (it.hasNext()) {
				oda = it.next();
				break;
			}
		}
	}
#elif defined(Q_OS_MACOS)
	if (oda.isEmpty() && QFileInfo::exists(QStringLiteral("/Applications/ODAFileConverter.app/Contents/MacOS/ODAFileConverter"))) {
		oda = QStringLiteral("/Applications/ODAFileConverter.app/Contents/MacOS/ODAFileConverter");
	}
#else
	if (oda.isEmpty() && QFileInfo::exists(QStringLiteral("/usr/bin/ODAFileConverter"))) {
		oda = QStringLiteral("/usr/bin/ODAFileConverter");
	}
#endif
	if (!oda.isEmpty()) {
		*kind = QStringLiteral("oda");
		return oda;
	}
	const QString libre = QStandardPaths::findExecutable(QStringLiteral("dwg2dxf"));
	if (!libre.isEmpty()) {
		*kind = QStringLiteral("libredwg");
		return libre;
	}
	kind->clear();
	return QString();
}

namespace {

QString noConverter()
{
	return QCoreApplication::translate("Dxf",
		"Opening DWG needs a converter: install the free ODA File Converter (opendesign.com) or LibreDWG (dwg2dxf), or set its path in Settings › Office, 3D & CAD.");
}

bool runConverter(const QString &program, const QStringList &args, QString *error)
{
	QProcess p;
	p.setProcessChannelMode(QProcess::MergedChannels);
	p.start(program, args);
	if (!p.waitForStarted(10000)) {
		*error = p.errorString();
		return false;
	}
	if (!p.waitForFinished(180000)) {
		p.kill();
		*error = QCoreApplication::translate("Dxf", "The converter did not finish within 3 minutes");
		return false;
	}
	if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
		*error = QString::fromLocal8Bit(p.readAll()).trimmed().right(400);
		if (error->isEmpty()) {
			*error = QCoreApplication::translate("Dxf", "The converter failed (exit code %1)").arg(p.exitCode());
		}
		return false;
	}
	return true;
}

// The ODA converter works on folders: copy the file into an empty one, convert into another.
bool odaConvert(const QString &program, const QString &input, const QString &output, const QString &type, QString *error)
{
	QTemporaryDir in, out;
	if (!in.isValid() || !out.isValid()) {
		*error = QStringLiteral("No temporary folder");
		return false;
	}
	const QString name = QFileInfo(input).fileName();
	if (!QFile::copy(input, in.filePath(name))) {
		*error = QStringLiteral("Cannot copy %1").arg(name);
		return false;
	}
	if (!runConverter(program, { QDir::toNativeSeparators(in.path()), QDir::toNativeSeparators(out.path()), QStringLiteral("ACAD2018"), type,
								   QStringLiteral("0"), QStringLiteral("1"), QStringLiteral("*.") + QFileInfo(input).suffix() },
			error)) {
		return false;
	}
	const QString produced = out.filePath(QFileInfo(input).completeBaseName() + QLatin1Char('.') + type.toLower());
	if (!QFileInfo::exists(produced)) {
		*error = QCoreApplication::translate("Dxf", "The converter did not write a file (the drawing may be damaged)");
		return false;
	}
	QFile::remove(output);
	if (!QFile::copy(produced, output)) {
		*error = QStringLiteral("Cannot write %1").arg(output);
		return false;
	}
	return true;
}

} // namespace

bool dwgToDxf(const QString &dwg, const QString &dxf, const QString &configured, QString *error)
{
	QString kind;
	const QString program = findDwgConverter(configured, &kind);
	if (program.isEmpty()) {
		*error = noConverter();
		return false;
	}
	if (kind == QLatin1String("oda")) {
		return odaConvert(program, dwg, dxf, QStringLiteral("DXF"), error);
	}
	QFile::remove(dxf);
	return runConverter(program, { QStringLiteral("-y"), QStringLiteral("-o"), dxf, dwg }, error) && QFileInfo::exists(dxf);
}

bool dxfToDwg(const QString &dxf, const QString &dwg, const QString &configured, QString *error)
{
	QString kind;
	const QString program = findDwgConverter(configured, &kind);
	if (program.isEmpty()) {
		*error = noConverter();
		return false;
	}
	if (kind == QLatin1String("oda")) {
		return odaConvert(program, dxf, dwg, QStringLiteral("DWG"), error);
	}
	const QString writer = QFileInfo(program).absoluteDir().filePath(QStringLiteral("dxf2dwg")
#ifdef Q_OS_WIN
		+ QStringLiteral(".exe")
#endif
	);
	if (!QFileInfo(writer).isExecutable()) {
		*error = QCoreApplication::translate("Dxf", "LibreDWG's dxf2dwg was not found next to dwg2dxf");
		return false;
	}
	QFile::remove(dwg);
	return runConverter(writer, { QStringLiteral("-y"), QStringLiteral("-o"), dwg, dxf }, error) && QFileInfo::exists(dwg);
}

} // namespace Dxf
