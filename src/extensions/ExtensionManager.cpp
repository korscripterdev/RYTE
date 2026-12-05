#include "extensions/ExtensionManager.h"

#include "core/Diagnostics.h"
#include "core/Env.h"
#include "core/I18n.h"
#include "core/Settings.h"
#include "core/Workspace.h"
#include "editor/Languages.h"
#include "editor/TextMate.h"
#include "theme/FileIconTheme.h"
#include "editor/Snippets.h"
#include "extensions/ExtensionLog.h"
#include "extensions/WhenClause.h"
#include "log/Log.h"
#include "lsp/LanguageServers.h"
#include "theme/ThemeManager.h"

#include <QBuffer>
#include <QClipboard>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDate>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QUrl>
#include <QtConcurrent>

#include <cstdio>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dpapi.h>
#pragma comment(lib, "crypt32.lib")
#endif

namespace {

QString appData()
{
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

QJsonObject readJsonFile(const QString &path)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		return {};
	}
	return QJsonDocument::fromJson(Workspace::stripJsonComments(f.readAll())).object();
}

bool writeJsonFile(const QString &path, const QJsonObject &o)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly)) {
		return false;
	}
	f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
	return f.commit();
}

bool copyRecursively(const QString &from, const QString &to, const QStringList &skip = {})
{
	QDir().mkpath(to);
	QDirIterator it(from, QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
	const QDir src(from);
	while (it.hasNext()) {
		const QString path = it.next();
		const QString rel = src.relativeFilePath(path);
		if (std::any_of(skip.cbegin(), skip.cend(), [&rel](const QString &s) { return rel == s || rel.startsWith(s + QLatin1Char('/')); })) {
			continue;
		}
		const QString target = to + QLatin1Char('/') + rel;
		if (it.fileInfo().isDir()) {
			QDir().mkpath(target);
		} else {
			QDir().mkpath(QFileInfo(target).absolutePath());
			QFile::remove(target);
			if (!QFile::copy(path, target)) {
				return false;
			}
			QFile(target).setPermissions(QFile(path).permissions() | QFileDevice::WriteOwner);
		}
	}
	return true;
}

// Glob ("**/*.{js,ts}", "src/*.md") -> regular expression on relative paths with '/'.
QRegularExpression globToRegex(QString glob)
{
	glob.replace(QLatin1Char('\\'), QLatin1Char('/'));
	QString re;
	int braces = 0;
	for (qsizetype i = 0; i < glob.size(); ++i) {
		const QChar c = glob.at(i);
		if (c == QLatin1Char('*')) {
			if (i + 1 < glob.size() && glob.at(i + 1) == QLatin1Char('*')) {
				++i;
				if (i + 1 < glob.size() && glob.at(i + 1) == QLatin1Char('/')) {
					++i;
					re += QStringLiteral("(?:.*/)?");
				} else {
					re += QStringLiteral(".*");
				}
			} else {
				re += QStringLiteral("[^/]*");
			}
		} else if (c == QLatin1Char('?')) {
			re += QStringLiteral("[^/]");
		} else if (c == QLatin1Char('{')) {
			++braces;
			re += QStringLiteral("(?:");
		} else if (c == QLatin1Char('}') && braces > 0) {
			--braces;
			re += QLatin1Char(')');
		} else if (c == QLatin1Char(',') && braces > 0) {
			re += QLatin1Char('|');
		} else {
			re += QRegularExpression::escape(QString(c));
		}
	}
	// A glob without a folder part matches the file name anywhere.
	if (!glob.contains(QLatin1Char('/'))) {
		re = QStringLiteral("(?:.*/)?") + re;
	}
	return QRegularExpression(QStringLiteral("^") + re + QStringLiteral("$"), QRegularExpression::CaseInsensitiveOption);
}

QString runTar(const QStringList &args, const QString &cwd = QString())
{
	QProcess tar;
	if (!cwd.isEmpty()) {
		tar.setWorkingDirectory(cwd);
	}
	tar.start(QStringLiteral("tar"), args);
	if (!tar.waitForFinished(120000)) {
		tar.kill();
		return QCoreApplication::translate("Extensions", "tar did not finish.");
	}
	if (tar.exitStatus() != QProcess::NormalExit || tar.exitCode() != 0) {
		const QString err = QString::fromLocal8Bit(tar.readAllStandardError()).trimmed();
		return err.isEmpty() ? QCoreApplication::translate("Extensions", "tar failed.") : err;
	}
	return QString();
}

} // namespace

ExtensionManager &ExtensionManager::instance()
{
	static ExtensionManager manager;
	return manager;
}

ExtensionManager::ExtensionManager()
{
	m_log = new ExtensionLog([this](const QJsonArray &events, int dropped) {
		sendEvent(QStringLiteral("log"), QJsonObject { { "events", events }, { "dropped", dropped } });
	}, this);
	// Crash reports name the extensions that were running.
	connect(this, &ExtensionManager::extensionsChanged, this, [this] {
		QStringList active;
		for (const ExtensionInfo &e : std::as_const(m_extensions)) {
			if (e.active) active << e.manifest.id + QLatin1Char('@') + e.manifest.version;
		}
		Log::setExtensions(active);
	});
	m_devReload.setSingleShot(true);
	m_devReload.setInterval(500);
	connect(&m_devReload, &QTimer::timeout, this, [this] {
		const QSet<QString> changed = std::exchange(m_devChanged, {});
		const QList<ExtensionInfo> extensions = m_extensions; // reloadExtension() rescans m_extensions
		for (const ExtensionInfo &e : extensions) {
			if (e.location == ExtensionInfo::Development
				&& std::any_of(changed.cbegin(), changed.cend(), [&e](const QString &p) { return p.startsWith(e.path); })) {
				// Editors that save by replacing the file, and OneDrive or Dropbox syncing it, leave the
				// manifest missing for a moment; wait for it instead of showing a load error.
				if (ExtensionManifest::manifestFile(e.path).isEmpty() && m_devRetries < 6) {
					++m_devRetries;
					m_devChanged << e.path;
					m_devReload.start();
					continue;
				}
				m_devRetries = 0;
				reloadExtension(e.manifest.id);
			}
		}
	});
	const auto changed = [this](const QString &path) {
		if (!Settings::boolValue("extensions.autoReload")) {
			return;
		}
		m_devChanged << QDir::cleanPath(path);
		m_devReload.start();
	};
	connect(&m_devWatcher, &QFileSystemWatcher::fileChanged, this, changed);
	connect(&m_devWatcher, &QFileSystemWatcher::directoryChanged, this, changed);

	m_host.setHandler([this](const QString &method, const QJsonObject &params, const ExtensionHost::Reply &reply) { handleRequest(method, params, reply); });
	connect(&m_host, &ExtensionHost::log, this, [this](const QString &level, const QString &extension, const QString &message) {
		m_hostLog << QStringLiteral("[%1] %2%3").arg(level, extension.isEmpty() ? QString() : extension + QStringLiteral(": "), message);
		while (m_hostLog.size() > 2000) {
			m_hostLog.removeFirst();
		}
		if (qEnvironmentVariableIsSet("RYTE_TEST_SCRIPT")) {
			std::fprintf(stderr, "[exthost] %s\n", qPrintable(m_hostLog.last()));
		}
		ExtensionLog::hostMessage(level, extension, message);
		emit log(level, extension, message);
	});
	connect(&m_host, &ExtensionHost::ready, this, [this] {
		// A (re)started host knows nothing: activate again what was active.
		QStringList wasActive;
		for (ExtensionInfo &e : m_extensions) {
			if (e.active && e.manifest.hasCode()) {
				wasActive << e.manifest.id;
				e.active = false;
			}
		}
		m_runtimeCommands.clear();
		m_providers.clear();
		m_treeViews.clear();
		m_log->hostRestarted();
		for (const QString &id : std::as_const(wasActive)) {
			activate(id);
		}
	});
	connect(&m_host, &ExtensionHost::stopped, this, [this](bool) {
		m_runtimeCommands.clear();
		m_providers.clear();
		emit commandsRegistered();
		emit extensionsChanged();
	});
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key == QLatin1String("extensions.developmentFolders") || key == QLatin1String("extensions.allowWorkspaceExtensions")) {
			reload();
			return;
		}
		if (key == QLatin1String("extensions.enabled")) {
			if (!Settings::boolValue("extensions.enabled")) {
				m_host.stop();
				for (ExtensionInfo &e : m_extensions) {
					e.active = false;
				}
				emit extensionsChanged();
			} else {
				startup();
			}
			return;
		}
		if (m_host.isReady()) {
			sendEvent(QStringLiteral("configuration"), QJsonObject { { "keys", QJsonArray { key } } });
		}
	});
}

QString ExtensionManager::extensionsDir()
{
	// Created when the first extension is installed, not before.
	return appData() + QStringLiteral("/extensions");
}

bool ExtensionManager::isAvailable() const
{
	return !ExtensionHost::executable().isEmpty();
}

const ExtensionInfo *ExtensionManager::find(const QString &id) const
{
	for (const ExtensionInfo &e : m_extensions) {
		if (e.manifest.id == id) {
			return &e;
		}
	}
	return nullptr;
}

ExtensionInfo *ExtensionManager::findMutable(const QString &id)
{
	for (ExtensionInfo &e : m_extensions) {
		if (e.manifest.id == id) {
			return &e;
		}
	}
	return nullptr;
}

void ExtensionManager::loadState()
{
	const QJsonObject o = readJsonFile(extensionsDir() + QStringLiteral("/extensions.json"));
	m_disabled.clear();
	for (const QJsonValue &v : o.value(QStringLiteral("disabled")).toArray()) {
		m_disabled << v.toString();
	}
	m_permissions.clear();
	const QJsonObject perms = o.value(QStringLiteral("permissions")).toObject();
	for (auto it = perms.constBegin(); it != perms.constEnd(); ++it) {
		QStringList list;
		for (const QJsonValue &v : it.value().toArray()) {
			list << v.toString();
		}
		m_permissions.insert(it.key(), list);
	}
}

void ExtensionManager::saveState()
{
	QJsonArray disabled;
	for (const QString &id : std::as_const(m_disabled)) {
		disabled.append(id);
	}
	QJsonObject perms;
	for (auto it = m_permissions.constBegin(); it != m_permissions.constEnd(); ++it) {
		perms.insert(it.key(), QJsonArray::fromStringList(it.value()));
	}
	writeJsonFile(extensionsDir() + QStringLiteral("/extensions.json"), QJsonObject { { "disabled", disabled }, { "permissions", perms } });
}

QStringList ExtensionManager::developmentFolders() const
{
	return Settings::listValue("extensions.developmentFolders");
}

void ExtensionManager::addDevelopmentFolder(const QString &folder)
{
	QStringList list = developmentFolders();
	const QString clean = QDir::cleanPath(folder);
	if (!list.contains(clean)) {
		list << clean;
		Settings::setValue(QStringLiteral("extensions.developmentFolders"), list); // reloads
	} else {
		reload();
	}
}

void ExtensionManager::removeDevelopmentFolder(const QString &folder)
{
	QStringList list = developmentFolders();
	list.removeAll(QDir::cleanPath(folder));
	Settings::setValue(QStringLiteral("extensions.developmentFolders"), list);
}

void ExtensionManager::loadOne(const QString &folder, ExtensionInfo::Location location, QList<ExtensionInfo> *out)
{
	ExtensionInfo e;
	e.path = QDir::cleanPath(folder);
	e.location = location;
	QString error;
	if (!ExtensionManifest::load(folder, I18n::effectiveLanguage(), &e.manifest, &error)) {
		if (location == ExtensionInfo::User && ExtensionManifest::manifestFile(folder).isEmpty()) {
			return; // not an extension folder (e.g. a half-finished install)
		}
		e.error = error;
		e.manifest.id = QFileInfo(folder).fileName().toLower();
		e.manifest.name = e.manifest.displayName = QFileInfo(folder).fileName();
		e.enabled = false;
		out->append(e);
		return;
	}
	// Development and workspace copies win over installed ones with the same id.
	for (qsizetype i = 0; i < out->size(); ++i) {
		if (out->at(i).manifest.id == e.manifest.id) {
			if (out->at(i).location == ExtensionInfo::User || location == ExtensionInfo::Development) {
				out->removeAt(i);
				break;
			}
			return;
		}
	}
	e.enabled = !m_disabled.contains(e.manifest.id);
	e.grantedPermissions = m_permissions.value(e.manifest.id);
	out->append(e);
}

void ExtensionManager::scanFolder(const QString &folder, ExtensionInfo::Location location, QList<ExtensionInfo> *out)
{
	const QDir dir(folder);
	// Newest version last so it replaces older ones.
	QStringList entries = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
	for (const QString &name : std::as_const(entries)) {
		if (name.startsWith(QLatin1Char('.'))) {
			continue;
		}
		loadOne(dir.filePath(name), location, out);
	}
}

void ExtensionManager::scan()
{
	loadState();
	// Keep activation state across rescans.
	QSet<QString> active;
	for (const ExtensionInfo &e : std::as_const(m_extensions)) {
		if (e.active) {
			active << e.manifest.id;
		}
	}
	QList<ExtensionInfo> list;
	scanFolder(extensionsDir(), ExtensionInfo::User, &list);
	if (Settings::boolValue("extensions.allowWorkspaceExtensions")) {
		for (const QString &folder : std::as_const(m_workspaceFolders)) {
			scanFolder(folder + QStringLiteral("/.ryte/extensions"), ExtensionInfo::Workspace, &list);
		}
	}
	for (const QString &folder : developmentFolders()) {
		if (QFileInfo(folder).isDir()) {
			loadOne(folder, ExtensionInfo::Development, &list);
		}
	}
	for (ExtensionInfo &e : list) {
		e.active = active.contains(e.manifest.id) && e.enabled;
	}
	std::sort(list.begin(), list.end(), [](const ExtensionInfo &a, const ExtensionInfo &b) {
		return a.manifest.displayName.localeAwareCompare(b.manifest.displayName) < 0;
	});
	m_extensions = list;
	watchDevelopmentFolders();
}

void ExtensionManager::watchDevelopmentFolders()
{
	if (!m_devWatcher.files().isEmpty()) {
		m_devWatcher.removePaths(m_devWatcher.files());
	}
	if (!m_devWatcher.directories().isEmpty()) {
		m_devWatcher.removePaths(m_devWatcher.directories());
	}
	QStringList paths;
	for (const ExtensionInfo &e : std::as_const(m_extensions)) {
		if (e.location != ExtensionInfo::Development) {
			continue;
		}
		// The folder and its sub folders (not node_modules), and every file in them.
		QDirIterator it(e.path, QDir::AllEntries | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
		paths << e.path;
		int count = 0;
		while (it.hasNext() && count < 2000) {
			const QString p = it.next();
			if (p.contains(QLatin1String("/node_modules")) || p.contains(QLatin1String("/.git"))) {
				continue;
			}
			paths << p;
			++count;
		}
	}
	if (!paths.isEmpty()) {
		m_devWatcher.addPaths(paths);
	}
}

void ExtensionManager::applyContributions()
{
	QList<ExtensionTheme> themes;
	QList<FileIconTheme::Contribution> iconThemes;
	QHash<QString, QString> icons;
	QList<QPair<QString, QString>> snippets;
	QList<ExtensionLanguage> languages;
	QList<ExtensionServer> servers;
	const QString syntaxRoot = extensionsDir() + QStringLiteral("/.syntax");
	const QString syntaxDir = syntaxRoot + QStringLiteral("/syntax");
	QStringList grammarFiles;

	for (const ExtensionInfo &e : std::as_const(m_extensions)) {
		const ExtensionManifest &m = e.manifest;
		if (!e.enabled || !e.error.isEmpty()) {
			Settings::setExtensionDefinitions(m.id, {});
			continue;
		}
		const QDir dir(e.path);

		// Settings
		QList<Settings::Definition> defs;
		for (const QJsonValue &v : m.configuration) {
			const QJsonObject section = v.toObject();
			const QString category = section.value(QStringLiteral("title")).toString(m.displayName);
			const QJsonObject props = section.value(QStringLiteral("properties")).toObject();
			for (auto it = props.constBegin(); it != props.constEnd(); ++it) {
				const QJsonObject p = it.value().toObject();
				Settings::Definition d;
				d.key = it.key();
				d.category = category;
				d.title = p.value(QStringLiteral("title")).toString();
				if (d.title.isEmpty()) {
					// "myExt.formatOnSave" -> "Format On Save"
					QString last = d.key.section(QLatin1Char('.'), -1);
					QString spaced;
					for (qsizetype i = 0; i < last.size(); ++i) {
						if (i > 0 && last.at(i).isUpper() && last.at(i - 1).isLower()) {
							spaced += QLatin1Char(' ');
						}
						spaced += i == 0 ? last.at(i).toUpper() : last.at(i);
					}
					d.title = spaced;
				}
				d.description = p.value(QStringLiteral("markdownDescription")).toString(p.value(QStringLiteral("description")).toString());
				const QJsonValue typeValue = p.value(QStringLiteral("type"));
				const QString type = typeValue.isArray() ? typeValue.toArray().first().toString() : typeValue.toString();
				const QJsonValue def = p.value(QStringLiteral("default"));
				if (p.contains(QStringLiteral("enum"))) {
					d.type = QStringLiteral("enum");
					const QJsonArray labels = p.value(QStringLiteral("enumItemLabels")).toArray();
					const QJsonArray descriptions = p.value(QStringLiteral("enumDescriptions")).toArray();
					const QJsonArray values = p.value(QStringLiteral("enum")).toArray();
					for (int i = 0; i < values.size(); ++i) {
						const QString value = values.at(i).isString() ? values.at(i).toString() : QString::fromUtf8(QJsonDocument(QJsonArray { values.at(i) }).toJson(QJsonDocument::Compact)).mid(1).chopped(1);
						d.options << Settings::Option { value, labels.at(i).toString(value) };
						d.optionDescriptions << descriptions.at(i).toString();
					}
					d.defaultValue = def.isString() ? def.toString() : def.toVariant().toString();
				} else if (type == QLatin1String("boolean")) {
					d.type = QStringLiteral("bool");
					d.defaultValue = def.toBool();
				} else if (type == QLatin1String("integer")) {
					d.type = QStringLiteral("int");
					d.defaultValue = def.toInt();
				} else if (type == QLatin1String("number")) {
					d.type = QStringLiteral("double");
					d.defaultValue = def.toDouble();
				} else if (type == QLatin1String("string")) {
					d.type = p.value(QStringLiteral("format")).toString() == QLatin1String("color") ? QStringLiteral("color") : QStringLiteral("string");
					d.defaultValue = def.toString();
					d.secret = p.value(QStringLiteral("secret")).toBool();
				} else if (type == QLatin1String("array") && p.value(QStringLiteral("items")).toObject().value(QStringLiteral("type")).toString() == QLatin1String("string")) {
					d.type = QStringLiteral("list");
					QStringList list;
					for (const QJsonValue &item : def.toArray()) {
						list << item.toString();
					}
					d.defaultValue = list;
				} else {
					d.type = QStringLiteral("json");
					d.defaultValue = def.isUndefined() ? QVariant() : def.toVariant();
				}
				d.minimum = p.value(QStringLiteral("minimum")).toDouble();
				d.maximum = p.value(QStringLiteral("maximum")).toDouble();
				defs << d;
			}
		}
		Settings::setExtensionDefinitions(m.id, defs);

		for (const QJsonValue &v : m.themes) {
			const QJsonObject t = v.toObject();
			const QString label = t.value(QStringLiteral("label")).toString();
			QString themeId = t.value(QStringLiteral("id")).toString();
			if (themeId.isEmpty()) {
				themeId = m.id + QLatin1Char('/') + label.toLower().replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral("-"));
			}
			themes << ExtensionTheme { themeId, label, QDir::cleanPath(dir.filePath(t.value(QStringLiteral("path")).toString())),
				t.value(QStringLiteral("uiTheme")).toString(), m.publisher };
		}
		for (auto it = m.icons.constBegin(); it != m.icons.constEnd(); ++it) {
			icons.insert(it.key(), it.value().toString());
		}
		for (const QJsonValue &v : m.iconThemes) {
			const QJsonObject t = v.toObject();
			iconThemes << FileIconTheme::Contribution { t.value(QStringLiteral("id")).toString(), t.value(QStringLiteral("label")).toString(),
				QDir::cleanPath(dir.filePath(t.value(QStringLiteral("path")).toString())), m.id };
		}
		for (const QJsonValue &v : m.snippets) {
			const QJsonObject s = v.toObject();
			snippets << qMakePair(s.value(QStringLiteral("language")).toString(QStringLiteral("*")), QDir::cleanPath(dir.filePath(s.value(QStringLiteral("path")).toString())));
		}
		QHash<QString, QString> grammarByLanguage;
		QHash<QString, QString> textMateByLanguage;
		for (const QJsonValue &v : m.grammars) {
			const QJsonObject g = v.toObject();
			const QString path = QDir::cleanPath(dir.filePath(g.value(QStringLiteral("path")).toString()));
			if (!QFileInfo::exists(path)) {
				continue;
			}
			if (!path.endsWith(QLatin1String(".xml"), Qt::CaseInsensitive)) {
				// A TextMate grammar (VS Code's format). Ones without a language are embedded in
				// others through "include", so they are loaded too.
				QString error;
				const QString scope = TextMate::Registry::instance().addFile(path, &error);
				if (scope.isEmpty()) {
					emit log(QStringLiteral("warning"), m.id, tr("Grammar %1 could not be read: %2").arg(QFileInfo(path).fileName(), error));
				} else if (const QString language = g.value(QStringLiteral("language")).toString(); !language.isEmpty()) {
					textMateByLanguage.insert(language, scope);
				}
				continue;
			}
			// The definition name is the name="" attribute of <language>.
			QFile f(path);
			QString definitionName;
			if (f.open(QIODevice::ReadOnly)) {
				static const QRegularExpression nameRe(QStringLiteral("<language[^>]*\\sname=\"([^\"]+)\""));
				definitionName = nameRe.match(QString::fromUtf8(f.read(8192))).captured(1);
			}
			const QString target = syntaxDir + QLatin1Char('/') + m.id + QLatin1Char('-') + QFileInfo(path).fileName();
			QDir().mkpath(syntaxDir);
			QFile::remove(target);
			QFile::copy(path, target);
			grammarFiles << target;
			grammarByLanguage.insert(g.value(QStringLiteral("language")).toString(), definitionName);
		}
		for (const QJsonValue &v : m.languages) {
			const QJsonObject l = v.toObject();
			ExtensionLanguage lang;
			lang.id = l.value(QStringLiteral("id")).toString();
			const QJsonArray aliases = l.value(QStringLiteral("aliases")).toArray();
			lang.name = aliases.isEmpty() ? QString() : aliases.first().toString();
			for (const QJsonValue &x : l.value(QStringLiteral("extensions")).toArray()) {
				QString ext = x.toString();
				if (ext.startsWith(QLatin1Char('.'))) {
					ext = ext.mid(1);
				}
				lang.extensions << ext;
			}
			for (const QJsonValue &x : l.value(QStringLiteral("filenames")).toArray()) {
				lang.filenames << x.toString();
			}
			if (const QString cfgPath = l.value(QStringLiteral("configuration")).toString(); !cfgPath.isEmpty()) {
				const QJsonObject cfg = readJsonFile(dir.filePath(cfgPath));
				const QJsonObject comments = cfg.value(QStringLiteral("comments")).toObject();
				if (comments.contains(QStringLiteral("lineComment"))) {
					const QJsonValue lc = comments.value(QStringLiteral("lineComment"));
					lang.lineComments << (lc.isObject() ? lc.toObject().value(QStringLiteral("comment")).toString() : lc.toString());
				}
				const QJsonArray block = comments.value(QStringLiteral("blockComment")).toArray();
				if (block.size() == 2) {
					lang.blockCommentStart = block.at(0).toString();
					lang.blockCommentEnd = block.at(1).toString();
				}
				for (const QJsonValue &pair : cfg.value(QStringLiteral("autoClosingPairs")).toArray()) {
					QString open;
					QString close;
					if (pair.isArray()) {
						open = pair.toArray().at(0).toString();
						close = pair.toArray().at(1).toString();
					} else {
						open = pair.toObject().value(QStringLiteral("open")).toString();
						close = pair.toObject().value(QStringLiteral("close")).toString();
					}
					if (open.size() == 1 && close.size() == 1) {
						lang.autoClosePairs << open + close;
					}
				}
			}
			lang.definitionName = grammarByLanguage.value(lang.id);
			lang.textMateScope = textMateByLanguage.value(lang.id);
			languages << lang;
		}
		for (const ExtensionLanguageServer &s : m.languageServers) {
			QString program = s.command;
			if (program.contains(QLatin1Char('/')) || program.startsWith(QLatin1Char('.'))) {
				program = QDir::cleanPath(dir.filePath(program));
			}
			QStringList args;
			for (QString a : s.args) {
				args << a.replace(QStringLiteral("${extensionPath}"), e.path);
			}
			servers << ExtensionServer { s.id, m.displayName, s.languages, program, args };
		}
	}

	// Grammars: known at startup; new ones are picked up after a restart.
	if (!m_started) {
		for (const QString &f : QDir(syntaxDir).entryList({ QStringLiteral("*.xml") }, QDir::Files)) {
			if (!grammarFiles.contains(syntaxDir + QLatin1Char('/') + f)) {
				QFile::remove(syntaxDir + QLatin1Char('/') + f);
			}
		}
		if (!grammarFiles.isEmpty()) {
			Languages::addSyntaxFolder(syntaxRoot);
		}
		m_grammarFiles = grammarFiles;
	} else {
		QStringList added = grammarFiles;
		for (const QString &f : std::as_const(m_grammarFiles)) {
			added.removeAll(f);
		}
		if (!added.isEmpty()) {
			emit restartRequired(tr("New syntax highlighting definitions are used after restarting RYTE."));
		}
	}

	Languages::setExtensionLanguages(languages);
	Snippets::setExtensionSnippets(snippets);
	ThemeManager::instance().setExtensionThemes(themes);
	ThemeManager::instance().setExtensionIcons(icons);
	FileIconTheme::setContributions(iconThemes);
	LanguageServers::setExtensionServers(servers);
	emit contributionsChanged();
	emit extensionsChanged();
}

void ExtensionManager::initialize()
{
	scan();
	applyContributions();
}

void ExtensionManager::startup()
{
	m_started = true;
	if (!Settings::boolValue("extensions.enabled")) {
		return;
	}
	activateByEvent(QStringLiteral("*"));
	activateByEvent(QStringLiteral("onStartupFinished"));
	checkWorkspaceContains();
}

void ExtensionManager::shutdown()
{
	m_host.stop();
}

void ExtensionManager::setWorkspaceFolders(const QStringList &folders)
{
	const bool changed = folders != m_workspaceFolders;
	m_workspaceFolders = folders;
	if (changed && Settings::boolValue("extensions.allowWorkspaceExtensions")) {
		reload();
		return;
	}
	if (m_host.isReady()) {
		sendEvent(QStringLiteral("folders"), {});
	}
	checkWorkspaceContains();
}

void ExtensionManager::checkWorkspaceContains()
{
	if (!m_started || !Settings::boolValue("extensions.enabled")) {
		return;
	}
	const QStringList folders = m_workspaceFolders;
	// workspaceContains:<glob>
	for (const ExtensionInfo &e : std::as_const(m_extensions)) {
		if (!e.enabled || e.active || !e.manifest.hasCode()) {
			continue;
		}
		for (const QString &event : e.manifest.activationEvents) {
			if (!event.startsWith(QLatin1String("workspaceContains:"))) {
				continue;
			}
			const QString glob = event.mid(int(qstrlen("workspaceContains:")));
			const QRegularExpression re = globToRegex(glob);
			bool found = false;
			for (const QString &folder : folders) {
				if (!glob.contains(QLatin1Char('*')) && QFileInfo::exists(folder + QLatin1Char('/') + glob)) {
					found = true;
					break;
				}
				QDirIterator it(folder, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
				int n = 0;
				while (it.hasNext() && n++ < 5000) {
					const QString p = it.next();
					if (p.contains(QLatin1String("/node_modules/")) || p.contains(QLatin1String("/.git/"))) {
						continue;
					}
					if (re.match(QDir(folder).relativeFilePath(p)).hasMatch()) {
						found = true;
						break;
					}
				}
			}
			if (found) {
				activate(e.manifest.id);
				break;
			}
		}
	}
}

// ---------------------------------------------------------------- management

bool ExtensionManager::setEnabled(const QString &id, bool enabled)
{
	ExtensionInfo *e = findMutable(id);
	if (!e) {
		return false;
	}
	if (enabled) {
		m_disabled.remove(id);
	} else {
		m_disabled.insert(id);
	}
	saveState();
	e->enabled = enabled;
	const bool hadCode = e->manifest.hasCode() && e->active;
	if (!enabled && hadCode) {
		deactivate(id, [] {});
	}
	applyContributions();
	if (enabled && m_started && Settings::boolValue("extensions.enabled")) {
		const QStringList &events = e->manifest.activationEvents;
		if (events.contains(QStringLiteral("*")) || events.contains(QStringLiteral("onStartupFinished"))) {
			activate(id);
		}
	}
	return true;
}

bool ExtensionManager::uninstall(const QString &id, QString *errorMessage)
{
	const ExtensionInfo *e = find(id);
	if (!e) {
		return false;
	}
	if (e->location != ExtensionInfo::User) {
		if (errorMessage) {
			*errorMessage = tr("Only installed extensions can be uninstalled. Remove development and workspace extensions from their folder or the extension settings.");
		}
		return false;
	}
	const QString path = e->path;
	if (e->active) {
		deactivate(id, [] {});
	}
	Settings::setExtensionDefinitions(id, {});
	if (!QDir(path).removeRecursively()) {
		if (errorMessage) {
			*errorMessage = tr("Could not delete %1.").arg(QDir::toNativeSeparators(path));
		}
		return false;
	}
	QDir(storageDir(id)).removeRecursively();
	m_disabled.remove(id);
	m_permissions.remove(id);
	saveState();
	scan();
	applyContributions();
	return true;
}

bool ExtensionManager::install(const QString &source, QString *installedId, QString *errorMessage)
{
	QTemporaryDir temp;
	QString folder = source;
	if (QFileInfo(source).isFile()) {
		// .rytex and .vsix are zip files; Windows 10+ and macOS ship bsdtar, which reads zip.
		const QString error = runTar({ QStringLiteral("-xf"), QDir::toNativeSeparators(source), QStringLiteral("-C"), QDir::toNativeSeparators(temp.path()) });
		if (!error.isEmpty()) {
			if (errorMessage) {
				*errorMessage = tr("Could not unpack %1: %2").arg(QFileInfo(source).fileName(), error);
			}
			return false;
		}
		folder = temp.path();
		// .vsix keeps the extension in extension/; other archives may have one top folder.
		if (QFileInfo::exists(folder + QStringLiteral("/extension/package.json"))) {
			folder += QStringLiteral("/extension");
		} else if (ExtensionManifest::manifestFile(folder).isEmpty()) {
			const QStringList dirs = QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
			if (dirs.size() == 1) {
				folder += QLatin1Char('/') + dirs.first();
			}
		}
	}
	ExtensionManifest manifest;
	QString error;
	if (!ExtensionManifest::load(folder, I18n::effectiveLanguage(), &manifest, &error)) {
		if (errorMessage) {
			*errorMessage = error;
		}
		return false;
	}
	// Replace older versions of the same extension.
	if (const ExtensionInfo *old = find(manifest.id); old && old->location == ExtensionInfo::User) {
		if (old->active) {
			deactivate(manifest.id, [] {});
		}
		QDir(old->path).removeRecursively();
	}
	const QString target = extensionsDir() + QLatin1Char('/') + manifest.id + QLatin1Char('-') + manifest.version;
	QDir(target).removeRecursively();
	if (!copyRecursively(folder, target, { QStringLiteral(".git") })) {
		if (errorMessage) {
			*errorMessage = tr("Could not copy the extension to %1.").arg(QDir::toNativeSeparators(target));
		}
		QDir(target).removeRecursively();
		return false;
	}
	if (installedId) {
		*installedId = manifest.id;
	}
	m_disabled.remove(manifest.id);
	saveState();
	scan();
	applyContributions();
	if (m_started && manifest.hasCode() && Settings::boolValue("extensions.enabled")
		&& (manifest.activationEvents.contains(QStringLiteral("*")) || manifest.activationEvents.contains(QStringLiteral("onStartupFinished")))) {
		activate(manifest.id);
	}
	return true;
}

void ExtensionManager::installFromUrl(const QUrl &url, std::function<void(bool, const QString &)> done)
{
	QNetworkRequest request(url);
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("RYTE/%1").arg(QStringLiteral(RYTE_VERSION)));
	QNetworkReply *reply = m_network.get(request);
	connect(reply, &QNetworkReply::finished, this, [this, reply, url, done] {
		reply->deleteLater();
		if (reply->error() != QNetworkReply::NoError) {
			done(false, reply->errorString());
			return;
		}
		QString name = url.fileName();
		if (!name.endsWith(QLatin1String(".vsix"), Qt::CaseInsensitive) && !name.endsWith(QLatin1String(".rytex"), Qt::CaseInsensitive)
			&& !name.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive)) {
			name = QStringLiteral("extension.zip");
		}
		QTemporaryDir temp;
		const QString file = temp.path() + QLatin1Char('/') + name;
		QFile f(file);
		if (!f.open(QIODevice::WriteOnly)) {
			done(false, f.errorString());
			return;
		}
		f.write(reply->readAll());
		f.close();
		QString id;
		QString error;
		const bool ok = install(file, &id, &error);
		done(ok, ok ? id : error);
	});
}

bool ExtensionManager::package(const QString &folder, const QString &outputFile, QString *errorMessage)
{
	ExtensionManifest manifest;
	QString error;
	if (!ExtensionManifest::load(folder, QStringLiteral("en"), &manifest, &error)) {
		if (errorMessage) {
			*errorMessage = error;
		}
		return false;
	}
	if (!manifest.main.isEmpty() && !QFileInfo::exists(QDir(folder).filePath(manifest.main))
		&& !QFileInfo::exists(QDir(folder).filePath(manifest.main + QStringLiteral(".js")))) {
		if (errorMessage) {
			*errorMessage = tr("The entry script %1 does not exist.").arg(manifest.main);
		}
		return false;
	}
	QFile::remove(outputFile);
	// Everything except version control, editor folders and earlier packages.
	QStringList args { QStringLiteral("--format"), QStringLiteral("zip"), QStringLiteral("-c"), QStringLiteral("-f"), QDir::toNativeSeparators(outputFile) };
	for (const char *skip : { ".git", ".vscode", ".ryte", "*.rytex", "*.vsix", ".DS_Store" }) {
		args << QStringLiteral("--exclude") << QString::fromLatin1(skip);
	}
	args << QStringLiteral(".");
	error = runTar(args, folder);
	if (!error.isEmpty()) {
		if (errorMessage) {
			*errorMessage = error;
		}
		QFile::remove(outputFile);
		return false;
	}
	return true;
}

void ExtensionManager::reload()
{
	const bool wasRunning = m_host.isRunning();
	m_host.stop();
	for (ExtensionInfo &e : m_extensions) {
		e.active = false;
	}
	m_runtimeCommands.clear();
	m_providers.clear();
	m_treeViews.clear();
	m_firedEvents.clear();
	scan();
	applyContributions();
	emit commandsRegistered();
	if (m_started && (wasRunning || Settings::boolValue("extensions.enabled"))) {
		startup();
	}
}

void ExtensionManager::reloadExtension(const QString &id)
{
	const ExtensionInfo *e = find(id);
	if (!e) {
		return;
	}
	const bool wasActive = e->active;
	const auto rescan = [this, id, wasActive] {
		scan();
		applyContributions();
		emit log(QStringLiteral("info"), id, tr("Reloaded."));
		if (wasActive) {
			activate(id);
		}
	};
	if (wasActive && e->manifest.hasCode()) {
		deactivate(id, rescan);
	} else {
		rescan();
	}
}

// ---------------------------------------------------------------- activation

QString ExtensionManager::storageDir(const QString &id) const
{
	return extensionsDir() + QStringLiteral("/.storage/") + id;
}

QString ExtensionManager::workspaceStorageDir(const QString &id) const
{
	if (m_workspaceFolders.isEmpty()) {
		return QString();
	}
	const QByteArray key = QCryptographicHash::hash(m_workspaceFolders.join(QLatin1Char('|')).toUtf8(), QCryptographicHash::Sha1).toHex().left(16);
	return extensionsDir() + QStringLiteral("/.workspaceStorage/") + QString::fromLatin1(key) + QLatin1Char('/') + id;
}

QJsonObject ExtensionManager::l10nBundle(const ExtensionInfo &e) const
{
	if (e.manifest.l10nFolder.isEmpty()) {
		return {};
	}
	const QString lang = I18n::effectiveLanguage().toLower().replace(QLatin1Char('_'), QLatin1Char('-'));
	QJsonObject bundle;
	for (const QString &candidate : { lang.section(QLatin1Char('-'), 0, 0), lang }) {
		const QJsonObject o = readJsonFile(e.manifest.l10nFolder + QStringLiteral("/bundle.l10n.%1.json").arg(candidate));
		for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
			bundle.insert(it.key(), it.value());
		}
	}
	return bundle;
}

QJsonObject ExtensionManager::activationInfo(const ExtensionInfo &e) const
{
	const QString global = storageDir(e.manifest.id);
	QDir().mkpath(global);
	const QString workspace = workspaceStorageDir(e.manifest.id);
	return QJsonObject {
		{ "id", e.manifest.id },
		{ "path", QDir::toNativeSeparators(e.path) },
		{ "main", e.manifest.main },
		{ "manifest", e.manifest.raw },
		{ "development", e.location == ExtensionInfo::Development },
		{ "globalStoragePath", QDir::toNativeSeparators(global) },
		{ "storagePath", workspace.isEmpty() ? QJsonValue() : QJsonValue(QDir::toNativeSeparators(workspace)) },
		{ "bundle", l10nBundle(e) },
	};
}

void ExtensionManager::activate(const QString &id, std::function<void(bool)> done)
{
	ExtensionInfo *e = findMutable(id);
	if (!e || !e->enabled || !e->error.isEmpty()) {
		if (done) {
			done(false);
		}
		return;
	}
	if (e->active) {
		if (done) {
			done(true);
		}
		return;
	}
	if (!e->manifest.hasCode()) {
		e->active = true;
		emit extensionsChanged();
		if (done) {
			done(true);
		}
		return;
	}
	if (!Settings::boolValue("extensions.enabled") || !isAvailable()) {
		if (done) {
			done(false);
		}
		return;
	}
	auto &waiting = m_activating[id];
	const bool first = waiting.isEmpty();
	waiting << (done ? done : [](bool) {});
	if (!first) {
		return;
	}
	// Dependencies first.
	const QStringList deps = e->manifest.extensionDependencies;
	auto remaining = std::make_shared<int>(int(deps.size()) + 1);
	const QJsonObject info = activationInfo(*e);
	const auto go = [this, id, info, remaining] {
		if (--*remaining > 0) {
			return;
		}
		m_host.request(QStringLiteral("activate"), QJsonObject { { "extension", info } }, [this, id](const QJsonValue &, const QString &error) {
			ExtensionInfo *e = findMutable(id);
			const bool ok = error.isEmpty();
			if (e) {
				e->active = ok;
				e->activationError = error;
			}
			if (!ok) {
				emit log(QStringLiteral("error"), id, tr("Activation failed: %1").arg(error));
			}
			const auto callbacks = m_activating.take(id);
			for (const auto &cb : callbacks) {
				cb(ok);
			}
			emit extensionsChanged();
		});
	};
	for (const QString &dep : deps) {
		activate(dep.toLower(), [go](bool) { go(); });
	}
	go();
}

void ExtensionManager::deactivate(const QString &id, std::function<void()> done)
{
	ExtensionInfo *e = findMutable(id);
	if (e) {
		e->active = false;
	}
	for (auto it = m_runtimeCommands.begin(); it != m_runtimeCommands.end();) {
		it = it.value() == id ? m_runtimeCommands.erase(it) : std::next(it);
	}
	for (auto it = m_providers.begin(); it != m_providers.end();) {
		it = it->extension == id ? m_providers.erase(it) : std::next(it);
	}
	for (auto it = m_treeViews.begin(); it != m_treeViews.end();) {
		it = it.value() == id ? m_treeViews.erase(it) : std::next(it);
	}
	for (const QString &owner : { QStringLiteral("ext:") + id }) {
		Diagnostics::instance().clearOwner(owner);
	}
	m_log->extensionStopped(id);
	emit commandsRegistered();
	emit extensionsChanged();
	if (!m_host.isReady()) {
		done();
		return;
	}
	m_host.request(QStringLiteral("deactivate"), QJsonObject { { "id", id } }, [done](const QJsonValue &, const QString &) { done(); });
}

void ExtensionManager::activateByEvent(const QString &event)
{
	if (!m_started || !Settings::boolValue("extensions.enabled")) {
		return;
	}
	for (const ExtensionInfo &e : std::as_const(m_extensions)) {
		if (!e.enabled || e.active || !e.error.isEmpty()) {
			continue;
		}
		const QStringList &events = e.manifest.activationEvents;
		// Declarative extensions have nothing to run: they are "active" once loaded.
		if (events.contains(event) || (event == QLatin1String("*") && !e.manifest.hasCode())) {
			activate(e.manifest.id);
		}
	}
}

void ExtensionManager::languageOpened(const QString &languageId)
{
	activateByEvent(QStringLiteral("onLanguage:") + languageId);
	activateByEvent(QStringLiteral("onLanguage"));
}

void ExtensionManager::viewOpened(const QString &viewId)
{
	activateByEvent(QStringLiteral("onView:") + viewId);
}

// ---------------------------------------------------------------- commands and providers

QString ExtensionManager::commandOwner(const QString &command) const
{
	if (m_runtimeCommands.contains(command)) {
		return m_runtimeCommands.value(command);
	}
	for (const ExtensionInfo &e : m_extensions) {
		if (!e.enabled) {
			continue;
		}
		for (const ExtensionCommand &c : e.manifest.commands) {
			if (c.command == command) {
				return e.manifest.id;
			}
		}
	}
	return QString();
}

bool ExtensionManager::ownsCommand(const QString &command) const
{
	return !commandOwner(command).isEmpty();
}

void ExtensionManager::executeCommand(const QString &command, const QJsonArray &args, ExtensionHost::Reply done)
{
	const QString owner = commandOwner(command);
	if (owner.isEmpty()) {
		if (done) {
			done(QJsonValue(), tr("Command %1 not found").arg(command));
		}
		return;
	}
	activateByEvent(QStringLiteral("onCommand:") + command);
	activate(owner, [this, command, args, done](bool ok) {
		if (!ok) {
			if (done) {
				done(QJsonValue(), tr("The extension could not be activated."));
			}
			return;
		}
		m_host.request(QStringLiteral("executeCommand"), QJsonObject { { "command", command }, { "args", args } },
			[this, command, done](const QJsonValue &result, const QString &error) {
				if (!error.isEmpty()) {
					emit log(QStringLiteral("error"), commandOwner(command), tr("Command %1 failed: %2").arg(command, error));
				}
				if (done) {
					done(result, error);
				}
			});
	});
}

QList<ExtensionProvider> ExtensionManager::providers(const QString &kind, const QString &languageId) const
{
	QList<ExtensionProvider> out;
	for (const ExtensionProvider &p : m_providers) {
		if (p.kind == kind && (p.selector.contains(languageId) || p.selector.contains(QStringLiteral("*")))) {
			out << p;
		}
	}
	return out;
}

QStringList ExtensionManager::completionTriggerCharacters(const QString &languageId) const
{
	QStringList out;
	for (const ExtensionProvider &p : providers(QStringLiteral("completion"), languageId)) {
		for (const QString &c : p.triggerCharacters) {
			if (!out.contains(c)) {
				out << c;
			}
		}
	}
	return out;
}

void ExtensionManager::provide(const ExtensionProvider &provider, const QJsonObject &params, ExtensionHost::Reply done)
{
	QJsonObject p = params;
	p.insert(QStringLiteral("id"), provider.id);
	m_host.request(QStringLiteral("provide"), p, std::move(done));
}

void ExtensionManager::treeChildren(const QString &viewId, const QString &handle, ExtensionHost::Reply done)
{
	if (!m_treeViews.contains(viewId)) {
		// The extension may register its view while activating (onView).
		viewOpened(viewId);
		const QString owner = [&] {
			for (const ExtensionInfo &e : std::as_const(m_extensions)) {
				for (const ExtensionView &v : e.manifest.views) {
					if (v.id == viewId) {
						return e.manifest.id;
					}
				}
			}
			return QString();
		}();
		if (owner.isEmpty()) {
			done(QJsonArray(), QString());
			return;
		}
		activate(owner, [this, viewId, handle, done](bool ok) {
			if (!ok || !m_treeViews.contains(viewId)) {
				done(QJsonArray(), QString());
				return;
			}
			m_host.request(QStringLiteral("tree/getChildren"), QJsonObject { { "viewId", viewId }, { "handle", handle } }, done);
		});
		return;
	}
	m_host.request(QStringLiteral("tree/getChildren"), QJsonObject { { "viewId", viewId }, { "handle", handle } }, std::move(done));
}

void ExtensionManager::treeExecute(const QString &viewId, const QString &handle, const QString &command, const QJsonArray &args)
{
	if (!ownsCommand(command) && m_uiHandler) {
		m_uiHandler(QStringLiteral("ryte/command/execute"), QJsonObject { { "command", command }, { "args", args } }, [](const QJsonValue &, const QString &) {});
		return;
	}
	m_host.request(QStringLiteral("tree/execute"), QJsonObject { { "viewId", viewId }, { "handle", handle }, { "command", command }, { "args", args } });
}

void ExtensionManager::webviewMessage(const QString &panelId, const QJsonValue &message)
{
	m_host.request(QStringLiteral("webview/message"), QJsonObject { { "panelId", panelId }, { "message", message } });
}

void ExtensionManager::webviewDisposed(const QString &panelId)
{
	m_webviews.remove(panelId);
	m_host.request(QStringLiteral("webview/disposed"), QJsonObject { { "panelId", panelId } });
}

void ExtensionManager::sendEvent(const QString &name, const QJsonObject &data)
{
	if (m_host.isReady()) {
		m_host.request(QStringLiteral("event"), QJsonObject { { "name", name }, { "data", data } });
	}
}

bool ExtensionManager::when(const QString &clause) const
{
	return WhenClause::evaluate(clause, [this](const QString &key) -> QVariant {
		if (key.startsWith(QLatin1String("config."))) {
			return Settings::rawValue(key.mid(7)).toVariant();
		}
		if (key == QLatin1String("isWindows")) {
			return QSysInfo::productType() == QLatin1String("windows");
		}
		if (key == QLatin1String("isMac")) {
			return QSysInfo::productType() == QLatin1String("macos") || QSysInfo::productType() == QLatin1String("osx");
		}
		if (key == QLatin1String("isLinux")) {
			return QSysInfo::kernelType() == QLatin1String("linux");
		}
		if (key == QLatin1String("workspaceFolderCount")) {
			return m_workspaceFolders.size();
		}
		if (key == QLatin1String("workbenchState")) {
			return m_workspaceFolders.isEmpty() ? QStringLiteral("empty") : m_workspaceFolders.size() > 1 ? QStringLiteral("workspace") : QStringLiteral("folder");
		}
		if (key == QLatin1String("extensionStatus")) {
			return QStringLiteral("installed");
		}
		return m_contextProvider ? m_contextProvider(key) : QVariant();
	});
}

// ---------------------------------------------------------------- templates

QList<ExtensionManager::Template> ExtensionManager::templates()
{
	QList<Template> out;
	const QDir root(QStringLiteral(":/extension-templates"));
	for (const QString &id : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
		const QJsonObject o = readJsonFile(root.filePath(id + QStringLiteral("/template.json")));
		const QString lang = I18n::effectiveLanguage();
		const QJsonObject names = o.value(QStringLiteral("name")).toObject();
		const QJsonObject descriptions = o.value(QStringLiteral("description")).toObject();
		const auto pick = [&lang](const QJsonObject &texts) {
			if (texts.contains(lang)) {
				return texts.value(lang).toString();
			}
			if (texts.contains(lang.section(QLatin1Char('_'), 0, 0))) {
				return texts.value(lang.section(QLatin1Char('_'), 0, 0)).toString();
			}
			return texts.value(QStringLiteral("en")).toString();
		};
		out << Template { id, pick(names), pick(descriptions) };
	}
	std::sort(out.begin(), out.end(), [](const Template &a, const Template &b) {
		return a.id == QLatin1String("command") || (b.id != QLatin1String("command") && a.name.localeAwareCompare(b.name) < 0);
	});
	return out;
}

QString ExtensionManager::createFromTemplate(const QString &templateId, const QString &parentFolder, const QString &name, const QString &displayName,
	const QString &publisher, QString *errorMessage)
{
	const QString source = QStringLiteral(":/extension-templates/") + templateId;
	const QString target = QDir(parentFolder).filePath(name);
	if (QFileInfo::exists(target) && !QDir(target).isEmpty()) {
		if (errorMessage) {
			*errorMessage = QCoreApplication::translate("Extensions", "%1 already exists and is not empty.").arg(QDir::toNativeSeparators(target));
		}
		return QString();
	}
	const QHash<QString, QString> vars {
		{ QStringLiteral("${name}"), name },
		{ QStringLiteral("${displayName}"), displayName },
		{ QStringLiteral("${publisher}"), publisher },
		{ QStringLiteral("${id}"), (publisher + QLatin1Char('.') + name).toLower() },
		{ QStringLiteral("${year}"), QString::number(QDate::currentDate().year()) },
		{ QStringLiteral("${ryteVersion}"), QStringLiteral(RYTE_VERSION) },
	};
	const auto fill = [&vars](QString text) {
		for (auto it = vars.constBegin(); it != vars.constEnd(); ++it) {
			text.replace(it.key(), it.value());
		}
		return text;
	};
	// Templates without code ("code": false) skip the API types and jsconfig.json.
	const bool code = readJsonFile(source + QStringLiteral("/template.json")).value(QStringLiteral("code")).toBool(true);
	// Shared files (types, jsconfig) first; the template's own files may replace them.
	for (const QString &from : { QStringLiteral(":/extension-templates/_common"), source }) {
		QDirIterator it(from, QDir::Files, QDirIterator::Subdirectories);
		while (it.hasNext()) {
			const QString path = it.next();
			QString rel = QDir(from).relativeFilePath(path);
			if (rel == QLatin1String("template.json")) {
				continue;
			}
			if (!code && from.endsWith(QLatin1String("_common")) && (rel.startsWith(QLatin1String("types/")) || rel == QLatin1String("jsconfig.json"))) {
				continue;
			}
			// File names: __name__ is the extension's name, _dot_ a leading dot (.gitignore).
			rel = rel.replace(QStringLiteral("__name__"), name).replace(QStringLiteral("_dot_"), QStringLiteral("."));
			const QString dest = target + QLatin1Char('/') + rel;
			QDir().mkpath(QFileInfo(dest).absolutePath());
			QFile in(path);
			QFile out(dest);
			if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
				if (errorMessage) {
					*errorMessage = out.errorString();
				}
				return QString();
			}
			const QByteArray data = in.readAll();
			const bool binary = data.contains('\0');
			out.write(binary ? data : fill(QString::fromUtf8(data)).toUtf8());
		}
	}
	if (!QFileInfo::exists(target)) {
		if (errorMessage) {
			*errorMessage = QCoreApplication::translate("Extensions", "Unknown template %1.").arg(templateId);
		}
		return QString();
	}
	return target;
}

// ---------------------------------------------------------------- requests from the host

bool ExtensionManager::requirePermission(const QString &extensionId, const QString &permission, const QString &detail)
{
	ExtensionInfo *e = findMutable(extensionId);
	if (!e) {
		return false;
	}
	// The user's choice in Settings: no prompts, no limits.
	if (e->grantedPermissions.contains(permission) || Settings::boolValue("extensions.fullAccess")) {
		return true;
	}
	// Development extensions are the user's own code.
	if (e->location == ExtensionInfo::Development) {
		return true;
	}
	if (!Settings::boolValue("extensions.confirmPermissions") && e->manifest.permissions.contains(permission)) {
		return true;
	}
	if (!m_permissionPrompt || !m_permissionPrompt(*e, permission, detail)) {
		return false;
	}
	e->grantedPermissions << permission;
	m_permissions[extensionId] = e->grantedPermissions;
	saveState();
	return true;
}

bool ExtensionManager::pathAllowed(const QString &extensionId, const QString &path, bool write)
{
	if (Settings::boolValue("extensions.fullAccess")) {
		return true;
	}
	const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
	QStringList roots = m_workspaceFolders;
	roots << storageDir(extensionId) << QDir::tempPath();
	if (!workspaceStorageDir(extensionId).isEmpty()) {
		roots << workspaceStorageDir(extensionId);
	}
	if (const ExtensionInfo *e = find(extensionId); e && (!write || e->location == ExtensionInfo::Development)) {
		roots << e->path;
	}
	for (const QString &root : std::as_const(roots)) {
		const QString r = QDir::cleanPath(root);
		if (clean.compare(r, Qt::CaseInsensitive) == 0 || clean.startsWith(r + QLatin1Char('/'), Qt::CaseInsensitive)) {
			return true;
		}
	}
	return requirePermission(extensionId, QStringLiteral("filesystem"), QDir::toNativeSeparators(clean));
}

QJsonValue ExtensionManager::configurationSection(const QString &section) const
{
	QJsonObject out;
	const QString prefix = section.isEmpty() ? QString() : section + QLatin1Char('.');
	QStringList keys;
	for (const Settings::Definition &d : Settings::definitions()) {
		keys << d.key;
	}
	for (const QString &k : Settings::userKeys()) {
		if (!keys.contains(k) && !k.startsWith(QLatin1Char('['))) {
			keys << k;
		}
	}
	for (const QString &key : std::as_const(keys)) {
		if (!prefix.isEmpty() && !key.startsWith(prefix)) {
			continue;
		}
		const QString rel = key.mid(prefix.size());
		const QJsonValue v = Settings::rawValue(key);
		if (v.isUndefined()) {
			continue;
		}
		out.insert(rel, v);
		// Also as nested objects: get("a") for keys "a.b" and "a.c".
		const QStringList parts = rel.split(QLatin1Char('.'));
		if (parts.size() > 1) {
			QJsonObject parent = out.value(parts.first()).toObject();
			if (parts.size() == 2 && !out.value(parts.first()).isString()) {
				parent.insert(parts.at(1), v);
				out.insert(parts.first(), parent);
			}
		}
	}
	return out;
}

void ExtensionManager::handleRequest(const QString &method, const QJsonObject &params, const ExtensionHost::Reply &reply)
{
	const QString ext = params.value(QStringLiteral("extension")).toString();
	const auto ok = [&reply](const QJsonValue &v = QJsonValue()) {
		if (reply) {
			reply(v, QString());
		}
	};
	const auto fail = [&reply](const QString &error) {
		if (reply) {
			reply(QJsonValue(), error);
		}
	};
	const auto path = [&params](const char *key = "path") { return QDir::fromNativeSeparators(params.value(QLatin1String(key)).toString()); };

	if (method == QLatin1String("ryte/command/register")) {
		m_runtimeCommands.insert(params.value(QStringLiteral("command")).toString(), ext);
		emit commandsRegistered();
		return ok();
	}
	if (method == QLatin1String("ryte/command/unregister")) {
		m_runtimeCommands.remove(params.value(QStringLiteral("command")).toString());
		emit commandsRegistered();
		return ok();
	}
	if (method == QLatin1String("ryte/command/execute")) {
		const QString command = params.value(QStringLiteral("command")).toString();
		if (ownsCommand(command)) {
			executeCommand(command, params.value(QStringLiteral("args")).toArray(), reply);
			return;
		}
	}
	if (method == QLatin1String("ryte/languages/register")) {
		ExtensionProvider p;
		p.id = params.value(QStringLiteral("id")).toString();
		p.kind = params.value(QStringLiteral("kind")).toString();
		p.extension = ext;
		for (const QJsonValue &v : params.value(QStringLiteral("selector")).toArray()) {
			p.selector << v.toString();
		}
		for (const QJsonValue &v : params.value(QStringLiteral("triggerCharacters")).toArray()) {
			p.triggerCharacters << v.toString();
		}
		m_providers.insert(p.id, p);
		return ok();
	}
	if (method == QLatin1String("ryte/languages/unregister")) {
		m_providers.remove(params.value(QStringLiteral("id")).toString());
		return ok();
	}
	if (method == QLatin1String("ryte/languages/list")) {
		QJsonArray ids;
		for (const LanguageDef *l : Languages::all()) {
			ids.append(l->id);
		}
		return ok(ids);
	}
	if (method == QLatin1String("ryte/tree/register")) {
		m_treeViews.insert(params.value(QStringLiteral("viewId")).toString(), ext);
		// fall through to the UI so an open view refreshes
	}
	if (method == QLatin1String("ryte/tree/unregister")) {
		m_treeViews.remove(params.value(QStringLiteral("viewId")).toString());
	}
	if (method == QLatin1String("ryte/webview/create")) {
		m_webviews.insert(params.value(QStringLiteral("panelId")).toString(), ext);
	}
	if (method.startsWith(QLatin1String("ryte/log/"))) {
		QJsonValue result;
		QString error;
		m_log->handle(method, params, ext, &result, &error);
		return error.isEmpty() ? ok(result) : fail(error);
	}
	if (method == QLatin1String("ryte/output")) {
		emit output(ext, params.value(QStringLiteral("channel")).toString(), params.value(QStringLiteral("text")).toString(),
			params.value(QStringLiteral("newline")).toBool(), params.value(QStringLiteral("clear")).toBool(), params.value(QStringLiteral("show")).toBool());
		return ok();
	}
	if (method == QLatin1String("ryte/config/get")) {
		return ok(configurationSection(params.value(QStringLiteral("section")).toString()));
	}
	if (method == QLatin1String("ryte/config/update")) {
		const int target = params.value(QStringLiteral("target")).toInt(1);
		const QJsonValue value = params.value(QStringLiteral("value"));
		Settings::setRawValue(params.value(QStringLiteral("key")).toString(), value, target == 2 || target == 3);
		return ok();
	}
	if (method == QLatin1String("ryte/state/load") || method == QLatin1String("ryte/state/save")) {
		const bool workspace = params.value(QStringLiteral("scope")).toString() == QLatin1String("workspace");
		const QString dir = workspace ? workspaceStorageDir(ext) : storageDir(ext);
		if (dir.isEmpty()) {
			return ok(QJsonObject());
		}
		const QString file = dir + QStringLiteral("/state.json");
		if (method.endsWith(QLatin1String("load"))) {
			return ok(readJsonFile(file));
		}
		writeJsonFile(file, params.value(QStringLiteral("values")).toObject());
		return ok(true);
	}
	if (method.startsWith(QLatin1String("ryte/secrets/"))) {
		QJsonObject secrets = readSecrets(ext);
		const QString key = params.value(QStringLiteral("key")).toString();
		if (method.endsWith(QLatin1String("get"))) {
			return ok(secrets.contains(key) ? secrets.value(key) : QJsonValue());
		}
		if (method.endsWith(QLatin1String("store"))) {
			secrets.insert(key, params.value(QStringLiteral("value")).toString());
		} else {
			secrets.remove(key);
		}
		writeSecrets(ext, secrets);
		return ok(true);
	}
	if (method == QLatin1String("ryte/diagnostics/set")) {
		QList<LspDiagnostic> list;
		for (const QJsonValue &v : params.value(QStringLiteral("diagnostics")).toArray()) {
			const QJsonObject d = v.toObject();
			const QJsonObject range = d.value(QStringLiteral("range")).toObject();
			LspDiagnostic diag;
			diag.line = range.value(QStringLiteral("start")).toObject().value(QStringLiteral("line")).toInt();
			diag.character = range.value(QStringLiteral("start")).toObject().value(QStringLiteral("character")).toInt();
			diag.endLine = range.value(QStringLiteral("end")).toObject().value(QStringLiteral("line")).toInt();
			diag.endCharacter = range.value(QStringLiteral("end")).toObject().value(QStringLiteral("character")).toInt();
			diag.severity = d.value(QStringLiteral("severity")).toInt(1);
			diag.message = d.value(QStringLiteral("message")).toString();
			diag.source = d.value(QStringLiteral("source")).toString();
			list << diag;
		}
		Diagnostics::instance().set(QStringLiteral("ext:") + ext + QLatin1Char(':') + params.value(QStringLiteral("collection")).toString(), path(), list);
		return ok();
	}
	if (method == QLatin1String("ryte/workspace/folders")) {
		QJsonArray folders;
		for (const QString &f : std::as_const(m_workspaceFolders)) {
			folders.append(QJsonObject { { "path", QDir::toNativeSeparators(f) }, { "name", Workspace::displayName(f) } });
		}
		return ok(folders);
	}
	if (method == QLatin1String("ryte/workspace/findFiles")) {
		findFiles(params, reply);
		return;
	}
	if (method == QLatin1String("ryte/theme/info")) {
		return ok(QJsonObject { { "dark", ThemeManager::instance().theme().dark }, { "id", ThemeManager::instance().theme().id } });
	}
	if (method == QLatin1String("ryte/theme/color")) {
		const QColor c = ThemeManager::instance().theme().color(params.value(QStringLiteral("key")).toString());
		return ok(c.isValid() ? QJsonValue(c.name(c.alpha() == 255 ? QColor::HexRgb : QColor::HexArgb)) : QJsonValue());
	}
	if (method == QLatin1String("ryte/env/clipboardRead")) {
		return ok(QGuiApplication::clipboard()->text());
	}
	if (method == QLatin1String("ryte/env/clipboardWrite")) {
		QGuiApplication::clipboard()->setText(params.value(QStringLiteral("text")).toString());
		return ok(true);
	}
	if (method == QLatin1String("ryte/env/openExternal")) {
		const QUrl url(params.value(QStringLiteral("url")).toString());
		const QString scheme = url.scheme().toLower();
		if (scheme != QLatin1String("http") && scheme != QLatin1String("https") && scheme != QLatin1String("mailto")) {
			return fail(tr("Only http, https and mailto links can be opened."));
		}
		return ok(QDesktopServices::openUrl(url));
	}
	if (method == QLatin1String("ryte/extensions/info") || method == QLatin1String("ryte/extensions/all")) {
		const auto describe = [](const ExtensionInfo &e) {
			return QJsonObject { { "id", e.manifest.id }, { "path", QDir::toNativeSeparators(e.path) }, { "manifest", e.manifest.raw }, { "active", e.active } };
		};
		if (method.endsWith(QLatin1String("info"))) {
			const ExtensionInfo *e = find(params.value(QStringLiteral("id")).toString().toLower());
			return ok(e ? QJsonValue(describe(*e)) : QJsonValue());
		}
		QJsonArray all;
		for (const ExtensionInfo &e : std::as_const(m_extensions)) {
			if (e.enabled) {
				all.append(describe(e));
			}
		}
		return ok(all);
	}
	if (method == QLatin1String("ryte/extensions/activate")) {
		activate(params.value(QStringLiteral("id")).toString().toLower(), [reply](bool done) {
			if (reply) {
				reply(QJsonValue(), done ? QString() : tr("The extension could not be activated."));
			}
		});
		return;
	}
	if (method.startsWith(QLatin1String("ryte/fs/"))) {
		const QString op = method.mid(8);
		const bool writes = op != QLatin1String("read") && op != QLatin1String("list") && op != QLatin1String("stat");
		const QString p = op == QLatin1String("rename") || op == QLatin1String("copy") ? path("from") : path();
		if (!pathAllowed(ext, p, writes)) {
			return fail(tr("Access to %1 was not allowed.").arg(QDir::toNativeSeparators(p)));
		}
		if (op == QLatin1String("read")) {
			QFile f(p);
			if (!f.open(QIODevice::ReadOnly)) {
				return fail(QStringLiteral("EntryNotFound: ") + f.errorString());
			}
			return ok(QString::fromLatin1(f.readAll().toBase64()));
		}
		if (op == QLatin1String("write")) {
			QDir().mkpath(QFileInfo(p).absolutePath());
			QSaveFile f(p);
			if (!f.open(QIODevice::WriteOnly)) {
				return fail(f.errorString());
			}
			f.write(QByteArray::fromBase64(params.value(QStringLiteral("data")).toString().toLatin1()));
			return f.commit() ? ok(true) : fail(f.errorString());
		}
		if (op == QLatin1String("list")) {
			QJsonArray entries;
			for (const QFileInfo &fi : QDir(p).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name)) {
				entries.append(QJsonArray { fi.fileName(), fi.isDir() ? 2 : fi.isSymLink() ? 65 : 1 });
			}
			return ok(entries);
		}
		if (op == QLatin1String("stat")) {
			const QFileInfo fi(p);
			if (!fi.exists()) {
				return fail(QStringLiteral("EntryNotFound: ") + QDir::toNativeSeparators(p));
			}
			return ok(QJsonObject { { "type", fi.isDir() ? 2 : 1 }, { "size", double(fi.size()) },
				{ "mtime", double(fi.lastModified().toMSecsSinceEpoch()) }, { "ctime", double(fi.birthTime().isValid() ? fi.birthTime().toMSecsSinceEpoch() : 0) } });
		}
		if (op == QLatin1String("mkdir")) {
			return QDir().mkpath(p) ? ok(true) : fail(tr("Could not create %1").arg(p));
		}
		if (op == QLatin1String("delete")) {
			const QFileInfo fi(p);
			const bool done = fi.isDir() ? (params.value(QStringLiteral("recursive")).toBool() ? QDir(p).removeRecursively() : QDir().rmdir(p)) : QFile::remove(p);
			return done ? ok(true) : fail(tr("Could not delete %1").arg(p));
		}
		if (op == QLatin1String("rename") || op == QLatin1String("copy")) {
			const QString to = path("to");
			if (!pathAllowed(ext, to, true)) {
				return fail(tr("Access to %1 was not allowed.").arg(QDir::toNativeSeparators(to)));
			}
			if (QFileInfo::exists(to)) {
				if (!params.value(QStringLiteral("overwrite")).toBool()) {
					return fail(QStringLiteral("FileExists: ") + QDir::toNativeSeparators(to));
				}
				QFileInfo(to).isDir() ? QDir(to).removeRecursively() : QFile::remove(to);
			}
			QDir().mkpath(QFileInfo(to).absolutePath());
			bool done = false;
			if (op == QLatin1String("rename")) {
				done = QFile::rename(p, to);
			} else {
				done = QFileInfo(p).isDir() ? copyRecursively(p, to) : QFile::copy(p, to);
			}
			return done ? ok(true) : fail(tr("Could not copy or move %1").arg(p));
		}
		return fail(tr("Unknown file operation"));
	}
	if (method == QLatin1String("ryte/net/fetch")) {
		fetch(ext, params, reply);
		return;
	}
	if (method == QLatin1String("ryte/process/exec")) {
		exec(ext, params, reply);
		return;
	}
	// Everything about the window.
	if (m_uiHandler && m_uiHandler(method, params, reply)) {
		return;
	}
	if (method.startsWith(QLatin1String("ryte/tree/")) || method.startsWith(QLatin1String("ryte/webview/"))) {
		return ok();
	}
	fail(tr("%1 is not supported").arg(method));
}

void ExtensionManager::fetch(const QString &extensionId, const QJsonObject &params, const ExtensionHost::Reply &reply)
{
	const QUrl url(params.value(QStringLiteral("url")).toString());
	if (!url.isValid() || (url.scheme() != QLatin1String("http") && url.scheme() != QLatin1String("https"))) {
		reply(QJsonValue(), tr("Only http and https URLs can be fetched."));
		return;
	}
	if (!requirePermission(extensionId, QStringLiteral("network"), url.host())) {
		reply(QJsonValue(), tr("Network access was not allowed."));
		return;
	}
	QNetworkRequest request(url);
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	request.setTransferTimeout(60000);
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("RYTE/%1").arg(QStringLiteral(RYTE_VERSION)));
	const QJsonObject headers = params.value(QStringLiteral("headers")).toObject();
	for (auto it = headers.constBegin(); it != headers.constEnd(); ++it) {
		request.setRawHeader(it.key().toUtf8(), it.value().toString().toUtf8());
	}
	const QByteArray method = params.value(QStringLiteral("method")).toString(QStringLiteral("GET")).toUpper().toLatin1();
	const QByteArray body = params.value(QStringLiteral("body")).toString().toUtf8();
	auto *buffer = new QBuffer;
	buffer->setData(body);
	buffer->open(QIODevice::ReadOnly);
	QNetworkReply *r = m_network.sendCustomRequest(request, method, buffer);
	buffer->setParent(r);
	QElapsedTimer started;
	started.start();
	connect(r, &QNetworkReply::finished, this, [r, reply, extensionId, method, started] {
		r->deleteLater();
		const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		// Method, host, status and time; never headers or bodies (keys and personal data travel there).
		Log::Fields f;
		f.module = extensionId;
		f.data = QJsonObject { { QStringLiteral("method"), QString::fromLatin1(method) }, { QStringLiteral("host"), r->url().host() },
			{ QStringLiteral("status"), status }, { QStringLiteral("ms"), double(started.elapsed()) } };
		if (status == 0 && r->error() != QNetworkReply::NoError) {
			f.errorCode = QStringLiteral("Network%1").arg(int(r->error()));
			Log::write(Log::Level::Warning, QStringLiteral("Network"), QStringLiteral("%1 %2 failed: %3").arg(QString::fromLatin1(method), r->url().host(), r->errorString()), f);
			reply(QJsonValue(), r->errorString());
			return;
		}
		if (status >= 400) f.errorCode = QStringLiteral("HTTP%1").arg(status);
		Log::write(status >= 400 ? Log::Level::Warning : Log::Level::Info, QStringLiteral("Network"),
			QStringLiteral("%1 %2 → %3").arg(QString::fromLatin1(method), r->url().host()).arg(status), f);
		QJsonObject headers;
		for (const auto &pair : r->rawHeaderPairs()) {
			headers.insert(QString::fromUtf8(pair.first).toLower(), QString::fromUtf8(pair.second));
		}
		reply(QJsonObject { { "status", status }, { "statusText", r->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString() },
				  { "headers", headers }, { "text", QString::fromUtf8(r->readAll()) }, { "url", r->url().toString() } },
			QString());
	});
}

void ExtensionManager::exec(const QString &extensionId, const QJsonObject &params, const ExtensionHost::Reply &reply)
{
	const QString command = params.value(QStringLiteral("command")).toString();
	QStringList args;
	for (const QJsonValue &v : params.value(QStringLiteral("args")).toArray()) {
		args << v.toString();
	}
	if (!requirePermission(extensionId, QStringLiteral("process"), (command + QLatin1Char(' ') + args.join(QLatin1Char(' '))).trimmed())) {
		reply(QJsonValue(), tr("Running programs was not allowed."));
		return;
	}
	auto *process = new QProcess(this);
	QString cwd = params.value(QStringLiteral("cwd")).toString();
	if (cwd.isEmpty() && !m_workspaceFolders.isEmpty()) {
		cwd = m_workspaceFolders.first();
	}
	process->setWorkingDirectory(cwd);
	QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	const QJsonObject extra = params.value(QStringLiteral("env")).toObject();
	for (auto it = extra.constBegin(); it != extra.constEnd(); ++it) {
		env.insert(it.key(), it.value().toString());
	}
	process->setProcessEnvironment(env);
	const int timeout = params.value(QStringLiteral("timeout")).toInt();
	if (timeout > 0) {
		QTimer::singleShot(timeout, process, [process] { process->kill(); });
	}
	connect(process, &QProcess::finished, this, [process, reply](int code, QProcess::ExitStatus status) {
		process->deleteLater();
		reply(QJsonObject { { "code", status == QProcess::CrashExit ? -1 : code }, { "stdout", QString::fromUtf8(process->readAllStandardOutput()) },
				  { "stderr", QString::fromUtf8(process->readAllStandardError()) } },
			QString());
	});
	connect(process, &QProcess::errorOccurred, this, [process, reply](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart) {
			process->deleteLater();
			reply(QJsonValue(), process->errorString());
		}
	});
	const QString program = QFileInfo(command).isAbsolute() ? command : Env::findTool(command).isEmpty() ? command : Env::findTool(command);
	process->start(program, args);
}

void ExtensionManager::findFiles(const QJsonObject &params, const ExtensionHost::Reply &reply)
{
	const QString include = params.value(QStringLiteral("include")).toString();
	const QString exclude = params.value(QStringLiteral("exclude")).toString();
	const int max = params.value(QStringLiteral("max")).toInt(10000);
	const QStringList roots = m_workspaceFolders;
	auto *watcher = new QFutureWatcher<QJsonArray>(this);
	connect(watcher, &QFutureWatcher<QJsonArray>::finished, this, [watcher, reply] {
		watcher->deleteLater();
		reply(watcher->result(), QString());
	});
	watcher->setFuture(QtConcurrent::run([roots, include, exclude, max] {
		const QRegularExpression in = globToRegex(include.isEmpty() ? QStringLiteral("**/*") : include);
		const QRegularExpression out = exclude.isEmpty() ? QRegularExpression() : globToRegex(exclude);
		const bool wantsHidden = include.contains(QLatin1String("node_modules")) || include.contains(QLatin1String(".git"));
		QJsonArray result;
		for (const QString &root : roots) {
			const QDir base(root);
			QDirIterator it(root, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
			while (it.hasNext() && result.size() < max) {
				const QString p = it.next();
				const QString rel = base.relativeFilePath(p);
				if (!wantsHidden && (rel.startsWith(QLatin1String("node_modules/")) || rel.contains(QLatin1String("/node_modules/"))
						|| rel.startsWith(QLatin1String(".git/")) || rel.contains(QLatin1String("/.git/")))) {
					continue;
				}
				if (in.match(rel).hasMatch() && !(out.isValid() && !exclude.isEmpty() && out.match(rel).hasMatch())) {
					result.append(QDir::toNativeSeparators(p));
				}
			}
		}
		return result;
	}));
}

// ---------------------------------------------------------------- secrets

QString ExtensionManager::secretsFile(const QString &id) const
{
	return storageDir(id) + QStringLiteral("/secrets.dat");
}

QJsonObject ExtensionManager::readSecrets(const QString &id) const
{
	QFile f(secretsFile(id));
	if (!f.open(QIODevice::ReadOnly)) {
		return {};
	}
	QByteArray data = f.readAll();
#ifdef Q_OS_WIN
	// Encrypted for the current Windows user (DPAPI).
	DATA_BLOB in { DWORD(data.size()), reinterpret_cast<BYTE *>(data.data()) };
	DATA_BLOB out {};
	if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, 0, &out)) {
		return {};
	}
	data = QByteArray(reinterpret_cast<const char *>(out.pbData), int(out.cbData));
	LocalFree(out.pbData);
#endif
	return QJsonDocument::fromJson(data).object();
}

void ExtensionManager::writeSecrets(const QString &id, const QJsonObject &secrets) const
{
	QByteArray data = QJsonDocument(secrets).toJson(QJsonDocument::Compact);
#ifdef Q_OS_WIN
	DATA_BLOB in { DWORD(data.size()), reinterpret_cast<BYTE *>(data.data()) };
	DATA_BLOB out {};
	if (!CryptProtectData(&in, L"RYTE extension secrets", nullptr, nullptr, nullptr, 0, &out)) {
		return;
	}
	data = QByteArray(reinterpret_cast<const char *>(out.pbData), int(out.cbData));
	LocalFree(out.pbData);
#endif
	QDir().mkpath(storageDir(id));
	QSaveFile f(secretsFile(id));
	if (f.open(QIODevice::WriteOnly)) {
		f.write(data);
		if (f.commit()) {
			// Readable by the user only.
			QFile::setPermissions(secretsFile(id), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
		}
	}
}
