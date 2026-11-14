#include "extensions/ExtensionManifest.h"

#include "core/Workspace.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

namespace {

QJsonObject readJson(const QString &path, QString *error = nullptr)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		if (error) {
			*error = f.errorString();
		}
		return {};
	}
	QJsonParseError e;
	const QJsonDocument doc = QJsonDocument::fromJson(Workspace::stripJsonComments(f.readAll()), &e);
	if (error && !doc.isObject()) {
		*error = e.errorString();
	}
	return doc.object();
}

// "%key%" -> the string from package.nls.<language>.json (falling back to the base language, then package.nls.json).
QJsonValue localize(const QJsonValue &v, const QJsonObject &nls)
{
	if (v.isString()) {
		const QString s = v.toString();
		if (s.size() > 2 && s.startsWith(QLatin1Char('%')) && s.endsWith(QLatin1Char('%'))) {
			const QJsonValue t = nls.value(s.mid(1, s.size() - 2));
			if (t.isString()) {
				return t;
			}
			if (t.isObject()) {
				return t.toObject().value(QStringLiteral("message"));
			}
		}
		return v;
	}
	if (v.isArray()) {
		QJsonArray out;
		for (const QJsonValue &item : v.toArray()) {
			out.append(localize(item, nls));
		}
		return out;
	}
	if (v.isObject()) {
		QJsonObject out;
		const QJsonObject o = v.toObject();
		for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
			out.insert(it.key(), localize(it.value(), nls));
		}
		return out;
	}
	return v;
}

QString str(const QJsonObject &o, const char *key)
{
	return o.value(QLatin1String(key)).toString();
}

QStringList strings(const QJsonValue &v)
{
	QStringList out;
	if (v.isString()) {
		out << v.toString();
	}
	for (const QJsonValue &item : v.toArray()) {
		if (item.isString()) {
			out << item.toString();
		}
	}
	return out;
}

// An icon reference: a file in the extension, a "$(codicon)" (mapped to RYTE's icon of the same name), or a RYTE icon name.
QString iconRef(const QJsonValue &v, const QDir &dir)
{
	QString s = v.isObject() ? v.toObject().value(QStringLiteral("dark")).toString() : v.toString();
	if (s.isEmpty()) {
		return s;
	}
	static const QRegularExpression codicon(QStringLiteral("^\\$\\(([\\w-]+)(~spin)?\\)$"));
	const auto m = codicon.match(s);
	if (m.hasMatch()) {
		return m.captured(1);
	}
	if (s.contains(QLatin1Char('.')) || s.contains(QLatin1Char('/'))) {
		return QDir::cleanPath(dir.filePath(s));
	}
	return s;
}

} // namespace

QString ExtensionManifest::manifestFile(const QString &folder)
{
	const QDir dir(folder);
	if (QFileInfo::exists(dir.filePath(QStringLiteral("ryte-extension.json")))) {
		return dir.filePath(QStringLiteral("ryte-extension.json"));
	}
	if (QFileInfo::exists(dir.filePath(QStringLiteral("package.json")))) {
		return dir.filePath(QStringLiteral("package.json"));
	}
	return QString();
}

bool ExtensionManifest::load(const QString &folder, const QString &uiLanguage, ExtensionManifest *out, QString *errorMessage)
{
	const QString file = manifestFile(folder);
	if (file.isEmpty()) {
		if (errorMessage) {
			*errorMessage = QCoreApplication::translate("Extensions", "No ryte-extension.json or package.json in %1.").arg(QDir::toNativeSeparators(folder));
		}
		return false;
	}
	QString parseError;
	QJsonObject o = readJson(file, &parseError);
	if (o.isEmpty()) {
		if (errorMessage) {
			*errorMessage = QCoreApplication::translate("Extensions", "%1 is not valid JSON: %2").arg(QFileInfo(file).fileName(), parseError);
		}
		return false;
	}
	ExtensionManifest m;
	m.vscode = file.endsWith(QLatin1String("package.json"));
	if (m.vscode && !o.contains(QStringLiteral("engines"))) {
		if (errorMessage) {
			*errorMessage = QCoreApplication::translate("Extensions", "package.json has no \"engines\" field, so it is not an extension.");
		}
		return false;
	}

	// Localization of "%key%" strings (VS Code's package.nls files).
	const QDir dir(folder);
	QJsonObject nls = readJson(dir.filePath(QStringLiteral("package.nls.json")));
	const QString lang = uiLanguage.toLower().replace(QLatin1Char('_'), QLatin1Char('-'));
	for (const QString &candidate : { lang.section(QLatin1Char('-'), 0, 0), lang }) {
		const QJsonObject specific = readJson(dir.filePath(QStringLiteral("package.nls.%1.json").arg(candidate)));
		for (auto it = specific.constBegin(); it != specific.constEnd(); ++it) {
			nls.insert(it.key(), it.value());
		}
	}
	if (!nls.isEmpty()) {
		o = localize(o, nls).toObject();
	}
	m.raw = o;

	m.name = str(o, "name");
	m.publisher = str(o, "publisher");
	if (m.name.isEmpty()) {
		if (errorMessage) {
			*errorMessage = QCoreApplication::translate("Extensions", "The manifest has no \"name\".");
		}
		return false;
	}
	if (m.publisher.isEmpty()) {
		m.publisher = QStringLiteral("local");
	}
	m.id = (m.publisher + QLatin1Char('.') + m.name).toLower();
	m.displayName = str(o, "displayName");
	if (m.displayName.isEmpty()) {
		m.displayName = m.name;
	}
	m.description = str(o, "description");
	m.version = str(o, "version");
	if (m.version.isEmpty()) {
		m.version = QStringLiteral("0.0.0");
	}
	if (const QString icon = str(o, "icon"); !icon.isEmpty()) {
		m.icon = QDir::cleanPath(dir.filePath(icon));
	}
	m.main = str(o, "main");
	if (m.main.isEmpty() && m.vscode) {
		m.main = str(o, "browser"); // web extensions: also plain JavaScript
	}
	m.license = str(o, "license");
	const QJsonValue repo = o.value(QStringLiteral("repository"));
	m.repository = repo.isObject() ? repo.toObject().value(QStringLiteral("url")).toString() : repo.toString();
	m.homepage = str(o, "homepage");
	const QJsonObject engines = o.value(QStringLiteral("engines")).toObject();
	m.engine = engines.value(QStringLiteral("ryte")).toString(engines.value(QStringLiteral("vscode")).toString());
	m.categories = strings(o.value(QStringLiteral("categories")));
	m.keywords = strings(o.value(QStringLiteral("keywords")));
	m.activationEvents = strings(o.value(QStringLiteral("activationEvents")));
	m.permissions = strings(o.value(QStringLiteral("permissions")));
	m.extensionDependencies = strings(o.value(QStringLiteral("extensionDependencies")));
	if (const QString l10n = str(o, "l10n"); !l10n.isEmpty()) {
		m.l10nFolder = QDir::cleanPath(dir.filePath(l10n));
	}

	const QJsonObject c = o.value(QStringLiteral("contributes")).toObject();
	for (const QJsonValue &v : c.value(QStringLiteral("commands")).toArray()) {
		const QJsonObject x = v.toObject();
		ExtensionCommand cmd { str(x, "command"), str(x, "title"), str(x, "category"), iconRef(x.value(QStringLiteral("icon")), dir), str(x, "enablement") };
		if (!cmd.command.isEmpty()) {
			if (cmd.title.isEmpty()) {
				cmd.title = cmd.command;
			}
			m.commands << cmd;
		}
	}
	const QJsonValue keys = c.value(QStringLiteral("keybindings"));
	for (const QJsonValue &v : keys.isArray() ? keys.toArray() : QJsonArray { keys }) {
		const QJsonObject x = v.toObject();
		ExtensionKeybinding k { str(x, "command"), str(x, "key"), str(x, "mac"), str(x, "when"), x.value(QStringLiteral("args")) };
		if (!k.command.isEmpty() && (!k.key.isEmpty() || !k.mac.isEmpty())) {
			m.keybindings << k;
		}
	}
	const QJsonObject menus = c.value(QStringLiteral("menus")).toObject();
	for (auto it = menus.constBegin(); it != menus.constEnd(); ++it) {
		for (const QJsonValue &v : it.value().toArray()) {
			const QJsonObject x = v.toObject();
			if (!str(x, "command").isEmpty()) {
				m.menus << ExtensionMenuItem { it.key(), str(x, "command"), str(x, "when"), str(x, "group") };
			}
		}
	}
	const QJsonValue configuration = c.value(QStringLiteral("configuration"));
	m.configuration = configuration.isArray() ? configuration.toArray() : configuration.isObject() ? QJsonArray { configuration } : QJsonArray();
	m.themes = c.value(QStringLiteral("themes")).toArray();
	m.snippets = c.value(QStringLiteral("snippets")).toArray();
	m.languages = c.value(QStringLiteral("languages")).toArray();
	m.grammars = c.value(QStringLiteral("grammars")).toArray();
	m.iconThemes = c.value(QStringLiteral("iconThemes")).toArray();
	const QJsonObject icons = c.value(QStringLiteral("icons")).toObject();
	for (auto it = icons.constBegin(); it != icons.constEnd(); ++it) {
		// RYTE: "name": "icons/x.svg". VS Code icon fonts ({ default: { fontPath } }) are not supported.
		if (it.value().isString()) {
			m.icons.insert(it.key(), QDir::cleanPath(dir.filePath(it.value().toString())));
		}
	}
	const QJsonObject containers = c.value(QStringLiteral("viewsContainers")).toObject();
	for (auto it = containers.constBegin(); it != containers.constEnd(); ++it) {
		for (const QJsonValue &v : it.value().toArray()) {
			const QJsonObject x = v.toObject();
			m.viewContainers << ExtensionViewContainer { str(x, "id"), str(x, "title"), iconRef(x.value(QStringLiteral("icon")), dir), it.key() };
		}
	}
	const QJsonObject views = c.value(QStringLiteral("views")).toObject();
	for (auto it = views.constBegin(); it != views.constEnd(); ++it) {
		for (const QJsonValue &v : it.value().toArray()) {
			const QJsonObject x = v.toObject();
			ExtensionView view { str(x, "id"), str(x, "name"), it.key(), x.value(QStringLiteral("type")).toString(QStringLiteral("tree")),
				iconRef(x.value(QStringLiteral("icon")), dir), str(x, "when") };
			if (!view.id.isEmpty()) {
				m.views << view;
			}
		}
	}
	for (const QJsonValue &v : c.value(QStringLiteral("languageServers")).toArray()) {
		const QJsonObject x = v.toObject();
		ExtensionLanguageServer s { str(x, "id"), strings(x.value(QStringLiteral("languages"))), str(x, "command"), strings(x.value(QStringLiteral("args"))) };
		if (!s.command.isEmpty() && !s.languages.isEmpty()) {
			if (s.id.isEmpty()) {
				s.id = m.id + QLatin1Char('.') + s.languages.first();
			}
			m.languageServers << s;
		}
	}
	// VS Code: contributed commands activate their extension (implicit onCommand).
	for (const ExtensionCommand &cmd : std::as_const(m.commands)) {
		const QString event = QStringLiteral("onCommand:") + cmd.command;
		if (!m.activationEvents.contains(event)) {
			m.activationEvents << event;
		}
	}
	for (const ExtensionView &view : std::as_const(m.views)) {
		const QString event = QStringLiteral("onView:") + view.id;
		if (!m.activationEvents.contains(event)) {
			m.activationEvents << event;
		}
	}
	for (const QJsonValue &v : std::as_const(m.languages)) {
		const QString event = QStringLiteral("onLanguage:") + v.toObject().value(QStringLiteral("id")).toString();
		if (m.hasCode() && !m.activationEvents.contains(event)) {
			m.activationEvents << event;
		}
	}
	*out = m;
	return true;
}
