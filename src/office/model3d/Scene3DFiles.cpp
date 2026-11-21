// 3D scenes › opening and saving by file type; OBJ (with MTL), STL, PLY and .ryscene3d.
#include "office/model3d/Scene3D.h"

#include "office/model3d/Scene3DInternal.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <cmath>
#include <cstring>
#include <limits>

using namespace Scene3D::Internal;

namespace Scene3D {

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

} // namespace Scene3D
