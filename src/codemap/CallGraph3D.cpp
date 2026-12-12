#include "codemap/CallGraph3D.h"

#include "theme/ThemeManager.h"

#include <QHash>
#include <QMouseEvent>
#include <QPainter>
#include <QRandomGenerator>
#include <QWheelEvent>

#include <algorithm>
#include <numeric>
#include <cmath>

CallGraph3D::CallGraph3D(QWidget *parent) : QWidget(parent)
{
	setMinimumSize(300, 240);
	setMouseTracking(false);
}

void CallGraph3D::setMap(const CodeMap::Map &map)
{
	m_map = map;
	m_nodes.clear();
	m_selected = -1;
	const QList<CodeMap::Function> &fns = m_map.functions;
	QHash<QString, QList<int>> byName; // bare name -> functions
	for (int i = 0; i < fns.size(); ++i) { byName[fns[i].name].append(i); if (!map.compilerBacked && fns[i].shortName() != fns[i].name) byName[fns[i].shortName()].append(i); }
	// keep the most connected functions
	QList<int> degree(fns.size(), 0);
	for (int i = 0; i < fns.size(); ++i) {
		for (const QString &c : fns[i].calls) {
			for (int j : byName.value(c)) {
				if (j != i) {
					++degree[i];
					++degree[j];
				}
			}
		}
	}
	QList<int> order;
	for (int i = 0; i < fns.size(); ++i) {
		if (degree[i] > 0 || map.compilerBacked) order << i;
	}
	std::stable_sort(order.begin(), order.end(), [&degree](int a, int b) { return degree[a] > degree[b]; });
	order = order.mid(0, kMaxNodes);
	QHash<int, int> nodeOf;
	QRandomGenerator rng(42); // the same project gives the same picture
	for (int f : order) {
		nodeOf.insert(f, int(m_nodes.size()));
		m_nodes.append({ f, QVector3D(float(rng.bounded(2.0) - 1), float(rng.bounded(2.0) - 1), float(rng.bounded(2.0) - 1)) * 100, {} });
	}
	for (Node &n : m_nodes) {
		QStringList calls(fns[n.function].calls.cbegin(), fns[n.function].calls.cend());
		calls.sort(); // QSet order changes between runs; the layout must not
		for (const QString &c : calls) {
			for (int j : byName.value(c)) {
				const int to = nodeOf.value(j, -1);
				if (to >= 0 && j != n.function && !n.calls.contains(to)) n.calls << to;
			}
		}
	}
	QHash<QString,QList<int>> readers;
	for(int i=0;i<m_nodes.size();++i) for(const auto &variable:fns[m_nodes[i].function].reads) if(readers[variable].size()<512) readers[variable]<<i;
	for(int i=0;i<m_nodes.size();++i) for(const auto &variable:fns[m_nodes[i].function].writes) for(int reader:readers.value(variable)) if(reader!=i&&!m_nodes[i].data.contains(reader)) m_nodes[i].data<<reader;
	// Fruchterman-Reingold in 3D
	const int n = int(m_nodes.size());
	const double k = 40;
	double temp = 60;
	QList<QVector3D> force(n);
	for (int it = 0; it < (n>400?64:220) && n > 1; ++it) {
		std::fill(force.begin(), force.end(), QVector3D());
		for (int a = 0; a < n; ++a) {
			for (int sample = 0; sample < (n>400?48:n-a-1); ++sample) {
				const int b=n>400?(a*31+it*17+sample*104729)%n:a+1+sample;
				if(b==a)continue;
				QVector3D d = m_nodes[a].pos - m_nodes[b].pos;
				const double len = std::max(0.5f, d.length());
				const QVector3D push = d / float(len) * float(k * k / len);
				force[a] += push;
				force[b] -= push;
			}
		}
		for (int a = 0; a < n; ++a) {
			for (int b : m_nodes[a].calls + m_nodes[a].data) {
				QVector3D d = m_nodes[a].pos - m_nodes[b].pos;
				const double len = std::max(0.5f, d.length());
				const QVector3D pull = d / float(len) * float(len * len / k);
				force[a] -= pull;
				force[b] += pull;
			}
		}
		for (int a = 0; a < n; ++a) {
			const double len = force[a].length();
			if (len > 0) m_nodes[a].pos += force[a] / float(len) * float(std::min(len, temp));
			m_nodes[a].pos *= 0.995f; // a little gravity keeps separate groups from flying off
		}
		temp *= 0.98;
	}
	// centre and scale to about ±1
	QVector3D centre;
	for (const Node &nd : m_nodes) centre += nd.pos;
	if (n > 0) centre /= float(n);
	QList<float> dist;
	for (Node &nd : m_nodes) {
		nd.pos -= centre;
		dist << nd.pos.length();
	}
	std::sort(dist.begin(), dist.end());
	// scale by the 85th percentile so a few far-off functions don't shrink the whole cloud
	const float radius = dist.isEmpty() ? 1 : std::max(1.0f, dist.at(int(dist.size() * 0.85)));
	for (Node &nd : m_nodes) nd.pos /= radius;
	// names only for the 15 most connected, so the cloud stays readable
	QList<int> weight;
	for (const Node &nd : m_nodes) weight << int(nd.calls.size()) + fns[nd.function].references;
	std::sort(weight.begin(), weight.end(), std::greater<int>());
	m_labelMin = weight.isEmpty() ? 0 : weight.at(std::min<int>(14, int(weight.size()) - 1));
	update();
}

QPointF CallGraph3D::project(const QVector3D &p, double *depth) const
{
	const double cy = std::cos(m_yaw), sy = std::sin(m_yaw), cp = std::cos(m_pitch), sp = std::sin(m_pitch);
	const double x = p.x() * cy - p.z() * sy;
	const double z1 = p.x() * sy + p.z() * cy;
	const double y = p.y() * cp - z1 * sp;
	const double z = p.y() * sp + z1 * cp;
	*depth = z;
	const double f = 3.0 / (3.0 + z); // perspective: nearer is bigger
	const double s = std::min(width(), height()) * 0.42 * m_zoom * f;
	return { width() / 2.0 + x * s, height() / 2.0 + y * s };
}

void CallGraph3D::paintEvent(QPaintEvent *)
{
	const Theme &theme = RYTE_THEME.theme();
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	p.fillRect(rect(), theme.color("editorBackground"));
	if (m_nodes.isEmpty()) {
		p.setPen(theme.color("textMuted"));
		p.drawText(rect(), Qt::AlignCenter, tr("No calls between project functions were found."));
		return;
	}
	QList<QPointF> at(m_nodes.size());
	QList<double> depth(m_nodes.size());
	for (int i = 0; i < m_nodes.size(); ++i) at[i] = project(m_nodes[i].pos, &depth[i]);
	const auto affected = m_selected >= 0 ? CodeMap::impacted(m_map, m_map.functions[m_nodes[m_selected].function].name) : QSet<QString>();
	const QColor out(0xf0, 0x88, 0x3e), in(0x4e, 0x9a, 0xf1);
	QColor edge = theme.color("textMuted");
	edge.setAlpha(m_selected >= 0 ? 25 : 60);
	for (int a = 0; a < m_nodes.size(); ++a) {
		for (int b : m_nodes[a].calls) {
			const bool fromSel = a == m_selected, toSel = b == m_selected;
			p.setPen(QPen(fromSel ? out : toSel ? in : edge, fromSel || toSel ? 1.6 : 1));
			p.drawLine(at[a], at[b]);
		}
	}
	for(int a=0;a<m_nodes.size();++a) for(int b:m_nodes[a].data) {QColor color=theme.color("success");color.setAlpha(a==m_selected||b==m_selected?180:25);p.setPen(QPen(color,1,Qt::DashLine));p.drawLine(at[a],at[b]);}
	QList<int> order(m_nodes.size());
	std::iota(order.begin(), order.end(), 0);
	std::sort(order.begin(), order.end(), [&depth](int a, int b) { return depth[a] > depth[b]; }); // far first
	const QFont small(font().family(), 8);
	p.setFont(small);
	QList<std::pair<QPointF, QString>> labels;
	for (int i : order) {
		const CodeMap::Function &f = m_map.functions.at(m_nodes[i].function);
		const double r = (3 + std::min(6.0, std::sqrt(double(m_nodes[i].calls.size() + f.references)))) * 3.0 / (3.0 + depth[i]);
		QColor c = QColor::fromHsv(int(qHash(f.file) % 360), 140, 230);
		if (m_selected >= 0 && i != m_selected) {
			const bool linked = affected.contains(f.name) || m_nodes[m_selected].calls.contains(i);
			if (affected.contains(f.name)) c = out;
			if (!linked) c.setAlpha(70);
		}
		p.setPen(i == m_selected ? QPen(theme.color("text"), 2) : Qt::NoPen);
		p.setBrush(c);
		p.drawEllipse(at[i], r, r);
		if (i == m_selected || (m_selected >= 0 && (m_nodes[m_selected].calls.contains(i) || m_nodes[i].calls.contains(m_selected))) || int(m_nodes[i].calls.size()) + f.references >= m_labelMin) {
			labels.append({ at[i] + QPointF(r + 2, 4), f.shortName() });
		}
	}
	// names after every point, so no point hides them
	for (const auto &[pos, name] : labels) {
		p.setPen(theme.color("editorBackground"));
		for (const QPointF &o : { QPointF(-1, 0), QPointF(1, 0), QPointF(0, -1), QPointF(0, 1) }) p.drawText(pos + o, name);
		p.setPen(theme.color("text"));
		p.drawText(pos, name);
	}
	p.setPen(theme.color("textMuted"));
	QString info = tr("%1 of %2 functions · drag to turn, wheel to zoom, click to pick, double-click to open").arg(m_nodes.size()).arg(m_map.functions.size());
	if (m_selected >= 0) {
		const CodeMap::Function &f = m_map.functions.at(m_nodes[m_selected].function);
		info = QStringLiteral("%1  %2:%3").arg(f.name, f.file).arg(f.line);
	}
	p.drawText(QRectF(8, height() - 22, width() - 16, 18), Qt::AlignLeft | Qt::AlignVCenter, info);
}

int CallGraph3D::nodeAt(const QPointF &pos) const
{
	int best = -1;
	double bestDepth = 1e9;
	for (int i = 0; i < m_nodes.size(); ++i) {
		double d = 0;
		const QPointF s = project(m_nodes[i].pos, &d);
		if (QLineF(s, pos).length() <= 9 && d < bestDepth) {
			best = i;
			bestDepth = d;
		}
	}
	return best;
}

void CallGraph3D::mousePressEvent(QMouseEvent *e)
{
	m_last = e->position();
	m_moved = false;
}

void CallGraph3D::mouseMoveEvent(QMouseEvent *e)
{
	if (!(e->buttons() & Qt::LeftButton)) return;
	const QPointF d = e->position() - m_last;
	if (d.manhattanLength() > 2) m_moved = true;
	m_yaw += d.x() * 0.01;
	m_pitch = std::clamp(m_pitch + d.y() * 0.01, -1.5, 1.5);
	m_last = e->position();
	update();
}

void CallGraph3D::mouseReleaseEvent(QMouseEvent *e)
{
	if (!m_moved) {
		m_selected = nodeAt(e->position());
		update();
	}
}

void CallGraph3D::mouseDoubleClickEvent(QMouseEvent *e)
{
	const int i = nodeAt(e->position());
	if (i >= 0 && activated) {
		const CodeMap::Function &f = m_map.functions.at(m_nodes[i].function);
		activated(f.file, f.line);
	}
}

void CallGraph3D::wheelEvent(QWheelEvent *e)
{
	m_zoom = std::clamp(m_zoom * std::pow(1.0015, e->angleDelta().y()), 0.2, 8.0);
	update();
}
