# ${displayName}

A RYTE extension made from the **Command** template.

## Try it

- **Ctrl+Alt+H** (or *${displayName}: Hello World* in the Command Palette, Ctrl+Shift+P)
- Select some text, right-click › *Count Words in Selection*
- The status bar shows the word count of the active file (click it)
- Settings › Extensions › *${displayName}* changes the greeting

This folder is a **development folder**: save any file and RYTE reloads the extension. Errors appear as notifications and in *Output › Extension Host*.

## Files

| File | What it is |
| --- | --- |
| `ryte-extension.json` | The manifest: name, commands, key bindings, menus, settings (VS Code's `package.json` format) |
| `extension.js` | The code: `activate(context)` runs when an activation event happens |
| `l10n/bundle.l10n.ko.json` | Translations for `ryte.l10n.t(...)` |
| `types/ryte.d.ts` | The API, for suggestions while you type |

## The API

`require('ryte')` (or `require('vscode')`) gives the same names as VS Code's API: `commands`, `window`, `workspace`, `languages`, `env`, `l10n`, plus RYTE's `net.fetch`, `process.exec` and `theme`. Modern JavaScript works (async/await, classes, spread). Node.js modules other than `path`, `os` and `events` are not available.

## Share it

*Extensions › Package Extension…* makes `${name}-0.0.1.rytex`. Anyone can install it with *Extensions › Install from File…*.
