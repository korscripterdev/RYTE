#include "office/Scene3D.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QQuaternion>
#include <QSaveFile>
#include <QUrl>
#include <QVariant>
#include <QtEndian>

#include <cmath>
#include <cstring>
#include <limits>

namespace Scene3D {

namespace {

constexpr qsizetype kMaxVertices = 20'000'000;
constexpr float kPi = 3.14159265358979f;

void finishMesh(Mesh::Model &m)
{
	if (m.vertices.isEmpty()) {
		m.min = m.max = QVector3D();
		return;
	}
	m.min = m.max = m.vertices.first();
	for (const QVector3D &v : std::as_const(m.vertices)) {
		m.min = QVector3D(qMin(m.min.x(), v.x()), qMin(m.min.y(), v.y()), qMin(m.min.z(), v.z()));
		m.max = QVector3D(qMax(m.max.x(), v.x()), qMax(m.max.y(), v.y()), qMax(m.max.z(), v.z()));
	}
}

// A mesh whose vertices are in world space becomes an object with its middle as the position.
Object objectFromWorld(const QString &name, Mesh::Model mesh, const QColor &color)
{
	finishMesh(mesh);
	Object o;
	o.name = name;
	const QVector3D c = (mesh.min + mesh.max) / 2;
	for (QVector3D &v : mesh.vertices) {
		v -= c;
	}
	finishMesh(mesh);
	o.mesh = mesh;
	o.position = c;
	if (color.isValid()) {
		o.color = color;
	}
	return o;
}

QVector3D eulerFromMatrix(const QMatrix4x4 &m, QVector3D *scale)
{
	const QVector3D sx(m(0, 0), m(1, 0), m(2, 0)), sy(m(0, 1), m(1, 1), m(2, 1)), sz(m(0, 2), m(1, 2), m(2, 2));
	*scale = QVector3D(sx.length(), sy.length(), sz.length());
	QMatrix3x3 r;
	for (int i = 0; i < 3; ++i) {
		r(i, 0) = m(i, 0) / qMax(1e-9f, scale->x());
		r(i, 1) = m(i, 1) / qMax(1e-9f, scale->y());
		r(i, 2) = m(i, 2) / qMax(1e-9f, scale->z());
	}
	// R = Rz * Ry * Rx
	const float sy_ = -r(2, 0);
	float x, y, z;
	if (std::fabs(sy_) < 0.99999f) {
		y = std::asin(sy_);
		x = std::atan2(r(2, 1), r(2, 2));
		z = std::atan2(r(1, 0), r(0, 0));
	} else {
		y = sy_ > 0 ? kPi / 2 : -kPi / 2;
		x = std::atan2(-r(1, 2), r(1, 1));
		z = 0;
	}
	return QVector3D(x, y, z) * (180.0f / kPi);
}

} // namespace

QMatrix4x4 Object::matrix() const
{
	QMatrix4x4 m;
	m.translate(position);
	m.rotate(rotation.z(), 0, 0, 1);
	m.rotate(rotation.y(), 0, 1, 0);
	m.rotate(rotation.x(), 1, 0, 0);
	m.scale(scale);
	return m;
}

Mesh::Model worldMesh(const Object &o)
{
	Mesh::Model m = o.mesh;
	const QMatrix4x4 mat = o.matrix();
	for (QVector3D &v : m.vertices) {
		v = mat.map(v);
	}
	finishMesh(m);
	return m;
}

bool Scene::bounds(QVector3D *min, QVector3D *max) const
{
	bool any = false;
	for (const Object &o : objects) {
		if (!o.visible || o.mesh.vertices.isEmpty()) {
			continue;
		}
		const QMatrix4x4 m = o.matrix();
		// The eight corners of the local box are enough for a bounding box.
		for (int i = 0; i < 8; ++i) {
			const QVector3D c((i & 1) ? o.mesh.max.x() : o.mesh.min.x(), (i & 2) ? o.mesh.max.y() : o.mesh.min.y(), (i & 4) ? o.mesh.max.z() : o.mesh.min.z());
			const QVector3D w = m.map(c);
			if (!any) {
				*min = *max = w;
				any = true;
			} else {
				*min = QVector3D(qMin(min->x(), w.x()), qMin(min->y(), w.y()), qMin(min->z(), w.z()));
				*max = QVector3D(qMax(max->x(), w.x()), qMax(max->y(), w.y()), qMax(max->z(), w.z()));
			}
		}
	}
	return any;
}

// ---- glTF ------------------------------------------------------------------------------------

namespace {

struct GltfReader {
	QJsonObject root;
	QList<QByteArray> buffers;
	Scene *scene = nullptr;
	QString error;
	bool draco = false;

	QByteArray view(int index, int *stride)
	{
		const QJsonArray views = root.value(QStringLiteral("bufferViews")).toArray();
		if (index < 0 || index >= views.size()) {
			return QByteArray();
		}
		const QJsonObject v = views.at(index).toObject();
		const int b = v.value(QStringLiteral("buffer")).toInt(-1);
		if (b < 0 || b >= buffers.size()) {
			return QByteArray();
		}
		const qint64 off = qint64(v.value(QStringLiteral("byteOffset")).toDouble());
		const qint64 len = qint64(v.value(QStringLiteral("byteLength")).toDouble());
		*stride = v.value(QStringLiteral("byteStride")).toInt(0);
		if (off < 0 || len < 0 || off + len > buffers[b].size()) {
			return QByteArray();
		}
		return buffers[b].mid(off, len);
	}

	static int componentSize(int type)
	{
		switch (type) {
		case 5120: case 5121: return 1;
		case 5122: case 5123: return 2;
		case 5125: case 5126: return 4;
		default: return 0;
		}
	}

	static int components(const QString &type)
	{
		if (type == QLatin1String("SCALAR")) return 1;
		if (type == QLatin1String("VEC2")) return 2;
		if (type == QLatin1String("VEC3")) return 3;
		if (type == QLatin1String("VEC4")) return 4;
		if (type == QLatin1String("MAT4")) return 16;
		return 0;
	}

	// Every element of an accessor as doubles (count × components).
	bool accessor(int index, QList<double> *out, int *count, int *comps)
	{
		const QJsonArray list = root.value(QStringLiteral("accessors")).toArray();
		if (index < 0 || index >= list.size()) {
			return false;
		}
		const QJsonObject a = list.at(index).toObject();
		const int ctype = a.value(QStringLiteral("componentType")).toInt();
		const int csize = componentSize(ctype);
		*comps = components(a.value(QStringLiteral("type")).toString());
		*count = a.value(QStringLiteral("count")).toInt();
		if (!csize || !*comps || *count < 0 || qint64(*count) * *comps > kMaxVertices * 3) {
			return false;
		}
		if (a.contains(QStringLiteral("sparse"))) {
			error = QStringLiteral("Sparse glTF accessors are not supported");
		}
		out->assign(qsizetype(*count) * *comps, 0.0);
		if (!a.contains(QStringLiteral("bufferView"))) {
			return true; // all zeros
		}
		int stride = 0;
		const QByteArray data = view(a.value(QStringLiteral("bufferView")).toInt(), &stride);
		const qint64 base = qint64(a.value(QStringLiteral("byteOffset")).toDouble());
		const int elem = csize * *comps;
		if (stride <= 0) {
			stride = elem;
		}
		const bool normalized = a.value(QStringLiteral("normalized")).toBool();
		for (int i = 0; i < *count; ++i) {
			const qint64 at = base + qint64(i) * stride;
			if (at < 0 || at + elem > data.size()) {
				return false;
			}
			for (int c = 0; c < *comps; ++c) {
				const char *p = data.constData() + at + c * csize;
				double v = 0;
				switch (ctype) {
				case 5126: { float f; std::memcpy(&f, p, 4); v = f; break; }
				case 5125: v = qFromLittleEndian<quint32>(p); break;
				case 5123: v = qFromLittleEndian<quint16>(p); if (normalized) v /= 65535.0; break;
				case 5122: v = qFromLittleEndian<qint16>(p); if (normalized) v = qMax(-1.0, v / 32767.0); break;
				case 5121: v = quint8(*p); if (normalized) v /= 255.0; break;
				case 5120: v = qint8(*p); if (normalized) v = qMax(-1.0, v / 127.0); break;
				}
				(*out)[qsizetype(i) * *comps + c] = v;
			}
		}
		return true;
	}

	QColor materialColor(int index) const
	{
		const QJsonArray mats = root.value(QStringLiteral("materials")).toArray();
		if (index < 0 || index >= mats.size()) {
			return QColor();
		}
		const QJsonArray f = mats.at(index).toObject().value(QStringLiteral("pbrMetallicRoughness")).toObject().value(QStringLiteral("baseColorFactor")).toArray();
		if (f.size() < 3) {
			return QColor();
		}
		// Linear → sRGB for display.
		const auto s = [](double v) { return int(qBound(0.0, std::pow(qBound(0.0, v, 1.0), 1 / 2.2), 1.0) * 255 + 0.5); };
		return QColor(s(f.at(0).toDouble()), s(f.at(1).toDouble()), s(f.at(2).toDouble()));
	}

	bool addMesh(int meshIndex, const QMatrix4x4 &world, const QString &nodeName)
	{
		const QJsonArray meshes = root.value(QStringLiteral("meshes")).toArray();
		if (meshIndex < 0 || meshIndex >= meshes.size()) {
			return true;
		}
		const QJsonObject mesh = meshes.at(meshIndex).toObject();
		Mesh::Model model;
		QColor color;
		for (const QJsonValue &pv : mesh.value(QStringLiteral("primitives")).toArray()) {
			const QJsonObject prim = pv.toObject();
			if (prim.value(QStringLiteral("extensions")).toObject().contains(QStringLiteral("KHR_draco_mesh_compression"))) {
				draco = true;
				continue;
			}
			const int mode = prim.value(QStringLiteral("mode")).toInt(4);
			if (mode != 4 && mode != 5 && mode != 6) {
				continue; // points and lines
			}
			QList<double> pos;
			int count = 0, comps = 0;
			if (!accessor(prim.value(QStringLiteral("attributes")).toObject().value(QStringLiteral("POSITION")).toInt(-1), &pos, &count, &comps) || comps != 3) {
				continue;
			}
			const int base = int(model.vertices.size());
			if (model.vertices.size() + count > kMaxVertices) {
				error = QStringLiteral("The model has too many vertices");
				return false;
			}
			for (int i = 0; i < count; ++i) {
				model.vertices << world.map(QVector3D(float(pos[i * 3]), float(pos[i * 3 + 1]), float(pos[i * 3 + 2])));
			}
			QList<int> idx;
			if (prim.contains(QStringLiteral("indices"))) {
				QList<double> raw;
				int n = 0, c = 0;
				if (!accessor(prim.value(QStringLiteral("indices")).toInt(), &raw, &n, &c)) {
					continue;
				}
				idx.reserve(raw.size());
				for (double d : raw) {
					idx << int(d);
				}
			} else {
				for (int i = 0; i < count; ++i) {
					idx << i;
				}
			}
			const auto tri = [&](int a, int b, int c) {
				if (a >= 0 && b >= 0 && c >= 0 && a < count && b < count && c < count && model.triangles.size() < Mesh::kMaxTriangles) {
					model.triangles.push_back({ base + a, base + b, base + c });
				}
			};
			if (mode == 4) {
				for (qsizetype i = 0; i + 2 < idx.size(); i += 3) {
					tri(idx[i], idx[i + 1], idx[i + 2]);
				}
			} else if (mode == 5) {
				for (qsizetype i = 0; i + 2 < idx.size(); ++i) {
					(i % 2) ? tri(idx[i + 1], idx[i], idx[i + 2]) : tri(idx[i], idx[i + 1], idx[i + 2]);
				}
			} else {
				for (qsizetype i = 1; i + 1 < idx.size(); ++i) {
					tri(idx[0], idx[i], idx[i + 1]);
				}
			}
			if (!color.isValid()) {
				color = materialColor(prim.value(QStringLiteral("material")).toInt(-1));
			}
		}
		if (!model.vertices.isEmpty()) {
			QString name = mesh.value(QStringLiteral("name")).toString();
			if (!nodeName.isEmpty()) {
				name = nodeName;
			}
			if (name.isEmpty()) {
				name = QStringLiteral("Mesh %1").arg(scene->objects.size() + 1);
			}
			scene->objects << objectFromWorld(name, model, color);
		}
		return true;
	}

	bool node(int index, const QMatrix4x4 &parent, int depth)
	{
		const QJsonArray nodes = root.value(QStringLiteral("nodes")).toArray();
		if (index < 0 || index >= nodes.size() || depth > 64) {
			return true;
		}
		const QJsonObject n = nodes.at(index).toObject();
		QMatrix4x4 local;
		const QJsonArray matrix = n.value(QStringLiteral("matrix")).toArray();
		if (matrix.size() == 16) {
			float v[16];
			for (int i = 0; i < 16; ++i) {
				v[i] = float(matrix.at(i).toDouble());
			}
			local = QMatrix4x4(v).transposed(); // glTF is column-major
		} else {
			const QJsonArray t = n.value(QStringLiteral("translation")).toArray();
			const QJsonArray r = n.value(QStringLiteral("rotation")).toArray();
			const QJsonArray s = n.value(QStringLiteral("scale")).toArray();
			if (t.size() == 3) {
				local.translate(float(t.at(0).toDouble()), float(t.at(1).toDouble()), float(t.at(2).toDouble()));
			}
			if (r.size() == 4) {
				local.rotate(QQuaternion(float(r.at(3).toDouble()), float(r.at(0).toDouble()), float(r.at(1).toDouble()), float(r.at(2).toDouble())));
			}
			if (s.size() == 3) {
				local.scale(float(s.at(0).toDouble()), float(s.at(1).toDouble()), float(s.at(2).toDouble()));
			}
		}
		const QMatrix4x4 world = parent * local;
		if (n.contains(QStringLiteral("mesh")) && !addMesh(n.value(QStringLiteral("mesh")).toInt(), world, n.value(QStringLiteral("name")).toString())) {
			return false;
		}
		for (const QJsonValue &c : n.value(QStringLiteral("children")).toArray()) {
			if (!node(c.toInt(-1), world, depth + 1)) {
				return false;
			}
		}
		return true;
	}

	bool run()
	{
		if (!root.value(QStringLiteral("asset")).toObject().value(QStringLiteral("version")).toString().startsWith(QLatin1Char('2'))) {
			error = QStringLiteral("Only glTF 2.0 is supported");
			return false;
		}
		const QJsonArray scenes = root.value(QStringLiteral("scenes")).toArray();
		const int which = root.value(QStringLiteral("scene")).toInt(0);
		if (!scenes.isEmpty()) {
			for (const QJsonValue &n : scenes.at(qBound(0, which, int(scenes.size()) - 1)).toObject().value(QStringLiteral("nodes")).toArray()) {
				if (!node(n.toInt(-1), QMatrix4x4(), 0)) {
					return false;
				}
			}
		} else {
			for (int i = 0; i < root.value(QStringLiteral("meshes")).toArray().size(); ++i) {
				if (!addMesh(i, QMatrix4x4(), QString())) {
					return false;
				}
			}
		}
		if (draco) {
			scene->warnings << QStringLiteral("Draco-compressed meshes are not supported and were left out");
		}
		if (scene->objects.isEmpty()) {
			if (error.isEmpty()) {
				error = draco ? QStringLiteral("The model only has Draco-compressed meshes, which are not supported") : QStringLiteral("The model has no triangle meshes");
			}
			return false;
		}
		if (!error.isEmpty()) {
			scene->warnings << error;
		}
		return true;
	}
};

} // namespace

bool parseGltf(const QByteArray &json, const QString &folder, Scene *scene, QString *error)
{
	QJsonParseError pe;
	const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
	if (!doc.isObject()) {
		*error = pe.errorString();
		return false;
	}
	GltfReader r;
	r.root = doc.object();
	Scene s;
	r.scene = &s;
	for (const QJsonValue &bv : r.root.value(QStringLiteral("buffers")).toArray()) {
		const QString uri = bv.toObject().value(QStringLiteral("uri")).toString();
		QByteArray data;
		if (uri.startsWith(QLatin1String("data:"))) {
			const qsizetype comma = uri.indexOf(QLatin1Char(','));
			data = QByteArray::fromBase64(uri.mid(comma + 1).toLatin1());
		} else if (!uri.isEmpty() && !folder.isEmpty()) {
			// Only files beside the model or below it: no absolute paths, no "..".
			const QString rel = QUrl::fromPercentEncoding(uri.toUtf8());
			if (QDir::isAbsolutePath(rel) || rel.contains(QLatin1String(".."))) {
				*error = QStringLiteral("The model refers to a buffer outside its folder");
				return false;
			}
			QFile f(QDir(folder).filePath(rel));
			if (!f.open(QIODevice::ReadOnly) || f.size() > 1024LL * 1024 * 1024) {
				*error = QStringLiteral("Cannot read the buffer %1").arg(rel);
				return false;
			}
			data = f.readAll();
		}
		r.buffers << data;
	}
	if (!r.run()) {
		*error = r.error;
		return false;
	}
	*scene = s;
	return true;
}

bool parseGlb(const QByteArray &data, Scene *scene, QString *error)
{
	if (data.size() < 20 || !data.startsWith("glTF") || qFromLittleEndian<quint32>(data.constData() + 4) != 2) {
		*error = QStringLiteral("Not a glTF 2.0 binary (.glb) file");
		return false;
	}
	QByteArray json, bin;
	qint64 at = 12;
	while (at + 8 <= data.size()) {
		const quint32 len = qFromLittleEndian<quint32>(data.constData() + at);
		const quint32 type = qFromLittleEndian<quint32>(data.constData() + at + 4);
		if (at + 8 + qint64(len) > data.size()) {
			break;
		}
		if (type == 0x4E4F534A) {
			json = data.mid(at + 8, len);
		} else if (type == 0x004E4942 && bin.isEmpty()) {
			bin = data.mid(at + 8, len);
		}
		at += 8 + len;
	}
	if (json.isEmpty()) {
		*error = QStringLiteral("The .glb file has no JSON chunk");
		return false;
	}
	QJsonParseError pe;
	const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
	if (!doc.isObject()) {
		*error = pe.errorString();
		return false;
	}
	GltfReader r;
	r.root = doc.object();
	Scene s;
	r.scene = &s;
	const QJsonArray buffers = r.root.value(QStringLiteral("buffers")).toArray();
	for (int i = 0; i < buffers.size(); ++i) {
		const QString uri = buffers.at(i).toObject().value(QStringLiteral("uri")).toString();
		if (i == 0 && uri.isEmpty()) {
			r.buffers << bin;
		} else if (uri.startsWith(QLatin1String("data:"))) {
			r.buffers << QByteArray::fromBase64(uri.mid(uri.indexOf(QLatin1Char(',')) + 1).toLatin1());
		} else {
			r.buffers << QByteArray(); // external files of a .glb are not followed
		}
	}
	if (!r.run()) {
		*error = r.error;
		return false;
	}
	*scene = s;
	return true;
}

// ---- FBX -------------------------------------------------------------------------------------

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

// ---- Loading and saving ----------------------------------------------------------------------

namespace {

// OBJ split by "o" / "g" into objects; the rest goes through Mesh::parseObj.
bool loadObjObjects(const QByteArray &data, Scene *scene, QString *error)
{
	QList<QPair<QString, QByteArray>> parts;
	QByteArray vertexLines;
	QString current = QStringLiteral("Object");
	QByteArray faces;
	int groups = 0;
	for (const QByteArray &rawLine : data.split('\n')) {
		const QByteArray line = rawLine.trimmed();
		if (line.startsWith("v ")) {
			vertexLines += line + '\n';
		} else if (line.startsWith("o ") || line.startsWith("g ")) {
			if (!faces.isEmpty()) {
				parts << qMakePair(current, faces);
				faces.clear();
			}
			current = QString::fromUtf8(line.mid(2)).trimmed();
			++groups;
		} else if (line.startsWith("f ")) {
			faces += line + '\n';
		}
	}
	if (!faces.isEmpty()) {
		parts << qMakePair(current, faces);
	}
	if (groups == 0 || parts.size() <= 1) {
		Mesh::Model m;
		if (!Mesh::parseObj(data, &m, error)) {
			return false;
		}
		scene->objects << objectFromWorld(parts.isEmpty() ? QStringLiteral("Object") : parts.first().first, m, QColor());
		return true;
	}
	for (const auto &part : parts) {
		Mesh::Model m;
		if (!Mesh::parseObj(vertexLines + part.second, &m, error)) {
			return false;
		}
		// Keep only the vertices this part uses.
		QHash<int, int> remap;
		Mesh::Model compact;
		for (const auto &t : m.triangles) {
			std::array<int, 3> nt;
			for (int k = 0; k < 3; ++k) {
				auto it = remap.find(t[k]);
				if (it == remap.end()) {
					it = remap.insert(t[k], int(compact.vertices.size()));
					compact.vertices << m.vertices[t[k]];
				}
				nt[k] = it.value();
			}
			compact.triangles.push_back(nt);
		}
		scene->objects << objectFromWorld(part.first.isEmpty() ? QStringLiteral("Object") : part.first, compact, QColor());
	}
	return true;
}

} // namespace

bool load(const QString &path, Scene *scene, QString *error)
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
	Scene s;
	bool ok = false;
	if (suffix == QLatin1String("gltf")) {
		ok = parseGltf(data, QFileInfo(path).absolutePath(), &s, error);
	} else if (suffix == QLatin1String("glb")) {
		ok = parseGlb(data, &s, error);
	} else if (suffix == QLatin1String("fbx")) {
		ok = parseFbx(data, &s, error);
	} else if (suffix == QLatin1String("ryscene3d")) {
		ok = fromJson(data, &s, error);
	} else if (suffix == QLatin1String("obj")) {
		ok = loadObjObjects(data, &s, error);
	} else {
		Mesh::Model m;
		ok = Mesh::load(path, &m, error);
		if (ok) {
			s.objects << objectFromWorld(QFileInfo(path).completeBaseName(), m, QColor());
		}
	}
	if (ok) {
		*scene = s;
	}
	return ok;
}

QByteArray toObj(const Scene &scene, const QString &mtlName, QByteArray *mtl)
{
	QByteArray out = "# RYTE 3D editor\n";
	if (!mtlName.isEmpty()) {
		out += "mtllib " + mtlName.toUtf8() + '\n';
	}
	if (mtl) {
		*mtl = "# RYTE 3D editor\n";
	}
	int base = 1;
	int index = 0;
	for (const Object &o : scene.objects) {
		const Mesh::Model m = worldMesh(o);
		const QByteArray name = QString(o.name).replace(QLatin1Char(' '), QLatin1Char('_')).toUtf8();
		out += "o " + name + '\n';
		if (mtl) {
			const QByteArray mat = "m" + QByteArray::number(index) + "_" + name;
			*mtl += "newmtl " + mat + "\nKd " + QByteArray::number(o.color.redF(), 'f', 4) + ' ' + QByteArray::number(o.color.greenF(), 'f', 4) + ' '
				+ QByteArray::number(o.color.blueF(), 'f', 4) + "\n\n";
			out += "usemtl " + mat + '\n';
		}
		for (const QVector3D &v : m.vertices) {
			out += "v " + QByteArray::number(v.x(), 'g', 7) + ' ' + QByteArray::number(v.y(), 'g', 7) + ' ' + QByteArray::number(v.z(), 'g', 7) + '\n';
		}
		for (const auto &t : m.triangles) {
			out += "f " + QByteArray::number(t[0] + base) + ' ' + QByteArray::number(t[1] + base) + ' ' + QByteArray::number(t[2] + base) + '\n';
		}
		base += int(m.vertices.size());
		++index;
	}
	return out;
}

QByteArray toStl(const Scene &scene)
{
	QByteArray out(80, 0);
	std::memcpy(out.data(), "RYTE 3D editor", 14);
	quint32 count = 0;
	QByteArray body;
	for (const Object &o : scene.objects) {
		const Mesh::Model m = worldMesh(o);
		for (const auto &t : m.triangles) {
			const QVector3D a = m.vertices[t[0]], b = m.vertices[t[1]], c = m.vertices[t[2]];
			const QVector3D n = QVector3D::crossProduct(b - a, c - a).normalized();
			float v[12] = { n.x(), n.y(), n.z(), a.x(), a.y(), a.z(), b.x(), b.y(), b.z(), c.x(), c.y(), c.z() };
			for (float f : v) {
				char bytes[4];
				qToLittleEndian(f, bytes);
				body.append(bytes, 4);
			}
			body.append(2, 0);
			++count;
		}
	}
	char c[4];
	qToLittleEndian(count, c);
	out.append(c, 4);
	return out + body;
}

QByteArray toPly(const Scene &scene)
{
	QList<QVector3D> vertices;
	QList<QColor> colors;
	QList<std::array<int, 3>> triangles;
	for (const Object &o : scene.objects) {
		const Mesh::Model m = worldMesh(o);
		const int base = int(vertices.size());
		for (const QVector3D &v : m.vertices) {
			vertices << v;
			colors << o.color;
		}
		for (const auto &t : m.triangles) {
			triangles.push_back({ t[0] + base, t[1] + base, t[2] + base });
		}
	}
	QByteArray out = "ply\nformat binary_little_endian 1.0\ncomment RYTE 3D editor\nelement vertex " + QByteArray::number(vertices.size())
		+ "\nproperty float x\nproperty float y\nproperty float z\nproperty uchar red\nproperty uchar green\nproperty uchar blue\nelement face "
		+ QByteArray::number(triangles.size()) + "\nproperty list uchar int vertex_indices\nend_header\n";
	for (qsizetype i = 0; i < vertices.size(); ++i) {
		for (float f : { vertices[i].x(), vertices[i].y(), vertices[i].z() }) {
			char b[4];
			qToLittleEndian(f, b);
			out.append(b, 4);
		}
		out.append(char(colors[i].red())).append(char(colors[i].green())).append(char(colors[i].blue()));
	}
	for (const auto &t : triangles) {
		out.append(char(3));
		for (int k : t) {
			char b[4];
			qToLittleEndian(qint32(k), b);
			out.append(b, 4);
		}
	}
	return out;
}

namespace {

QJsonObject gltfDocument(const Scene &scene, QByteArray *bin)
{
	QJsonArray nodes, meshes, accessors, views, materials;
	QJsonArray sceneNodes;
	for (const Object &o : scene.objects) {
		const Mesh::Model &m = o.mesh;
		if (m.vertices.isEmpty() || m.triangles.isEmpty()) {
			continue;
		}
		// Positions.
		while (bin->size() % 4) {
			bin->append(char(0));
		}
		const qint64 posOffset = bin->size();
		for (const QVector3D &v : m.vertices) {
			for (float f : { v.x(), v.y(), v.z() }) {
				char b[4];
				qToLittleEndian(f, b);
				bin->append(b, 4);
			}
		}
		const qint64 idxOffset = bin->size();
		for (const auto &t : m.triangles) {
			for (int k : t) {
				char b[4];
				qToLittleEndian(quint32(k), b);
				bin->append(b, 4);
			}
		}
		const int posView = int(views.size());
		views.append(QJsonObject { { "buffer", 0 }, { "byteOffset", double(posOffset) }, { "byteLength", double(idxOffset - posOffset) }, { "target", 34962 } });
		views.append(QJsonObject { { "buffer", 0 }, { "byteOffset", double(idxOffset) }, { "byteLength", double(bin->size() - idxOffset) }, { "target", 34963 } });
		const int posAccessor = int(accessors.size());
		accessors.append(QJsonObject { { "bufferView", posView }, { "componentType", 5126 }, { "count", int(m.vertices.size()) }, { "type", "VEC3" },
			{ "min", QJsonArray { m.min.x(), m.min.y(), m.min.z() } }, { "max", QJsonArray { m.max.x(), m.max.y(), m.max.z() } } });
		accessors.append(QJsonObject { { "bufferView", posView + 1 }, { "componentType", 5125 }, { "count", int(m.triangles.size() * 3) }, { "type", "SCALAR" } });
		const auto lin = [](double c) { return std::pow(c, 2.2); };
		materials.append(QJsonObject { { "name", o.name },
			{ "pbrMetallicRoughness", QJsonObject { { "baseColorFactor", QJsonArray { lin(o.color.redF()), lin(o.color.greenF()), lin(o.color.blueF()), 1.0 } }, { "metallicFactor", 0.0 }, { "roughnessFactor", 0.8 } } } });
		meshes.append(QJsonObject { { "name", o.name },
			{ "primitives", QJsonArray { QJsonObject { { "attributes", QJsonObject { { "POSITION", posAccessor } } }, { "indices", posAccessor + 1 }, { "material", int(materials.size()) - 1 } } } } });
		const QQuaternion rot = QQuaternion::fromAxisAndAngle(0, 0, 1, o.rotation.z()) * QQuaternion::fromAxisAndAngle(0, 1, 0, o.rotation.y())
			* QQuaternion::fromAxisAndAngle(1, 0, 0, o.rotation.x());
		QJsonObject node { { "name", o.name }, { "mesh", int(meshes.size()) - 1 }, { "translation", QJsonArray { o.position.x(), o.position.y(), o.position.z() } },
			{ "rotation", QJsonArray { rot.x(), rot.y(), rot.z(), rot.scalar() } }, { "scale", QJsonArray { o.scale.x(), o.scale.y(), o.scale.z() } } };
		if (!o.visible) {
			node.insert(QStringLiteral("extras"), QJsonObject { { "hidden", true } });
		}
		sceneNodes.append(int(nodes.size()));
		nodes.append(node);
	}
	while (bin->size() % 4) {
		bin->append(char(0));
	}
	return QJsonObject { { "asset", QJsonObject { { "version", "2.0" }, { "generator", "RYTE 3D editor" } } }, { "scene", 0 },
		{ "scenes", QJsonArray { QJsonObject { { "nodes", sceneNodes } } } }, { "nodes", nodes }, { "meshes", meshes }, { "materials", materials },
		{ "accessors", accessors }, { "bufferViews", views }, { "buffers", QJsonArray { QJsonObject { { "byteLength", double(bin->size()) } } } } };
}

} // namespace

QByteArray toGlb(const Scene &scene)
{
	QByteArray bin;
	QByteArray json = QJsonDocument(gltfDocument(scene, &bin)).toJson(QJsonDocument::Compact);
	while (json.size() % 4) {
		json.append(' ');
	}
	QByteArray out;
	const auto put = [&out](quint32 v) {
		char b[4];
		qToLittleEndian(v, b);
		out.append(b, 4);
	};
	put(0x46546C67);
	put(2);
	put(quint32(12 + 8 + json.size() + 8 + bin.size()));
	put(quint32(json.size()));
	put(0x4E4F534A);
	out += json;
	put(quint32(bin.size()));
	put(0x004E4942);
	out += bin;
	return out;
}

QByteArray toJson(const Scene &scene)
{
	QJsonArray objects;
	for (const Object &o : scene.objects) {
		QByteArray verts, tris;
		for (const QVector3D &v : o.mesh.vertices) {
			for (float f : { v.x(), v.y(), v.z() }) {
				char b[4];
				qToLittleEndian(f, b);
				verts.append(b, 4);
			}
		}
		for (const auto &t : o.mesh.triangles) {
			for (int k : t) {
				char b[4];
				qToLittleEndian(qint32(k), b);
				tris.append(b, 4);
			}
		}
		objects.append(QJsonObject { { "name", o.name }, { "visible", o.visible }, { "color", o.color.name() },
			{ "position", QJsonArray { o.position.x(), o.position.y(), o.position.z() } }, { "rotation", QJsonArray { o.rotation.x(), o.rotation.y(), o.rotation.z() } },
			{ "scale", QJsonArray { o.scale.x(), o.scale.y(), o.scale.z() } }, { "vertices", QString::fromLatin1(verts.toBase64()) },
			{ "triangles", QString::fromLatin1(tris.toBase64()) } });
	}
	return QJsonDocument(QJsonObject { { "formatVersion", 1 }, { "objects", objects } }).toJson(QJsonDocument::Indented);
}

bool fromJson(const QByteArray &json, Scene *scene, QString *error)
{
	QJsonParseError pe;
	const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
	if (!doc.isObject()) {
		*error = pe.errorString();
		return false;
	}
	const QJsonObject root = doc.object();
	if (root.value(QStringLiteral("formatVersion")).toInt() > 1) {
		*error = QStringLiteral("The scene was made by a newer RYTE");
		return false;
	}
	Scene s;
	const auto vec = [](const QJsonValue &v, const QVector3D &fallback) {
		const QJsonArray a = v.toArray();
		return a.size() == 3 ? QVector3D(float(a.at(0).toDouble()), float(a.at(1).toDouble()), float(a.at(2).toDouble())) : fallback;
	};
	for (const QJsonValue &v : root.value(QStringLiteral("objects")).toArray()) {
		const QJsonObject j = v.toObject();
		Object o;
		o.name = j.value(QStringLiteral("name")).toString().left(200);
		o.visible = j.value(QStringLiteral("visible")).toBool(true);
		o.color = QColor(j.value(QStringLiteral("color")).toString());
		if (!o.color.isValid()) {
			o.color = QColor(0x9a, 0xb4, 0xd6);
		}
		o.position = vec(j.value(QStringLiteral("position")), {});
		o.rotation = vec(j.value(QStringLiteral("rotation")), {});
		o.scale = vec(j.value(QStringLiteral("scale")), { 1, 1, 1 });
		const QByteArray verts = QByteArray::fromBase64(j.value(QStringLiteral("vertices")).toString().toLatin1());
		const QByteArray tris = QByteArray::fromBase64(j.value(QStringLiteral("triangles")).toString().toLatin1());
		const qsizetype nv = verts.size() / 12;
		if (nv > kMaxVertices || tris.size() / 12 > Mesh::kMaxTriangles) {
			*error = QStringLiteral("The scene is too large");
			return false;
		}
		for (qsizetype i = 0; i < nv; ++i) {
			o.mesh.vertices << QVector3D(qFromLittleEndian<float>(verts.constData() + i * 12), qFromLittleEndian<float>(verts.constData() + i * 12 + 4),
				qFromLittleEndian<float>(verts.constData() + i * 12 + 8));
		}
		for (qsizetype i = 0; i + 12 <= tris.size(); i += 12) {
			std::array<int, 3> t { qFromLittleEndian<qint32>(tris.constData() + i), qFromLittleEndian<qint32>(tris.constData() + i + 4),
				qFromLittleEndian<qint32>(tris.constData() + i + 8) };
			if (t[0] < 0 || t[1] < 0 || t[2] < 0 || t[0] >= nv || t[1] >= nv || t[2] >= nv) {
				*error = QStringLiteral("The scene has a triangle with a bad vertex index");
				return false;
			}
			o.mesh.triangles.push_back(t);
		}
		finishMesh(o.mesh);
		s.objects << o;
	}
	*scene = s;
	return true;
}

bool save(const QString &path, const Scene &scene, QString *error)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	QByteArray data;
	if (suffix == QLatin1String("obj")) {
		const QString mtlName = QFileInfo(path).completeBaseName() + QStringLiteral(".mtl");
		QByteArray mtl;
		data = toObj(scene, mtlName, &mtl);
		QSaveFile m(QFileInfo(path).absoluteDir().filePath(mtlName));
		if (!m.open(QIODevice::WriteOnly) || m.write(mtl) < 0 || !m.commit()) {
			*error = m.errorString();
			return false;
		}
	} else if (suffix == QLatin1String("stl")) {
		data = toStl(scene);
	} else if (suffix == QLatin1String("ply")) {
		data = toPly(scene);
	} else if (suffix == QLatin1String("glb")) {
		data = toGlb(scene);
	} else if (suffix == QLatin1String("gltf")) {
		QByteArray bin;
		QJsonObject doc = gltfDocument(scene, &bin);
		QJsonArray buffers { QJsonObject { { "byteLength", double(bin.size()) }, { "uri", QStringLiteral("data:application/octet-stream;base64,") + QString::fromLatin1(bin.toBase64()) } } };
		doc.insert(QStringLiteral("buffers"), buffers);
		data = QJsonDocument(doc).toJson(QJsonDocument::Indented);
	} else if (suffix == QLatin1String("ryscene3d")) {
		data = toJson(scene);
	} else {
		*error = QStringLiteral("RYTE cannot write .%1 files (FBX is read only; save as GLB, OBJ, STL or PLY)").arg(suffix);
		return false;
	}
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(data) < 0 || !f.commit()) {
		*error = f.errorString();
		return false;
	}
	return true;
}

// ---- Primitives and tools --------------------------------------------------------------------

QStringList primitiveNames()
{
	return { QStringLiteral("cube"), QStringLiteral("sphere"), QStringLiteral("cylinder"), QStringLiteral("cone"), QStringLiteral("plane"), QStringLiteral("torus") };
}

Object makePrimitive(Primitive kind, int detail)
{
	detail = qBound(3, detail, 128);
	Mesh::Model m;
	const auto quad = [&m](int a, int b, int c, int d) {
		m.triangles.push_back({ a, b, c });
		m.triangles.push_back({ a, c, d });
	};
	switch (kind) {
	case Primitive::Cube: {
		for (int i = 0; i < 8; ++i) {
			m.vertices << QVector3D((i & 1) ? 0.5f : -0.5f, (i & 2) ? 0.5f : -0.5f, (i & 4) ? 0.5f : -0.5f);
		}
		quad(0, 2, 3, 1); quad(4, 5, 7, 6); quad(0, 1, 5, 4); quad(2, 6, 7, 3); quad(0, 4, 6, 2); quad(1, 3, 7, 5);
		break;
	}
	case Primitive::Plane:
		m.vertices << QVector3D(-0.5f, 0, -0.5f) << QVector3D(0.5f, 0, -0.5f) << QVector3D(0.5f, 0, 0.5f) << QVector3D(-0.5f, 0, 0.5f);
		quad(0, 3, 2, 1);
		break;
	case Primitive::Sphere: {
		const int rings = detail / 2, segs = detail;
		for (int r = 0; r <= rings; ++r) {
			const float phi = kPi * r / rings;
			for (int s = 0; s <= segs; ++s) {
				const float th = 2 * kPi * s / segs;
				m.vertices << QVector3D(0.5f * std::sin(phi) * std::cos(th), 0.5f * std::cos(phi), 0.5f * std::sin(phi) * std::sin(th));
			}
		}
		for (int r = 0; r < rings; ++r) {
			for (int s = 0; s < segs; ++s) {
				const int a = r * (segs + 1) + s, b = a + segs + 1;
				quad(a, a + 1, b + 1, b);
			}
		}
		break;
	}
	case Primitive::Cylinder:
	case Primitive::Cone: {
		const bool cone = kind == Primitive::Cone;
		for (int s = 0; s < detail; ++s) {
			const float th = 2 * kPi * s / detail;
			m.vertices << QVector3D(0.5f * std::cos(th), -0.5f, 0.5f * std::sin(th));
			m.vertices << (cone ? QVector3D(0, 0.5f, 0) : QVector3D(0.5f * std::cos(th), 0.5f, 0.5f * std::sin(th)));
		}
		const int bottom = int(m.vertices.size());
		m.vertices << QVector3D(0, -0.5f, 0) << QVector3D(0, 0.5f, 0);
		for (int s = 0; s < detail; ++s) {
			const int a = s * 2, b = ((s + 1) % detail) * 2;
			quad(a, a + 1, b + 1, b);
			m.triangles.push_back({ bottom, b, a });
			if (!cone) {
				m.triangles.push_back({ bottom + 1, a + 1, b + 1 });
			}
		}
		break;
	}
	case Primitive::Torus: {
		const int segs = detail, sides = qMax(3, detail / 2);
		const float R = 0.35f, r = 0.15f;
		for (int i = 0; i < segs; ++i) {
			const float u = 2 * kPi * i / segs;
			for (int j = 0; j < sides; ++j) {
				const float v = 2 * kPi * j / sides;
				m.vertices << QVector3D((R + r * std::cos(v)) * std::cos(u), r * std::sin(v), (R + r * std::cos(v)) * std::sin(u));
			}
		}
		for (int i = 0; i < segs; ++i) {
			for (int j = 0; j < sides; ++j) {
				const int a = i * sides + j, b = ((i + 1) % segs) * sides + j;
				const int c = ((i + 1) % segs) * sides + (j + 1) % sides, d = i * sides + (j + 1) % sides;
				quad(a, d, c, b);
			}
		}
		break;
	}
	}
	finishMesh(m);
	Object o;
	o.name = primitiveNames().value(int(kind));
	o.name[0] = o.name[0].toUpper();
	o.mesh = m;
	return o;
}

void flipNormals(Object &o)
{
	for (auto &t : o.mesh.triangles) {
		std::swap(t[1], t[2]);
	}
}

void recenter(Object &o)
{
	const QVector3D c = (o.mesh.min + o.mesh.max) / 2;
	if (c.isNull()) {
		return;
	}
	// Moving the vertices by -c moves the object by -M·c in world space; move it back.
	QMatrix4x4 linear = o.matrix();
	linear.setColumn(3, QVector4D(0, 0, 0, 1));
	o.position += linear.map(c);
	for (QVector3D &v : o.mesh.vertices) {
		v -= c;
	}
	finishMesh(o.mesh);
}

void bakeTransform(Object &o)
{
	o.mesh = worldMesh(o);
	o.position = QVector3D();
	o.rotation = QVector3D();
	o.scale = QVector3D(1, 1, 1);
	recenter(o);
}

Object merged(const QList<Object> &objects)
{
	Mesh::Model m;
	for (const Object &o : objects) {
		const Mesh::Model w = worldMesh(o);
		const int base = int(m.vertices.size());
		m.vertices += w.vertices;
		for (const auto &t : w.triangles) {
			m.triangles.push_back({ t[0] + base, t[1] + base, t[2] + base });
		}
	}
	Object out = objectFromWorld(objects.isEmpty() ? QStringLiteral("Merged") : objects.first().name, m, objects.isEmpty() ? QColor() : objects.first().color);
	return out;
}

// ---- Rendering -------------------------------------------------------------------------------

namespace {

struct Frame {
	QMatrix4x4 view, projection;
	QVector3D eye;
	int w = 0, h = 0;
};

Frame frameFor(const Camera &c, QSize size)
{
	Frame f;
	f.w = size.width();
	f.h = size.height();
	const float dist = c.distance / qMax(0.05f, c.zoom);
	const float yaw = c.yaw * kPi / 180, pitch = c.pitch * kPi / 180;
	f.eye = c.target + QVector3D(dist * std::cos(pitch) * std::sin(yaw), dist * std::sin(pitch), dist * std::cos(pitch) * std::cos(yaw));
	f.view.lookAt(f.eye, c.target, QVector3D(0, 1, 0));
	f.projection.perspective(40, float(qMax(1, f.w)) / qMax(1, f.h), qMax(0.001f, dist * 0.01f), dist * 100);
	return f;
}

} // namespace

void Camera::fit(const Scene &scene)
{
	QVector3D mn, mx;
	if (!scene.bounds(&mn, &mx)) {
		target = QVector3D();
		distance = 5;
		return;
	}
	target = (mn + mx) / 2;
	distance = qMax(0.01f, (mx - mn).length() * 1.4f);
	zoom = 1;
}

bool project(const Camera &camera, QSize size, const QVector3D &world, QPointF *screen)
{
	const Frame f = frameFor(camera, size);
	const QVector4D clip = f.projection * f.view * QVector4D(world, 1);
	if (clip.w() <= 1e-6f) {
		return false;
	}
	*screen = QPointF((clip.x() / clip.w() * 0.5 + 0.5) * f.w, (0.5 - clip.y() / clip.w() * 0.5) * f.h);
	return true;
}

void screenRay(const Camera &camera, QSize size, QPointF point, QVector3D *origin, QVector3D *direction)
{
	const Frame f = frameFor(camera, size);
	const QMatrix4x4 inv = (f.projection * f.view).inverted();
	const float nx = float(point.x() / qMax(1, f.w) * 2 - 1), ny = float(1 - point.y() / qMax(1, f.h) * 2);
	const QVector4D a = inv * QVector4D(nx, ny, -1, 1), b = inv * QVector4D(nx, ny, 1, 1);
	const QVector3D pa = a.toVector3DAffine(), pb = b.toVector3DAffine();
	*origin = pa;
	*direction = (pb - pa).normalized();
}

QImage render(const Scene &scene, QSize size, const Camera &camera, const QList<int> &selected, const QColor &background, const QColor &selection,
	QList<int> *ids)
{
	QImage image(size, QImage::Format_RGB32);
	image.fill(background);
	const int w = size.width(), h = size.height();
	if (w <= 0 || h <= 0) {
		return image;
	}
	const Frame f = frameFor(camera, size);
	const QMatrix4x4 vp = f.projection * f.view;
	QList<int> idBuffer(qsizetype(w) * h, -1);
	if (camera.grid) {
		QPainter p(&image);
		p.setRenderHint(QPainter::Antialiasing);
		const float step = std::pow(10.0f, std::floor(std::log10(qMax(0.001f, camera.distance / qMax(0.05f, camera.zoom)) / 2)));
		const int lines = 20;
		const QColor line = background.lightness() > 128 ? QColor(0, 0, 0, 28) : QColor(255, 255, 255, 26);
		for (int i = -lines; i <= lines; ++i) {
			const float c = i * step;
			const float e = lines * step;
			for (int axis = 0; axis < 2; ++axis) {
				const QVector3D a = axis ? QVector3D(c, 0, -e) : QVector3D(-e, 0, c);
				const QVector3D b = axis ? QVector3D(c, 0, e) : QVector3D(e, 0, c);
				QPointF pa, pb;
				if (project(camera, size, a, &pa) && project(camera, size, b, &pb)) {
					p.setPen(QPen(i == 0 ? (axis ? QColor(80, 120, 230, 120) : QColor(230, 80, 80, 120)) : line, 1));
					p.drawLine(pa, pb);
				}
			}
		}
	}
	QList<float> depth(qsizetype(w) * h, std::numeric_limits<float>::infinity());
	QRgb *pixels = reinterpret_cast<QRgb *>(image.bits());
	const QVector3D light = QVector3D(0.4f, 0.8f, 0.5f).normalized();
	for (int oi = 0; oi < scene.objects.size(); ++oi) {
		const Object &o = scene.objects[oi];
		if (!o.visible || o.mesh.triangles.isEmpty()) {
			continue;
		}
		const QMatrix4x4 model = o.matrix();
		const QMatrix4x4 mvp = vp * model;
		QList<QVector3D> screen(o.mesh.vertices.size());
		QList<bool> valid(o.mesh.vertices.size());
		QList<QVector3D> world(o.mesh.vertices.size());
		for (qsizetype i = 0; i < o.mesh.vertices.size(); ++i) {
			const QVector4D clip = mvp * QVector4D(o.mesh.vertices[i], 1);
			world[i] = model.map(o.mesh.vertices[i]);
			valid[i] = clip.w() > 1e-5f;
			if (valid[i]) {
				screen[i] = QVector3D((clip.x() / clip.w() * 0.5f + 0.5f) * w, (0.5f - clip.y() / clip.w() * 0.5f) * h, clip.z() / clip.w());
			}
		}
		const QColor base = o.color;
		if (camera.wireframe) {
			QPainter p(&image);
			p.setRenderHint(QPainter::Antialiasing);
			p.setPen(QPen(selected.contains(oi) ? selection : base, 1));
			for (const auto &t : o.mesh.triangles) {
				if (!valid[t[0]] || !valid[t[1]] || !valid[t[2]]) {
					continue;
				}
				for (int k = 0; k < 3; ++k) {
					const QVector3D &a = screen[t[k]], &b = screen[t[(k + 1) % 3]];
					p.drawLine(QPointF(a.x(), a.y()), QPointF(b.x(), b.y()));
				}
			}
			continue;
		}
		for (const auto &t : o.mesh.triangles) {
			if (!valid[t[0]] || !valid[t[1]] || !valid[t[2]]) {
				continue;
			}
			const QVector3D &a = screen[t[0]], &b = screen[t[1]], &c = screen[t[2]];
			const QVector3D n = QVector3D::crossProduct(world[t[1]] - world[t[0]], world[t[2]] - world[t[0]]);
			const float len = n.length();
			const float shade = 0.25f + 0.75f * (len > 0 ? std::fabs(QVector3D::dotProduct(n / len, light)) : 0.5f);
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
					if (z < -1 || z > 1) {
						continue;
					}
					const qsizetype at = qsizetype(y) * w + x;
					if (z < depth[at]) {
						depth[at] = z;
						pixels[at] = color;
						idBuffer[at] = oi;
					}
				}
			}
		}
	}
	// Outline the selection: a pixel of a selected object next to one that is not.
	if (!selected.isEmpty() && !camera.wireframe) {
		const QRgb sel = selection.rgb();
		QList<int> outline;
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				const int id = idBuffer[qsizetype(y) * w + x];
				if (id < 0 || !selected.contains(id)) {
					continue;
				}
				for (int k = 0; k < 4; ++k) {
					const int nx = x + (k == 0 ? -1 : k == 1 ? 1 : 0), ny = y + (k == 2 ? -1 : k == 3 ? 1 : 0);
					if (nx < 0 || ny < 0 || nx >= w || ny >= h || idBuffer[qsizetype(ny) * w + nx] != id) {
						outline << int(qsizetype(y) * w + x);
						break;
					}
				}
			}
		}
		for (int at : outline) {
			pixels[at] = sel;
		}
	}
	if (ids) {
		*ids = idBuffer;
	}
	return image;
}

} // namespace Scene3D
