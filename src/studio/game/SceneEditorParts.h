#pragma once

// The game scene editor's pieces shared by its files: the component schema, presets, the scene view
// and helpers.
#include "studio/game/SceneEditor.h"

#include "office/common/EditorKit.h"
#include "studio/game/GameRuntime.h"
#include "studio/game/TileMap.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QDropEvent>
#include <QListWidget>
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

namespace SceneParts {

struct Field {
	QString key;
	QString label;
	enum Type { Number, Text, Bool, Color, Choice, Image, Sound } type = Number;
	QVariant def;
	QStringList options;
	QString hint; // Text: shown greyed in the empty box and as a tooltip
};

struct Kind {
	QString id;
	QString label;
	QList<Field> fields;
};

inline QString tr(const char *s)
{
	return QCoreApplication::translate("SceneParts", s); // the context lupdate gives this namespace
}

inline QList<Kind> components()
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
				{ QStringLiteral("repeatX"), tr("Repeat sideways (backgrounds)"), Field::Bool, false },
				{ QStringLiteral("frames.cols"), tr("Sheet columns"), Field::Number, 1 }, { QStringLiteral("frames.rows"), tr("Sheet rows"), Field::Number, 1 },
				{ QStringLiteral("frames.fps"), tr("Animation fps"), Field::Number, 8 },
				{ QStringLiteral("frames.clips"), tr("Animations"), Field::Text, QString(), {}, tr("idle 0-3, run 4-9@12, jump 10-12 once") },
				{ QStringLiteral("frames.play"), tr("Start animation"), Field::Text, QString() } } },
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
		{ QStringLiteral("tilemap"), tr("Tilemap"),
			{ { QStringLiteral("map"), tr("Map"), Field::Text, QStringLiteral("########|#......#|########"), {}, tr("rows split by |; . or space is empty") },
				{ QStringLiteral("tileSize"), tr("Tile size"), Field::Number, 32 },
				{ QStringLiteral("colors"), tr("Colours"), Field::Text, QStringLiteral("#:#6b4f3a"), {}, tr("#:#6b4f3a =:#2e8b57") },
				{ QStringLiteral("solid"), tr("Solid tiles"), Field::Text, QStringLiteral("#"), {}, tr("characters that block, like #=") },
				{ QStringLiteral("tileset"), tr("Tileset picture"), Field::Image, QString() },
				{ QStringLiteral("tilesetColumns"), tr("Tileset columns"), Field::Number, 1 }, { QStringLiteral("tilesetRows"), tr("Tileset rows"), Field::Number, 1 },
				{ QStringLiteral("tiles"), tr("Tiles"), Field::Text, QString(), {}, tr("character:tile number, like #:0 =:5") } } },
		{ QStringLiteral("particles"), tr("Particles"),
			{ { QStringLiteral("rate"), tr("Per second"), Field::Number, 20 }, { QStringLiteral("life"), tr("Life (seconds)"), Field::Number, 1 },
				{ QStringLiteral("speed"), tr("Speed"), Field::Number, 120 }, { QStringLiteral("angle"), tr("Direction (degrees, -90 = up)"), Field::Number, -90 },
				{ QStringLiteral("spread"), tr("Spread (degrees)"), Field::Number, 360 }, { QStringLiteral("gravity"), tr("Gravity"), Field::Number, 0 },
				{ QStringLiteral("size"), tr("Size"), Field::Number, 6 }, { QStringLiteral("color"), tr("Colour"), Field::Color, QStringLiteral("#ffcc33") },
				{ QStringLiteral("fade"), tr("Fade out"), Field::Bool, true }, { QStringLiteral("emitting"), tr("Emit all the time"), Field::Bool, true } } },
		{ QStringLiteral("light"), tr("Light (needs scene darkness)"),
			{ { QStringLiteral("radius"), tr("Radius"), Field::Number, 160 }, { QStringLiteral("color"), tr("Colour"), Field::Color, QStringLiteral("#ffd890") },
				{ QStringLiteral("intensity"), tr("Brightness (0 to 1)"), Field::Number, 1 }, { QStringLiteral("offsetX"), tr("Offset X"), Field::Number, 0 },
				{ QStringLiteral("offsetY"), tr("Offset Y"), Field::Number, 0 } } },
		{ QStringLiteral("camera"), tr("Camera"),
			{ { QStringLiteral("follow"), tr("Follow this"), Field::Bool, true }, { QStringLiteral("zoom"), tr("Zoom"), Field::Number, 1 },
				{ QStringLiteral("smooth"), tr("Smoothing"), Field::Number, 0.15 } } },
	};
}

inline QList<Kind> behaviours()
{
	return {
		{ QStringLiteral("platformer"), tr("Platformer (arrows / A D, jump with ↑ or Space)"), { { QStringLiteral("speed"), tr("Speed"), Field::Number, 260 }, { QStringLiteral("jump"), tr("Jump"), Field::Number, 520 } } },
		{ QStringLiteral("topdown"), tr("Top-down movement (arrows / WASD)"), { { QStringLiteral("speed"), tr("Speed"), Field::Number, 220 }, { QStringLiteral("turn"), tr("Turn to face"), Field::Bool, false } } },
		{ QStringLiteral("follow"), tr("Follow another"), { { QStringLiteral("target"), tr("Target name"), Field::Text, QStringLiteral("Player") }, { QStringLiteral("speed"), tr("Speed"), Field::Number, 120 }, { QStringLiteral("distance"), tr("Stop at"), Field::Number, 4 } } },
		{ QStringLiteral("pathfind"), tr("Find a path to (around solid tiles)"), { { QStringLiteral("target"), tr("Target name"), Field::Text, QStringLiteral("Player") },
			{ QStringLiteral("speed"), tr("Speed"), Field::Number, 120 }, { QStringLiteral("repath"), tr("Rethink every (seconds)"), Field::Number, 0.5 },
			{ QStringLiteral("tilemap"), tr("Tilemap name"), Field::Text, QString(), {}, tr("empty = the first tilemap") } } },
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

inline QList<Kind> actionKinds()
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
		{ QStringLiteral("playMusic"), tr("Play music"), { { QStringLiteral("sound"), tr("Sound"), Field::Sound, QString() }, { QStringLiteral("volume"), tr("Volume (0-1)"), Field::Text, QStringLiteral("1") },
			{ QStringLiteral("loop"), tr("Loop"), Field::Bool, true } } },
		{ QStringLiteral("stopMusic"), tr("Stop music"), {} },
		{ QStringLiteral("setMusicVolume"), tr("Set music volume"), { { QStringLiteral("volume"), tr("Volume (0-1)"), Field::Text, QStringLiteral("0.5") } } },
		{ QStringLiteral("burst"), tr("Burst of particles"), { target, { QStringLiteral("count"), tr("How many"), Field::Text, QStringLiteral("20") } } },
		{ QStringLiteral("tween"), tr("Animate a value (tween)"), { target,
			{ QStringLiteral("property"), tr("Value"), Field::Choice, QStringLiteral("x"), { QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("rotation"), QStringLiteral("scaleX"), QStringLiteral("scaleY"), QStringLiteral("alpha") } },
			{ QStringLiteral("to"), tr("To (expression)"), Field::Text, QStringLiteral("100") }, { QStringLiteral("relative"), tr("Add to the current value"), Field::Bool, false },
			{ QStringLiteral("seconds"), tr("Seconds"), Field::Text, QStringLiteral("1") },
			{ QStringLiteral("ease"), tr("Easing"), Field::Choice, QStringLiteral("easeInOut"), { QStringLiteral("easeInOut"), QStringLiteral("linear"), QStringLiteral("easeIn"), QStringLiteral("easeOut"), QStringLiteral("bounce"), QStringLiteral("back") } } } },
		{ QStringLiteral("playAnim"), tr("Play animation"), { target, { QStringLiteral("name"), tr("Animation name"), Field::Text, QStringLiteral("run") } } },
		{ QStringLiteral("playSound"), tr("Play sound"), { { QStringLiteral("sound"), tr("Sound"), Field::Sound, QString() } } },
		{ QStringLiteral("changeScene"), tr("Go to scene"), { { QStringLiteral("scene"), tr("Scene file name"), Field::Text, QString() } } },
		{ QStringLiteral("restart"), tr("Restart the scene"), {} },
		{ QStringLiteral("shake"), tr("Shake the screen"), { { QStringLiteral("strength"), tr("Strength (pixels)"), Field::Text, QStringLiteral("8") },
			{ QStringLiteral("seconds"), tr("Seconds"), Field::Text, QStringLiteral("0.3") } } },
		{ QStringLiteral("setTimeScale"), tr("Set game speed"), { { QStringLiteral("value"), tr("Speed (1 = normal, 0.3 = slow motion, 0 = pause)"), Field::Text, QStringLiteral("0.3") } } },
		{ QStringLiteral("save"), tr("Save the game (variables)"), {} },
		{ QStringLiteral("load"), tr("Load the saved game"), {} },
		{ QStringLiteral("log"), tr("Log a message"), { { QStringLiteral("text"), tr("Text"), Field::Text, QString() } } },
	};
}

inline QStringList triggerLabels()
{
	return { tr("When the game starts"), tr("Every frame"), tr("When a key is pressed"), tr("While a key is held"), tr("When it touches (tag or name)"), tr("When clicked"),
		tr("Every N seconds") };
}
inline const QStringList triggerIds { QStringLiteral("start"), QStringLiteral("update"), QStringLiteral("key"), QStringLiteral("keydown"), QStringLiteral("collide"), QStringLiteral("click"),
	QStringLiteral("every") };

inline QString triggerText(const QString &when)
{
	const QString kind = when.section(QLatin1Char(':'), 0, 0), arg = when.section(QLatin1Char(':'), 1);
	const int i = int(triggerIds.indexOf(kind));
	return i < 0 ? when : arg.isEmpty() ? triggerLabels()[i] : QStringLiteral("%1: %2").arg(triggerLabels()[i], arg);
}

inline QJsonValue getPath(const QJsonObject &o, const QString &path)
{
	const QStringList parts = path.split(QLatin1Char('.'));
	QJsonValue v = o;
	for (const QString &p : parts) v = v.toObject().value(p);
	return v;
}

inline void setPath(QJsonObject &o, const QString &path, const QJsonValue &value)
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
inline void addFields(QFormLayout *form, QWidget *owner, const QList<Field> &fields, const QJsonObject &obj, const QStringList &images, const QStringList &sounds,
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
			e->setPlaceholderText(f.hint);
			e->setToolTip(f.hint);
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
inline QJsonObject askFields(QWidget *parent, const QString &title, const QList<Field> &fields, const QStringList &images, const QStringList &sounds)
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

inline QString keyName(QKeyEvent *e)
{
	return GameRuntime::keyName(e->key(), e->text());
}

} // namespace SceneParts

using namespace SceneParts;

class GameSceneView : public QWidget
{
public:
	explicit GameSceneView(SceneEditor *editor) : QWidget(editor), m_editor(editor)
	{
		setFocusPolicy(Qt::StrongFocus);
		setMinimumSize(160, 120); // small enough that the tree and the inspector beside it still fit
		setMouseTracking(true);
		setAcceptDrops(true); // pictures from the Assets tab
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

	// A tilemap's tiles in the world (its entity is the top-left corner); null for other objects.
	static QRectF tilemapRect(const QJsonObject &e)
	{
		const QJsonObject tm = e.value(QStringLiteral("components")).toObject().value(QStringLiteral("tilemap")).toObject();
		if (tm.isEmpty()) return QRectF();
		const QSize n = TileMap::extent(TileMap::rows(tm.value(QStringLiteral("map")).toString()));
		const double size = qMax(1, tm.value(QStringLiteral("tileSize")).toInt(32));
		return QRectF(e.value(QStringLiteral("x")).toDouble(), e.value(QStringLiteral("y")).toDouble(), qMax(1, n.width()) * size, qMax(1, n.height()) * size);
	}

	QString entityAt(QPointF widget) const
	{
		const QPointF w = toWorld(widget);
		const QJsonArray ents = m_editor->scene().value(QStringLiteral("entities")).toArray();
		const QJsonArray locked = m_editor->scene().value(QStringLiteral("lockedLayers")).toArray();
		for (qsizetype i = ents.size() - 1; i >= 0; --i) {
			const QJsonObject e = ents[i].toObject();
			if (locked.contains(QJsonValue(e.value(QStringLiteral("layer")).toDouble(0)))) continue; // a locked layer can't be picked in the scene
			const QRectF tiles = tilemapRect(e);
			if (!tiles.isNull()) {
				if (tiles.contains(w)) return e.value(QStringLiteral("id")).toString();
				continue;
			}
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
		const QRectF tiles = tilemapRect(e);
		if (!tiles.isNull()) {
			const QRectF box(toWidget(tiles.topLeft()), toWidget(tiles.bottomRight()));
			if (m_editor->tilePainting()) {
				// The grid one tile past the map, and the tile under the mouse.
				const double size = qMax(1, e.value(QStringLiteral("components")).toObject().value(QStringLiteral("tilemap")).toObject().value(QStringLiteral("tileSize")).toInt(32));
				const double cell = size * widgetScale();
				const QRectF grid = box.adjusted(0, 0, cell, cell);
				p.setPen(QPen(QColor(255, 255, 255, 50), 1));
				for (double x = grid.left(); x <= grid.right() + 0.5; x += cell) p.drawLine(QPointF(x, grid.top()), QPointF(x, grid.bottom()));
				for (double y = grid.top(); y <= grid.bottom() + 0.5; y += cell) p.drawLine(QPointF(grid.left(), y), QPointF(grid.right(), y));
				if (m_hover.x() >= tiles.left() && m_hover.y() >= tiles.top()) {
					const QPointF corner(tiles.left() + std::floor((m_hover.x() - tiles.left()) / size) * size, tiles.top() + std::floor((m_hover.y() - tiles.top()) / size) * size);
					p.setPen(QPen(QColor(0xff, 0xb0, 0x20), 2));
					p.setBrush(Qt::NoBrush);
					p.drawRect(QRectF(toWidget(corner), QSizeF(cell, cell)));
				}
			}
			p.setPen(QPen(QColor(0xff, 0xb0, 0x20), 1.5, Qt::DashLine));
			p.setBrush(Qt::NoBrush);
			p.drawRect(box.adjusted(-2, -2, 2, 2));
		} else if (!e.isEmpty()) {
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
		if (m_editor->tilePainting()) {
			m_painting = true;
			m_editor->paintTile(toWorld(e->position()), true);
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
		m_hover = toWorld(e->position());
		if (m_editor->tilePainting()) update();
		if (m_painting) {
			m_editor->paintTile(m_hover, false);
		} else if (m_panning) {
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
		if (m_painting) {
			m_painting = false;
			m_editor->endTileStroke();
		}
		if (m_dragging && (e->position() - m_press).manhattanLength() > 2) {
			m_editor->moveEntity(m_editor->selected(), m_dragPos.x(), m_dragPos.y(), true);
		}
		m_dragging = m_panning = false;
		update();
	}
	void dragEnterEvent(QDragEnterEvent *e) override
	{
		auto *list = qobject_cast<QListWidget *>(e->source());
		if (!m_editor->playing() && list && list->currentItem() && !list->currentItem()->data(Qt::UserRole).toString().isEmpty()) e->acceptProposedAction();
	}
	void dragMoveEvent(QDragMoveEvent *e) override { e->acceptProposedAction(); }
	void dropEvent(QDropEvent *e) override
	{
		auto *list = qobject_cast<QListWidget *>(e->source());
		if (!list || !list->currentItem()) return;
		m_editor->dropAsset(list->currentItem()->data(Qt::UserRole).toString(), toWorld(e->position()));
		e->acceptProposedAction();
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
	QPointF m_press, m_start, m_dragPos, m_hover;
	bool m_dragging = false, m_panning = false, m_painting = false;
};
