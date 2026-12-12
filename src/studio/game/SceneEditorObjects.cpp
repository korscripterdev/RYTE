// Game scene editor › adding objects, behaviours, events and assets.
#include "studio/game/SceneEditor.h"

#include "office/common/EditorKit.h"
#include "studio/game/GameRuntime.h"
#include "studio/game/SceneEditorParts.h"

#include <QComboBox>
#include <QInputDialog>
#include <QRegularExpression>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUuid>

#include <cmath>

using namespace SceneParts;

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
	} else if (preset == QLatin1String("tilemap")) {
		name = tr("Tilemap");
		e.insert(QStringLiteral("x"), 0); // the top-left corner
		e.insert(QStringLiteral("y"), view.height() - 64);
		c.insert(QStringLiteral("tilemap"), QJsonObject { { "map", QString(int(view.width() / 32), QLatin1Char('#')) }, { "tileSize", 32 },
												 { "colors", "#:#6b4f3a =:#2e8b57" }, { "solid", "#=" } });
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
	const QList<Kind> list = allBehaviours();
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
	cond->setToolTip(tr("Functions: random(a, b), randint(a, b), min, max, abs, floor, ceil, round, sqrt, clamp(v, a, b), sin and cos (degrees), atan2(y, x), distance(x1, y1, x2, y2), count(\"tag\")"));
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

QList<Kind> SceneEditor::allBehaviours()
{
	QList<Kind> list = behaviours();
	QString error;
	const QJsonArray defs = GameRuntime::pluginDefinitions(QFileInfo(m_path).absolutePath(), &error);
	if (!error.isEmpty()) m_status->setText(tr("Plugin error: %1").arg(error));
	static const QHash<QString, Field::Type> types { { QStringLiteral("number"), Field::Number }, { QStringLiteral("text"), Field::Text }, { QStringLiteral("bool"), Field::Bool },
		{ QStringLiteral("color"), Field::Color }, { QStringLiteral("choice"), Field::Choice }, { QStringLiteral("image"), Field::Image }, { QStringLiteral("sound"), Field::Sound } };
	for (const QJsonValue &v : defs) {
		const QJsonObject d = v.toObject();
		Kind k { d.value(QStringLiteral("type")).toString(), tr("%1 (plugin)").arg(d.value(QStringLiteral("label")).toString()), {} };
		for (const QJsonValue &fv : d.value(QStringLiteral("fields")).toArray()) {
			const QJsonObject f = fv.toObject();
			const QString key = f.value(QStringLiteral("key")).toString();
			if (key.isEmpty() || key == QLatin1String("type")) continue; // "type" names the behaviour itself
			Field field { key, f.value(QStringLiteral("label")).toString(key), types.value(f.value(QStringLiteral("type")).toString().toLower(), Field::Text), f.value(QStringLiteral("default")).toVariant() };
			for (const QJsonValue &o : f.value(QStringLiteral("options")).toArray()) field.options << o.toString();
			if (field.type == Field::Choice && field.options.isEmpty()) field.type = Field::Text;
			k.fields << field;
		}
		bool builtIn = false;
		for (const Kind &b : list) builtIn |= b.id == k.id;
		if (!builtIn) list << k; // a plugin cannot replace a built-in behaviour (the engine runs built-ins first)
	}
	return list;
}

void SceneEditor::newBehaviourPlugin()
{
	if (m_path.isEmpty()) {
		m_status->setText(tr("Save the scene first; plugins live in a plugins folder next to it."));
		return;
	}
	bool ok = false;
	QString name = QInputDialog::getText(this, tr("New Behaviour Plugin"), tr("Behaviour name (letters, numbers, - and _)"), QLineEdit::Normal, QStringLiteral("wobble"), &ok).trimmed();
	name.remove(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]")));
	if (!ok || name.isEmpty()) return;
	const QString dir = QDir(QFileInfo(m_path).absolutePath()).filePath(QStringLiteral("plugins"));
	const QString path = QDir(dir).filePath(name + QStringLiteral(".js"));
	if (!QFileInfo::exists(path)) {
		QDir().mkpath(dir);
		QFile f(path);
		if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
			m_status->setText(tr("Could not create %1").arg(QDir::toNativeSeparators(path)));
			return;
		}
		f.write(QStringLiteral(R"JS(// A behaviour plugin for RYTE game scenes. Every .js file in this plugins folder is loaded in
// RYTE, in the desktop program and in exported HTML5 games. See docs/GAME-ENGINE.md, "Plugins".
RyteEngine.defineBehavior({
	type: '%1',
	label: '%1',
	// number, text, bool, color, choice (with options: [...]), image or sound
	fields: [
		{ key: 'amount', label: 'Amount (degrees)', type: 'number', default: 15 },
		{ key: 'speed', label: 'Speed', type: 'number', default: 4 }
	],
	// every frame: entity has x, y, vx, vy, rotation, scaleX, scaleY, alpha, visible, state (yours), components
	update: function (entity, settings, dt, game) {
		entity.state.wobble = (entity.state.wobble || 0) + dt;
		entity.rotation = Math.sin(entity.state.wobble * settings.speed) * settings.amount;
	},
	// when it touches another entity
	collide: function (entity, settings, other, game) {
	}
});
)JS").arg(name).toUtf8());
	}
	m_status->setText(tr("Plugin %1: edit it, then Add Behaviour lists it.").arg(name));
	emit openFileRequested(path);
}
