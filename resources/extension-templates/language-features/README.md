# ${displayName}

Language features written in JavaScript, here for `.env` files.

## Try it

Open `example.env`:

- **Completions** — on an empty line press Ctrl+Space; after `NODE_ENV=` you get its values.
- **Hover** — point at `DATABASE_URL`.
- **Go to Definition** — F12 on a name.
- **Diagnostics** — `port` is reported in the Problems panel (not UPPER_CASE); set a name twice to see a warning.
- **Formatting** — Shift+Alt+F removes the spaces in `PORT = 8080`.
- **Decorations** — secret values are dimmed with a note.
- **Inline suggestion** — type `PORT=` on a new line: gray `3000`, Tab accepts.

## APIs used

`ryte.languages.registerCompletionItemProvider`, `registerHoverProvider`, `registerDefinitionProvider`, `registerDocumentFormattingEditProvider`, `registerInlineCompletionItemProvider`, `createDiagnosticCollection`, and `ryte.window.createTextEditorDecorationType`. Results join those of language servers.

For a whole language with an existing language server, see the *Language Server* template.
