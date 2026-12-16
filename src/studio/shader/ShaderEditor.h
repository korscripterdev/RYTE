#pragma once

#include "editor/EditorTab.h"

#include <QJsonObject>

class ShaderCanvas;
class ShaderGraphPreview;
class QLabel;
class QPushButton;
class QUndoStack;

// Dev Studio › Shader: a fragment shader drawn as nodes (.ryshader). The graph is turned into GLSL
// (ShaderGraph) and shown live on a quad; "Copy GLSL" / "Export…" write the generated shader.
class ShaderEditor : public EditorTab
{
	Q_OBJECT

public:
	explicit ShaderEditor(const QString &path, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("shader"); }
	bool isModified() const override { return m_modified; }
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;

private:
	void setGraph(const QJsonObject &graph, bool markModified);
	void addNode(const QString &type);
	void editNode(const QString &id);
	void regenerate();
	void setModified(bool on);
	bool writeTo(const QString &path);

	QString m_path;
	QJsonObject m_graph;
	QString m_glsl;
	int m_counter = 0;
	bool m_modified = false;
	ShaderCanvas *m_canvas;
	ShaderGraphPreview *m_preview;
	QLabel *m_error;
	QWidget *m_palette;
	QPushButton *m_copy, *m_export;
	QUndoStack *m_undo;
	bool m_loadFailed = false;
};
