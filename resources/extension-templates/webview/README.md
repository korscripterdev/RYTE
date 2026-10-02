# ${displayName}

A webview panel: an HTML page in an editor tab.

## Try it

Run *${displayName}: Open Panel* from the Command Palette (Ctrl+Shift+P). The page lists the workspace's files; click one to open it.

## How it works

- `extension.js` creates the panel with `ryte.window.createWebviewPanel` and sets `panel.webview.html`.
- In the page, `acquireRyteApi()` gives `postMessage`, `getState` and `setState`; messages from the extension arrive as `message` events.
- `media/style.css` uses RYTE's theme as CSS variables: `--ryte-background`, `--ryte-foreground`, `--ryte-accent`, `--ryte-border`, `--ryte-hover`, `--ryte-editor-font` … (VS Code's `--vscode-*` names work too), and `body` gets the class `ryte-dark` or `ryte-light`.
- Links to web sites open in the browser.

Edit any file and save: the extension reloads; run the command again to see the new page.
