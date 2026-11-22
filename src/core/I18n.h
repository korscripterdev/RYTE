#pragma once

#include <QString>
#include <QStringList>

class QApplication;

// UI translations. Available languages are discovered from the compiled-in
// translation catalogs (":/i18n/ryte_<code>.qm"); nothing is listed in code.
namespace I18n {

QStringList availableLanguages();          // e.g. "en", "ko", "zh_TW"
QString configuredLanguage();              // saved choice, empty = follow the system
QString effectiveLanguage();               // what is actually used
void setConfiguredLanguage(const QString &code);
QString displayName(const QString &code);  // native name, e.g. "한국어"
void install(QApplication &app);           // load catalogs before any UI is created
void installOverrides(QApplication &app, const QString &code); // the user's own wording, asked first

}
