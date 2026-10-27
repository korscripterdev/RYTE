#pragma once

#include <functional>

#include <QString>

class QWidget;

// Switches the keyboard input method to English while the user types somewhere only
// Latin keys make sense (recording a shortcut, the command palette), and back afterwards.
// macOS selects the ASCII-capable input source (Text Input Sources); Windows turns off the
// IME's native (Hangul, kana …) conversion mode for the window. Other systems do nothing.
namespace InputSource {

// Remembers the current input method and switches to English (when it isn't already).
void selectEnglish(QWidget *widget);
// Puts back what selectEnglish() replaced; does nothing when it changed nothing.
void restore(QWidget *widget);

// English input while widget has the keyboard focus, when enabled() says so.
void englishWhileFocused(QWidget *widget, std::function<bool()> enabled);

// workbench.input.englishInput: "shortcuts" places always, "palette" places when the
// setting asks for it ("auto" switches there only when the UI isn't Korean).
bool wantedFor(const char *place);

// A short label for the current input method: "A" for a Latin layout, "한" for Korean,
// "あ" for Japanese, "中" for Chinese …; empty where it can't be read (Linux).
QString currentLabel(QWidget *widget);
// Switches between English and the last non-Latin input method (the status bar item).
void toggle(QWidget *widget);

} // namespace InputSource
