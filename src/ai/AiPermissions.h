#pragma once

#include <QString>
#include <QStringList>

// What the AI chat may do without asking: writing, editing and deleting files and running
// commands each have a mode (Settings › AI › Permissions):
//   ask    – the user confirms every action (the default)
//   auto   – RYTE judges the risk: safe actions run, risky ones still ask
//   allow  – everything runs without asking (chosen only after a warning)
namespace AiPermissions {

enum class Kind { WriteFile, EditFile, DeleteFile, RunCommand, RunRemote, Record }; // RunRemote: a command on an SSH host; Record: RYTE's window to a video
enum class Mode { Ask, Auto, Allow };
enum class Decision { Run, Ask };

QString settingKey(Kind kind);
Mode mode(Kind kind);
void setMode(Kind kind, Mode mode);
QList<Kind> kinds();
// Every kind and the Studio editors at once: Allow gives the AI full access, Ask takes it back.
void setEveryMode(Mode mode);
QString modeName(Mode mode);
Mode modeFromName(const QString &name);

struct Request {
	Kind kind = Kind::WriteFile;
	QString path;			  // files: the absolute path
	bool insideFolder = true; // the path is in the open folder
	bool createdByAi = false; // the AI created this file earlier in the chat (deleting it is safe)
	QString command;		  // commands: the command line
};

// What to do with one action under the current mode. `reason` says why "auto" asks.
Decision decide(const Request &request, QString *reason = nullptr);

// "auto" helpers (public for tests).
bool sensitivePath(const QString &path); // .git, .env, keys, credentials, system folders
bool safeCommand(const QString &command); // read-only or build / test commands
bool dangerousCommand(const QString &command);

// Studio editors (game scenes, UI designs, pictures, documents…): every change is one undo step.
//   readOnly – the AI may read the editor (studio_state) but gets no tool that changes it
//   ask      – the user approves each change set
//   allow    – changes are applied at once
enum class StudioMode { ReadOnly, Ask, Allow };
StudioMode studioMode(); // ai.permissions.studio
StudioMode studioModeFromName(const QString &name);
bool studioToolAllowed(StudioMode mode, const QString &tool); // ui_apply, studio_apply, studio_create, studio_state
bool studioAsks(StudioMode mode);

} // namespace AiPermissions
