#pragma once

#include "log/LogTypes.h"

#include <QHash>
#include <QList>
#include <QString>

// The category registry. RYTE's own categories are registered at start; modules and extensions add
// their own (an extension's go away with it). Each category can be switched off or given its own
// minimum level (settings logging.disabledCategories and logging.categoryLevels). Thread-safe.
namespace Log::Categories {

struct Category {
	QString name;
	QString description; // untranslated; shown through QCoreApplication::translate("Log", …)
	QString owner;		 // empty for RYTE's own, else the module or extension id
	bool enabled = true;
	int minimumLevel = -1; // -1: the global level
};

void registerBuiltins(); // idempotent
// False when the name is taken by another owner or is not a valid name (letters, digits, . _ -, ≤ 64).
bool add(const QString &name, const QString &description, const QString &owner);
void removeOwner(const QString &owner); // an extension stopped
bool contains(const QString &name);
QList<Category> all(); // sorted by name
QStringList names();

// Settings applied by the engine.
void setDisabled(const QStringList &names);
void setLevels(const QHash<QString, int> &minimumLevels);
// Whether `level` events of `category` pass (the engine checks the global level first).
bool passes(const QString &category, Level level, Level globalMinimum);

} // namespace Log::Categories
