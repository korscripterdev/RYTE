# RYTE Command System

RYTE can be used from start to quit with the keyboard and the Command Console. The GUI stays as it is. The
command system reaches the same actions the mouse does, through one shared path.

User help: *Help › RYTE Help › Command Console* (`resources/help/*.md`). The full reference comes from the
registry itself: `COMMAND.HELP.EXPORT reference.md`, or *Help › Command Help*.

## Pieces

| File | What it does |
|------|--------------|
| `src/core/CommandLine.{h,cpp}` | Text only, no widgets: tokenizing (quotes, `\"`, Unicode), `name=value`, names from ids, resolving short names, suggestions, completion, and macro expansion (`SET`, `$var`, `REPEAT`, `IF/ELSE`, `FUNCTION/CALL`, step cap). Unit-tested by `tests/tst_commands.cpp`. |
| `src/ui/CommandSystem.{h,cpp}` | The registry, the built-in commands, GUI elements by number, the command pointer, settings, history, aliases, favorites, macros, the audit log and the coverage checks. |
| `src/ui/CommandConsole.{h,cpp}` | The console widget: input with completion and live checking, results with a filter, history, `BEGIN`/`END` blocks, multi-line paste. |
| `tests/e2e/keyboard-only.rytetest` | End-to-end: start, open a project, switch studios, edit, save, build, change a setting, number the screen, run a macro, answer the close question and quit, all by keys typed into the console (`ctest -R e2e_keyboard_only`). |

## One action path

Menu commands are the `QAction`s made by `MainWindow::addCommand` (and extension commands). The console runs them
by triggering that same `QAction`, posted to the event loop so a dialog it opens doesn't block the console. The
command's own confirmations, when-clauses, undo and recent-command list all apply, exactly as from the menu,
toolbar or shortcut. Nothing is implemented twice.

GUI elements that are not commands (fields, sliders, tabs, menu items, dialog buttons) are reached through Qt's
own API: `QAbstractButton::click`, `QTabBar::setCurrentIndex`, `QAbstractSlider::setValue`, `QAbstractItemView`
selection, an input-method commit for text. Synthetic mouse events are used only where nothing better exists
(custom widgets, canvases), and only inside RYTE's own windows.

## Names

- A command's name comes from its untranslated id, so it is the same in every language:
  - `"Git: Pull"` becomes `GIT.PULL`. The part before `": "` is the group.
  - `"Save All"` in the File menu becomes `FILE.SAVE_ALL`. Without a prefix, the group is the top menu's
    `commandCategory` property (set in `MainWindowMenus.cpp` and `MainWindowTools.cpp`).
  - When both `"X"` and `"X…"` exist, the `…` one (which asks first) gets `_ASK`.
- Extension commands go under their extension's id: `EXT.<EXTENSION_ID>.<COMMAND>`. One extension can't take
  another's names or a built-in's, and the names leave with the extension.
- A name resolves when it matches exactly, else by its unique end (`SAVE_ALL`), else by its unique start. A name
  that doesn't resolve gets "did you mean" suggestions.
- Some built-ins take their first argument after a dot (`CLICK.OK`, `HELP.CURSOR.DRAG`, `GUIOPEN.FILE`).

**Adding a menu command adds its console command, help and shortcut entry with no extra code.** A new built-in is
one `Builtin` in `CommandSystem::addBuiltins()`, with:

- a summary (`QT_TR_NOOP`, translated into the 9 languages),
- typed arguments (`number`, `text`, `bool`, `choice`, `element`, `key`, `path`) with defaults and choices,
- examples,
- whether it changes data,
- how to undo it.

The help text is generated from these fields.

## GUI elements

`COMMAND.GUI.INSPECT` scans the active window once, only when asked. Nothing is scanned per frame. It numbers:

- buttons, fields, number boxes, choices, sliders, lists and trees, documents, splitter handles, each tab of a tab
  bar, and each item of an open menu;
- any other widget that takes the Tab key.

Each element keeps a `QPointer` and a stable path of object names and class names, such as
`RyteMain/Backdrop/QSplitter/Card/PanelTabs:tab2`. A number that no longer matches a live, visible element is
refused instead of acting on something else. The path also works as a reference, as GUI.TREE prints it.
Translated text is never needed to find an element.

The overlay is a mouse-transparent child of each window. It is painted from the live element rectangles and is
refreshed after each command and on resize.

## Safety

- Commands go through their `QAction`s, so they show the same dialogs and confirmations as the GUI. Dialog
  buttons are pressed by role (`CLICK.OK`, `CLICK.CANCEL`). `GUICLOSE` rejects dialogs (Cancel).
- `MACRO.DELETE` moves a macro to the trash.
- Every command line is appended to `command-log.txt` in the app data folder. `INPUT…` and `SETTING.SET` arguments
  are logged only as a count, and `name=value` arguments named like keys, tokens or passwords are masked. The same
  lines stay out of the saved history.
- Secret settings print as `•••`.
- The pointer commands never leave RYTE's windows.
- Macros are fully expanded before they run, so a syntax error runs nothing. They are capped at 10,000 steps and
  64 call levels, run one step per event-loop turn so the window stays usable, and stop at the first failure unless
  told `ON.ERROR CONTINUE`. **Esc** stops them.
- Over a modal dialog, the console shortcut opens the console in its own window, which is modal over that dialog.
  It goes back into the panel once the dialog closes.

## Checks (CI)

- `tests/tst_commands.cpp`: parser, names, resolving, suggestions, completion, macros, and that the console strings
  are translated in all 9 languages.
- `e2e_keyboard_only` (ctest): the whole app by keyboard. Its `COMMAND.SYSTEM.VALIDATE` step fails when:
  - a built-in lacks help or an example;
  - two commands get the same name;
  - an argument list is malformed;
  - an alias points nowhere.
- `COMMAND.SYSTEM.COVERAGE[.GUI|.FEATURES|.MISSING]` reports the live numbers.
- `e2e_log_center` (ctest): every `COMMAND.LOG.*` group from the console, then checks of the files they leave
  (`tests/e2e/log-center.rytetest`).

## Log Center commands

`COMMAND.LOG.*` (`src/ui/CommandBuiltinsLog.cpp`) drives the Log Center and the log files: open, pause, search,
filter, levels, categories, private/general, compare, flush, rotate, compress, sessions, archives, crash reports,
diagnostics, statistics, export and settings. The table with arguments is in `docs/LOGGING.md`. Every command that
runs, whether typed, from a macro, or by menu name, is also written to the RYTE log (category Command), with the
same arguments hidden as in `command-log.txt`.

## Limits

These are known gaps, not hidden ones:

- **Mouse-only areas are not counted.** An area that is clickable only with the mouse and takes no keyboard focus
  is not found by the scan. This applies to some custom-painted canvas and start-page widgets. The CURSOR commands
  reach such areas by coordinates, but nothing knows what they mean.
- **Drag and drop between widgets is not simulated.** Drag and drop that relies on `QDrag` runs the system's own
  drag loop. `CURSOR.DRAG` sends press, move and release events, which covers drawing, selecting and sliders.
- **Recording covers menu commands and console lines.** Plain clicks on non-command widgets are not recorded.
- **Not all of the spec is implemented:**
  - event-triggered macros;
  - undo of a whole macro;
  - a separate permission model beyond what each command already asks;
  - a dedicated plugin API beyond extension commands.
- **Multi-monitor and HiDPI are untested.** Coordinates are Qt's logical points, and `CURSOR.POSITION` names the
  screen and its scale. Neither setup has been tested on real hardware.
