# Bundled fonts

| File | Font | Used for |
| --- | --- | --- |
| `suite-variable.ttf` | SUITE Variable (SUNN) | Default interface, browser start page and Windows installer; weights 300–900 |
| `d2coding.ttf` | D2Coding (NAVER) | Hangul in the code editor and terminal; Latin text keeps the editor font |

SUITE is bundled unmodified from the [official repository](https://github.com/sun-typeface/SUITE),
commit `a114fec078bfcbdc93a7b2190510ab83de2a2d40`,
`fonts/variable/ttf/SUITE-Variable.ttf`. Its Qt family name is `SUITE Variable`.

SHA-256: `b4b0ce52ccc5c6a26feeac3f359f9bff20d3c5e8900396271d358270baf62a45`.

SUITE uses the SIL Open Font License 1.1. The unmodified copyright and license text
is in [SUITE-OFL.txt](SUITE-OFL.txt), embedded in the app and installer resources,
and copied to `RYTE.app/Contents/Resources/licenses/` on macOS or the application's
`licenses/` directory on Windows/Linux. Distribution packages retain that directory.
D2Coding uses the same license; its license information is embedded in the font's name table.

Fonts load from bundled resources and need no system installation or network access.
An explicitly selected interface font in a user theme or settings takes precedence
over the default. Code editor and terminal font settings are independent.
