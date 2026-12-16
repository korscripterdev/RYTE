#pragma once
#include <QJsonObject>
#include <QString>

// Node-based fragment-shader editor: turns a node graph into a GLSL fragment shader.
// Graph JSON: { "nodes": [ { "id", "type", "x", "y", <params> } ],
//               "links": [ { "from": nodeId, "to": nodeId, "toPort": name } ] }
// Each node has one output; "toPort" names which input of the target it feeds.
// The shader exposes: varying vec2 vUv; uniform float iTime; uniform vec2 iResolution.
namespace ShaderGraph {

struct Result {
	QString frag;   // the fragment shader, empty on error
	QString error;  // a human-readable reason when frag is empty
};

// Node types usable in a graph, with their input port names (for the editor's palette).
QStringList nodeTypes();
QStringList inputPorts(const QString &type);
QString validate(const QJsonObject &graph, bool requireOutput = true);

Result generate(const QJsonObject &graph);

// The vertex shader the preview pairs with every generated fragment shader.
QString vertexShader();

}
