#pragma once

#include <QList>
#include <QPair>
#include <QString>

// The installer's text in RYTE's ten languages, from :/strings.json
// ({ "ko": { "English text": "번역", … }, … }). English is the key itself.
namespace Strings {

QList<QPair<QString, QString>> languages(); // code, native name
QString systemLanguage();                   // best match for Windows' language
QString language();
void setLanguage(const QString &code);
QString get(const char *english);

} // namespace Strings
