#pragma once

#include "editor/EditorTab.h"
#include "office/slides/Presentation.h"
#include "office/common/Scriptable.h"

#include <functional>

class QDoubleSpinBox;
class QListWidget;
class QPlainTextEdit;
class QComboBox;
class QLabel;
class QUndoStack;
class SlideCanvas;

// Designer Studio › slides: a presentation editor. PPTX (positions, text formatting, shapes,
// pictures, notes) and PPT (text); text boxes, shapes, pictures, layouts, colour themes,
// transitions, a full-screen slide show; PPTX, PDF, PNG and Markdown out.
class SlideEditor : public EditorTab, public Scriptable
{
	Q_OBJECT

public:
	explicit SlideEditor(const QString &path, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("thumbnails"); }
	bool isModified() const override;
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;
	static bool handles(const QString &path);
	static bool createEmpty(const QString &path, QString *error);

	QString scriptKind() const override { return QStringLiteral("slides"); }
	QJsonObject scriptState(const QJsonObject &query) const override;
	bool scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error) override;

	// The canvas calls these.
	Slides::Presentation &presentation() { return m_doc; }
	int currentSlide() const { return m_current; }
	void edit(const QString &label, const std::function<void(Slides::Presentation &)> &fn, bool merge = false);
	void selectionChanged();

private:
	void buildToolbar();
	void refreshThumbnails();
	void refreshProperties();
	void setCurrent(int slide);
	void addSlide(const QString &layout);
	void addElement(Slides::Element element);
	void present(int from);
	void exportImages();

	QString m_path;
	bool m_nativeSave = true;
	bool m_modified = false;
	Slides::Presentation m_doc;
	int m_current = 0;
	QListWidget *m_thumbs;
	SlideCanvas *m_canvas;
	QPlainTextEdit *m_notes;
	QLabel *m_notice;
	QLabel *m_status;
	QDoubleSpinBox *m_x, *m_y, *m_w, *m_h, *m_rot, *m_size;
	QComboBox *m_transition;
	QUndoStack *m_undo;
	bool m_updating = false;
};
