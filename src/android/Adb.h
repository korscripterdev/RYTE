#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// Android devices through adb (Android SDK platform-tools): the device list, logcat, installing an
// APK and screenshots. adb is found on PATH, in $ANDROID_HOME / $ANDROID_SDK_ROOT, or in the SDK
// folder Android Studio installs.
namespace Adb {

QString findAdb();
// apksigner, zipalign…: on PATH, else the newest SDK build-tools that has it.
QString findBuildTool(const QString &name);

struct Device {
	QString serial;
	QString state; // device, offline, unauthorized…
	QString model;
	QString product;
};
QList<Device> parseDevices(const QString &output); // `adb devices -l`

struct LogLine {
	QString time; // "11-21 10:12:01.234"
	int pid = 0;
	int tid = 0;
	QChar level; // V D I W E F
	QString tag;
	QString message;
};
// One line of `adb logcat -v threadtime`; false for lines that are not log entries.
bool parseLogLine(const QString &line, LogLine *out);
int levelRank(QChar level); // V 0 … F 5
// The entry passes the minimum level and contains the text (in its tag or message, any case).
bool matches(const LogLine &line, QChar minimumLevel, const QString &text);

} // namespace Adb
