// The console itself, history, aliases, favorites and macros.
#include "ui/CommandSystem.h"
#include "ui/CommandSystemGui.h"
#include "ui/MainWindow.h"
#include "ui/CommandConsole.h"



#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTimer>
#include <QRegularExpression>

#include <algorithm>
#include <functional>
#include <tuple>

using namespace CommandGui;

void CommandSystem::addConsoleBuiltins()
{
	// The console itself, history, aliases and favorites.
	m_builtins << Builtin { QStringLiteral("CONSOLE"), QT_TR_NOOP("OPEN the console in the panel, in its own WINDOW or FULLSCREEN, CLOSE it, or CLEAR its results"),
		{ { QStringLiteral("action"), QStringLiteral("choice"), false, QStringLiteral("OPEN"), { QStringLiteral("OPEN"), QStringLiteral("WINDOW"), QStringLiteral("DOCK"), QStringLiteral("FULLSCREEN"), QStringLiteral("CLOSE"), QStringLiteral("CLEAR") } } },
		{ QStringLiteral("COMMAND.CONSOLE.WINDOW"), QStringLiteral("COMMAND.CONSOLE.CLOSE"), QStringLiteral("COMMAND.CONSOLE.CLEAR") }, false, QString(), [this](const CommandLine::Call &c) {
			const QString a = c.args.value(0);
			if (a == QLatin1String("CLEAR")) {
				m_console->clear();
			} else if (a == QLatin1String("WINDOW") || a == QLatin1String("FULLSCREEN")) {
				openConsole(true);
				if (a == QLatin1String("FULLSCREEN")) {
					m_consoleWindow->showFullScreen();
				}
			} else if (a == QLatin1String("CLOSE")) {
				if (m_consoleWindow && m_consoleWindow->isVisible()) {
					openConsole(false);
				}
				m_window->setPanelVisible(false);
			} else {
				openConsole(false);
			}
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("HISTORY"), QT_TR_NOOP("Show the last commands (CLEAR forgets them)"), { { QStringLiteral("count"), QStringLiteral("text"), false, QStringLiteral("20") } },
		{ QStringLiteral("COMMAND.HISTORY"), QStringLiteral("COMMAND.HISTORY CLEAR") }, false, QString(), [this](const CommandLine::Call &c) {
			if (c.args.value(0).toUpper() == QLatin1String("CLEAR")) {
				m_history.clear();
				return Result { true, tr("History cleared") };
			}
			QStringList out;
			for (int i = qMin(int(m_history.size()), qMax(1, c.args.value(0).toInt())) - 1; i >= 0; --i) {
				out << m_history.at(i);
			}
			return Result { true, out.join(QLatin1Char('\n')) };
		} };
	m_builtins << Builtin { QStringLiteral("ALIAS"), QT_TR_NOOP("Give a command line a short name of your own (no line: show it; LIST: all of them)"),
		{ { QStringLiteral("name"), QStringLiteral("text") }, { QStringLiteral("line"), QStringLiteral("text"), false } },
		{ QStringLiteral("COMMAND.ALIAS B \"COMMAND.RUN.BUILD_PROJECT\""), QStringLiteral("COMMAND.ALIAS LIST") }, true, QT_TR_NOOP("COMMAND.ALIAS.REMOVE"), [this](const CommandLine::Call &c) {
			const QString name = c.args.value(0).toUpper();
			if (name == QLatin1String("LIST")) {
				QStringList out;
				for (auto it = m_aliases.cbegin(); it != m_aliases.cend(); ++it) {
					out << QStringLiteral("%1 = %2").arg(it.key(), it.value());
				}
				out.sort();
				return Result { true, out.join(QLatin1Char('\n')) };
			}
			const QString line = c.args.mid(1).join(QLatin1Char(' '));
			if (line.isEmpty()) {
				return m_aliases.contains(name) ? Result { true, m_aliases.value(name) } : Result { false, tr("No alias %1").arg(name) };
			}
			static const QRegularExpression valid(QStringLiteral("^[A-Z0-9_.]+$"));
			if (!valid.match(name).hasMatch() || name.startsWith(QLatin1String("COMMAND"))) {
				return Result { false, tr("An alias name uses letters, digits, _ and .") };
			}
			if (names().contains(name)) {
				return Result { false, tr("%1 is already a command; an alias can't hide it").arg(name) };
			}
			m_aliases.insert(name, line);
			return Result { true, tr("COMMAND.%1 = %2").arg(name, line) };
		} };
	m_builtins << Builtin { QStringLiteral("ALIAS.REMOVE"), QT_TR_NOOP("Forget an alias"), { { QStringLiteral("name"), QStringLiteral("text") } }, { QStringLiteral("COMMAND.ALIAS.REMOVE B") }, true,
		QT_TR_NOOP("Make the alias again"), [this](const CommandLine::Call &c) {
			return m_aliases.remove(c.args.value(0).toUpper()) ? Result {} : Result { false, tr("No alias %1").arg(c.args.value(0)) };
		} };
	m_builtins << Builtin { QStringLiteral("FAVORITE"), QT_TR_NOOP("Keep command lines at hand: ADD (the last one, or a line), LIST, RUN <number>, REMOVE <number>"),
		{ { QStringLiteral("action"), QStringLiteral("choice"), false, QStringLiteral("LIST"), { QStringLiteral("ADD"), QStringLiteral("LIST"), QStringLiteral("RUN"), QStringLiteral("REMOVE") } },
			{ QStringLiteral("what"), QStringLiteral("text"), false } },
		{ QStringLiteral("COMMAND.FAVORITE ADD"), QStringLiteral("COMMAND.FAVORITE RUN 2") }, false, QString(), [this](const CommandLine::Call &c) {
			const QString action = c.args.value(0);
			const QString what = c.args.mid(1).join(QLatin1Char(' '));
			if (action == QLatin1String("ADD")) {
				const QString line = what.isEmpty() ? m_history.value(1) : what; // 0 is this very command
				if (line.isEmpty()) {
					return Result { false, tr("Nothing to add yet") };
				}
				m_favorites << line;
				return Result { true, tr("Favorite %1: %2").arg(m_favorites.size()).arg(line) };
			}
			const int n = what.toInt();
			if (action == QLatin1String("RUN") || action == QLatin1String("REMOVE")) {
				if (n < 1 || n > m_favorites.size()) {
					return Result { false, tr("No favorite %1").arg(what) };
				}
				if (action == QLatin1String("REMOVE")) {
					m_favorites.removeAt(n - 1);
					return Result {};
				}
				return execute(m_favorites.at(n - 1));
			}
			QStringList out;
			for (int i = 0; i < m_favorites.size(); ++i) {
				out << QStringLiteral("%1  %2").arg(i + 1).arg(m_favorites.at(i));
			}
			return Result { true, out.isEmpty() ? tr("No favorites; COMMAND.FAVORITE ADD keeps the last command") : out.join(QLatin1Char('\n')) };
		} };
	m_builtins << Builtin { QStringLiteral("ECHO"), QT_TR_NOOP("Print text (handy in macros)"), { { QStringLiteral("text"), QStringLiteral("text"), false } }, { QStringLiteral("COMMAND.ECHO \"Build started\"") }, false,
		QString(), [](const CommandLine::Call &c) { return Result { true, c.args.join(QLatin1Char(' ')) }; } };
	m_builtins << Builtin { QStringLiteral("WAIT"), QT_TR_NOOP("In a macro: wait before the next step"), { { QStringLiteral("milliseconds"), QStringLiteral("number") } }, { QStringLiteral("COMMAND.WAIT 500") }, false,
		QString(), [](const CommandLine::Call &) { return Result { true, tr("WAIT only pauses a macro between steps") }; } };
	m_builtins << Builtin { QStringLiteral("ON.ERROR"), QT_TR_NOOP("In a macro: STOP at the first failed step (the default) or CONTINUE past failures"),
		{ { QStringLiteral("mode"), QStringLiteral("choice"), true, QString(), { QStringLiteral("STOP"), QStringLiteral("CONTINUE") } } }, { QStringLiteral("COMMAND.ON.ERROR CONTINUE") }, false,
		QString(), [](const CommandLine::Call &) { return Result { true, tr("ON.ERROR applies inside a macro") }; } };

}

void CommandSystem::addMacroBuiltins()
{
	// Macros.
	m_builtins << Builtin { QStringLiteral("MACRO.RECORD"), QT_TR_NOOP("Start writing down the commands you run, from here and from menus, toolbars and shortcuts"),
		{ { QStringLiteral("name"), QStringLiteral("text") } }, { QStringLiteral("COMMAND.MACRO.RECORD build-and-run") }, false, QString(), [this](const CommandLine::Call &c) {
			m_recording = c.args.value(0);
			m_recorded.clear();
			return Result { true, tr("Recording %1; COMMAND.MACRO.STOP saves it").arg(m_recording) };
		} };
	m_builtins << Builtin { QStringLiteral("MACRO.STOP"), QT_TR_NOOP("Stop recording and save the macro"), {}, { QStringLiteral("COMMAND.MACRO.STOP") }, true, QT_TR_NOOP("COMMAND.MACRO.DELETE"),
		[this](const CommandLine::Call &) {
			if (m_recording.isEmpty()) {
				return Result { false, tr("Not recording") };
			}
			const QString path = macroPath(m_recording);
			QSaveFile f(path);
			if (!f.open(QIODevice::WriteOnly) || f.write((QStringLiteral("# ") + m_recording + QLatin1Char('\n') + m_recorded.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8()) < 0 || !f.commit()) {
				return Result { false, tr("Could not write %1").arg(path) };
			}
			const QString name = m_recording;
			m_recording.clear();
			return Result { true, tr("Saved %1 (%n step(s)): %2", nullptr, int(m_recorded.size())).arg(name, QDir::toNativeSeparators(path)) };
		} };
	m_builtins << Builtin { QStringLiteral("MACRO.RUN"), QT_TR_NOOP("Run a saved macro (or a .rcs file by path), a step at a time; Esc stops it"),
		{ { QStringLiteral("name"), QStringLiteral("text") } }, { QStringLiteral("COMMAND.MACRO.RUN build-and-run") }, true, QT_TR_NOOP("Undo each step where it has one"), [this](const CommandLine::Call &c) {
			QFile f(macroPath(c.args.value(0)));
			if (!f.open(QIODevice::ReadOnly)) {
				return Result { false, tr("No macro %1 (COMMAND.MACRO.LIST)").arg(c.args.value(0)) };
			}
			runScript(QString::fromUtf8(f.readAll()), c.args.value(0));
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("MACRO.DEBUG"), QT_TR_NOOP("Run a macro one step at a time: MACRO.NEXT runs each step"), { { QStringLiteral("name"), QStringLiteral("text") } },
		{ QStringLiteral("COMMAND.MACRO.DEBUG build-and-run") }, true, QT_TR_NOOP("Undo each step where it has one"), [this](const CommandLine::Call &c) {
			m_debugging = true;
			const Result r = execute(QStringLiteral("COMMAND.MACRO.RUN \"%1\"").arg(c.args.value(0)));
			if (!scriptRunning()) {
				m_debugging = false;
			}
			return r;
		} };
	m_builtins << Builtin { QStringLiteral("MACRO.NEXT"), QT_TR_NOOP("Run the next step of the macro being debugged"), {}, { QStringLiteral("COMMAND.MACRO.NEXT") }, true, QT_TR_NOOP("Undo each step where it has one"),
		[this](const CommandLine::Call &) {
			if (!scriptRunning()) {
				return Result { false, tr("No macro is running") };
			}
			QTimer::singleShot(0, this, &CommandSystem::step);
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("MACRO.PREVIEW"), QT_TR_NOOP("Show every step a macro would run, with its variables, loops and calls worked out, without running it"),
		{ { QStringLiteral("name"), QStringLiteral("text") } }, { QStringLiteral("COMMAND.MACRO.PREVIEW build-and-run") }, false, QString(), [this](const CommandLine::Call &c) {
			QFile f(macroPath(c.args.value(0)));
			if (!f.open(QIODevice::ReadOnly)) {
				return Result { false, tr("No macro %1 (COMMAND.MACRO.LIST)").arg(c.args.value(0)) };
			}
			QString error;
			const QList<CommandLine::Step> steps = CommandLine::expand(QString::fromUtf8(f.readAll()), {}, &error);
			if (!error.isEmpty()) {
				return Result { false, error };
			}
			QStringList out;
			for (const CommandLine::Step &s : steps) {
				QStringList near;
				const QString name = CommandLine::parse(s.line).name;
				const bool known = name == QLatin1String("WAIT") || name.startsWith(QLatin1String("ON.ERROR")) || !resolveName(name, &near).isEmpty();
				out << QStringLiteral("%1: %2%3").arg(s.lineNumber, 3).arg(s.line, known ? QString() : tr("   ← unknown command"));
			}
			return Result { true, tr("%n step(s):", nullptr, int(steps.size())) + QLatin1Char('\n') + out.join(QLatin1Char('\n')) };
		} };
	m_builtins << Builtin { QStringLiteral("MACRO.LIST"), QT_TR_NOOP("List the saved macros"), {}, { QStringLiteral("COMMAND.MACRO.LIST") }, false, QString(), [this](const CommandLine::Call &) {
		const QDir dir(QFileInfo(macroPath(QStringLiteral("x"))).absolutePath());
		const QStringList files = dir.entryList({ QStringLiteral("*.rcs") }, QDir::Files, QDir::Name);
		QStringList out;
		for (const QString &f : files) {
			out << f.chopped(4);
		}
		return Result { true, out.isEmpty() ? tr("No macros yet; COMMAND.MACRO.RECORD <name> starts one. They live in %1").arg(QDir::toNativeSeparators(dir.path()))
						    : out.join(QLatin1Char('\n')) };
	} };
	m_builtins << Builtin { QStringLiteral("MACRO.EDIT"), QT_TR_NOOP("Open a macro in an editor (a new one starts empty)"), { { QStringLiteral("name"), QStringLiteral("text") } },
		{ QStringLiteral("COMMAND.MACRO.EDIT build-and-run") }, true, QT_TR_NOOP("Undo in the editor"), [this](const CommandLine::Call &c) {
			const QString path = macroPath(c.args.value(0));
			if (!QFileInfo::exists(path)) {
				QSaveFile f(path);
				if (!f.open(QIODevice::WriteOnly) || f.write("# RYTE macro: one COMMAND.… per line; SET, REPEAT, IF, FUNCTION/CALL, WAIT, ON.ERROR\n") < 0 || !f.commit()) {
					return Result { false, tr("Could not write %1").arg(path) };
				}
			}
			m_window->openFile(path);
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("MACRO.DELETE"), QT_TR_NOOP("Move a saved macro to the trash"), { { QStringLiteral("name"), QStringLiteral("text") } },
		{ QStringLiteral("COMMAND.MACRO.DELETE build-and-run") }, true, QT_TR_NOOP("Take it back out of the trash"), [this](const CommandLine::Call &c) {
			const QString path = macroPath(c.args.value(0));
			if (!QFileInfo::exists(path)) {
				return Result { false, tr("No macro %1 (COMMAND.MACRO.LIST)").arg(c.args.value(0)) };
			}
			return QFile::moveToTrash(path) ? Result { true, tr("Moved to the trash") } : Result { false, tr("Could not move %1 to the trash").arg(path) };
		} };
	m_builtins << Builtin { QStringLiteral("MACRO.CANCEL"), QT_TR_NOOP("Stop the running macro after its current step"), {}, { QStringLiteral("COMMAND.MACRO.CANCEL") }, false, QString(),
		[this](const CommandLine::Call &) {
			cancelScript();
			return Result {};
		} };

}
