#pragma once

#include <QString>
#include <QVariant>

#include <functional>

// VS Code "when" clauses for menus and key bindings:
//   editorTextFocus && editorLangId == python && !editorReadonly
//   resourceExtname =~ /\.(md|txt)$/ || config.myExt.enabled
// Supported: ! && || ( ) == != =~ < <= > >= in, 'strings', numbers, true / false.
namespace WhenClause {

// Looks up a context key (editorLangId, resourceFilename, view, config.x …); invalid = undefined.
using Context = std::function<QVariant(const QString &key)>;

bool evaluate(const QString &expression, const Context &context);

}
