#pragma once

#include <QString>

class QAction;
class QMenu;

// Long menus read better as a few submenus: "Docker: Open Containers", "Docker: Prune…" become
// "Docker ▸ Open Containers, Prune…". The command keeps its id (keybindings.json) and its full
// name, which the command palette, help and keyboard shortcut lists go on showing.
namespace MenuGrouping {

// The command's full name, "Docker: Open Containers", whatever its menu item reads now.
QString title(const QAction *action);

// Moves the items of menu (and of its submenus) whose names share a "Prefix: " into a "Prefix"
// submenu, at the place of the first one, when at least minItems share it. A prefix that is the
// menu's own name is only dropped from the items.
void groupByPrefix(QMenu *menu, int minItems = 2);

}
