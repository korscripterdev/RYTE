#pragma once

#include "editor/EditorTab.h"
#include "studio/UiDocument.h"

class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QGraphicsScene;
class QGraphicsView;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QUndoStack;

// Dev Studio › UI Designer: place text, buttons, boxes, inputs and images on a screen, move them
// with the mouse (snapping to an 8-pixel grid), edit every property on the right, undo, save as
// .ryui and export a standalone HTML page.
class UiDesigner : public EditorTab
{
	Q_OBJECT

public:
	explicit UiDesigner(const QString &path, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("layout"); }
	bool isModified() const override;
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;

	// The element under change, by id; used by the canvas items.
	void moveElement(const QString &id, const QPointF &topLeft);

signals:
	void previewRequested(const QString &htmlPath);

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	void rebuildScene();
	void fitScreen();
	void selectElement(const QString &id);
	void showProperties();
	void change(const std::function<void(UiDocument::Document &)> &edit); // one undo step
	void addElement(UiDocument::Kind kind);
	bool exportHtml(QString *path);
	int indexOf(const QString &id) const;

	QString m_path;
	UiDocument::Document m_doc;
	QString m_selected;
	int m_serial = 1;
	bool m_updating = false;
	QUndoStack *m_undo;
	QGraphicsScene *m_scene;
	QGraphicsView *m_view;
	QListWidget *m_layers;
	QWidget *m_properties;
	QLineEdit *m_name;
	QLineEdit *m_text;
	QDoubleSpinBox *m_x;
	QDoubleSpinBox *m_y;
	QDoubleSpinBox *m_w;
	QDoubleSpinBox *m_h;
	QDoubleSpinBox *m_fontSize;
	QSpinBox *m_fontWeight;
	QDoubleSpinBox *m_radius;
	QDoubleSpinBox *m_borderWidth;
	QDoubleSpinBox *m_opacity;
	QDoubleSpinBox *m_rotation;
	QComboBox *m_align;
	QPushButton *m_fg;
	QPushButton *m_bg;
	QPushButton *m_border;
};
