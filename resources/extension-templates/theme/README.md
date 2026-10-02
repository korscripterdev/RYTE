# ${displayName}

Two color themes in VS Code's color theme format. RYTE turns `colors` and `tokenColors` into its own theme colors, so themes from VS Code / Open VSX work too.

## Try it

1. Pick **${displayName} Dark** in *Color Theme…* (status bar, or the Command Palette).
2. Change a color in `themes/dark-color-theme.json` and save: RYTE reloads the theme right away.

## What maps to what

| VS Code | RYTE |
| --- | --- |
| `editor.background`, `editor.foreground` | editor background and text |
| `sideBar.background` | panels |
| `activityBar.*`, `statusBar.*`, `tab.*` | the bars and tabs |
| `focusBorder`, `button.background` | accent color |
| `tokenColors` (keyword, string, comment, entity.name.function …) | syntax colors |

A RYTE theme file (exported from the *Theme Studio*) works as well: it can also set corner radius, transparency, a background image, fonts and animations.

*Extensions › Package Extension…* makes a `.rytex` file to share.
