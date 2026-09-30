#pragma once

#include <QJsonObject>
#include <QMap>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <functional>

class DapClient;
class LspClient;

struct Breakpoint {
	int line = 0;         // 0-based
	QString condition;
	bool enabled = true;
	bool verified = false;
};

struct StackFrame {
	int id = 0;
	QString name;
	QString path;
	int line = 0;         // 0-based
	int column = 0;
};

struct DebugThread {
	int id = 0;
	QString name;
};

struct DebugScope {
	QString name;
	int variablesReference = 0;
	bool expensive = false;
};

struct DebugVariable {
	QString name;
	QString value;
	QString type;
	int variablesReference = 0;
};

// Owns the debug session: breakpoints, adapter setup (install on first use),
// launch preparation, stepping, and the stopped-state data (threads, frames,
// scopes, variables). Language specifics come from languages.json ("debug").
class DebugManager : public QObject
{
	Q_OBJECT

public:
	enum class State { Idle, Preparing, Running, Stopped };
	Q_ENUM(State)

	static DebugManager &instance();

	State state() const { return m_state; }
	bool isActive() const { return m_state != State::Idle; }
	QString sessionName() const { return m_sessionName; }

	// Breakpoints (paths are absolute; lines 0-based)
	QList<Breakpoint> breakpoints(const QString &path) const;
	QStringList breakpointFiles() const;
	void setBreakpointLines(const QString &path, const QList<int> &lines);
	void toggleBreakpoint(const QString &path, int line);
	void setBreakpointEnabled(const QString &path, int line, bool enabled);
	void setBreakpointCondition(const QString &path, int line, const QString &condition);
	void removeAllBreakpoints();

	// Session
	bool canDebug(const QString &filePath) const;
	void start(const QString &filePath, const QString &workspaceRoot);
	void stop();
	void restart();
	void continueExecution();
	void pause();
	void stepOver();
	void stepInto();
	void stepOut();
	void selectFrame(int frameId);

	// Stopped-state data
	QList<DebugThread> threads() const { return m_threads; }
	int currentThread() const { return m_threadId; }
	QList<StackFrame> frames() const { return m_frames; }
	int currentFrame() const { return m_frameId; }
	QList<DebugScope> scopes() const { return m_scopes; }
	void variables(int reference, std::function<void(QList<DebugVariable>)> callback);
	void evaluate(const QString &expression, const QString &context, std::function<void(QString result, int reference, bool ok)> callback);

	// Watch expressions
	QStringList watches() const { return m_watches; }
	void addWatch(const QString &expression);
	void removeWatch(int index);

signals:
	void stateChanged(State state);
	void breakpointsChanged(const QString &path);
	void stopped(const QString &path, int line, const QString &reason);
	void executionCleared();
	void framesChanged();
	void scopesChanged();
	void watchesChanged();
	void output(const QString &category, const QString &text);
	void notify(const QString &message, bool error);

private:
	DebugManager();
	void setState(State state);
	QString key(const QString &path) const;
	QJsonObject debugConfig(const QString &filePath) const;
	void fail(const QString &message);
	void runStep(const QString &command, const QString &cwd, std::function<void(bool)> done);
	void launchWith(const QString &adapter, const QString &program, const QStringList &args, const QJsonObject &launch, const QString &cwd);
	void connectTcp(quint16 port, const QJsonObject &launch);
	void wireClient();
	void sendBreakpoints(const QString &path);
	void onStopped(const QJsonObject &body);
	void loadStack();
	void loadScopes();
	void endSession();

	// Adapter preparation
	void startNative(const QJsonObject &cfg, const QString &file, const QString &root);
	void startPython(const QJsonObject &cfg, const QString &file, const QString &root);
	void startDotnet(const QJsonObject &cfg, const QString &file, const QString &root);
	void startJava(const QJsonObject &cfg, const QString &file, const QString &root);
	void startKotlin(const QJsonObject &cfg, const QString &file, const QString &root);
	void ensureGithubRelease(const QString &id, const QString &repo, const QStringList &assetHints, const QString &executable,
		std::function<void(QString path)> done);
	QString expand(QString text, const QHash<QString, QString> &vars) const;
	QJsonObject expandObject(const QJsonObject &obj, const QHash<QString, QString> &vars) const;

	State m_state = State::Idle;
	QString m_sessionName;
	QString m_lastFile;
	QString m_lastRoot;
	QPointer<DapClient> m_client;
	QJsonObject m_launch;
	QString m_launchCommand = QStringLiteral("launch");
	bool m_configured = false;

	QMap<QString, QList<Breakpoint>> m_breakpoints; // key -> breakpoints
	QHash<QString, QString> m_originalPaths;        // key -> path as given

	QList<DebugThread> m_threads;
	int m_threadId = 0;
	QList<StackFrame> m_frames;
	int m_frameId = 0;
	QList<DebugScope> m_scopes;
	QStringList m_watches;
	QNetworkAccessManager m_network;
};
