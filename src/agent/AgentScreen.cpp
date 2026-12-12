#include "agent/AgentScreen.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QPointer>
#include <QProcess>
#include <QSaveFile>
#include <QTimer>

namespace {

QPointer<QProcess> g_process;
QPointer<QLocalSocket> g_socket;
QByteArray g_stderr; // what the driven RYTE printed since the last step
int g_step = 0;

QJsonObject schema(const QJsonObject &properties, const QStringList &required = {})
{
	QJsonObject s { { QStringLiteral("type"), QStringLiteral("object") }, { QStringLiteral("properties"), properties } };
	if (!required.isEmpty()) s.insert(QStringLiteral("required"), QJsonArray::fromStringList(required));
	return s;
}

QJsonObject field(const char *type, const QString &description)
{
	return { { QStringLiteral("type"), QString::fromLatin1(type) }, { QStringLiteral("description"), description } };
}

void log(const QString &text, int x, int y, bool error)
{
	QFile f(AgentScreen::folder() + QStringLiteral("/actions.jsonl"));
	if (f.open(QIODevice::Append)) {
		QJsonObject o { { QStringLiteral("t"), QDateTime::currentMSecsSinceEpoch() }, { QStringLiteral("action"), text } };
		if (x >= 0) {
			o.insert(QStringLiteral("x"), x);
			o.insert(QStringLiteral("y"), y);
		}
		if (error) o.insert(QStringLiteral("error"), true);
		f.write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n');
	}
}

// Waits for `ready` while events keep flowing (the GUI stays alive in RYTE; ryte-mcp has a QCoreApplication).
template<typename Ready>
bool waitFor(Ready ready, int ms)
{
	QEventLoop loop;
	QTimer tick;
	QObject::connect(&tick, &QTimer::timeout, &loop, [&] {
		if (ready()) loop.quit();
	});
	QTimer::singleShot(ms, &loop, &QEventLoop::quit);
	tick.start(20);
	if (!ready()) loop.exec();
	return ready();
}

AgentScreen::Result failure(const QString &text)
{
	return { text, QString(), true };
}

// Sends one driver line; the answer carries the new frame, which is kept as step-N.jpg for the chat.
AgentScreen::Result step(const QString &line, const QString &shown, int x = -1, int y = -1)
{
	if (!AgentScreen::running()) {
		return failure(QStringLiteral("The AI's RYTE is not running. Start it with app_start."));
	}
	g_stderr.clear();
	g_socket->write(line.toUtf8() + '\n');
	g_socket->flush();
	if (!waitFor([] { return !g_socket || g_socket->canReadLine() || !AgentScreen::running(); }, 20000) || !g_socket || !g_socket->canReadLine()) {
		log(shown, x, y, true);
		const QString said = QString::fromUtf8(g_stderr).right(1500);
		return failure(AgentScreen::running() ? QStringLiteral("No answer from the AI's RYTE within 20 s.")
											  : QStringLiteral("The AI's RYTE quit.%1").arg(said.isEmpty() ? QString() : QStringLiteral(" It said:\n") + said));
	}
	const QJsonObject reply = QJsonDocument::fromJson(g_socket->readLine()).object();
	log(shown, x, y, false);
	AgentScreen::Result r;
	QStringList lines;
	// the driver's own remarks (unknown command, focus, text), without the echo of the line
	for (const QString &said : QString::fromUtf8(g_stderr).split(QLatin1Char('\n'))) {
		if (said.startsWith(QLatin1String("[test] ")) && said.mid(7) != line) lines << said.mid(7);
	}
	r.text = QStringLiteral("Done: %1. The picture is %2×%3; coordinates are its pixels.").arg(shown).arg(reply.value(QStringLiteral("width")).toInt()).arg(reply.value(QStringLiteral("height")).toInt());
	const QJsonArray windows = reply.value(QStringLiteral("windows")).toArray();
	if (!windows.isEmpty()) {
		QStringList names;
		for (const QJsonValue &w : windows) names << w.toString();
		r.text += QStringLiteral("\nAlso open: ") + names.join(QStringLiteral(", "));
	}
	if (!lines.isEmpty()) r.text += QStringLiteral("\nRYTE said: ") + lines.join(QLatin1Char('\n')).left(2000);
	const QString frame = reply.value(QStringLiteral("frame")).toString();
	if (!frame.isEmpty()) {
		const QString kept = AgentScreen::folder() + QStringLiteral("/step-%1.jpg").arg(++g_step);
		QFile::remove(kept);
		if (QFile::copy(frame, kept)) r.image = kept;
		QFile::remove(AgentScreen::folder() + QStringLiteral("/step-%1.jpg").arg(g_step - 30)); // shortcut: keeps the last 30 pictures for the chat
	}
	return r;
}

int number(const QJsonObject &args, const char *key, int fallback = 0)
{
	return args.value(QLatin1String(key)).toInt(fallback);
}

void writeSession(qint64 pid, const QString &app, const QString &folder, const QString &kind)
{
	QSaveFile session(AgentScreen::folder() + QStringLiteral("/session.json"));
	if (session.open(QIODevice::WriteOnly)) {
		session.write(QJsonDocument(QJsonObject { { QStringLiteral("pid"), pid }, { QStringLiteral("app"), app }, { QStringLiteral("folder"), folder },
										{ QStringLiteral("kind"), kind }, { QStringLiteral("started"), QDateTime::currentMSecsSinceEpoch() } })
				.toJson());
		session.commit();
	}
}

void clearFolder()
{
	QDir().mkpath(AgentScreen::folder());
	for (const QString &old : QDir(AgentScreen::folder()).entryList(QDir::Files)) QFile::remove(AgentScreen::folder() + QLatin1Char('/') + old);
	g_step = 0;
}

// win_ tools run in RYTE (AgentDisplay keeps the invisible screen and has the user's permissions): ryte-mcp hands them over a local socket.
AgentScreen::Result forward(const QString &tool, const QJsonObject &args)
{
	QLocalSocket socket;
	socket.connectToServer(QStringLiteral("ryte-agent-display-") + qEnvironmentVariable("USER"));
	if (!socket.waitForConnected(3000)) {
		return failure(QStringLiteral("Starting and playing programs runs inside RYTE: ask the user to open RYTE, then try again."));
	}
	socket.write(QJsonDocument(QJsonObject { { QStringLiteral("tool"), tool }, { QStringLiteral("args"), args } }).toJson(QJsonDocument::Compact) + '\n');
	socket.flush();
	const int ms = 180 * 1000; // win_start waits up to 120 s
	if (!waitFor([&socket] { return socket.canReadLine() || socket.state() != QLocalSocket::ConnectedState; }, ms) || !socket.canReadLine()) {
		return failure(QStringLiteral("RYTE did not answer the %1 call.").arg(tool));
	}
	const QJsonObject o = QJsonDocument::fromJson(socket.readLine()).object();
	return { o.value(QStringLiteral("text")).toString(), o.value(QStringLiteral("image")).toString(), o.value(QStringLiteral("error")).toBool() };
}

} // namespace

namespace AgentScreen {

void record(const QString &shown, int x, int y, bool error)
{
	log(shown, x, y, error);
}

void beginSession(qint64 pid, const QString &app, const QString &openFolder, const QString &kind)
{
	clearFolder();
	writeSession(pid, app, openFolder, kind);
}

void endSession()
{
	QFile::remove(folder() + QStringLiteral("/session.json"));
}

QString keepFrame(const QImage &image)
{
	QSaveFile frame(folder() + QStringLiteral("/frame.jpg"));
	if (!frame.open(QIODevice::WriteOnly) || !image.save(&frame, "JPG", 82) || !frame.commit()) return {};
	const QString kept = folder() + QStringLiteral("/step-%1.jpg").arg(++g_step);
	QFile::remove(kept);
	QFile::remove(folder() + QStringLiteral("/step-%1.jpg").arg(g_step - 30));
	return QFile::copy(folder() + QStringLiteral("/frame.jpg"), kept) ? kept : QString();
}

QString folder()
{
	return QDir::tempPath() + QStringLiteral("/ryte-agent-screen");
}

QJsonArray definitions()
{
	const QJsonObject xy { { QStringLiteral("x"), field("integer", QStringLiteral("Pixels from the left of the picture")) },
		{ QStringLiteral("y"), field("integer", QStringLiteral("Pixels from the top of the picture")) } };
	QJsonObject click = xy;
	click.insert(QStringLiteral("button"), QJsonObject { { QStringLiteral("type"), QStringLiteral("string") }, { QStringLiteral("enum"), QJsonArray { QStringLiteral("left"), QStringLiteral("right"), QStringLiteral("double") } } });
	QJsonObject scroll = xy;
	scroll.insert(QStringLiteral("notches"), field("integer", QStringLiteral("Wheel notches; positive scrolls down, negative up")));
	QJsonObject drag = xy;
	drag.insert(QStringLiteral("x2"), field("integer", QStringLiteral("Where to let go, from the left")));
	drag.insert(QStringLiteral("y2"), field("integer", QStringLiteral("Where to let go, from the top")));
	const auto tool = [](const QString &name, const QString &description, const QJsonObject &input) {
		return QJsonObject { { QStringLiteral("name"), name }, { QStringLiteral("description"), description }, { QStringLiteral("inputSchema"), input } };
	};
	return {
		tool(QStringLiteral("app_start"),
			QStringLiteral("Start your own hidden copy of RYTE to test features like a user would: look at it, click, type. It has its own settings and "
						   "never touches the user's windows; the user watches it in RYTE's AI Screen tab. Returns a picture. Observe, act, then check the "
						   "picture again. `app` is a RYTE executable (default: this RYTE; use a fresh build to test changes), `folder` opens a project."),
			schema({ { QStringLiteral("app"), field("string", QStringLiteral("Path to the RYTE executable to run")) },
				{ QStringLiteral("folder"), field("string", QStringLiteral("Folder or file to open")) },
				{ QStringLiteral("width"), field("integer", QStringLiteral("Window width, default 1280")) },
				{ QStringLiteral("height"), field("integer", QStringLiteral("Window height, default 800")) } })),
		tool(QStringLiteral("app_screenshot"), QStringLiteral("A fresh picture of your RYTE."), schema({})),
		tool(QStringLiteral("app_click"), QStringLiteral("Click at a point of the picture (left by default; right opens context menus; double)."), schema(click, { QStringLiteral("x"), QStringLiteral("y") })),
		tool(QStringLiteral("app_type"), QStringLiteral("Type text into the focused field (click it first). \\n presses Return."),
			schema({ { QStringLiteral("text"), field("string", QStringLiteral("The text")) } }, { QStringLiteral("text") })),
		tool(QStringLiteral("app_key"), QStringLiteral("Press keys, e.g. \"Ctrl+S\", \"Escape\", \"Ctrl+Shift+P\" (Ctrl is Command on macOS)."),
			schema({ { QStringLiteral("keys"), field("string", QStringLiteral("A key sequence")) } }, { QStringLiteral("keys") })),
		tool(QStringLiteral("app_scroll"), QStringLiteral("Turn the mouse wheel over a point."), schema(scroll, { QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("notches") })),
		tool(QStringLiteral("app_drag"), QStringLiteral("Press at (x, y), move to (x2, y2) and let go."),
			schema(drag, { QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("x2"), QStringLiteral("y2") })),
		tool(QStringLiteral("app_command"), QStringLiteral("Run a RYTE command by its English menu name, e.g. \"Save\", \"Dev Studio: New Flow\"."),
			schema({ { QStringLiteral("id"), field("string", QStringLiteral("The command")) } }, { QStringLiteral("id") })),
		tool(QStringLiteral("app_open"), QStringLiteral("Open a file or folder in your RYTE."),
			schema({ { QStringLiteral("path"), field("string", QStringLiteral("Absolute path")) } }, { QStringLiteral("path") })),
		tool(QStringLiteral("app_wait"), QStringLiteral("Wait (up to 10 s) for something to finish, then take a picture."),
			schema({ { QStringLiteral("ms"), field("integer", QStringLiteral("Milliseconds")) } }, { QStringLiteral("ms") })),
		tool(QStringLiteral("app_stop"), QStringLiteral("Close your RYTE when the test is done."), schema({})),
		tool(QStringLiteral("win_start"),
			QStringLiteral("Start a program with a window to play or test it like a user: give `app` (a .app or executable path) or "
						   "`command` (e.g. \"./build/game\"), run in `cwd`. RYTE puts its window on an invisible screen, so the user's screen "
						   "and mouse stay untouched. Waits `wait_s` seconds (default 5) and returns a picture of the window; then look, click, "
						   "press and hold keys, and look again. The user watches in RYTE's AI Screen tab. Never start windowed programs any other way."),
			schema({ { QStringLiteral("app"), field("string", QStringLiteral("A .app bundle or an executable")) },
				{ QStringLiteral("command"), field("string", QStringLiteral("A shell command that runs the program")) },
				{ QStringLiteral("cwd"), field("string", QStringLiteral("Folder to run it in")) },
				{ QStringLiteral("wait_s"), field("integer", QStringLiteral("Seconds before the first picture, default 5")) } })),
		tool(QStringLiteral("win_screenshot"), QStringLiteral("A fresh picture of the program's window."), schema({})),
		tool(QStringLiteral("win_click"), QStringLiteral("Click at a point of the window's picture (left by default; right; double)."), schema(click, { QStringLiteral("x"), QStringLiteral("y") })),
		tool(QStringLiteral("win_type"), QStringLiteral("Type text in the program. \\n presses Return."),
			schema({ { QStringLiteral("text"), field("string", QStringLiteral("The text")) } }, { QStringLiteral("text") })),
		tool(QStringLiteral("win_key"),
			QStringLiteral("Press a key in the program, e.g. \"Space\", \"Left\", \"W\", \"Return\", \"Cmd+Q\". For games, `hold_ms` holds it down (up to 5000) to move or charge."),
			schema({ { QStringLiteral("keys"), field("string", QStringLiteral("A key, optionally with Cmd/Ctrl/Alt/Shift+")) },
					   { QStringLiteral("hold_ms"), field("integer", QStringLiteral("How long to hold the key, default 60")) } },
				{ QStringLiteral("keys") })),
		tool(QStringLiteral("win_scroll"), QStringLiteral("Turn the mouse wheel over a point of the window."), schema(scroll, { QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("notches") })),
		tool(QStringLiteral("win_drag"), QStringLiteral("Press at (x, y) in the window, move to (x2, y2) and let go."),
			schema(drag, { QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("x2"), QStringLiteral("y2") })),
		tool(QStringLiteral("win_wait"), QStringLiteral("Wait (up to 10 s) while the program runs, then take a picture."),
			schema({ { QStringLiteral("ms"), field("integer", QStringLiteral("Milliseconds")) } }, { QStringLiteral("ms") })),
		tool(QStringLiteral("win_stop"), QStringLiteral("Quit the program started with win_start."), schema({})),
	};
}

bool handles(const QString &tool)
{
	return tool.startsWith(QLatin1String("app_")) || tool.startsWith(QLatin1String("win_"));
}

bool running()
{
	return g_process && g_process->state() != QProcess::NotRunning && g_socket && g_socket->state() == QLocalSocket::ConnectedState;
}

void stop()
{
	if (g_socket) {
		g_socket->abort();
		delete g_socket;
	}
	if (g_process) {
		g_process->terminate();
		if (!g_process->waitForFinished(3000)) g_process->kill();
		delete g_process;
	}
	QFile::remove(folder() + QStringLiteral("/session.json"));
}

Result call(const QString &tool, const QJsonObject &args, const QString &defaultApp)
{
	if (tool.startsWith(QLatin1String("win_"))) return forward(tool, args);
	if (tool == QLatin1String("app_start")) {
		if (g_socket) g_socket->abort();
		delete g_socket;
		if (g_process) {
			g_process->terminate();
			if (!g_process->waitForFinished(3000)) g_process->kill();
			delete g_process;
		}
		const QString app = args.value(QStringLiteral("app")).toString(defaultApp);
		if (!QFileInfo(app).isExecutable()) {
			return failure(QStringLiteral("%1 is not a RYTE executable.").arg(app));
		}
		clearFolder();
		const QString socketName = QStringLiteral("ryte-agent-%1").arg(QCoreApplication::applicationPid());
		auto *process = new QProcess;
		QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
		env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen")); // nothing on the user's screen, no focus taken
		env.insert(QStringLiteral("RYTE_AGENT_DRIVER"), socketName);
		env.insert(QStringLiteral("RYTE_AGENT_FRAMES"), folder());
		env.remove(QStringLiteral("RYTE_TEST_SCRIPT"));
		process->setProcessEnvironment(env);
		process->setStandardOutputFile(QProcess::nullDevice());
		QObject::connect(process, &QProcess::readyReadStandardError, process, [process] { g_stderr += process->readAllStandardError(); });
		process->start(app, {});
		if (!process->waitForStarted(10000)) {
			const QString why = process->errorString();
			delete process;
			return failure(QStringLiteral("Could not start %1: %2").arg(app, why));
		}
		g_process = process;
		auto *socket = new QLocalSocket;
		// RYTE needs a few seconds before its driver listens
		waitFor([socket, process] {
			if (socket->state() == QLocalSocket::UnconnectedState) socket->connectToServer(QStringLiteral("ryte-agent-%1").arg(QCoreApplication::applicationPid()));
			return socket->state() == QLocalSocket::ConnectedState || process->state() == QProcess::NotRunning;
		}, 45000);
		if (socket->state() != QLocalSocket::ConnectedState) {
			delete socket;
			const QString said = QString::fromUtf8(g_stderr).right(1500);
			stop();
			return failure(QStringLiteral("%1 did not offer the agent driver (is it a RYTE build from this version?).%2").arg(app, said.isEmpty() ? QString() : QStringLiteral(" It said:\n") + said));
		}
		g_socket = socket;
		const QString open = args.value(QStringLiteral("folder")).toString();
		writeSession(process->processId(), app, open, QStringLiteral("ryte"));
		const int width = qBound(400, number(args, "width", 1280), 2560);
		const int height = qBound(300, number(args, "height", 800), 1600);
		step(QStringLiteral("size %1 %2").arg(width).arg(height), QStringLiteral("start RYTE at %1×%2").arg(width).arg(height));
		if (!open.isEmpty()) {
			step(QStringLiteral("open ") + open, QStringLiteral("open ") + QFileInfo(open).fileName());
			waitFor([] { return false; }, 1500); // the folder's files load
		}
		return step(QStringLiteral("mark"), QStringLiteral("look"));
	}
	if (tool == QLatin1String("app_stop")) {
		const bool was = running();
		log(QStringLiteral("stop"), -1, -1, false);
		stop();
		return { was ? QStringLiteral("Your RYTE is closed.") : QStringLiteral("It was not running."), QString(), false };
	}
	const int x = number(args, "x"), y = number(args, "y");
	if (tool == QLatin1String("app_screenshot")) return step(QStringLiteral("mark"), QStringLiteral("look"));
	if (tool == QLatin1String("app_click")) {
		const QString button = args.value(QStringLiteral("button")).toString();
		const QString cmd = button == QLatin1String("right") ? QStringLiteral("rightclick") : button == QLatin1String("double") ? QStringLiteral("dblclick") : QStringLiteral("click");
		return step(QStringLiteral("%1 %2 %3").arg(cmd).arg(x).arg(y), QStringLiteral("%1 at %2, %3").arg(cmd).arg(x).arg(y), x, y);
	}
	if (tool == QLatin1String("app_type")) {
		const QString text = args.value(QStringLiteral("text")).toString();
		return step(QStringLiteral("type ") + QString(text).replace(QLatin1Char('\n'), QStringLiteral("\\n")).replace(QLatin1Char('\t'), QStringLiteral("\\t")),
			QStringLiteral("type \"%1\"").arg(text.left(60)));
	}
	if (tool == QLatin1String("app_key")) return step(QStringLiteral("keys ") + args.value(QStringLiteral("keys")).toString(), QStringLiteral("press ") + args.value(QStringLiteral("keys")).toString());
	if (tool == QLatin1String("app_scroll")) {
		const int notches = number(args, "notches");
		return step(QStringLiteral("wheel %1 %2 %3").arg(x).arg(y).arg(-120 * notches), QStringLiteral("scroll %1 at %2, %3").arg(notches).arg(x).arg(y), x, y);
	}
	if (tool == QLatin1String("app_drag")) {
		const int x2 = number(args, "x2"), y2 = number(args, "y2");
		return step(QStringLiteral("drag %1 %2 %3 %4").arg(x).arg(y).arg(x2).arg(y2), QStringLiteral("drag %1, %2 → %3, %4").arg(x).arg(y).arg(x2).arg(y2), x2, y2);
	}
	if (tool == QLatin1String("app_command")) return step(QStringLiteral("command ") + args.value(QStringLiteral("id")).toString(), QStringLiteral("command ") + args.value(QStringLiteral("id")).toString());
	if (tool == QLatin1String("app_open")) return step(QStringLiteral("open ") + args.value(QStringLiteral("path")).toString(), QStringLiteral("open ") + QFileInfo(args.value(QStringLiteral("path")).toString()).fileName());
	if (tool == QLatin1String("app_wait")) {
		const int ms = qBound(0, number(args, "ms"), 10000);
		waitFor([] { return false; }, ms);
		return step(QStringLiteral("mark"), QStringLiteral("wait %1 ms").arg(ms));
	}
	return failure(QStringLiteral("No tool named %1").arg(tool));
}

QList<Action> readActions(const QString &path)
{
	QList<Action> out;
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) return out;
	for (const QByteArray &line : f.readAll().split('\n')) {
		const QJsonObject o = QJsonDocument::fromJson(line).object();
		if (o.isEmpty()) continue;
		Action a;
		a.time = qint64(o.value(QStringLiteral("t")).toDouble());
		a.text = o.value(QStringLiteral("action")).toString();
		a.x = o.value(QStringLiteral("x")).toInt(-1);
		a.y = o.value(QStringLiteral("y")).toInt(-1);
		a.error = o.value(QStringLiteral("error")).toBool();
		out << a;
	}
	return out;
}

}
