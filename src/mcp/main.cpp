// ryte-mcp: RYTE's window-free tools (AiRyteTools::definitions) as an MCP server on stdin /
// stdout, so command-line agents use the same tools as RYTE's AI chat:
//   claude mcp add ryte -- /path/to/ryte-mcp
// Files are read only inside the folder it was started in (or --root <folder>).
#include "agent/AgentScreen.h"
#include "ai/AiRyteTools.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>

#include <cstdio>
#include <iostream>
#include <string>

namespace {

QString g_root;

void send(const QJsonObject &msg)
{
	const QByteArray line = QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n';
	std::fwrite(line.constData(), 1, size_t(line.size()), stdout);
	std::fflush(stdout);
}

QJsonObject reply(const QJsonValue &id, const QJsonObject &result)
{
	return { { QStringLiteral("jsonrpc"), QStringLiteral("2.0") }, { QStringLiteral("id"), id }, { QStringLiteral("result"), result } };
}

QJsonObject failure(const QJsonValue &id, int code, const QString &message)
{
	return { { QStringLiteral("jsonrpc"), QStringLiteral("2.0") }, { QStringLiteral("id"), id },
		{ QStringLiteral("error"), QJsonObject { { QStringLiteral("code"), code }, { QStringLiteral("message"), message } } } };
}

QJsonObject callTool(const QJsonObject &params)
{
	const QString name = params.value(QStringLiteral("name")).toString();
	const QJsonObject args = params.value(QStringLiteral("arguments")).toObject();
	if (AgentScreen::handles(name)) {
		// the RYTE next to ryte-mcp (RYTE.app/Contents/MacOS, or the same bin folder)
#ifdef Q_OS_WIN
		const QString app = QCoreApplication::applicationDirPath() + QStringLiteral("/RYTE.exe");
#else
		const QString app = QCoreApplication::applicationDirPath() + QStringLiteral("/RYTE");
#endif
		const AgentScreen::Result r = AgentScreen::call(name, args, app);
		QJsonArray content { QJsonObject { { QStringLiteral("type"), QStringLiteral("text") }, { QStringLiteral("text"), r.text } } };
		QFile image(r.image);
		if (!r.image.isEmpty() && image.open(QIODevice::ReadOnly)) {
			content.append(QJsonObject { { QStringLiteral("type"), QStringLiteral("image") }, { QStringLiteral("data"), QString::fromLatin1(image.readAll().toBase64()) },
				{ QStringLiteral("mimeType"), QStringLiteral("image/jpeg") } });
		}
		return { { QStringLiteral("content"), content }, { QStringLiteral("isError"), r.error } };
	}
	QString path, out, error;
	if (args.contains(QStringLiteral("path"))) {
		const QString given = args.value(QStringLiteral("path")).toString();
		path = QDir::cleanPath(QDir::isAbsolutePath(given) ? given : QDir(g_root).filePath(given));
		if (path != g_root && !path.startsWith(g_root + QLatin1Char('/'))) {
			error = QStringLiteral("%1 is outside %2, the folder ryte-mcp may read").arg(path, g_root);
		}
	}
	if (error.isEmpty() && !AiRyteTools::run(name, args, path, &out, &error)) {
		error = QStringLiteral("No tool named %1").arg(name);
	}
	return { { QStringLiteral("content"), QJsonArray { QJsonObject { { QStringLiteral("type"), QStringLiteral("text") }, { QStringLiteral("text"), error.isEmpty() ? out : error } } } },
		{ QStringLiteral("isError"), !error.isEmpty() } };
}

} // namespace

int main(int argc, char *argv[])
{
	QCoreApplication app(argc, argv);
	QCoreApplication::setApplicationName(QStringLiteral("RYTE"));
	QCoreApplication::setOrganizationName(QStringLiteral("korscripterdev"));
	const QStringList args = QCoreApplication::arguments();
	const int r = int(args.indexOf(QStringLiteral("--root")));
	g_root = QDir::cleanPath(QDir(r > 0 && r + 1 < args.size() ? args.at(r + 1) : QDir::currentPath()).absolutePath());

	std::string line;
	while (std::getline(std::cin, line)) {
		const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(line));
		if (!doc.isObject()) {
			continue;
		}
		const QJsonObject msg = doc.object();
		const QString method = msg.value(QStringLiteral("method")).toString();
		const QJsonValue id = msg.value(QStringLiteral("id"));
		if (!msg.contains(QStringLiteral("id"))) {
			continue; // notifications (initialized, cancelled) need no answer
		}
		if (method == QLatin1String("initialize")) {
			const QString version = msg.value(QStringLiteral("params")).toObject().value(QStringLiteral("protocolVersion")).toString(QStringLiteral("2025-06-18"));
			send(reply(id, { { QStringLiteral("protocolVersion"), version },
							   { QStringLiteral("capabilities"), QJsonObject { { QStringLiteral("tools"), QJsonObject() } } },
							   { QStringLiteral("serverInfo"), QJsonObject { { QStringLiteral("name"), QStringLiteral("ryte") }, { QStringLiteral("version"), QStringLiteral(RYTE_VERSION) } } } }));
		} else if (method == QLatin1String("tools/list")) {
			QJsonArray tools = AiRyteTools::definitions();
			for (const QJsonValue &t : AgentScreen::definitions()) tools.append(t);
			send(reply(id, { { QStringLiteral("tools"), tools } }));
		} else if (method == QLatin1String("tools/call")) {
			send(reply(id, callTool(msg.value(QStringLiteral("params")).toObject())));
		} else if (method == QLatin1String("ping")) {
			send(reply(id, {}));
		} else {
			send(failure(id, -32601, QStringLiteral("Unknown method %1").arg(method)));
		}
	}
	AgentScreen::stop(); // the agent left: its RYTE goes too
	return 0;
}
