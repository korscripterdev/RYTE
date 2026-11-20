#pragma once

#include <QString>

// Turns a fragment shader (GLSL, Shadertoy-style GLSL, HLSL or a Unity ShaderLab file) into the
// body of a WebGL 2 fragment shader for the live preview. The preview's prelude declares the inputs
// (vUv, vNormal, vWorldPos), the uniforms (time, resolution, texture, light) and `fragColor`; the
// result defines everything else and a `void main()` that writes fragColor.
namespace ShaderSource {

enum class Kind { Glsl, Hlsl, ShaderLab };
Kind kindFor(const QString &path, const QString &source);
bool isShaderFile(const QString &path);

struct Result {
	QString code;	 // goes after the prelude
	QString note;	 // what was translated or assumed, shown under the preview
	QString error;	 // nothing usable was found (no fragment program)
};
Result toWebGl(const QString &source, Kind kind);

// Every name the prelude declares; a user declaration of one of them is dropped.
QStringList preludeNames();
QString prelude();
// The whole fragment shader the preview compiles: prelude, the translated code, and an entry point
// that can add the preview light (uniform uPreviewLight) on top of the shader's own color.
QString fragmentShader(const QString &source, const QString &path, QString *note, QString *error);

} // namespace ShaderSource
