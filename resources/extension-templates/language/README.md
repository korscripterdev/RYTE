# ${displayName}

Language support for `.${name}` files.

## Try it

Open `example.${name}`: it is recognized as **${displayName}** (status bar), `Ctrl+/` comments with `#`, brackets close themselves and `fn` + Tab inserts a function.

**Syntax highlighting** comes from `syntaxes/${name}.xml`, a [KSyntaxHighlighting](https://docs.kde.org/stable5/en/kate/katepart/highlight.html) definition — the engine RYTE (and Kate) use for its 300+ languages. RYTE loads new grammars when it starts, so restart RYTE once after creating or renaming the grammar file; changes to keywords and rules are picked up after a restart as well.

## Files

| File | What it is |
| --- | --- |
| `ryte-extension.json` | the language id, file extensions, grammar and snippets |
| `language-configuration.json` | comment markers and bracket pairs (VS Code's format) |
| `syntaxes/${name}.xml` | highlighting rules |
| `snippets.json` | snippets |

A language extension can also add a language server: see the *Language Server* template, or `contributes.languageServers`.
