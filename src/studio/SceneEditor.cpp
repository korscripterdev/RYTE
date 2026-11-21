#include "studio/SceneEditor.h"

#include "office/EditorKit.h"
#include "studio/GameRuntime.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeDatabase>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QSplitter>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QUuid>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <cmath>

// ---- Schemas: what each component, behaviour and action has --------------------------------

namespace {

struct Field {
	QString key;
	QString label;
	enum Type { Number, Text, Bool, Color, Choice, Image, Sound } type = Number;
	QVariant def;
	QStringList options;
};

struct Kind {
	QString id;
	QString label;
	QList<Field> fields;
};

QString tr(const char *s)
{
	return QCoreApplication::translate("SceneEditor", s);
}

QList<Kind> components()
{
	return {
		{ QStringLiteral("shape"), tr("Shape"),
			{ { QStringLiteral("type"), tr("Type"), Field::Choice, QStringLiteral("rect"), { QStringLiteral("rect"), QStringLiteral("circle") } },
				{ QStringLiteral("width"), tr("Width"), Field::Number, 48 }, { QStringLiteral("height"), tr("Height"), Field::Number, 48 },
				{ QStringLiteral("radius"), tr("Radius"), Field::Number, 24 }, { QStringLiteral("color"), tr("Colour"), Field::Color, QStringLiteral("#4a90e2") },
				{ QStringLiteral("outline"), tr("Outline"), Field::Color, QString() }, { QStringLiteral("round"), tr("Corner radius"), Field::Number, 0 } } },
		{ QStringLiteral("sprite"), tr("Sprite"),
			{ { QStringLiteral("image"), tr("Picture"), Field::Image, QString() }, { QStringLiteral("width"), tr("Width"), Field::Number, 48 },
				{ QStringLiteral("height"), tr("Height"), Field::Number, 48 }, { QStringLiteral("flipX"), tr("Mirror"), Field::Bool, false },
				{ QStringLiteral("frames.cols"), tr("Sheet columns"), Field::Number, 1 }, { QStringLiteral("frames.rows"), tr("Sheet rows"), Field::Number, 1 },
				{ QStringLiteral("frames.fps"), tr("Animation fps"), Field::Number, 8 } } },
		{ QStringLiteral("text"), tr("Text"),
			{ { QStringLiteral("text"), tr("Text ({score} shows a variable)"), Field::Text, QStringLiteral("Text") }, { QStringLiteral("size"), tr("Size"), Field::Number, 28 },
				{ QStringLiteral("color"), tr("Colour"), Field::Color, QStringLiteral("#ffffff") },
				{ QStringLiteral("align"), tr("Align"), Field::Choice, QStringLiteral("center"), { QStringLiteral("left"), QStringLiteral("center"), QStringLiteral("right") } },
				{ QStringLiteral("bold"), tr("Bold"), Field::Bool, false } } },
		{ QStringLiteral("body"), tr("Physics body"),
			{ { QStringLiteral("type"), tr("Type"), Field::Choice, QStringLiteral("dynamic"), { QStringLiteral("dynamic"), QStringLiteral("static"), QStringLiteral("kinematic") } },
				{ QStringLiteral("gravityScale"), tr("Gravity"), Field::Number, 1 }, { QStringLiteral("friction"), tr("Friction"), Field::Number, 0 },
				{ QStringLiteral("bounce"), tr("Bounce"), Field::Number, 0 }, { QStringLiteral("drag"), tr("Air drag"), Field::Number, 0 },
				{ QStringLiteral("maxSpeed"), tr("Top speed"), Field::Number, 4000 } } },
		{ QStringLiteral("collider"), tr("Collider"),
			{ { QStringLiteral("type"), tr("Type"), Field::Choice, QStringLiteral("box"), { QStringLiteral("box"), QStringLiteral("circle") } },
				{ QStringLiteral("width"), tr("Width"), Field::Number, 48 }, { QStringLiteral("height"), tr("Height"), Field::Number, 48 },
				{ QStringLiteral("radius"), tr("Radius"), Field::Number, 24 }, { QStringLiteral("offsetX"), tr("Offset X"), Field::Number, 0 },
				{ QStringLiteral("offsetY"), tr("Offset Y"), Field::Number, 0 }, { QStringLiteral("trigger"), tr("Trigger (no push)"), Field::Bool, false } } },
		{ QStringLiteral("camera"), tr("Camera"),
			{ { QStringLiteral("follow"), tr("Follow this"), Field::Bool, true }, { QStringLiteral("zoom"), tr("Zoom"), Field::Number, 1 },
				{ QStringLiteral("smooth"), tr("Smoothing"), Field::Number, 0.15 } } },
	};
}

QList<Kind> behaviours()
{
	return {
		{ QStringLiteral("platformer"), tr("Platformer (arrows / A D, jump with ↑ or Space)"), { { QStringLiteral("speed"), tr("Speed"), Field::Number, 260 }, { QStringLiteral("jump"), tr("Jump"), Field::Number, 520 } } },
		{ QStringLiteral("topdown"), tr("Top-down movement (arrows / WASD)"), { { QStringLiteral("speed"), tr("Speed"), Field::Number, 220 }, { QStringLiteral("turn"), tr("Turn to face"), Field::Bool, false } } },
		{ QStringLiteral("follow"), tr("Follow another"), { { QStringLiteral("target"), tr("Target name"), Field::Text, QStringLiteral("Player") }, { QStringLiteral("speed"), tr("Speed"), Field::Number, 120 }, { QStringLiteral("distance"), tr("Stop at"), Field::Number, 4 } } },
		{ QStringLiteral("rotate"), tr("Spin"), { { QStringLiteral("speed"), tr("Degrees per second"), Field::Number, 90 } } },
		{ QStringLiteral("move"), tr("Move steadily"), { { QStringLiteral("vx"), tr("X speed"), Field::Number, 100 }, { QStringLiteral("vy"), tr("Y speed"), Field::Number, 0 } } },
		{ QStringLiteral("collectible"), tr("Collectible"), { { QStringLiteral("amount"), tr("Adds"), Field::Number, 1 }, { QStringLiteral("variable"), tr("To variable"), Field::Text, QStringLiteral("score") },
			{ QStringLiteral("by"), tr("Collected by tag"), Field::Text, QStringLiteral("player") }, { QStringLiteral("sound"), tr("Sound"), Field::Sound, QString() } } },
		{ QStringLiteral("hurt"), tr("Hurts on touch"), { { QStringLiteral("amount"), tr("Takes"), Field::Number, 1 }, { QStringLiteral("variable"), tr("From variable"), Field::Text, QStringLiteral("lives") },
			{ QStringLiteral("target"), tr("Hurts tag"), Field::Text, QStringLiteral("player") } } },
		{ QStringLiteral("spawner"), tr("Spawner"), { { QStringLiteral("template"), tr("Template"), Field::Text, QString() }, { QStringLiteral("interval"), tr("Every (seconds)"), Field::Number, 1 } } },
		{ QStringLiteral("wrap"), tr("Wrap around the screen"), {} },
		{ QStringLiteral("destroyOffscreen"), tr("Remove when off screen"), { { QStringLiteral("margin"), tr("Margin"), Field::Number, 200 } } },
		{ QStringLiteral("blink"), tr("Blink"), { { QStringLiteral("rate"), tr("Times per second"), Field::Number, 4 } } },
	};
}

QList<Kind> actionKinds()
{
	const Field target { QStringLiteral("target"), tr("Target (empty = self, other, or a name)"), Field::Text, QString() };
	return {
		{ QStringLiteral("setVar"), tr("Set variable"), { { QStringLiteral("name"), tr("Variable"), Field::Text, QStringLiteral("score") }, { QStringLiteral("value"), tr("Value (expression)"), Field::Text, QStringLiteral("0") } } },
		{ QStringLiteral("addVar"), tr("Add to variable"), { { QStringLiteral("name"), tr("Variable"), Field::Text, QStringLiteral("score") }, { QStringLiteral("value"), tr("Amount (expression)"), Field::Text, QStringLiteral("1") } } },
		{ QStringLiteral("move"), tr("Move by"), { target, { QStringLiteral("dx"), tr("X"), Field::Text, QStringLiteral("0") }, { QStringLiteral("dy"), tr("Y"), Field::Text, QStringLiteral("0") } } },
		{ QStringLiteral("moveTo"), tr("Move to"), { target, { QStringLiteral("x"), tr("X"), Field::Text, QStringLiteral("0") }, { QStringLiteral("y"), tr("Y"), Field::Text, QStringLiteral("0") } } },
		{ QStringLiteral("setVelocity"), tr("Set speed"), { target, { QStringLiteral("vx"), tr("X speed"), Field::Text, QStringLiteral("0") }, { QStringLiteral("vy"), tr("Y speed"), Field::Text, QStringLiteral("0") } } },
		{ QStringLiteral("impulse"), tr("Push"), { target, { QStringLiteral("vx"), tr("X"), Field::Text, QStringLiteral("0") }, { QStringLiteral("vy"), tr("Y"), Field::Text, QStringLiteral("-400") } } },
		{ QStringLiteral("rotate"), tr("Rotate"), { target, { QStringLiteral("degrees"), tr("Degrees"), Field::Text, QStringLiteral("90") } } },
		{ QStringLiteral("spawn"), tr("Create from template"), { { QStringLiteral("template"), tr("Template"), Field::Text, QString() }, { QStringLiteral("x"), tr("X"), Field::Text, QStringLiteral("self.x") },
			{ QStringLiteral("y"), tr("Y"), Field::Text, QStringLiteral("self.y") }, { QStringLiteral("vx"), tr("X speed"), Field::Text, QStringLiteral("0") }, { QStringLiteral("vy"), tr("Y speed"), Field::Text, QStringLiteral("0") } } },
		{ QStringLiteral("destroy"), tr("Remove"), { target } },
		{ QStringLiteral("show"), tr("Show"), { target } },
		{ QStringLiteral("hide"), tr("Hide"), { target } },
		{ QStringLiteral("setText"), tr("Set text"), { target, { QStringLiteral("text"), tr("Text ({score} for variables)"), Field::Text, QString() } } },
		{ QStringLiteral("playSound"), tr("Play sound"), { { QStringLiteral("sound"), tr("Sound"), Field::Sound, QString() } } },
		{ QStringLiteral("changeScene"), tr("Go to scene"), { { QStringLiteral("scene"), tr("Scene file name"), Field::Text, QString() } } },
		{ QStringLiteral("restart"), tr("Restart the scene"), {} },
		{ QStringLiteral("log"), tr("Log a message"), { { QStringLiteral("text"), tr("Text"), Field::Text, QString() } } },
	};
}

QStringList triggerLabels()
{
	return { tr("When the game starts"), tr("Every frame"), tr("When a key is pressed"), tr("While a key is held"), tr("When it touches (tag or name)"), tr("When clicked"),
		tr("Every N seconds") };
}
const QStringList triggerIds { QStringLiteral("start"), QStringLiteral("update"), QStringLiteral("key"), QStringLiteral("keydown"), QStringLiteral("collide"), QStringLiteral("click"),
	QStringLiteral("every") };

QString triggerText(const QString &when)
{
	const QString kind = when.section(QLatin1Char(':'), 0, 0), arg = when.section(QLatin1Char(':'), 1);
	const int i = int(triggerIds.indexOf(kind));
	return i < 0 ? when : arg.isEmpty() ? triggerLabels()[i] : QStringLiteral("%1: %2").arg(triggerLabels()[i], arg);
}

QJsonValue getPath(const QJsonObject &o, const QString &path)
{
	const QStringList parts = path.split(QLatin1Char('.'));
	QJsonValue v = o;
	for (const QString &p : parts) v = v.toObject().value(p);
	return v;
}

void setPath(QJsonObject &o, const QString &path, const QJsonValue &value)
{
	const qsizetype dot = path.indexOf(QLatin1Char('.'));
	if (dot < 0) {
		o.insert(path, value);
		return;
	}
	QJsonObject inner = o.value(path.left(dot)).toObject();
	setPath(inner, path.mid(dot + 1), value);
	o.insert(path.left(dot), inner);
}

// The editor's form rows for one schema: each edits `obj` through `commit`.
void addFields(QFormLayout *form, QWidget *owner, const QList<Field> &fields, const QJsonObject &obj, const QStringList &images, const QStringList &sounds,
	const std::function<void(const QString &, const QJsonValue &)> &commit)
{
	for (const Field &f : fields) {
		const QJsonValue cur = getPath(obj, f.key);
		switch (f.type) {
		case Field::Number: {
			auto *b = new QDoubleSpinBox(owner);
			b->setRange(-1e7, 1e7);
			b->setDecimals(2);
			b->setValue(cur.isDouble() ? cur.toDouble() : f.def.toDouble());
			QObject::connect(b, &QDoubleSpinBox::editingFinished, owner, [b, f, commit] { commit(f.key, b->value()); });
			form->addRow(f.label, b);
			break;
		}
		case Field::Text: {
			auto *e = new QLineEdit(cur.isString() ? cur.toString() : f.def.toString(), owner);
			QObject::connect(e, &QLineEdit::editingFinished, owner, [e, f, commit] { commit(f.key, e->text()); });
			form->addRow(f.label, e);
			break;
		}
		case Field::Bool: {
			auto *c = new QCheckBox(f.label, owner);
			c->setChecked(cur.isBool() ? cur.toBool() : f.def.toBool());
			QObject::connect(c, &QCheckBox::toggled, owner, [f, commit](bool on) { commit(f.key, on); });
			form->addRow(c);
			break;
		}
		case Field::Choice:
		case Field::Image:
		case Field::Sound: {
			auto *c = new QComboBox(owner);
			const QStringList opts = f.type == Field::Choice ? f.options : (QStringList { QString() } + (f.type == Field::Image ? images : sounds));
			c->addItems(opts);
			c->setCurrentText(cur.isString() ? cur.toString() : f.def.toString());
			QObject::connect(c, &QComboBox::textActivated, owner, [f, commit](const QString &t) { commit(f.key, t); });
			form->addRow(f.label, c);
			break;
		}
		case Field::Color: {
			auto *b = new QToolButton(owner);
			const QString value = cur.isString() ? cur.toString() : f.def.toString();
			b->setText(value.isEmpty() ? QStringLiteral("—") : value);
			EditorKit::setSwatch(b, QColor(value));
			QObject::connect(b, &QToolButton::clicked, owner, [b, owner, f, commit] {
				const QColor c = EditorKit::pickColor(owner, QColor(b->text()), f.label, true);
				const QString name = c.isValid() ? (c.alpha() < 255 ? c.name(QColor::HexArgb) : c.name()) : QString();
				b->setText(name.isEmpty() ? QStringLiteral("—") : name);
				EditorKit::setSwatch(b, c);
				commit(f.key, name);
			});
			form->addRow(f.label, b);
			break;
		}
		}
	}
}

// A dialog with the fields of one schema; the filled-in object, or empty when cancelled.
QJsonObject askFields(QWidget *parent, const QString &title, const QList<Field> &fields, const QStringList &images, const QStringList &sounds)
{
	QDialog d(parent);
	d.setWindowTitle(title);
	auto *form = new QFormLayout(&d);
	QJsonObject obj;
	for (const Field &f : fields) {
		if (!f.def.toString().isEmpty() || f.type == Field::Number || f.type == Field::Bool) {
			setPath(obj, f.key, QJsonValue::fromVariant(f.def));
		}
	}
	addFields(form, &d, fields, obj, images, sounds, [&obj](const QString &k, const QJsonValue &v) { setPath(obj, k, v); });
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
	form->addRow(buttons);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	if (d.exec() != QDialog::Accepted) {
		return QJsonObject { { "__cancel", true } };
	}
	// Spin boxes commit on editingFinished, which OK also triggers before closing.
	return obj;
}

QString keyName(QKeyEvent *e)
{
	switch (e->key()) {
	case Qt::Key_Left: return QStringLiteral("ArrowLeft");
	case Qt::Key_Right: return QStringLiteral("ArrowRight");
	case Qt::Key_Up: return QStringLiteral("ArrowUp");
	case Qt::Key_Down: return QStringLiteral("ArrowDown");
	case Qt::Key_Space: return QStringLiteral(" ");
	case Qt::Key_Return:
	case Qt::Key_Enter: return QStringLiteral("Enter");
	case Qt::Key_Escape: return QStringLiteral("Escape");
	case Qt::Key_Shift: return QStringLiteral("Shift");
	case Qt::Key_Control: return QStringLiteral("Control");
	case Qt::Key_Tab: return QStringLiteral("Tab");
	case Qt::Key_Backspace: return QStringLiteral("Backspace");
	default: return e->text().toLower();
	}
}

} // namespace

// ---- View -------------------------------------------------------------------------------------

class GameSceneView : public QWidget
{
public:
	explicit GameSceneView(SceneEditor *editor) : QWidget(editor), m_editor(editor)
	{
		setFocusPolicy(Qt::StrongFocus);
		setMinimumSize(320, 200);
		setMouseTracking(true);
	}
	QPointF pan;	  // world offset of the editor's camera from the scene centre
	double zoom = 1;

	QJsonObject list()
	{
		GameRuntime *r = m_editor->runtime();
		QJsonObject l = r ? r->displayList() : QJsonObject();
		if (!m_editor->playing() && !l.isEmpty()) {
			QJsonObject cam = l.value(QStringLiteral("camera")).toObject();
			const double W = l.value(QStringLiteral("width")).toDouble(960), H = l.value(QStringLiteral("height")).toDouble(540);
			cam.insert(QStringLiteral("x"), W / 2 + pan.x());
			cam.insert(QStringLiteral("y"), H / 2 + pan.y());
			cam.insert(QStringLiteral("zoom"), zoom);
			l.insert(QStringLiteral("camera"), cam);
		}
		return l;
	}

	QSizeF gameSize() const
	{
		return QSizeF(m_editor->scene().value(QStringLiteral("width")).toDouble(960), m_editor->scene().value(QStringLiteral("height")).toDouble(540));
	}
	QPointF toWorld(QPointF widget) const
	{
		const QSizeF g = gameSize();
		const QPointF s = GameRuntime::toGame(QRectF(rect()), g, widget);
		return QPointF((s.x() - g.width() / 2) / zoom + g.width() / 2 + pan.x(), (s.y() - g.height() / 2) / zoom + g.height() / 2 + pan.y());
	}
	QPointF toWidget(QPointF world) const
	{
		const QSizeF g = gameSize();
		const double sc = qMin(width() / g.width(), height() / g.height());
		const QPointF origin((width() - g.width() * sc) / 2, (height() - g.height() * sc) / 2);
		const QPointF s((world.x() - g.width() / 2 - pan.x()) * zoom + g.width() / 2, (world.y() - g.height() / 2 - pan.y()) * zoom + g.height() / 2);
		return origin + s * sc;
	}
	double widgetScale() const
	{
		const QSizeF g = gameSize();
		return qMin(width() / g.width(), height() / g.height()) * zoom;
	}

	static QSizeF entitySize(const QJsonObject &e)
	{
		const QJsonObject c = e.value(QStringLiteral("components")).toObject();
		for (const char *k : { "collider", "shape", "sprite" }) {
			const QJsonObject o = c.value(QLatin1String(k)).toObject();
			if (o.isEmpty()) continue;
			if (o.value(QStringLiteral("type")).toString() == QLatin1String("circle")) {
				const double r = o.value(QStringLiteral("radius")).toDouble(24);
				return QSizeF(2 * r, 2 * r);
			}
			return QSizeF(o.value(QStringLiteral("width")).toDouble(48), o.value(QStringLiteral("height")).toDouble(48));
		}
		if (c.contains(QStringLiteral("text"))) {
			const double s = c.value(QStringLiteral("text")).toObject().value(QStringLiteral("size")).toDouble(28);
			return QSizeF(s * 4, s * 1.4);
		}
		return QSizeF(24, 24);
	}

	QString entityAt(QPointF widget) const
	{
		const QPointF w = toWorld(widget);
		const QJsonArray ents = m_editor->scene().value(QStringLiteral("entities")).toArray();
		for (qsizetype i = ents.size() - 1; i >= 0; --i) {
			const QJsonObject e = ents[i].toObject();
			const QSizeF s = entitySize(e);
			const QRectF r(e.value(QStringLiteral("x")).toDouble() - s.width() / 2 * e.value(QStringLiteral("scaleX")).toDouble(1),
				e.value(QStringLiteral("y")).toDouble() - s.height() / 2 * e.value(QStringLiteral("scaleY")).toDouble(1), s.width() * e.value(QStringLiteral("scaleX")).toDouble(1),
				s.height() * e.value(QStringLiteral("scaleY")).toDouble(1));
			if (r.normalized().contains(w)) return e.value(QStringLiteral("id")).toString();
		}
		return QString();
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.fillRect(rect(), palette().color(QPalette::Window).darker(115));
		GameRuntime *r = m_editor->runtime();
		const QJsonObject l = list();
		if (r && !l.isEmpty()) {
			r->paint(p, QRectF(rect()), l);
		} else {
			p.setPen(palette().color(QPalette::Text));
			p.drawText(rect(), Qt::AlignCenter, SceneEditor::tr("Games need RYTE built with Qt QML (the JavaScript engine)"));
			return;
		}
		if (m_editor->playing()) {
			p.setPen(QColor(255, 80, 80));
			p.drawText(rect().adjusted(8, 6, -8, -6), Qt::AlignTop | Qt::AlignLeft, SceneEditor::tr("● Playing — Esc or ■ stops"));
			const QStringList errs = r->errors();
			if (!errs.isEmpty()) {
				p.setPen(QColor(255, 200, 80));
				p.drawText(rect().adjusted(8, 26, -8, -6), Qt::AlignTop | Qt::AlignLeft, errs.join(QLatin1Char('\n')));
			}
			return;
		}
		// The selection, with the scene's screen area dashed.
		const QJsonObject e = [this] {
			for (const QJsonValue &v : m_editor->scene().value(QStringLiteral("entities")).toArray())
				if (v.toObject().value(QStringLiteral("id")).toString() == m_editor->selected()) return v.toObject();
			return QJsonObject();
		}();
		if (!e.isEmpty()) {
			const QSizeF s = entitySize(e);
			const double sc = widgetScale();
			const QPointF c = m_dragging ? toWidget(m_dragPos) : toWidget(QPointF(e.value(QStringLiteral("x")).toDouble(), e.value(QStringLiteral("y")).toDouble()));
			const QRectF box(c.x() - s.width() * sc * std::fabs(e.value(QStringLiteral("scaleX")).toDouble(1)) / 2,
				c.y() - s.height() * sc * std::fabs(e.value(QStringLiteral("scaleY")).toDouble(1)) / 2, s.width() * sc * std::fabs(e.value(QStringLiteral("scaleX")).toDouble(1)),
				s.height() * sc * std::fabs(e.value(QStringLiteral("scaleY")).toDouble(1)));
			p.setPen(QPen(QColor(0xff, 0xb0, 0x20), 1.5, Qt::DashLine));
			p.setBrush(Qt::NoBrush);
			p.drawRect(box.adjusted(-2, -2, 2, 2));
		}
		p.setPen(palette().color(QPalette::PlaceholderText));
		p.drawText(rect().adjusted(8, 6, -8, -6), Qt::AlignBottom | Qt::AlignLeft, SceneEditor::tr("Drag to move · right-drag pans · wheel zooms · ▶ plays"));
	}

	void mousePressEvent(QMouseEvent *e) override
	{
		setFocus();
		if (m_editor->playing()) {
			GameRuntime *r = m_editor->runtime();
			const QPointF g = GameRuntime::toGame(QRectF(rect()), gameSize(), e->position());
			r->input(QStringLiteral("mousedown"), QString(), g.x(), g.y());
			return;
		}
		m_press = e->position();
		if (e->button() == Qt::RightButton || e->button() == Qt::MiddleButton) {
			m_panning = true;
			return;
		}
		const QString id = entityAt(e->position());
		m_editor->select(id);
		if (!id.isEmpty()) {
			for (const QJsonValue &v : m_editor->scene().value(QStringLiteral("entities")).toArray()) {
				if (v.toObject().value(QStringLiteral("id")).toString() == id) {
					m_start = QPointF(v.toObject().value(QStringLiteral("x")).toDouble(), v.toObject().value(QStringLiteral("y")).toDouble());
				}
			}
			m_dragging = true;
			m_dragPos = m_start;
		}
	}
	void mouseMoveEvent(QMouseEvent *e) override
	{
		if (m_editor->playing()) {
			const QPointF g = GameRuntime::toGame(QRectF(rect()), gameSize(), e->position());
			m_editor->runtime()->input(QStringLiteral("mousemove"), QString(), g.x(), g.y());
			return;
		}
		if (m_panning) {
			const QPointF d = (e->position() - m_press) / widgetScale();
			m_press = e->position();
			pan -= d;
			update();
		} else if (m_dragging) {
			QPointF p = m_start + (e->position() - m_press) / widgetScale();
			if (!(e->modifiers() & Qt::AltModifier)) {
				p = QPointF(std::round(p.x() / 8) * 8, std::round(p.y() / 8) * 8); // 8 px grid, Alt for free
			}
			m_dragPos = p;
			update();
		}
	}
	void mouseReleaseEvent(QMouseEvent *e) override
	{
		if (m_editor->playing()) {
			m_editor->runtime()->input(QStringLiteral("mouseup"), QString(), 0, 0);
			return;
		}
		if (m_dragging && (e->position() - m_press).manhattanLength() > 2) {
			m_editor->moveEntity(m_editor->selected(), m_dragPos.x(), m_dragPos.y(), true);
		}
		m_dragging = m_panning = false;
		update();
	}
	void wheelEvent(QWheelEvent *e) override
	{
		zoom = qBound(0.05, zoom * std::pow(1.0015, e->angleDelta().y()), 20.0);
		update();
	}
	void keyPressEvent(QKeyEvent *e) override
	{
		if (m_editor->playing() && !e->isAutoRepeat()) {
			m_editor->runtime()->input(QStringLiteral("keydown"), keyName(e), 0, 0);
			return;
		}
		QWidget::keyPressEvent(e);
	}
	void keyReleaseEvent(QKeyEvent *e) override
	{
		if (m_editor->playing() && !e->isAutoRepeat()) {
			m_editor->runtime()->input(QStringLiteral("keyup"), keyName(e), 0, 0);
			return;
		}
		QWidget::keyReleaseEvent(e);
	}

private:
	SceneEditor *m_editor;
	QPointF m_press, m_start, m_dragPos;
	bool m_dragging = false, m_panning = false;
};

// ---- Editor ----------------------------------------------------------------------------------

bool SceneEditor::handles(const QString &path)
{
	return QFileInfo(path).suffix().compare(QLatin1String("ryscene"), Qt::CaseInsensitive) == 0;
}

QJsonObject SceneEditor::starterScene()
{
	// A small playable start: a player on the ground, a coin, a score.
	const QJsonObject player { { "id", "player" }, { "name", "Player" }, { "x", 200 }, { "y", 380 }, { "tags", QJsonArray { "player" } },
		{ "components", QJsonObject { { "shape", QJsonObject { { "type", "rect" }, { "width", 40 }, { "height", 48 }, { "color", "#f5a623" }, { "round", 6 } } },
							{ "body", QJsonObject { { "type", "dynamic" } } }, { "collider", QJsonObject { { "type", "box" }, { "width", 40 }, { "height", 48 } } },
							{ "behaviors", QJsonArray { QJsonObject { { "type", "platformer" }, { "speed", 280 }, { "jump", 560 } } } },
							{ "camera", QJsonObject { { "follow", true }, { "zoom", 1 }, { "smooth", 0.12 } } } } } };
	const QJsonObject ground { { "id", "ground" }, { "name", "Ground" }, { "x", 480 }, { "y", 500 },
		{ "components", QJsonObject { { "shape", QJsonObject { { "type", "rect" }, { "width", 1600 }, { "height", 40 }, { "color", "#3c8d4f" } } },
							{ "body", QJsonObject { { "type", "static" } } }, { "collider", QJsonObject { { "type", "box" }, { "width", 1600 }, { "height", 40 } } } } } };
	const QJsonObject coin { { "id", "coin" }, { "name", "Coin" }, { "x", 560 }, { "y", 440 },
		{ "components", QJsonObject { { "shape", QJsonObject { { "type", "circle" }, { "radius", 12 }, { "color", "#ffd84a" } } },
							{ "collider", QJsonObject { { "type", "circle" }, { "radius", 12 }, { "trigger", true } } },
							{ "behaviors", QJsonArray { QJsonObject { { "type", "collectible" }, { "amount", 1 } } } } } } };
	const QJsonObject score { { "id", "score" }, { "name", "Score" }, { "x", 90 }, { "y", 36 }, { "screen", true },
		{ "components", QJsonObject { { "text", QJsonObject { { "text", "Score {score}" }, { "size", 26 }, { "color", "#ffffff" }, { "align", "left" } } } } } };
	return QJsonObject { { "formatVersion", 1 }, { "name", "Scene" }, { "width", 960 }, { "height", 540 }, { "background", "#2a2f3a" },
		{ "gravity", QJsonArray { 0, 1400 } }, { "variables", QJsonObject { { "score", 0 } } }, { "assets", QJsonObject { { "images", QJsonObject() }, { "sounds", QJsonObject() } } },
		{ "templates", QJsonObject() }, { "entities", QJsonArray { ground, player, coin, score } } };
}

bool SceneEditor::createEmpty(const QString &path, QString *error)
{
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(starterScene()).toJson()) < 0 || !f.commit()) {
		*error = f.errorString();
		return false;
	}
	return true;
}

SceneEditor::SceneEditor(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
	, m_preview(new GameRuntime(this))
	, m_tick(new QTimer(this))
{
	setProperty("ryteStudio", QStringLiteral("dev"));
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	m_view = new GameSceneView(this);
	buildToolbar();
	m_notice = new QLabel(this);
	m_notice->setObjectName(QStringLiteral("Muted"));
	m_notice->setWordWrap(true);
	m_notice->setContentsMargins(10, 4, 10, 4);
	m_notice->hide();
	layout->addWidget(m_notice);
	auto *split = new QSplitter(this);
	m_tree = new QTreeWidget(split);
	m_tree->setHeaderHidden(true);
	m_tree->setMinimumWidth(150);
	split->addWidget(m_tree);
	split->addWidget(m_view);
	auto *tabs = new QTabWidget(split);
	auto *scroll = new QScrollArea(tabs);
	scroll->setWidgetResizable(true);
	m_inspector = new QWidget(scroll);
	m_form = new QFormLayout(m_inspector);
	scroll->setWidget(m_inspector);
	tabs->addTab(scroll, tr("Properties"));
	auto *eventsTab = new QWidget(tabs);
	auto *el = new QVBoxLayout(eventsTab);
	m_events = new QTreeWidget(eventsTab);
	m_events->setHeaderLabels({ tr("When / do"), tr("Details") });
	m_events->header()->setStretchLastSection(true);
	el->addWidget(m_events, 1);
	auto *eb = new QHBoxLayout;
	const auto evButton = [eventsTab, eb](const QString &text) {
		auto *b = new QToolButton(eventsTab);
		b->setText(text);
		b->setAutoRaise(true);
		eb->addWidget(b);
		return b;
	};
	connect(evButton(tr("+ Event")), &QToolButton::clicked, this, &SceneEditor::addEvent);
	connect(evButton(tr("+ Action")), &QToolButton::clicked, this, &SceneEditor::addEventAction);
	QToolButton *delEvent = evButton(tr("Delete"));
	el->addLayout(eb);
	tabs->addTab(eventsTab, tr("Events"));
	m_script = new QPlainTextEdit(tabs);
	m_script->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
	m_script->setPlaceholderText(tr("// JavaScript for this object:\n// function onStart(self, game) { }\n// function onUpdate(self, game, dt) { self.x += 50 * dt; }\n"
									"// function onCollide(self, other, game) { if (other.tags.includes('enemy')) game.vars.lives--; }\n// function onKey(self, key, game) { }\n// function onClick(self, game) { }"));
	tabs->addTab(m_script, tr("Script"));
	split->addWidget(tabs);
	split->setStretchFactor(1, 1);
	split->setSizes({ 180, 760, 300 });
	layout->addWidget(split, 1);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_status->setContentsMargins(10, 3, 10, 3);
	layout->addWidget(m_status);

	connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
		if (!m_updating) select(item ? item->data(0, Qt::UserRole).toString() : QString());
	});
	connect(delEvent, &QToolButton::clicked, this, [this] {
		QTreeWidgetItem *item = m_events->currentItem();
		if (!item || m_selected.isEmpty()) return;
		const int ev = item->parent() ? m_events->indexOfTopLevelItem(item->parent()) : m_events->indexOfTopLevelItem(item);
		const int act = item->parent() ? item->parent()->indexOfChild(item) : -1;
		const QString id = m_selected;
		edit(tr("Delete Event"), [this, id, ev, act](QJsonObject &s) {
			QJsonObject e = entity(id);
			QJsonObject comps = e.value(QStringLiteral("components")).toObject();
			QJsonArray events = comps.value(QStringLiteral("events")).toArray();
			if (act < 0) {
				events.removeAt(ev);
			} else {
				QJsonObject one = events[ev].toObject();
				QJsonArray d = one.value(QStringLiteral("do")).toArray();
				d.removeAt(act);
				one.insert(QStringLiteral("do"), d);
				events[ev] = one;
			}
			comps.insert(QStringLiteral("events"), events);
			e.insert(QStringLiteral("components"), comps);
			setEntity(s, e);
		});
		refreshInspector();
	});
	auto *scriptTimer = new QTimer(this);
	scriptTimer->setSingleShot(true);
	scriptTimer->setInterval(600);
	connect(m_script, &QPlainTextEdit::textChanged, this, [this, scriptTimer] {
		if (!m_updating) scriptTimer->start();
	});
	connect(scriptTimer, &QTimer::timeout, this, [this] {
		if (m_selected.isEmpty()) return;
		const QString id = m_selected, code = m_script->toPlainText();
		edit(tr("Script"), [this, id, code](QJsonObject &s) {
			QJsonObject e = entity(id);
			QJsonObject comps = e.value(QStringLiteral("components")).toObject();
			if (code.trimmed().isEmpty()) comps.remove(QStringLiteral("script")); else comps.insert(QStringLiteral("script"), code);
			e.insert(QStringLiteral("components"), comps);
			setEntity(s, e);
		}, true);
	});
	m_tick->setInterval(16);
	connect(m_tick, &QTimer::timeout, this, [this] {
		if (!m_play) return;
		const qint64 now = QDateTime::currentMSecsSinceEpoch();
		const double dt = m_lastTick ? (now - m_lastTick) / 1000.0 : 1.0 / 60;
		m_lastTick = now;
		m_play->step(dt);
		m_view->update();
	});
	const auto shortcut = [this](const QKeySequence &k, std::function<void()> fn) {
		auto *a = new QAction(this);
		a->setShortcut(k);
		a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		connect(a, &QAction::triggered, this, [fn = std::move(fn)] { fn(); });
		addAction(a);
	};
	shortcut(QKeySequence::Undo, [this] {
		if (m_undo.isEmpty() || m_play) return;
		m_redo << m_scene;
		m_scene = m_undo.takeLast();
		m_modified = true;
		emit modificationChanged(true);
		refreshTree();
		refreshInspector();
		rebuildPreview();
	});
	shortcut(QKeySequence::Redo, [this] {
		if (m_redo.isEmpty() || m_play) return;
		m_undo << m_scene;
		m_scene = m_redo.takeLast();
		m_modified = true;
		emit modificationChanged(true);
		refreshTree();
		refreshInspector();
		rebuildPreview();
	});
	shortcut(QKeySequence(Qt::Key_F5), [this] { m_play ? stop() : play(); });
	shortcut(QKeySequence(Qt::Key_Escape), [this] { if (m_play) stop(); });
	shortcut(QKeySequence(Qt::Key_Delete), [this] {
		if (m_selected.isEmpty() || m_play || !m_view->hasFocus()) return;
		const QString id = m_selected;
		m_selected.clear();
		edit(tr("Delete"), [this, id](QJsonObject &s) {
			QJsonArray ents = s.value(QStringLiteral("entities")).toArray();
			ents.removeAt(indexOf(id));
			s.insert(QStringLiteral("entities"), ents);
		});
		refreshTree();
		refreshInspector();
	});
	connect(m_preview, &GameRuntime::logged, this, [this](const QString &level, const QString &m) {
		if (level == QLatin1String("error")) m_status->setText(m);
	});
	reload();
}

SceneEditor::~SceneEditor()
{
	stop();
}

GameRuntime *SceneEditor::runtime()
{
	return m_play ? m_play : m_preview;
}

void SceneEditor::buildToolbar()
{
	QToolBar *bar = EditorKit::toolBar(this);
	static_cast<QVBoxLayout *>(layout())->addWidget(bar);
	EditorKit::button(bar, tr("Save"), tr("Save (Ctrl+S)"), [this] { save(); });
	EditorKit::button(bar, tr("Export HTML5…"), tr("A web page with the game, the engine and every asset in one file"), [this] { exportGame(); });
	bar->addSeparator();
	EditorKit::button(bar, tr("▶ Play Game"), tr("Run the game here (F5); Esc stops"), [this] { play(); });
	EditorKit::button(bar, tr("■ Stop"), tr("Stop and go back to editing"), [this] { stop(); });
	bar->addSeparator();
	QMenu *add = EditorKit::menuButton(bar, tr("Add"), tr("Objects to place in the scene"));
	const QList<QPair<QString, QString>> presets { { QStringLiteral("empty"), tr("Empty Object") }, { QStringLiteral("box"), tr("Box") }, { QStringLiteral("ball"), tr("Ball") },
		{ QStringLiteral("text"), tr("Text") }, { QStringLiteral("sprite"), tr("Sprite (picture)") }, { QStringLiteral("player"), tr("Player (platformer)") },
		{ QStringLiteral("topdown"), tr("Player (top-down)") }, { QStringLiteral("platform"), tr("Platform (solid)") }, { QStringLiteral("coin"), tr("Coin (collectible)") },
		{ QStringLiteral("enemy"), tr("Enemy (follows the player)") }, { QStringLiteral("hud"), tr("Score text (on screen)") } };
	for (const auto &p : presets) {
		const QString id = p.first;
		EditorKit::add(add, p.second, [this, id] { addEntity(id); });
	}
	EditorKit::button(bar, tr("+ Behaviour"), tr("Ready-made movement and game rules for the selected object"), [this] { addBehaviour(); });
	QMenu *assets = EditorKit::menuButton(bar, tr("Assets"), tr("Pictures and sounds the game uses (copied next to the scene)"));
	EditorKit::add(assets, tr("Import Picture…"), [this] { importAsset(false); });
	EditorKit::add(assets, tr("Import Sound…"), [this] { importAsset(true); });
	QMenu *more = EditorKit::menuButton(bar, tr("Scene"), tr("Size, gravity, variables, templates"));
	EditorKit::add(more, tr("Scene Settings…"), [this] {
		QList<EditorKit::Field> f { { tr("Width"), m_scene.value(QStringLiteral("width")).toDouble(960), 64, 8192, 0, tr(" px") },
			{ tr("Height"), m_scene.value(QStringLiteral("height")).toDouble(540), 64, 8192, 0, tr(" px") },
			{ tr("Gravity"), m_scene.value(QStringLiteral("gravity")).toArray().at(1).toDouble(980), -10000, 10000, 0 } };
		if (!EditorKit::askNumbers(this, tr("Scene Settings"), f)) return;
		edit(tr("Scene Settings"), [f](QJsonObject &s) {
			s.insert(QStringLiteral("width"), f[0].value);
			s.insert(QStringLiteral("height"), f[1].value);
			s.insert(QStringLiteral("gravity"), QJsonArray { 0, f[2].value });
		});
	});
	EditorKit::add(more, tr("Background Colour…"), [this] {
		const QColor c = EditorKit::pickColor(this, QColor(m_scene.value(QStringLiteral("background")).toString()), tr("Background"));
		if (c.isValid()) edit(tr("Background"), [c](QJsonObject &s) { s.insert(QStringLiteral("background"), c.name()); });
	});
	EditorKit::add(more, tr("Add Variable…"), [this] {
		bool ok = false;
		const QString name = QInputDialog::getText(this, tr("Add Variable"), tr("Name (like score, lives)"), QLineEdit::Normal, QString(), &ok).trimmed();
		if (!ok || name.isEmpty()) return;
		edit(tr("Add Variable"), [name](QJsonObject &s) {
			QJsonObject v = s.value(QStringLiteral("variables")).toObject();
			v.insert(name, 0);
			s.insert(QStringLiteral("variables"), v);
		});
	});
	EditorKit::add(more, tr("Make Template from Selection"), [this] {
		if (m_selected.isEmpty()) return;
		bool ok = false;
		const QString name = QInputDialog::getText(this, tr("Template"), tr("Template name (for spawning)"), QLineEdit::Normal, entity(m_selected).value(QStringLiteral("name")).toString().toLower(), &ok).trimmed();
		if (!ok || name.isEmpty()) return;
		const QJsonObject e = entity(m_selected);
		edit(tr("Template"), [name, e](QJsonObject &s) {
			QJsonObject t = s.value(QStringLiteral("templates")).toObject();
			QJsonObject copy = e;
			copy.remove(QStringLiteral("id"));
			t.insert(name, copy);
			s.insert(QStringLiteral("templates"), t);
		});
		m_status->setText(tr("Template \"%1\" made: spawners and \"Create from template\" can use it").arg(name));
	});
	EditorKit::add(more, tr("Duplicate Selection"), [this] {
		if (m_selected.isEmpty()) return;
		QJsonObject e = entity(m_selected);
		e.insert(QStringLiteral("id"), QUuid::createUuid().toString(QUuid::Id128).left(10));
		e.insert(QStringLiteral("x"), e.value(QStringLiteral("x")).toDouble() + 32);
		edit(tr("Duplicate"), [e](QJsonObject &s) {
			QJsonArray ents = s.value(QStringLiteral("entities")).toArray();
			ents.append(e);
			s.insert(QStringLiteral("entities"), ents);
		});
		refreshTree();
		select(e.value(QStringLiteral("id")).toString());
	});
}

QString SceneEditor::title() const
{
	return QFileInfo(m_path).fileName();
}

bool SceneEditor::isModified() const
{
	return m_modified;
}

void SceneEditor::reload()
{
	stop();
	QFile f(m_path);
	QJsonObject scene = starterScene();
	if (f.exists()) {
		if (!f.open(QIODevice::ReadOnly) || f.size() > 32 * 1024 * 1024) {
			m_notice->setText(tr("Could not open %1: %2").arg(QFileInfo(m_path).fileName(), f.errorString()));
			m_notice->show();
		} else {
			QJsonParseError pe;
			const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
			if (!doc.isObject()) {
				m_notice->setText(tr("Could not open %1: %2").arg(QFileInfo(m_path).fileName(), pe.errorString()));
				m_notice->show();
			} else if (doc.object().value(QStringLiteral("formatVersion")).toInt(1) > 1) {
				m_notice->setText(tr("The scene was made by a newer RYTE"));
				m_notice->show();
			} else {
				scene = doc.object();
				m_notice->setVisible(!GameRuntime::available());
				m_notice->setText(tr("This build of RYTE has no JavaScript engine (Qt QML): scenes can be edited as data but not shown or played."));
			}
		}
	}
	// Every entity needs an id.
	QJsonArray ents = scene.value(QStringLiteral("entities")).toArray();
	for (int i = 0; i < ents.size(); ++i) {
		QJsonObject e = ents[i].toObject();
		if (e.value(QStringLiteral("id")).toString().isEmpty()) {
			e.insert(QStringLiteral("id"), QUuid::createUuid().toString(QUuid::Id128).left(10));
			ents[i] = e;
		}
	}
	scene.insert(QStringLiteral("entities"), ents);
	m_scene = scene;
	m_undo.clear();
	m_redo.clear();
	m_selected.clear();
	m_modified = false;
	refreshTree();
	refreshInspector();
	rebuildPreview();
	emit modificationChanged(false);
}

int SceneEditor::indexOf(const QString &id) const
{
	const QJsonArray ents = m_scene.value(QStringLiteral("entities")).toArray();
	for (int i = 0; i < ents.size(); ++i) {
		if (ents[i].toObject().value(QStringLiteral("id")).toString() == id) return i;
	}
	return -1;
}

QJsonObject SceneEditor::entity(const QString &id) const
{
	const int i = indexOf(id);
	return i < 0 ? QJsonObject() : m_scene.value(QStringLiteral("entities")).toArray().at(i).toObject();
}

void SceneEditor::setEntity(QJsonObject &scene, const QJsonObject &e) const
{
	QJsonArray ents = scene.value(QStringLiteral("entities")).toArray();
	const QString id = e.value(QStringLiteral("id")).toString();
	for (int i = 0; i < ents.size(); ++i) {
		if (ents[i].toObject().value(QStringLiteral("id")).toString() == id) {
			ents[i] = e;
			scene.insert(QStringLiteral("entities"), ents);
			return;
		}
	}
	ents.append(e);
	scene.insert(QStringLiteral("entities"), ents);
}

void SceneEditor::edit(const QString &label, const std::function<void(QJsonObject &)> &fn, bool merge)
{
	Q_UNUSED(label);
	if (!merge || m_undo.isEmpty()) {
		m_undo << m_scene;
		if (m_undo.size() > 200) m_undo.removeFirst();
	}
	m_redo.clear();
	fn(m_scene);
	m_modified = true;
	emit modificationChanged(true);
	rebuildPreview();
}

void SceneEditor::rebuildPreview()
{
	QString error;
	if (!m_preview->load(QJsonDocument(m_scene).toJson(QJsonDocument::Compact), QFileInfo(m_path).absolutePath(), &error)) {
		if (GameRuntime::available()) m_status->setText(error);
	}
	m_view->update();
	const int count = int(m_scene.value(QStringLiteral("entities")).toArray().size());
	if (!m_play) m_status->setText(tr("%n object(s)", nullptr, count));
}

void SceneEditor::refreshTree()
{
	m_updating = true;
	m_tree->clear();
	for (const QJsonValue &v : m_scene.value(QStringLiteral("entities")).toArray()) {
		const QJsonObject e = v.toObject();
		auto *item = new QTreeWidgetItem(m_tree, { e.value(QStringLiteral("name")).toString(tr("Object")) });
		item->setData(0, Qt::UserRole, e.value(QStringLiteral("id")).toString());
		if (e.value(QStringLiteral("id")).toString() == m_selected) m_tree->setCurrentItem(item);
	}
	m_updating = false;
}

void SceneEditor::select(const QString &id)
{
	m_selected = id;
	m_updating = true;
	for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
		if (m_tree->topLevelItem(i)->data(0, Qt::UserRole).toString() == id) m_tree->setCurrentItem(m_tree->topLevelItem(i));
	}
	m_updating = false;
	refreshInspector();
	m_view->update();
}

void SceneEditor::moveEntity(const QString &id, double x, double y, bool commit)
{
	Q_UNUSED(commit);
	QJsonObject e = entity(id);
	if (e.isEmpty()) return;
	e.insert(QStringLiteral("x"), x);
	e.insert(QStringLiteral("y"), y);
	edit(tr("Move"), [this, e](QJsonObject &s) { setEntity(s, e); });
	refreshInspector();
}

void SceneEditor::refreshInspector()
{
	m_updating = true;
	while (m_form->rowCount() > 0) m_form->removeRow(0);
	m_events->clear();
	const QJsonObject e = entity(m_selected);
	m_script->setPlainText(e.value(QStringLiteral("components")).toObject().value(QStringLiteral("script")).toString());
	m_script->setEnabled(!e.isEmpty());
	if (e.isEmpty()) {
		auto *hint = new QLabel(tr("Pick an object in the scene or the list.\nAdd ▸ puts new ones in; ▶ Play Game tries it."), m_inspector);
		hint->setObjectName(QStringLiteral("Muted"));
		hint->setWordWrap(true);
		m_form->addRow(hint);
		m_updating = false;
		return;
	}
	const QString id = m_selected;
	QStringList images = m_scene.value(QStringLiteral("assets")).toObject().value(QStringLiteral("images")).toObject().keys();
	QStringList sounds = m_scene.value(QStringLiteral("assets")).toObject().value(QStringLiteral("sounds")).toObject().keys();
	const auto commitEntity = [this, id](const QString &key, const QJsonValue &v) {
		edit(tr("Property"), [this, id, key, v](QJsonObject &s) {
			QJsonObject en = entity(id);
			setPath(en, key, v);
			setEntity(s, en);
		}, true);
		if (key == QLatin1String("name")) refreshTree();
	};
	const QList<Field> transform { { QStringLiteral("name"), tr("Name"), Field::Text, tr("Object") }, { QStringLiteral("x"), tr("X"), Field::Number, 0 },
		{ QStringLiteral("y"), tr("Y"), Field::Number, 0 }, { QStringLiteral("rotation"), tr("Rotation"), Field::Number, 0 }, { QStringLiteral("scaleX"), tr("Scale X"), Field::Number, 1 },
		{ QStringLiteral("scaleY"), tr("Scale Y"), Field::Number, 1 }, { QStringLiteral("layer"), tr("Layer (draw order)"), Field::Number, 0 },
		{ QStringLiteral("visible"), tr("Visible"), Field::Bool, true }, { QStringLiteral("screen"), tr("Fixed on screen (HUD)"), Field::Bool, false } };
	addFields(m_form, m_inspector, transform, e, images, sounds, commitEntity);
	auto *tags = new QLineEdit(m_inspector);
	QStringList tagList;
	for (const QJsonValue &t : e.value(QStringLiteral("tags")).toArray()) tagList << t.toString();
	tags->setText(tagList.join(QStringLiteral(", ")));
	tags->setPlaceholderText(tr("player, enemy…"));
	connect(tags, &QLineEdit::editingFinished, this, [tags, commitEntity] {
		QJsonArray arr;
		for (const QString &t : tags->text().split(QLatin1Char(','), Qt::SkipEmptyParts)) arr.append(t.trimmed());
		commitEntity(QStringLiteral("tags"), arr);
	});
	m_form->addRow(tr("Tags"), tags);
	const QJsonObject comps = e.value(QStringLiteral("components")).toObject();
	for (const Kind &k : components()) {
		auto *head = new QCheckBox(k.label, m_inspector);
		QFont f = head->font();
		f.setBold(true);
		head->setFont(f);
		head->setChecked(comps.contains(k.id));
		m_form->addRow(head);
		const QString cid = k.id;
		const QList<Field> fields = k.fields;
		connect(head, &QCheckBox::toggled, this, [this, id, cid, fields](bool on) {
			edit(on ? tr("Add Component") : tr("Remove Component"), [this, id, cid, fields, on](QJsonObject &s) {
				QJsonObject en = entity(id);
				QJsonObject c = en.value(QStringLiteral("components")).toObject();
				if (on) {
					QJsonObject fresh;
					for (const Field &fl : fields) {
						if (fl.type != Field::Image && fl.type != Field::Sound && !(fl.type == Field::Color && fl.def.toString().isEmpty())) setPath(fresh, fl.key, QJsonValue::fromVariant(fl.def));
					}
					fresh.remove(QStringLiteral("frames")); // no animation until asked for
					c.insert(cid, fresh);
				} else {
					c.remove(cid);
				}
				en.insert(QStringLiteral("components"), c);
				setEntity(s, en);
			});
			QTimer::singleShot(0, this, [this] { refreshInspector(); });
		});
		if (!comps.contains(k.id)) continue;
		addFields(m_form, m_inspector, k.fields, comps.value(k.id).toObject(), images, sounds, [this, id, cid](const QString &key, const QJsonValue &v) {
			edit(tr("Property"), [this, id, cid, key, v](QJsonObject &s) {
				QJsonObject en = entity(id);
				QJsonObject c = en.value(QStringLiteral("components")).toObject();
				QJsonObject comp = c.value(cid).toObject();
				setPath(comp, key, v);
				c.insert(cid, comp);
				en.insert(QStringLiteral("components"), c);
				setEntity(s, en);
			}, true);
		});
	}
	// Behaviours: each with its fields and a remove button.
	const QJsonArray behaviors = comps.value(QStringLiteral("behaviors")).toArray();
	for (int i = 0; i < behaviors.size(); ++i) {
		const QJsonObject b = behaviors[i].toObject();
		const QString type = b.value(QStringLiteral("type")).toString();
		Kind kind;
		for (const Kind &k : behaviours()) {
			if (k.id == type) kind = k;
		}
		auto *row = new QWidget(m_inspector);
		auto *h = new QHBoxLayout(row);
		h->setContentsMargins(0, 6, 0, 0);
		auto *title = new QLabel(QStringLiteral("<b>%1</b>").arg((kind.label.isEmpty() ? type : kind.label).toHtmlEscaped()), row);
		auto *remove = new QToolButton(row);
		remove->setText(QStringLiteral("✕"));
		remove->setAutoRaise(true);
		h->addWidget(title, 1);
		h->addWidget(remove);
		m_form->addRow(row);
		connect(remove, &QToolButton::clicked, this, [this, id, i] {
			edit(tr("Remove Behaviour"), [this, id, i](QJsonObject &s) {
				QJsonObject en = entity(id);
				QJsonObject c = en.value(QStringLiteral("components")).toObject();
				QJsonArray list = c.value(QStringLiteral("behaviors")).toArray();
				list.removeAt(i);
				c.insert(QStringLiteral("behaviors"), list);
				en.insert(QStringLiteral("components"), c);
				setEntity(s, en);
			});
			QTimer::singleShot(0, this, [this] { refreshInspector(); });
		});
		addFields(m_form, m_inspector, kind.fields, b, images, sounds, [this, id, i](const QString &key, const QJsonValue &v) {
			edit(tr("Behaviour"), [this, id, i, key, v](QJsonObject &s) {
				QJsonObject en = entity(id);
				QJsonObject c = en.value(QStringLiteral("components")).toObject();
				QJsonArray list = c.value(QStringLiteral("behaviors")).toArray();
				QJsonObject one = list[i].toObject();
				setPath(one, key, v);
				list[i] = one;
				c.insert(QStringLiteral("behaviors"), list);
				en.insert(QStringLiteral("components"), c);
				setEntity(s, en);
			}, true);
		});
	}
	// Events tree.
	for (const QJsonValue &v : comps.value(QStringLiteral("events")).toArray()) {
		const QJsonObject ev = v.toObject();
		auto *item = new QTreeWidgetItem(m_events, { triggerText(ev.value(QStringLiteral("when")).toString()),
														 ev.value(QStringLiteral("if")).toString().isEmpty() ? QString() : tr("if %1").arg(ev.value(QStringLiteral("if")).toString()) });
		for (const QJsonValue &a : ev.value(QStringLiteral("do")).toArray()) {
			const QJsonObject act = a.toObject();
			QString label = act.value(QStringLiteral("action")).toString();
			for (const Kind &k : actionKinds()) {
				if (k.id == label) label = k.label;
			}
			QStringList details;
			for (auto it = act.begin(); it != act.end(); ++it) {
				if (it.key() != QLatin1String("action")) details << QStringLiteral("%1 = %2").arg(it.key(), it.value().isString() ? it.value().toString() : QString::number(it.value().toDouble()));
			}
			new QTreeWidgetItem(item, { QStringLiteral("→ ") + label, details.join(QStringLiteral(", ")) });
		}
		item->setExpanded(true);
	}
	m_updating = false;
}

void SceneEditor::addEntity(const QString &preset)
{
	const QSizeF view(m_scene.value(QStringLiteral("width")).toDouble(960), m_scene.value(QStringLiteral("height")).toDouble(540));
	QJsonObject e { { "id", QUuid::createUuid().toString(QUuid::Id128).left(10) }, { "x", view.width() / 2 + m_view->pan.x() }, { "y", view.height() / 2 + m_view->pan.y() } };
	QJsonObject c;
	const auto shape = [](const char *type, double w, double h, const char *color) {
		return QJsonObject { { "type", type }, { "width", w }, { "height", h }, { "radius", w / 2 }, { "color", color } };
	};
	const auto collider = [](const char *type, double w, double h, bool trigger = false) {
		return QJsonObject { { "type", type }, { "width", w }, { "height", h }, { "radius", w / 2 }, { "trigger", trigger } };
	};
	QString name = tr("Object");
	if (preset == QLatin1String("box")) {
		name = tr("Box");
		c.insert(QStringLiteral("shape"), shape("rect", 48, 48, "#4a90e2"));
		c.insert(QStringLiteral("body"), QJsonObject { { "type", "dynamic" } });
		c.insert(QStringLiteral("collider"), collider("box", 48, 48));
	} else if (preset == QLatin1String("ball")) {
		name = tr("Ball");
		c.insert(QStringLiteral("shape"), shape("circle", 40, 40, "#e94e77"));
		c.insert(QStringLiteral("body"), QJsonObject { { "type", "dynamic" }, { "bounce", 0.6 } });
		c.insert(QStringLiteral("collider"), collider("circle", 40, 40));
	} else if (preset == QLatin1String("text")) {
		name = tr("Text");
		c.insert(QStringLiteral("text"), QJsonObject { { "text", tr("Hello") }, { "size", 32 }, { "color", "#ffffff" } });
	} else if (preset == QLatin1String("sprite")) {
		name = tr("Sprite");
		const QStringList images = m_scene.value(QStringLiteral("assets")).toObject().value(QStringLiteral("images")).toObject().keys();
		c.insert(QStringLiteral("sprite"), QJsonObject { { "image", images.value(0) }, { "width", 64 }, { "height", 64 } });
		if (images.isEmpty()) m_status->setText(tr("Import a picture under Assets, then choose it in the sprite's Picture box"));
	} else if (preset == QLatin1String("player") || preset == QLatin1String("topdown")) {
		name = tr("Player");
		c.insert(QStringLiteral("shape"), shape("rect", 40, 48, "#f5a623"));
		c.insert(QStringLiteral("body"), QJsonObject { { "type", preset == QLatin1String("player") ? "dynamic" : "kinematic" } });
		c.insert(QStringLiteral("collider"), collider("box", 40, 48));
		c.insert(QStringLiteral("behaviors"), QJsonArray { QJsonObject { { "type", preset == QLatin1String("player") ? "platformer" : "topdown" } } });
		c.insert(QStringLiteral("camera"), QJsonObject { { "follow", true }, { "zoom", 1 }, { "smooth", 0.12 } });
		e.insert(QStringLiteral("tags"), QJsonArray { "player" });
	} else if (preset == QLatin1String("platform")) {
		name = tr("Platform");
		c.insert(QStringLiteral("shape"), shape("rect", 240, 24, "#3c8d4f"));
		c.insert(QStringLiteral("body"), QJsonObject { { "type", "static" } });
		c.insert(QStringLiteral("collider"), collider("box", 240, 24));
	} else if (preset == QLatin1String("coin")) {
		name = tr("Coin");
		c.insert(QStringLiteral("shape"), shape("circle", 24, 24, "#ffd84a"));
		c.insert(QStringLiteral("collider"), collider("circle", 24, 24, true));
		c.insert(QStringLiteral("behaviors"), QJsonArray { QJsonObject { { "type", "collectible" }, { "amount", 1 } } });
	} else if (preset == QLatin1String("enemy")) {
		name = tr("Enemy");
		c.insert(QStringLiteral("shape"), shape("rect", 40, 40, "#d0021b"));
		c.insert(QStringLiteral("collider"), collider("box", 40, 40, true));
		c.insert(QStringLiteral("behaviors"), QJsonArray { QJsonObject { { "type", "follow" }, { "target", "Player" }, { "speed", 90 } }, QJsonObject { { "type", "hurt" } } });
		e.insert(QStringLiteral("tags"), QJsonArray { "enemy" });
	} else if (preset == QLatin1String("hud")) {
		name = tr("Score");
		e.insert(QStringLiteral("screen"), true);
		e.insert(QStringLiteral("x"), 90);
		e.insert(QStringLiteral("y"), 36);
		c.insert(QStringLiteral("text"), QJsonObject { { "text", "Score {score}" }, { "size", 26 }, { "color", "#ffffff" }, { "align", "left" } });
	}
	e.insert(QStringLiteral("name"), name);
	e.insert(QStringLiteral("components"), c);
	edit(tr("Add %1").arg(name), [this, e](QJsonObject &s) {
		setEntity(s, e);
		if (!s.value(QStringLiteral("variables")).toObject().contains(QStringLiteral("score"))) {
			QJsonObject v = s.value(QStringLiteral("variables")).toObject();
			v.insert(QStringLiteral("score"), 0);
			v.insert(QStringLiteral("lives"), 3);
			s.insert(QStringLiteral("variables"), v);
		}
	});
	refreshTree();
	select(e.value(QStringLiteral("id")).toString());
}

void SceneEditor::addBehaviour()
{
	if (m_selected.isEmpty()) {
		m_status->setText(tr("Select an object first"));
		return;
	}
	const QList<Kind> list = behaviours();
	QStringList labels;
	for (const Kind &k : list) labels << k.label;
	const int i = EditorKit::askChoice(this, tr("Add Behaviour"), tr("Behaviour"), labels);
	if (i < 0) return;
	const QStringList images = m_scene.value(QStringLiteral("assets")).toObject().value(QStringLiteral("images")).toObject().keys();
	const QStringList sounds = m_scene.value(QStringLiteral("assets")).toObject().value(QStringLiteral("sounds")).toObject().keys();
	QJsonObject b = list[i].fields.isEmpty() ? QJsonObject() : askFields(this, list[i].label, list[i].fields, images, sounds);
	if (b.contains(QStringLiteral("__cancel"))) return;
	b.insert(QStringLiteral("type"), list[i].id);
	const QString id = m_selected;
	edit(tr("Add Behaviour"), [this, id, b](QJsonObject &s) {
		QJsonObject en = entity(id);
		QJsonObject c = en.value(QStringLiteral("components")).toObject();
		QJsonArray arr = c.value(QStringLiteral("behaviors")).toArray();
		arr.append(b);
		c.insert(QStringLiteral("behaviors"), arr);
		en.insert(QStringLiteral("components"), c);
		setEntity(s, en);
	});
	refreshInspector();
}

void SceneEditor::addEvent()
{
	if (m_selected.isEmpty()) {
		m_status->setText(tr("Select an object first"));
		return;
	}
	QDialog d(this);
	d.setWindowTitle(tr("New Event"));
	auto *form = new QFormLayout(&d);
	auto *when = new QComboBox(&d);
	when->addItems(triggerLabels());
	auto *arg = new QLineEdit(&d);
	arg->setPlaceholderText(tr("Key (a, ArrowLeft, Space = \" \"), tag, or seconds"));
	auto *cond = new QLineEdit(&d);
	cond->setPlaceholderText(tr("Optional: score >= 10 && self.y > 300"));
	form->addRow(tr("When"), when);
	form->addRow(tr("Which"), arg);
	form->addRow(tr("Only if"), cond);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	if (d.exec() != QDialog::Accepted) return;
	QString trigger = triggerIds[when->currentIndex()];
	QString a = arg->text();
	if (a == QLatin1String("Space")) a = QStringLiteral(" ");
	if (!a.isEmpty() && trigger != QLatin1String("start") && trigger != QLatin1String("update") && trigger != QLatin1String("click")) trigger += QLatin1Char(':') + a;
	QJsonObject ev { { "when", trigger }, { "do", QJsonArray() } };
	if (!cond->text().trimmed().isEmpty()) ev.insert(QStringLiteral("if"), cond->text().trimmed());
	const QString id = m_selected;
	edit(tr("Add Event"), [this, id, ev](QJsonObject &s) {
		QJsonObject en = entity(id);
		QJsonObject c = en.value(QStringLiteral("components")).toObject();
		QJsonArray arr = c.value(QStringLiteral("events")).toArray();
		arr.append(ev);
		c.insert(QStringLiteral("events"), arr);
		en.insert(QStringLiteral("components"), c);
		setEntity(s, en);
	});
	refreshInspector();
	m_events->setCurrentItem(m_events->topLevelItem(m_events->topLevelItemCount() - 1));
	addEventAction();
}

void SceneEditor::addEventAction()
{
	QTreeWidgetItem *item = m_events->currentItem();
	if (m_selected.isEmpty() || !item) {
		m_status->setText(tr("Choose an event first (or add one)"));
		return;
	}
	const int ev = item->parent() ? m_events->indexOfTopLevelItem(item->parent()) : m_events->indexOfTopLevelItem(item);
	const QList<Kind> list = actionKinds();
	QStringList labels;
	for (const Kind &k : list) labels << k.label;
	const int i = EditorKit::askChoice(this, tr("Add Action"), tr("Do"), labels);
	if (i < 0) return;
	const QStringList images = m_scene.value(QStringLiteral("assets")).toObject().value(QStringLiteral("images")).toObject().keys();
	const QStringList sounds = m_scene.value(QStringLiteral("assets")).toObject().value(QStringLiteral("sounds")).toObject().keys();
	QJsonObject a = list[i].fields.isEmpty() ? QJsonObject() : askFields(this, list[i].label, list[i].fields, images, sounds);
	if (a.contains(QStringLiteral("__cancel"))) return;
	for (auto it = a.begin(); it != a.end();) {
		if (it.value().isString() && it.value().toString().isEmpty()) it = a.erase(it); else ++it;
	}
	a.insert(QStringLiteral("action"), list[i].id);
	const QString id = m_selected;
	edit(tr("Add Action"), [this, id, ev, a](QJsonObject &s) {
		QJsonObject en = entity(id);
		QJsonObject c = en.value(QStringLiteral("components")).toObject();
		QJsonArray arr = c.value(QStringLiteral("events")).toArray();
		QJsonObject one = arr[ev].toObject();
		QJsonArray d = one.value(QStringLiteral("do")).toArray();
		d.append(a);
		one.insert(QStringLiteral("do"), d);
		arr[ev] = one;
		c.insert(QStringLiteral("events"), arr);
		en.insert(QStringLiteral("components"), c);
		setEntity(s, en);
	});
	refreshInspector();
}

void SceneEditor::importAsset(bool sound)
{
	const QString file = QFileDialog::getOpenFileName(this, sound ? tr("Import Sound") : tr("Import Picture"), QFileInfo(m_path).absolutePath(),
		sound ? tr("Sounds (*.wav *.ogg *.mp3)") : tr("Pictures (*.png *.jpg *.jpeg *.gif *.webp *.bmp)"));
	if (file.isEmpty()) return;
	// Copied into an assets folder beside the scene, so the game folder is complete.
	const QDir folder(QFileInfo(m_path).absolutePath());
	folder.mkpath(QStringLiteral("assets"));
	QString rel = QStringLiteral("assets/") + QFileInfo(file).fileName();
	const QString target = folder.filePath(rel);
	if (QFileInfo(file).absoluteFilePath() != QFileInfo(target).absoluteFilePath()) {
		QFile::remove(target);
		if (!QFile::copy(file, target)) {
			EditorKit::showError(this, tr("Import"), tr("Could not copy %1").arg(file));
			return;
		}
	}
	const QString name = QFileInfo(file).completeBaseName();
	edit(tr("Import"), [sound, name, rel](QJsonObject &s) {
		QJsonObject assets = s.value(QStringLiteral("assets")).toObject();
		const QString key = sound ? QStringLiteral("sounds") : QStringLiteral("images");
		QJsonObject group = assets.value(key).toObject();
		group.insert(name, rel);
		assets.insert(key, group);
		s.insert(QStringLiteral("assets"), assets);
	});
	m_status->setText(tr("\"%1\" added; sprites and sounds can use it now").arg(name));
	refreshInspector();
}

void SceneEditor::play()
{
	if (m_play || !GameRuntime::available()) return;
	m_play = new GameRuntime(this);
	QString error;
	if (!m_play->load(QJsonDocument(m_scene).toJson(QJsonDocument::Compact), QFileInfo(m_path).absolutePath(), &error)) {
		EditorKit::showError(this, tr("Play"), error);
		delete m_play;
		m_play = nullptr;
		return;
	}
	connect(m_play, &GameRuntime::logged, this, [this](const QString &, const QString &m) { m_status->setText(m); });
	m_play->start();
	m_lastTick = 0;
	m_tick->start();
	m_view->setFocus();
	m_view->update();
}

void SceneEditor::stop()
{
	if (!m_play) return;
	m_tick->stop();
	m_play->deleteLater();
	m_play = nullptr;
	m_view->update();
	rebuildPreview();
}

QByteArray SceneEditor::exportHtml(const QJsonObject &sceneIn, const QString &folder, QString *error)
{
	const QString engine = GameRuntime::engineSource();
	if (engine.isEmpty()) {
		*error = tr("The game engine runtime is missing from this build");
		return {};
	}
	// Every asset as a data URL, so the page is one self-contained file.
	QJsonObject scene = sceneIn;
	QJsonObject assets = scene.value(QStringLiteral("assets")).toObject();
	QJsonObject data;
	QMimeDatabase mimes;
	for (const QString &group : { QStringLiteral("images"), QStringLiteral("sounds") }) {
		QJsonObject out;
		const QJsonObject in = assets.value(group).toObject();
		for (auto it = in.begin(); it != in.end(); ++it) {
			const QString rel = it.value().toString();
			if (rel.isEmpty() || QDir::isAbsolutePath(rel) || rel.contains(QLatin1String(".."))) continue;
			QFile f(QDir(folder).filePath(rel));
			if (!f.open(QIODevice::ReadOnly) || f.size() > 64 * 1024 * 1024) {
				*error = tr("Could not read the asset %1").arg(rel);
				return {};
			}
			out.insert(it.key(), QStringLiteral("data:%1;base64,%2").arg(mimes.mimeTypeForFile(f.fileName()).name(), QString::fromLatin1(f.readAll().toBase64())));
		}
		data.insert(group, out);
	}
	const QString title = scene.value(QStringLiteral("name")).toString(QStringLiteral("Game")).toHtmlEscaped();
	QString sceneJson = QString::fromUtf8(QJsonDocument(scene).toJson(QJsonDocument::Compact));
	QString assetJson = QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact));
	// "</script>" inside JSON strings would end the script element early.
	sceneJson.replace(QStringLiteral("</"), QStringLiteral("<\\/"));
	assetJson.replace(QStringLiteral("</"), QStringLiteral("<\\/"));
	QString safeEngine = engine;
	safeEngine.replace(QStringLiteral("</script"), QStringLiteral("<\\/script"));
	const QString page = QStringLiteral(R"(<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>%1</title>
<style>html,body{margin:0;height:100%;background:#000;overflow:hidden}canvas{display:block;width:100vw;height:100vh;touch-action:none}</style></head>
<body><canvas id="game"></canvas>
<script>%2</script>
<script>
(function () {
var SCENE = %3, ASSETS = %4;
var canvas = document.getElementById('game'), ctx = canvas.getContext('2d');
var images = {}, sounds = {};
Object.keys(ASSETS.images || {}).forEach(function (k) { var i = new Image(); i.src = ASSETS.images[k]; images[k] = i; });
Object.keys(ASSETS.sounds || {}).forEach(function (k) { sounds[k] = ASSETS.sounds[k]; });
var host = {
  log: function (level, m) { (level === 'error' ? console.error : console.log)(m); },
  playSound: function (n) { if (sounds[n]) { try { new Audio(sounds[n]).play(); } catch (e) {} } },
  loadScene: function () { return null; }
};
var game = new RyteEngine.Game(SCENE, host);
game.start();
function fit() { var r = window.devicePixelRatio || 1; canvas.width = innerWidth * r; canvas.height = innerHeight * r; }
addEventListener('resize', fit); fit();
function view() { var s = Math.min(canvas.width / game.width, canvas.height / game.height); return { s: s, x: (canvas.width - game.width * s) / 2, y: (canvas.height - game.height * s) / 2 }; }
function key(e) { return e.key.length === 1 ? e.key.toLowerCase() : e.key; }
addEventListener('keydown', function (e) { if (!e.repeat) game.input('keydown', key(e), 0, 0); if (e.key.indexOf('Arrow') === 0 || e.key === ' ') e.preventDefault(); });
addEventListener('keyup', function (e) { game.input('keyup', key(e), 0, 0); });
function pointer(type, e) { var v = view(), r = window.devicePixelRatio || 1; game.input(type, '', ((e.clientX * r) - v.x) / v.s, ((e.clientY * r) - v.y) / v.s); }
canvas.addEventListener('pointerdown', function (e) { pointer('mousedown', e); });
canvas.addEventListener('pointermove', function (e) { pointer('mousemove', e); });
addEventListener('pointerup', function (e) { pointer('mouseup', e); });
function draw(list) {
  var v = view(), W = list.width, H = list.height, cam = list.camera;
  ctx.setTransform(1, 0, 0, 1, 0, 0); ctx.fillStyle = '#000'; ctx.fillRect(0, 0, canvas.width, canvas.height);
  ctx.save(); ctx.beginPath(); ctx.rect(v.x, v.y, W * v.s, H * v.s); ctx.clip();
  ctx.fillStyle = list.background; ctx.fillRect(v.x, v.y, W * v.s, H * v.s);
  list.items.forEach(function (it) {
    ctx.save(); ctx.translate(v.x, v.y); ctx.scale(v.s, v.s);
    if (!it.screen) { ctx.translate(W / 2, H / 2); ctx.scale(cam.zoom, cam.zoom); ctx.translate(-cam.x, -cam.y); }
    ctx.translate(it.x, it.y); ctx.rotate(it.rot * Math.PI / 180); ctx.scale(it.sx, it.sy); ctx.globalAlpha = it.alpha;
    if (it.t === 'rect') {
      ctx.fillStyle = it.color; ctx.beginPath();
      if (it.round > 0 && ctx.roundRect) ctx.roundRect(-it.w / 2, -it.h / 2, it.w, it.h, it.round); else ctx.rect(-it.w / 2, -it.h / 2, it.w, it.h);
      ctx.fill(); if (it.outline) { ctx.strokeStyle = it.outline; ctx.lineWidth = 2; ctx.stroke(); }
    } else if (it.t === 'circle') {
      ctx.fillStyle = it.color; ctx.beginPath(); ctx.arc(0, 0, it.r, 0, Math.PI * 2); ctx.fill();
      if (it.outline) { ctx.strokeStyle = it.outline; ctx.lineWidth = 2; ctx.stroke(); }
    } else if (it.t === 'image') {
      var img = images[it.image]; if (it.flip) ctx.scale(-1, 1);
      if (img && img.complete && img.naturalWidth) {
        var sx = 0, sy = 0, sw = img.naturalWidth, sh = img.naturalHeight;
        if (it.frame !== undefined) { sw = img.naturalWidth / it.cols; sh = img.naturalHeight / it.rows; sx = (it.frame % it.cols) * sw; sy = Math.floor(it.frame / it.cols) % it.rows * sh; }
        ctx.drawImage(img, sx, sy, sw, sh, -it.w / 2, -it.h / 2, it.w, it.h);
      } else { ctx.fillStyle = it.color || '#ff40a0'; ctx.fillRect(-it.w / 2, -it.h / 2, it.w, it.h); }
    } else if (it.t === 'text') {
      ctx.fillStyle = it.color; ctx.font = (it.bold ? 'bold ' : '') + it.size + 'px sans-serif'; ctx.textAlign = it.align; ctx.textBaseline = 'middle'; ctx.fillText(it.text, 0, 0);
    }
    ctx.restore();
  });
  ctx.restore();
}
var last = performance.now();
function frame(now) { game.update(Math.min(0.1, (now - last) / 1000)); last = now; draw(game.render()); requestAnimationFrame(frame); }
requestAnimationFrame(frame);
})();
</script></body></html>
)")
							 .arg(title, safeEngine, sceneJson, assetJson);
	return page.toUtf8();
}

void SceneEditor::exportGame()
{
	const QString path = EditorKit::saveFileName(this, tr("Export HTML5 Game"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".html"), tr("Web page (*.html)"));
	if (path.isEmpty()) return;
	QString error;
	const QByteArray html = exportHtml(m_scene, QFileInfo(m_path).absolutePath(), &error);
	if (html.isEmpty()) {
		EditorKit::showError(this, tr("Export"), error);
		return;
	}
	if (EditorKit::writeFile(this, path, html)) {
		m_status->setText(tr("Exported %1: open it in any browser").arg(QDir::toNativeSeparators(path)));
	}
}

bool SceneEditor::save()
{
	return saveAs(m_path);
}

bool SceneEditor::saveAs(const QString &path)
{
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(m_scene).toJson(QJsonDocument::Indented)) < 0 || !f.commit()) {
		EditorKit::showError(this, tr("Save"), f.errorString());
		return false;
	}
	m_path = path;
	m_modified = false;
	emit titleChanged();
	emit modificationChanged(false);
	return true;
}

QJsonObject SceneEditor::scriptState(const QJsonObject &) const
{
	QJsonObject out = m_scene;
	out.insert(QStringLiteral("kind"), scriptKind());
	out.insert(QStringLiteral("path"), m_path);
	out.insert(QStringLiteral("selected"), m_selected);
	out.insert(QStringLiteral("playing"), m_play != nullptr);
	return out;
}

// Operations: { "op": "add", "entity": {…} }, { "op": "set", "id", "entity": {…} } (fields merged),
// { "op": "remove", "id" }, { "op": "scene", "values": {…} } (width, height, gravity, variables…), { "op": "play" }, { "op": "stop" }
bool SceneEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	QJsonObject s = m_scene;
	int changed = 0;
	QJsonArray created;
	for (const QJsonValue &v : operations.value(QStringLiteral("operations")).toArray()) {
		const QJsonObject o = v.toObject();
		const QString op = o.value(QStringLiteral("op")).toString();
		QJsonArray ents = s.value(QStringLiteral("entities")).toArray();
		if (op == QLatin1String("add")) {
			QJsonObject e = o.value(QStringLiteral("entity")).toObject();
			if (e.value(QStringLiteral("id")).toString().isEmpty()) e.insert(QStringLiteral("id"), QUuid::createUuid().toString(QUuid::Id128).left(10));
			ents.append(e);
			created.append(e.value(QStringLiteral("id")));
		} else if (op == QLatin1String("set") || op == QLatin1String("remove")) {
			const QString id = o.value(QStringLiteral("id")).toString();
			int at = -1;
			for (int i = 0; i < ents.size(); ++i) {
				if (ents[i].toObject().value(QStringLiteral("id")).toString() == id) at = i;
			}
			if (at < 0) {
				*error = QStringLiteral("No object \"%1\"").arg(id);
				return false;
			}
			if (op == QLatin1String("remove")) {
				ents.removeAt(at);
			} else {
				QJsonObject e = ents[at].toObject();
				const QJsonObject changes = o.value(QStringLiteral("entity")).toObject();
				for (auto it = changes.begin(); it != changes.end(); ++it) {
					if (it.key() == QLatin1String("components")) {
						QJsonObject c = e.value(QStringLiteral("components")).toObject();
						const QJsonObject nc = it.value().toObject();
						for (auto k = nc.begin(); k != nc.end(); ++k) {
							if (k.value().isNull()) c.remove(k.key()); else c.insert(k.key(), k.value());
						}
						e.insert(QStringLiteral("components"), c);
					} else if (it.key() != QLatin1String("id")) {
						e.insert(it.key(), it.value());
					}
				}
				ents[at] = e;
			}
		} else if (op == QLatin1String("scene")) {
			const QJsonObject values = o.value(QStringLiteral("values")).toObject();
			for (auto it = values.begin(); it != values.end(); ++it) {
				if (it.key() != QLatin1String("entities")) s.insert(it.key(), it.value());
			}
		} else if (op == QLatin1String("play")) {
			QTimer::singleShot(0, this, &SceneEditor::play);
		} else if (op == QLatin1String("stop")) {
			QTimer::singleShot(0, this, &SceneEditor::stop);
		} else {
			*error = QStringLiteral("Unknown operation \"%1\"").arg(op);
			return false;
		}
		s.insert(QStringLiteral("entities"), ents);
		++changed;
	}
	edit(tr("Extension Change"), [&s](QJsonObject &target) { target = s; });
	refreshTree();
	refreshInspector();
	if (result) {
		result->insert(QStringLiteral("changed"), changed);
		result->insert(QStringLiteral("created"), created);
	}
	return true;
}
