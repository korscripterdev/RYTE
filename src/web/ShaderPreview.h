#pragma once

#include "editor/EditorTab.h"

#include <QPointer>
#include <QTimer>

class CodeEditorTab;
class QWebEngineView;

// Live shader preview beside the editor: the fragment shader (GLSL, Shadertoy GLSL, HLSL or Unity
// ShaderLab) drawn with WebGL 2 on a sphere, a cube or a sprite, with a light, a texture and alpha
// blending over a checkerboard. It redraws as you type; compile errors show on top.
class ShaderPreview : public EditorTab
{
	Q_OBJECT

public:
	ShaderPreview(const QString &filePath, CodeEditorTab *source, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("eye"); }
	void reload() override { push(); }

private:
	void push();

	QString m_path;
	QPointer<CodeEditorTab> m_source;
	QWebEngineView *m_view;
	QTimer m_timer;
	bool m_loaded = false;
};
