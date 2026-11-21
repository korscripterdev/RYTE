#pragma once

// Scene3D's helpers shared by its files (meshes from world space, Euler angles, limits).
#include "office/model3d/Scene3D.h"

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

namespace Scene3D::Internal {

constexpr qsizetype kMaxVertices = 20'000'000;
constexpr float kPi = 3.14159265358979f;

inline void finishMesh(Mesh::Model &m)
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
inline Object objectFromWorld(const QString &name, Mesh::Model mesh, const QColor &color)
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

inline QVector3D eulerFromMatrix(const QMatrix4x4 &m, QVector3D *scale)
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

// The glTF JSON of a scene, its buffers in `bin` (Scene3DGltf.cpp; .gltf and .glb both use it).
QJsonObject gltfDocument(const Scene &scene, QByteArray *bin);

} // namespace Scene3D::Internal
