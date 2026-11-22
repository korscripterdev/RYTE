#include "android/Adb.h"

#include "core/Env.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QVersionNumber>

namespace Adb {

namespace {

QStringList sdkRoots()
{
	QStringList roots { qEnvironmentVariable("ANDROID_HOME"), qEnvironmentVariable("ANDROID_SDK_ROOT") };
	if (Env::isMac()) {
		roots << QDir::homePath() + QStringLiteral("/Library/Android/sdk");
	} else if (Env::isWindows()) {
		roots << qEnvironmentVariable("LOCALAPPDATA") + QStringLiteral("/Android/Sdk");
	} else {
		roots << QDir::homePath() + QStringLiteral("/Android/Sdk");
	}
	roots.removeAll(QString());
	return roots;
}

} // namespace

QString findAdb()
{
	const QString onPath = Env::findTool(QStringLiteral("adb"));
	if (!onPath.isEmpty()) {
		return onPath;
	}
	const QString exe = Env::isWindows() ? QStringLiteral("adb.exe") : QStringLiteral("adb");
	for (const QString &root : sdkRoots()) {
		const QString candidate = QDir(root).filePath(QStringLiteral("platform-tools/") + exe);
		if (QFileInfo(candidate).isExecutable()) {
			return candidate;
		}
	}
	return QString();
}

QString findBuildTool(const QString &name)
{
	const QString onPath = Env::findTool(name);
	if (!onPath.isEmpty()) {
		return onPath;
	}
	for (const QString &root : sdkRoots()) {
		QStringList versions = QDir(QDir(root).filePath(QStringLiteral("build-tools"))).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
		std::sort(versions.begin(), versions.end(), [](const QString &a, const QString &b) { return QVersionNumber::fromString(a) > QVersionNumber::fromString(b); });
		for (const QString &v : std::as_const(versions)) {
			for (const QString &file : { name, name + QStringLiteral(".exe"), name + QStringLiteral(".bat") }) {
				const QString candidate = QDir(root).filePath(QStringLiteral("build-tools/%1/%2").arg(v, file));
				if (QFileInfo(candidate).isFile()) {
					return candidate;
				}
			}
		}
	}
	return QString();
}

QList<Device> parseDevices(const QString &output)
{
	QList<Device> out;
	for (const QString &raw : output.split(QLatin1Char('\n'))) {
		const QString line = raw.trimmed();
		if (line.isEmpty() || line.startsWith(QLatin1String("List of devices")) || line.startsWith(QLatin1Char('*'))) {
			continue;
		}
		const QStringList parts = line.split(QRegularExpression(QStringLiteral("\\s+")));
		if (parts.size() < 2) {
			continue;
		}
		Device d { parts.at(0), parts.at(1), {}, {} };
		for (const QString &p : parts.mid(2)) {
			if (p.startsWith(QLatin1String("model:"))) {
				d.model = p.mid(6).replace(QLatin1Char('_'), QLatin1Char(' '));
			} else if (p.startsWith(QLatin1String("product:"))) {
				d.product = p.mid(8);
			}
		}
		out << d;
	}
	return out;
}

bool parseLogLine(const QString &line, LogLine *out)
{
	// "11-21 10:12:01.234  1234  1250 I ActivityManager: Start proc …"
	static const QRegularExpression re(QStringLiteral(R"(^(\d\d-\d\d\s+\d\d:\d\d:\d\d\.\d+)\s+(\d+)\s+(\d+)\s+([VDIWEFA])\s+(.*?)\s*:\s(.*)$)"));
	const QRegularExpressionMatch m = re.match(line);
	if (!m.hasMatch()) {
		return false;
	}
	*out = LogLine { m.captured(1), m.captured(2).toInt(), m.captured(3).toInt(), m.captured(4).at(0), m.captured(5), m.captured(6) };
	return true;
}

int levelRank(QChar level)
{
	return int(QStringLiteral("VDIWEF").indexOf(level == QLatin1Char('A') ? QLatin1Char('F') : level));
}

bool matches(const LogLine &line, QChar minimumLevel, const QString &text)
{
	if (levelRank(line.level) < levelRank(minimumLevel)) {
		return false;
	}
	return text.isEmpty() || line.tag.contains(text, Qt::CaseInsensitive) || line.message.contains(text, Qt::CaseInsensitive);
}

} // namespace Adb
