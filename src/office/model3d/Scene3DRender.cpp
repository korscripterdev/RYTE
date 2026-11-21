// 3D scenes › the software renderer (z-buffer, shading, selection outline) and the camera.
#include "office/model3d/Scene3D.h"

#include "office/model3d/Scene3DInternal.h"

#include <QPainter>

#include <cmath>
#include <cstring>
#include <limits>

using namespace Scene3D::Internal;

namespace Scene3D {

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
