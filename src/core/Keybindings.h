#pragma once

#include <QKeySequence>
#include <QList>
#include <QObject>
#include <QString>

class QAction;

// User keyboard shortcuts, stored next to settings.json in keybindings.json:
//
//   [ { "key": "Ctrl+K, Ctrl+X", "command": "Trim Trailing Whitespace" },
//     { "key": "Ctrl+/", "command": "-Toggle Line Comment" } ]   // "-" removes a default
//
// Commands are QActions created by MainWindow::addCommand; their "commandId"
// property is the untranslated menu text, "defaultKeys" the built-in shortcut
// and "editorKeys" a key the code editor handles itself (Ctrl+D, Ctrl+/ …).
namespace Keybindings {

struct Rule
{
	QKeySequence key;
	QString command;
	bool remove = false;
};

QString filePath();
void load();                       // reads keybindings.json (also called when it changes on disk)
QList<Rule> rules();

QList<QKeySequence> defaultKeys(const QAction *action); // built-in, including editor keys
QList<QKeySequence> effectiveKeys(const QAction *action);
bool isCustomized(const QAction *action);
void apply(QAction *action);       // sets the action's shortcuts (and menu hint)
void applyAll();

// Replaces the keys of a command; an empty list removes every key.
void setKeys(const QString &commandId, const QList<QKeySequence> &keys);
void reset(const QString &commandId);

// For the code editor: built-in editor keys the user unbound, and keys the
// user bound to other commands (the editor must let those through).
bool isEditorKeySuppressed(const QKeySequence &key);
bool isUserKey(const QKeySequence &key);

// A key sequence as shown to the user. With workbench.keyboard.koreanLabels the backslash key is
// shown as ₩, as printed on Korean keyboards.
QString displayText(const QKeySequence &key);
QString displayText(const QString &nativeText);

// Emits changed() after keybindings.json was edited (here or on disk).
class Notifier : public QObject
{
	Q_OBJECT
signals:
	void changed();
};
Notifier *notifier();

} // namespace Keybindings
