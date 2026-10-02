#include "core/TestDriver.h"

#include "ui/MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QFile>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMouseEvent>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <QPainter>
#include <QPlainTextEdit>
#include <QTextBlock>
#include <QTimer>
#include <QWheelEvent>
#include <QWidget>

#include <cstdio>

namespace TestDriver {

bool enabledEarly()
{
	if (qEnvironmentVariableIsEmpty("RYTE_TEST_SCRIPT")) {
		return false;
	}
	QStandardPaths::setTestModeEnabled(true);
	// Window state and the session live in QSettings; keep those away from the user's too.
	QSettings::setDefaultFormat(QSettings::IniFormat);
	QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/ryte-test"));
	return true;
}

namespace {

QWidget *g_window = nullptr;

// Offscreen windows never become active, so fall back to the window's focus child.
QWidget *focusTarget()
{
	if (QWidget *w = QApplication::focusWidget()) {
		return w;
	}
	return g_window ? (g_window->focusWidget() ? g_window->focusWidget() : g_window) : nullptr;
}

void sendKeys(const QString &text)
{
	const QKeySequence seq(text);
	for (int i = 0; i < seq.count(); ++i) {
		const QKeyCombination combo = seq[i];
		QWidget *target = focusTarget();
		if (!target) {
			return;
		}
		QKeyEvent press(QEvent::KeyPress, combo.key(), combo.keyboardModifiers());
		QApplication::sendEvent(target, &press);
		QKeyEvent release(QEvent::KeyRelease, combo.key(), combo.keyboardModifiers());
		QApplication::sendEvent(target, &release);
	}
}

void typeText(const QString &text)
{
	for (const QChar ch : text) {
		QWidget *target = focusTarget();
		if (!target) {
			return;
		}
		const int key = ch == QLatin1Char('\n') ? Qt::Key_Return : ch.toUpper().unicode();
		QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, ch == QLatin1Char('\n') ? QString() : QString(ch));
		QApplication::sendEvent(target, &press);
	}
}

void run(QWidget *window, QStringList lines)
{
	while (!lines.isEmpty()) {
		const QString line = lines.takeFirst().trimmed();
		if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
			continue;
		}
		const QString cmd = line.section(QLatin1Char(' '), 0, 0);
		fprintf(stderr, "[test] %s\n", qPrintable(line));
		const QString arg = line.section(QLatin1Char(' '), 1);
		if (cmd == QLatin1String("wait")) {
			QTimer::singleShot(arg.toInt(), window, [window, lines] { run(window, lines); });
			return;
		}
		if (cmd == QLatin1String("focus")) {
			QWidget *t = focusTarget();
			fprintf(stderr, "[test] focus: %s %s\n", t ? t->metaObject()->className() : "none", t ? qPrintable(t->objectName()) : "");
		} else if (cmd == QLatin1String("keys")) {
			sendKeys(arg);
		} else if (cmd == QLatin1String("type")) {
			typeText(QString(arg).replace(QStringLiteral("\\n"), QStringLiteral("\n")).replace(QStringLiteral("\\t"), QStringLiteral("\t")));
		} else if (cmd == QLatin1String("click")) {
			const QPoint pos(arg.section(QLatin1Char(' '), 0, 0).toInt(), arg.section(QLatin1Char(' '), 1, 1).toInt());
			QWidget *target = window->childAt(pos);
			if (target) {
				const QPointF local = target->mapFrom(window, pos);
				QMouseEvent press(QEvent::MouseButtonPress, local, window->mapToGlobal(pos), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
				QApplication::sendEvent(target, &press);
				QMouseEvent release(QEvent::MouseButtonRelease, local, window->mapToGlobal(pos), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
				QApplication::sendEvent(target, &release);
				for (QWidget *w = target; w; w = w->parentWidget()) {
					if (w->focusPolicy() & Qt::ClickFocus) {
						w->setFocus(Qt::MouseFocusReason);
						break;
					}
				}
			}
		} else if (cmd == QLatin1String("wheel")) {
			const QStringList parts = arg.split(QLatin1Char(' '));
			const QPoint pos(parts.value(0).toInt(), parts.value(1).toInt());
			QWidget *target = window->childAt(pos);
			if (!target) {
				target = window;
			}
			const QPointF local = target->mapFrom(window, pos);
			QWheelEvent wheel(local, window->mapToGlobal(pos), QPoint(), QPoint(0, parts.value(2).toInt()), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
			QApplication::sendEvent(target, &wheel);
		} else if (cmd == QLatin1String("snap")) {
			// The window plus its visible popups (suggestions, menus, tooltips).
			QPixmap shot = window->grab();
			QPainter painter(&shot);
			for (QWidget *w : QApplication::topLevelWidgets()) {
				if (w != window && w->isVisible() && w->isWindow() && w->width() > 4) {
					painter.drawPixmap(w->mapToGlobal(QPoint()) - window->mapToGlobal(QPoint()), w->grab());
				}
			}
			painter.end();
			shot.save(arg);
		} else if (cmd == QLatin1String("text")) {
			// Prints the focused text editor's contents and caret.
			if (auto *edit = qobject_cast<QPlainTextEdit *>(focusTarget())) {
				const QTextCursor c = edit->textCursor();
				fprintf(stderr, "[test] text (line %d, col %d):\n%s\n[test] end text\n", c.blockNumber() + 1, c.positionInBlock() + 1,
					qPrintable(edit->toPlainText()));
			} else {
				fprintf(stderr, "[test] text: the focus is not in an editor\n");
			}
		} else if (cmd == QLatin1String("editor")) {
			// Moves the keyboard focus to the active code editor.
			for (QPlainTextEdit *edit : window->findChildren<QPlainTextEdit *>()) {
				if (edit->isVisible() && edit->inherits("CodeEditor")) {
					edit->setFocus(Qt::OtherFocusReason);
					break;
				}
			}
		} else if (cmd == QLatin1String("open")) {
			if (auto *main = qobject_cast<MainWindow *>(window)) {
				main->openPaths({ arg });
			}
		} else if (cmd == QLatin1String("openat")) {
			// openat <line> <column> <path> (1-based)
			if (auto *main = qobject_cast<MainWindow *>(window)) {
				main->openFile(arg.section(QLatin1Char(' '), 2), arg.section(QLatin1Char(' '), 0, 0).toInt() - 1, arg.section(QLatin1Char(' '), 1, 1).toInt() - 1);
			}
		} else if (cmd == QLatin1String("command")) {
			for (QAction *action : window->findChildren<QAction *>()) {
				if (action->property("commandId").toString() == arg) {
					action->trigger();
					break;
				}
			}
		} else if (cmd == QLatin1String("size")) {
			window->resize(arg.section(QLatin1Char(' '), 0, 0).toInt(), arg.section(QLatin1Char(' '), 1, 1).toInt());
		} else if (cmd == QLatin1String("quit")) {
			QApplication::exit(0);
			return;
		}
	}
	QApplication::exit(0);
}

} // namespace

void start(QWidget *window)
{
	QFile f(qEnvironmentVariable("RYTE_TEST_SCRIPT"));
	if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
		return;
	}
	const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
	g_window = window;
	QTimer::singleShot(300, window, [window, lines] { run(window, lines); });
}

}
