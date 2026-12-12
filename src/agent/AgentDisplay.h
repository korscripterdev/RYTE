#pragma once

#include "agent/AgentScreen.h"

#include <QJsonObject>
#include <QString>

// The win_ tools: a program the AI starts (a game it built) runs on this computer, but its window goes to
// an invisible screen RYTE adds, so the user's screen stays as it is. RYTE captures that window for the AI
// and the AI Screen tab, and sends clicks and keys to that process only, so the user's mouse never moves.
// macOS (an invisible screen; needs Screen Recording and Accessibility for RYTE) and Windows (the window moved off
// every monitor, captured with PrintWindow and driven with PostMessage); on Linux every call says it is unavailable.
namespace AgentDisplay {

// Blocks (with an event loop) until the step is done.
AgentScreen::Result call(const QString &tool, const QJsonObject &args);
bool running();
void stop(); // quit the program and remove the invisible screen
void showWindow(); // bring the program's window to the user's screen

// While an AI agent RYTE started (by its process id) is running, any window it opens itself — ignoring
// win_start — is moved to the invisible screen, so a program it launches never lands on the user's screen.
void watchAgent(qint64 pid);
void unwatchAgent(qint64 pid);

void serve(); // a local socket ryte-mcp forwards win_ calls to
QString serverName();

}
