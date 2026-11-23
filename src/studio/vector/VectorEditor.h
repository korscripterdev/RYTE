#pragma once

#include "editor/EditorTab.h"
#include "office/common/Scriptable.h"

#include <QDomDocument>

class QLabel;
class QListWidget;
class QUndoStack;
class VectorCanvas;

// Designer Studio › Vector Editor: an SVG drawn as it is, with its shapes edited like paths —
// select (click), move, drag nodes and curve handles, delete nodes, draw with the pen (click for
// corners, drag for curves), fill and stroke. Only the edited shapes change; the rest of the file
// (groups, gradients, text, styles) is kept as written.
class VectorEditor : public EditorTab, public Scriptable
{
	Q_OBJECT

public:
	explicit VectorEditor(const QString &path, QWidget *parent = nullptr);
	~VectorEditor() override;
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("pen"); }
	bool isModified() const override;
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;

	// Extensions and the AI (VectorEditor.cpp): kind "vector".
	QString scriptKind() const override { return QStringLiteral("vector"); }
	QJsonObject scriptState(const QJsonObject &query) const override;
	bool scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error) override;

	// For the canvas and the undo steps.
	QDomDocument &doc() { return m_doc; }
	QList<QDomElement> shapes() const; // drawable shapes in document order (not inside defs, clip paths…)
	void setDocText(const QString &text);
	void commit(const QString &before, const QString &label); // one undo step from `before` to now
	void updateStatus();
	void refreshLayers();
	void notice(const QString &text); // a hint in the status line until the next change

private:
	bool load(const QString &path, QString *error);

	QString m_path;
	QDomDocument m_doc;
	QUndoStack *m_undo;
	VectorCanvas *m_canvas;
	QLabel *m_status;
	QListWidget *m_layers = nullptr;
};
