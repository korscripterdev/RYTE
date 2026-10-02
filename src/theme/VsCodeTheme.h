#pragma once

#include <QJsonObject>
#include <QString>

// VS Code color themes (colors, tokenColors, include, semanticTokenColors) turned
// into RYTE themes, so theme extensions from VS Code / Open VSX work as they are.
namespace VsCodeTheme {

bool isVsCodeTheme(const QJsonObject &theme);
// A RYTE theme JSON (id, name, dark, colors) for Theme::fromJson.
QJsonObject toRyteTheme(const QString &path, const QString &id, const QString &name, const QString &uiTheme);

}
