// Commands on what is on screen: GUI.*, CLICK, INPUT, SETVALUE, TOGGLE, FOCUS, DRAG, SCROLL, GUIOPEN, GUICLOSE.
#include "ui/CommandSystem.h"
#include "ui/CommandSystemGui.h"
#include "terminal/TerminalPanel.h"
#include "ui/MainWindow.h"


#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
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
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMetaEnum>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollBar>
#include <QSpinBox>
#include <QSplitter>
#include <QSplitterHandle>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>

#include <algorithm>
#include <functional>
#include <tuple>

using namespace CommandGui;

void CommandSystem::addScreenBuiltins()
{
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
		{ QStringLiteral("COMMAND.GUI.HIGHLIGHT 12") }, false, QString(), [this](const CommandLine::Call &c) {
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
		{ { QStringLiteral("element"), QStringLiteral("element") } }, { QStringLiteral("COMMAND.INSPECT 15") }, false, QString(), [this](const CommandLine::Call &c) {
			return onElement(c, [this](Element &e) { return Result { true, describe(int(&e - m_elements.data()) + 1, e) }; });
		} };
	m_builtins << Builtin { QStringLiteral("CLICK"), QT_TR_NOOP("Press an element, or a dialog's button by its role (OK, CANCEL, YES, NO, SAVE, DISCARD, APPLY, CLOSE…)"),
		{ { QStringLiteral("element"), QStringLiteral("element") } }, { QStringLiteral("COMMAND.CLICK 12"), QStringLiteral("COMMAND.CLICK.OK"), QStringLiteral("COMMAND.CLICK.CANCEL") }, false, QString(),
		[this](const CommandLine::Call &c) {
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
		{ QStringLiteral("COMMAND.RIGHTCLICK 15") }, false, QString(), [this](const CommandLine::Call &c) {
			return onElement(c, [](Element &e) {
				const QPoint center = e.tab >= 0 ? static_cast<QTabBar *>(e.widget.data())->tabRect(e.tab).center() : e.widget->rect().center();
				QCoreApplication::postEvent(e.widget, new QContextMenuEvent(QContextMenuEvent::Keyboard, center, e.widget->mapToGlobal(center)));
				return Result { true, tr("Context menu requested; GUI.INSPECT numbers its items") };
			});
		} };
	m_builtins << Builtin { QStringLiteral("DOUBLECLICK"), QT_TR_NOOP("Double-click an element (opens items in lists and trees)"), { { QStringLiteral("element"), QStringLiteral("element") } },
		{ QStringLiteral("COMMAND.DOUBLECLICK 30") }, false, QString(), [this](const CommandLine::Call &c) {
			return onElement(c, [this](Element &e) {
				m_pointerWindow = e.widget->window();
				m_pointer = m_pointerWindow->mapFromGlobal(elementRect(e).center());
				return pointer(QStringLiteral("CLICK"), Qt::LeftButton, 2);
			});
		} };
	m_builtins << Builtin { QStringLiteral("FOCUS"), QT_TR_NOOP("Put the keyboard focus on an element, or on EDITOR, CONSOLE, TERMINAL, NEXT or PREVIOUS"),
		{ { QStringLiteral("target"), QStringLiteral("element") } }, { QStringLiteral("COMMAND.FOCUS 23"), QStringLiteral("COMMAND.FOCUS.EDITOR"), QStringLiteral("COMMAND.FOCUS.NEXT") }, false, QString(),
		[this](const CommandLine::Call &c) {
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
		QT_TR_NOOP("Undo in that field or editor"), [this](const CommandLine::Call &c) {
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
		true, QT_TR_NOOP("Set the old value again"), [this](const CommandLine::Call &c) {
			const QString value = c.args.mid(1).join(QLatin1Char(' '));
			return onElement(c, [value](Element &e) -> Result {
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
		{ QStringLiteral("COMMAND.TOGGLE 42") }, true, QT_TR_NOOP("Toggle it again"), [this](const CommandLine::Call &c) {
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

}

void CommandSystem::addWindowBuiltins()
{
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
}
