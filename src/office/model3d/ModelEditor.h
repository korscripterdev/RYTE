#pragma once

#include "editor/EditorTab.h"
#include "office/model3d/Scene3D.h"
#include "office/common/Scriptable.h"

#include <functional>

class Model3DCanvas;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QToolButton;
class QUndoStack;

// Designer Studio › 3D: a scene editor for OBJ, STL, PLY, glTF/GLB, FBX and .ryscene3d.
// Objects can be added (primitives or other model files), moved, rotated and scaled by
// dragging or by numbers, recoloured, hidden, renamed, merged and saved as GLB, glTF, OBJ,
// STL, PLY or .ryscene3d.
class ModelEditor : public EditorTab, public Scriptable
{
	Q_OBJECT

public:
	explicit ModelEditor(const QString &path, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("diamond"); }
	bool isModified() const override;
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;
	static bool handles(const QString &path);

	QString scriptKind() const override { return QStringLiteral("model3d"); }
	QJsonObject scriptState(const QJsonObject &query) const override;
	bool scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error) override;

	// For the canvas.
	Scene3D::Scene &scene() { return m_scene; }
	QList<int> &selection() { return m_selected; }
	void edit(const QString &label, const std::function<void(Scene3D::Scene &)> &fn, bool merge = false);
	void selectionChanged();
	QString mode() const { return m_mode; }
	QString axis() const { return m_axis; }

private:
	void buildToolbar();
	void refreshList();
	void refreshProperties();
	void importModel();

	QString m_path;
	bool m_nativeSave = true;
	bool m_modified = false;
	Scene3D::Scene m_scene;
	QList<int> m_selected;
	QString m_mode = QStringLiteral("move"); // move, rotate, scale
	QString m_axis;							 // "", "x", "y", "z"
	Model3DCanvas *m_canvas;
	QListWidget *m_list;
	QLineEdit *m_name;
	QDoubleSpinBox *m_pos[3], *m_rot[3], *m_scale[3];
	QToolButton *m_color;
	QLabel *m_info;
	QLabel *m_notice;
	QUndoStack *m_undo;
	bool m_updating = false;
};
