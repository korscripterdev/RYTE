#pragma once

#include "editor/EditorTab.h"
#include "office/common/Scriptable.h"
#include "studio/ui/UiDocument.h"

class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QGraphicsScene;
class QGraphicsItem;
class QGraphicsView;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QUndoStack;

// Dev Studio › UI Designer: place text, buttons, boxes, inputs and images on a screen, move them
// with the mouse (snapping to an 8-pixel grid), edit every property on the right, undo, save as
// .ryui and export a standalone HTML page.
class UiDesigner : public EditorTab, public Scriptable
{
	Q_OBJECT

public:
	explicit UiDesigner(const QString &path, QWidget *parent = nullptr);
	~UiDesigner() override;
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("layout"); }
	bool isModified() const override;
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;

	// For the Dev Studio AI: the screen as JSON, and a change set applied as one undo step.
	QString aiContext() const;
	bool applyAiChanges(const QJsonObject &changes, bool dryRun, QStringList *summary, QString *error);
	bool exportQml(); // asks where; true when written

	// Extensions (UiDesignerApp.cpp): kind "ui". State is the .ryui JSON; each operation is a change
	// set (see UiDocument::applyChanges) and may also carry "window" and "script".
	QString scriptKind() const override { return QStringLiteral("ui"); }
	QJsonObject scriptState(const QJsonObject &query) const override;
	bool scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error) override;
	bool exportReact();

	// After a drag: every moved item's new place, as one undo step (several can move together).
	void commitMoves();
	void commitResize(const QString &id, const QSizeF &size);
	// Smart guides: where a dragged element may snap (other elements and the screen), and the lines shown.
	QList<QRectF> snapTargets(const QGraphicsItem *moving) const;
	void showGuides(const QList<QLineF> &lines);
	// Running the design as an app (UiDesignerApp.cpp).
	void runApp();
	void windowSettings();
	void editAppScript();
	void editClickScript();

signals:
	void previewRequested(const QString &htmlPath);

protected:
	void resizeEvent(QResizeEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void rebuildScene();
	void fitScreen();
	void selectElement(const QString &id);
	void showProperties();
	void change(const std::function<void(UiDocument::Document &)> &edit); // one undo step
	void addElement(UiDocument::Kind kind);
	bool exportHtml(QString *path);
	QStringList selectedIds() const; // every selected element, the primary one included
	int indexOf(const QString &id) const;

	QString m_path;
	UiDocument::Document m_doc;
	QJsonObject m_copiedStyle; // Copy Style
	QList<class QGraphicsLineItem *> m_guides; // smart guides while dragging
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
	QPushButton *m_gradient;
	QPushButton *m_gradientOff;
	QDoubleSpinBox *m_gradientAngle;
	QDoubleSpinBox *m_shadow;
	QComboBox *m_screen;
	QComboBox *m_anchorX;
	QComboBox *m_layout;
	QDoubleSpinBox *m_gap;
	QDoubleSpinBox *m_padding;
	QComboBox *m_link;
	QComboBox *m_anchorY;
};
