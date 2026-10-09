#include "debug/LaunchConfig.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

namespace LaunchConfig {

namespace {

QString osKey()
{
#if defined(Q_OS_WIN)
	return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
	return QStringLiteral("osx");
#else
	return QStringLiteral("linux");
#endif
}

QJsonValue substituteValue(const QJsonValue &value, const Tasks::Context &context)
{
	if (value.isString()) {
		return Tasks::substitute(value.toString(), context);
	}
	if (value.isArray()) {
		QJsonArray out;
		for (const QJsonValue &item : value.toArray()) {
			out.append(substituteValue(item, context));
		}
		return out;
	}
	if (value.isObject()) {
		return substitute(value.toObject(), context);
	}
	return value;
}

} // namespace

QString filePath(const QString &root)
{
	return root + QStringLiteral("/.vscode/launch.json");
}

QList<Configuration> load(const QString &root, QString *error)
{
	QList<Configuration> out;
	QFile f(filePath(root));
	if (root.isEmpty() || !f.open(QIODevice::ReadOnly)) {
		return out;
	}
	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson(Tasks::stripJsonc(f.readAll()), &parseError);
	if (parseError.error != QJsonParseError::NoError) {
		if (error) {
			*error = parseError.errorString();
		}
		return out;
	}
	for (const QJsonValue &v : doc.object().value(QStringLiteral("configurations")).toArray()) {
		QJsonObject raw = v.toObject();
		// Per-OS overrides ("windows": { … }, "osx", "linux") win over the shared fields.
		const QJsonObject os = raw.value(osKey()).toObject();
		for (auto it = os.constBegin(); it != os.constEnd(); ++it) {
			raw.insert(it.key(), it.value());
		}
		Configuration c;
		c.name = raw.value(QStringLiteral("name")).toString();
		c.type = raw.value(QStringLiteral("type")).toString();
		c.request = raw.value(QStringLiteral("request")).toString(QStringLiteral("launch"));
		c.raw = raw;
		if (!c.name.isEmpty() && !c.type.isEmpty()) {
			out << c;
		}
	}
	return out;
}

const Configuration *find(const QList<Configuration> &configurations, const QString &name)
{
	for (const Configuration &c : configurations) {
		if (c.name == name) {
			return &c;
		}
	}
	return nullptr;
}

QJsonObject substitute(const QJsonObject &configuration, const Tasks::Context &context)
{
	QJsonObject out;
	for (auto it = configuration.constBegin(); it != configuration.constEnd(); ++it) {
		out.insert(it.key(), substituteValue(it.value(), context));
	}
	return out;
}

QString adapterFor(const QString &type)
{
	if (type == QLatin1String("python") || type == QLatin1String("debugpy")) {
		return QStringLiteral("debugpy");
	}
	if (type == QLatin1String("lldb") || type == QLatin1String("lldb-dap") || type == QLatin1String("cppdbg") || type == QLatin1String("gdb")
		|| type == QLatin1String("codelldb") || type == QLatin1String("cppvsdbg")) {
		return QStringLiteral("native");
	}
	if (type == QLatin1String("coreclr")) {
		return QStringLiteral("netcoredbg");
	}
	return QString();
}

QJsonObject requestArguments(const QJsonObject &configuration, const QString &nativeDebugger)
{
	QJsonObject args = configuration;
	for (const char *key : { "name", "type", "request", "preLaunchTask", "postDebugTask", "presentation", "internalConsoleOptions", "windows", "osx",
			 "linux", "MIMode", "miDebuggerPath", "setupCommands", "externalConsole", "serverReadyAction" }) {
		args.remove(QString::fromLatin1(key));
	}
	if (nativeDebugger.isEmpty()) {
		return args;
	}
	// VS Code's C++ extension writes "environment": [{ "name", "value" }] and "stopAtEntry".
	QJsonObject env = args.value(QStringLiteral("env")).toObject();
	for (const QJsonValue &v : args.take(QStringLiteral("environment")).toArray()) {
		env.insert(v.toObject().value(QStringLiteral("name")).toString(), v.toObject().value(QStringLiteral("value")).toString());
	}
	if (args.contains(QStringLiteral("stopAtEntry"))) {
		args.insert(QStringLiteral("stopOnEntry"), args.take(QStringLiteral("stopAtEntry")));
	}
	if (nativeDebugger == QLatin1String("gdb")) {
		// GDB's DAP mode takes the environment as an object and names the entry stop differently.
		if (!env.isEmpty()) {
			args.insert(QStringLiteral("env"), env);
		}
		if (args.contains(QStringLiteral("stopOnEntry"))) {
			args.insert(QStringLiteral("stopAtBeginningOfMainSubprogram"), args.take(QStringLiteral("stopOnEntry")));
		}
	} else if (!env.isEmpty()) {
		// lldb-dap takes "NAME=value" strings.
		QJsonArray list;
		for (auto it = env.constBegin(); it != env.constEnd(); ++it) {
			list.append(it.key() + QLatin1Char('=') + it.value().toString());
		}
		args.insert(QStringLiteral("env"), list);
	}
	return args;
}

QByteArray templateJson(const QString &languageId)
{
	QJsonObject config;
	if (languageId == QLatin1String("c") || languageId == QLatin1String("cpp") || languageId == QLatin1String("rust")
		|| languageId == QLatin1String("swift") || languageId == QLatin1String("zig")) {
		config = QJsonObject {
			{ "name", "Debug program" },
			{ "type", "lldb-dap" },
			{ "request", "launch" },
			{ "program", "${workspaceFolder}/build/app" },
			{ "args", QJsonArray() },
			{ "cwd", "${workspaceFolder}" },
			{ "stopOnEntry", false },
		};
	} else if (languageId == QLatin1String("csharp")) {
		config = QJsonObject {
			{ "name", ".NET: Launch" },
			{ "type", "coreclr" },
			{ "request", "launch" },
			{ "program", "${workspaceFolder}/bin/Debug/net8.0/${workspaceFolderBasename}.dll" },
			{ "args", QJsonArray() },
			{ "cwd", "${workspaceFolder}" },
			{ "stopAtEntry", false },
		};
	} else {
		config = QJsonObject {
			{ "name", "Python: Current File" },
			{ "type", "debugpy" },
			{ "request", "launch" },
			{ "program", "${file}" },
			{ "args", QJsonArray() },
			{ "cwd", "${workspaceFolder}" },
			{ "justMyCode", true },
		};
	}
	const QJsonObject root { { "version", "0.2.0" }, { "configurations", QJsonArray { config } } };
	return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

} // namespace LaunchConfig
