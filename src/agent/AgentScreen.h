#pragma once

#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

// The AI's own RYTE: a second, hidden RYTE (offscreen, its own settings) that an AI agent starts,
// looks at and clicks through to test what it built, while the user watches in the AI Screen tab.
// The tools are shared by RYTE's AI chat and ryte-mcp. Only RYTE builds can be driven: they carry
// the agent driver (TestDriver, RYTE_AGENT_DRIVER).
//
// The win_ tools do the same for any program the AI builds (AgentDisplay): its window goes to an invisible
// screen, so the user's screen and mouse are not involved. ryte-mcp forwards them to RYTE.
//
// Everything a session shows lands in folder(): session.json (pid, app, folder), frame.jpg (the
// latest picture) and actions.jsonl (one line per action), so the viewer works for any process.
namespace AgentScreen {

QString folder();
QJsonArray definitions(); // MCP-style { name, description, inputSchema }
bool handles(const QString &tool);

struct Result {
	QString text;
	QString image; // a JPEG of the window after the action, empty when there is none
	bool error = false;
};
// `app` is used when the call names none: the RYTE executable to drive. Blocks (with an event loop) until the step is done.
Result call(const QString &tool, const QJsonObject &args, const QString &app);
bool running();
void stop();

// For other drivers of the viewer (AgentDisplay): one logged action, a new session, the end of it, a picture.
void record(const QString &shown, int x, int y, bool error);
void beginSession(qint64 pid, const QString &app, const QString &openFolder, const QString &kind);
void endSession();
QString keepFrame(const QImage &image); // saves frame.jpg and returns the kept step picture

// One entry of actions.jsonl as the viewer reads it.
struct Action {
	qint64 time = 0; // ms since the epoch
	QString text;
	int x = -1, y = -1; // where it clicked or dragged to, -1 when nowhere
	bool error = false;
};
QList<Action> readActions(const QString &path);

}
