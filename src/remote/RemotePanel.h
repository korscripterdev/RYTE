#pragma once

// Saved SSH / SFTP / FTP hosts and a browser for their files: list, download, upload, new folder,
// rename, delete, and open a remote file in RYTE so that saving it uploads it again.
#include "editor/EditorTab.h"
#include "remote/Remote.h"

#include <QHash>

class QFileSystemWatcher;
class QLabel;
class QLineEdit;
class QListWidget;
class QTreeWidget;

class RemotePanel : public EditorTab
{
	Q_OBJECT
public:
	explicit RemotePanel(QWidget *parent = nullptr);
	QString title() const override;
	QString iconName() const override { return QStringLiteral("globe"); }

signals:
	void terminalRequested(const QString &command, const QString &cwd, const QString &title);
	void openFileRequested(const QString &path);

private:
	struct Op
	{
		QStringList sftp;                    // SSH: batch commands
		QList<QStringList> curl;             // FTP: one curl call per entry (arguments after the base)
		std::function<void(const QString &output)> done;
		QString busyText;
	};

	void reloadHosts();
	const Remote::Host *currentHost() const;
	void editHost(bool create);
	void connectTerminal();
	void browse(const QString &dir);
	void run(const Op &op);
	QString ftpPassword(const Remote::Host &h, bool ask);
	QStringList selectedNames(bool *anyDir = nullptr) const;
	void download();
	void upload();
	void newFolder();
	void renameEntry();
	void deleteEntries();
	void openEntry(const QString &name);

	QList<Remote::Host> m_hosts;
	QListWidget *m_hostList = nullptr;
	QLineEdit *m_path = nullptr;
	QTreeWidget *m_files = nullptr;
	QLabel *m_status = nullptr;
	QString m_dir;
	bool m_busy = false;
	QFileSystemWatcher *m_watcher = nullptr;
	QHash<QString, std::pair<QString, QString>> m_opened; // local copy → (host id, remote path)
	QHash<QString, QString> m_sessionPasswords;            // FTP passwords for this session only
};
