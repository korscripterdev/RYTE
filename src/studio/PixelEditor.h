#pragma once

#include "editor/EditorTab.h"

#include <QImage>

class PixelCanvas;
class QLabel;
class QToolButton;
class QUndoStack;

// Designer Studio › Pixel Studio: pixel art on a zoomable grid with a pencil, eraser, line, fill and
// colour picker, a palette, mirror drawing and undo; PNG in and out.
class PixelEditor : public EditorTab
{
	Q_OBJECT

public:
	// An empty path starts a new canvas of the given size.
	PixelEditor(const QString &path, QSize newSize, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("image"); }
	bool isModified() const override;
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;

private:
	void setColor(const QColor &color);
	void updateStatus();

	QString m_path;
	PixelCanvas *m_canvas;
	QUndoStack *m_undo;
	QToolButton *m_colorButton;
	QLabel *m_status;
};
