#pragma once

#include <QJsonObject>
#include <QString>

// What the Studio editors (documents, sheets, slides, 3D, CAD, sound, video, photos, game scenes,
// apps) offer to extensions and the AI: their content as JSON, and changes as JSON operations.
// Each editor documents its own `kind`, state and operations in docs/EXTENSION-STUDIO-API.md.
//
// Changes go through the editor's undo stack, so one apply is one undo step; an apply that fails
// changes nothing.
class Scriptable
{
public:
	virtual ~Scriptable() = default;
	virtual QString scriptKind() const = 0; // "document", "sheet", "slides", "model3d", "drawing", "audio", "video", "scene", …
	// `query` narrows what comes back (a range of cells, one slide…); empty for a summary.
	virtual QJsonObject scriptState(const QJsonObject &query) const = 0;
	virtual bool scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error) = 0;
};
