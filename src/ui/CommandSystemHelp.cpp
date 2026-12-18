// Help made from the registry, the help browser, coverage, and the HELP, LIST, SEARCH and SYSTEM commands.
#include "ui/CommandSystem.h"
#include "ui/CommandSystemGui.h"
#include "ui/MainWindow.h"


#include "core/Keybindings.h"
#include "ui/MainWindowPanels.h"
#include "ui/MenuGrouping.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMetaEnum>
#include <QSaveFile>
#include <QSplitter>
#include <QStandardPaths>
#include <QTextBrowser>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <tuple>

using namespace CommandGui;

QString CommandSystem::help(const QString &name)
{
	const QString full = resolveName(name);
	if (const Builtin *b = builtin(full)) {
		QStringList syntax { QStringLiteral("COMMAND.") + b->name };
		QStringList argLines;
		for (const Arg &a : b->args) {
			syntax << (a.required ? QStringLiteral("<%1>") : QStringLiteral("[%1]")).arg(a.name);
			QString line = QStringLiteral("  %1  %2").arg(a.name, a.type);
			line += a.required ? tr(", required") : tr(", optional");
			if (!a.fallback.isEmpty()) {
				line += tr(", default %1").arg(a.fallback);
			}
			if (!a.choices.isEmpty()) {
				line += tr(", one of %1").arg(a.choices.join(QStringLiteral(" | ")));
			}
			argLines << line;
		}
		QStringList out;
		out << QStringLiteral("COMMAND.") + b->name + QStringLiteral(" — ") + tr(b->summary);
		out << tr("Syntax: %1").arg(syntax.join(QLatin1Char(' ')));
		if (!argLines.isEmpty()) {
			out << tr("Arguments (also as name=value):") << argLines;
		}
		if (!b->examples.isEmpty()) {
			out << tr("Examples:");
			for (const QString &e : b->examples) {
				out << QStringLiteral("  ") + e;
			}
		}
		out << tr("Changes files, settings or documents: %1").arg(b->changesData ? tr("yes") : tr("no"));
		out << tr("Undo: %1").arg(b->undo.isEmpty() ? tr("nothing to undo") : tr(b->undo.toUtf8().constData()));
		if (dottedCommands().contains(b->name)) {
			out << tr("The first argument can also follow a dot: COMMAND.%1.<value>").arg(b->name);
		}
		const QString category = b->name.section(QLatin1Char('.'), 0, 0);
		QStringList related;
		for (const Builtin &o : std::as_const(m_builtins)) {
			if (o.name != b->name && o.name.section(QLatin1Char('.'), 0, 0) == category) {
				related << QStringLiteral("COMMAND.") + o.name;
			}
		}
		if (!related.isEmpty()) {
			out << tr("Related: %1").arg(related.join(QStringLiteral(", ")));
		}
		out << tr("Runs in: every studio, on every system RYTE runs on");
		return out.join(QLatin1Char('\n'));
	}
	if (QAction *a = actionFor(full)) {
		QString label = MenuGrouping::title(a).section(QLatin1Char('\t'), 0, 0);
		label.remove(QLatin1Char('&'));
		QStringList menus;
		for (QObject *o : a->associatedObjects()) {
			for (auto *m = qobject_cast<QMenu *>(o); m; m = qobject_cast<QMenu *>(m->parent())) {
				menus.prepend(m->title().remove(QLatin1Char('&')));
			}
			if (!menus.isEmpty()) {
				break;
			}
		}
		const QList<QKeySequence> keys = Keybindings::effectiveKeys(a);
		QStringList shown;
		for (const QKeySequence &k : keys) {
			shown << Keybindings::displayText(k);
		}
		QStringList out;
		out << QStringLiteral("COMMAND.") + full + QStringLiteral(" — ") + label;
		out << tr("Syntax: COMMAND.%1 (no arguments)").arg(full);
		out << tr("Command id: %1 (keybindings.json)").arg(a->property("commandId").toString());
		if (!menus.isEmpty()) {
			out << tr("Menu: %1").arg(menus.join(QStringLiteral(" › ")));
		}
		out << tr("Shortcut: %1").arg(shown.isEmpty() ? tr("none (File › Preferences › Keyboard Shortcuts sets one)") : shown.join(QStringLiteral(", ")));
		out << tr("Available now: %1").arg(a->isEnabled() ? tr("yes") : tr("no"));
		if (!a->property("extension").toString().isEmpty()) {
			out << tr("From the extension %1").arg(a->property("extension").toString());
		}
		out << tr("Runs the same action as the menu item, with its own confirmations; in the editor, Undo takes back its edits.");
		QStringList related;
		const QString category = full.section(QLatin1Char('.'), 0, 0);
		for (const QString &n : std::as_const(m_names)) {
			if (n != full && n.startsWith(category + QLatin1Char('.')) && related.size() < 6) {
				related << QStringLiteral("COMMAND.") + n;
			}
		}
		if (!related.isEmpty()) {
			out << tr("Related: %1").arg(related.join(QStringLiteral(", ")));
		}
		return out.join(QLatin1Char('\n'));
	}
	if (m_aliases.contains(full)) {
		return tr("COMMAND.%1 is an alias for: %2").arg(full, m_aliases.value(full));
	}
	return QString();
}

QString CommandSystem::helpIndex(const QString &filter)
{
	const QString f = filter.toUpper();
	QMap<QString, int> categories;
	QStringList out;
	for (const QString &n : names()) {
		const QString c = n.section(QLatin1Char('.'), 0, 0);
		if (f.isEmpty()) {
			++categories[c];
		} else if (f == QLatin1String("ALL") || c == f || n.startsWith(f + QLatin1Char('.'))) {
			QString summary;
			if (const Builtin *b = builtin(n)) {
				summary = tr(b->summary);
			} else if (QAction *a = m_actions.value(n)) {
				summary = MenuGrouping::title(a).section(QLatin1Char('\t'), 0, 0).remove(QLatin1Char('&'));
			}
			out << QStringLiteral("COMMAND.%1  —  %2").arg(n, summary);
		}
	}
	if (f.isEmpty()) {
		for (auto it = categories.cbegin(); it != categories.cend(); ++it) {
			out << QStringLiteral("  %1 (%2)").arg(it.key()).arg(it.value());
		}
		out.prepend(tr("%n command(s). COMMAND.LIST.<CATEGORY> lists one group, COMMAND.HELP <name> explains one:", nullptr, int(m_names.size())));
	}
	return out.join(QLatin1Char('\n'));
}

QString CommandSystem::markdownReference()
{
	QStringList md;
	md << QStringLiteral("# RYTE Command Reference") << QString() << tr("Made from the command registry by COMMAND.HELP.EXPORT.") << QString();
	QString category;
	for (const QString &n : names()) {
		const QString c = n.section(QLatin1Char('.'), 0, 0);
		if (c != category) {
			category = c;
			md << QString() << QStringLiteral("## ") + c << QString();
		}
		md << QStringLiteral("### COMMAND.") + n << QString() << QStringLiteral("```") << help(n) << QStringLiteral("```") << QString();
	}
	return md.join(QLatin1Char('\n'));
}

void CommandSystem::openHelpBrowser()
{
	auto *dialog = new QDialog(m_window);
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->setObjectName(QStringLiteral("CommandHelpBrowser"));
	dialog->setWindowTitle(tr("Command Help"));
	dialog->resize(900, 560);
	auto *layout = new QVBoxLayout(dialog);
	auto *search = new QLineEdit(dialog);
	search->setPlaceholderText(tr("Search commands (↓ moves to the list)"));
	auto *split = new QSplitter(dialog);
	auto *list = new QListWidget(split);
	auto *page = new QTextBrowser(split);
	split->setSizes({ 320, 580 });
	layout->addWidget(search);
	layout->addWidget(split, 1);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
	const auto fill = [this, list](const QString &text) {
		list->clear();
		const QStringList words = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
		for (const QString &n : names()) {
			const QString hay = n + QLatin1Char(' ') + help(n).section(QLatin1Char('\n'), 0, 0);
			if (std::all_of(words.cbegin(), words.cend(), [&hay](const QString &w) { return hay.contains(w, Qt::CaseInsensitive); })) {
				list->addItem(n);
			}
		}
		list->setCurrentRow(0);
	};
	connect(search, &QLineEdit::textChanged, dialog, fill);
	connect(list, &QListWidget::currentTextChanged, dialog, [this, page](const QString &n) { page->setPlainText(n.isEmpty() ? QString() : help(n)); });
	search->installEventFilter(dialog);
	connect(search, &QLineEdit::returnPressed, list, [list] { list->setFocus(); });
	fill(QString());
	dialog->show();
	search->setFocus();
}

// ---------------------------------------------------------------------------
// Coverage
// ---------------------------------------------------------------------------

CommandSystem::Coverage CommandSystem::coverage()
{
	rebuild();
	Coverage c;
	c.commands = int(m_actions.size());
	c.builtins = int(m_builtins.size());
	c.duplicates = int(m_duplicateOf.size());
	for (const Builtin &b : std::as_const(m_builtins)) {
		if (b.summary && *b.summary && !b.examples.isEmpty() && b.run) {
			++c.withHelp;
		} else {
			c.missing << tr("COMMAND.%1 has no help or example").arg(b.name);
		}
	}
	c.withHelp += c.commands; // a menu command's help comes from its menu, id and keys
	for (auto it = m_duplicateOf.cbegin(); it != m_duplicateOf.cend(); ++it) {
		c.missing << tr("\"%1\" has the same name as another command (%2); only the first is reachable by name").arg(it.key(), it.value());
	}
	for (auto it = m_aliases.cbegin(); it != m_aliases.cend(); ++it) {
		const QString target = CommandLine::parse(it.value()).name;
		if (resolveName(target).isEmpty()) {
			c.missing << tr("The alias %1 points to %2, which doesn't exist").arg(it.key(), target);
		}
	}
	QList<Element> all;
	for (QWidget *w : QApplication::topLevelWidgets()) {
		if (w->isVisible() && w != m_consoleWindow) {
			collect(w, all, w->objectName().isEmpty() ? QString::fromLatin1(w->metaObject()->className()) : w->objectName());
		}
	}
	c.elements = int(all.size());
	for (const Element &e : std::as_const(all)) {
		const bool typed = e.action || e.tab >= 0 || !kindOf(e.widget).isEmpty();
		if (typed) {
			++c.byAction;
		}
		if (e.widget->focusPolicy() & Qt::TabFocus) {
			++c.byKeyboard;
		}
		if (!typed) {
			// A custom widget: FOCUS, INPUT.KEY and the CURSOR commands reach it, nothing knows its meaning.
			++c.pointerOnly;
			c.pointerOnlyList << tr("%1 (%2): focus, keys and pointer only").arg(e.path, QString::fromLatin1(e.widget->metaObject()->className()));
		}
	}
	return c;
}

// ---------------------------------------------------------------------------
// The built-in commands
// ---------------------------------------------------------------------------
void CommandSystem::addHelpBuiltins()
{
	// Help and finding commands.
	m_builtins << Builtin { QStringLiteral("HELP"), QT_TR_NOOP("Explain a command, or an element by its number"), { { QStringLiteral("name"), QStringLiteral("text"), false } },
		{ QStringLiteral("COMMAND.HELP CURSOR.DRAG"), QStringLiteral("COMMAND.HELP.GUIOPEN"), QStringLiteral("COMMAND.HELP 15") }, false, QString(), [this](const CommandLine::Call &c) {
			const QString arg = c.args.value(0).toUpper();
			if (arg.isEmpty()) {
				return Result { true, helpIndex() };
			}
			if (arg == QLatin1String("ALL")) {
				return Result { true, helpIndex(QStringLiteral("ALL")) };
			}
			if (arg == QLatin1String("CURRENT")) {
				return execute(QStringLiteral("COMMAND.LIST.CURRENT"));
			}
			if (arg == QLatin1String("BROWSER")) {
				openHelpBrowser();
				return Result {};
			}
			bool number = false;
			const int n = arg.toInt(&number);
			if (number) {
				QString error;
				Element *e = element(arg, &error);
				return e ? Result { true, describe(n, *e) } : Result { false, error };
			}
			const QString text = help(arg);
			if (!text.isEmpty()) {
				return Result { true, text };
			}
			const QString group = helpIndex(arg);
			return group.isEmpty() ? Result { false, tr("No command or group %1").arg(arg) } : Result { true, group };
		} };
	m_builtins << Builtin { QStringLiteral("HELP.EXPORT"), QT_TR_NOOP("Write the whole command reference to a Markdown file"), { { QStringLiteral("path"), QStringLiteral("path") } },
		{ QStringLiteral("COMMAND.HELP.EXPORT ~/ryte-commands.md") }, true, QT_TR_NOOP("delete the file"), [this](const CommandLine::Call &c) {
			QString path = c.args.value(0);
			if (path.startsWith(QLatin1String("~/"))) {
				path = QDir::homePath() + path.mid(1);
			}
			QSaveFile f(path);
			if (!f.open(QIODevice::WriteOnly) || f.write(markdownReference().toUtf8()) < 0 || !f.commit()) {
				return Result { false, tr("Could not write %1").arg(path) };
			}
			return Result { true, tr("Wrote %1").arg(QDir::toNativeSeparators(path)) };
		} };
	m_builtins << Builtin { QStringLiteral("LIST"), QT_TR_NOOP("List the command groups, one group, every command (ALL) or what works now (CURRENT)"),
		{ { QStringLiteral("group"), QStringLiteral("text"), false } }, { QStringLiteral("COMMAND.LIST"), QStringLiteral("COMMAND.LIST.GIT"), QStringLiteral("COMMAND.LIST.CURRENT") },
		false, QString(), [this](const CommandLine::Call &c) {
			const QString group = c.args.value(0).toUpper();
			if (group != QLatin1String("CURRENT")) {
				return Result { true, helpIndex(group) };
			}
			QStringList out;
			QWidget *focus = QApplication::focusWidget();
			out << tr("Window: %1").arg(activeWindow()->windowTitle());
			if (focus) {
				out << tr("Focus: %1 %2").arg(QString::fromLatin1(focus->metaObject()->className()), focus->objectName());
			}
			if (QWidget *modal = modalWidget()) {
				QStringList roles;
				for (QDialogButtonBox *box : modal->findChildren<QDialogButtonBox *>()) {
					for (QAbstractButton *b : box->buttons()) {
						const QMetaEnum e = QDialogButtonBox::staticMetaObject.enumerator(QDialogButtonBox::staticMetaObject.indexOfEnumerator("StandardButtons"));
						const char *key = e.valueToKey(box->standardButton(b));
						roles << QStringLiteral("COMMAND.CLICK.%1").arg(key ? QString::fromLatin1(key).toUpper() : CommandLine::slug(b->text()));
					}
				}
				out << tr("Dialog buttons: %1").arg(roles.isEmpty() ? tr("none (COMMAND.GUICLOSE.CURRENT closes it)") : roles.join(QStringLiteral(", ")));
			}
			int enabled = 0;
			QStringList editing;
			for (auto it = m_actions.cbegin(); it != m_actions.cend(); ++it) {
				if (it.value() && it.value()->isEnabled()) {
					++enabled;
				}
			}
			out << tr("%n menu command(s) can run now (COMMAND.LIST.ALL lists them)", nullptr, enabled);
			return Result { true, out.join(QLatin1Char('\n')) };
		} };
	m_builtins << Builtin { QStringLiteral("SEARCH"), QT_TR_NOOP("Find commands by words in their name, menu text (in your language) or help"), { { QStringLiteral("words"), QStringLiteral("text") } },
		{ QStringLiteral("COMMAND.SEARCH \"save all\""), QStringLiteral("COMMAND.SEARCH \"파일 저장\"") }, false, QString(), [this](const CommandLine::Call &c) {
			const QStringList words = c.args.join(QLatin1Char(' ')).split(QLatin1Char(' '), Qt::SkipEmptyParts);
			QList<QPair<int, QString>> hits;
			for (const QString &n : names()) {
				QString hay = n + QLatin1Char(' ') + help(n).section(QLatin1Char('\n'), 0, 0);
				if (QAction *a = m_actions.value(n)) {
					hay += QLatin1Char(' ') + a->property("commandId").toString();
				} else if (const Builtin *b = builtin(n)) {
					hay += QLatin1Char(' ') + QString::fromUtf8(b->summary);
				}
				const int matched = int(std::count_if(words.cbegin(), words.cend(), [&hay](const QString &w) { return hay.contains(w, Qt::CaseInsensitive); }));
				if (matched > 0) {
					hits << qMakePair(-matched, QStringLiteral("COMMAND.%1  —  %2").arg(n, help(n).section(QLatin1Char('\n'), 0, 0).section(QStringLiteral(" — "), 1)));
				}
			}
			std::stable_sort(hits.begin(), hits.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
			QStringList out;
			for (int i = 0; i < hits.size() && i < 40; ++i) {
				out << hits.at(i).second;
			}
			return out.isEmpty() ? Result { false, tr("No command matches") } : Result { true, out.join(QLatin1Char('\n')) };
		} };

}

void CommandSystem::addCheckBuiltins()
{
	// Checks.
	m_builtins << Builtin { QStringLiteral("SYSTEM.COVERAGE"), QT_TR_NOOP("Report how much of the screen and of RYTE's features commands reach (GUI, FEATURES or MISSING)"),
		{ { QStringLiteral("part"), QStringLiteral("choice"), false, QStringLiteral("ALL"), { QStringLiteral("ALL"), QStringLiteral("GUI"), QStringLiteral("FEATURES"), QStringLiteral("MISSING") } } },
		{ QStringLiteral("COMMAND.SYSTEM.COVERAGE"), QStringLiteral("COMMAND.SYSTEM.COVERAGE.MISSING") }, false, QString(), [this](const CommandLine::Call &c) {
			const Coverage cov = coverage();
			const QString part = c.args.value(0);
			const auto pct = [](int a, int b) { return b == 0 ? QStringLiteral("100") : QString::number(100.0 * a / b, 'f', 1); };
			QStringList out;
			if (part == QLatin1String("ALL") || part == QLatin1String("FEATURES")) {
				out << tr("Features: %1 menu commands and %2 built-in commands, %3 with help (%4%), %5 names taken twice")
						.arg(cov.commands).arg(cov.builtins).arg(cov.withHelp).arg(pct(cov.withHelp, cov.commands + cov.builtins)).arg(cov.duplicates);
			}
			if (part == QLatin1String("ALL") || part == QLatin1String("GUI")) {
				out << tr("Screen: %1 elements in the open windows; %2 (%3%) have typed commands (CLICK, INPUT, SETVALUE, TOGGLE), %4 take the Tab key, %5 only focus, keys and the pointer")
						.arg(cov.elements).arg(cov.byAction).arg(pct(cov.byAction, cov.elements)).arg(cov.byKeyboard).arg(cov.pointerOnly);
			}
			if (part == QLatin1String("MISSING")) {
				const QStringList all = cov.missing + cov.pointerOnlyList;
				out << (all.isEmpty() ? tr("Nothing missing") : all.join(QLatin1Char('\n')));
			}
			return Result { true, out.join(QLatin1Char('\n')) };
		} };
	m_builtins << Builtin { QStringLiteral("SYSTEM.VALIDATE"), QT_TR_NOOP("Check the registry: every command named once, with help, an example and valid arguments, aliases pointing somewhere"),
		{}, { QStringLiteral("COMMAND.SYSTEM.VALIDATE") }, false, QString(), [this](const CommandLine::Call &) {
			const Coverage cov = coverage();
			QStringList problems;
			QSet<QString> seen;
			for (const Builtin &b : std::as_const(m_builtins)) {
				if (seen.contains(b.name)) {
					problems << tr("COMMAND.%1 is defined twice").arg(b.name);
				}
				seen.insert(b.name);
				bool optional = false;
				for (const Arg &a : b.args) {
					if (a.required && optional) {
						problems << tr("COMMAND.%1: a required argument comes after an optional one").arg(b.name);
					}
					optional = optional || !a.required;
					if (a.type == QLatin1String("choice") && a.choices.isEmpty()) {
						problems << tr("COMMAND.%1: <%2> has no choices").arg(b.name, a.name);
					}
				}
			}
			problems << cov.missing;
			return problems.isEmpty() ? Result { true, tr("The registry is valid: %1 commands").arg(cov.commands + cov.builtins) } : Result { false, problems.join(QLatin1Char('\n')) };
		} };
	m_builtins << Builtin { QStringLiteral("SYSTEM.DIAGNOSTICS"), QT_TR_NOOP("Time the registry, the screen scan and the help, and show where the log and macros are"), {},
		{ QStringLiteral("COMMAND.SYSTEM.DIAGNOSTICS") }, false, QString(), [this](const CommandLine::Call &) {
			QElapsedTimer t;
			t.start();
			m_actionCount = -1;
			rebuild();
			const qint64 registry = t.restart();
			QList<Element> all;
			for (QWidget *w : QApplication::topLevelWidgets()) {
				if (w->isVisible()) {
					collect(w, all, QString());
				}
			}
			const qint64 scan = t.restart();
			const int helpSize = int(markdownReference().size());
			const qint64 helpTime = t.elapsed();
			return Result { true, tr("Registry: %1 names in %2 ms\nScreen scan: %3 elements in %4 ms (only when asked, never per frame)\nWhole help: %5 KB in %6 ms\nLog: %7\nMacros: %8")
						 .arg(m_names.size()).arg(registry).arg(all.size()).arg(scan).arg(helpSize / 1024).arg(helpTime)
						 .arg(QDir::toNativeSeparators(stateDir(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/command-log.txt")))
						 .arg(QDir::toNativeSeparators(QFileInfo(macroPath(QStringLiteral("x"))).absolutePath())) };
		} };
}
