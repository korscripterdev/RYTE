#include "ui/CommandSystem.h"

#include "core/Keybindings.h"
#include "core/Settings.h"
#include "log/Log.h"
#include "theme/ThemeManager.h"
#include "ui/CommandConsole.h"
#include "ui/MainWindow.h"
#include "ui/MainWindowPanels.h"
#include "ui/CommandSystemGui.h"
#include "ui/MenuGrouping.h"

#include <QAction>
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMenu>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

using namespace CommandGui;

CommandSystem::CommandSystem(MainWindow *window, CommandConsole *console)
	: QObject(window)
	, m_window(window)
	, m_console(console)
	, m_stepTimer(new QTimer(this))
{
	m_stepTimer->setSingleShot(true);
	connect(m_stepTimer, &QTimer::timeout, this, &CommandSystem::step);
	addBuiltins();
	loadState();
	console->setSystem(this);
	// Only to reach the console over a modal dialog (it blocks the window's shortcuts) and to keep the
	// inspect numbers over a resized window; every other event passes after one type check.
	qApp->installEventFilter(this);
}

// ---------------------------------------------------------------------------
// Registry
// ---------------------------------------------------------------------------

QString CommandSystem::categoryOf(QAction *a) const
{
	for (QObject *o : a->associatedObjects()) {
		for (auto *m = qobject_cast<QMenu *>(o); m; m = qobject_cast<QMenu *>(m->parent())) {
			const QString c = m->property("commandCategory").toString();
			if (!c.isEmpty()) {
				return c;
			}
		}
	}
	return QString();
}

void CommandSystem::rebuild()
{
	const QList<QAction *> &all = m_window->m_commands;
	quintptr signature = quintptr(all.size());
	for (QAction *a : all) {
		signature = signature * 31 + quintptr(a);
	}
	static quintptr last = 0;
	if (m_actionCount == all.size() && signature == last) {
		return;
	}
	last = signature;
	m_actionCount = int(all.size());
	m_actions.clear();
	m_duplicateOf.clear();
	QSet<QString> builtinNames;
	for (const Builtin &b : std::as_const(m_builtins)) {
		builtinNames.insert(b.name);
	}
	QSet<QString> ids;
	for (QAction *a : all) {
		ids.insert(a->property("commandId").toString());
	}
	for (QAction *a : all) {
		const QString id = a->property("commandId").toString();
		if (id.isEmpty()) {
			continue;
		}
		QString name = CommandLine::canonicalName(id, categoryOf(a), a->property("extension").toString());
		// "Reopen Closed Editor" and "Reopen Closed Editor…" (which asks first) are two commands.
		if (id.endsWith(QChar(0x2026)) && ids.contains(id.chopped(1))) {
			name += QStringLiteral("_ASK");
		}
		if (m_actions.contains(name) || builtinNames.contains(name)) {
			m_duplicateOf.insert(id, name);
			continue;
		}
		m_actions.insert(name, a);
		if (!m_watched.contains(a)) {
			// Menu, toolbar and shortcut use is what MACRO.RECORD writes down.
			m_watched.insert(a);
			connect(a, &QAction::triggered, this, [this, name] {
				if (!m_executing && !m_recording.isEmpty()) {
					m_recorded << QStringLiteral("COMMAND.") + name;
				}
			});
			connect(a, &QObject::destroyed, this, [this, a] { m_watched.remove(a); });
		}
	}
	m_names.clear();
	for (const Builtin &b : std::as_const(m_builtins)) {
		m_names << b.name;
	}
	m_names << m_actions.keys();
	std::sort(m_names.begin(), m_names.end());
}

QStringList CommandSystem::names()
{
	rebuild();
	return m_names;
}

const CommandSystem::Builtin *CommandSystem::builtin(const QString &name) const
{
	for (const Builtin &b : m_builtins) {
		if (b.name == name) {
			return &b;
		}
	}
	return nullptr;
}

QAction *CommandSystem::actionFor(const QString &name)
{
	rebuild();
	return m_actions.value(name);
}

// Builtins that take their first argument as the name's last part: CLICK.OK, HELP.CURSOR.DRAG, GUIOPEN.FILE.
QString CommandSystem::resolveName(const QString &name, QStringList *near)
{
	const QStringList all = names();
	QString n = name.toUpper();
	if (n.startsWith(QLatin1String("COMMAND."))) {
		n.remove(0, 8);
	}
	if (m_aliases.contains(n) || all.contains(n)) {
		return n;
	}
	for (const QString &d : dottedCommands()) {
		if (n.startsWith(d + QLatin1Char('.')) && builtin(d)) {
			return d;
		}
	}
	QStringList ambiguous;
	const QString hit = CommandLine::resolve(n, all, &ambiguous);
	if (hit.isEmpty() && near) {
		*near = ambiguous.isEmpty() ? CommandLine::suggestions(n, all) : ambiguous.mid(0, 5);
	}
	return hit;
}

QStringList CommandSystem::completions(const QString &text)
{
	const QStringList tokens = CommandLine::tokenize(text);
	const bool typingName = !text.contains(QLatin1Char(' '));
	if (typingName) {
		QStringList out;
		for (const QString &n : CommandLine::complete(text, names() + m_aliases.keys(), 40)) {
			out << QStringLiteral("COMMAND.") + n;
		}
		return out;
	}
	const QString name = resolveName(tokens.value(0));
	const QString head = text.left(text.lastIndexOf(QLatin1Char(' ')) + 1);
	const QString partial = text.mid(head.size());
	QStringList values;
	if (name.startsWith(QLatin1String("SETTING.")) && tokens.size() <= 2 + (partial.isEmpty() ? 0 : 0)) {
		for (const Settings::Definition &d : Settings::definitions()) {
			values << d.key;
		}
	} else if (name.startsWith(QLatin1String("SETTING.SET")) && tokens.size() >= 2) {
		if (const Settings::Definition *d = Settings::definition(tokens.at(1))) {
			for (const Settings::Option &o : d->options) {
				values << o.value;
			}
			if (d->type == QLatin1String("bool")) {
				values << QStringLiteral("true") << QStringLiteral("false");
			}
		}
	} else if (name.startsWith(QLatin1String("MACRO."))) {
		const QDir dir(QFileInfo(macroPath(QStringLiteral("x"))).absolutePath());
		for (const QString &f : dir.entryList({ QStringLiteral("*.rcs") }, QDir::Files)) {
			values << f.chopped(4);
		}
	} else if (name == QLatin1String("HELP")) {
		values = names();
	} else if (const Builtin *b = builtin(name)) {
		const Arg arg = b->args.value(int(tokens.size()) - (partial.isEmpty() ? 1 : 2));
		values = arg.choices;
		if (arg.type == QLatin1String("element")) {
			for (int i = 0; i < m_elements.size(); ++i) {
				values << QString::number(i + 1);
			}
		}
	}
	QStringList out;
	for (const QString &v : std::as_const(values)) {
		if (v.startsWith(partial, Qt::CaseInsensitive)) {
			out << head + (v.contains(QLatin1Char(' ')) ? QLatin1Char('"') + v + QLatin1Char('"') : v);
		}
		if (out.size() >= 40) {
			break;
		}
	}
	return out;
}

// ---------------------------------------------------------------------------
// Running
// ---------------------------------------------------------------------------

CommandSystem::Result CommandSystem::execute(const QString &line)
{
	static int depth = 0; // an alias naming itself
	const QString text = line.trimmed();
	if (text.isEmpty() || text.startsWith(QLatin1Char('#'))) {
		return {};
	}
	CommandLine::Call call = CommandLine::parse(text);
	if (!call.error.isEmpty()) {
		return { false, call.error };
	}
	if (call.name.isEmpty()) {
		call.name = QStringLiteral("HELP");
	}
	const QString rest = text.section(QLatin1Char(' '), 1, -1, QString::SectionSkipEmpty);
	if (depth == 0 && !m_inStep) {
		m_history.removeAll(text);
		m_history.prepend(text);
		while (m_history.size() > 200) {
			m_history.removeLast();
		}
		if (!call.name.startsWith(QLatin1String("MACRO.")) && !m_recording.isEmpty()) {
			m_recorded << text;
		}
	}
	if (m_aliases.contains(call.name)) {
		if (depth > 8) {
			return { false, tr("An alias leads back to itself") };
		}
		++depth;
		const Result r = execute(m_aliases.value(call.name) + (rest.isEmpty() ? QString() : QLatin1Char(' ') + rest));
		--depth;
		return r;
	}
	QStringList near;
	const QString full = resolveName(call.name, &near);
	if (full.isEmpty()) {
		const Result r { false, near.isEmpty() ? tr("Unknown command %1. COMMAND.SEARCH finds commands by words.").arg(call.name)
						      : tr("Unknown command %1. Did you mean: %2").arg(call.name, near.join(QStringLiteral(", "))) };
		log(text, false);
		return r;
	}
	Result r;
	m_executing = true;
	if (const Builtin *b = builtin(full)) {
		if (full != call.name && dottedCommands().contains(full) && call.name.startsWith(full + QLatin1Char('.'))) {
			call.args.prepend(call.name.mid(full.size() + 1));
		}
		call.name = full;
		// Named arguments take their place; missing ones get their default, then types are checked.
		QStringList args;
		for (int i = 0; i < b->args.size(); ++i) {
			const Arg &a = b->args.at(i);
			QString v = call.named.contains(a.name.toLower()) ? call.named.value(a.name.toLower()) : QString();
			if (v.isEmpty() && !call.args.isEmpty()) {
				v = call.args.takeFirst();
			}
			if (v.isEmpty()) {
				if (a.required) {
					m_executing = false;
					return { false, tr("%1 needs <%2>. Syntax: %3").arg(full, a.name, help(full).section(QLatin1Char('\n'), 1, 1).trimmed()) };
				}
				v = a.fallback;
			}
			bool ok = true;
			if (!v.isEmpty() && a.type == QLatin1String("number")) {
				v.toDouble(&ok);
			} else if (!v.isEmpty() && a.type == QLatin1String("bool")) {
				ok = QStringList { QStringLiteral("true"), QStringLiteral("false"), QStringLiteral("on"), QStringLiteral("off"), QStringLiteral("1"), QStringLiteral("0"), QStringLiteral("yes"), QStringLiteral("no") }.contains(v.toLower());
			} else if (!v.isEmpty() && a.type == QLatin1String("choice")) {
				ok = a.choices.contains(v.toUpper());
				v = v.toUpper();
			}
			if (!ok) {
				m_executing = false;
				return { false, a.type == QLatin1String("choice") ? tr("<%1> is one of: %2").arg(a.name, a.choices.join(QStringLiteral(", ")))
										  : tr("<%1> should be a %2, not \"%3\"").arg(a.name, a.type, v) };
			}
			args << v;
		}
		call.args = args + call.args; // anything extra stays at the end (text that was not quoted)
		r = b->run(call);
	} else {
		r = runAction(actionFor(full));
	}
	m_executing = false;
	log(text, r.ok);
	for (const QPointer<QWidget> &o : std::as_const(m_overlays)) {
		if (o) {
			o->update();
		}
	}
	if (depth == 0) {
		saveState();
	}
	return r;
}

CommandSystem::Result CommandSystem::runAction(QAction *a)
{
	if (!a) {
		return { false, tr("That command is gone (its extension was turned off)") };
	}
	if (!a->isEnabled()) {
		return { false, tr("%1 is not available right now").arg(MenuGrouping::title(a).remove(QLatin1Char('&'))) };
	}
	// Posted, so a dialog the command opens doesn't hold up the console (a macro can answer it).
	QPointer<QAction> action(a);
	QTimer::singleShot(0, this, [action] {
		if (action) {
			action->setProperty("fromPalette", true);
			action->trigger();
			if (action) {
				action->setProperty("fromPalette", false);
			}
		}
	});
	rebuild();
	return { true, tr("Ran COMMAND.%1 (%2)").arg(m_actions.key(a), MenuGrouping::title(a).remove(QLatin1Char('&')).section(QLatin1Char('\t'), 0, 0)) };
}

void CommandSystem::runScript(const QString &script, const QString &label)
{
	if (scriptRunning()) {
		emit output(tr("A macro is already running; MACRO.CANCEL or Esc stops it"), true);
		return;
	}
	QString error;
	const QList<CommandLine::Step> steps = CommandLine::expand(script, {}, &error);
	if (!error.isEmpty()) {
		emit output(error, true);
		return;
	}
	m_steps = steps;
	m_stepTotal = int(steps.size());
	m_stepLabel = label;
	m_continueOnError = false;
	if (m_steps.isEmpty()) {
		emit output(tr("Nothing to run"), false);
		return;
	}
	if (!m_debugging) {
		m_stepTimer->start(0);
	} else {
		emit output(tr("Debugging %1: COMMAND.MACRO.NEXT runs the next step: %2").arg(label, m_steps.first().line), false);
	}
}

void CommandSystem::cancelScript()
{
	if (m_steps.isEmpty()) {
		return;
	}
	m_steps.clear();
	m_stepTimer->stop();
	m_debugging = false;
	emit output(tr("Macro stopped"), true);
	emit scriptProgress(0, 0, m_stepLabel);
}

void CommandSystem::step()
{
	if (m_steps.isEmpty()) {
		return;
	}
	if (m_inStep) {
		m_stepTimer->start(50); // a step's dialog is running its own loop
		return;
	}
	const CommandLine::Step s = m_steps.takeFirst();
	emit scriptProgress(m_stepTotal - int(m_steps.size()), m_stepTotal, m_stepLabel);
	const CommandLine::Call call = CommandLine::parse(s.line);
	int delay = 0;
	Result r;
	if (call.name == QLatin1String("WAIT")) {
		delay = qBound(0, call.args.value(0).toInt(), 600000);
		r.text = tr("Waiting %1 ms").arg(delay);
	} else if (call.name == QLatin1String("ON.ERROR") || call.name.startsWith(QLatin1String("ON.ERROR."))) {
		const QString mode = call.name == QLatin1String("ON.ERROR") ? call.args.value(0).toUpper() : call.name.mid(9);
		m_continueOnError = mode == QLatin1String("CONTINUE");
	} else {
		m_inStep = true;
		r = execute(s.line);
		m_inStep = false;
	}
	emit output(QStringLiteral("%1: %2%3").arg(s.lineNumber).arg(s.line, r.text.isEmpty() ? QString() : QStringLiteral("  →  ") + r.text), !r.ok);
	if (!r.ok && !m_continueOnError) {
		m_steps.clear();
		m_debugging = false;
		emit output(tr("Stopped at line %1 (COMMAND.ON.ERROR CONTINUE goes on past errors)").arg(s.lineNumber), true);
		emit scriptProgress(0, 0, m_stepLabel);
		return;
	}
	if (m_steps.isEmpty()) {
		m_debugging = false;
		emit output(tr("%1 finished (%n step(s))", nullptr, m_stepTotal).arg(m_stepLabel), false);
		emit scriptProgress(0, 0, m_stepLabel);
	} else if (!m_debugging) {
		m_stepTimer->start(delay);
	}
}

// ---------------------------------------------------------------------------
// GUI elements
// ---------------------------------------------------------------------------

QString CommandSystem::macroPath(const QString &name) const
{
	const QString dir = stateDir(QStandardPaths::AppConfigLocation) + QStringLiteral("/macros");
	QDir().mkpath(dir);
	if (name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\'))) {
		return name; // a script file given by path
	}
	return dir + QLatin1Char('/') + CommandLine::slug(name).toLower() + QStringLiteral(".rcs");
}

void CommandSystem::loadState()
{
	QFile f(stateDir(QStandardPaths::AppConfigLocation) + QStringLiteral("/commands.json"));
	if (f.open(QIODevice::ReadOnly)) {
		const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
		const QJsonObject aliases = o.value(QStringLiteral("aliases")).toObject();
		for (auto it = aliases.begin(); it != aliases.end(); ++it) {
			m_aliases.insert(it.key().toUpper(), it.value().toString());
		}
		for (const QJsonValue &v : o.value(QStringLiteral("favorites")).toArray()) {
			m_favorites << v.toString();
		}
		for (const QJsonValue &v : o.value(QStringLiteral("history")).toArray()) {
			m_history << v.toString();
		}
	}
	// Short names for the everyday ones (removable, like the user's own).
	const QList<QPair<const char *, const char *>> defaults {
		{ "PROJECT.SAVE.ALL", "COMMAND.FILE.SAVE_ALL" }, { "PROJECT.BUILD", "COMMAND.RUN.BUILD_PROJECT" },
		{ "PROJECT.RUN", "COMMAND.RUN.RUN_WITHOUT_DEBUGGING" }, { "PROJECT.NEW", "COMMAND.FILE.NEW_PROJECT" },
		{ "UNDO", "COMMAND.EDIT.UNDO" }, { "REDO", "COMMAND.EDIT.REDO" }, { "QUIT", "COMMAND.FILE.EXIT" },
		{ "SAVE", "COMMAND.FILE.SAVE" }, { "SETTINGS", "COMMAND.FILE.SETTINGS" },
	};
	if (!f.exists()) {
		for (const auto &[name, line] : defaults) {
			m_aliases.insert(QString::fromLatin1(name), QString::fromLatin1(line));
		}
	}
}

void CommandSystem::saveState()
{
	QJsonObject aliases;
	for (auto it = m_aliases.cbegin(); it != m_aliases.cend(); ++it) {
		aliases.insert(it.key(), it.value());
	}
	QJsonArray history;
	for (const QString &h : std::as_const(m_history)) {
		// Typed text and setting values can be private; they stay in this session only.
		const QString n = CommandLine::parse(h).name;
		if (!n.startsWith(QLatin1String("INPUT")) && !n.startsWith(QLatin1String("SETTING.SET")) && history.size() < 100) {
			history << h;
		}
	}
	QSaveFile f(stateDir(QStandardPaths::AppConfigLocation) + QStringLiteral("/commands.json"));
	if (f.open(QIODevice::WriteOnly)) {
		f.write(QJsonDocument(QJsonObject { { QStringLiteral("aliases"), aliases }, { QStringLiteral("favorites"), QJsonArray::fromStringList(m_favorites) },
									{ QStringLiteral("history"), history } })
				.toJson());
		f.commit();
	}
}

void CommandSystem::log(const QString &line, bool ok)
{
	CommandLine::Call call = CommandLine::parse(line);
	QString shown = QStringLiteral("COMMAND.") + call.name;
	const bool hideArgs = call.name.startsWith(QLatin1String("INPUT")) || call.name.startsWith(QLatin1String("SETTING.SET"));
	if (hideArgs) {
		shown += QStringLiteral(" (%1 arguments hidden)").arg(call.args.size() + call.named.size()); // the log stays in English
	} else {
		for (const QString &a : std::as_const(call.args)) {
			shown += QLatin1Char(' ') + a;
		}
		for (auto it = call.named.cbegin(); it != call.named.cend(); ++it) {
			shown += QLatin1Char(' ') + it.key() + QLatin1Char('=') + (isSecretArg(it.key()) ? QStringLiteral("***") : it.value());
		}
	}
	// Into the RYTE log too (Command category), with the same arguments hidden.
	if (ok) {
		RYTE_LOG_INFO("Command").field(QStringLiteral("command"), call.name) << shown;
	} else {
		RYTE_LOG_WARNING("Command").field(QStringLiteral("command"), call.name).error(QStringLiteral("CommandFailed")) << shown;
	}
	const QString path = stateDir(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/command-log.txt");
	if (QFileInfo(path).size() > 512 * 1024) {
		QFile::remove(path + QStringLiteral(".1"));
		QFile::rename(path, path + QStringLiteral(".1"));
	}
	QFile f(path);
	if (f.open(QIODevice::Append | QIODevice::Text)) {
		f.write(QStringLiteral("%1\t%2\t%3\n").arg(QDateTime::currentDateTime().toString(Qt::ISODate), ok ? QStringLiteral("ok") : QStringLiteral("failed"), shown).toUtf8());
	}
}

// ---------------------------------------------------------------------------
// Console placement
// ---------------------------------------------------------------------------

void CommandSystem::openConsole(bool window)
{
	// Over a modal dialog the window's panel can't take keys, so the console gets a window of its own.
	const bool own = window || modalWidget();
	if (own) {
		if (!m_consoleWindow) {
			m_consoleWindow = new QWidget(nullptr, Qt::Window);
			m_consoleWindow->setObjectName(QStringLiteral("CommandConsoleWindow"));
			m_consoleWindow->setWindowTitle(tr("Command Console"));
			m_consoleWindow->setAttribute(Qt::WA_DeleteOnClose, false);
			m_consoleWindow->setAttribute(Qt::WA_QuitOnClose, false); // never what keeps RYTE from quitting
			auto *layout = new QVBoxLayout(m_consoleWindow);
			layout->setContentsMargins(6, 6, 6, 6);
			m_consoleWindow->resize(720, 360);
			connect(m_window, &QObject::destroyed, m_consoleWindow, &QObject::deleteLater);
		}
		if (m_console->parentWidget() != m_consoleWindow) {
			const int index = m_window->m_bottomTabs->indexOf(m_console);
			if (index >= 0) {
				m_window->m_bottomTabs->removeTab(index);
			}
			m_consoleWindow->layout()->addWidget(m_console);
			m_console->show();
		}
		m_consoleWindow->hide();
		m_modalUnder = QApplication::activeModalWidget() != m_consoleWindow ? QApplication::activeModalWidget() : m_modalUnder.data();
		m_consoleWindow->setWindowModality(m_modalUnder ? Qt::ApplicationModal : Qt::NonModal);
		m_consoleWindow->show();
		m_consoleWindow->raise();
		m_consoleWindow->activateWindow();
	} else {
		if (m_consoleWindow && m_console->parentWidget() == m_consoleWindow) {
			m_consoleWindow->hide();
			m_window->m_bottomTabs->insertTab(qMin(int(CommandsTab), m_window->m_bottomTabs->count()), m_console, RYTE_THEME.icon(QStringLiteral("terminal")), tr("Commands"));
		}
		m_window->showBottomTab(m_window->m_bottomTabs->indexOf(m_console));
	}
	m_console->focusInput();
}

bool CommandSystem::eventFilter(QObject *watched, QEvent *event)
{
	const QEvent::Type type = event->type();
	if (type == QEvent::KeyPress) {
		auto *key = static_cast<QKeyEvent *>(event);
		if (watched == m_consoleWindow && key->key() == Qt::Key_Escape) {
			if (m_consoleWindow->isFullScreen()) {
				m_consoleWindow->showNormal();
			}
			openConsole(false);
			return true;
		}
		if (QApplication::activeModalWidget() && watched->isWidgetType() && !(m_consoleWindow && m_consoleWindow->isAncestorOf(static_cast<QWidget *>(watched)))) {
			const QKeySequence pressed(key->keyCombination());
			for (const char *id : { "Command Console", "Inspect GUI Elements" }) {
				for (QAction *a : std::as_const(m_window->m_commands)) {
					if (a->property("commandId").toString() == QLatin1String(id) && Keybindings::effectiveKeys(a).contains(pressed)) {
						if (QLatin1String(id) == QLatin1String("Inspect GUI Elements")) {
							showInspect(false);
						} else {
							openConsole(true);
						}
						return true;
					}
				}
			}
		}
	} else if (type == QEvent::Hide && m_modalUnder && watched == m_modalUnder && m_consoleWindow && m_consoleWindow->isVisible()) {
		// The dialog the console was opened over is answered: back into the panel.
		m_modalUnder.clear();
		QTimer::singleShot(0, this, [this] { openConsole(false); });
	} else if (type == QEvent::Resize && !m_overlays.isEmpty()) {
		for (const QPointer<QWidget> &o : std::as_const(m_overlays)) {
			if (o && o->parentWidget() == watched) {
				o->setGeometry(o->parentWidget()->rect());
			}
		}
	}
	return QObject::eventFilter(watched, event);
}

// ---------------------------------------------------------------------------
// Help
// ---------------------------------------------------------------------------

void CommandSystem::addBuiltins()
{
	addHelpBuiltins();
	addScreenBuiltins();
	addWindowBuiltins();
	addWorkspaceBuiltins();
	addInputBuiltins();
	addSettingBuiltins();
	addConsoleBuiltins();
	addMacroBuiltins();
	addCheckBuiltins();
	addLogBuiltins();
}

CommandSystem::Result CommandSystem::onElement(const CommandLine::Call &c, const std::function<Result(Element &)> &fn)
{
	QString error;
	Element *e = element(c.args.value(0), &error);
	if (!e) {
		return { false, error };
	}
	return fn(*e);
}
