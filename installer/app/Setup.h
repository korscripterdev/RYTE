#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

// What the installer does: unpack RYTE, shortcuts, the Apps & Features entry,
// PATH, file types; and the reverse for uninstalling. Long work runs on a
// worker thread and reports through signals.
class Setup : public QObject
{
	Q_OBJECT

public:
	struct Options
	{
		QString target;
		bool startMenu = true;
		bool desktop = false;
		bool fileTypes = true;
		bool path = true;
		QString language; // "" = follow Windows
	};

	// Where the application archive is (inside RYTE-Setup.exe).
	QString setupFile;
	qint64 appOffset = 0;
	qint64 appSize = 0;

	static QString version();
	static QString defaultTarget();
	static QString installedLocation();   // previous install, "" if none
	static QString installedVersion();
	static Options rememberedOptions();   // choices of the previous install
	static bool isRunning(const QString &target);
	static bool canWrite(const QString &dir);
	static bool isElevated();
	static qint64 freeSpace(const QString &dir);
	qint64 requiredSpace() const;

	void install(const Options &options);
	void uninstall(const QString &target, bool removeUserData);
	void cancel() { m_cancel = true; }

signals:
	void progress(int percent, const QString &file);
	void finished(bool ok, const QString &error);

private:
	bool m_cancel = false;
};
