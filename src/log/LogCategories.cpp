#include "log/LogCategories.h"

#include <QHash>
#include <QReadWriteLock>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace Log::Categories {

namespace {

struct Registry {
	QReadWriteLock lock;
	QHash<QString, Category> categories;
	QSet<QString> disabled;
	QHash<QString, int> levels;
	bool builtins = false;
};

Registry &registry()
{
	static Registry r;
	return r;
}

// RYTE's categories, with what they are for.
const char *const kBuiltins[][2] = {
	{ "System", QT_TRANSLATE_NOOP("Log", "The operating system and the process") },
	{ "Core", QT_TRANSLATE_NOOP("Log", "RYTE's core services") },
	{ "Startup", QT_TRANSLATE_NOOP("Log", "Starting RYTE") },
	{ "Shutdown", QT_TRANSLATE_NOOP("Log", "Quitting RYTE") },
	{ "Debug", QT_TRANSLATE_NOOP("Log", "The debugger and debug sessions") },
	{ "Error", QT_TRANSLATE_NOOP("Log", "Errors without a better category") },
	{ "Crash", QT_TRANSLATE_NOOP("Log", "Crashes and abnormal exits") },
	{ "Build", QT_TRANSLATE_NOOP("Log", "Builds and tasks") },
	{ "Compiler", QT_TRANSLATE_NOOP("Log", "Compilers and their output") },
	{ "Runtime", QT_TRANSLATE_NOOP("Log", "Running programs, games and apps") },
	{ "GUI", QT_TRANSLATE_NOOP("Log", "Windows, widgets and Qt messages") },
	{ "Command", QT_TRANSLATE_NOOP("Log", "Menu commands and the command console") },
	{ "Plugin", QT_TRANSLATE_NOOP("Log", "Built-in add-ons") },
	{ "Extension", QT_TRANSLATE_NOOP("Log", "Extensions and the extension host") },
	{ "Network", QT_TRANSLATE_NOOP("Log", "Network requests") },
	{ "Performance", QT_TRANSLATE_NOOP("Log", "Timings and samples") },
	{ "Memory", QT_TRANSLATE_NOOP("Log", "Memory use") },
	{ "CPU", QT_TRANSLATE_NOOP("Log", "Processor use") },
	{ "GPU", QT_TRANSLATE_NOOP("Log", "Graphics and the GPU") },
	{ "Filesystem", QT_TRANSLATE_NOOP("Log", "Files and folders") },
	{ "Workspace", QT_TRANSLATE_NOOP("Log", "Workspaces and Studios") },
	{ "Project", QT_TRANSLATE_NOOP("Log", "Projects (.ryproj)") },
	{ "Collaboration", QT_TRANSLATE_NOOP("Log", "Sharing and Git") },
	{ "Recovery", QT_TRANSLATE_NOOP("Log", "Backups, snapshots and recovery") },
	{ "AI", QT_TRANSLATE_NOOP("Log", "The AI chat and AI tools") },
	{ "Security", QT_TRANSLATE_NOOP("Log", "Permissions and security checks") },
	{ "Authentication", QT_TRANSLATE_NOOP("Log", "Signing in and keys") },
	{ "Database", QT_TRANSLATE_NOOP("Log", "Databases") },
	{ "Configuration", QT_TRANSLATE_NOOP("Log", "Settings") },
	{ "Terminal", QT_TRANSLATE_NOOP("Log", "The terminal") },
	{ "Process", QT_TRANSLATE_NOOP("Log", "Programs RYTE starts") },
	{ "Thread", QT_TRANSLATE_NOOP("Log", "Background work") },
	{ "Rendering", QT_TRANSLATE_NOOP("Log", "Drawing and previews") },
	{ "Input", QT_TRANSLATE_NOOP("Log", "Keyboard, mouse and input methods") },
	{ "Audio", QT_TRANSLATE_NOOP("Log", "Sound") },
	{ "Video", QT_TRANSLATE_NOOP("Log", "Video") },
	{ "Export", QT_TRANSLATE_NOOP("Log", "Exporting files") },
	{ "Import", QT_TRANSLATE_NOOP("Log", "Importing files") },
	{ "Logging", QT_TRANSLATE_NOOP("Log", "The Log Center itself") },
};

bool validName(const QString &name)
{
	static const QRegularExpression re(QStringLiteral("^[A-Za-z][A-Za-z0-9._-]{0,63}$"));
	return re.match(name).hasMatch();
}

} // namespace

void registerBuiltins()
{
	Registry &r = registry();
	QWriteLocker lock(&r.lock);
	if (r.builtins) return;
	r.builtins = true;
	for (const auto &b : kBuiltins) {
		Category c;
		c.name = QString::fromLatin1(b[0]);
		c.description = QString::fromLatin1(b[1]);
		r.categories.insert(c.name, c);
	}
}

bool add(const QString &name, const QString &description, const QString &owner)
{
	if (!validName(name)) return false;
	Registry &r = registry();
	QWriteLocker lock(&r.lock);
	auto it = r.categories.find(name);
	if (it != r.categories.end()) {
		if (it->owner != owner) return false;
		it->description = description;
		return true;
	}
	Category c;
	c.name = name;
	c.description = description;
	c.owner = owner;
	c.enabled = !r.disabled.contains(name);
	c.minimumLevel = r.levels.value(name, -1);
	r.categories.insert(name, c);
	return true;
}

void removeOwner(const QString &owner)
{
	if (owner.isEmpty()) return;
	Registry &r = registry();
	QWriteLocker lock(&r.lock);
	for (auto it = r.categories.begin(); it != r.categories.end();) {
		it = it->owner == owner ? r.categories.erase(it) : std::next(it);
	}
}

bool contains(const QString &name)
{
	Registry &r = registry();
	QReadLocker lock(&r.lock);
	return r.categories.contains(name);
}

QList<Category> all()
{
	Registry &r = registry();
	QReadLocker lock(&r.lock);
	QList<Category> out = r.categories.values();
	std::sort(out.begin(), out.end(), [](const Category &a, const Category &b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
	return out;
}

QStringList names()
{
	QStringList out;
	for (const Category &c : all()) out << c.name;
	return out;
}

void setDisabled(const QStringList &names)
{
	Registry &r = registry();
	QWriteLocker lock(&r.lock);
	r.disabled = QSet<QString>(names.begin(), names.end());
	for (auto it = r.categories.begin(); it != r.categories.end(); ++it) it->enabled = !r.disabled.contains(it.key());
}

void setLevels(const QHash<QString, int> &minimumLevels)
{
	Registry &r = registry();
	QWriteLocker lock(&r.lock);
	r.levels = minimumLevels;
	for (auto it = r.categories.begin(); it != r.categories.end(); ++it) it->minimumLevel = r.levels.value(it.key(), -1);
}

bool passes(const QString &category, Level level, Level globalMinimum)
{
	Registry &r = registry();
	QReadLocker lock(&r.lock);
	if (r.disabled.contains(category)) return level >= Level::Critical; // crashes always get through
	const int own = r.levels.value(category, -1);
	return int(level) >= (own >= 0 ? own : int(globalMinimum));
}

} // namespace Log::Categories
