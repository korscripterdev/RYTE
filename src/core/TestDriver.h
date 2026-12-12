#pragma once

class QWidget;

// Development aid: when RYTE_TEST_SCRIPT names a file, RYTE runs it against the
// main window and quits. Settings and data go to Qt's test folders (never the
// user's), and with QT_QPA_PLATFORM=offscreen nothing appears on screen.
//
//   wait 500             milliseconds
//   keys Ctrl+Shift+P    key sequence sent to the focused widget
//   type hello           text typed into the focused widget
//   ime 한               input method: show 한 as the text being composed
//   commit 한 ㄱ          input method: commit 한, then compose ㄱ (omit to end composing)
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
//   clip a\tb\n1\t2    put text on the clipboard
//   drop 400 200 a|b     drop files at window coordinates ("drop 400 200 shift a" holds Shift, "alt" Alt)
//   droptab 400 200      drag the focused editor's tab and drop it at window coordinates
//   expect text          stop with exit code 1 unless the Command Console shows text
//   windows              print the visible windows (modal ones marked)
//   fail message         stop with exit code 1 (a line that must not be reached)
//   close                close the window like the user (saves the session), then quit
//   quit
// With RYTE_AGENT_DRIVER=<socket> instead, an AI agent sends these lines one at a time over a local
// socket (AgentScreen) and each answer comes with a picture of the window.
// ${NAME} in a line is the environment variable NAME. RYTE_LANGUAGE=en fixes the UI language for a run.
namespace TestDriver {

bool enabledEarly(); // call before anything reads QStandardPaths
void start(QWidget *window);

}
