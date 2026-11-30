#include "ui/CommandSystem.h"

#include "core/Keybindings.h"
#include "core/Settings.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "terminal/TerminalPanel.h"
#include "theme/ThemeManager.h"
#include "ui/CommandConsole.h"
#include "ui/MainWindow.h"
#include "ui/MainWindowPanels.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMetaEnum>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QScreen>
#include <QScrollBar>
#include <QSpinBox>
#include <QSplitter>
#include <QSplitterHandle>
#include <QStandardPaths>
#include <QTabBar>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTextEdit>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <QRegularExpression>

#include <algorithm>
#include <functional>
#include <tuple>

namespace {

// Numbers over the elements GUI.INSPECT found; transparent to the mouse, painted only when asked.
class InspectOverlay : public QWidget
{
public:
	InspectOverlay(QWidget *window, std::function<QList<QPair<int, QRect>>()> items)
		: QWidget(window)
		, m_items(std::move(items))
	{
		setObjectName(QStringLiteral("CommandInspectOverlay"));
		setAttribute(Qt::WA_TransparentForMouseEvents);
		setAttribute(Qt::WA_NoSystemBackground);
		setFocusPolicy(Qt::NoFocus);
		setGeometry(window->rect());
		raise();
		show();
	}
	void flash(const QRect &global)
	{
		m_flash = global;
		update();
		QTimer::singleShot(1500, this, [this] {
			m_flash = QRect();
			update();
		});
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		const Theme &t = RYTE_THEME.theme();
		QFont f = font();
		f.setPixelSize(10);
		f.setBold(true);
		p.setFont(f);
		const QFontMetrics fm(f);
		for (const auto &[number, global] : m_items()) {
			const QRect r(mapFromGlobal(global.topLeft()), global.size());
			if (!rect().intersects(r)) {
				continue;
			}
			const QString label = QString::number(number);
			const QRect badge(r.topLeft(), QSize(fm.horizontalAdvance(label) + 6, fm.height() + 2));
			p.setPen(Qt::NoPen);
			p.setBrush(t.color("accent"));
			p.drawRoundedRect(badge, 3, 3);
			p.setPen(t.color("accentText"));
			p.drawText(badge, Qt::AlignCenter, label);
		}
		if (!m_flash.isNull()) {
			p.setPen(QPen(t.color("warning"), 2));
			p.setBrush(Qt::NoBrush);
			p.drawRect(QRect(mapFromGlobal(m_flash.topLeft()), m_flash.size()).adjusted(1, 1, -1, -1));
		}
	}

private:
	std::function<QList<QPair<int, QRect>>()> m_items;
	QRect m_flash;
};

QString stateDir(QStandardPaths::StandardLocation where)
{
	const QString dir = QStandardPaths::writableLocation(where);
	QDir().mkpath(dir);
	return dir;
}

bool isSecretArg(const QString &key)
{
	static const QStringList words { QStringLiteral("password"), QStringLiteral("token"), QStringLiteral("secret"), QStringLiteral("key"), QStringLiteral("apikey") };
	return std::any_of(words.cbegin(), words.cend(), [&key](const QString &w) { return key.contains(w, Qt::CaseInsensitive); });
}

// What a QKeySequence string means, accepting the names people type: ENTER, ESC, CTRL+S.
QKeySequence keySequence(QString text)
{
	text.replace(QRegularExpression(QStringLiteral("\\bENTER\\b"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("Return"));
	text.replace(QRegularExpression(QStringLiteral("\\bESC\\b"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("Escape"));
	text.replace(QRegularExpression(QStringLiteral("\\bCMD\\b"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("Ctrl"));
	return QKeySequence::fromString(text, QKeySequence::PortableText);
}

QWidget *topWindowAt(const QPoint &global)
{
	QList<QWidget *> order;
	if (QWidget *popup = QApplication::activePopupWidget()) {
		order << popup;
	}
	if (QWidget *modal = QApplication::activeModalWidget()) {
		order << modal;
	}
	if (QWidget *active = QApplication::activeWindow()) {
		order << active;
	}
	const QList<QWidget *> tops = QApplication::topLevelWidgets();
	for (auto it = tops.crbegin(); it != tops.crend(); ++it) {
		order << *it;
	}
	for (QWidget *w : std::as_const(order)) {
		if (w->isVisible() && w->isWindow() && QRect(w->mapToGlobal(QPoint()), w->size()).contains(global)) {
			QWidget *child = w->childAt(w->mapFromGlobal(global));
			return child ? child : w;
		}
	}
	return nullptr;
}

QString widgetText(QWidget *w)
{
	if (auto *b = qobject_cast<QAbstractButton *>(w)) {
		return b->text();
	}
	if (auto *l = qobject_cast<QLineEdit *>(w)) {
		return l->echoMode() == QLineEdit::Normal ? l->text() : QStringLiteral("•••");
	}
	if (auto *c = qobject_cast<QComboBox *>(w)) {
		return c->currentText();
	}
	if (auto *l = qobject_cast<QLabel *>(w)) {
		return l->text();
	}
	return QString();
}

// The typed handling an element gets beyond focus and the pointer.
QString kindOf(QWidget *w)
{
	if (qobject_cast<QAbstractButton *>(w)) {
		return QStringLiteral("button");
	}
	if (qobject_cast<QLineEdit *>(w)) {
		return QStringLiteral("text");
	}
	if (qobject_cast<QAbstractSpinBox *>(w)) {
		return QStringLiteral("number");
	}
	if (qobject_cast<QComboBox *>(w)) {
		return QStringLiteral("choice");
	}
	if (qobject_cast<QAbstractSlider *>(w)) {
		return QStringLiteral("slider");
	}
	if (qobject_cast<QAbstractItemView *>(w)) {
		return QStringLiteral("list");
	}
	if (qobject_cast<QPlainTextEdit *>(w) || qobject_cast<QTextEdit *>(w)) {
		return QStringLiteral("document");
	}
	if (qobject_cast<QSplitterHandle *>(w)) {
		return QStringLiteral("splitter");
	}
	if (qobject_cast<QTabBar *>(w) || qobject_cast<QTabWidget *>(w)) {
		return QStringLiteral("tabs");
	}
	return QString();
}

void commitText(QWidget *target, const QString &text)
{
	if (target->testAttribute(Qt::WA_InputMethodEnabled)) {
		QInputMethodEvent event;
		event.setCommitString(text);
		QApplication::sendEvent(target, &event);
		return;
	}
	for (const QChar ch : text) {
		QKeyEvent press(QEvent::KeyPress, ch == QLatin1Char('\n') ? Qt::Key_Return : ch.toUpper().unicode(), Qt::NoModifier, QString(ch));
		QApplication::sendEvent(target, &press);
	}
}

QString valueText(const QString &key)
{
	const QVariant v = Settings::value(key);
	if (v.typeId() == QMetaType::QVariantList || v.typeId() == QMetaType::QStringList || v.typeId() == QMetaType::QVariantMap) {
		return QString::fromUtf8(QJsonDocument::fromVariant(v).toJson(QJsonDocument::Compact));
	}
	return v.toString();
}

} // namespace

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
static const QStringList kDotted { QStringLiteral("HELP"), QStringLiteral("CLICK"), QStringLiteral("GUIOPEN"), QStringLiteral("GUICLOSE"),
	QStringLiteral("STUDIO.SWITCH"), QStringLiteral("LIST"), QStringLiteral("FOCUS"), QStringLiteral("SCROLL"), QStringLiteral("GUI.INSPECT"),
	QStringLiteral("SYSTEM.COVERAGE"), QStringLiteral("CONSOLE"), QStringLiteral("ON.ERROR") };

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
	for (const QString &d : kDotted) {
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
		if (full != call.name && kDotted.contains(full) && call.name.startsWith(full + QLatin1Char('.'))) {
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
		return { false, tr("%1 is not available right now").arg(a->text().remove(QLatin1Char('&'))) };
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
	return { true, tr("Ran COMMAND.%1 (%2)").arg(m_actions.key(a), a->text().remove(QLatin1Char('&')).section(QLatin1Char('\t'), 0, 0)) };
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

QWidget *CommandSystem::modalWidget() const
{
	QWidget *modal = QApplication::activeModalWidget();
	if (modal && modal == m_consoleWindow) {
		return m_modalUnder; // the console's own window sits over the dialog it works on
	}
	return modal;
}

QWidget *CommandSystem::activeWindow() const
{
	if (QWidget *popup = QApplication::activePopupWidget()) {
		return popup;
	}
	if (QWidget *modal = modalWidget()) {
		return modal;
	}
	QWidget *active = QApplication::activeWindow();
	return active && active != m_consoleWindow ? active : m_window;
}

void CommandSystem::collect(QWidget *root, QList<Element> &out, const QString &path)
{
	QHash<QString, int> seen;
	for (QObject *o : root->children()) {
		auto *w = qobject_cast<QWidget *>(o);
		if (!w || w->isWindow() || !w->isVisible() || w->objectName() == QLatin1String("CommandInspectOverlay")) {
			continue;
		}
		QString part = w->objectName().isEmpty() ? QString::fromLatin1(w->metaObject()->className()) : w->objectName();
		const int n = seen[part]++;
		if (n > 0) {
			part += QStringLiteral("[%1]").arg(n);
		}
		const QString here = path + QLatin1Char('/') + part;
		const bool shown = !w->visibleRegion().isEmpty();
		if (auto *bar = qobject_cast<QTabBar *>(w)) {
			for (int i = 0; i < bar->count(); ++i) {
				if (shown && bar->isTabVisible(i)) {
					out << Element { w, nullptr, i, here + QStringLiteral(":tab%1").arg(i) };
				}
			}
			continue;
		}
		if (auto *bar = qobject_cast<QMenuBar *>(w); bar && !bar->isNativeMenuBar()) {
			for (QAction *a : bar->actions()) {
				if (a->isVisible() && !a->isSeparator()) {
					out << Element { w, a, -1, here + QLatin1Char(':') + CommandLine::slug(a->text()) };
				}
			}
			continue;
		}
		const bool interactive = !kindOf(w).isEmpty() || (w->focusPolicy() & Qt::TabFocus);
		if (shown && interactive && w->width() > 2 && w->height() > 2) {
			out << Element { w, nullptr, -1, here };
		}
		collect(w, out, here);
	}
}

void CommandSystem::showInspect(bool allWindows, QWidget *within)
{
	hideInspect();
	m_elements.clear();
	QList<QWidget *> windows;
	if (allWindows) {
		for (QWidget *w : QApplication::topLevelWidgets()) {
			if (w->isVisible() && w != m_consoleWindow) {
				windows << w;
			}
		}
	} else {
		windows << activeWindow();
		if (QWidget *popup = QApplication::activePopupWidget(); popup && !windows.contains(popup)) {
			windows << popup;
		}
	}
	for (QWidget *w : std::as_const(windows)) {
		const QString name = w->objectName().isEmpty() ? QString::fromLatin1(w->metaObject()->className()) : w->objectName();
		if (auto *menu = qobject_cast<QMenu *>(w)) {
			for (QAction *a : menu->actions()) {
				if (a->isVisible() && !a->isSeparator()) {
					m_elements << Element { w, a, -1, name + QLatin1Char(':') + CommandLine::slug(a->text()) };
				}
			}
			continue;
		}
		collect(w, m_elements, name);
	}
	if (within) {
		m_elements.erase(std::remove_if(m_elements.begin(), m_elements.end(), [within](const Element &e) { return !e.widget || !within->isAncestorOf(e.widget); }),
			m_elements.end());
	}
	QSet<QWidget *> covered;
	for (const Element &e : std::as_const(m_elements)) {
		if (e.widget && !covered.contains(e.widget->window())) {
			covered.insert(e.widget->window());
			QWidget *window = e.widget->window();
			m_overlays << new InspectOverlay(window, [this, window] {
				QList<QPair<int, QRect>> items;
				for (int i = 0; i < m_elements.size(); ++i) {
					if (m_elements.at(i).widget && m_elements.at(i).widget->window() == window) {
						items << qMakePair(i + 1, elementRect(m_elements.at(i)));
					}
				}
				return items;
			});
		}
	}
}

void CommandSystem::hideInspect()
{
	for (const QPointer<QWidget> &o : std::as_const(m_overlays)) {
		delete o.data();
	}
	m_overlays.clear();
}

QRect CommandSystem::elementRect(const Element &e) const
{
	QWidget *w = e.widget;
	if (!w) {
		return QRect();
	}
	QRect local = w->rect();
	if (e.tab >= 0) {
		local = static_cast<QTabBar *>(w)->tabRect(e.tab);
	} else if (e.action) {
		if (auto *menu = qobject_cast<QMenu *>(w)) {
			local = menu->actionGeometry(e.action);
		} else if (auto *bar = qobject_cast<QMenuBar *>(w)) {
			local = bar->actionGeometry(e.action);
		}
	}
	return QRect(w->mapToGlobal(local.topLeft()), local.size());
}

CommandSystem::Element *CommandSystem::element(const QString &ref, QString *error)
{
	bool isNumber = false;
	const int n = ref.toInt(&isNumber);
	if (isNumber) {
		if (n < 1 || n > m_elements.size()) {
			*error = m_elements.isEmpty() ? tr("No numbers yet: run COMMAND.GUI.INSPECT first") : tr("No element %1 (1 to %2)").arg(n).arg(m_elements.size());
			return nullptr;
		}
		Element &e = m_elements[n - 1];
		// The screen changed since GUI.INSPECT: the number must not land on something else.
		if (!e.widget || !e.widget->isVisible() || (e.action && !e.widget->actions().contains(e.action.data()))
			|| (e.tab >= 0 && e.tab >= static_cast<QTabBar *>(e.widget.data())->count())) {
			*error = tr("Element %1 is no longer on screen; run COMMAND.GUI.INSPECT again").arg(n);
			return nullptr;
		}
		return &e;
	}
	// A path (or its end) or an object name, as GUI.TREE prints them.
	QList<Element> all;
	for (QWidget *w : QApplication::topLevelWidgets()) {
		if (w->isVisible()) {
			collect(w, all, w->objectName().isEmpty() ? QString::fromLatin1(w->metaObject()->className()) : w->objectName());
		}
	}
	for (const Element &e : std::as_const(all)) {
		if (e.path == ref || e.path.endsWith(QLatin1Char('/') + ref)) {
			m_elements << e;
			return &m_elements.last();
		}
	}
	*error = tr("No element \"%1\" (use a number from GUI.INSPECT or a path from GUI.TREE)").arg(ref);
	return nullptr;
}

QString CommandSystem::describe(int number, const Element &e)
{
	QWidget *w = e.widget;
	const QRect g = elementRect(e);
	QStringList lines;
	lines << QStringLiteral("#%1  %2").arg(number).arg(e.path);
	lines << tr("Type: %1%2").arg(QString::fromLatin1(w->metaObject()->className()), kindOf(w).isEmpty() ? QString() : QStringLiteral(" (") + kindOf(w) + QLatin1Char(')'));
	QString text = e.action ? e.action->text() : e.tab >= 0 ? static_cast<QTabBar *>(w)->tabText(e.tab) : widgetText(w);
	text.remove(QLatin1Char('&'));
	if (!text.isEmpty()) {
		lines << tr("Text: %1").arg(text.left(120));
	}
	if (!w->toolTip().isEmpty()) {
		lines << tr("Tooltip: %1").arg(w->toolTip().left(120));
	}
	if (!w->accessibleName().isEmpty()) {
		lines << tr("Accessible name: %1").arg(w->accessibleName());
	}
	QStringList state;
	state << (w->isEnabled() && (!e.action || e.action->isEnabled()) ? tr("enabled") : tr("disabled"));
	if (w->hasFocus()) {
		state << tr("has focus");
	}
	if (auto *b = qobject_cast<QAbstractButton *>(w); b && b->isCheckable()) {
		state << (b->isChecked() ? tr("checked") : tr("not checked"));
	}
	if (auto *s = qobject_cast<QAbstractSlider *>(w)) {
		state << tr("value %1 (%2 to %3)").arg(s->value()).arg(s->minimum()).arg(s->maximum());
	}
	if (auto *s = qobject_cast<QSpinBox *>(w)) {
		state << tr("value %1 (%2 to %3)").arg(s->value()).arg(s->minimum()).arg(s->maximum());
	}
	lines << tr("State: %1").arg(state.join(QStringLiteral(", ")));
	const QPoint inWindow = w->window()->mapFromGlobal(g.topLeft());
	lines << tr("Place: %1,%2 in the window, %3,%4 on screen, size %5×%6").arg(inWindow.x()).arg(inWindow.y()).arg(g.x()).arg(g.y()).arg(g.width()).arg(g.height());
	int parent = 0;
	QStringList children;
	for (int i = 0; i < m_elements.size(); ++i) {
		QWidget *o = m_elements.at(i).widget;
		if (o && o != w && o->isAncestorOf(w)) {
			parent = i + 1;
		}
		if (o && o != w && w->isAncestorOf(o)) {
			children << QString::number(i + 1);
		}
	}
	if (parent) {
		lines << tr("Inside: #%1").arg(parent);
	}
	if (!children.isEmpty()) {
		lines << tr("Contains: %1").arg(children.mid(0, 30).join(QStringLiteral(" ")));
	}
	const QString kind = e.action || e.tab >= 0 ? QStringLiteral("button") : kindOf(w);
	QStringList verbs { QStringLiteral("CLICK"), QStringLiteral("RIGHTCLICK"), QStringLiteral("FOCUS"), QStringLiteral("HIGHLIGHT") };
	if (kind == QLatin1String("text") || kind == QLatin1String("number") || kind == QLatin1String("document")) {
		verbs << QStringLiteral("INPUT");
	}
	if (!kind.isEmpty() && kind != QLatin1String("button")) {
		verbs << QStringLiteral("SETVALUE");
	}
	if (auto *b = qobject_cast<QAbstractButton *>(w); (b && b->isCheckable()) || (e.action && e.action->isCheckable())) {
		verbs << QStringLiteral("TOGGLE");
	}
	lines << tr("Commands: %1").arg(verbs.join(QStringLiteral(", ")));
	QAction *command = e.action;
	if (auto *tool = qobject_cast<QAbstractButton *>(w); !command && tool) {
		const QList<QAction *> acts = tool->actions();
		command = acts.isEmpty() ? nullptr : acts.first();
	}
	if (command) {
		rebuild();
		const QString name = m_actions.key(command);
		if (!name.isEmpty()) {
			lines << tr("Same as: COMMAND.%1").arg(name);
		}
	}
	return lines.join(QLatin1Char('\n'));
}

// ---------------------------------------------------------------------------
// The pointer (inside RYTE's windows only)
// ---------------------------------------------------------------------------

void CommandSystem::sendMouse(int type, Qt::MouseButton button)
{
	if (!m_pointerWindow) {
		m_pointerWindow = activeWindow();
	}
	const QPoint global = m_pointerWindow->mapToGlobal(m_pointer);
	QWidget *target = (m_buttons != Qt::NoButton || type == QEvent::MouseButtonRelease) && m_pressTarget ? m_pressTarget.data() : topWindowAt(global);
	if (!target) {
		return;
	}
	if (type == QEvent::MouseButtonPress) {
		m_buttons |= button;
		m_pressTarget = target;
	} else if (type == QEvent::MouseButtonRelease) {
		m_buttons &= ~button;
	}
	QMouseEvent event(QEvent::Type(type), target->mapFromGlobal(QPointF(global)), target->window()->mapFromGlobal(QPointF(global)), QPointF(global), button,
		m_buttons, QApplication::keyboardModifiers());
	QApplication::sendEvent(target, &event);
	if (type == QEvent::MouseButtonRelease && m_buttons == Qt::NoButton) {
		m_pressTarget.clear();
	}
}

CommandSystem::Result CommandSystem::pointer(const QString &kind, Qt::MouseButton button, int clicks)
{
	if (!m_pointerWindow) {
		m_pointerWindow = activeWindow();
	}
	const QPoint global = m_pointerWindow->mapToGlobal(m_pointer);
	QWidget *target = topWindowAt(global);
	if (!target) {
		return { false, tr("The pointer is outside RYTE's windows (%1, %2)").arg(m_pointer.x()).arg(m_pointer.y()) };
	}
	if (kind == QLatin1String("PRESS")) {
		sendMouse(QEvent::MouseButtonPress, button);
	} else if (kind == QLatin1String("RELEASE")) {
		sendMouse(QEvent::MouseButtonRelease, button);
	} else if (kind == QLatin1String("HOVER")) {
		sendMouse(QEvent::MouseMove, Qt::NoButton);
		QCoreApplication::postEvent(target, new QHelpEvent(QEvent::ToolTip, target->mapFromGlobal(global), global));
	} else {
		for (int i = 0; i < clicks; ++i) {
			sendMouse(QEvent::MouseButtonPress, button);
			if (i == 1) {
				sendMouse(QEvent::MouseButtonDblClick, button);
			}
			sendMouse(QEvent::MouseButtonRelease, button);
		}
		if (button == Qt::RightButton && target) {
			QCoreApplication::postEvent(target, new QContextMenuEvent(QContextMenuEvent::Mouse, target->mapFromGlobal(global), global));
		}
	}
	return { true, tr("%1 at %2, %3 on %4").arg(kind.toLower()).arg(m_pointer.x()).arg(m_pointer.y()).arg(QString::fromLatin1(target->metaObject()->className())) };
}

// ---------------------------------------------------------------------------
// State, history and the log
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
		if (kDotted.contains(b->name)) {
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
		QString label = a->text().section(QLatin1Char('\t'), 0, 0);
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
				summary = a->text().section(QLatin1Char('\t'), 0, 0).remove(QLatin1Char('&'));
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

void CommandSystem::addBuiltins()
{
	const QStringList buttons { QStringLiteral("LEFT"), QStringLiteral("RIGHT"), QStringLiteral("MIDDLE") };
	const auto button = [](const QString &b) { return b == QLatin1String("RIGHT") ? Qt::RightButton : b == QLatin1String("MIDDLE") ? Qt::MiddleButton : Qt::LeftButton; };
	const auto onElement = [this](const CommandLine::Call &c, std::function<Result(Element &)> fn) -> Result {
		QString error;
		Element *e = element(c.args.value(0), &error);
		if (!e) {
			return { false, error };
		}
		return fn(*e);
	};
	const auto truthy = [](const QString &v) { return QStringList { QStringLiteral("true"), QStringLiteral("on"), QStringLiteral("1"), QStringLiteral("yes") }.contains(v.toLower()); };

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

	// The screen: numbers, the tree, and acting on elements.
	m_builtins << Builtin { QStringLiteral("GUI.INSPECT"), QT_TR_NOOP("Number what can be used on screen (CURRENT: only the focused area, ALL: every window, OFF: hide)"),
		{ { QStringLiteral("scope"), QStringLiteral("choice"), false, QString(), { QStringLiteral("WINDOW"), QStringLiteral("ALL"), QStringLiteral("CURRENT"), QStringLiteral("OFF") } } },
		{ QStringLiteral("COMMAND.GUI.INSPECT"), QStringLiteral("COMMAND.GUI.INSPECT.ALL"), QStringLiteral("COMMAND.GUI.INSPECT.OFF") }, false, QString(), [this](const CommandLine::Call &c) {
			const QString scope = c.args.value(0);
			if (scope == QLatin1String("OFF")) {
				hideInspect();
				return Result { true, tr("Numbers hidden") };
			}
			QWidget *within = nullptr;
			if (scope == QLatin1String("CURRENT")) {
				// The focused area: up from the focus to the part of the window a splitter or a stack holds.
				for (QWidget *w = QApplication::focusWidget(); w && !w->isWindow(); w = w->parentWidget()) {
					within = w;
					if (qobject_cast<QSplitter *>(w->parentWidget()) || qobject_cast<QTabWidget *>(w->parentWidget()->parentWidget())) {
						break;
					}
				}
			}
			QElapsedTimer t;
			t.start();
			showInspect(scope == QLatin1String("ALL"), within);
			return Result { true, tr("%n element(s) numbered in %1 ms. COMMAND.GUI.LIST names them, COMMAND.CLICK <number> uses one.", nullptr, int(m_elements.size())).arg(t.elapsed()) };
		} };
	m_builtins << Builtin { QStringLiteral("GUI.LIST"), QT_TR_NOOP("List the numbered elements with their type and text"), {}, { QStringLiteral("COMMAND.GUI.LIST") }, false, QString(),
		[this](const CommandLine::Call &) {
			if (m_elements.isEmpty()) {
				showInspect(false);
			}
			QStringList out;
			for (int i = 0; i < m_elements.size(); ++i) {
				const Element &e = m_elements.at(i);
				if (!e.widget) {
					continue;
				}
				QString text = e.action ? e.action->text() : e.tab >= 0 ? static_cast<QTabBar *>(e.widget.data())->tabText(e.tab) : widgetText(e.widget);
				text.remove(QLatin1Char('&'));
				out << QStringLiteral("%1  %2  %3  %4").arg(i + 1, 4).arg(e.tab >= 0 ? QStringLiteral("tab") : e.action ? QStringLiteral("item") : kindOf(e.widget).isEmpty() ? QStringLiteral("widget") : kindOf(e.widget), text.left(50), e.path.section(QLatin1Char('/'), -2));
			}
			return Result { true, out.join(QLatin1Char('\n')) };
		} };
	m_builtins << Builtin { QStringLiteral("GUI.TREE"), QT_TR_NOOP("Print the widget tree of the active window (or under an element) with stable paths"),
		{ { QStringLiteral("element"), QStringLiteral("element"), false } }, { QStringLiteral("COMMAND.GUI.TREE"), QStringLiteral("COMMAND.GUI.TREE 4") }, false, QString(), [this](const CommandLine::Call &c) {
			QWidget *root = activeWindow();
			if (!c.args.value(0).isEmpty()) {
				QString error;
				Element *e = element(c.args.value(0), &error);
				if (!e) {
					return Result { false, error };
				}
				root = e->widget;
			}
			QStringList out;
			std::function<void(QWidget *, int)> walk = [&](QWidget *w, int depth) {
				if (out.size() > 2000) {
					return;
				}
				const QString kind = kindOf(w);
				out << QStringLiteral("%1%2%3%4%5").arg(QString(depth * 2, QLatin1Char(' ')), QString::fromLatin1(w->metaObject()->className()),
					w->objectName().isEmpty() ? QString() : QStringLiteral(" #") + w->objectName(), kind.isEmpty() ? QString() : QStringLiteral(" [") + kind + QLatin1Char(']'),
					w->visibleRegion().isEmpty() ? tr(" (out of view)") : QString());
				for (QObject *o : w->children()) {
					if (auto *child = qobject_cast<QWidget *>(o); child && !child->isWindow() && child->isVisible() && child->objectName() != QLatin1String("CommandInspectOverlay")) {
						walk(child, depth + 1);
					}
				}
			};
			walk(root, 0);
			return Result { true, out.join(QLatin1Char('\n')) };
		} };
	m_builtins << Builtin { QStringLiteral("GUI.SEARCH"), QT_TR_NOOP("Find elements by text, tooltip, accessible name or object name"), { { QStringLiteral("text"), QStringLiteral("text") } },
		{ QStringLiteral("COMMAND.GUI.SEARCH \"Save\"") }, false, QString(), [this](const CommandLine::Call &c) {
			showInspect(true);
			const QString text = c.args.join(QLatin1Char(' '));
			QStringList out;
			for (int i = 0; i < m_elements.size(); ++i) {
				const Element &e = m_elements.at(i);
				QWidget *w = e.widget;
				const QString hay = (e.action ? e.action->text() : e.tab >= 0 ? static_cast<QTabBar *>(w)->tabText(e.tab) : widgetText(w)) + QLatin1Char(' ') + w->toolTip()
					+ QLatin1Char(' ') + w->accessibleName() + QLatin1Char(' ') + e.path;
				if (hay.contains(text, Qt::CaseInsensitive)) {
					out << QStringLiteral("%1  %2").arg(i + 1, 4).arg(e.path);
				}
			}
			return out.isEmpty() ? Result { false, tr("Nothing on screen matches \"%1\"").arg(text) } : Result { true, out.join(QLatin1Char('\n')) };
		} };
	m_builtins << Builtin { QStringLiteral("GUI.HIGHLIGHT"), QT_TR_NOOP("Outline an element for a moment"), { { QStringLiteral("element"), QStringLiteral("element") } },
		{ QStringLiteral("COMMAND.GUI.HIGHLIGHT 12") }, false, QString(), [this, onElement](const CommandLine::Call &c) {
			return onElement(c, [this](Element &e) {
				if (m_overlays.isEmpty()) {
					showInspect(false);
				}
				for (const QPointer<QWidget> &o : std::as_const(m_overlays)) {
					if (o && o->parentWidget() == e.widget->window()) {
						static_cast<InspectOverlay *>(o.data())->flash(elementRect(e));
					}
				}
				return Result {};
			});
		} };
	m_builtins << Builtin { QStringLiteral("INSPECT"), QT_TR_NOOP("Show an element's type, text, state, place, parent, children and the commands that work on it"),
		{ { QStringLiteral("element"), QStringLiteral("element") } }, { QStringLiteral("COMMAND.INSPECT 15") }, false, QString(), [this, onElement](const CommandLine::Call &c) {
			return onElement(c, [this](Element &e) { return Result { true, describe(int(&e - m_elements.data()) + 1, e) }; });
		} };
	m_builtins << Builtin { QStringLiteral("CLICK"), QT_TR_NOOP("Press an element, or a dialog's button by its role (OK, CANCEL, YES, NO, SAVE, DISCARD, APPLY, CLOSE…)"),
		{ { QStringLiteral("element"), QStringLiteral("element") } }, { QStringLiteral("COMMAND.CLICK 12"), QStringLiteral("COMMAND.CLICK.OK"), QStringLiteral("COMMAND.CLICK.CANCEL") }, false, QString(),
		[this, onElement](const CommandLine::Call &c) {
			const QString ref = c.args.value(0).toUpper();
			bool number = false;
			ref.toInt(&number);
			if (!number && !ref.contains(QLatin1Char('/'))) {
				// A dialog button by role, never by its (translated) text.
				QWidget *window = activeWindow();
				const QMetaEnum standard = QDialogButtonBox::staticMetaObject.enumerator(QDialogButtonBox::staticMetaObject.indexOfEnumerator("StandardButtons"));
				for (QDialogButtonBox *box : window->findChildren<QDialogButtonBox *>()) {
					for (QAbstractButton *b : box->buttons()) {
						const char *key = standard.valueToKey(box->standardButton(b));
						const QDialogButtonBox::ButtonRole role = box->buttonRole(b);
						const bool match = (key && QString::fromLatin1(key).toUpper() == ref) || (ref == QLatin1String("OK") && role == QDialogButtonBox::AcceptRole)
							|| (ref == QLatin1String("CANCEL") && role == QDialogButtonBox::RejectRole) || (ref == QLatin1String("YES") && role == QDialogButtonBox::YesRole)
							|| (ref == QLatin1String("NO") && role == QDialogButtonBox::NoRole) || (ref == QLatin1String("DISCARD") && role == QDialogButtonBox::DestructiveRole);
						if (match && b->isVisible() && b->isEnabled()) {
							QPointer<QAbstractButton> guard(b);
							QTimer::singleShot(0, b, [guard] {
								if (guard) {
									guard->click();
								}
							});
							return Result { true, tr("Pressed %1").arg(b->text().remove(QLatin1Char('&'))) };
						}
					}
				}
				if (ref == QLatin1String("DEFAULT")) {
					for (QPushButton *b : window->findChildren<QPushButton *>()) {
						if (b->isDefault() && b->isVisible()) {
							b->click();
							return Result { true, tr("Pressed %1").arg(b->text().remove(QLatin1Char('&'))) };
						}
					}
				}
				QStringList here;
				for (QDialogButtonBox *box : window->findChildren<QDialogButtonBox *>()) {
					for (QAbstractButton *other : box->buttons()) {
						const char *key = standard.valueToKey(box->standardButton(other));
						const QDialogButtonBox::ButtonRole role = box->buttonRole(other);
						const char *byRole = role == QDialogButtonBox::AcceptRole ? "OK" : role == QDialogButtonBox::RejectRole ? "CANCEL" : role == QDialogButtonBox::YesRole ? "YES"
							: role == QDialogButtonBox::NoRole ? "NO" : role == QDialogButtonBox::DestructiveRole ? "DISCARD" : nullptr;
						if (key || byRole) {
							here << QStringLiteral("CLICK.%1 (%2)").arg(key ? QString::fromLatin1(key).toUpper() : QString::fromLatin1(byRole), other->text().remove(QLatin1Char('&')));
						}
					}
				}
				return Result { false, here.isEmpty() ? tr("No %1 button in the active window").arg(ref) : tr("No %1 button here. There are: %2").arg(ref, here.join(QStringLiteral(", "))) };
			}
			return onElement(c, [](Element &e) {
				QWidget *w = e.widget;
				if (!w->isEnabled() || (e.action && !e.action->isEnabled())) {
					return Result { false, tr("That element is disabled") };
				}
				QPointer<QWidget> guard(w);
				QPointer<QAction> action(e.action);
				const int tab = e.tab;
				QTimer::singleShot(0, w, [guard, action, tab] {
					if (!guard) {
						return;
					}
					if (tab >= 0) {
						static_cast<QTabBar *>(guard.data())->setCurrentIndex(tab);
					} else if (auto *menu = qobject_cast<QMenu *>(guard.data()); menu && action) {
						// Return on the item, so exec() hands back the action the way it does for a click.
						menu->setActiveAction(action);
						QKeyEvent key(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
						QApplication::sendEvent(menu, &key);
					} else if (auto *bar = qobject_cast<QMenuBar *>(guard.data()); bar && action) {
						bar->setActiveAction(action);
					} else if (auto *b = qobject_cast<QAbstractButton *>(guard.data())) {
						b->click();
					} else if (auto *combo = qobject_cast<QComboBox *>(guard.data())) {
						combo->showPopup();
					} else {
						const QPoint center = guard->rect().center();
						const QPoint global = guard->mapToGlobal(center);
						QMouseEvent press(QEvent::MouseButtonPress, QPointF(center), QPointF(guard->window()->mapFromGlobal(global)), QPointF(global), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
						QApplication::sendEvent(guard, &press);
						QMouseEvent release(QEvent::MouseButtonRelease, QPointF(center), QPointF(guard->window()->mapFromGlobal(global)), QPointF(global), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
						if (guard) {
							QApplication::sendEvent(guard, &release);
						}
					}
				});
				return Result { true, tr("Clicked") };
			});
		} };
	m_builtins << Builtin { QStringLiteral("RIGHTCLICK"), QT_TR_NOOP("Open an element's context menu"), { { QStringLiteral("element"), QStringLiteral("element") } },
		{ QStringLiteral("COMMAND.RIGHTCLICK 15") }, false, QString(), [onElement](const CommandLine::Call &c) {
			return onElement(c, [](Element &e) {
				const QPoint center = e.tab >= 0 ? static_cast<QTabBar *>(e.widget.data())->tabRect(e.tab).center() : e.widget->rect().center();
				QCoreApplication::postEvent(e.widget, new QContextMenuEvent(QContextMenuEvent::Keyboard, center, e.widget->mapToGlobal(center)));
				return Result { true, tr("Context menu requested; GUI.INSPECT numbers its items") };
			});
		} };
	m_builtins << Builtin { QStringLiteral("DOUBLECLICK"), QT_TR_NOOP("Double-click an element (opens items in lists and trees)"), { { QStringLiteral("element"), QStringLiteral("element") } },
		{ QStringLiteral("COMMAND.DOUBLECLICK 30") }, false, QString(), [this, onElement](const CommandLine::Call &c) {
			return onElement(c, [this](Element &e) {
				m_pointerWindow = e.widget->window();
				m_pointer = m_pointerWindow->mapFromGlobal(elementRect(e).center());
				return pointer(QStringLiteral("CLICK"), Qt::LeftButton, 2);
			});
		} };
	m_builtins << Builtin { QStringLiteral("FOCUS"), QT_TR_NOOP("Put the keyboard focus on an element, or on EDITOR, CONSOLE, TERMINAL, NEXT or PREVIOUS"),
		{ { QStringLiteral("target"), QStringLiteral("element") } }, { QStringLiteral("COMMAND.FOCUS 23"), QStringLiteral("COMMAND.FOCUS.EDITOR"), QStringLiteral("COMMAND.FOCUS.NEXT") }, false, QString(),
		[this, onElement](const CommandLine::Call &c) {
			const QString target = c.args.value(0).toUpper();
			if (target == QLatin1String("EDITOR")) {
				CodeEditorTab *tab = m_window->currentCodeTab();
				if (!tab) {
					return Result { false, tr("No code editor is open") };
				}
				m_window->activateWindow();
				tab->editor()->setFocus(Qt::ShortcutFocusReason);
				return Result {};
			}
			if (target == QLatin1String("CONSOLE")) {
				openConsole(false);
				return Result {};
			}
			if (target == QLatin1String("TERMINAL")) {
				m_window->showBottomTab(TerminalTab);
				m_window->m_terminal->setFocus(Qt::ShortcutFocusReason);
				return Result {};
			}
			if (target == QLatin1String("NEXT") || target == QLatin1String("PREVIOUS")) {
				// Along the tab chain, skipping what can't take focus, so focus never stays trapped in one widget.
				QWidget *from = QApplication::focusWidget() ? QApplication::focusWidget() : activeWindow();
				QWidget *w = from;
				for (int guard = 0; guard < 2000; ++guard) {
					w = target == QLatin1String("NEXT") ? w->nextInFocusChain() : w->previousInFocusChain();
					if (w == from) {
						break;
					}
					if (w->isVisible() && w->isEnabled() && (w->focusPolicy() & Qt::TabFocus) && w->window() == from->window()) {
						w->setFocus(target == QLatin1String("NEXT") ? Qt::TabFocusReason : Qt::BacktabFocusReason);
						return Result { true, tr("Focus: %1 %2").arg(QString::fromLatin1(w->metaObject()->className()), w->objectName()) };
					}
				}
				return Result { false, tr("Nothing else can take the focus here") };
			}
			return onElement(c, [](Element &e) {
				e.widget->window()->activateWindow();
				if (e.tab >= 0) {
					static_cast<QTabBar *>(e.widget.data())->setCurrentIndex(e.tab);
				}
				e.widget->setFocus(Qt::ShortcutFocusReason);
				return Result { e.widget->hasFocus() || e.tab >= 0, e.widget->hasFocus() || e.tab >= 0 ? QString() : tr("That element doesn't take the keyboard focus") };
			});
		} };
	m_builtins << Builtin { QStringLiteral("INPUT"), QT_TR_NOOP("Type text into an element (a field's text is replaced, a document gets it at the cursor)"),
		{ { QStringLiteral("element"), QStringLiteral("element") }, { QStringLiteral("text"), QStringLiteral("text") } }, { QStringLiteral("COMMAND.INPUT 23 \"Example\"") }, true,
		QT_TR_NOOP("Undo in that field or editor"), [onElement](const CommandLine::Call &c) {
			const QString text = c.args.mid(1).join(QLatin1Char(' '));
			return onElement(c, [text](Element &e) {
				QWidget *w = e.widget;
				w->window()->activateWindow();
				w->setFocus(Qt::OtherFocusReason);
				if (auto *line = qobject_cast<QLineEdit *>(w)) {
					line->selectAll();
				} else if (auto *spin = qobject_cast<QAbstractSpinBox *>(w)) {
					spin->selectAll();
				} else if (auto *combo = qobject_cast<QComboBox *>(w); combo && combo->isEditable()) {
					combo->lineEdit()->selectAll();
					w = combo->lineEdit();
				}
				if (!w->isEnabled()) {
					return Result { false, tr("That element is disabled") };
				}
				commitText(w, text);
				return Result {};
			});
		} };
	m_builtins << Builtin { QStringLiteral("SETVALUE"), QT_TR_NOOP("Set a slider, number, choice, check box, tab, list row, field or splitter (sizes like 300,500)"),
		{ { QStringLiteral("element"), QStringLiteral("element") }, { QStringLiteral("value"), QStringLiteral("text") } }, { QStringLiteral("COMMAND.SETVALUE 31 75"), QStringLiteral("COMMAND.SETVALUE 8 \"Dark\"") },
		true, QT_TR_NOOP("Set the old value again"), [onElement, truthy](const CommandLine::Call &c) {
			const QString value = c.args.mid(1).join(QLatin1Char(' '));
			return onElement(c, [value, truthy](Element &e) -> Result {
				QWidget *w = e.widget;
				bool isNumber = false;
				const double number = value.toDouble(&isNumber);
				if (auto *pages = qobject_cast<QTabWidget *>(w)) {
					w = pages->tabBar();
				}
				if (e.tab >= 0 || qobject_cast<QTabBar *>(w)) {
					auto *bar = static_cast<QTabBar *>(w);
					for (int i = 0; i < bar->count(); ++i) {
						if ((isNumber && i == int(number) - 1) || bar->tabText(i).remove(QLatin1Char('&')).compare(value, Qt::CaseInsensitive) == 0) {
							bar->setCurrentIndex(i);
							return Result {};
						}
					}
					return Result { false, tr("No tab %1").arg(value) };
				}
				if (auto *s = qobject_cast<QAbstractSlider *>(w); s && isNumber) {
					s->setValue(int(number));
					return Result { true, tr("Value %1").arg(s->value()) };
				}
				if (auto *s = qobject_cast<QSpinBox *>(w); s && isNumber) {
					s->setValue(int(number));
					return Result { true, tr("Value %1").arg(s->value()) };
				}
				if (auto *s = qobject_cast<QDoubleSpinBox *>(w); s && isNumber) {
					s->setValue(number);
					return Result { true, tr("Value %1").arg(s->value()) };
				}
				if (auto *combo = qobject_cast<QComboBox *>(w)) {
					int i = combo->findText(value, Qt::MatchFixedString);
					if (i < 0) {
						i = combo->findData(value);
					}
					if (i < 0 && isNumber && number >= 1 && number <= combo->count()) {
						i = int(number) - 1;
					}
					if (i < 0) {
						return Result { false, tr("No choice %1").arg(value) };
					}
					combo->setCurrentIndex(i);
					return Result { true, combo->currentText() };
				}
				if (auto *b = qobject_cast<QAbstractButton *>(w); b && b->isCheckable()) {
					if (b->isChecked() != truthy(value)) {
						b->click(); // like a click, so the button's signals and groups follow
					}
					return Result { true, b->isChecked() ? tr("checked") : tr("not checked") };
				}
				if (auto *view = qobject_cast<QAbstractItemView *>(w); view && view->model()) {
					QAbstractItemModel *model = view->model();
					QModelIndex hit;
					if (isNumber) {
						hit = model->index(int(number) - 1, 0, view->rootIndex());
					} else {
						const QModelIndexList found = model->match(model->index(0, 0, view->rootIndex()), Qt::DisplayRole, value, 1, Qt::MatchContains | Qt::MatchRecursive);
						hit = found.value(0);
					}
					if (!hit.isValid()) {
						return Result { false, tr("No row %1").arg(value) };
					}
					view->setCurrentIndex(hit);
					view->scrollTo(hit);
					return Result { true, hit.data().toString() };
				}
				if (auto *line = qobject_cast<QLineEdit *>(w)) {
					line->selectAll();
					commitText(line, value);
					return Result {};
				}
				if (auto *handle = qobject_cast<QSplitterHandle *>(w)) {
					QList<int> sizes;
					for (const QString &part : value.split(QLatin1Char(','))) {
						sizes << part.trimmed().toInt();
					}
					handle->splitter()->setSizes(sizes);
					return Result {};
				}
				return Result { false, tr("This element has no value to set; try INPUT, CLICK or the CURSOR commands") };
			});
		} };
	m_builtins << Builtin { QStringLiteral("TOGGLE"), QT_TR_NOOP("Switch a check box, toggle button or checkable menu item"), { { QStringLiteral("element"), QStringLiteral("element") } },
		{ QStringLiteral("COMMAND.TOGGLE 42") }, true, QT_TR_NOOP("Toggle it again"), [this, onElement](const CommandLine::Call &c) {
			return onElement(c, [this, &c](Element &e) {
				if (auto *b = qobject_cast<QAbstractButton *>(e.widget.data()); b && b->isCheckable()) {
					b->click();
					return Result { true, b->isChecked() ? tr("checked") : tr("not checked") };
				}
				if (e.action && e.action->isCheckable()) {
					return execute(QStringLiteral("COMMAND.CLICK ") + c.args.value(0));
				}
				return Result { false, tr("That element can't be switched on and off") };
			});
		} };
	m_builtins << Builtin { QStringLiteral("DRAG"), QT_TR_NOOP("Drag from one element to another with the pointer"),
		{ { QStringLiteral("from"), QStringLiteral("element") }, { QStringLiteral("to"), QStringLiteral("element") } }, { QStringLiteral("COMMAND.DRAG 12 23") }, true,
		QT_TR_NOOP("Whatever undo the target has"), [this](const CommandLine::Call &c) {
			QString error;
			Element *from = element(c.args.value(0), &error);
			if (!from) {
				return Result { false, error };
			}
			const QRect a = elementRect(*from);
			Element *to = element(c.args.value(1), &error);
			if (!to) {
				return Result { false, error };
			}
			const QRect b = elementRect(*to);
			return execute(QStringLiteral("COMMAND.CURSOR.DRAG %1 %2 %3 %4 space=screen").arg(a.center().x()).arg(a.center().y()).arg(b.center().x()).arg(b.center().y()));
		} };
	m_builtins << Builtin { QStringLiteral("SCROLL"), QT_TR_NOOP("Scroll the focused area (or an element) to the TOP or BOTTOM, or by a page UP or DOWN"),
		{ { QStringLiteral("where"), QStringLiteral("choice"), true, QString(), { QStringLiteral("TOP"), QStringLiteral("BOTTOM"), QStringLiteral("UP"), QStringLiteral("DOWN"), QStringLiteral("LEFT"), QStringLiteral("RIGHT") } },
			{ QStringLiteral("element"), QStringLiteral("element"), false } },
		{ QStringLiteral("COMMAND.SCROLL.TOP"), QStringLiteral("COMMAND.SCROLL.BOTTOM 7") }, false, QString(), [this](const CommandLine::Call &c) {
			QWidget *w = QApplication::focusWidget();
			if (!c.args.value(1).isEmpty()) {
				QString error;
				Element *e = element(c.args.value(1), &error);
				if (!e) {
					return Result { false, error };
				}
				w = e->widget;
			}
			QAbstractScrollArea *area = nullptr;
			for (; w && !area; w = w->parentWidget()) {
				area = qobject_cast<QAbstractScrollArea *>(w);
			}
			if (!area) {
				return Result { false, tr("Nothing scrolls here; FOCUS a list, a document or a panel first") };
			}
			const QString where = c.args.value(0);
			QScrollBar *bar = where == QLatin1String("LEFT") || where == QLatin1String("RIGHT") ? area->horizontalScrollBar() : area->verticalScrollBar();
			if (where == QLatin1String("TOP") || where == QLatin1String("LEFT")) {
				bar->setValue(where == QLatin1String("TOP") ? bar->minimum() : bar->value() - bar->pageStep());
			} else if (where == QLatin1String("BOTTOM")) {
				bar->setValue(bar->maximum());
			} else {
				bar->setValue(bar->value() + (where == QLatin1String("UP") ? -bar->pageStep() : bar->pageStep()));
			}
			return Result { true, tr("Scrolled to %1 of %2").arg(bar->value()).arg(bar->maximum()) };
		} };

	// Windows, menus and dialogs.
	m_builtins << Builtin { QStringLiteral("GUIOPEN"), QT_TR_NOOP("Open a menu (FILE, EDIT, SELECTION, VIEW, GO, RUN, TERMINAL, GIT, TOOLS, HELP), a panel (OUTPUT, PROBLEMS…) or any command by name"),
		{ { QStringLiteral("what"), QStringLiteral("text") } }, { QStringLiteral("COMMAND.GUIOPEN.FILE"), QStringLiteral("COMMAND.GUIOPEN.OUTPUT"), QStringLiteral("COMMAND.GUIOPEN.SETTINGS") }, false, QString(),
		[this](const CommandLine::Call &c) {
			const QString what = c.args.value(0).toUpper();
			for (QAction *a : m_window->menuBar()->actions()) {
				QMenu *menu = a->menu();
				if (menu && menu->property("commandCategory").toString() == what) {
					QPointer<QMenu> guard(menu);
					const QPoint at = m_window->mapToGlobal(QPoint(40, 30));
					QTimer::singleShot(0, menu, [guard, at] {
						if (guard) {
							guard->popup(at);
							const QList<QAction *> items = guard->actions();
							for (QAction *item : items) {
								if (!item->isSeparator() && item->isEnabled()) {
									guard->setActiveAction(item);
									break;
								}
							}
						}
					});
					return Result { true, tr("Menu open: ↑ ↓ choose, Return runs, Esc closes; GUI.INSPECT numbers its items") };
				}
			}
			const QHash<QString, int> panels { { QStringLiteral("TERMINAL"), TerminalTab }, { QStringLiteral("OUTPUT"), OutputTab }, { QStringLiteral("PROBLEMS"), ProblemsTab },
				{ QStringLiteral("REFERENCES"), ReferencesTab }, { QStringLiteral("DEBUG_CONSOLE"), DebugConsoleTab }, { QStringLiteral("HIERARCHY"), HierarchyTab } };
			if (panels.contains(what)) {
				m_window->showBottomTab(panels.value(what));
				return Result {};
			}
			if (what == QLatin1String("CONSOLE") || what == QLatin1String("COMMANDS")) {
				openConsole(false);
				return Result {};
			}
			return execute(QStringLiteral("COMMAND.") + what);
		} };
	m_builtins << Builtin { QStringLiteral("GUICLOSE"), QT_TR_NOOP("Close the CURRENT popup, dialog, window or editor tab, or ALL popups and dialogs (as Cancel)"),
		{ { QStringLiteral("what"), QStringLiteral("choice"), false, QStringLiteral("CURRENT"), { QStringLiteral("CURRENT"), QStringLiteral("ALL") } } },
		{ QStringLiteral("COMMAND.GUICLOSE.CURRENT"), QStringLiteral("COMMAND.GUICLOSE.ALL") }, false, QString(), [this](const CommandLine::Call &c) {
			const auto closeOne = [this](QWidget *w) {
				if (auto *dialog = qobject_cast<QDialog *>(w)) {
					dialog->reject(); // Cancel: whatever the dialog asks before closing still applies
				} else {
					w->close();
				}
			};
			if (c.args.value(0) == QLatin1String("ALL")) {
				int closed = 0;
				for (QWidget *w : QApplication::topLevelWidgets()) {
					if (w->isVisible() && w != m_window && w != m_consoleWindow && (qobject_cast<QDialog *>(w) || qobject_cast<QMenu *>(w) || w->windowFlags() & Qt::Popup)) {
						closeOne(w);
						++closed;
					}
				}
				return Result { true, tr("%n closed", nullptr, closed) };
			}
			if (QWidget *popup = QApplication::activePopupWidget()) {
				popup->close();
				return Result { true, tr("Popup closed") };
			}
			if (QWidget *modal = modalWidget(); modal && modal != m_consoleWindow) {
				closeOne(modal);
				return Result { true, tr("Dialog closed") };
			}
			QWidget *active = QApplication::activeWindow();
			if (active && active != m_window && active != m_consoleWindow) {
				closeOne(active);
				return Result { true, tr("Window closed") };
			}
			return execute(QStringLiteral("COMMAND.FILE.CLOSE_EDITOR"));
		} };
	m_builtins << Builtin { QStringLiteral("STUDIO.SWITCH"), QT_TR_NOOP("Switch to the CODE, DEV or DESIGNER studio"),
		{ { QStringLiteral("studio"), QStringLiteral("choice"), true, QString(), { QStringLiteral("CODE"), QStringLiteral("DEV"), QStringLiteral("DESIGNER") } } },
		{ QStringLiteral("COMMAND.STUDIO.SWITCH.DESIGNER") }, false, QString(), [this](const CommandLine::Call &c) {
			m_window->switchStudio(c.args.value(0).toLower());
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("WORKSPACE.OPEN"), QT_TR_NOOP("Open a folder as the workspace, or a file in an editor"), { { QStringLiteral("path"), QStringLiteral("path") } },
		{ QStringLiteral("COMMAND.WORKSPACE.OPEN \"~/My Project\"") }, false, QString(), [this](const CommandLine::Call &c) {
			QString path = c.args.join(QLatin1Char(' '));
			if (path.startsWith(QLatin1String("~/"))) {
				path = QDir::homePath() + path.mid(1);
			}
			const QFileInfo info(path);
			if (!info.exists()) {
				return Result { false, tr("%1 doesn't exist").arg(path) };
			}
			if (info.isDir()) {
				m_window->openFolder(info.absoluteFilePath());
			} else {
				m_window->openFile(info.absoluteFilePath());
			}
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("EDITOR.GOTO.LINE"), QT_TR_NOOP("Move the cursor of the active editor to a line (and column)"),
		{ { QStringLiteral("line"), QStringLiteral("number") }, { QStringLiteral("column"), QStringLiteral("number"), false, QStringLiteral("1") } }, { QStringLiteral("COMMAND.EDITOR.GOTO.LINE 100") },
		false, QString(), [this](const CommandLine::Call &c) {
			CodeEditorTab *tab = m_window->currentCodeTab();
			if (!tab) {
				return Result { false, tr("No code editor is open") };
			}
			const int line = qBound(1, c.args.value(0).toInt(), tab->editor()->blockCount());
			tab->editor()->goToLine(line - 1, qMax(0, c.args.value(1).toInt() - 1));
			return Result { true, tr("Line %1").arg(line) };
		} };
	m_builtins << Builtin { QStringLiteral("EDITOR.INFO"), QT_TR_NOOP("Print the active editor's file, cursor, selection and whether it has unsaved changes"), {},
		{ QStringLiteral("COMMAND.EDITOR.INFO") }, false, QString(), [this](const CommandLine::Call &) {
			CodeEditorTab *tab = m_window->currentCodeTab();
			if (!tab) {
				return Result { false, tr("No code editor is open") };
			}
			const QTextCursor cur = tab->editor()->textCursor();
			return Result { true, tr("%1 — line %2, column %3, %4 selected, %5").arg(tab->filePath().isEmpty() ? tr("untitled") : QDir::toNativeSeparators(tab->filePath()))
						 .arg(cur.blockNumber() + 1).arg(cur.positionInBlock() + 1).arg(cur.selectedText().size())
						 .arg(tab->isModified() ? tr("unsaved changes") : tr("saved")) };
		} };

	// Keyboard and pointer.
	m_builtins << Builtin { QStringLiteral("INPUT.TEXT"), QT_TR_NOOP("Type text where the keyboard focus is (any language)"), { { QStringLiteral("text"), QStringLiteral("text") } },
		{ QStringLiteral("COMMAND.INPUT.TEXT \"Hello, World!\"") }, true, QT_TR_NOOP("Undo in that field or editor"), [this](const CommandLine::Call &c) {
			QWidget *target = QApplication::focusWidget();
			if (!target) {
				target = activeWindow()->focusWidget();
			}
			if (!target) {
				return Result { false, tr("Nothing has the keyboard focus; FOCUS something first") };
			}
			commitText(target, c.args.join(QLatin1Char(' ')));
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("INPUT.KEY"), QT_TR_NOOP("Press keys: a command's shortcut runs that command, other keys go to the focus (CTRL is ⌘ on a Mac, META the Control key)"),
		{ { QStringLiteral("keys"), QStringLiteral("key") } }, { QStringLiteral("COMMAND.INPUT.KEY ENTER"), QStringLiteral("COMMAND.INPUT.KEY CTRL+S"), QStringLiteral("COMMAND.INPUT.KEY \"Ctrl+K, Ctrl+X\"") }, true,
		QT_TR_NOOP("Whatever the key does"), [this](const CommandLine::Call &c) {
			const QKeySequence seq = keySequence(c.args.join(QLatin1Char(' ')));
			if (seq.isEmpty()) {
				return Result { false, tr("Not a key: %1").arg(c.args.join(QLatin1Char(' '))) };
			}
			rebuild();
			for (auto it = m_actions.cbegin(); it != m_actions.cend(); ++it) {
				if (it.value() && Keybindings::effectiveKeys(it.value()).contains(seq) && !modalWidget()) {
					return runAction(it.value());
				}
			}
			for (int i = 0; i < seq.count(); ++i) {
				QWidget *target = QApplication::focusWidget() ? QApplication::focusWidget() : activeWindow();
				QKeyEvent press(QEvent::KeyPress, seq[i].key(), seq[i].keyboardModifiers());
				QApplication::sendEvent(target, &press);
				QKeyEvent release(QEvent::KeyRelease, seq[i].key(), seq[i].keyboardModifiers());
				QApplication::sendEvent(target, &release);
			}
			return Result { true, seq.toString(QKeySequence::NativeText) };
		} };
	m_builtins << Builtin { QStringLiteral("CURSOR.POSITION"), QT_TR_NOOP("Print where the command pointer is: in the window, on screen, which screen and its scale"), {},
		{ QStringLiteral("COMMAND.CURSOR.POSITION") }, false, QString(), [this](const CommandLine::Call &) {
			if (!m_pointerWindow) {
				m_pointerWindow = activeWindow();
			}
			const QPoint global = m_pointerWindow->mapToGlobal(m_pointer);
			QScreen *screen = QGuiApplication::screenAt(global);
			QWidget *under = topWindowAt(global);
			return Result { true, tr("%1, %2 in \"%3\"; %4, %5 on screen %6 (scale %7); over %8")
						 .arg(m_pointer.x()).arg(m_pointer.y()).arg(m_pointerWindow->windowTitle()).arg(global.x()).arg(global.y())
						 .arg(screen ? screen->name() : QStringLiteral("?")).arg(screen ? screen->devicePixelRatio() : 1.0)
						 .arg(under ? QString::fromLatin1(under->metaObject()->className()) : tr("nothing")) };
		} };
	m_builtins << Builtin { QStringLiteral("CURSOR.MOVE"), QT_TR_NOOP("Move the command pointer to x y in the active window (space=screen for screen points), or into an element: <element> x y"),
		{ { QStringLiteral("x"), QStringLiteral("number") }, { QStringLiteral("y"), QStringLiteral("number"), false }, { QStringLiteral("dy"), QStringLiteral("number"), false } },
		{ QStringLiteral("COMMAND.CURSOR.MOVE 500 300"), QStringLiteral("COMMAND.CURSOR.MOVE 1200 80 space=screen"), QStringLiteral("COMMAND.CURSOR.MOVE 12 10 5") }, false, QString(),
		[this](const CommandLine::Call &c) {
			const int a = c.args.value(0).toInt(), b = c.args.value(1).toInt();
			if (!c.args.value(2).isEmpty()) {
				QString error;
				Element *e = element(c.args.value(0), &error);
				if (!e) {
					return Result { false, error };
				}
				m_pointerWindow = e->widget->window();
				m_pointer = m_pointerWindow->mapFromGlobal(elementRect(*e).topLeft() + QPoint(b, c.args.value(2).toInt()));
			} else if (c.named.value(QStringLiteral("space")).toLower() == QLatin1String("screen")) {
				QWidget *w = topWindowAt(QPoint(a, b));
				if (!w) {
					return Result { false, tr("%1, %2 is outside RYTE's windows").arg(a).arg(b) };
				}
				m_pointerWindow = w->window();
				m_pointer = m_pointerWindow->mapFromGlobal(QPoint(a, b));
			} else {
				m_pointerWindow = activeWindow();
				m_pointer = QPoint(a, b);
			}
			sendMouse(QEvent::MouseMove, Qt::NoButton);
			return execute(QStringLiteral("COMMAND.CURSOR.POSITION"));
		} };
	m_builtins << Builtin { QStringLiteral("CURSOR.MOVE.RELATIVE"), QT_TR_NOOP("Move the command pointer by dx dy"),
		{ { QStringLiteral("dx"), QStringLiteral("number") }, { QStringLiteral("dy"), QStringLiteral("number") } }, { QStringLiteral("COMMAND.CURSOR.MOVE.RELATIVE 50 -20") }, false, QString(),
		[this](const CommandLine::Call &c) {
			m_pointer += QPoint(c.args.value(0).toInt(), c.args.value(1).toInt());
			sendMouse(QEvent::MouseMove, Qt::NoButton);
			return execute(QStringLiteral("COMMAND.CURSOR.POSITION"));
		} };
	for (const auto &[name, summary, clicks] : { std::make_tuple("CURSOR.CLICK", QT_TR_NOOP("Click at the command pointer"), 1),
		     std::make_tuple("CURSOR.DOUBLECLICK", QT_TR_NOOP("Double-click at the command pointer"), 2),
		     std::make_tuple("CURSOR.TRIPLECLICK", QT_TR_NOOP("Triple-click at the command pointer (selects a line in text)"), 3) }) {
		const int n = clicks;
		m_builtins << Builtin { QString::fromLatin1(name), summary, { { QStringLiteral("button"), QStringLiteral("choice"), false, QStringLiteral("LEFT"), buttons } },
			{ QStringLiteral("COMMAND.%1 LEFT").arg(QString::fromLatin1(name)), QStringLiteral("COMMAND.%1 RIGHT").arg(QString::fromLatin1(name)) }, true, QT_TR_NOOP("Whatever undo the target has"),
			[this, button, n](const CommandLine::Call &c) { return pointer(QStringLiteral("CLICK"), button(c.args.value(0)), n); } };
	}
	m_builtins << Builtin { QStringLiteral("CURSOR.PRESS"), QT_TR_NOOP("Hold a mouse button down at the command pointer (CURSOR.MOVE then drags)"),
		{ { QStringLiteral("button"), QStringLiteral("choice"), false, QStringLiteral("LEFT"), buttons } }, { QStringLiteral("COMMAND.CURSOR.PRESS LEFT") }, true, QT_TR_NOOP("Whatever undo the target has"),
		[this, button](const CommandLine::Call &c) { return pointer(QStringLiteral("PRESS"), button(c.args.value(0)), 1); } };
	m_builtins << Builtin { QStringLiteral("CURSOR.RELEASE"), QT_TR_NOOP("Let go of a mouse button"), { { QStringLiteral("button"), QStringLiteral("choice"), false, QStringLiteral("LEFT"), buttons } },
		{ QStringLiteral("COMMAND.CURSOR.RELEASE LEFT") }, true, QT_TR_NOOP("Whatever undo the target has"),
		[this, button](const CommandLine::Call &c) { return pointer(QStringLiteral("RELEASE"), button(c.args.value(0)), 1); } };
	m_builtins << Builtin { QStringLiteral("CURSOR.DRAG"), QT_TR_NOOP("Press at x1 y1, move in steps and let go at x2 y2 (canvas strokes, selections, sliders)"),
		{ { QStringLiteral("x1"), QStringLiteral("number") }, { QStringLiteral("y1"), QStringLiteral("number") }, { QStringLiteral("x2"), QStringLiteral("number") }, { QStringLiteral("y2"), QStringLiteral("number") },
			{ QStringLiteral("steps"), QStringLiteral("number"), false, QStringLiteral("8") } },
		{ QStringLiteral("COMMAND.CURSOR.DRAG 100 200 500 600"), QStringLiteral("COMMAND.CURSOR.DRAG 100 200 500 600 steps=30") }, true, QT_TR_NOOP("Whatever undo the target has"),
		[this](const CommandLine::Call &c) {
			const QPoint a(c.args.value(0).toInt(), c.args.value(1).toInt()), b(c.args.value(2).toInt(), c.args.value(3).toInt());
			const bool screen = c.named.value(QStringLiteral("space")).toLower() == QLatin1String("screen");
			m_pointerWindow = screen && topWindowAt(a) ? topWindowAt(a)->window() : activeWindow();
			const QPoint from = screen ? m_pointerWindow->mapFromGlobal(a) : a, to = screen ? m_pointerWindow->mapFromGlobal(b) : b;
			m_pointer = from;
			if (!topWindowAt(m_pointerWindow->mapToGlobal(from))) {
				return Result { false, tr("The start is outside RYTE's windows") };
			}
			sendMouse(QEvent::MouseButtonPress, Qt::LeftButton);
			const int steps = qBound(1, c.args.value(4).toInt(), 500);
			for (int i = 1; i <= steps; ++i) {
				m_pointer = from + (to - from) * i / steps;
				sendMouse(QEvent::MouseMove, Qt::NoButton);
			}
			sendMouse(QEvent::MouseButtonRelease, Qt::LeftButton);
			return Result { true, tr("Dragged %1,%2 → %3,%4").arg(from.x()).arg(from.y()).arg(to.x()).arg(to.y()) };
		} };
	m_builtins << Builtin { QStringLiteral("CURSOR.SCROLL"), QT_TR_NOOP("Turn the wheel at the command pointer"),
		{ { QStringLiteral("direction"), QStringLiteral("choice"), true, QString(), { QStringLiteral("UP"), QStringLiteral("DOWN"), QStringLiteral("LEFT"), QStringLiteral("RIGHT") } },
			{ QStringLiteral("notches"), QStringLiteral("number"), false, QStringLiteral("1") } },
		{ QStringLiteral("COMMAND.CURSOR.SCROLL UP 5"), QStringLiteral("COMMAND.CURSOR.SCROLL DOWN 5") }, false, QString(), [this](const CommandLine::Call &c) {
			if (!m_pointerWindow) {
				m_pointerWindow = activeWindow();
			}
			const QPoint global = m_pointerWindow->mapToGlobal(m_pointer);
			QWidget *target = topWindowAt(global);
			if (!target) {
				return Result { false, tr("The pointer is outside RYTE's windows (%1, %2)").arg(m_pointer.x()).arg(m_pointer.y()) };
			}
			const int n = qBound(1, c.args.value(1).toInt(), 100) * 120;
			const QString d = c.args.value(0);
			const QPoint delta = d == QLatin1String("UP") ? QPoint(0, n) : d == QLatin1String("DOWN") ? QPoint(0, -n) : d == QLatin1String("LEFT") ? QPoint(n, 0) : QPoint(-n, 0);
			QWheelEvent wheel(target->mapFromGlobal(QPointF(global)), QPointF(global), QPoint(), delta, m_buttons, QApplication::keyboardModifiers(), Qt::NoScrollPhase, false);
			QApplication::sendEvent(target, &wheel);
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("CURSOR.HOVER"), QT_TR_NOOP("Rest the command pointer where it is (shows the tooltip)"), {}, { QStringLiteral("COMMAND.CURSOR.HOVER") }, false, QString(),
		[this](const CommandLine::Call &) { return pointer(QStringLiteral("HOVER"), Qt::NoButton, 0); } };

	// Settings.
	m_builtins << Builtin { QStringLiteral("SETTING.GET"), QT_TR_NOOP("Print a setting's value, default and allowed values"), { { QStringLiteral("key"), QStringLiteral("text") } },
		{ QStringLiteral("COMMAND.SETTING.GET editor.fontSize") }, false, QString(), [](const CommandLine::Call &c) {
			const Settings::Definition *d = Settings::definition(c.args.value(0));
			if (!d) {
				return Result { false, tr("No setting %1 (Tab completes setting names)").arg(c.args.value(0)) };
			}
			QStringList options;
			for (const Settings::Option &o : d->options) {
				options << o.value;
			}
			const QString value = d->secret ? QStringLiteral("•••") : valueText(d->key);
			return Result { true, tr("%1 = %2 (%3; default %4%5)\n%6").arg(d->key, value, d->type, d->secret ? QStringLiteral("•••") : d->defaultValue.toString(),
							     options.isEmpty() ? QString() : tr("; one of %1").arg(options.join(QStringLiteral(", "))), Settings::displayDescription(*d)) };
		} };
	m_builtins << Builtin { QStringLiteral("SETTING.SET"), QT_TR_NOOP("Change a setting (checked against its type and allowed values)"),
		{ { QStringLiteral("key"), QStringLiteral("text") }, { QStringLiteral("value"), QStringLiteral("text") } }, { QStringLiteral("COMMAND.SETTING.SET editor.fontSize 16"), QStringLiteral("COMMAND.SETTING.SET editor.wordWrap on") },
		true, QT_TR_NOOP("COMMAND.SETTING.RESET, or SET the old value shown"), [truthy](const CommandLine::Call &c) {
			const Settings::Definition *d = Settings::definition(c.args.value(0));
			if (!d) {
				return Result { false, tr("No setting %1 (Tab completes setting names)").arg(c.args.value(0)) };
			}
			const QString raw = c.args.mid(1).join(QLatin1Char(' '));
			QVariant value;
			if (d->type == QLatin1String("bool")) {
				value = truthy(raw);
			} else if (d->type == QLatin1String("int") || d->type == QLatin1String("double")) {
				bool okNumber = false;
				const double n = raw.toDouble(&okNumber);
				if (!okNumber || (d->maximum > d->minimum && (n < d->minimum || n > d->maximum))) {
					return Result { false, tr("%1 takes a number from %2 to %3").arg(d->key).arg(d->minimum).arg(d->maximum) };
				}
				value = d->type == QLatin1String("int") ? QVariant(int(n)) : QVariant(n);
			} else if (d->type == QLatin1String("enum")) {
				const auto it = std::find_if(d->options.cbegin(), d->options.cend(), [&raw](const Settings::Option &o) { return o.value.compare(raw, Qt::CaseInsensitive) == 0; });
				if (it == d->options.cend()) {
					QStringList options;
					for (const Settings::Option &o : d->options) {
						options << o.value;
					}
					return Result { false, tr("%1 is one of: %2").arg(d->key, options.join(QStringLiteral(", "))) };
				}
				value = it->value;
			} else if (d->type == QLatin1String("list") || d->type == QLatin1String("json")) {
				QJsonParseError error;
				const QJsonDocument doc = QJsonDocument::fromJson(raw.toUtf8(), &error);
				if (error.error != QJsonParseError::NoError) {
					return Result { false, tr("%1 takes JSON, like [\"a\", \"b\"]").arg(d->key) };
				}
				value = doc.toVariant();
			} else {
				value = raw;
			}
			const QString old = d->secret ? QStringLiteral("•••") : valueText(d->key);
			Settings::setValue(d->key, value);
			return Result { true, tr("%1: %2 → %3").arg(d->key, old, d->secret ? QStringLiteral("•••") : value.toString()) };
		} };
	m_builtins << Builtin { QStringLiteral("SETTING.RESET"), QT_TR_NOOP("Put a setting back to its default"), { { QStringLiteral("key"), QStringLiteral("text") } },
		{ QStringLiteral("COMMAND.SETTING.RESET editor.fontSize") }, true, QT_TR_NOOP("SET the old value again"), [](const CommandLine::Call &c) {
			if (!Settings::definition(c.args.value(0))) {
				return Result { false, tr("No setting %1 (Tab completes setting names)").arg(c.args.value(0)) };
			}
			Settings::reset(c.args.value(0));
			return Result { true, tr("%1 is back to its default").arg(c.args.value(0)) };
		} };
	m_builtins << Builtin { QStringLiteral("SETTING.LIST"), QT_TR_NOOP("List settings whose key contains the text"), { { QStringLiteral("filter"), QStringLiteral("text"), false } },
		{ QStringLiteral("COMMAND.SETTING.LIST editor.font") }, false, QString(), [](const CommandLine::Call &c) {
			QStringList out;
			for (const Settings::Definition &d : Settings::definitions()) {
				if (d.key.contains(c.args.value(0), Qt::CaseInsensitive)) {
					out << QStringLiteral("%1 = %2").arg(d.key, d.secret ? QStringLiteral("•••") : valueText(d.key));
				}
			}
			return Result { true, out.join(QLatin1Char('\n')) };
		} };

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
