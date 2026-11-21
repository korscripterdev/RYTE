#pragma once

#include "editor/EditorTab.h"
#include "studio/PixelDoc.h"

#include <QImage>

class PixelCanvas;
class QLabel;
class QComboBox;
class QDialog;
class QGridLayout;
class QListWidget;
class QSpinBox;
class QTimer;
class QToolButton;
class QUndoStack;

// Designer Studio › Pixel Studio: pixel art on a zoomable grid with a pencil, eraser, line, fill and
// colour picker, a palette, mirror drawing, layers, animation frames (onion skin, playback, sprite
// sheet) and undo; PNG and .rypix (layers and frames) in and out.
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
	QString aiContext() const; // size, file and the colours in use, for the Designer Studio AI

private:
	void setColor(const QColor &color);
	void updateStatus();
	// One undo step: `edit` changes a copy of the document; false leaves everything as it was.
	bool editDoc(const std::function<bool(PixelDoc::Document &)> &edit, int frame, int layer);
	void pushDoc(const PixelDoc::Document &after, int frame, int layer);
	void setCurrent(int frame, int layer);
	void refreshPanels();
	QRegion workArea() const; // the selection, or the whole canvas
	void editLayer(const std::function<void(QImage &, const QRegion &)> &edit); // on the current layer's work area, one undo step
	void previewDialog(QDialog &dialog, const std::function<void(QImage &, const QRegion &)> &apply, const std::function<void()> &wire);
	void adjustDialog();
	void transformDialog();
	static QList<QColor> defaultPalette();
	void setPalette(const QList<QColor> &colors);
	void loadPalette();
	void copySelection(bool cut);
	void paste();
	void canvasSize();
	void exportGif();

	QString m_path;
	PixelDoc::Document m_doc;
	int m_frame = 0;
	int m_layer = 0;
	bool m_updating = false;
	PixelCanvas *m_canvas;
	QListWidget *m_layers;
	QLabel *m_frameLabel;
	QSpinBox *m_fps;
	QTimer *m_playTimer;
	QSpinBox *m_layerOpacity;
	QComboBox *m_layerBlend;
	QToolButton *m_moveButton;
	QGridLayout *m_palette;
	QUndoStack *m_undo;
	QToolButton *m_colorButton;
	QLabel *m_status;
};
