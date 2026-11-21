// Game scene editor › playing the game inside the editor.
#include "studio/game/SceneEditor.h"

#include "office/common/EditorKit.h"
#include "studio/game/GameRuntime.h"
#include "studio/game/SceneEditorParts.h"

#include <QFile>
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
