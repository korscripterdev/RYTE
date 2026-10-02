#pragma once

class QWidget;

// Development aid: when RYTE_TEST_SCRIPT names a file, RYTE runs it against the
// main window and quits. Settings and data go to Qt's test folders (never the
// user's), and with QT_QPA_PLATFORM=offscreen nothing appears on screen.
//
//   wait 500             milliseconds
//   keys Ctrl+Shift+P    key sequence sent to the focused widget
//   type hello           text typed into the focused widget
//   click 400 200        left click at window coordinates (and focus that widget)
//   focus                print the widget that gets keys
//   editor               put the keyboard focus in the active code editor
//   wheel 400 200 -360   wheel at window coordinates (x, y), vertical delta
//   snap out.png         grab the window (with its popups)
//   text                 print the focused editor's text and caret
//   size 1280 800        resize the window
//   open path            open a file or folder
//   openat 3 5 path      open a file at line 3, column 5
//   command Save         run a command by its id (untranslated menu text)
//   quit
namespace TestDriver {

bool enabledEarly(); // call before anything reads QStandardPaths
void start(QWidget *window);

}
