#pragma once
#include "collab/UnityProject.h"
#include <QFutureWatcher>
#include <QJsonObject>
#include <QPointer>
#include <QQueue>
#include <QTemporaryDir>
#include <QTimer>
#include <functional>
#include <memory>
class CollabSession;

class UnityCollab : public QObject
{
	Q_OBJECT
  public:
	explicit UnityCollab(CollabSession *session, UnityProject::Kind kind = UnityProject::Kind::Unity);
	UnityProject::Kind kind() const { return m_kind; }
	bool configure(const QString &root, QString *error);
	void stop();
	void refresh();
	void synchronize();
	bool pull(const QString &asset, bool discardLocal = false);
	bool publish(const QString &asset, bool replaceRemote = false);
	void reserve(const QString &asset, bool release = false);
	QString root() const { return m_root; }
	bool enabled() const { return m_enabled; }
	bool busy() const
	{
		return !m_in.isEmpty() || !m_out.isEmpty() || m_scan.isRunning() || !m_queue.isEmpty();
	}
	bool isHost() const;
	QString status() const { return m_status; }
	QString version() const { return m_version; }
	QMap<QString, UnityProject::File> local() const { return m_local.files; }
	QMap<QString, UnityProject::File> remote() const { return m_remote; }
	QSet<QString> conflicts() const { return m_conflicts; }
	QMap<QString, QString> reservations() const;
	QString ownerName(const QString &id) const;
	bool canAttachText(const QString &path, const QString &text);
	std::function<bool(const QString &)> unsaved;
  signals:
	void changed();
	void applied(const QStringList &paths);

  private:
	bool needsLock(const QString &path) const { return !UnityProject::liveText(path, m_kind); }
	QString descriptor() const;
	const UnityProject::Kind m_kind;
	struct Transfer {
		QString id, asset, peer;
		QList<UnityProject::Staged> files;
		std::shared_ptr<QTemporaryDir> staging;
		int index = 0;
		qint64 offset = 0, deadline = 0;
		bool explicitPull = false;
	};
	struct Lease {
		QString owner;
		qint64 until = 0;
	};
	bool send(const QString &peer, QJsonObject message);
	void receive(const QString &peer, const QJsonObject &message);
	void advertise(const QString &peer = {});
	void reconcile();
	void pump();
	void offer(const QString &peer, const QString &asset, const QJsonObject &base);
	void finishIncoming(const QString &peer);
	void reject(const QString &peer, const QString &id, const QString &why);
	void broadcastLocks();
	void maintain();
	void beginScan(bool full);
	QJsonObject bases(const QString &asset, bool current) const;
	QStringList members(const QString &asset) const;
	QPointer<CollabSession> m_session;
	QString m_root, m_version, m_status, m_nonce, m_descriptor;
	QMap<QString, QString> m_clientNonce;
	bool m_enabled = false, m_auto = false, m_ready = false, m_blocked = false;
	int m_epoch = 0, m_scanningEpoch = 0;
	UnityProject::Snapshot m_local;
	QMap<QString, UnityProject::File> m_remote;
	QMap<QString, QString> m_base;
	QMap<QString, Lease> m_locks;
	QSet<QString> m_clients, m_conflicts, m_ownLocks;
	QMap<QString, Transfer> m_in, m_out;
	QQueue<QString> m_queue;
	QTimer m_poll;
	QFutureWatcher<UnityProject::Snapshot> m_scan;
};
