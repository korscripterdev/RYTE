#pragma once

#include "core/CommandLine.h"

#include <QHash>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <functional>

class MainWindow;
class CommandConsole;
class QAction;
class QWidget;
class QTimer;

// The RYTE Command System: every menu command (MainWindow::addCommand, extensions too) under a
// hierarchical name, plus built-in commands that reach any widget on screen by number (GUI.INSPECT),
// a pointer that stays inside RYTE's windows, typed keys, settings, macros and coverage checks.
// Menu commands run through their own QAction, so their confirmations, undo and when-clauses apply
// exactly as from the menu. Docs: docs/COMMANDS.md.
class CommandSystem : public QObject
{
	Q_OBJECT

public:
	struct Result {
		bool ok = true;
		QString text;
	};
	struct Arg {
		QString name;
		QString type;    // number, text, bool, element, key, path, choice
		bool required = true;
		QString fallback; // the value when left out
		QStringList choices;
	};
	struct Builtin {
		QString name;
		const char *summary = nullptr; // untranslated, shown through tr()
		QList<Arg> args;
		QStringList examples;
		bool changesData = false; // can change files, settings or a document
		QString undo;             // how to take it back, empty = nothing to undo
		std::function<Result(const CommandLine::Call &)> run;
	};
	struct Element {
		QPointer<QWidget> widget;
		QPointer<QAction> action; // an item in an open menu
		int tab = -1;             // a tab of a QTabBar
		QString path;             // stable id: object names and classes from the window down
	};

	CommandSystem(MainWindow *window, CommandConsole *console);

	Result execute(const QString &line);                 // one line (an alias, a builtin or a menu command)
	void runScript(const QString &script, const QString &label); // a macro, a step at a time
	void cancelScript();
	bool scriptRunning() const { return !m_steps.isEmpty(); }

	QStringList names();          // every command name, sorted (completion, validation)
	QStringList completions(const QString &text); // whole lines: names, then arguments (settings, macros, numbers)
	QString resolveName(const QString &name, QStringList *near = nullptr); // empty when unknown
	QString help(const QString &name);
	QString helpIndex(const QString &filter = QString());
	QString markdownReference(); // HELP.EXPORT: the whole reference from the registry

	QStringList history() const { return m_history; }
	void openConsole(bool window = false);
	void showInspect(bool allWindows, QWidget *within = nullptr);
	void hideInspect();
	bool inspecting() const { return !m_overlays.isEmpty(); }
	void openHelpBrowser();

	// Coverage of the live UI, for SYSTEM.COVERAGE and tests.
	struct Coverage {
		int commands = 0, builtins = 0, withHelp = 0, duplicates = 0;
		int elements = 0, byAction = 0, byKeyboard = 0, pointerOnly = 0;
		QStringList missing;        // registry problems: no help, a name taken twice, an alias to nothing
		QStringList pointerOnlyList; // custom widgets that only focus, keys and the pointer reach
	};
	Coverage coverage();

signals:
	void scriptProgress(int done, int total, const QString &label); // total 0: finished
	void output(const QString &text, bool error);                  // from a macro run

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void addBuiltins(); // each group below lives in its own CommandBuiltins*.cpp / CommandSystemHelp.cpp
	void addHelpBuiltins();
	void addScreenBuiltins();
	void addWindowBuiltins();
	void addWorkspaceBuiltins();
	void addInputBuiltins();
	void addSettingBuiltins();
	void addConsoleBuiltins();
	void addMacroBuiltins();
	void addCheckBuiltins();
	void addLogBuiltins(); // CommandBuiltinsLog.cpp
	Result onElement(const CommandLine::Call &c, const std::function<Result(Element &)> &fn); // the element args[0] names
	void rebuild();
	QAction *actionFor(const QString &name);
	const Builtin *builtin(const QString &name) const;
	QString categoryOf(QAction *a) const;
	Result runAction(QAction *a);
	Element *element(const QString &ref, QString *error);
	void collect(QWidget *root, QList<Element> &out, const QString &path);
	QRect elementRect(const Element &e) const; // in global coordinates
	QString describe(int number, const Element &e);
	Result pointer(const QString &kind, Qt::MouseButton button, int clicks);
	void sendMouse(int type, Qt::MouseButton button);
	void step();
	void record(const QString &line);
	void log(const QString &line, bool ok);
	void loadState();
	void saveState();
	QString macroPath(const QString &name) const;
	QWidget *activeWindow() const;
	QWidget *modalWidget() const; // the active modal dialog, never the console's own window

	MainWindow *m_window;
	CommandConsole *m_console;
	QList<Builtin> m_builtins;
	QHash<QString, QPointer<QAction>> m_actions; // name -> menu command
	QHash<QString, QString> m_duplicateOf;       // a second action with an existing name
	QSet<QAction *> m_watched;                   // actions whose triggers are recorded
	int m_actionCount = -1;
	QStringList m_names;
	QHash<QString, QString> m_aliases; // ALIAS name -> command line
	QStringList m_favorites;
	QStringList m_history;

	QList<Element> m_elements;
	QList<QPointer<QWidget>> m_overlays;
	QPointer<QWidget> m_pointerWindow;
	QPoint m_pointer; // in m_pointerWindow's coordinates
	Qt::MouseButtons m_buttons;
	QPointer<QWidget> m_pressTarget;

	QList<CommandLine::Step> m_steps;
	int m_stepTotal = 0;
	QString m_stepLabel;
	bool m_continueOnError = false;
	bool m_inStep = false;
	bool m_debugging = false; // MACRO.DEBUG: a step per MACRO.NEXT
	QTimer *m_stepTimer;
	QString m_recording; // macro name while recording
	QStringList m_recorded;
	bool m_executing = false;
	QWidget *m_consoleWindow = nullptr;
	QPointer<QWidget> m_modalUnder; // the dialog the console window was opened over
};
