#pragma once

#include <QColor>
#include <QImage>
#include <QList>
#include <QString>
#include <QVector3D>

#include <array>

// 3D models for the Designer Studio's model viewer: OBJ, STL (text and binary) and PLY (text and
// binary little-endian). Only the shape is read (positions and faces, polygons split into
// triangles); materials and textures are not. Drawn by a small software renderer (depth buffer,
// flat shading), so it needs no GPU module.
namespace Mesh {

constexpr qsizetype kMaxTriangles = 5'000'000;

struct Model {
	QList<QVector3D> vertices;
	QList<std::array<int, 3>> triangles;
	QVector3D min, max; // bounds
};

bool load(const QString &path, Model *model, QString *error);
bool parseObj(const QByteArray &data, Model *model, QString *error);
bool parseStl(const QByteArray &data, Model *model, QString *error);
bool parsePly(const QByteArray &data, Model *model, QString *error);

struct View {
	float yaw = 30;	  // degrees around the vertical axis
	float pitch = 20; // degrees up or down
	float zoom = 1;
	bool wireframe = false;
};
QImage render(const Model &model, QSize size, const View &view, const QColor &base, const QColor &background);

} // namespace Mesh
