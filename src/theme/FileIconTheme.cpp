#include "theme/FileIconTheme.h"

#include "core/Settings.h"
#include "editor/Languages.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>

namespace FileIconTheme {

namespace {

struct State
{
	QList<Contribution> contributions;
	QString loadedId;
	bool loadedLight = false;
	bool active = false;
	Definitions definitions;
	QHash<QString, QIcon> icons; // by image path
};

State &state()
{
	static State s;
	return s;
}

void ensureLoaded()
{
	State &s = state();
	const QString id = Settings::stringValue("workbench.fileIconTheme");
	const bool light = !RYTE_THEME.theme().dark;
	if (id == s.loadedId && light == s.loadedLight) {
		return;
	}
	s.loadedId = id;
	s.loadedLight = light;
	s.active = false;
	s.icons.clear();
	s.definitions = Definitions();
	for (const Contribution &c : std::as_const(s.contributions)) {
		if (c.id != id) {
			continue;
		}
		QFile f(c.path);
		if (f.open(QIODevice::ReadOnly)) {
			s.definitions = parse(QJsonDocument::fromJson(f.readAll()).object(), QFileInfo(c.path).absolutePath(), light);
			s.active = !s.definitions.iconPaths.isEmpty();
		}
	}
}

} // namespace

void setContributions(const QList<Contribution> &themes)
{
	state().contributions = themes;
	state().loadedId = QStringLiteral("\x01"); // reload on next use
}

QList<Contribution> contributions()
{
	return state().contributions;
}

bool isActive()
{
	ensureLoaded();
	return state().active;
}

QIcon icon(const QString &path, bool folder, bool expanded)
{
	ensureLoaded();
	State &s = state();
	if (!s.active) {
		return QIcon();
	}
	const QString image = s.definitions.iconPath(QFileInfo(path).fileName(), folder, expanded, [&path] { return Languages::forFile(path).id; });
	if (image.isEmpty()) {
		return QIcon();
	}
	auto it = s.icons.find(image);
	if (it == s.icons.end()) {
		it = s.icons.insert(image, QFileInfo::exists(image) ? QIcon(image) : QIcon());
	}
	return it.value();
}

void reload()
{
	state().loadedId = QStringLiteral("\x01");
}

} // namespace FileIconTheme
