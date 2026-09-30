# KSyntaxHighlighting (vendored)

Syntax highlighting engine and definitions from KDE Frameworks
(<https://invent.kde.org/frameworks/syntax-highlighting>), tag **v6.20.0**.

- `src/` — library sources, MIT licensed (`LICENSES/MIT.txt`). Unmodified except for
  small additions marked `RYTE addition` (build a theme from in-memory JSON).
- `generated/` — replacements for headers normally produced by KDE's extra-cmake-modules.
- `syntax/` — syntax definition XML files, each under the license stated in the file
  (MIT, LGPL, BSD, …). They are shipped as separate, unmodified data files.
  GPL-only definitions are **not** included (see `SKIPPED_GPL_DEFINITIONS.txt`);
  RYTE's own MIT replacements for JSON, Go, R and Markdown live in `resources/syntax/`.

Re-vendor with `python scripts/vendor_ksyntaxhighlighting.py <path-to-checkout>`.
