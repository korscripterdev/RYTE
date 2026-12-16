#pragma once

#include "collab/TextOperation.h"

#include <QColor>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTextDocument>

#include <functional>

class QTcpServer;
class QTcpSocket;

// Watches a QTextDocument and turns its edits into TextOperations (by comparing with a copy of
// the text, so formatting-only changes are ignored), and applies other people's operations to it
// without reporting them back as local edits.
class DocBinding : public QObject
{
	Q_OBJECT

public:
	DocBinding(QTextDocument *doc, QObject *parent = nullptr);
	QTextDocument *document() const { return m_doc; }
	QString text() const { return m_shadow; }
	bool applyRemote(const TextOperation &op); // false when it doesn't fit the text
	static QString documentText(const QTextDocument *doc); // block separators as '\n'

signals:
	void localEdit(const TextOperation &op);

private:
	void onChange(int from, int removed, int added);
	QPointer<QTextDocument> m_doc;
	QString m_shadow;
	bool m_applying = false;
};

struct CollabPeer {
	QString id;
	QString name;
	QColor color;
	QString path;     // the file their cursor is in
	int position = -1;
	int anchor = -1;
};

// One side of a session: the host owns the files and the authoritative copy of each shared
// document (the text in its own editors); guests join with the address and the session code.
// Messages are lines of JSON over TCP.
// shortcut: the connection is not encrypted; over the internet, tunnel it (ssh -L) or use a VPN.
class CollabSession : public QObject
{
	Q_OBJECT

public:
	explicit CollabSession(QObject *parent = nullptr);
	~CollabSession() override;

	bool isHost() const { return m_server != nullptr; }
	bool isActive() const { return m_server || m_socket; }
	QString code() const { return m_code; }
	quint16 port() const;
	QString root() const { return m_root; }
	QString myName() const { return m_name; }
	QString myId() const { return m_myId; }
	void publishView(const QJsonObject &frame);
	void requestViewControl(const QJsonObject &action);
	QList<CollabPeer> peers() const { return m_peers.values(); }
	QList<CollabPeer> admittedPeers() const;
	// Authenticated collaboration transport only. Payloads contain public debate data,
	// never a provider configuration or credentials. Guests can only send to the host.
	bool sendDebateMessage(const QJsonObject &message, const QString &recipient = {});
	bool sendUnityMessage(const QJsonObject &message, const QString &recipient = {});

	// Host: listen on every interface; guests may open files under root.
	bool host(const QString &root, quint16 port, const QString &name, QString *error, bool loopbackOnly = false);
	// Host: put an editor's document into the session (relative path under root).
	void share(const QString &relativePath, QTextDocument *doc);
	void unshare(QTextDocument *doc);
	// Host: let a guest in (after joinRequested), or not.
	void admit(const QString &peerId, bool yes);

	// Guest.
	void join(const QString &address, quint16 port, const QString &code, const QString &name);
	void requestFile(const QString &relativePath);
	void requestFileList();
	void requestSave(const QString &relativePath);
	// Guest: the editor a requested file was opened in.
	void attach(const QString &relativePath, QTextDocument *doc);

	// Both: where my cursor is (sent a moment later, at most every 100 ms).
	void setCursor(const QString &relativePath, int position, int anchor);
	void leave();
	void setDocumentFilter(std::function<bool(const QString &)> filter);

	static QString makeCode();
	static bool safeRelativePath(const QString &path); // no "..", not absolute

signals:
	void joinRequested(const QString &peerId, const QString &name, const QString &address); // host
	void peersChanged();
	void peerLeft(const QString &name);
	void joined(const QStringList &openFiles);                    // guest: in, with the host's open files
	void fileArrived(const QString &relativePath, const QString &text); // guest: open it, then attach()
	void fileList(const QStringList &files);                      // guest
	void openOnHost(const QString &relativePath);                 // host: a guest wants a file that isn't open
	void saveRequested(const QString &relativePath);              // host
	void cursorsChanged(const QString &relativePath);
	void ended(const QString &reason);
	void failed(const QString &error);
	void viewFrame(const QJsonObject &frame);
	void viewControl(const QString &peerId, const QJsonObject &action);
	void debateMessage(const QString &sender, const QJsonObject &message);
	void sessionClosed();
	void unityMessage(const QString &sender, const QJsonObject &message);

private:
	struct Doc {
		QString path;
		DocBinding *binding = nullptr;
		QList<TextOperation> history; // host: every operation since it was shared
		OtClient client;              // guest
		QString text;                 // guest: the text while no editor is attached
	};
	struct Connection {
		QTcpSocket *socket = nullptr;
		QByteArray buffer;
		QString peerId;
		bool admitted = false;
		qint64 controlWindow = 0;
		qint64 lastViewRequest = 0;
		int controlCount = 0;
		qint64 debateWindow = 0;
		int debateCount = 0;
		qint64 unityWindow = 0;
		int unityCount = 0;
		QSet<QString> openDocs;
	};

	void send(QTcpSocket *socket, const QJsonObject &message);
	void broadcast(const QJsonObject &message, const QString &path, QTcpSocket *except = nullptr);
	void readLines(QTcpSocket *socket, QByteArray &buffer, const std::function<void(const QJsonObject &)> &handle);
	void hostHandle(Connection &c, const QJsonObject &m);
	void guestHandle(const QJsonObject &m);
	void sendDoc(Connection &c, const QString &path);
	Doc *docFor(const QString &path);
	void hostLocalEdit(const QString &path, const TextOperation &op);
	void flushCursor();
	void transformCursors(const QString &path, const TextOperation &op);
	Connection *connectionOf(const QString &peerId) const;
	QStringList workspaceFiles() const;
	QColor colorFor(int index) const;

	QTcpServer *m_server = nullptr;
	QList<Connection *> m_connections;
	QTcpSocket *m_socket = nullptr; // guest
	QByteArray m_buffer;
	QString m_code, m_root, m_name, m_myId;
	QHash<QString, Doc> m_docs; // relative path
	QHash<QString, CollabPeer> m_peers;
	QHash<QString, QStringList> m_waiting; // host: a path guests asked for → their peer ids
	QJsonObject m_pendingCursor;
	bool m_cursorTimerOn = false;
	int m_nextColor = 0;
	std::function<bool(const QString &)> m_documentFilter;
};
