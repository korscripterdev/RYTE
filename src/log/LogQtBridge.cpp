#include "log/LogQtBridge.h"

#include "log/Log.h"

#include <QLoggingCategory>
#include <QString>

#include <atomic>

namespace Log::QtBridge {

namespace {

QtMessageHandler g_previous = nullptr;
std::atomic<bool> g_installed { false };
thread_local bool t_inside = false; // a message written while handling one goes only to the old handler

Level levelOf(QtMsgType type)
{
	switch (type) {
	case QtDebugMsg: return Level::Debug;
	case QtInfoMsg: return Level::Info;
	case QtWarningMsg: return Level::Warning;
	case QtCriticalMsg: return Level::Error;
	case QtFatalMsg: return Level::Fatal;
	}
	return Level::Info;
}

// Qt's logging categories ("qt.network.ssl", "qt.qpa.fonts", "js") → Log Center categories.
QString categoryOf(const char *qtCategory)
{
	struct Map {
		const char *prefix;
		const char *category;
	};
	static const Map map[] = {
		{ "qt.network", "Network" }, { "qt.qpa", "GUI" }, { "qt.widgets", "GUI" }, { "qt.gui", "GUI" }, { "qt.text", "GUI" }, { "qt.accessibility", "GUI" },
		{ "qt.multimedia", "Audio" }, { "qt.sql", "Database" }, { "qt.webengine", "Rendering" }, { "qt.rhi", "GPU" }, { "qt.opengl", "GPU" },
		{ "qt.scenegraph", "Rendering" }, { "qt.pdf", "Rendering" }, { "qt.qml", "Runtime" }, { "js", "Runtime" }, { "qt.core.filesystem", "Filesystem" },
		{ "qt.core.process", "Process" }, { "qt.core.thread", "Thread" }, { "qt.svg", "Rendering" }, { "qt.imageformats", "Rendering" },
	};
	if (qtCategory) {
		for (const Map &m : map) {
			if (qstrncmp(qtCategory, m.prefix, qstrlen(m.prefix)) == 0) return QString::fromLatin1(m.category);
		}
	}
	return QStringLiteral("Core");
}

void handler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
	if (!t_inside) {
		t_inside = true;
		const Level level = levelOf(type);
		const QString category = categoryOf(context.category);
		if (Log::enabled(level, category)) {
			Fields f;
			f.module = context.category && qstrcmp(context.category, "default") != 0 ? QString::fromLatin1(context.category) : QStringLiteral("qt");
			f.source = { context.file, context.line, context.function };
			Log::write(level, category, message, f);
		}
		t_inside = false;
	}
	if (g_previous) g_previous(type, context, message);
}

} // namespace

void install()
{
	if (g_installed.exchange(true)) return;
	g_previous = qInstallMessageHandler(handler);
}

void uninstall()
{
	if (!g_installed.exchange(false)) return;
	qInstallMessageHandler(g_previous);
	g_previous = nullptr;
}

} // namespace Log::QtBridge
