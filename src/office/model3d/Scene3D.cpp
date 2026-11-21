#include "office/model3d/Scene3D.h"
#include "office/model3d/Scene3DInternal.h"

#include <cmath>
#include <cstring>
#include <limits>

using namespace Scene3D::Internal;

namespace Scene3D {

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

// ---- FBX -------------------------------------------------------------------------------------

// ---- Loading and saving ----------------------------------------------------------------------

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

} // namespace Scene3D
