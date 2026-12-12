#pragma once
#include <QJsonObject>
#include <QString>
namespace GameLogic {
// Returns a stable diagnostic key; an empty string means a valid acyclic graph.
QString validate(const QJsonObject &graph);
}
