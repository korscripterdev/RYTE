// Keys and the command pointer: INPUT.TEXT, INPUT.KEY and CURSOR.*.
#include "ui/CommandSystem.h"
#include "ui/CommandSystemGui.h"

#include "core/Keybindings.h"

#include <QApplication>
#include <QKeyEvent>
#include <QScreen>
#include <QWheelEvent>

#include <algorithm>
#include <functional>
#include <tuple>

using namespace CommandGui;

void CommandSystem::addInputBuiltins()
{
	const QStringList buttons { QStringLiteral("LEFT"), QStringLiteral("RIGHT"), QStringLiteral("MIDDLE") };
	const auto button = [](const QString &b) { return b == QLatin1String("RIGHT") ? Qt::RightButton : b == QLatin1String("MIDDLE") ? Qt::MiddleButton : Qt::LeftButton; };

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

}
