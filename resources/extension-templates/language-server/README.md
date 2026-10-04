# ${displayName}

Connects a [language server](https://microsoft.github.io/language-server-protocol/) to RYTE. RYTE starts it for files of the listed languages and gets completions, diagnostics, hovers, go to definition, references, rename, formatting, code actions, semantic highlighting and inlay hints from it.

## Set it up

In `ryte-extension.json` › `contributes.languageServers`:

| Field | |
| --- | --- |
| `id` | a unique name; the server's settings are `languageServers.<id>.*` |
| `languages` | language ids (see *Change Language Mode…*) |
| `command` | the program: a command on PATH, or a path inside the extension (`./bin/server`) |
| `args` | its arguments; `${extensionPath}` is this folder |

The example starts **marksman** (Markdown) if it is installed (`marksman` on PATH). Replace it with any server, for example:

```json
{ "id": "zls", "languages": ["zig"], "command": "zls" }
{ "id": "ruby-lsp", "languages": ["ruby"], "command": "ruby-lsp" }
{ "id": "taplo", "languages": ["toml"], "command": "taplo", "args": ["lsp", "stdio"] }
```

Save and RYTE reloads the extension; open a file of that language and the status bar shows the server's state.

A server can ship inside the extension (put the executable in the folder and use a relative `command`): one build per platform, so check the platform in your packaging.
