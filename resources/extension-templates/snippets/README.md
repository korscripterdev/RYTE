# ${displayName}

Snippets in VS Code's format. Snippet files from VS Code extensions work unchanged.

## Try it

Open a JavaScript file, type `fetchj` and press **Tab**: Tab moves through the placeholders, and `${3|int,str|}` offers choices.

## Syntax

| | |
| --- | --- |
| `$1`, `${1:default}` | placeholders, in order; `$0` is where the caret ends |
| `${1|a,b,c|}` | a choice |
| `$TM_FILENAME`, `$CURRENT_YEAR`, `$CLIPBOARD`, `$UUID` … | variables |
| `${1/(.*)/${1:/upcase}/}` | transformations |

Add a language with another entry in `contributes.snippets` of `ryte-extension.json`; `"language": "*"` with a `.code-snippets` file uses each snippet's `scope`. Save and the snippets reload.
