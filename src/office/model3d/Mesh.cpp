#include "office/model3d/Mesh.h"

#include <QFile>
#include <QFileInfo>
#include <QMatrix4x4>
#include <QPainter>
#include <QtEndian>

#include <cmath>
#include <cstring>
#include <limits>

namespace Mesh {

namespace {

void finish(Model &m)
{
	if (m.vertices.isEmpty()) {
		return;
	}
	m.min = m.max = m.vertices.first();
	for (const QVector3D &v : std::as_const(m.vertices)) {
		m.min = QVector3D(qMin(m.min.x(), v.x()), qMin(m.min.y(), v.y()), qMin(m.min.z(), v.z()));
		m.max = QVector3D(qMax(m.max.x(), v.x()), qMax(m.max.y(), v.y()), qMax(m.max.z(), v.z()));
	}
}

// Fan triangulation of a polygon, skipping bad indices.
bool addPolygon(Model &m, const QList<int> &poly)
{
	for (int i = 1; i + 1 < poly.size(); ++i) {
		if (m.triangles.size() >= kMaxTriangles) {
			return false;
		}
		m.triangles.push_back({ poly.at(0), poly.at(i), poly.at(i + 1) });
	}
	return true;
}

bool validIndices(const Model &m)
{
	const int n = int(m.vertices.size());
	for (const auto &t : m.triangles) {
		for (int i : t) {
			if (i < 0 || i >= n) {
				return false;
			}
		}
	}
	return true;
}

} // namespace

bool parseObj(const QByteArray &data, Model *out, QString *error)
{
	Model m;
	qsizetype start = 0;
	while (start < data.size()) {
		qsizetype end = data.indexOf('\n', start);
		if (end < 0) {
			end = data.size();
		}
		const QByteArray line = data.mid(start, end - start).trimmed();
		start = end + 1;
		if (line.startsWith("v ")) {
			const QList<QByteArray> p = line.mid(2).simplified().split(' ');
			if (p.size() >= 3) {
				m.vertices << QVector3D(p[0].toFloat(), p[1].toFloat(), p[2].toFloat());
			}
		} else if (line.startsWith("f ")) {
			QList<int> poly;
			for (const QByteArray &part : line.mid(2).simplified().split(' ')) {
				const int i = part.split('/').first().toInt();
				// 1-based; negative counts back from the last vertex.
				poly << (i > 0 ? i - 1 : int(m.vertices.size()) + i);
			}
			if (!addPolygon(m, poly)) {
				*error = QStringLiteral("More than %1 triangles").arg(kMaxTriangles);
				return false;
			}
		}
	}
	if (m.triangles.isEmpty() || !validIndices(m)) {
		*error = m.triangles.isEmpty() ? QStringLiteral("No faces found") : QStringLiteral("A face refers to a vertex that does not exist");
		return false;
	}
	finish(m);
	*out = m;
	return true;
}

bool parseStl(const QByteArray &data, Model *out, QString *error)
{
	Model m;
	// Binary STL: 80-byte header, count, 50 bytes a triangle. Some binary files start with "solid"
	// too, so the size decides.
	const quint32 count = data.size() >= 84 ? qFromLittleEndian<quint32>(data.constData() + 80) : 0;
	if (data.size() >= 84 && qint64(84) + qint64(count) * 50 == data.size()) {
		if (count > kMaxTriangles) {
			*error = QStringLiteral("More than %1 triangles").arg(kMaxTriangles);
			return false;
		}
		m.vertices.reserve(count * 3);
		for (quint32 t = 0; t < count; ++t) {
			const char *p = data.constData() + 84 + qint64(t) * 50 + 12; // after the normal
			for (int k = 0; k < 3; ++k) {
				float xyz[3];
				for (int c = 0; c < 3; ++c) {
					const quint32 bits = qFromLittleEndian<quint32>(p + (k * 3 + c) * 4);
					std::memcpy(&xyz[c], &bits, 4);
				}
				m.vertices << QVector3D(xyz[0], xyz[1], xyz[2]);
			}
			const int base = int(t * 3);
			m.triangles.push_back({ base, base + 1, base + 2 });
		}
	} else {
		QList<int> poly;
		for (const QByteArray &raw : data.split('\n')) {
			const QByteArray line = raw.simplified();
			if (line.startsWith("vertex ")) {
				const QList<QByteArray> p = line.split(' ');
				if (p.size() >= 4) {
					poly << int(m.vertices.size());
					m.vertices << QVector3D(p[1].toFloat(), p[2].toFloat(), p[3].toFloat());
				}
			} else if (line.startsWith("endloop")) {
				if (!addPolygon(m, poly)) {
					*error = QStringLiteral("More than %1 triangles").arg(kMaxTriangles);
					return false;
				}
				poly.clear();
			}
		}
	}
	if (m.triangles.isEmpty()) {
		*error = QStringLiteral("No triangles found");
		return false;
	}
	finish(m);
	*out = m;
	return true;
}

bool parsePly(const QByteArray &data, Model *out, QString *error)
{
	const qsizetype headerEnd = data.indexOf("end_header");
	if (!data.startsWith("ply") || headerEnd < 0) {
		*error = QStringLiteral("Not a PLY file");
		return false;
	}
	qsizetype body = data.indexOf('\n', headerEnd) + 1;
	QString format;
	struct Element {
		QByteArray name;
		qint64 count = 0;
		QList<QByteArray> types; // per property; for a list: "list <countType> <itemType>"
		QList<QByteArray> names;
	};
	QList<Element> elements;
	for (const QByteArray &raw : data.left(headerEnd).split('\n')) {
		const QList<QByteArray> p = raw.simplified().split(' ');
		if (p.value(0) == "format") {
			format = QString::fromLatin1(p.value(1));
		} else if (p.value(0) == "element" && p.size() >= 3) {
			elements << Element { p[1], p[2].toLongLong(), {}, {} };
		} else if (p.value(0) == "property" && !elements.isEmpty()) {
			if (p.value(1) == "list" && p.size() >= 5) {
				elements.last().types << "list " + p[2] + ' ' + p[3];
				elements.last().names << p[4];
			} else if (p.size() >= 3) {
				elements.last().types << p[1];
				elements.last().names << p[2];
			}
		}
	}
	const bool ascii = format == QLatin1String("ascii");
	if (!ascii && format != QLatin1String("binary_little_endian")) {
		*error = QStringLiteral("PLY format \"%1\" is not supported (ascii and binary_little_endian are)").arg(format);
		return false;
	}
	Model m;
	QList<QByteArray> tokens;
	qsizetype tokenAt = 0;
	if (ascii) {
		tokens = data.mid(body).simplified().split(' ');
	}
	const auto size = [](const QByteArray &t) {
		if (t == "char" || t == "uchar" || t == "int8" || t == "uint8") return 1;
		if (t == "short" || t == "ushort" || t == "int16" || t == "uint16") return 2;
		if (t == "double" || t == "float64") return 8;
		return 4;
	};
	bool failed = false;
	const auto read = [&](const QByteArray &type) -> double {
		if (ascii) {
			if (tokenAt >= tokens.size()) {
				failed = true;
				return 0;
			}
			return tokens.at(tokenAt++).toDouble();
		}
		const int n = size(type);
		if (body + n > data.size()) {
			failed = true;
			return 0;
		}
		const char *p = data.constData() + body;
		body += n;
		if (type == "float" || type == "float32") {
			const quint32 bits = qFromLittleEndian<quint32>(p);
			float f;
			std::memcpy(&f, &bits, 4);
			return f;
		}
		if (type == "double" || type == "float64") {
			const quint64 bits = qFromLittleEndian<quint64>(p);
			double d;
			std::memcpy(&d, &bits, 8);
			return d;
		}
		if (n == 1) return type.startsWith('u') ? double(uchar(*p)) : double(qint8(*p));
		if (n == 2) return type.startsWith('u') ? double(qFromLittleEndian<quint16>(p)) : double(qFromLittleEndian<qint16>(p));
		return type.startsWith('u') ? double(qFromLittleEndian<quint32>(p)) : double(qFromLittleEndian<qint32>(p));
	};
	for (const Element &e : std::as_const(elements)) {
		if (e.count < 0 || e.count > kMaxTriangles * 3) {
			*error = QStringLiteral("Too many %1 elements").arg(QString::fromLatin1(e.name));
			return false;
		}
		for (qint64 i = 0; i < e.count && !failed; ++i) {
			float xyz[3] = { 0, 0, 0 };
			for (int k = 0; k < e.types.size() && !failed; ++k) {
				const QByteArray &type = e.types.at(k);
				if (type.startsWith("list ")) {
					const QList<QByteArray> lt = type.split(' ');
					const int n = int(read(lt.value(1)));
					if (n < 0 || n > 1000) {
						failed = true;
						break;
					}
					QList<int> poly;
					for (int j = 0; j < n; ++j) {
						poly << int(read(lt.value(2)));
					}
					if (e.name == "face" && !addPolygon(m, poly)) {
						failed = true;
					}
				} else {
					const double v = read(type);
					const QByteArray &name = e.names.at(k);
					if (e.name == "vertex" && (name == "x" || name == "y" || name == "z")) {
						xyz[name.at(0) - 'x'] = float(v);
					}
				}
			}
			if (e.name == "vertex") {
				m.vertices << QVector3D(xyz[0], xyz[1], xyz[2]);
			}
		}
	}
	if (failed || m.triangles.isEmpty() || !validIndices(m)) {
		*error = m.triangles.isEmpty() && !failed ? QStringLiteral("No faces found") : QStringLiteral("The file is damaged or cut short");
		return false;
	}
	finish(m);
	*out = m;
	return true;
}

bool load(const QString &path, Model *model, QString *error)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		*error = f.errorString();
		return false;
	}
	if (f.size() > 1024LL * 1024 * 1024) {
		*error = QStringLiteral("The file is larger than 1 GB");
		return false;
	}
	const QByteArray data = f.readAll();
	const QString suffix = QFileInfo(path).suffix().toLower();
	if (suffix == QLatin1String("stl")) {
		return parseStl(data, model, error);
	}
	if (suffix == QLatin1String("ply")) {
		return parsePly(data, model, error);
	}
	return parseObj(data, model, error);
}

QImage render(const Model &model, QSize size, const View &view, const QColor &base, const QColor &background)
{
	QImage image(size, QImage::Format_RGB32);
	image.fill(background);
	if (model.triangles.isEmpty() || size.isEmpty()) {
		return image;
	}
	const QVector3D center = (model.min + model.max) / 2;
	const float radius = qMax(1e-6f, (model.max - model.min).length() / 2);
	QMatrix4x4 rotate;
	rotate.rotate(view.pitch, 1, 0, 0);
	rotate.rotate(view.yaw, 0, 1, 0);
	const float scale = view.zoom * 0.9f * qMin(size.width(), size.height()) / (2 * radius);
	const int w = size.width(), h = size.height();
	QList<QVector3D> screen(model.vertices.size());
	for (qsizetype i = 0; i < model.vertices.size(); ++i) {
		const QVector3D v = rotate.map(model.vertices.at(i) - center);
		screen[i] = QVector3D(w / 2.0f + v.x() * scale, h / 2.0f - v.y() * scale, v.z());
	}
	if (view.wireframe) {
		QPainter p(&image);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(QPen(base, 1));
		for (const auto &t : model.triangles) {
			const QPointF a(screen[t[0]].x(), screen[t[0]].y()), b(screen[t[1]].x(), screen[t[1]].y()), c(screen[t[2]].x(), screen[t[2]].y());
			p.drawLine(a, b);
			p.drawLine(b, c);
			p.drawLine(c, a);
		}
		return image;
	}
	// Depth buffer: larger z is nearer the viewer.
	QList<float> depth(qsizetype(w) * h, -std::numeric_limits<float>::infinity());
	const QVector3D light = QVector3D(0.35f, 0.55f, 1.0f).normalized();
	QRgb *pixels = reinterpret_cast<QRgb *>(image.bits());
	for (const auto &t : model.triangles) {
		const QVector3D &a = screen[t[0]], &b = screen[t[1]], &c = screen[t[2]];
		// Flat shading from the face normal in view space; both sides lit.
		const QVector3D n = QVector3D::crossProduct(rotate.map(model.vertices[t[1]] - model.vertices[t[0]]), rotate.map(model.vertices[t[2]] - model.vertices[t[0]]));
		const float len = n.length();
		const float shade = 0.22f + 0.78f * (len > 0 ? std::fabs(QVector3D::dotProduct(n / len, light)) : 0.5f);
		const QRgb color = qRgb(qMin(255, int(base.red() * shade)), qMin(255, int(base.green() * shade)), qMin(255, int(base.blue() * shade)));
		const int x0 = qMax(0, int(std::floor(qMin(a.x(), qMin(b.x(), c.x())))));
		const int x1 = qMin(w - 1, int(std::ceil(qMax(a.x(), qMax(b.x(), c.x())))));
		const int y0 = qMax(0, int(std::floor(qMin(a.y(), qMin(b.y(), c.y())))));
		const int y1 = qMin(h - 1, int(std::ceil(qMax(a.y(), qMax(b.y(), c.y())))));
		const float area = (b.x() - a.x()) * (c.y() - a.y()) - (b.y() - a.y()) * (c.x() - a.x());
		if (std::fabs(area) < 1e-9f || x0 > x1 || y0 > y1) {
			continue;
		}
		for (int y = y0; y <= y1; ++y) {
			for (int x = x0; x <= x1; ++x) {
				const float px = x + 0.5f, py = y + 0.5f;
				const float w0 = ((b.x() - px) * (c.y() - py) - (b.y() - py) * (c.x() - px)) / area;
				const float w1 = ((c.x() - px) * (a.y() - py) - (c.y() - py) * (a.x() - px)) / area;
				const float w2 = 1 - w0 - w1;
				if (w0 < 0 || w1 < 0 || w2 < 0) {
					continue;
				}
				const float z = w0 * a.z() + w1 * b.z() + w2 * c.z();
				float &d = depth[qsizetype(y) * w + x];
				if (z > d) {
					d = z;
					pixels[qsizetype(y) * w + x] = color;
				}
			}
		}
	}
	return image;
}

} // namespace Mesh
