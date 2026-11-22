#pragma once

// Code screenshot mode: the selected lines (or the whole file) as a picture with their syntax colours,
// drawn on with pencil, pen, brush, highlighter, shapes, arrows and text, parts hidden with a mosaic,
// then copied or saved as PNG.
#include <QColor>
#include <QDialog>
#include <QImage>
#include <QList>
#include <QPointF>
#include <QRectF>

class CodeEditor;
class QLabel;
class QScrollArea;
class QSpinBox;
class QToolButton;

namespace CodeScreenshot {

enum class Tool { Pencil, Pen, Brush, Highlighter, Rectangle, Ellipse, Arrow, Text, Mosaic };

struct Shape
{
	Tool tool = Tool::Pen;
	QColor color;
	int width = 3;
	QList<QPointF> points; // strokes; first and last point for shapes
	QString text;
};

// The code as a picture: lines [firstLine, lastLine] of the editor with the editor's colours.
QImage renderCode(CodeEditor *editor, int firstLine, int lastLine, bool lineNumbers, bool frame, const QString &title);
// The picture with the shapes drawn on it, in order (a mosaic pixelates what is under it so far).
QImage compose(const QImage &base, const QList<Shape> &shapes);

class Dialog : public QDialog
{
	Q_OBJECT
public:
	Dialog(CodeEditor *editor, QWidget *parent = nullptr);

private:
	void rebuildBase();
	void refresh();
	void copyImage();
	void saveImage();

	class Canvas;
	CodeEditor *m_editor = nullptr;
	int m_first = 0;
	int m_last = 0;
	QString m_title;
	bool m_lineNumbers = true;
	bool m_frame = true;
	QImage m_base;
	QList<Shape> m_shapes;
	QList<Shape> m_redo;
	Tool m_tool = Tool::Pen;
	QColor m_color = QColor(0xff, 0x4d, 0x4f);
	int m_width = 4;
	Canvas *m_canvas = nullptr;
	QScrollArea *m_scroll = nullptr;
	QList<QToolButton *> m_toolButtons;
	QToolButton *m_colorButton = nullptr;
	QSpinBox *m_widthBox = nullptr;
};

} // namespace CodeScreenshot
