#include "core/FileAssociations.h"

#include "editor/Languages.h"

#include "definition.h"
#include "repository.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>

#ifdef Q_OS_WIN
#include <shlobj.h>
#endif

namespace FileAssociations {

namespace {

QString tr(const char *text)
{
	return QCoreApplication::translate("FileAssociations", text);
}

// Tests can point this somewhere harmless with RYTE_ASSOC_ROOT.
QString classesRoot()
{
	const QString custom = qEnvironmentVariable("RYTE_ASSOC_ROOT");
	return custom.isEmpty() ? QStringLiteral("HKEY_CURRENT_USER\\Software\\Classes") : custom;
}

QString exePath()
{
	return QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
}

QString progId(const QString &ext)
{
	return QStringLiteral("RYTE.") + ext;
}

void notifyShell()
{
#ifdef Q_OS_WIN
	SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
#endif
}


// RYTE's own formats: nothing else opens them, so RYTE becomes their default program, with a
// proper name in File Explorer. Other types only get "Open with RYTE".
QString ownedName(const QString &ext)
{
	static const QHash<QString, const char *> names { { QStringLiteral("ryproj"), QT_TRANSLATE_NOOP("FileAssociations", "RYTE Project") },
		{ QStringLiteral("ryui"), QT_TRANSLATE_NOOP("FileAssociations", "RYTE UI Design") }, { QStringLiteral("ryflow"), QT_TRANSLATE_NOOP("FileAssociations", "RYTE Flow") },
		{ QStringLiteral("rypix"), QT_TRANSLATE_NOOP("FileAssociations", "Pixel Studio Picture") }, { QStringLiteral("rypack"), QT_TRANSLATE_NOOP("FileAssociations", "RYTE Project Pack") },
		{ QStringLiteral("ryscene"), QT_TRANSLATE_NOOP("FileAssociations", "RYTE Game Scene") }, { QStringLiteral("ryvideo"), QT_TRANSLATE_NOOP("FileAssociations", "RYTE Video Project") },
		{ QStringLiteral("ryscene3d"), QT_TRANSLATE_NOOP("FileAssociations", "RYTE 3D Scene") } };
	auto it = names.constFind(ext);
	return it == names.cend() ? QString() : QCoreApplication::translate("FileAssociations", it.value());
}

void removeExtension(QSettings &reg, const QString &ext)
{
	reg.remove(QStringLiteral(".%1/OpenWithProgids/%2").arg(ext, progId(ext)));
	if (reg.value(QStringLiteral(".%1/Default").arg(ext)).toString() == progId(ext)) {
		reg.remove(QStringLiteral(".%1/Default").arg(ext)); // only when RYTE set it
	}
	reg.remove(progId(ext));
	reg.remove(QStringLiteral("Applications/RYTE.exe/SupportedTypes/.%1").arg(ext));
}

} // namespace

bool supported()
{
#ifdef Q_OS_WIN
	return true;
#else
	return false;
#endif
}

QStringList knownExtensions()
{
	QSet<QString> exts;
	static const QRegularExpression simple(QStringLiteral("^\\*\\.([A-Za-z0-9_+\\-]+)$"));
	for (const KSyntaxHighlighting::Definition &def : Languages::repository().definitions()) {
		if (def.isHidden()) {
			continue;
		}
		for (const QString &pattern : def.extensions()) {
			const auto m = simple.match(pattern);
			if (m.hasMatch()) {
				exts.insert(m.captured(1).toLower());
			}
		}
	}
	for (const QString &e : { QStringLiteral("txt"), QStringLiteral("log"), QStringLiteral("svg"), QStringLiteral("ttf"), QStringLiteral("otf"),
			 QStringLiteral("woff"), QStringLiteral("woff2"), QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
			 QStringLiteral("gif"), QStringLiteral("webp"), QStringLiteral("bmp"), QStringLiteral("ico"), QStringLiteral("mp3"),
			 QStringLiteral("wav"), QStringLiteral("ogg"), QStringLiteral("flac"), QStringLiteral("mp4"), QStringLiteral("mkv"),
			 QStringLiteral("webm") }) {
		exts.insert(e);
	}
	QStringList list(exts.begin(), exts.end());
	list.sort();
	return list;
}

QStringList commonExtensions()
{
	return { QStringLiteral("ryproj"), QStringLiteral("ryui"), QStringLiteral("ryflow"), QStringLiteral("rypix"), QStringLiteral("rypack"), QStringLiteral("ryscene"),
		QStringLiteral("ryvideo"), QStringLiteral("ryscene3d"), QStringLiteral("txt"), QStringLiteral("md"), QStringLiteral("log"), QStringLiteral("json"), QStringLiteral("xml"),
		QStringLiteral("yml"), QStringLiteral("yaml"), QStringLiteral("toml"), QStringLiteral("ini"), QStringLiteral("cfg"),
		QStringLiteral("c"), QStringLiteral("h"), QStringLiteral("cpp"), QStringLiteral("hpp"), QStringLiteral("cc"), QStringLiteral("cxx"),
		QStringLiteral("cs"), QStringLiteral("java"), QStringLiteral("kt"), QStringLiteral("kts"), QStringLiteral("gradle"),
		QStringLiteral("py"), QStringLiteral("pyw"), QStringLiteral("js"), QStringLiteral("mjs"), QStringLiteral("cjs"), QStringLiteral("ts"),
		QStringLiteral("tsx"), QStringLiteral("jsx"), QStringLiteral("html"), QStringLiteral("htm"), QStringLiteral("css"), QStringLiteral("scss"),
		QStringLiteral("go"), QStringLiteral("rs"), QStringLiteral("lua"), QStringLiteral("rb"), QStringLiteral("php"), QStringLiteral("sql"),
		QStringLiteral("sh"), QStringLiteral("bash"), QStringLiteral("ps1"), QStringLiteral("bat"), QStringLiteral("cmd"), QStringLiteral("cmake"),
		QStringLiteral("swift"), QStringLiteral("dart"), QStringLiteral("vue"), QStringLiteral("svelte") };
}

QStringList registeredExtensions()
{
	return QSettings().value(QStringLiteral("fileAssociations/registered")).toStringList();
}

bool contextMenuRegistered()
{
	return QSettings().value(QStringLiteral("fileAssociations/contextMenu"), false).toBool();
}

bool apply(const QStringList &extensions, bool contextMenu, QString *error)
{
	if (!supported()) {
		if (error) {
			*error = tr("File associations come from the app bundle on this system.");
		}
		return false;
	}
	QSettings reg(classesRoot(), QSettings::NativeFormat);
	const QString open = QStringLiteral("\"%1\" \"%2\"").arg(exePath(), QStringLiteral("%1"));
	const QString icon = QStringLiteral("\"%1\",0").arg(exePath());

	// Drop what is no longer selected.
	const QSet<QString> wanted(extensions.begin(), extensions.end());
	for (const QString &old : registeredExtensions()) {
		if (!wanted.contains(old)) {
			removeExtension(reg, old);
		}
	}

	// The application entry lists every type in "Open with".
	reg.setValue(QStringLiteral("Applications/RYTE.exe/FriendlyAppName"), QStringLiteral("RYTE"));
	reg.setValue(QStringLiteral("Applications/RYTE.exe/DefaultIcon/Default"), icon);
	reg.setValue(QStringLiteral("Applications/RYTE.exe/shell/open/command/Default"), open);
	for (const QString &ext : extensions) {
		reg.setValue(QStringLiteral("Applications/RYTE.exe/SupportedTypes/.%1").arg(ext), QString());
		const QString owned = ownedName(ext);
		reg.setValue(QStringLiteral("%1/Default").arg(progId(ext)), owned.isEmpty() ? tr("%1 file").arg(ext.toUpper()) : owned);
		const QString current = reg.value(QStringLiteral(".%1/Default").arg(ext)).toString();
		if (!owned.isEmpty() && (current.isEmpty() || current == progId(ext))) {
			reg.setValue(QStringLiteral(".%1/Default").arg(ext), progId(ext));
		}
		reg.setValue(QStringLiteral("%1/DefaultIcon/Default").arg(progId(ext)), icon);
		reg.setValue(QStringLiteral("%1/shell/open/command/Default").arg(progId(ext)), open);
		reg.setValue(QStringLiteral(".%1/OpenWithProgids/%2").arg(ext, progId(ext)), QString());
	}

	// "Open with RYTE" in the File Explorer context menu (files, folders, folder background).
	if (contextMenu) {
		const QString label = tr("Open with RYTE");
		const struct { const char *key; const char *arg; } entries[] = {
			{ "*/shell/RYTE", "%1" }, { "Directory/shell/RYTE", "%V" }, { "Directory/Background/shell/RYTE", "%V" },
		};
		for (const auto &e : entries) {
			const QString key = QString::fromLatin1(e.key);
			reg.setValue(key + QStringLiteral("/Default"), label);
			reg.setValue(key + QStringLiteral("/Icon"), icon);
			reg.setValue(key + QStringLiteral("/command/Default"), QStringLiteral("\"%1\" \"%2\"").arg(exePath(), QString::fromLatin1(e.arg)));
		}
	} else {
		reg.remove(QStringLiteral("*/shell/RYTE"));
		reg.remove(QStringLiteral("Directory/shell/RYTE"));
		reg.remove(QStringLiteral("Directory/Background/shell/RYTE"));
	}
	reg.sync();
	if (reg.status() != QSettings::NoError) {
		if (error) {
			*error = tr("Windows did not accept the changes to the registry.");
		}
		return false;
	}
	QSettings s;
	s.setValue(QStringLiteral("fileAssociations/registered"), extensions);
	s.setValue(QStringLiteral("fileAssociations/contextMenu"), contextMenu);
	notifyShell();
	return true;
}

void unregisterAll()
{
	if (!supported()) {
		return;
	}
	QSettings reg(classesRoot(), QSettings::NativeFormat);
	for (const QString &ext : registeredExtensions()) {
		removeExtension(reg, ext);
	}
	reg.remove(QStringLiteral("Applications/RYTE.exe"));
	reg.remove(QStringLiteral("*/shell/RYTE"));
	reg.remove(QStringLiteral("Directory/shell/RYTE"));
	reg.remove(QStringLiteral("Directory/Background/shell/RYTE"));
	reg.sync();
	QSettings s;
	s.remove(QStringLiteral("fileAssociations"));
	notifyShell();
}

}
