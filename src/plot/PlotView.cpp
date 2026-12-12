#include "plot/PlotView.h"

#include "theme/ThemeManager.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSlider>
#include <QSplitter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QVector3D>

#include <cmath>

class PlotCanvas : public QWidget
{
public:
	explicit PlotCanvas(PlotView *view) : QWidget(view), m_view(view)
	{
		setMouseTracking(true);
		setMinimumSize(300, 200);
	}

protected:
	QPointF toScreen(double x, double y) const { return { width() / 2.0 + (x - m_cx) * m_scale, height() / 2.0 - (y - m_cy) * m_scale }; }
	QPointF toWorld(const QPointF &p) const { return { m_cx + (p.x() - width() / 2.0) / m_scale, m_cy - (p.y() - height() / 2.0) / m_scale }; }

	void paintEvent(QPaintEvent *) override
	{
		const Theme &theme = RYTE_THEME.theme();
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		p.fillRect(rect(), theme.color("editorBackground"));
		const auto spatialCurves=m_view->curves();
		if (std::any_of(spatialCurves.begin(),spatialCurves.end(),[](const PlotView::Curve &c){return !c.coordinates.isEmpty();})) {
			auto project=[this](const QVector3D &point) { const double a=point.x()*std::cos(m_yaw)-point.z()*std::sin(m_yaw),z=point.x()*std::sin(m_yaw)+point.z()*std::cos(m_yaw); return QPointF(width()/2+a*m_scale,height()/2-(point.y()*std::cos(m_pitch)-z*std::sin(m_pitch))*m_scale); };
			p.setPen(QPen(theme.color("border"),1));
			for(int g=-10;g<=10;++g){p.drawLine(project(QVector3D(-10,0,g)),project(QVector3D(10,0,g)));p.drawLine(project(QVector3D(g,0,-10)),project(QVector3D(g,0,10)));}
			const QList<QColor> colors{theme.color("accent"),theme.color("success"),theme.color("error")};
			for(int axis=0;axis<3;++axis){QVector3D end;end[axis]=5;p.setPen(QPen(colors[axis],2));p.drawLine(project({}),project(end));p.drawText(project(end),QStringList{"x","y","z"}[axis]);}
			for(int c=0;c<spatialCurves.size();++c){QPainterPath path;bool active=false;auto vars=m_view->values();for(int i=0;i<=1000;++i){const double x=-10+i/50.0;vars["x"]=x;vars["u"]=i/1000.0;const auto &curve=spatialCurves[c];QVector3D point;if(curve.coordinates.size()==3)point=QVector3D(curve.coordinates[0].eval(vars),curve.coordinates[1].eval(vars),curve.coordinates[2].eval(vars));else point=QVector3D(x,curve.expr.eval(vars),0);if(!std::isfinite(point.x())||!std::isfinite(point.y())||!std::isfinite(point.z())||point.length()>1e5){active=false;continue;}const auto at=project(point);if(active)path.lineTo(at);else path.moveTo(at);active=true;}p.setPen(QPen(colors[c%3],2));p.drawPath(path);}
			return;
		}
		// grid every 1, 2 or 5 × 10^n so lines stay 40+ px apart
		double step = std::pow(10.0, std::floor(std::log10(40.0 / m_scale)));
		for (double m : { 1.0, 2.0, 5.0, 10.0 }) {
			if (step * m * m_scale >= 40) {
				step *= m;
				break;
			}
		}
		const QPointF tl = toWorld({ 0, 0 }), br = toWorld({ double(width()), double(height()) });
		QColor grid = theme.color("textMuted");
		grid.setAlpha(40);
		QColor axis = theme.color("textMuted");
		p.setFont(QFont(font().family(), 8));
		for (double x = std::floor(tl.x() / step) * step; x <= br.x(); x += step) {
			const double sx = toScreen(x, 0).x();
			p.setPen(std::fabs(x) < step / 2 ? axis : grid);
			p.drawLine(QPointF(sx, 0), QPointF(sx, height()));
			p.setPen(axis);
			if (std::fabs(x) >= step / 2) p.drawText(QPointF(sx + 2, std::clamp(toScreen(0, 0).y() + 12, 12.0, height() - 4.0)), QString::number(x, 'g', 6));
		}
		for (double y = std::floor(br.y() / step) * step; y <= tl.y(); y += step) {
			const double sy = toScreen(0, y).y();
			p.setPen(std::fabs(y) < step / 2 ? axis : grid);
			p.drawLine(QPointF(0, sy), QPointF(width(), sy));
			p.setPen(axis);
			if (std::fabs(y) >= step / 2) p.drawText(QPointF(std::clamp(toScreen(0, 0).x() + 3, 3.0, width() - 40.0), sy - 2), QString::number(y, 'g', 6));
		}
		static const char *colors[] = { "#4e9af1", "#f0883e", "#3fb950", "#d2a8ff", "#ff7b72", "#e3b341" };
		QHash<QString, double> vars = m_view->values();
		const QList<PlotView::Curve> curves = m_view->curves();
		for (int c = 0; c < curves.size(); ++c) {
			QPainterPath path;
			bool pen = false;
			double lastY = 0;
			for (int px = 0; px <= width(); ++px) {
				vars.insert(QStringLiteral("x"), toWorld({ double(px), 0 }).x());
				const double y = curves[c].expr.eval(vars);
				const double sy = toScreen(0, y).y();
				// a jump of more than a screen (tan at pi/2) starts a new piece instead of a vertical line
				if (!std::isfinite(y) || std::fabs(sy) > 1e6 || (pen && std::fabs(sy - lastY) > height())) {
					pen = false;
					if (!std::isfinite(y) || std::fabs(sy) > 1e6) continue;
				}
				pen ? path.lineTo(px, sy) : path.moveTo(px, sy);
				pen = true;
				lastY = sy;
			}
			p.setPen(QPen(QColor(colors[c % 6]), 2));
			p.drawPath(path);
		}
		if (m_hover) {
			const QPointF w = toWorld(m_mouse);
			p.setPen(theme.color("text"));
			p.drawText(QPointF(8, height() - 8), QStringLiteral("x = %1   y = %2").arg(w.x(), 0, 'g', 5).arg(w.y(), 0, 'g', 5));
		}
	}
	void mousePressEvent(QMouseEvent *e) override { m_drag = e->position(); }
	void mouseMoveEvent(QMouseEvent *e) override
	{
		m_mouse = e->position();
		m_hover = true;
		if (e->buttons() & Qt::LeftButton) {
			m_yaw += (e->position().x() - m_drag.x()) * 0.008;
			m_pitch = std::clamp(m_pitch + (e->position().y() - m_drag.y()) * 0.008, -1.5, 1.5);
			m_cx -= (e->position().x() - m_drag.x()) / m_scale;
			m_cy += (e->position().y() - m_drag.y()) / m_scale;
			m_drag = e->position();
		}
		update();
	}
	void leaveEvent(QEvent *) override
	{
		m_hover = false;
		update();
	}
	void wheelEvent(QWheelEvent *e) override
	{
		const QPointF before = toWorld(e->position());
		m_scale = std::clamp(m_scale * std::pow(1.0015, e->angleDelta().y()), 1e-3, 1e6);
		const QPointF after = toWorld(e->position());
		m_cx += before.x() - after.x(); // zoom around the mouse
		m_cy += before.y() - after.y();
		update();
	}
	void mouseDoubleClickEvent(QMouseEvent *) override
	{
		m_cx = m_cy = 0;
		m_yaw = 0.6; m_pitch = 0.4;
		m_scale = 40;
		update();
	}

private:
	PlotView *m_view;
	double m_yaw = 0.6, m_pitch = 0.4;
	double m_cx = 0, m_cy = 0, m_scale = 40; // pixels per unit
	QPointF m_drag, m_mouse;
	bool m_hover = false;
};

PlotView::PlotView(QWidget *parent) : EditorTab(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	auto *split = new QSplitter(this);
	auto *side = new QWidget(split);
	auto *sideLayout = new QVBoxLayout(side);
	auto *bar = new QHBoxLayout;
	m_play = new QToolButton(side);
	m_play->setCheckable(true);
	m_play->setIcon(RYTE_THEME.icon(QStringLiteral("play")));
	m_play->setToolTip(tr("Run time (t counts seconds)"));
	auto *reset = new QToolButton(side);
	reset->setIcon(RYTE_THEME.icon(QStringLiteral("restart")));
	reset->setToolTip(tr("Set t back to 0"));
	bar->addWidget(new QLabel(tr("One formula of x per line"), side), 1);
	bar->addWidget(m_play);
	bar->addWidget(reset);
	sideLayout->addLayout(bar);
	m_edit = new QPlainTextEdit(side);
	m_edit->setPlaceholderText(QStringLiteral("y = a*sin(k*x - w*t)"));
	sideLayout->addWidget(m_edit, 2);
	m_error = new QLabel(side);
	m_error->setWordWrap(true);
	m_error->setStyleSheet(QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("error").name()));
	sideLayout->addWidget(m_error);
	auto *scroll = new QScrollArea(side);
	scroll->setWidgetResizable(true);
	m_sliderBox = new QWidget(scroll);
	m_sliders = new QFormLayout(m_sliderBox);
	scroll->setWidget(m_sliderBox);
	sideLayout->addWidget(scroll, 3);
	auto *hint = new QLabel(tr("Other names become sliders (-10 to 10). Drag to move, wheel to zoom, double-click to reset. Functions: sin cos tan sqrt abs exp ln log10 pow min max floor round; pi, e; trig in radians."), side);
	hint->setWordWrap(true);
	hint->setStyleSheet(QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("textMuted").name()));
	sideLayout->addWidget(hint);
	m_canvas = new PlotCanvas(this);
	split->addWidget(side);
	split->addWidget(m_canvas);
	split->setSizes({ 300, 700 });
	layout->addWidget(split);

	m_timer = new QTimer(this);
	m_timer->setInterval(16);
	connect(m_timer, &QTimer::timeout, this, [this] {
		m_t = m_offset + m_clock.elapsed() / 1000.0;
		m_canvas->update();
	});
	connect(m_play, &QToolButton::toggled, this, [this](bool on) {
		m_play->setIcon(RYTE_THEME.icon(on ? QStringLiteral("pause") : QStringLiteral("play")));
		if (on) {
			m_offset = m_t; // carry on from where it was paused
			m_clock.start();
			m_timer->start();
		} else {
			m_timer->stop();
		}
	});
	connect(reset, &QToolButton::clicked, this, [this] {
		m_t = m_offset = 0;
		m_clock.start();
		m_canvas->update();
	});
	connect(m_edit, &QPlainTextEdit::textChanged, this, &PlotView::parse);
	setFormulas(QStringLiteral("y = a*sin(k*x - w*t)\ny = x^2/10 - 2"));
}

void PlotView::setFormulas(const QString &text)
{
	m_edit->setPlainText(text);
}

QHash<QString, double> PlotView::values() const
{
	QHash<QString, double> v;
	for (auto it = m_params.cbegin(); it != m_params.cend(); ++it) v.insert(it.key(), it.value());
	v.insert(QStringLiteral("t"), m_t);
	return v;
}

void PlotView::parse()
{
	m_curves.clear();
	QStringList errors;
	const QStringList lines = m_edit->toPlainText().split(QLatin1Char('\n'));
	for (int i = 0; i < lines.size(); ++i) {
		QString line = lines[i].section(QLatin1Char('#'), 0, 0).trimmed();
		static const QRegularExpression lhs(QStringLiteral("^(y|f\\s*\\(\\s*x\\s*\\)|[A-Za-z_]\\w*\\s*\\(\\s*x\\s*\\))\\s*="));
		line.remove(lhs);
		if (line.trimmed().isEmpty()) continue;
		Curve c;
		c.text = line;
		QString error;
		QString vector=line.trimmed();
		vector.remove(QRegularExpression(QStringLiteral("^.*?=\\s*")));
		vector.remove(QRegularExpression(QStringLiteral("^new\\s+")));
		if (vector.startsWith(QLatin1String("vec3(")) || vector.startsWith(QLatin1String("Vector3(")) || vector.startsWith(QLatin1String("ray("))) {
			const bool ray=vector.startsWith(QLatin1String("ray("));
			vector=vector.mid(vector.indexOf(QLatin1Char('('))+1);vector=vector.left(vector.lastIndexOf(QLatin1Char(')')));
			QStringList parts;int depth=0,start=0;
			for(int k=0;k<vector.size();++k){if(vector[k]==QLatin1Char('('))++depth;if(vector[k]==QLatin1Char(')'))--depth;if(vector[k]==QLatin1Char(',')&&depth==0){parts<<vector.mid(start,k-start);start=k+1;}}parts<<vector.mid(start);
			if(ray && parts.size()==6){QStringList coordinates;for(int axis=0;axis<3;++axis)coordinates<<QStringLiteral("(%1)+u*(%2)").arg(parts[axis],parts[axis+3]);parts=coordinates;}
			if(parts.size()==3)for(auto part:parts){part.remove(QRegularExpression(QStringLiteral("(?<=\\d)f\\b")));Expr expression;if(!expression.parse(part,&error))break;c.coordinates<<expression;}
			if(c.coordinates.size()!=3){errors<<tr("Line %1: %2").arg(i+1).arg(error.isEmpty()?tr("Expected three vector coordinates."):error);continue;}
			m_curves<<c;continue;
		}
		if (!c.expr.parse(line, &error)) {
			errors << tr("Line %1: %2").arg(i + 1).arg(error);
			continue;
		}
		m_curves << c;
	}
	m_error->setText(errors.join(QLatin1Char('\n')));
	m_error->setVisible(!errors.isEmpty());
	rebuildSliders();
	m_canvas->update();
}

void PlotView::rebuildSliders()
{
	QSet<QString> names;
	for (const Curve &c : m_curves) { names.unite(c.expr.names()); for(const auto &coordinate:c.coordinates) names.unite(coordinate.names()); }
	names.remove(QStringLiteral("u"));
	names.remove(QStringLiteral("x"));
	names.remove(QStringLiteral("t"));
	QStringList sorted(names.cbegin(), names.cend());
	sorted.sort();
	QStringList shown;
	for (int r = 0; r < m_sliders->rowCount(); ++r) {
		if (auto *l = qobject_cast<QLabel *>(m_sliders->itemAt(r, QFormLayout::LabelRole) ? m_sliders->itemAt(r, QFormLayout::LabelRole)->widget() : nullptr)) shown << l->property("param").toString();
	}
	if (shown == sorted) return; // typing inside a formula must not rebuild (and steal focus from) the sliders
	while (m_sliders->rowCount() > 0) m_sliders->removeRow(0);
	for (const QString &name : sorted) {
		if (!m_params.contains(name)) m_params.insert(name, 1.0);
		auto *label = new QLabel(m_sliderBox);
		label->setProperty("param", name);
		auto *slider = new QSlider(Qt::Horizontal, m_sliderBox);
		slider->setRange(-1000, 1000); // -10 to 10 in steps of 0.01
		slider->setValue(int(std::lround(m_params.value(name) * 100)));
		auto show = [label, name](int v) { label->setText(QStringLiteral("%1 = %2").arg(name).arg(v / 100.0, 0, 'f', 2)); };
		show(slider->value());
		connect(slider, &QSlider::valueChanged, this, [this, name, show](int v) {
			show(v);
			m_params[name] = v / 100.0;
			m_canvas->update();
		});
		m_sliders->addRow(label, slider);
	}
}
