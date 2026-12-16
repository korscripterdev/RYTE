#include "studio/shader/ShaderEditor.h"
#include "studio/shader/ShaderGraph.h"
#include "theme/ThemeManager.h"

#include <memory>

#include <QBoxLayout>
#include <QClipboard>
#include <QColorDialog>
#include <QColor>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QImage>
#include <QGraphicsEllipseItem>
#include <QGraphicsScene>
#include <QGraphicsTextItem>
#include <QGraphicsView>
#include <QGuiApplication>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QMouseEvent>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QSplitter>
#include <QTimer>
#include <QVector2D>
#include <QAction>
#include <QJsonParseError>
#include <QKeyEvent>
#include <QMessageBox>
#include <QUndoStack>
#include <QUndoCommand>
#include <QUuid>
#include <QToolButton>
#include <QWheelEvent>
#include <functional>
#include <cmath>

// ---- live preview: the generated fragment shader on a fullscreen quad --------------------------
namespace {
constexpr int W = 160, ROW = 22, HEAD = 28;
int nodeHeight(int inputs) { return qMax(48, HEAD + qMax(1, inputs) * ROW); }
} // namespace

// Renders the shader in a private offscreen GL context and shows the result as a plain image.
// A QOpenGLWidget cannot be composited in this app (shared-context + Metal layer paths crash), so
// we keep OpenGL off the widget tree entirely and only paint a QImage.
class ShaderGraphPreview : public QLabel
{
public:
	std::function<void(const QString &)> onError;
	explicit ShaderGraphPreview(QWidget *parent = nullptr) : QLabel(parent)
	{
		setMinimumSize(220, 220);
		setScaledContents(true);
		connect(&m_timer, &QTimer::timeout, this, [this] { renderFrame(); });
		m_timer.start(33);
	}
	~ShaderGraphPreview() override
	{
		if (m_ctx && m_surface && m_ctx->makeCurrent(m_surface)) {
			delete m_fbo;
			m_prog.reset();
			m_ctx->doneCurrent();
		}
		delete m_surface;
	}
	void setFragment(const QString &frag) { m_frag = frag; m_dirty = true; renderFrame(); }
	void clearFragment() { m_frag.clear(); m_ok = false; clear(); }

private:
	bool ensureContext()
	{
		if (m_ctx) {
			return m_ctx->isValid();
		}
		// Force a legacy (compatibility) context: QtWebEngine sets the app's default format to a core
		// profile, where the generated attribute/gl_FragColor shaders will not compile.
		QSurfaceFormat fmt;
		fmt.setRenderableType(QSurfaceFormat::OpenGL);
		fmt.setProfile(QSurfaceFormat::NoProfile);
		fmt.setVersion(2, 1);
		m_surface = new QOffscreenSurface;
		m_surface->setFormat(fmt);
		m_surface->create();
		m_ctx = new QOpenGLContext(this); // independent context: not shared with the app's GL
		m_ctx->setFormat(fmt);
		if (!m_ctx->create() || !m_surface->isValid()) {
			if (onError) onError(QCoreApplication::translate("ShaderEditor","OpenGL is unavailable on this system."));
			return false;
		}
		return true;
	}
	void renderFrame()
	{
		if (m_frag.isEmpty() || !isVisible()) return;
		const int w = width(), h = height();
		if (w <= 0 || h <= 0 || !ensureContext() || !m_ctx->makeCurrent(m_surface)) {
			return;
		}
		QOpenGLFunctions *f = m_ctx->functions();
		if (!m_fbo || m_fbo->size() != QSize(w, h)) {
			delete m_fbo;
			m_fbo = new QOpenGLFramebufferObject(w, h);
		}
		m_fbo->bind();
		if (!m_prog) {
			m_prog = std::make_unique<QOpenGLShaderProgram>();
			m_dirty = true;
			m_clock.start();
		}
		if (m_dirty) {
			compile();
			m_dirty = false;
		}
		f->glViewport(0, 0, w, h);
		f->glClearColor(0.10f, 0.10f, 0.12f, 1.0f);
		f->glClear(GL_COLOR_BUFFER_BIT);
		if (m_ok) {
			m_prog->bind();
			m_prog->setUniformValue("iTime", float(m_clock.elapsed() / 1000.0));
			m_prog->setUniformValue("iResolution", QVector2D(w, h));
			static const GLfloat quad[8] = { -1, -1, 1, -1, -1, 1, 1, 1 };
			m_prog->enableAttributeArray("aPos");
			m_prog->setAttributeArray("aPos", quad, 2);
			f->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
			m_prog->disableAttributeArray("aPos");
			m_prog->release();
		}
		const QImage img = m_fbo->toImage();
		m_fbo->release();
		m_ctx->doneCurrent();
		setPixmap(QPixmap::fromImage(img));
	}
	void compile()
	{
		m_prog->removeAllShaders();
		m_ok = false;
		QString log;
		if (!m_prog->addShaderFromSourceCode(QOpenGLShader::Vertex, ShaderGraph::vertexShader())) log = m_prog->log();
		else if (!m_prog->addShaderFromSourceCode(QOpenGLShader::Fragment, m_frag)) log = m_prog->log();
		else if (!m_prog->link()) log = m_prog->log();
		else m_ok = true;
		if (onError) onError(m_ok ? QString() : log.trimmed());
	}
	QOffscreenSurface *m_surface = nullptr;
	QOpenGLContext *m_ctx = nullptr;
	QOpenGLFramebufferObject *m_fbo = nullptr;
	std::unique_ptr<QOpenGLShaderProgram> m_prog;
	QString m_frag;
	bool m_dirty = true, m_ok = false;
	QElapsedTimer m_clock;
	QTimer m_timer;
};

// ---- node canvas: boxes with input ports (left) and one output port (right), draggable wires ----
class ShaderCanvas : public QGraphicsView
{
public:
	std::function<void(const QJsonObject &)> changed;
	std::function<void(const QString &)> editNode;
	void removeSelected()
	{
		QSet<QString> removed;
		for (auto *item : scene()->selectedItems()) removed.insert(item->data(0).toString());
		if (removed.isEmpty()) return;
		QJsonObject graph = m_graph; QJsonArray nodes, links;
		for (const auto &v : graph.value("nodes").toArray()) if (!removed.contains(v.toObject().value("id").toString())) nodes.append(v);
		for (const auto &v : graph.value("links").toArray()) {
			const auto link = v.toObject();
			if (!removed.contains(link.value("from").toString()) && !removed.contains(link.value("to").toString())) links.append(v);
		}
		graph["nodes"] = nodes; graph["links"] = links; if (changed) changed(graph);
	}
	explicit ShaderCanvas(QWidget *parent = nullptr) : QGraphicsView(new QGraphicsScene, parent)
	{
		scene()->setParent(this);
		setRenderHint(QPainter::Antialiasing);
		setDragMode(QGraphicsView::ScrollHandDrag);
	}
	void setGraph(const QJsonObject &graph)
	{
		m_graph = graph;
		scene()->clear();
		m_out.clear();
		m_in.clear();
		const auto &theme = RYTE_THEME.theme();
		const auto nodes = graph.value(QLatin1String("nodes")).toArray();
		for (int i = 0; i < nodes.size(); ++i) {
			const auto n = nodes[i].toObject();
			const QString id = n.value(QLatin1String("id")).toString(), type = n.value(QLatin1String("type")).toString();
			const QStringList ins = ShaderGraph::inputPorts(type);
			const int h = nodeHeight(ins.size());
			const QPointF pos(n.value(QLatin1String("x")).toDouble(30 + (i % 4) * 190), n.value(QLatin1String("y")).toDouble(30 + (i / 4) * 150));
			auto *box = scene()->addRect(0, 0, W, h, QPen(theme.color("border")), theme.color("surfaceAlt"));
			box->setPos(pos);
			box->setData(0, id);
			box->setFlag(QGraphicsItem::ItemIsMovable);
			box->setFlag(QGraphicsItem::ItemIsSelectable);
			QString label = type;
			if (type == QLatin1String("float")) label += QStringLiteral(" %1").arg(n.value(QLatin1String("v")).toDouble());
			QColor textColor = theme.color("text"), portColor = theme.color("textMuted");
			if (type == QLatin1String("color")) {
				const auto c = n.value("rgba").toArray();
				const auto color = QColor::fromRgbF(qBound(0.0,c.at(0).toDouble(1),1.0),qBound(0.0,c.at(1).toDouble(1),1.0),qBound(0.0,c.at(2).toDouble(1),1.0));
				box->setBrush(color);
				auto linear = [](double v) { return v <= 0.04045 ? v/12.92 : std::pow((v+0.055)/1.055,2.4); };
				const double luminance = 0.2126*linear(color.redF()) + 0.7152*linear(color.greenF()) + 0.0722*linear(color.blueF());
				textColor = portColor = luminance > 0.179 ? QColor(Qt::black) : QColor(Qt::white);
			}
			auto *text = new QGraphicsTextItem(label, box);
			text->setDefaultTextColor(textColor);
			text->setPos(6, 4);
			text->setAcceptedMouseButtons(Qt::NoButton);
			for (int k = 0; k < ins.size(); ++k) {
				auto *p = new QGraphicsEllipseItem(-6, HEAD + k * ROW, 12, 12, box);
				p->setBrush(theme.color("textMuted"));
				p->setData(0, id);
				p->setData(1, ins[k]);
				p->setData(2, QStringLiteral("in"));
				auto *pt = new QGraphicsTextItem(ins[k], box);
				pt->setDefaultTextColor(portColor);
				pt->setPos(10, HEAD - 4 + k * ROW);
				pt->setAcceptedMouseButtons(Qt::NoButton);
				m_in.insert(id + QLatin1Char('\n') + ins[k], pos + QPointF(0, HEAD + 6 + k * ROW));
			}
			if (type != QLatin1String("output")) {
				auto *o = new QGraphicsEllipseItem(W - 6, h / 2 - 6, 12, 12, box);
				o->setBrush(theme.color("accent"));
				o->setData(0, id);
				o->setData(1, QStringLiteral("out"));
				o->setData(2, QStringLiteral("out"));
				m_out.insert(id, pos + QPointF(W, h / 2));
			}
		}
		for (const auto &v : graph.value(QLatin1String("links")).toArray()) {
			const auto l = v.toObject();
			const QPointF from = m_out.value(l.value(QLatin1String("from")).toString());
			const QPointF to = m_in.value(l.value(QLatin1String("to")).toString() + QLatin1Char('\n') + l.value(QLatin1String("toPort")).toString());
			if (from.isNull() || to.isNull()) continue;
			QPainterPath path(from);
			path.cubicTo(from + QPointF(70, 0), to - QPointF(70, 0), to);
			scene()->addPath(path, QPen(theme.color("accent"), 2))->setZValue(-1);
		}
		scene()->setSceneRect(scene()->itemsBoundingRect().adjusted(-60, -60, 100, 100));
	}

protected:
	void mousePressEvent(QMouseEvent *e) override
	{
		if (auto *it = itemAt(e->pos()); it && it->data(2).isValid()) {
			m_src = it->data(0).toString(); m_port = it->data(1).toString(); m_fromInput = it->data(2) == QLatin1String("in"); e->accept(); return;
		}
		QGraphicsView::mousePressEvent(e);
	}
	void mouseReleaseEvent(QMouseEvent *e) override
	{
		QJsonObject graph = m_graph;
		if (!m_src.isEmpty()) {
			bool connected = false;
			for (auto *it : items(e->pos()))
				if ((!m_fromInput && it->data(2) == QLatin1String("in")) || (m_fromInput && it->data(2) == QLatin1String("out"))) {
					if (m_fromInput) addLink(graph,it->data(0).toString(),m_src,m_port);
					else addLink(graph,m_src,it->data(0).toString(),it->data(1).toString());
					connected = true; break;
				}
			if (m_fromInput && !connected) {
				QJsonArray links;
				for (const auto &v : graph.value("links").toArray()) {
					const auto link = v.toObject();
					if (link.value("to") != m_src || link.value("toPort") != m_port) links.append(v);
				}
				graph["links"] = links;
			}
			m_src.clear();
		} else {
			QGraphicsView::mouseReleaseEvent(e);
			auto nodes = graph.value(QLatin1String("nodes")).toArray();
			for (auto *it : scene()->items())
				if (it->flags().testFlag(QGraphicsItem::ItemIsMovable))
					for (int i = 0; i < nodes.size(); ++i) {
						auto n = nodes[i].toObject();
						if (n.value(QLatin1String("id")) == it->data(0).toString()) { n["x"] = it->pos().x(); n["y"] = it->pos().y(); nodes[i] = n; }
					}
			graph["nodes"] = nodes;
		}
		if (graph != m_graph && changed) changed(graph);
	}
	void mouseDoubleClickEvent(QMouseEvent *e) override
	{
		auto *it = itemAt(e->pos());
		while (it && it->data(0).toString().isEmpty()) it = it->parentItem();
		if (it && editNode) editNode(it->data(0).toString());
		else QGraphicsView::mouseDoubleClickEvent(e);
	}
	void keyPressEvent(QKeyEvent *event) override
	{
		if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) { removeSelected(); event->accept(); }
		else QGraphicsView::keyPressEvent(event);
	}
	void wheelEvent(QWheelEvent *event) override
	{
		setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
		const double next = qBound(0.25,transform().m11()*std::pow(1.0015,event->angleDelta().y()),3.0);
		scale(next/transform().m11(),next/transform().m22()); event->accept();
	}

private:
	static void addLink(QJsonObject &graph, const QString &from, const QString &to, const QString &toPort)
	{
		QJsonArray links;
		for (const auto &v : graph.value(QLatin1String("links")).toArray()) {
			const auto l = v.toObject();
			if (l.value(QLatin1String("to")).toString() == to && l.value(QLatin1String("toPort")).toString() == toPort) continue; // one wire per input
			links.append(l);
		}
		links.append(QJsonObject { { "from", from }, { "to", to }, { "toPort", toPort } });
		graph["links"] = links;
	}
	QJsonObject m_graph;
	QString m_src;
	QString m_port;
	bool m_fromInput = false;
	QHash<QString, QPointF> m_out, m_in;
};

static QJsonObject starterGraph()
{
	return QJsonObject {
		{ "nodes", QJsonArray {
			QJsonObject { { "id", "color1" }, { "type", "color" }, { "x", 40 }, { "y", 60 }, { "rgba", QJsonArray { 0.2, 0.5, 1.0, 1.0 } } },
			QJsonObject { { "id", "output1" }, { "type", "output" }, { "x", 300 }, { "y", 70 } } } },
		{ "links", QJsonArray { QJsonObject { { "from", "color1" }, { "to", "output1" }, { "toPort", "color" } } } } };
}

// ---- the editor tab ----------------------------------------------------------------------------
namespace {
class GraphEdit : public QUndoCommand {
public:
	GraphEdit(const QJsonObject &before, const QJsonObject &after, std::function<void(const QJsonObject &)> apply)
		: m_before(before), m_after(after), m_apply(std::move(apply)) {}
	void undo() override { m_apply(m_before); }
	void redo() override { m_apply(m_after); }
private:
	QJsonObject m_before, m_after;
	std::function<void(const QJsonObject &)> m_apply;
};
}
ShaderEditor::ShaderEditor(const QString &path, QWidget *parent) : EditorTab(parent), m_path(path)
{
	setProperty("ryteStudio",QStringLiteral("dev"));
	m_undo = new QUndoStack(this); m_undo->setUndoLimit(100);
	connect(m_undo,&QUndoStack::cleanChanged,this,[this](bool clean){ setModified(!clean); });
	m_canvas = new ShaderCanvas;
	m_canvas->setObjectName(QStringLiteral("ShaderCanvas"));
	m_canvas->setAccessibleName(tr("Shader Graph"));
	m_canvas->setToolTip(tr("Drag between ports to connect. Drag an input into empty space to disconnect. Delete removes selected nodes."));
	m_preview = new ShaderGraphPreview;
	m_error = new QLabel;
	m_error->setWordWrap(true);
	m_error->setStyleSheet(QStringLiteral("color:%1;").arg(RYTE_THEME.theme().color("error").name()));

	auto *palette = new QWidget; m_palette = palette;
	auto *pv = new QVBoxLayout(palette);
	pv->setContentsMargins(4, 4, 4, 4);
	for (const QString &type : ShaderGraph::nodeTypes()) {
		auto *b = new QPushButton(type);
		b->setProperty("shaderType",type); b->setObjectName(QStringLiteral("ShaderAdd_")+type);
		connect(b, &QPushButton::clicked, this, [this, type] { addNode(type); });
		pv->addWidget(b);
	}
	pv->addStretch();
	auto *scroll = new QScrollArea;
	scroll->setWidget(palette);
	scroll->setWidgetResizable(true);
	scroll->setMaximumWidth(120);

	auto *right = new QWidget;
	auto *rv = new QVBoxLayout(right);
	rv->setContentsMargins(0, 0, 0, 0);
	rv->addWidget(m_preview, 1);
	rv->addWidget(m_error);
	auto *copy = new QPushButton(tr("Copy GLSL")); m_copy = copy;
	connect(copy, &QPushButton::clicked, this, [this] { QGuiApplication::clipboard()->setText(m_glsl); });
	auto *exp = new QPushButton(tr("Export…")); m_export = exp;
	connect(exp, &QPushButton::clicked, this, [this] {
		const QString f = QFileDialog::getSaveFileName(this, tr("Export shader"), QString(), tr("GLSL fragment shader (*.frag *.glsl)"));
		if (f.isEmpty()) return;
		QSaveFile out(f);
		const auto bytes = m_glsl.toUtf8();
		if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit())
			QMessageBox::warning(this,tr("Export shader"),tr("Could not save shader: %1").arg(out.errorString()));
	});
	rv->addWidget(copy);
	rv->addWidget(exp);

	auto *split = new QSplitter;
	split->addWidget(scroll);
	split->addWidget(m_canvas);
	split->addWidget(right);
	split->setStretchFactor(1, 1);
	split->setStretchFactor(2, 1);
	auto *lay = new QVBoxLayout(this);
	lay->setContentsMargins(0, 0, 0, 0);
	auto *bar = new QHBoxLayout;
	for (bool undo : {true,false}) {
		auto *action = undo ? m_undo->createUndoAction(this,tr("Undo")) : m_undo->createRedoAction(this,tr("Redo"));
		action->setShortcuts(undo ? QKeySequence::Undo : QKeySequence::Redo);
		action->setShortcutContext(Qt::WidgetWithChildrenShortcut); addAction(action);
		auto *button = new QToolButton(this); button->setDefaultAction(action); button->setToolButtonStyle(Qt::ToolButtonTextOnly); bar->addWidget(button);
	}
	auto *remove = new QPushButton(tr("Delete"),this);
	connect(remove,&QPushButton::clicked,m_canvas,&ShaderCanvas::removeSelected); bar->addWidget(remove); bar->addStretch();
	lay->addLayout(bar);
	lay->addWidget(split);

	m_canvas->changed = [this](const QJsonObject &g) { setGraph(g, true); };
	m_canvas->editNode = [this](const QString &id) { editNode(id); };
	m_preview->onError = [this](const QString &e) { m_error->setText(e); };

	if (!path.isEmpty()) reload();
	else setGraph(starterGraph(), false);
}

QString ShaderEditor::title() const { return m_path.isEmpty() ? tr("Shader")+QStringLiteral(".ryshader") : QFileInfo(m_path).fileName(); }

void ShaderEditor::setGraph(const QJsonObject &graph, bool markModified)
{
	if (markModified) {
		if (m_loadFailed || graph == m_graph) return;
		m_undo->push(new GraphEdit(m_graph,graph,[this](const QJsonObject &g){setGraph(g,false);})); return;
	}
	m_graph = graph;
	m_canvas->setGraph(graph);
	regenerate();
}

void ShaderEditor::regenerate()
{
	const auto r = ShaderGraph::generate(m_graph);
	m_glsl = r.frag; m_copy->setEnabled(!r.frag.isEmpty()); m_export->setEnabled(!r.frag.isEmpty());
	if (r.error.isEmpty()) { m_error->clear(); m_preview->setFragment(r.frag); }
	else { m_preview->clearFragment(); m_error->setText(r.error); }
	bool output = false;
	for (const auto &v : m_graph.value("nodes").toArray()) output |= v.toObject().value("type") == QLatin1String("output");
	for (auto *button : m_palette->findChildren<QPushButton*>()) button->setEnabled(!m_loadFailed && (button->property("shaderType") != QLatin1String("output") || !output));
}

void ShaderEditor::addNode(const QString &type)
{
	if (m_loadFailed || m_graph.value("nodes").toArray().size() >= 512) return;
	++m_counter;
	QJsonObject n { { "id", QUuid::createUuid().toString(QUuid::WithoutBraces) }, { "type", type },
		{ "x", 150 + (m_counter % 4) * 30 }, { "y", 150 + (m_counter % 6) * 28 } };
	if (type == QLatin1String("float")) n["v"] = 0.5;
	if (type == QLatin1String("color")) n["rgba"] = QJsonArray { 1, 1, 1, 1 };
	auto nodes = m_graph.value(QLatin1String("nodes")).toArray();
	nodes.append(n);
	QJsonObject g = m_graph;
	g["nodes"] = nodes;
	setGraph(g, true);
}

void ShaderEditor::editNode(const QString &id)
{
	auto nodes = m_graph.value(QLatin1String("nodes")).toArray();
	for (int i = 0; i < nodes.size(); ++i) {
		auto n = nodes[i].toObject();
		if (n.value(QLatin1String("id")).toString() != id) continue;
		const QString type = n.value(QLatin1String("type")).toString();
		if (type == QLatin1String("float")) {
			bool ok = false;
			const double v = QInputDialog::getDouble(this, tr("Value"), QStringLiteral("float"), n.value(QLatin1String("v")).toDouble(), -1e6, 1e6, 4, &ok);
			if (!ok) return;
			n["v"] = v;
		} else if (type == QLatin1String("color")) {
			const auto c = n.value(QLatin1String("rgba")).toArray();
			const QColor picked = QColorDialog::getColor(QColor::fromRgbF(c.at(0).toDouble(1), c.at(1).toDouble(1), c.at(2).toDouble(1), c.at(3).toDouble(1)),
				this, tr("Colour"), QColorDialog::ShowAlphaChannel);
			if (!picked.isValid()) return;
			n["rgba"] = QJsonArray { picked.redF(), picked.greenF(), picked.blueF(), picked.alphaF() };
		} else return;
		nodes[i] = n;
		QJsonObject g = m_graph;
		g["nodes"] = nodes;
		setGraph(g, true);
		return;
	}
}

void ShaderEditor::setModified(bool on)
{
	if (m_modified == on) return;
	m_modified = on;
	emit modificationChanged(on);
}

bool ShaderEditor::writeTo(const QString &path)
{
	if (m_loadFailed) return false;
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly)) return false;
	const auto bytes = QJsonDocument(m_graph).toJson(QJsonDocument::Indented);
	if (f.write(bytes) != bytes.size()) return false;
	return f.commit();
}

bool ShaderEditor::save()
{
	if (m_path.isEmpty()) return false;
	if (!writeTo(m_path)) return false;
	m_undo->setClean(); setModified(false);
	return true;
}

bool ShaderEditor::saveAs(const QString &path)
{
	if (!writeTo(path)) return false;
	m_path = path;
	m_undo->setClean(); setModified(false);
	emit titleChanged();
	return true;
}

void ShaderEditor::reload()
{
	QFile f(m_path);
	QJsonParseError parse;
	const bool opened = f.open(QIODevice::ReadOnly);
	const auto document = opened && f.size() <= 4*1024*1024 ? QJsonDocument::fromJson(f.readAll(),&parse) : QJsonDocument();
	const auto error = !opened ? f.errorString() : parse.error != QJsonParseError::NoError ? parse.errorString() : !document.isObject() ? tr("Invalid shader file.") : ShaderGraph::validate(document.object(),false);
	m_loadFailed = !error.isEmpty();
	m_canvas->setEnabled(!m_loadFailed); m_palette->setEnabled(!m_loadFailed);
	if (m_loadFailed) { m_glsl.clear(); m_preview->clearFragment(); m_copy->setEnabled(false); m_export->setEnabled(false); m_error->setText(tr("Could not load shader: %1").arg(error)); return; }
	setGraph(document.object(), false); m_undo->clear(); m_undo->setClean(); setModified(false);
}
