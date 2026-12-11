#pragma once

#include "editor/EditorTab.h"
#include "office/common/Scriptable.h"

#include <QJsonObject>

#include <functional>

class GameRuntime;
class QFormLayout;
class QLabel;
class QPlainTextEdit;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;
class GameSceneView;

// Dev Studio › game scenes (.ryscene): a 2D game editor. Entities in a hierarchy, each with a
// transform and components — shape, sprite (with animation frames), text, physics body,
// collider, camera — plus ready-made behaviours (platformer, top-down, follow, collectible,
// spawner…), no-code event sheets (when → if → do) and JavaScript. ▶ Play runs the game in
// the editor with the same engine an exported HTML5 game uses.
class SceneEditor : public EditorTab, public Scriptable
{
	Q_OBJECT

public:
	explicit SceneEditor(const QString &path, QWidget *parent = nullptr);
	~SceneEditor() override;
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("play"); }
	bool isModified() const override;
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;
	static bool handles(const QString &path);
	static bool createEmpty(const QString &path, QString *error);
	static QJsonObject starterScene();
	// The HTML5 page of a scene (engine, scene and assets in one file).
	static QByteArray exportHtml(const QJsonObject &scene, const QString &folder, QString *error);

	QString scriptKind() const override { return QStringLiteral("scene"); }
	QJsonObject scriptState(const QJsonObject &query) const override;
	bool scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error) override;

	// For the view.
	const QJsonObject &scene() const { return m_scene; }
	QString selected() const { return m_selected; }
	void select(const QString &id);
	void moveEntity(const QString &id, double x, double y, bool commit);
	bool playing() const { return m_play != nullptr; }
	bool paused() const { return m_paused; }
	GameRuntime *runtime();

private:
	void buildToolbar();
	void edit(const QString &label, const std::function<void(QJsonObject &)> &fn, bool merge = false);
	void refreshTree();
	void refreshInspector();
	void rebuildPreview();
	void addEntity(const QString &preset);
	void addBehaviour();
	void addEvent();
	void addEventAction();
	void importAsset(bool sound);
	void play();
	void stop();
	void setPaused(bool paused);
	bool stepFrame(); // true when a breakpoint stopped it
	bool afterStep(); // breakpoints, fired events, the watch list; true when a breakpoint stopped it
	void toggleBreakpoint();
	void showFired(const QJsonArray &fired);
	void refreshWatch();
	void exportGame();
	int indexOf(const QString &id) const;
	QJsonObject entity(const QString &id) const;
	void setEntity(QJsonObject &scene, const QJsonObject &e) const;

	QString m_path;
	bool m_modified = false;
	QJsonObject m_scene;
	QString m_selected;
	QList<QJsonObject> m_undo, m_redo;
	GameSceneView *m_view;
	QTreeWidget *m_tree;
	QWidget *m_inspector;
	QFormLayout *m_form;
	QTreeWidget *m_events;
	QPlainTextEdit *m_script;
	QTreeWidget *m_watch;
	QLabel *m_status;
	QLabel *m_notice;
	GameRuntime *m_preview;
	GameRuntime *m_play = nullptr;
	QTimer *m_tick;
	qint64 m_lastTick = 0;
	bool m_paused = false;
	int m_watchTicks = 0;
	bool m_updating = false;
};
