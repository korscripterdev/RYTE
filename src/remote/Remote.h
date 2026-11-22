#pragma once

// Remote machines: saved SSH, SFTP and FTP hosts, and the command lines that reach them with the
// system's own OpenSSH and curl. Passwords are never stored by RYTE: SSH asks for them in a terminal
// (and keys are encouraged), FTP passwords live in the system keychain.
// On macOS and Linux one SSH login is shared through OpenSSH's ControlMaster, so the terminal and
// the file browser don't ask twice.
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

namespace Remote {

enum class Protocol { Ssh, Ftp, Ftps };

struct Host
{
	QString id;      // stable, for the keychain entry
	QString name;    // shown in lists
	Protocol protocol = Protocol::Ssh;
	QString host;
	int port = 22;
	QString user;
	QString keyFile; // SSH private key, optional
	QString remoteDir; // where the file browser starts
	bool isSsh() const { return protocol == Protocol::Ssh; }
};

QList<Host> loadHosts();
bool saveHosts(const QList<Host> &hosts);
QString newId();
int defaultPort(Protocol p);
// "deploy@example.com:2222", "user@host", "host": fills host, user and port.
bool parseAddress(const QString &text, Host *host);

// ---- SSH ---------------------------------------------------------------------------------------

bool sharedLogins(); // ControlMaster (not with Windows' OpenSSH)
QStringList sshOptions(const Host &h);   // -p, -i, ControlMaster/ControlPath/ControlPersist
QStringList sshArgs(const Host &h);       // for a terminal: options + user@host
QStringList sftpArgs(const Host &h);      // sftp -b - … user@host (commands come on stdin)
QString target(const Host &h);            // "user@host" or "host"

// One sftp batch command with its arguments quoted the way sftp reads them.
QString sftpCommand(const QString &verb, const QStringList &paths);

// ---- FTP (curl) --------------------------------------------------------------------------------

QString ftpUrl(const Host &h, const QString &path, bool directory);
// The arguments before the URL: authentication comes from a netrc file, never the command line.
QStringList curlBase(const Host &h, const QString &netrcFile);
QString netrc(const Host &h, const QString &password);

// ---- Listings ----------------------------------------------------------------------------------

struct Entry
{
	QString name;
	bool isDir = false;
	bool isLink = false;
	qint64 size = -1;
	QString modified; // as the server wrote it
	QString permissions;
};

// `ls -l` lines (sftp, Unix FTP servers) and Windows/IIS FTP "MM-DD-YY  HH:MMAM  <DIR>  name" lines.
QList<Entry> parseListing(const QString &text);
QString joinPath(const QString &dir, const QString &name); // "/a" + "b" → "/a/b"
QString parentPath(const QString &dir);

} // namespace Remote
