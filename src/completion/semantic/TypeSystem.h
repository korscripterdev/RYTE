#pragma once

#include "completion/syntax/LanguageRules.h"

#include <QString>
#include <QStringList>

// Type strings as written in code: normalizing, comparing, container element types, literal
// types and default values. Conservative on purpose: an unknown type stays unknown.
namespace Completion::TypeSystem {

// "const std::vector<Item> &" → "std::vector<Item>"; "Optional[str]" stays; "&mut Vec<T>" → "Vec<T>".
QString normalize(const QString &type);
// The type name without namespace and generic arguments: "std::vector<Item>" → "vector".
QString baseName(const QString &type);
// Generic arguments: "Map<K, V>" → [K, V]; "list[str]" → [str].
QStringList arguments(const QString &type);
bool isPointer(const QString &type);
// What iterating over a value of this type yields: vector<Item> → Item, list[str] → str, T[] → T,
// map<K,V> → pair<K,V>, string → char. Empty when unknown.
QString elementType(const QString &type, const LanguageRules &rules);
bool isContainer(const QString &type, const LanguageRules &rules);
bool isString(const QString &type);
bool isBoolean(const QString &type);
bool isNumeric(const QString &type);
// 0 = incompatible, 1 = unknown, 2 = convertible (int → double, T* → bool), 3 = the same type.
int compatibility(const QString &expected, const QString &actual);
// The type of a literal or a constructor call written as an initializer ("new Foo(", "Foo{", "[]", "3.5"), or empty.
QString literalType(const QString &expression, const LanguageRules &rules);
// A value of the type for a generated "return …": 0, false, "", nullptr, None, {} … or empty.
QString defaultValue(const QString &type, const LanguageRules &rules);

} // namespace Completion::TypeSystem
