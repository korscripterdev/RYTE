# ${displayName}

Tree views: a new icon in the activity bar with **Bookmarks** and **TODO Comments**, and a **Recently Opened** section in the Explorer.

## Try it

- Click the new icon in the activity bar (left).
- Bookmark the active file with the **+** button above the list, or right-click a file in the Explorer › *Bookmark Active File*.
- Right-click a bookmark › *Remove Bookmark*.

## How it works

- `contributes.viewsContainers.activitybar` adds the icon; `contributes.views` lists the views in it (and `"explorer"` puts one in the Explorer).
- A **TreeDataProvider** (`getChildren`, `getTreeItem`, `onDidChangeTreeData`) fills each view; children load when a node opens.
- `menus["view/title"]` adds buttons to a view's title, `menus["view/item/context"]` to the right-click menu of items whose `contextValue` matches `viewItem`.
- `menus.commandPalette` with `"when": "false"` keeps internal commands out of the Command Palette.
