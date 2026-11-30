// GUI elements by number or path, the inspect overlay, and the command pointer inside RYTE's windows.
#include "ui/CommandSystem.h"
#include "ui/CommandSystemGui.h"
#include "ui/MainWindow.h"


#include "ui/MainWindowPanels.h"

#include <QAbstractButton>
#include <QAbstractSlider>
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QSpinBox>
#include <QTabBar>

#include <algorithm>
#include <functional>
#include <tuple>

using namespace CommandGui;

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