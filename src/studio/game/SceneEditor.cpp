#include "studio/game/SceneEditor.h"
#include "studio/game/SceneEditorParts.h"

#include "office/common/EditorKit.h"
#include "studio/game/GameRuntime.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QScrollArea>
#include <QSplitter>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUuid>
#include <QVBoxLayout>

#include <cmath>

using namespace SceneParts;

// ---- Schemas: what each component, behaviour and action has --------------------------------

// ---- View -------------------------------------------------------------------------------------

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
	QToolButton *breakButton = evButton(tr("● Breakpoint"));
	breakButton->setToolTip(tr("Pause the game when the selected event runs (also while playing)"));
	connect(breakButton, &QToolButton::clicked, this, &SceneEditor::toggleBreakpoint);
	QToolButton *delEvent = evButton(tr("Delete"));
	el->addLayout(eb);
	tabs->addTab(eventsTab, tr("Events"));
	m_script = new QPlainTextEdit(tabs);
	m_script->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
	m_script->setPlaceholderText(tr("// JavaScript for this object:\n// function onStart(self, game) { }\n// function onUpdate(self, game, dt) { self.x += 50 * dt; }\n"
									"// function onCollide(self, other, game) { if (other.tags.includes('enemy')) game.vars.lives--; }\n// function onKey(self, key, game) { }\n// function onClick(self, game) { }"));
	tabs->addTab(m_script, tr("Script"));
	m_watch = new QTreeWidget(tabs);
	m_watch->setHeaderLabels({ tr("Name"), tr("Value") });
	m_watch->setRootIsDecorated(true);
	m_watch->setToolTip(tr("While the game plays: its variables and the selected object's position and speed"));
	tabs->addTab(m_watch, tr("Watch"));
	buildTilesTab(tabs);
	buildAnimatorTab(tabs);
	buildTimelineTab(tabs);
	buildAssetsTab(tabs);
	buildLogicTab(tabs);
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
		if (m_paused) return;
		m_play->step(dt);
		afterStep();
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
	shortcut(QKeySequence(Qt::Key_F6), [this] { if (m_play) setPaused(!m_paused); });
	shortcut(QKeySequence(Qt::Key_F10), [this] { stepFrame(); });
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

