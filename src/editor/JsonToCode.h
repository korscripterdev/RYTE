#pragma once

#include <QString>

// Turns a pasted JSON sample into type declarations of the editor's language
// (TypeScript interfaces, Python dataclasses, Go structs, Rust structs, C# / Java /
// Kotlin / Swift classes, C++ structs), nested objects becoming their own types.
namespace JsonToCode {

// Whether the language has a generator.
bool supports(const QString &languageId);
// Whether text is a JSON object (or an array of objects) worth converting.
bool looksLikeJson(const QString &text);
// The declarations, or an empty string when text isn't usable JSON.
QString convert(const QString &text, const QString &languageId, const QString &rootName = QStringLiteral("Root"));

} // namespace JsonToCode
