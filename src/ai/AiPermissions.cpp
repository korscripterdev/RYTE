#include "ai/AiPermissions.h"

#include "core/Settings.h"

#include <QCoreApplication>
#include <QRegularExpression>

namespace AiPermissions {

QString settingKey(Kind kind)
{
	switch (kind) {
	case Kind::WriteFile:
		return QStringLiteral("ai.permissions.writeFile");
	case Kind::EditFile:
		return QStringLiteral("ai.permissions.editFile");
	case Kind::DeleteFile:
		return QStringLiteral("ai.permissions.deleteFile");
	case Kind::RunCommand:
		return QStringLiteral("ai.permissions.runCommand");
	case Kind::RunRemote:
		return QStringLiteral("ai.permissions.ssh");
	case Kind::Record:
		return QStringLiteral("ai.permissions.record");
	}
	return QString();
}

QString modeName(Mode mode)
{
	return mode == Mode::Allow ? QStringLiteral("allow") : mode == Mode::Auto ? QStringLiteral("auto") : QStringLiteral("ask");
}

Mode modeFromName(const QString &name)
{
	return name == QLatin1String("allow") ? Mode::Allow : name == QLatin1String("auto") ? Mode::Auto : Mode::Ask;
}

StudioMode studioModeFromName(const QString &name)
{
	return name == QLatin1String("readOnly") ? StudioMode::ReadOnly : name == QLatin1String("allow") ? StudioMode::Allow : StudioMode::Ask;
}

StudioMode studioMode()
{
	return studioModeFromName(Settings::value(QStringLiteral("ai.permissions.studio")).toString());
}

bool studioToolAllowed(StudioMode mode, const QString &tool)
{
	return mode != StudioMode::ReadOnly || tool == QLatin1String("studio_state");
}

bool studioAsks(StudioMode mode)
{
	return mode == StudioMode::Ask;
}

QList<Kind> kinds()
{
	return { Kind::WriteFile, Kind::EditFile, Kind::DeleteFile, Kind::RunCommand, Kind::RunRemote, Kind::Record };
}

void setEveryMode(Mode m)
{
	for (Kind k : kinds()) setMode(k, m);
	Settings::setValue(QStringLiteral("ai.permissions.studio"), m == Mode::Allow ? QStringLiteral("allow") : QStringLiteral("ask"));
}

Mode mode(Kind kind)
{
	return modeFromName(Settings::value(settingKey(kind)).toString());
}

void setMode(Kind kind, Mode mode)
{
	Settings::setValue(settingKey(kind), modeName(mode));
}

bool sensitivePath(const QString &path)
{
	static const QRegularExpression sensitive(QStringLiteral(
		"(^|/)(\\.git|\\.ssh|\\.gnupg|\\.aws|\\.azure|\\.kube|\\.docker)(/|$)|(^|/)\\.env(\\.[^/]*)?$|(^|/)(id_rsa|id_ed25519|credentials|secrets?)(\\.[^/]*)?$|"
		"\\.(pem|key|p12|pfx|keystore|jks)$|^(/etc|/usr|/bin|/sbin|/System|/Library)/|^[A-Za-z]:/(Windows|Program Files)"),
		QRegularExpression::CaseInsensitiveOption);
	return sensitive.match(QString(path).replace(QLatin1Char('\\'), QLatin1Char('/'))).hasMatch();
}

bool dangerousCommand(const QString &command)
{
	static const QRegularExpression danger(QStringLiteral(
		"\\brm\\s+(-[a-z]*[rf][a-z]*\\s+)|\\brmdir\\b|\\bdel\\b|\\berase\\b|\\brd\\s+/s|Remove-Item|\\bformat\\b|\\bmkfs|\\bdd\\s+if=|\\bshutdown\\b|\\breboot\\b|"
		"\\bsudo\\b|\\bsu\\s|\\bchmod\\s+-R|\\bchown\\b|\\breg\\s+(add|delete)|Set-ItemProperty|\\bgit\\s+(push|reset\\s+--hard|clean|checkout\\s+--|rebase|filter-branch)|"
		"\\b(curl|wget|iwr|Invoke-WebRequest)\\b.*\\|\\s*(sh|bash|iex|powershell)|\\bnpm\\s+publish|\\bcargo\\s+publish|\\bpip\\s+install|\\bnpm\\s+(i|install)\\s+-g|"
		"\\bkill(all)?\\b|\\btaskkill\\b|>\\s*/dev/sd|:\\(\\)\\s*\\{"),
		QRegularExpression::CaseInsensitiveOption);
	return danger.match(command).hasMatch();
}

bool safeCommand(const QString &command)
{
	if (dangerousCommand(command) || command.contains(QLatin1Char('>')) || command.contains(QLatin1String("&&")) || command.contains(QLatin1Char(';'))
		|| command.contains(QLatin1Char('|'))) {
		return false; // chains and redirections are judged by the user
	}
	static const QRegularExpression safe(QStringLiteral(
		"^\\s*(git\\s+(status|log|diff|show|branch|blame|ls-files|rev-parse)\\b|ls\\b|dir\\b|pwd\\b|cat\\b|type\\b|head\\b|tail\\b|wc\\b|grep\\b|rg\\b|findstr\\b|"
		"echo\\b|where\\b|which\\b|tree\\b|cmake\\s+--build\\b|ctest\\b|make\\b|ninja\\b|cargo\\s+(build|test|check|clippy|fmt\\s+--check)\\b|"
		"go\\s+(build|test|vet)\\b|npm\\s+(test|run\\s+(build|test|lint))\\b|pnpm\\s+(test|build)\\b|yarn\\s+(test|build)\\b|pytest\\b|python\\s+-m\\s+(pytest|unittest)\\b|"
		"dotnet\\s+(build|test)\\b|mvn\\s+(test|compile)\\b|gradle\\s+(test|build)\\b|\\./gradlew\\s+(test|build)\\b|node\\s+--version|python\\s+--version|"
		// Read-only looks at a machine (mostly over SSH).
		"uptime\\b|df\\b|du\\b|free\\b|whoami\\b|hostname\\b|uname\\b|id\\b|date\\b|ps\\b|top\\s+-b\\s+-n\\s*1\\b|lsblk\\b|ss\\s+-[a-z]+\\b|"
		"systemctl\\s+(status|is-active|is-enabled|list-units)\\b|journalctl\\b|docker\\s+(ps|images|logs)\\b|nginx\\s+-t\\b)"),
		QRegularExpression::CaseInsensitiveOption);
	return safe.match(command).hasMatch();
}

Decision decide(const Request &request, QString *reason)
{
	const Mode m = mode(request.kind);
	if (m == Mode::Allow) {
		return Decision::Run;
	}
	if (m == Mode::Ask) {
		return Decision::Ask;
	}
	const auto ask = [reason](const char *why) {
		if (reason) {
			*reason = QCoreApplication::translate("AiPermissions", why);
		}
		return Decision::Ask;
	};
	switch (request.kind) {
	case Kind::Record:
		return ask(QT_TRANSLATE_NOOP("AiPermissions", "A recording shows whatever RYTE's window shows, which can include code or keys."));
	case Kind::RunRemote: // the same judgement as local commands: read-only ones run, the rest ask
	case Kind::RunCommand:
		if (dangerousCommand(request.command)) {
			return ask(QT_TRANSLATE_NOOP("AiPermissions", "The command can delete or change things outside the project, or publish them."));
		}
		return safeCommand(request.command) ? Decision::Run
											: ask(QT_TRANSLATE_NOOP("AiPermissions", "RYTE could not tell that the command is safe."));
	case Kind::DeleteFile:
		if (!request.insideFolder || sensitivePath(request.path)) {
			return ask(QT_TRANSLATE_NOOP("AiPermissions", "The file is outside the folder or holds settings, keys or history."));
		}
		return request.createdByAi ? Decision::Run : ask(QT_TRANSLATE_NOOP("AiPermissions", "The AI did not create this file."));
	case Kind::WriteFile:
	case Kind::EditFile:
		if (!request.insideFolder) {
			return ask(QT_TRANSLATE_NOOP("AiPermissions", "The file is outside the open folder."));
		}
		if (sensitivePath(request.path)) {
			return ask(QT_TRANSLATE_NOOP("AiPermissions", "The file holds settings, keys or history."));
		}
		return Decision::Run;
	}
	return Decision::Ask;
}

} // namespace AiPermissions
