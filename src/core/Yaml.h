#pragma once

#include <QJsonValue>
#include <QString>

// Reads the YAML that config and API files use: block mappings and sequences, "- key: value"
// items, plain / quoted scalars, | and > block text, [flow] and {flow} collections, comments.
// Anchors, aliases, tags and multi-document streams are not read.
// shortcut: a subset reader, not a full YAML 1.2 parser; swap in a library if files need anchors.
namespace Yaml {

QJsonValue parse(const QString &text, QString *error = nullptr);

} // namespace Yaml
