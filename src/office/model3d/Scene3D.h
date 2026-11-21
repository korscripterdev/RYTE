#pragma once

#include "office/model3d/Mesh.h"

#include <QColor>
#include <QImage>
#include <QList>
#include <QMatrix4x4>
#include <QString>
#include <QStringList>
#include <QVector3D>

// The 3D editor's scene: objects, each a triangle mesh with a position, rotation (degrees, X then
// Y then Z) and scale, a colour, a name and a visibility. Read from OBJ (one object per "o"/"g"),
// STL, PLY, glTF 2.0 (.gltf with .bin or data URIs, .glb) and FBX (binary 6.1–7.7 and ASCII);
// written as OBJ (+MTL), STL (binary), PLY (binary) or GLB.
//
// .ryscene3d is RYTE's own form (JSON, meshes as base64 floats) for scenes with everything kept.
namespace Scene3D {

struct Object {
	QString name;
	Mesh::Model mesh; // local coordinates
	QVector3D position;
	QVector3D rotation; // degrees
	QVector3D scale { 1, 1, 1 };
	QColor color { 0x9a, 0xb4, 0xd6 };
	bool visible = true;
	QMatrix4x4 matrix() const;
};

struct Scene {
	QList<Object> objects;
	QStringList warnings; // what an import left out
	bool bounds(QVector3D *min, QVector3D *max) const; // world space; false when empty
};

bool load(const QString &path, Scene *scene, QString *error);
bool parseGltf(const QByteArray &json, const QString &folder, Scene *scene, QString *error);
bool parseGlb(const QByteArray &data, Scene *scene, QString *error);
bool parseFbx(const QByteArray &data, Scene *scene, QString *error);

// Saving by extension: .obj (with a .mtl beside it), .stl, .ply, .glb, .gltf (embedded buffer),
// .ryscene3d. World coordinates for the formats without a scene graph.
bool save(const QString &path, const Scene &scene, QString *error);
QByteArray toGlb(const Scene &scene);
QByteArray toObj(const Scene &scene, const QString &mtlName, QByteArray *mtl);
QByteArray toStl(const Scene &scene);
QByteArray toPly(const Scene &scene);
QByteArray toJson(const Scene &scene);
bool fromJson(const QByteArray &json, Scene *scene, QString *error);

// Primitives centred on the origin, about one unit across.
enum class Primitive { Cube, Sphere, Cylinder, Cone, Plane, Torus };
QStringList primitiveNames(); // untranslated ids: cube, sphere, …
Object makePrimitive(Primitive kind, int detail = 24);

// Mesh tools on one object.
void flipNormals(Object &o);
void recenter(Object &o);				   // the mesh's middle becomes its origin; the object stays put
void bakeTransform(Object &o);			   // the transform goes into the vertices
Object merged(const QList<Object> &objects); // one mesh, world space
Mesh::Model worldMesh(const Object &o);

struct Camera {
	float yaw = 35;
	float pitch = 25;
	float zoom = 1;
	QVector3D target; // looked at; set from the scene's bounds by fit()
	float distance = 5;
	bool wireframe = false;
	bool grid = true;
	void fit(const Scene &scene);
};

// Renders the scene; `ids` (optional) gets the object index under each pixel (-1 for none) so a
// click can pick. The selected objects get an outline colour.
QImage render(const Scene &scene, QSize size, const Camera &camera, const QList<int> &selected, const QColor &background,
	const QColor &selection, QList<int> *ids = nullptr);
// A point on the screen as a ray in world space, for dragging along an axis.
void screenRay(const Camera &camera, QSize size, QPointF point, QVector3D *origin, QVector3D *direction);
// World point → screen; false when behind the camera.
bool project(const Camera &camera, QSize size, const QVector3D &world, QPointF *screen);

} // namespace Scene3D
