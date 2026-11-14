#include "Setup.h"

#include "Strings.h"
#include "../common/Pak.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTextStream>
#include <QThread>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>

namespace {

const QString kUninstallKey = QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\RYTE");
const QString kManifest = QStringLiteral(".ryte-install-files");
const QString kUninstaller = QStringLiteral("Uninstall RYTE.exe");

QString startMenuLink()
{
	return QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + QStringLiteral("/RYTE.lnk");
}

QString desktopLink()
{
	return QStandardPaths::writableLocation(QStandardPaths::DesktopLocation) + QStringLiteral("/RYTE.lnk");
}

bool createLink(const QString &linkPath, const QString &target, const QString &workingDir)
{
	IShellLinkW *link = nullptr;
	if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void **>(&link)))) {
		return false;
	}
	link->SetPath(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(target).utf16()));
	link->SetWorkingDirectory(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(workingDir).utf16()));
	link->SetDescription(L"RYTE");
	link->SetIconLocation(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(target).utf16()), 0);
	IPersistFile *file = nullptr;
	bool ok = false;
	if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(&file)))) {
		QDir().mkpath(QFileInfo(linkPath).absolutePath());
		ok = SUCCEEDED(file->Save(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(linkPath).utf16()), TRUE));
		file->Release();
	}
	link->Release();
	return ok;
}

// The user PATH is REG_EXPAND_SZ; QSettings would turn it into REG_SZ and break
// %VARIABLES%, so it is edited with the registry API directly.
QStringList userPath(DWORD *type)
{
	HKEY key;
	*type = REG_EXPAND_SZ;
	if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Environment", 0, KEY_READ, &key) != ERROR_SUCCESS) {
		return {};
	}
	DWORD bytes = 0;
	QStringList parts;
	if (RegQueryValueExW(key, L"Path", nullptr, type, nullptr, &bytes) == ERROR_SUCCESS && bytes > 0) {
		std::wstring value(bytes / sizeof(wchar_t), L'\0');
		RegQueryValueExW(key, L"Path", nullptr, type, reinterpret_cast<BYTE *>(value.data()), &bytes);
		parts = QString::fromWCharArray(value.c_str()).split(QLatin1Char(';'), Qt::SkipEmptyParts);
	}
	RegCloseKey(key);
	return parts;
}

void setUserPath(const QStringList &parts, DWORD type)
{
	HKEY key;
	if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Environment", 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
		return;
	}
	const std::wstring value = parts.join(QLatin1Char(';')).toStdWString();
	RegSetValueExW(key, L"Path", 0, type == REG_SZ ? REG_SZ : REG_EXPAND_SZ, reinterpret_cast<const BYTE *>(value.c_str()),
		DWORD((value.size() + 1) * sizeof(wchar_t)));
	RegCloseKey(key);
	// Tell Explorer and new terminals about the change.
	DWORD_PTR result = 0;
	SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"Environment"), SMTO_ABORTIFHUNG, 2000, &result);
}

bool samePath(const QString &a, const QString &b)
{
	return QDir::cleanPath(QDir::fromNativeSeparators(a)).compare(QDir::cleanPath(QDir::fromNativeSeparators(b)), Qt::CaseInsensitive) == 0;
}

void addToPath(const QString &dir)
{
	DWORD type = REG_EXPAND_SZ;
	QStringList parts = userPath(&type);
	for (const QString &p : parts) {
		if (samePath(p, dir)) {
			return;
		}
	}
	parts << QDir::toNativeSeparators(dir);
	setUserPath(parts, type);
}

void removeFromPath(const QString &dir)
{
	DWORD type = REG_EXPAND_SZ;
	QStringList parts = userPath(&type);
	const int before = int(parts.size());
	parts.erase(std::remove_if(parts.begin(), parts.end(), [&dir](const QString &p) { return samePath(p, dir); }), parts.end());
	if (parts.size() != before) {
		setUserPath(parts, type);
	}
}

// Reads a value of RYTE's Apps & Features entry. QSettings would create the key
// just by opening it, which leaves an empty entry behind.
QString uninstallValue(const wchar_t *name)
{
	wchar_t buffer[1024];
	DWORD bytes = sizeof(buffer);
	if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\RYTE", name, RRF_RT_REG_SZ, nullptr, buffer, &bytes)
		!= ERROR_SUCCESS) {
		return {};
	}
	return QString::fromWCharArray(buffer);
}

void runAndWait(const QString &program, const QStringList &args)
{
	QProcess process;
	process.start(program, args);
	process.waitForFinished(60000);
}

} // namespace

QString Setup::version()
{
	return QStringLiteral(RYTE_VERSION);
}

QString Setup::defaultTarget()
{
	// Per-user install, no administrator rights needed (like VS Code's user setup).
	return QDir::toNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Programs/RYTE"));
}

QString Setup::installedLocation()
{
	const QString location = uninstallValue(L"InstallLocation");
	return !location.isEmpty() && QFileInfo::exists(location + QStringLiteral("/RYTE.exe")) ? location : QString();
}

QString Setup::installedVersion()
{
	return uninstallValue(L"DisplayVersion");
}

Setup::Options Setup::rememberedOptions()
{
	Options o;
	const QString previous = installedLocation();
	o.target = previous.isEmpty() ? defaultTarget() : QDir::toNativeSeparators(previous);
	QSettings s(QStringLiteral("korscripterdev"), QStringLiteral("RYTE"));
	s.beginGroup(QStringLiteral("setup"));
	o.startMenu = s.value(QStringLiteral("startMenu"), true).toBool();
	o.desktop = s.value(QStringLiteral("desktop"), false).toBool();
	o.fileTypes = s.value(QStringLiteral("fileTypes"), true).toBool();
	o.path = s.value(QStringLiteral("path"), true).toBool();
	return o;
}

bool Setup::isRunning(const QString &target)
{
	// A running program's file can't be opened for writing.
	const std::wstring exe = QDir::toNativeSeparators(target + QStringLiteral("/RYTE.exe")).toStdWString();
	HANDLE h = CreateFileW(exe.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE) {
		return GetLastError() == ERROR_SHARING_VIOLATION;
	}
	CloseHandle(h);
	return false;
}

bool Setup::canWrite(const QString &dir)
{
	QString existing = QDir::fromNativeSeparators(dir);
	while (!existing.isEmpty() && !QFileInfo(existing).exists()) {
		const QString parent = QFileInfo(existing).absolutePath();
		if (parent == existing) {
			break;
		}
		existing = parent;
	}
	QFile probe(existing + QStringLiteral("/.ryte-write-test"));
	if (!probe.open(QIODevice::WriteOnly)) {
		return false;
	}
	probe.close();
	probe.remove();
	return true;
}

bool Setup::isElevated()
{
	return IsUserAnAdmin();
}

qint64 Setup::freeSpace(const QString &dir)
{
	QString existing = QDir::fromNativeSeparators(dir);
	while (!QFileInfo(existing).exists() && QFileInfo(existing).absolutePath() != existing) {
		existing = QFileInfo(existing).absolutePath();
	}
	return QStorageInfo(existing).bytesAvailable();
}

qint64 Setup::requiredSpace() const
{
	std::vector<pak::Entry> entries;
	uint64_t total = 0;
	pak::list(setupFile.toStdWString(), uint64_t(appOffset), uint64_t(appSize), entries, &total);
	return qint64(total);
}

void Setup::install(const Options &options)
{
	m_cancel = false;
	QThread *thread = QThread::create([this, options] {
		CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
		const QString target = QDir::fromNativeSeparators(options.target);
		QDir().mkpath(target);

		// Updating: remove the files of the previous version first.
		QFile oldManifest(target + QLatin1Char('/') + kManifest);
		if (oldManifest.open(QIODevice::ReadOnly | QIODevice::Text)) {
			QTextStream in(&oldManifest);
			while (!in.atEnd()) {
				const QString file = in.readLine().trimmed();
				if (!file.isEmpty() && !file.contains(QLatin1String(".."))) {
					QFile::remove(target + QLatin1Char('/') + file);
				}
			}
			oldManifest.close();
		}

		std::vector<std::string> written;
		std::wstring error;
		const bool ok = pak::extract(setupFile.toStdWString(), uint64_t(appOffset), uint64_t(appSize), QDir::toNativeSeparators(target).toStdWString(),
			[this](uint64_t done, uint64_t total, const std::string &path) {
				const int percent = total ? int(done * 92 / total) : 0;
				emit progress(percent, QString::fromStdString(path));
				return !m_cancel;
			},
			&error, &written);
		if (!ok) {
			emit finished(false, QString::fromStdWString(error));
			CoUninitialize();
			return;
		}

		emit progress(94, Strings::get("Finishing…"));
		// The installer stays next to RYTE as its uninstaller.
		const QString uninstaller = target + QLatin1Char('/') + kUninstaller;
		QFile::remove(uninstaller);
		QFile::copy(QCoreApplication::applicationFilePath(), uninstaller);
		QFile manifest(target + QLatin1Char('/') + kManifest);
		if (manifest.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
			QTextStream out(&manifest);
			for (const std::string &f : written) {
				out << QString::fromStdString(f) << '\n';
			}
			out << kUninstaller << '\n';
		}

		const QString exe = target + QStringLiteral("/RYTE.exe");
		QFile::remove(startMenuLink());
		QFile::remove(desktopLink());
		if (options.startMenu) {
			createLink(startMenuLink(), exe, target);
		}
		if (options.desktop) {
			createLink(desktopLink(), exe, target);
		}

		// Apps & Features entry.
		qint64 bytes = 0;
		for (const std::string &f : written) {
			bytes += QFileInfo(target + QLatin1Char('/') + QString::fromStdString(f)).size();
		}
		QSettings uninstall(kUninstallKey, QSettings::NativeFormat);
		uninstall.setValue(QStringLiteral("DisplayName"), QStringLiteral("RYTE"));
		uninstall.setValue(QStringLiteral("DisplayVersion"), version());
		uninstall.setValue(QStringLiteral("Publisher"), QStringLiteral("korscripterdev"));
		uninstall.setValue(QStringLiteral("DisplayIcon"), QDir::toNativeSeparators(exe) + QStringLiteral(",0"));
		uninstall.setValue(QStringLiteral("InstallLocation"), QDir::toNativeSeparators(target));
		uninstall.setValue(QStringLiteral("UninstallString"), QStringLiteral("\"%1\" --uninstall").arg(QDir::toNativeSeparators(uninstaller)));
		uninstall.setValue(QStringLiteral("QuietUninstallString"), QStringLiteral("\"%1\" --uninstall --silent").arg(QDir::toNativeSeparators(uninstaller)));
		uninstall.setValue(QStringLiteral("URLInfoAbout"), QStringLiteral("https://github.com/korscripterdev/RYTE"));
		uninstall.setValue(QStringLiteral("EstimatedSize"), int(bytes / 1024));
		uninstall.setValue(QStringLiteral("NoModify"), 1);
		uninstall.setValue(QStringLiteral("NoRepair"), 1);

		// The `ryte` command (terminal edition) lives in bin\; the folder itself holds RYTE.exe,
		// which Windows would also run for `ryte` (names ignore case), so only bin\ goes on PATH.
		removeFromPath(target);
		if (options.path) {
			addToPath(target + QStringLiteral("/bin"));
		} else {
			removeFromPath(target + QStringLiteral("/bin"));
		}
		emit progress(97, Strings::get("Finishing…"));
		if (options.fileTypes) {
			runAndWait(exe, { QStringLiteral("--register-file-types=common") });
		}

		QSettings app(QStringLiteral("korscripterdev"), QStringLiteral("RYTE"));
		if (!options.language.isEmpty()) {
			app.setValue(QStringLiteral("ui/language"), options.language);
		}
		app.beginGroup(QStringLiteral("setup"));
		app.setValue(QStringLiteral("startMenu"), options.startMenu);
		app.setValue(QStringLiteral("desktop"), options.desktop);
		app.setValue(QStringLiteral("fileTypes"), options.fileTypes);
		app.setValue(QStringLiteral("path"), options.path);
		app.endGroup();
		SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
		CoUninitialize();
		emit progress(100, QString());
		emit finished(true, QString());
	});
	connect(thread, &QThread::finished, thread, &QObject::deleteLater);
	thread->start();
}

void Setup::uninstall(const QString &targetDir, bool removeUserData)
{
	QThread *thread = QThread::create([this, targetDir, removeUserData] {
		const QString target = QDir::fromNativeSeparators(targetDir);
		emit progress(2, QString());
		runAndWait(target + QStringLiteral("/RYTE.exe"), { QStringLiteral("--unregister-file-types") });

		// Only files RYTE installed are removed, never anything else in the folder.
		QStringList files;
		QFile manifest(target + QLatin1Char('/') + kManifest);
		if (manifest.open(QIODevice::ReadOnly | QIODevice::Text)) {
			QTextStream in(&manifest);
			while (!in.atEnd()) {
				const QString f = in.readLine().trimmed();
				if (!f.isEmpty() && !f.contains(QLatin1String(".."))) {
					files << f;
				}
			}
			manifest.close();
		}
		QSet<QString> dirs;
		for (int i = 0; i < files.size(); ++i) {
			QFile::remove(target + QLatin1Char('/') + files[i]);
			QString dir = QFileInfo(files[i]).path();
			while (!dir.isEmpty() && dir != QLatin1String(".")) {
				dirs.insert(dir);
				dir = QFileInfo(dir).path();
			}
			emit progress(5 + int(85.0 * (i + 1) / qMax(1, int(files.size()))), files[i]);
		}
		QStringList sorted(dirs.begin(), dirs.end());
		std::sort(sorted.begin(), sorted.end(), [](const QString &a, const QString &b) { return a.count(QLatin1Char('/')) > b.count(QLatin1Char('/')); });
		for (const QString &d : sorted) {
			QDir(target).rmdir(d); // only when empty
		}
		QFile::remove(target + QLatin1Char('/') + kManifest);
		QDir().rmdir(target);

		QFile::remove(startMenuLink());
		QFile::remove(desktopLink());
		removeFromPath(target);
		removeFromPath(target + QStringLiteral("/bin"));
		QSettings(kUninstallKey, QSettings::NativeFormat).remove(QString());
		QSettings(QStringLiteral("korscripterdev"), QStringLiteral("RYTE")).remove(QStringLiteral("setup"));
		if (removeUserData) {
			QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/korscripterdev/RYTE")).removeRecursively();
			QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/korscripterdev/RYTE")).removeRecursively();
			QSettings(QStringLiteral("HKEY_CURRENT_USER\\Software\\korscripterdev\\RYTE"), QSettings::NativeFormat).remove(QString());
		}
		SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
		emit progress(100, QString());
		emit finished(true, QString());
	});
	connect(thread, &QThread::finished, thread, &QObject::deleteLater);
	thread->start();
}
