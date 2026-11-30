#include "core/Secrets.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincred.h>
#endif

namespace Secrets {

namespace {

const QString kService = QStringLiteral("RYTE");

#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
bool hasSecretTool()
{
	static const bool found = !QStandardPaths::findExecutable(QStringLiteral("secret-tool")).isEmpty();
	return found;
}

QString fallbackFile()
{
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/secrets.json");
}

QJsonObject readFallback()
{
	QFile f(fallbackFile());
	return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

bool writeFallback(const QJsonObject &o)
{
	QDir().mkpath(QFileInfo(fallbackFile()).absolutePath());
	QFile f(fallbackFile());
	if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		return false;
	}
	f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
	return f.write(QJsonDocument(o).toJson()) > 0;
}
#endif

#if !defined(Q_OS_WIN)
// Runs a helper and gives its output; the secret goes through stdin, not the command line.
bool run(const QString &program, const QStringList &args, const QByteArray &input, QByteArray *output)
{
	QProcess p;
	p.start(program, args);
	if (!p.waitForStarted(5000)) {
		return false;
	}
	if (!input.isNull()) {
		p.write(input);
	}
	p.closeWriteChannel();
	if (!p.waitForFinished(15000) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
		return false;
	}
	if (output) {
		*output = p.readAllStandardOutput();
	}
	return true;
}
#endif

} // namespace

bool set(const QString &name, const QString &secret)
{
	if (secret.isEmpty()) {
		return remove(name);
	}
#if defined(Q_OS_WIN)
	const std::wstring target = (kService + QLatin1Char('/') + name).toStdWString();
	const QByteArray blob = secret.toUtf8();
	CREDENTIALW cred = {};
	cred.Type = CRED_TYPE_GENERIC;
	cred.TargetName = const_cast<LPWSTR>(target.c_str());
	cred.CredentialBlobSize = DWORD(blob.size());
	cred.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char *>(blob.constData()));
	cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
	return CredWriteW(&cred, 0);
#elif defined(Q_OS_MACOS)
	// The command goes to "security -i" on stdin, which keeps the secret out of the process list.
	// (Not "-w" with the password on stdin: that reads it like a typed password and keeps only
	// 128 characters, which cut OpenAI's 164-character keys to 93.)
	// security prints non-ASCII passwords back as hex, so the value is stored as Base64.
	if (name.contains(QLatin1Char('"')) || name.contains(QLatin1Char('\\')) || name.contains(QLatin1Char('\n'))) {
		return false;
	}
	const QByteArray stored = "b64:" + secret.toUtf8().toBase64();
	const QByteArray command = "add-generic-password -U -s \"" + kService.toUtf8() + "\" -a \"" + name.toUtf8() + "\" -w " + stored + '\n';
	// "security -i" answers 0 even when a command fails, so the stored value is read back.
	return run(QStringLiteral("/usr/bin/security"), { QStringLiteral("-i") }, command, nullptr) && get(name) == secret;
#else
	if (hasSecretTool()) {
		return run(QStringLiteral("secret-tool"), { QStringLiteral("store"), QStringLiteral("--label=RYTE: ") + name, QStringLiteral("service"), kService,
			QStringLiteral("account"), name }, secret.toUtf8(), nullptr);
	}
	QJsonObject o = readFallback();
	o.insert(name, secret);
	return writeFallback(o);
#endif
}

QString get(const QString &name)
{
#if defined(Q_OS_WIN)
	const std::wstring target = (kService + QLatin1Char('/') + name).toStdWString();
	PCREDENTIALW cred = nullptr;
	if (!CredReadW(target.c_str(), CRED_TYPE_GENERIC, 0, &cred)) {
		return QString();
	}
	const QString value = QString::fromUtf8(reinterpret_cast<const char *>(cred->CredentialBlob), int(cred->CredentialBlobSize));
	CredFree(cred);
	return value;
#elif defined(Q_OS_MACOS)
	QByteArray out;
	if (!run(QStringLiteral("/usr/bin/security"), { QStringLiteral("find-generic-password"), QStringLiteral("-s"), kService, QStringLiteral("-a"), name, QStringLiteral("-w") },
			QByteArray(), &out)) {
		return QString();
	}
	const QByteArray value = out.trimmed();
	return value.startsWith("b64:") ? QString::fromUtf8(QByteArray::fromBase64(value.mid(4))) : QString::fromUtf8(value);
#else
	if (hasSecretTool()) {
		QByteArray out;
		return run(QStringLiteral("secret-tool"), { QStringLiteral("lookup"), QStringLiteral("service"), kService, QStringLiteral("account"), name }, QByteArray(), &out)
			? QString::fromUtf8(out).trimmed()
			: QString();
	}
	return readFallback().value(name).toString();
#endif
}

bool remove(const QString &name)
{
#if defined(Q_OS_WIN)
	const std::wstring target = (kService + QLatin1Char('/') + name).toStdWString();
	return CredDeleteW(target.c_str(), CRED_TYPE_GENERIC, 0) || GetLastError() == ERROR_NOT_FOUND;
#elif defined(Q_OS_MACOS)
	run(QStringLiteral("/usr/bin/security"), { QStringLiteral("delete-generic-password"), QStringLiteral("-s"), kService, QStringLiteral("-a"), name }, QByteArray(), nullptr);
	return true; // also fine when there was nothing to delete
#else
	if (hasSecretTool()) {
		run(QStringLiteral("secret-tool"), { QStringLiteral("clear"), QStringLiteral("service"), kService, QStringLiteral("account"), name }, QByteArray(), nullptr);
		return true;
	}
	QJsonObject o = readFallback();
	o.remove(name);
	return writeFallback(o);
#endif
}

QString storeName()
{
#if defined(Q_OS_WIN)
	return QCoreApplication::translate("Secrets", "Windows Credential Manager");
#elif defined(Q_OS_MACOS)
	return QCoreApplication::translate("Secrets", "macOS Keychain");
#else
	return hasSecretTool() ? QCoreApplication::translate("Secrets", "Secret Service (secret-tool)")
						   : QCoreApplication::translate("Secrets", "a file only you can read (install secret-tool to use the system keyring)");
#endif
}

} // namespace Secrets
