#include "core/TestDriver.h"

#include "editor/EditorTab.h"
#include "ui/MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QClipboard>
#include <QDateTime>
#include <QElapsedTimer>
#include <QDropEvent>
#include <QMimeData>
#include <QUrl>
#include <QFile>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QKeySequence>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPointer>
#include <QSaveFile>
#include <QMouseEvent>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <QPainter>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTimer>
#include <QPointingDevice>
#include <QTabletEvent>
#include <QWheelEvent>
#include <QWidget>

#include <cstdio>
#include <functional>
#include <memory>

#ifdef Q_OS_MACOS
#include <sys/sysctl.h>
#include <unistd.h>
#endif

namespace {

// The widget under a point given in snap coordinates: a dialog or popup in front of the window first.
QWidget *widgetAt(QWidget *window, const QPoint &pos, QPoint *local)
{
	const QList<QWidget *> tops = QApplication::topLevelWidgets();
	for (auto it = tops.crbegin(); it != tops.crend(); ++it) {
		QWidget *w = *it;
		if (w == window || !w->isVisible() || !w->isWindow() || w->width() <= 4) {
			continue;
		}
		const QPoint inside = pos - (w->mapToGlobal(QPoint()) - window->mapToGlobal(QPoint()));
		if (w->rect().contains(inside)) {
			QWidget *child = w->childAt(inside);
			QWidget *target = child ? child : w;
			*local = target->mapFrom(w, inside);
			return target;
		}
	}
	QWidget *target = window->childAt(pos);
	if (target) {
		*local = target->mapFrom(window, pos);
	}
	return target;
}

} // namespace


namespace TestDriver {

bool enabledEarly()
{
	if (qEnvironmentVariableIsEmpty("RYTE_TEST_SCRIPT") && qEnvironmentVariableIsEmpty("RYTE_AGENT_DRIVER")) {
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
	if (QWidget *modal = QApplication::activeModalWidget()) {
		return modal->focusWidget() ? modal->focusWidget() : modal;
	}
	return g_window ? (g_window->focusWidget() ? g_window->focusWidget() : g_window) : nullptr;
}

QElapsedTimer &mark()
{
	static QElapsedTimer timer = [] {
		QElapsedTimer t;
		t.start();
		return t;
	}();
	return timer;
}

// Milliseconds since this process started (-1 where the system does not say).
qint64 sinceStart()
{
#ifdef Q_OS_MACOS
	kinfo_proc info {};
	size_t size = sizeof(info);
	int name[] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, int(getpid()) };
	if (sysctl(name, 4, &info, &size, nullptr, 0) == 0) {
		const timeval start = info.kp_proc.p_starttime;
		return QDateTime::currentMSecsSinceEpoch() - (qint64(start.tv_sec) * 1000 + start.tv_usec / 1000);
	}
#endif
	return -1;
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

// The window plus its visible popups (suggestions, menus, tooltips, dialogs).
QPixmap grabAll(QWidget *window)
{
	QPixmap shot = window->grab();
	QPainter painter(&shot);
	for (QWidget *w : QApplication::topLevelWidgets()) {
		if (w != window && w->isVisible() && w->isWindow() && w->width() > 4) {
			painter.drawPixmap(w->mapToGlobal(QPoint()) - window->mapToGlobal(QPoint()), w->grab());
		}
	}
	painter.end();
	return shot;
}

// `done` runs when the lines are used up (the agent driver answers then); without it RYTE quits.
void run(QWidget *window, QStringList lines, std::function<void()> done = {})
{
	while (!lines.isEmpty()) {
		QString line = lines.takeFirst().trimmed();
		if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
			continue;
		}
		static const QRegularExpression env(QStringLiteral("\\$\\{([A-Za-z_][A-Za-z0-9_]*)\\}"));
		for (QRegularExpressionMatch m = env.match(line); m.hasMatch(); m = env.match(line)) {
			line.replace(m.capturedStart(), m.capturedLength(), qEnvironmentVariable(m.captured(1).toUtf8().constData()));
		}
		const QString cmd = line.section(QLatin1Char(' '), 0, 0);
		fprintf(stderr, "[test] %s\n", qPrintable(line));
		const QString arg = line.section(QLatin1Char(' '), 1);
		if (cmd == QLatin1String("mark")) {
			mark().restart();
			continue;
		}
		if (cmd == QLatin1String("time")) {
			// "time label": ms since the last mark, and since the process started (startup).
			fprintf(stderr, "[time] %s: %lld ms since mark, %lld ms since start\n", qPrintable(arg), mark().elapsed(), sinceStart());
			continue;
		}
		if (cmd == QLatin1String("wait")) {
			QTimer::singleShot(arg.toInt(), window, [window, lines, done] { run(window, lines, done); });
			return;
		}
		if (cmd == QLatin1String("focus")) {
			QWidget *t = focusTarget();
			fprintf(stderr, "[test] focus: %s %s\n", t ? t->metaObject()->className() : "none", t ? qPrintable(t->objectName()) : "");
		} else if (cmd == QLatin1String("keys")) {
			sendKeys(arg);
		} else if (cmd == QLatin1String("type")) {
			typeText(QString(arg).replace(QStringLiteral("\\n"), QStringLiteral("\n")).replace(QStringLiteral("\\t"), QStringLiteral("\t")));
		} else if (cmd == QLatin1String("ime") || cmd == QLatin1String("commit")) {
			// What an input method (Korean, Japanese, Chinese) sends: "ime 한" shows 한 as the
			// text being composed, "commit 한 ㄱ" commits 한 and starts composing ㄱ.
			QWidget *target = QApplication::focusWidget();
			if (target) {
				const QString first = arg.section(QLatin1Char(' '), 0, 0);
				const QString preedit = cmd == QLatin1String("ime") ? arg : arg.section(QLatin1Char(' '), 1);
				QList<QInputMethodEvent::Attribute> attributes;
				attributes << QInputMethodEvent::Attribute(QInputMethodEvent::Cursor, int(preedit.size()), 1);
				QInputMethodEvent event(preedit, attributes);
				if (cmd == QLatin1String("commit")) {
					event.setCommitString(first);
				}
				QApplication::sendEvent(target, &event);
			}
		} else if (cmd == QLatin1String("drag")) {
			// "drag x1 y1 x2 y2": press, move in steps, release (drawing, selecting), in snap coordinates.
			const QStringList parts = arg.split(QLatin1Char(' '));
			const QPoint from(parts.value(0).toInt(), parts.value(1).toInt());
			const QPoint to(parts.value(2).toInt(), parts.value(3).toInt());
			QPoint local;
			QWidget *target = widgetAt(window, from, &local);
			if (target) {
				const QPoint offset = from - local;
				QMouseEvent press(QEvent::MouseButtonPress, local, window->mapToGlobal(from), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
				QApplication::sendEvent(target, &press);
				for (int i = 1; i <= 12; ++i) {
					const QPoint at = from + (to - from) * i / 12;
					QMouseEvent move(QEvent::MouseMove, at - offset, window->mapToGlobal(at), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
					QApplication::sendEvent(target, &move);
				}
				QMouseEvent release(QEvent::MouseButtonRelease, to - offset, window->mapToGlobal(to), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
				QApplication::sendEvent(target, &release);
			}
		} else if (cmd == QLatin1String("rightclick")) {
			// Posted, so the menu it opens doesn't stop the script.
			const QPoint at(arg.section(QLatin1Char(' '), 0, 0).toInt(), arg.section(QLatin1Char(' '), 1, 1).toInt());
			QPoint local;
			if (QWidget *target = widgetAt(window, at, &local)) {
				QApplication::postEvent(target, new QContextMenuEvent(QContextMenuEvent::Mouse, local, window->mapToGlobal(at)));
			}
		} else if (cmd == QLatin1String("dblclick")) {
			const QPoint pos(arg.section(QLatin1Char(' '), 0, 0).toInt(), arg.section(QLatin1Char(' '), 1, 1).toInt());
			QPoint local;
			if (QWidget *target = widgetAt(window, pos, &local)) {
				for (const QEvent::Type type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease, QEvent::MouseButtonDblClick, QEvent::MouseButtonRelease }) {
					QMouseEvent e(type, local, window->mapToGlobal(pos), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
					QApplication::sendEvent(target, &e);
				}
			}
		} else if (cmd == QLatin1String("clicklater")) {
			// Like click, but posted: a click that opens a modal dialog doesn't hold up the script.
			const QPoint pos(arg.section(QLatin1Char(' '), 0, 0).toInt(), arg.section(QLatin1Char(' '), 1, 1).toInt());
			QPoint local;
			if (QWidget *target = widgetAt(window, pos, &local)) {
				QCoreApplication::postEvent(target, new QMouseEvent(QEvent::MouseButtonPress, local, window->mapToGlobal(pos), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier));
				QCoreApplication::postEvent(target, new QMouseEvent(QEvent::MouseButtonRelease, local, window->mapToGlobal(pos), Qt::LeftButton, Qt::NoButton, Qt::NoModifier));
			}
		} else if (cmd == QLatin1String("click")) {
			const QPoint pos(arg.section(QLatin1Char(' '), 0, 0).toInt(), arg.section(QLatin1Char(' '), 1, 1).toInt());
			QPoint localPoint;
			QWidget *target = widgetAt(window, pos, &localPoint);
			if (target) {
				const QPointF local = localPoint;
				// "click x y shift": Shift held.
				const Qt::KeyboardModifiers mods = arg.section(QLatin1Char(' '), 2, 2) == QLatin1String("shift") ? Qt::ShiftModifier : Qt::NoModifier;
				QMouseEvent press(QEvent::MouseButtonPress, local, window->mapToGlobal(pos), Qt::LeftButton, Qt::LeftButton, mods);
				QApplication::sendEvent(target, &press);
				QMouseEvent release(QEvent::MouseButtonRelease, local, window->mapToGlobal(pos), Qt::LeftButton, Qt::NoButton, mods);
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
		} else if (cmd == QLatin1String("tablet")) {
			// "tablet press|move|release x y pressure": a pen, as a drawing tablet sends it.
			static QPointingDevice pen(QStringLiteral("RYTE test pen"), 4242, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
				QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3);
			const QStringList parts = arg.split(QLatin1Char(' '));
			const QString phase = parts.value(0);
			const QPoint pos(parts.value(1).toInt(), parts.value(2).toInt());
			const qreal pressure = parts.value(3).toDouble();
			QWidget *target = window->childAt(pos);
			if (target) {
				const QEvent::Type type = phase == QLatin1String("press") ? QEvent::TabletPress : phase == QLatin1String("release") ? QEvent::TabletRelease : QEvent::TabletMove;
				const Qt::MouseButtons buttons = type == QEvent::TabletRelease ? Qt::NoButton : Qt::LeftButton;
				QTabletEvent event(type, &pen, target->mapFrom(window, pos), window->mapToGlobal(pos), pressure, 0, 0, 0, 0, 0, Qt::NoModifier,
					type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton, buttons);
				QApplication::sendEvent(target, &event);
			}
		} else if (cmd == QLatin1String("snap")) {
			grabAll(window).save(arg);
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
					// Posted, so a dialog the command opens doesn't stop the script.
					QTimer::singleShot(0, action, &QAction::trigger);
					break;
				}
			}
		} else if (cmd == QLatin1String("drop") || cmd == QLatin1String("droptab")) {
			// drop <x> <y> [shift] <path>|<path>…   files dragged from the file manager
			// droptab <x> <y>                         the focused editor's tab
			QStringList parts = arg.split(QLatin1Char(' '));
			const QPoint pos(parts.value(0).toInt(), parts.value(1).toInt());
			parts = parts.mid(2);
			Qt::KeyboardModifiers modifiers = Qt::NoModifier;
			if (parts.value(0) == QLatin1String("shift") || parts.value(0) == QLatin1String("alt")) {
				modifiers = parts.value(0) == QLatin1String("shift") ? Qt::ShiftModifier : Qt::AltModifier;
				parts.removeFirst();
			}
			auto *mime = new QMimeData;
			if (cmd == QLatin1String("drop")) {
				QList<QUrl> urls;
				for (const QString &path : parts.join(QLatin1Char(' ')).split(QLatin1Char('|'))) {
					urls << QUrl::fromLocalFile(path);
				}
				mime->setUrls(urls);
			} else {
				EditorTab *tab = nullptr;
				for (QWidget *w = focusTarget(); w && !tab; w = w->parentWidget()) {
					tab = qobject_cast<EditorTab *>(w);
				}
				mime->setData(QStringLiteral("application/x-ryte-editor-tab"), QByteArray::number(quintptr(tab)));
			}
			QWidget *target = window->childAt(pos);
			if (target) {
				const QPointF local = target->mapFrom(window, pos);
				const Qt::DropActions actions = cmd == QLatin1String("drop") ? Qt::CopyAction | Qt::MoveAction : Qt::CopyAction;
				QDragEnterEvent enter(local.toPoint(), actions, mime, Qt::LeftButton, modifiers);
				QApplication::sendEvent(target, &enter);
				QDragMoveEvent move(local.toPoint(), actions, mime, Qt::LeftButton, modifiers);
				QApplication::sendEvent(target, &move);
				QDropEvent drop(local, actions, mime, Qt::LeftButton, modifiers);
				QApplication::sendEvent(target, &drop);
				fprintf(stderr, "[test] drop on %s: %s\n", target->metaObject()->className(), drop.isAccepted() ? "accepted" : "ignored");
				if (cmd == QLatin1String("droptab")) {
					if (auto *main = qobject_cast<MainWindow *>(window)) {
						main->applyPendingTabDrop();
					}
				}
			}
			delete mime;
		} else if (cmd == QLatin1String("clip")) {
			// Puts text on the clipboard (\n and \t escapes) for a following paste.
			QApplication::clipboard()->setText(QString(arg).replace(QStringLiteral("\\n"), QStringLiteral("\n")).replace(QStringLiteral("\\t"), QStringLiteral("\t")));
		} else if (cmd == QLatin1String("size")) {
			window->resize(arg.section(QLatin1Char(' '), 0, 0).toInt(), arg.section(QLatin1Char(' '), 1, 1).toInt());
		} else if (cmd == QLatin1String("close")) {
			// Closes the window the way the user does (session, hot exit backups), then quits.
			fprintf(stderr, "[test] close: %s\n", window->close() ? "closed" : "refused");
			QApplication::exit(0);
			return;
		} else if (cmd == QLatin1String("expect")) {
			const QList<QPlainTextEdit *> outputs = window->findChildren<QPlainTextEdit *>(QStringLiteral("CommandConsoleOutput"));
			QPlainTextEdit *out = outputs.value(0);
			for (QWidget *top : QApplication::topLevelWidgets()) {
				if (!out) {
					out = top->findChild<QPlainTextEdit *>(QStringLiteral("CommandConsoleOutput"));
				}
			}
			if (!out || !out->toPlainText().contains(arg)) {
				fprintf(stderr, "[test] FAIL: the console doesn't show \"%s\". It shows:\n%s\n", qPrintable(arg), out ? qPrintable(out->toPlainText().right(1500)) : "(no console)");
				QApplication::exit(1);
				return;
			}
			fprintf(stderr, "[test] ok: %s\n", qPrintable(arg));
		} else if (cmd == QLatin1String("windows")) {
			for (QWidget *top : QApplication::topLevelWidgets()) {
				if (top->isVisible()) {
					fprintf(stderr, "[test] window: %s \"%s\"%s\n", top->metaObject()->className(), qPrintable(top->windowTitle()), top->isModal() ? " (modal)" : "");
				}
			}
		} else if (cmd == QLatin1String("fail")) {
			fprintf(stderr, "[test] FAIL: %s\n", qPrintable(arg));
			QApplication::exit(1);
			return;
		} else if (cmd == QLatin1String("quit")) {
			QApplication::exit(0);
			return;
		}
	}
	if (done) {
		done();
	} else {
		QApplication::exit(0);
	}
}

// RYTE_AGENT_DRIVER: a local socket where an AI agent sends one script line at a time. Each line is
// answered with one JSON line once it has run (or after 2 s, when it opened a dialog that waits),
// and the window is saved as RYTE_AGENT_FRAMES/frame.jpg for the agent and the watching user.
void serveAgent(QWidget *window)
{
	auto *server = new QLocalServer(window);
	const QString name = qEnvironmentVariable("RYTE_AGENT_DRIVER");
	QLocalServer::removeServer(name);
	if (!server->listen(name)) {
		fprintf(stderr, "[agent] cannot listen on %s: %s\n", qPrintable(name), qPrintable(server->errorString()));
		QApplication::exit(1);
		return;
	}
	QObject::connect(server, &QLocalServer::newConnection, window, [server, window] {
		QLocalSocket *socket = server->nextPendingConnection();
		QObject::connect(socket, &QLocalSocket::disconnected, window, [] { QApplication::exit(0); }); // the agent is gone
		QObject::connect(socket, &QLocalSocket::readyRead, window, [socket, window] {
			while (socket->canReadLine()) {
				const QString line = QString::fromUtf8(socket->readLine()).trimmed();
				auto replied = std::make_shared<bool>(false);
				const QPointer<QLocalSocket> to(socket);
				const auto answer = [to, window, replied] {
					if (*replied) return;
					*replied = true;
					// a moment for repaints and animations, then the picture
					QTimer::singleShot(250, window, [to, window] {
						const QString frames = qEnvironmentVariable("RYTE_AGENT_FRAMES");
						QJsonObject reply { { QStringLiteral("ok"), true } };
						if (!frames.isEmpty()) {
							const QString path = frames + QStringLiteral("/frame.jpg");
							const QImage image = grabAll(window).toImage();
							QSaveFile f(path); // never a half-written picture for the viewer
							if (f.open(QIODevice::WriteOnly) && image.save(&f, "JPG", 82) && f.commit()) {
								reply.insert(QStringLiteral("frame"), path);
								reply.insert(QStringLiteral("width"), image.width());
								reply.insert(QStringLiteral("height"), image.height());
							}
						}
						QStringList windows;
						for (QWidget *top : QApplication::topLevelWidgets()) {
							if (top != window && top->isVisible() && top->isWindow() && top->width() > 4) {
								windows << QStringLiteral("%1 \"%2\"%3").arg(QString::fromLatin1(top->metaObject()->className()), top->windowTitle(), top->isModal() ? QStringLiteral(" (modal)") : QString());
							}
						}
						reply.insert(QStringLiteral("windows"), QJsonArray::fromStringList(windows));
						if (to) {
							to->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n');
							to->flush();
						}
					});
				};
				QTimer::singleShot(2000, window, answer); // a modal dialog keeps run() from returning
				QTimer::singleShot(0, window, [window, line, answer] { run(window, { line }, answer); });
			}
		});
	});
}

} // namespace

void start(QWidget *window)
{
	if (!qEnvironmentVariableIsEmpty("RYTE_AGENT_DRIVER")) {
		g_window = window;
		serveAgent(window);
		return;
	}
	QFile f(qEnvironmentVariable("RYTE_TEST_SCRIPT"));
	if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
		return;
	}
	const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
	g_window = window;
	QTimer::singleShot(300, window, [window, lines] { run(window, lines); });
}

}
