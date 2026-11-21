#pragma once

#include "editor/EditorTab.h"
#include "office/cad/Dxf.h"
#include "office/common/Scriptable.h"

#include <functional>

class CadCanvas;
class QLabel;
class QLineEdit;
class QListWidget;
class QUndoStack;

// Designer Studio › CAD: a 2D drawing editor for DXF (and DWG through the ODA File Converter or
// LibreDWG). Lines, polylines, rectangles, circles, arcs, text and points; select, move, copy,
// rotate, scale, mirror, delete; grid and object snaps, ortho, layers, measuring, typed
// coordinates ("10,20", "@5,0"); DXF R12, DWG, SVG and PNG out.
class DrawingEditor : public EditorTab, public Scriptable
{
	Q_OBJECT

public:
	explicit DrawingEditor(const QString &path, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("image"); }
	bool isModified() const override;
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;
	static bool handles(const QString &path);
	static bool createEmpty(const QString &path, QString *error);

	QString scriptKind() const override { return QStringLiteral("drawing"); }
	QJsonObject scriptState(const QJsonObject &query) const override;
	bool scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error) override;

	// For the canvas.
	Dxf::Drawing &drawing() { return m_drawing; }
	QString currentLayer() const { return m_layer; }
	void edit(const QString &label, const std::function<void(Dxf::Drawing &)> &fn);
	void setStatus(const QString &text);
	void selectionChanged();

private:
	void buildToolbar();
	void refreshLayers();
	void transformSelection(const QString &kind);
	void exportAs();
	QString converterPath() const;

	QString m_path;
	QString m_dwgTemp; // the DXF a DWG was converted to
	bool m_nativeSave = true;
	bool m_modified = false;
	Dxf::Drawing m_drawing;
	QString m_layer = QStringLiteral("0");
	CadCanvas *m_canvas;
	QListWidget *m_layers;
	QLineEdit *m_command;
	QLabel *m_status;
	QLabel *m_notice;
	QUndoStack *m_undo;
	bool m_updating = false;
};
