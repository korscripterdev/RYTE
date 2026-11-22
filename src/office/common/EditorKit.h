#pragma once

#include <QColor>
#include <QKeySequence>
#include <QString>
#include <QStringList>

#include <functional>

class QAction;
class QDoubleSpinBox;
class QFormLayout;
class QMenu;
class QSpinBox;
class QToolBar;
class QToolButton;
class QWidget;

// Small building blocks shared by the Studio editors, so their toolbars and dialogs look alike.
namespace EditorKit {

QToolBar *toolBar(QWidget *parent);
QToolButton *button(QToolBar *bar, const QString &text, const QString &tip, std::function<void()> fn, bool checkable = false);
// The same with a theme icon (resources/icons) instead of text; the icon follows theme changes.
QToolButton *iconButton(QToolBar *bar, const QString &icon, const QString &tip, std::function<void()> fn, bool checkable = false);
// Gives any tool button a theme icon that follows theme changes; with text, the text stays beside it.
void setThemeIcon(QToolButton *button, const QString &icon, const QString &text = QString());
// A button that opens a menu; add actions to the returned menu.
QMenu *menuButton(QToolBar *bar, const QString &text, const QString &tip, QToolButton **button = nullptr);
// With a shortcut and an owner, the owner widget (the editor) also answers the shortcut.
QAction *add(QMenu *menu, const QString &text, std::function<void()> fn, const QKeySequence &shortcut = QKeySequence(), QWidget *owner = nullptr);
// A colour from the colour dialog (with alpha when asked); invalid when cancelled.
QColor pickColor(QWidget *parent, const QColor &initial, const QString &title, bool alpha = false);
// A square swatch on a tool button.
void setSwatch(QToolButton *button, const QColor &color);

// A file name from the save dialog, with the extension of the chosen filter added when missing.
QString saveFileName(QWidget *parent, const QString &title, const QString &suggested, const QString &filters, QString *selectedFilter = nullptr);
bool writeFile(QWidget *parent, const QString &path, const QByteArray &data);
void showError(QWidget *parent, const QString &title, const QString &message);

// A dialog of labelled number fields; false when cancelled. `values` holds the start values and
// gets the results.
struct Field {
	QString label;
	double value = 0;
	double min = 0;
	double max = 100;
	int decimals = 0;
	QString suffix;
};
bool askNumbers(QWidget *parent, const QString &title, QList<Field> &fields);
// One choice from a list; -1 when cancelled.
int askChoice(QWidget *parent, const QString &title, const QString &label, const QStringList &items, int current = 0);

} // namespace EditorKit
