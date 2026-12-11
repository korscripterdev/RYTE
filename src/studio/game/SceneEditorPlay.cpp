// Game scene editor › playing the game inside the editor.
#include "studio/game/SceneEditor.h"

#include "office/common/EditorKit.h"
#include "studio/game/GameRuntime.h"
#include "studio/game/SceneEditorParts.h"
#include "theme/ThemeManager.h"

#include <QFile>
#include <QJsonArray>
#include <QTreeWidget>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QTimer>

#include <cmath>

using namespace SceneParts;

GameRuntime *SceneEditor::runtime()
{
	return m_play ? m_play : m_preview;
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
	m_paused = false;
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
	m_paused = false;
	showFired({});
	m_watch->clear();
	refreshAnimator(); // back to the start animation
	m_view->update();
	rebuildPreview();
}

void SceneEditor::setPaused(bool paused)
{
	if (!m_play || m_paused == paused) return;
	m_paused = paused;
	m_lastTick = 0;
	m_status->setText(paused ? tr("Paused: F6 resumes, F10 steps one frame") : tr("Playing"));
	refreshWatch();
}

bool SceneEditor::stepFrame()
{
	if (!m_play) return false;
	m_paused = true;
	m_play->step(1.0 / 60);
	const bool hit = afterStep();
	refreshWatch();
	m_view->update();
	if (!hit) m_status->setText(tr("Paused at frame %1").arg(m_play->snapshot().value(QStringLiteral("frame")).toDouble()));
	return hit;
}

bool SceneEditor::afterStep()
{
	const QJsonObject debug = m_play->debugFrame();
	showFired(debug.value(QStringLiteral("fired")).toArray());
	const QJsonObject hit = debug.value(QStringLiteral("breakHit")).toObject();
	if (!hit.isEmpty()) {
		const QString id = hit.value(QStringLiteral("id")).toString();
		const int event = hit.value(QStringLiteral("event")).toInt();
		m_paused = true;
		if (m_selected != id) select(id);
		showFired(debug.value(QStringLiteral("fired")).toArray());
		if (QTreeWidgetItem *item = m_events->topLevelItem(event)) m_events->setCurrentItem(item);
		m_status->setText(tr("Stopped at a breakpoint: event %1 of %2. F6 resumes, F10 steps one frame")
							  .arg(event + 1)
							  .arg(entity(id).value(QStringLiteral("name")).toString(id)));
		refreshWatch();
		return true;
	}
	if (++m_watchTicks % 10 == 0) refreshWatch(); // about six times a second
	return false;
}

void SceneEditor::showFired(const QJsonArray &fired)
{
	const QColor ran = [] {
		QColor c = RYTE_THEME.theme().color("accent");
		c.setAlpha(70);
		return c;
	}();
	QSet<int> hits;
	for (const QJsonValue &v : fired) {
		const QJsonObject f = v.toObject();
		if (f.value(QStringLiteral("id")).toString() == m_selected) hits.insert(f.value(QStringLiteral("event")).toInt());
	}
	for (int i = 0; i < m_events->topLevelItemCount(); ++i) {
		QTreeWidgetItem *item = m_events->topLevelItem(i);
		for (int c = 0; c < item->columnCount(); ++c) item->setBackground(c, hits.contains(i) ? QBrush(ran) : QBrush());
	}
}

void SceneEditor::refreshWatch()
{
	if (!m_play) return;
	const QJsonObject snap = m_play->snapshot();
	m_watch->setUpdatesEnabled(false);
	m_watch->clear();
	new QTreeWidgetItem(m_watch, { tr("Time"), QStringLiteral("%1 s · %2").arg(snap.value(QStringLiteral("time")).toDouble(), 0, 'f', 2).arg(tr("frame %1").arg(snap.value(QStringLiteral("frame")).toDouble())) });
	auto *vars = new QTreeWidgetItem(m_watch, { tr("Variables") });
	const QJsonObject v = snap.value(QStringLiteral("vars")).toObject();
	for (auto it = v.begin(); it != v.end(); ++it) {
		const QJsonValue value = it.value();
		const QString text = value.isString() ? value.toString() : value.isDouble() ? QString::number(value.toDouble()) : value.isBool() ? (value.toBool() ? QStringLiteral("true") : QStringLiteral("false"))
			: QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));
		new QTreeWidgetItem(vars, { it.key(), value.isArray() ? QString::fromUtf8(QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact)) : text });
	}
	vars->setExpanded(true);
	for (const QJsonValue &ev : snap.value(QStringLiteral("entities")).toArray()) {
		const QJsonObject e = ev.toObject();
		if (e.value(QStringLiteral("id")).toString() != m_selected) continue;
		auto *obj = new QTreeWidgetItem(m_watch, { e.value(QStringLiteral("name")).toString() });
		for (const char *key : { "x", "y", "vx", "vy" }) {
			new QTreeWidgetItem(obj, { QString::fromLatin1(key), QString::number(e.value(QLatin1String(key)).toDouble(), 'f', 1) });
		}
		new QTreeWidgetItem(obj, { QStringLiteral("grounded"), e.value(QStringLiteral("grounded")).toBool() ? QStringLiteral("true") : QStringLiteral("false") });
		if (e.contains(QStringLiteral("anim"))) {
			new QTreeWidgetItem(obj, { tr("Animation"), e.value(QStringLiteral("anim")).toString() });
			showAnimState(e.value(QStringLiteral("anim")).toString());
		}
		obj->setExpanded(true);
	}
	m_watch->setUpdatesEnabled(true);
}

void SceneEditor::toggleBreakpoint()
{
	QTreeWidgetItem *item = m_events->currentItem();
	if (!item || m_selected.isEmpty()) {
		m_status->setText(tr("Select an event in the Events list first"));
		return;
	}
	const int ev = item->parent() ? m_events->indexOfTopLevelItem(item->parent()) : m_events->indexOfTopLevelItem(item);
	const QString id = m_selected;
	const QJsonArray events = entity(id).value(QStringLiteral("components")).toObject().value(QStringLiteral("events")).toArray();
	if (ev < 0 || ev >= events.size()) return;
	const bool on = !events.at(ev).toObject().value(QStringLiteral("breakpoint")).toBool();
	edit(tr("Breakpoint"), [this, id, ev, on](QJsonObject &s) {
		QJsonObject e = entity(id);
		QJsonObject comps = e.value(QStringLiteral("components")).toObject();
		QJsonArray list = comps.value(QStringLiteral("events")).toArray();
		QJsonObject one = list.at(ev).toObject();
		if (on) one.insert(QStringLiteral("breakpoint"), true); else one.remove(QStringLiteral("breakpoint"));
		list[ev] = one;
		comps.insert(QStringLiteral("events"), list);
		e.insert(QStringLiteral("components"), comps);
		setEntity(s, e);
	});
	if (m_play) m_play->setBreakpoint(id, ev, on);
	refreshInspector();
	if (QTreeWidgetItem *again = m_events->topLevelItem(ev)) m_events->setCurrentItem(again);
}
