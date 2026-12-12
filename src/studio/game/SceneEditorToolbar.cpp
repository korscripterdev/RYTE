// Game scene editor › the toolbar and its menus.
#include "studio/game/SceneEditor.h"

#include "office/common/EditorKit.h"
#include "studio/game/GameRuntime.h"
#include "studio/game/SceneEditorParts.h"

#include <QInputDialog>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QToolBar>
#include <QUuid>
#include <QVBoxLayout>

#include <cmath>

using namespace SceneParts;

void SceneEditor::buildToolbar()
{
	QToolBar *bar = EditorKit::toolBar(this);
	static_cast<QVBoxLayout *>(layout())->addWidget(bar);
	EditorKit::button(bar, tr("Save"), tr("Save (Ctrl+S)"), [this] { save(); });
	EditorKit::button(bar, tr("Export Game…"), tr("An HTML5 page, an installable web app or a zip for itch.io"), [this] { exportGame(); });
	bar->addSeparator();
	EditorKit::setThemeIcon(EditorKit::button(bar, tr("Play Game"), tr("Run the game here (F5); Esc stops"), [this] { play(); }), QStringLiteral("play"), tr("Play Game"));
	EditorKit::button(bar, tr("Pause"), tr("Pause or resume the running game (F6)"), [this] { setPaused(!m_paused); });
	EditorKit::button(bar, tr("Step Frame"), tr("Run one frame (1/60 s) and pause (F10)"), [this] { stepFrame(); });
	EditorKit::button(bar, tr("■ Stop"), tr("Stop and go back to editing"), [this] { stop(); });
	bar->addSeparator();
	QMenu *add = EditorKit::menuButton(bar, tr("Add"), tr("Objects to place in the scene"));
	const QList<QPair<QString, QString>> presets { { QStringLiteral("empty"), tr("Empty Object") }, { QStringLiteral("box"), tr("Box") }, { QStringLiteral("ball"), tr("Ball") },
		{ QStringLiteral("text"), tr("Text") }, { QStringLiteral("sprite"), tr("Sprite (picture)") }, { QStringLiteral("player"), tr("Player (platformer)") },
		{ QStringLiteral("topdown"), tr("Player (top-down)") }, { QStringLiteral("platform"), tr("Platform (solid)") }, { QStringLiteral("coin"), tr("Coin (collectible)") },
		{ QStringLiteral("enemy"), tr("Enemy (follows the player)") }, { QStringLiteral("hud"), tr("Score text (on screen)") },
		{ QStringLiteral("tilemap"), tr("Tilemap (level)") } };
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
			{ tr("Gravity"), m_scene.value(QStringLiteral("gravity")).toArray().at(1).toDouble(980), -10000, 10000, 0 },
			{ tr("Darkness for lights (0 = off)"), m_scene.value(QStringLiteral("lighting")).toObject().value(QStringLiteral("darkness")).toDouble(0), 0, 1, 2 } };
		if (!EditorKit::askNumbers(this, tr("Scene Settings"), f)) return;
		edit(tr("Scene Settings"), [f](QJsonObject &s) {
			s.insert(QStringLiteral("width"), f[0].value);
			s.insert(QStringLiteral("height"), f[1].value);
			s.insert(QStringLiteral("gravity"), QJsonArray { 0, f[2].value });
			QJsonObject lighting = s.value(QStringLiteral("lighting")).toObject();
			lighting.insert(QStringLiteral("darkness"), f[3].value);
			if (f[3].value > 0) s.insert(QStringLiteral("lighting"), lighting); else s.remove(QStringLiteral("lighting"));
		});
	});
	EditorKit::add(more, tr("Background Colour…"), [this] {
		const QColor c = EditorKit::pickColor(this, QColor(m_scene.value(QStringLiteral("background")).toString()), tr("Background"));
		if (c.isValid()) edit(tr("Background"), [c](QJsonObject &s) { s.insert(QStringLiteral("background"), c.name()); });
	});
	EditorKit::add(more, tr("New Behaviour Plugin…"), [this] { newBehaviourPlugin(); });
	EditorKit::add(more, tr("Lock Layers…"), [this] {
		QStringList now;
		for (const QJsonValue &v : m_scene.value(QStringLiteral("lockedLayers")).toArray()) now << QString::number(v.toDouble());
		bool ok = false;
		const QString text = QInputDialog::getText(this, tr("Lock Layers"), tr("Layers that can't be picked or moved in the scene (like 0, 2); empty unlocks all"),
			QLineEdit::Normal, now.join(QStringLiteral(", ")), &ok);
		if (!ok) return;
		QJsonArray layers;
		for (const QString &part : text.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
			bool isNumber = false;
			const double n = part.trimmed().toDouble(&isNumber);
			if (isNumber && !layers.contains(QJsonValue(n))) layers.append(n);
		}
		edit(tr("Lock Layers"), [layers](QJsonObject &s) {
			if (layers.isEmpty()) s.remove(QStringLiteral("lockedLayers")); else s.insert(QStringLiteral("lockedLayers"), layers);
		});
		if (!m_selected.isEmpty() && layers.contains(QJsonValue(entity(m_selected).value(QStringLiteral("layer")).toDouble(0)))) select(QString());
		m_status->setText(layers.isEmpty() ? tr("No layer is locked") : tr("Locked layers: %1. Objects on them can still be picked in the list.").arg(text.trimmed()));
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
