// 3D scenes › FBX in (binary and ASCII): meshes, transforms and the node tree.
#include "office/model3d/Scene3D.h"

#include "office/model3d/Scene3DInternal.h"

#include <QHash>
#include <QVariant>

#include <cmath>
#include <cstring>
#include <limits>

using namespace Scene3D::Internal;

namespace Scene3D {

namespace {

struct FbxProp {
	char type = 0;
	QVariant value;			  // scalars and strings
	QList<double> numbers; // arrays
};

struct FbxNode {
	QString name;
	QList<FbxProp> props;
	QList<FbxNode> children;
	const FbxNode *child(const QString &n) const
	{
		for (const FbxNode &c : children) {
			if (c.name == n) {
				return &c;
			}
		}
		return nullptr;
	}
	double number(int i) const
	{
		if (i < 0 || i >= props.size()) {
			return 0;
		}
		return props[i].value.toDouble();
	}
	QString text(int i) const { return i >= 0 && i < props.size() ? props[i].value.toString() : QString(); }
	qint64 id(int i) const { return i >= 0 && i < props.size() ? props[i].value.toLongLong() : 0; }
	QList<double> array(const QString &n) const
	{
		const FbxNode *c = child(n);
		if (!c || c->props.isEmpty()) {
			return {};
		}
		if (!c->props[0].numbers.isEmpty()) {
			return c->props[0].numbers;
		}
		QList<double> out; // ASCII files without "*N { a: … }": the numbers are the properties
		for (const FbxProp &p : c->props) {
			out << p.value.toDouble();
		}
		return out;
	}
};

class FbxBinary
{
public:
	FbxBinary(const QByteArray &d, quint32 version) : m_d(d), m_wide(version >= 7500) { }
	bool parse(FbxNode *root, QString *error)
	{
		qint64 at = 27;
		while (at < m_d.size()) {
			FbxNode n;
			bool end = false;
			if (!node(at, &n, &at, &end, 0)) {
				*error = m_error.isEmpty() ? QStringLiteral("The FBX file is damaged") : m_error;
				return false;
			}
			if (end) {
				break;
			}
			root->children << n;
		}
		return true;
	}

private:
	quint64 word(qint64 at) const
	{
		if (m_wide) {
			return at + 8 <= m_d.size() ? qFromLittleEndian<quint64>(m_d.constData() + at) : 0;
		}
		return at + 4 <= m_d.size() ? qFromLittleEndian<quint32>(m_d.constData() + at) : 0;
	}

	bool node(qint64 at, FbxNode *out, qint64 *next, bool *nullRecord, int depth)
	{
		const int w = m_wide ? 8 : 4;
		if (depth > 64 || at + 3 * w + 1 > m_d.size()) {
			return false;
		}
		const quint64 endOffset = word(at);
		const quint64 numProps = word(at + w);
		const quint64 propLen = word(at + 2 * w);
		const int nameLen = quint8(m_d.at(at + 3 * w));
		if (endOffset == 0) {
			*nullRecord = true;
			*next = at + 3 * w + 1;
			return true;
		}
		if (endOffset > quint64(m_d.size()) || endOffset <= quint64(at)) {
			return false;
		}
		qint64 p = at + 3 * w + 1;
		out->name = QString::fromLatin1(m_d.mid(p, nameLen));
		p += nameLen;
		const qint64 propEnd = p + qint64(propLen);
		for (quint64 i = 0; i < numProps && p < propEnd; ++i) {
			FbxProp prop;
			if (!property(&p, &prop)) {
				return false;
			}
			out->props << prop;
		}
		p = propEnd;
		while (p < qint64(endOffset)) {
			FbxNode child;
			bool end = false;
			qint64 after = 0;
			if (!node(p, &child, &after, &end, depth + 1)) {
				return false;
			}
			p = after;
			if (end) {
				break;
			}
			out->children << child;
		}
		*next = qint64(endOffset);
		return true;
	}

	bool property(qint64 *at, FbxProp *prop)
	{
		qint64 p = *at;
		if (p >= m_d.size()) {
			return false;
		}
		prop->type = m_d.at(p++);
		const auto need = [&](qint64 n) { return p + n <= m_d.size(); };
		switch (prop->type) {
		case 'Y': if (!need(2)) return false; prop->value = qFromLittleEndian<qint16>(m_d.constData() + p); p += 2; break;
		case 'C': if (!need(1)) return false; prop->value = bool(m_d.at(p)); p += 1; break;
		case 'I': if (!need(4)) return false; prop->value = qFromLittleEndian<qint32>(m_d.constData() + p); p += 4; break;
		case 'F': { if (!need(4)) return false; float f; std::memcpy(&f, m_d.constData() + p, 4); prop->value = double(f); p += 4; break; }
		case 'D': { if (!need(8)) return false; double d; std::memcpy(&d, m_d.constData() + p, 8); prop->value = d; p += 8; break; }
		case 'L': if (!need(8)) return false; prop->value = qFromLittleEndian<qint64>(m_d.constData() + p); p += 8; break;
		case 'S': case 'R': {
			if (!need(4)) return false;
			const quint32 len = qFromLittleEndian<quint32>(m_d.constData() + p);
			p += 4;
			if (!need(len)) return false;
			if (prop->type == 'S') {
				prop->value = QString::fromUtf8(m_d.mid(p, len));
			}
			p += len;
			break;
		}
		case 'f': case 'd': case 'l': case 'i': case 'b': {
			if (!need(12)) return false;
			const quint32 count = qFromLittleEndian<quint32>(m_d.constData() + p);
			const quint32 encoding = qFromLittleEndian<quint32>(m_d.constData() + p + 4);
			const quint32 clen = qFromLittleEndian<quint32>(m_d.constData() + p + 8);
			p += 12;
			if (!need(clen) || count > quint32(kMaxVertices * 4)) return false;
			const int esize = (prop->type == 'd' || prop->type == 'l') ? 8 : (prop->type == 'b' ? 1 : 4);
			QByteArray raw = m_d.mid(p, clen);
			p += clen;
			if (encoding == 1) {
				// zlib: qUncompress wants the uncompressed size first (big-endian).
				QByteArray z(4, 0);
				qToBigEndian<quint32>(count * esize, z.data());
				raw = qUncompress(z + raw);
			}
			if (raw.size() < qint64(count) * esize) {
				m_error = QStringLiteral("An FBX array could not be unpacked");
				return false;
			}
			prop->numbers.reserve(count);
			for (quint32 k = 0; k < count; ++k) {
				const char *e = raw.constData() + qint64(k) * esize;
				double v = 0;
				switch (prop->type) {
				case 'f': { float f; std::memcpy(&f, e, 4); v = f; break; }
				case 'd': std::memcpy(&v, e, 8); break;
				case 'l': v = double(qFromLittleEndian<qint64>(e)); break;
				case 'i': v = qFromLittleEndian<qint32>(e); break;
				case 'b': v = quint8(*e); break;
				}
				prop->numbers << v;
			}
			break;
		}
		default:
			m_error = QStringLiteral("Unknown FBX property type");
			return false;
		}
		*at = p;
		return true;
	}

	const QByteArray &m_d;
	bool m_wide;
	QString m_error;
};

// ASCII FBX: "Name: value, value {" … "}" with arrays as "*N { a: 1,2,3 }" (7.x) or plain lists (6.x).
class FbxAscii
{
public:
	explicit FbxAscii(const QByteArray &d) : m_d(d) { }
	bool parse(FbxNode *root, QString *error)
	{
		m_pos = 0;
		if (!children(root, 0)) {
			*error = QStringLiteral("The ASCII FBX file could not be read");
			return false;
		}
		return true;
	}

private:
	void skipSpace()
	{
		while (m_pos < m_d.size()) {
			const char c = m_d.at(m_pos);
			if (c == ';') { // comment to the end of the line
				while (m_pos < m_d.size() && m_d.at(m_pos) != '\n') {
					++m_pos;
				}
			} else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
				++m_pos;
			} else {
				break;
			}
		}
	}
	bool children(FbxNode *parent, int depth)
	{
		if (depth > 64) {
			return false;
		}
		while (true) {
			skipSpace();
			if (m_pos >= m_d.size()) {
				return depth == 0;
			}
			if (m_d.at(m_pos) == '}') {
				++m_pos;
				return depth > 0;
			}
			const qsizetype colon = m_d.indexOf(':', m_pos);
			if (colon < 0) {
				return false;
			}
			FbxNode n;
			n.name = QString::fromLatin1(m_d.mid(m_pos, colon - m_pos)).trimmed();
			m_pos = colon + 1;
			// Values up to "{" or the end of the line.
			QList<FbxProp> values;
			while (true) {
				while (m_pos < m_d.size() && (m_d.at(m_pos) == ' ' || m_d.at(m_pos) == '\t' || m_d.at(m_pos) == ',')) {
					++m_pos;
				}
				if (m_pos >= m_d.size()) {
					break;
				}
				const char c = m_d.at(m_pos);
				if (c == '\n' || c == '\r') {
					// A value list may continue on the next line after a trailing comma.
					qsizetype back = m_pos - 1;
					while (back > 0 && (m_d.at(back) == ' ' || m_d.at(back) == '\t')) {
						--back;
					}
					if (back > 0 && m_d.at(back) == ',') {
						skipSpace();
						continue;
					}
					break;
				}
				if (c == '{') {
					++m_pos;
					if (!children(&n, depth + 1)) {
						return false;
					}
					break;
				}
				if (c == '}') {
					break;
				}
				FbxProp p;
				if (c == '"') {
					const qsizetype end = m_d.indexOf('"', m_pos + 1);
					if (end < 0) {
						return false;
					}
					p.type = 'S';
					p.value = QString::fromUtf8(m_d.mid(m_pos + 1, end - m_pos - 1));
					m_pos = end + 1;
				} else if (c == '*') {
					// "*N {" a: …"}": read the count, the "a:" list becomes the array.
					++m_pos;
					while (m_pos < m_d.size() && m_d.at(m_pos) != '{') {
						++m_pos;
					}
					++m_pos;
					skipSpace();
					const qsizetype a = m_d.indexOf(':', m_pos);
					const qsizetype end = m_d.indexOf('}', m_pos);
					if (a < 0 || end < 0) {
						return false;
					}
					p.type = 'd';
					for (const QByteArray &part : m_d.mid(a + 1, end - a - 1).split(',')) {
						const QByteArray t = part.trimmed();
						if (!t.isEmpty()) {
							p.numbers << t.toDouble();
						}
					}
					m_pos = end + 1;
				} else {
					qsizetype end = m_pos;
					while (end < m_d.size() && !QByteArrayView(",{}\r\n").contains(m_d.at(end))) {
						++end;
					}
					const QByteArray t = m_d.mid(m_pos, end - m_pos).trimmed();
					bool ok = false;
					const qlonglong l = t.toLongLong(&ok);
					if (ok) {
						p.type = 'L';
						p.value = l;
					} else {
						const double d = t.toDouble(&ok);
						p.type = ok ? 'D' : 'S';
						p.value = ok ? QVariant(d) : QVariant(QString::fromLatin1(t));
					}
					m_pos = end;
				}
				values << p;
			}
			n.props = values;
			parent->children << n;
		}
	}
	const QByteArray &m_d;
	qsizetype m_pos = 0;
};

QVector3D fbxVector(const FbxNode *props70, const QString &name, const QVector3D &fallback)
{
	if (!props70) {
		return fallback;
	}
	for (const FbxNode &p : props70->children) {
		if ((p.name == QLatin1String("P") || p.name == QLatin1String("Property")) && p.text(0) == name) {
			const int n = int(p.props.size());
			if (n >= 3) {
				return QVector3D(float(p.number(n - 3)), float(p.number(n - 2)), float(p.number(n - 1)));
			}
		}
	}
	return fallback;
}

QMatrix4x4 fbxLocal(const FbxNode &model)
{
	const FbxNode *props = model.child(QStringLiteral("Properties70"));
	if (!props) {
		props = model.child(QStringLiteral("Properties60"));
	}
	const QVector3D t = fbxVector(props, QStringLiteral("Lcl Translation"), {});
	const QVector3D r = fbxVector(props, QStringLiteral("Lcl Rotation"), {});
	const QVector3D s = fbxVector(props, QStringLiteral("Lcl Scaling"), { 1, 1, 1 });
	const QVector3D pre = fbxVector(props, QStringLiteral("PreRotation"), {});
	QMatrix4x4 m;
	m.translate(t);
	m.rotate(pre.z(), 0, 0, 1);
	m.rotate(pre.y(), 0, 1, 0);
	m.rotate(pre.x(), 1, 0, 0);
	m.rotate(r.z(), 0, 0, 1);
	m.rotate(r.y(), 0, 1, 0);
	m.rotate(r.x(), 1, 0, 0);
	m.scale(s);
	return m;
}

Mesh::Model fbxGeometry(const FbxNode &geom, const QMatrix4x4 &world)
{
	Mesh::Model m;
	const QList<double> v = geom.array(QStringLiteral("Vertices"));
	const QList<double> idx = geom.array(QStringLiteral("PolygonVertexIndex"));
	const int n = int(v.size() / 3);
	m.vertices.reserve(n);
	for (int i = 0; i < n; ++i) {
		m.vertices << world.map(QVector3D(float(v[i * 3]), float(v[i * 3 + 1]), float(v[i * 3 + 2])));
	}
	QList<int> poly;
	for (double d : idx) {
		int k = int(d);
		const bool last = k < 0;
		if (last) {
			k = ~k; // the last index of a polygon is stored as -(i + 1)
		}
		poly << k;
		if (last) {
			for (int i = 1; i + 1 < poly.size(); ++i) {
				if (poly[0] < n && poly[i] < n && poly[i + 1] < n && m.triangles.size() < Mesh::kMaxTriangles) {
					m.triangles.push_back({ poly[0], poly[i], poly[i + 1] });
				}
			}
			poly.clear();
		}
	}
	return m;
}

QString fbxName(const QString &raw)
{
	// "Cube\x00\x01Model" (binary) or "Model::Cube" (ASCII).
	QString n = raw.section(QChar(0), 0, 0);
	if (n.contains(QLatin1String("::"))) {
		n = n.section(QLatin1String("::"), 1);
	}
	return n;
}

} // namespace

bool parseFbx(const QByteArray &data, Scene *scene, QString *error)
{
	FbxNode root;
	if (data.startsWith("Kaydara FBX Binary")) {
		if (data.size() < 27) {
			*error = QStringLiteral("The FBX file is too short");
			return false;
		}
		const quint32 version = qFromLittleEndian<quint32>(data.constData() + 23);
		if (version < 6100) {
			*error = QStringLiteral("FBX files older than 6.1 are not supported");
			return false;
		}
		FbxBinary reader(data, version);
		if (!reader.parse(&root, error)) {
			return false;
		}
	} else {
		FbxAscii reader(data);
		if (!reader.parse(&root, error)) {
			return false;
		}
	}
	const FbxNode *objects = root.child(QStringLiteral("Objects"));
	if (!objects) {
		*error = QStringLiteral("The FBX file has no objects");
		return false;
	}
	// Objects by id, and "OO" connections child → parent.
	QHash<qint64, const FbxNode *> byId;
	for (const FbxNode &o : objects->children) {
		if (!o.props.isEmpty() && (o.props[0].type == 'L' || o.props[0].type == 'I')) {
			byId.insert(o.id(0), &o);
		}
	}
	QHash<qint64, qint64> parentOf;
	QMultiHash<qint64, qint64> childrenOf;
	if (const FbxNode *conns = root.child(QStringLiteral("Connections"))) {
		for (const FbxNode &c : conns->children) {
			if ((c.name == QLatin1String("C") || c.name == QLatin1String("Connect")) && c.text(0) == QLatin1String("OO") && c.props.size() >= 3) {
				parentOf.insert(c.id(1), c.id(2));
				childrenOf.insert(c.id(2), c.id(1));
			}
		}
	}
	const auto worldOf = [&](qint64 modelId) {
		QList<const FbxNode *> chain;
		qint64 id = modelId;
		for (int guard = 0; guard < 64 && byId.contains(id); ++guard) {
			const FbxNode *n = byId.value(id);
			if (n->name != QLatin1String("Model")) {
				break;
			}
			chain.prepend(n);
			id = parentOf.value(id, 0);
		}
		QMatrix4x4 m;
		for (const FbxNode *n : chain) {
			m = m * fbxLocal(*n);
		}
		return m;
	};
	Scene s;
	for (const FbxNode &o : objects->children) {
		if (o.name == QLatin1String("Geometry") && o.child(QStringLiteral("Vertices"))) {
			const qint64 id = o.id(0);
			// Every model that uses this geometry (instancing), or none.
			QList<qint64> models;
			for (auto it = parentOf.constFind(id); it != parentOf.cend() && it.key() == id; ++it) {
				if (byId.value(it.value()) && byId.value(it.value())->name == QLatin1String("Model")) {
					models << it.value();
				}
			}
			if (models.isEmpty()) {
				models << 0;
			}
			for (qint64 model : models) {
				const QMatrix4x4 world = model ? worldOf(model) : QMatrix4x4();
				Mesh::Model mesh = fbxGeometry(o, world);
				if (mesh.triangles.isEmpty()) {
					continue;
				}
				QColor color;
				QString name = model ? fbxName(byId.value(model)->text(1)) : fbxName(o.text(1));
				for (auto it = childrenOf.constFind(model); model && it != childrenOf.cend() && it.key() == model; ++it) {
					const FbxNode *mat = byId.value(it.value());
					if (mat && mat->name == QLatin1String("Material")) {
						const QVector3D c = fbxVector(mat->child(QStringLiteral("Properties70")), QStringLiteral("DiffuseColor"), QVector3D(-1, -1, -1));
						if (c.x() >= 0) {
							color = QColor::fromRgbF(qBound(0.f, c.x(), 1.f), qBound(0.f, c.y(), 1.f), qBound(0.f, c.z(), 1.f));
						}
					}
				}
				s.objects << objectFromWorld(name.isEmpty() ? QStringLiteral("Mesh %1").arg(s.objects.size() + 1) : name, mesh, color);
			}
		} else if (o.name == QLatin1String("Model") && o.child(QStringLiteral("Vertices"))) {
			// FBX 6.x: the mesh sits inside the model.
			Mesh::Model mesh = fbxGeometry(o, fbxLocal(o));
			if (!mesh.triangles.isEmpty()) {
				s.objects << objectFromWorld(fbxName(o.text(0).isEmpty() ? o.text(1) : o.text(0)), mesh, QColor());
			}
		}
	}
	if (s.objects.isEmpty()) {
		*error = QStringLiteral("The FBX file has no meshes");
		return false;
	}
	*scene = s;
	return true;
}

} // namespace Scene3D
