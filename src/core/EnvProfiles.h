#pragma once

#include <QMap>
#include <QString>
#include <QStringList>

// Environment profiles: .env.dev, .env.staging, .env.prod … in a project folder. The chosen one
// (with .env under it) goes into the programs RYTE starts for you: terminals, builds, tests, debugging.
namespace EnvProfiles {

QStringList profiles(const QString &root); // "dev", "staging", "prod" (not example / sample / template)
QMap<QString, QString> parse(const QString &text); // dotenv: KEY=value, export, quotes, # comments
bool risky(const QString &profile);          // prod, production, live
QString active(const QString &root);
void setActive(const QString &root, const QString &profile); // empty: none
// .env then .env.<profile>; empty without a profile.
QMap<QString, QString> variables(const QString &root, const QString &profile);

} // namespace EnvProfiles
