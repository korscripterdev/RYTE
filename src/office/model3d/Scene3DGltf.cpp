// 3D scenes › glTF and GLB in and out.
#include "office/model3d/Scene3D.h"

#include "office/model3d/Scene3DInternal.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuaternion>
#include <QUrl>

#include <cmath>
#include <cstring>
#include <limits>

using namespace Scene3D::Internal;

namespace Scene3D {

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

namespace Internal {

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

} // namespace Internal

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

} // namespace Scene3D
