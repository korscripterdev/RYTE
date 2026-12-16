#include "collab/Collab.h"
#include <QDateTime>

#include <QDir>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTextBlock>
#include <QTextCursor>
#include <QTimer>
#include <QUuid>

namespace {

constexpr qsizetype kMaxLine = 64 * 1024 * 1024; // one message; a larger one ends the connection
constexpr int kProtocol = 1;
const QString kHostId = QStringLiteral("host");

QJsonObject msg(const char *type, std::initializer_list<std::pair<QString, QJsonValue>> fields = {})
{
	QJsonObject o { { QStringLiteral("t"), QString::fromLatin1(type) } };
	for (const auto &[k, v] : fields) {
		o.insert(k, v);
	}
	return o;
}

QString type(const QJsonObject &m)
{
	return m.value(QStringLiteral("t")).toString();
}

QString str(const QJsonObject &m, const char *key)
{
	return m.value(QLatin1String(key)).toString();
}

} // namespace

// ---- DocBinding -----------------------------------------------------------------------------------

QString DocBinding::documentText(const QTextDocument *doc)
{
	QString text = doc->toRawText(); // toPlainText would turn non-breaking spaces into spaces
	text.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
	return text;
}

DocBinding::DocBinding(QTextDocument *doc, QObject *parent)
	: QObject(parent)
	, m_doc(doc)
	, m_shadow(documentText(doc))
{
	connect(doc, &QTextDocument::contentsChange, this, &DocBinding::onChange);
}

void DocBinding::onChange(int from, int removed, int added)
{
	if (m_applying || !m_doc) {
		return;
	}
	// shortcut: the whole text is read on each change (fine for source files; slow past a few MB).
	const QString now = documentText(m_doc);
	if (now == m_shadow) {
		return; // formatting only (the highlighter)
	}
	// Qt's numbers can run past the end (the last block's separator): narrow to what really differs.
	from = qBound(0, from, int(qMin(m_shadow.size(), now.size())));
	int oldEnd = int(m_shadow.size()), newEnd = int(now.size());
	int start = 0;
	while (start < oldEnd && start < newEnd && m_shadow.at(start) == now.at(start)) {
		++start;
	}
	while (oldEnd > start && newEnd > start && m_shadow.at(oldEnd - 1) == now.at(newEnd - 1)) {
		--oldEnd;
		--newEnd;
	}
	Q_UNUSED(removed)
	Q_UNUSED(added)
	TextOperation op;
	op.retain(start).remove(oldEnd - start).insert(now.mid(start, newEnd - start)).retain(int(m_shadow.size()) - oldEnd);
	m_shadow = now;
	emit localEdit(op);
}

bool DocBinding::applyRemote(const TextOperation &op)
{
	if (!m_doc || op.baseLength() != m_shadow.size()) {
		return false;
	}
	const auto next = op.apply(m_shadow);
	if (!next) {
		return false;
	}
	m_applying = true;
	QTextCursor c(m_doc);
	c.beginEditBlock();
	int at = 0;
	for (const TextOperation::Part &p : op.parts()) {
		switch (p.kind) {
		case TextOperation::Part::Retain:
			at += p.count;
			break;
		case TextOperation::Part::Insert:
			c.setPosition(at);
			c.insertText(p.text);
			at += int(p.text.size());
			break;
		case TextOperation::Part::Delete:
			c.setPosition(at);
			c.setPosition(at + p.count, QTextCursor::KeepAnchor);
			c.removeSelectedText();
			break;
		}
	}
	c.endEditBlock();
	m_applying = false;
	m_shadow = *next;
	if (documentText(m_doc) != m_shadow) {
		m_shadow = documentText(m_doc); // shouldn't happen; keep the copy honest
		return false;
	}
	return true;
}

// ---- CollabSession --------------------------------------------------------------------------------

CollabSession::CollabSession(QObject *parent)
	: QObject(parent)
{
}

CollabSession::~CollabSession()
{
	leave();
}

QString CollabSession::makeCode()
{
	static const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // no 0/O, 1/I
	QString code;
	for (int i = 0; i < 10; ++i) {
		code += QLatin1Char(alphabet[QRandomGenerator::system()->bounded(int(sizeof(alphabet) - 1))]);
	}
	return code.left(5) + QLatin1Char('-') + code.mid(5);
}

bool CollabSession::safeRelativePath(const QString &path)
{
	if (path.isEmpty() || QDir::isAbsolutePath(path) || path.startsWith(QLatin1Char('/')) || path.contains(QLatin1Char('\\'))) {
		return false;
	}
	for (const QString &part : path.split(QLatin1Char('/'))) {
		if (part.isEmpty() || part == QLatin1String("..") || part == QLatin1String(".")) {
			return false;
		}
	}
	return true;
}

quint16 CollabSession::port() const
{
	return m_server ? m_server->serverPort() : 0;
}

QColor CollabSession::colorFor(int index) const
{
	static const QColor colors[] = { QColor(0xe0, 0x6c, 0x75), QColor(0x61, 0xaf, 0xef), QColor(0x98, 0xc3, 0x79), QColor(0xe5, 0xc0, 0x7b),
		QColor(0xc6, 0x78, 0xdd), QColor(0x56, 0xb6, 0xc2) };
	return colors[index % 6];
}

void CollabSession::send(QTcpSocket *socket, const QJsonObject &message)
{
	if (socket && socket->state() == QAbstractSocket::ConnectedState) {
		socket->write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
	}
}

void CollabSession::broadcast(const QJsonObject &message, const QString &path, QTcpSocket *except)
{
	for (Connection *c : std::as_const(m_connections)) {
		if (c->admitted && c->socket != except && (path.isEmpty() || c->openDocs.contains(path))) {
			send(c->socket, message);
		}
	}
}

void CollabSession::readLines(QTcpSocket *socket, QByteArray &buffer, const std::function<void(const QJsonObject &)> &handle)
{
	buffer += socket->readAll();
	qsizetype nl;
	while ((nl = buffer.indexOf('\n')) >= 0) {
		const QByteArray line = buffer.left(nl);
		buffer.remove(0, nl + 1);
		const QJsonDocument doc = QJsonDocument::fromJson(line);
		if (doc.isObject()) {
			handle(doc.object());
		}
		if (!socket->isOpen()) {
			return;
		}
	}
	if (buffer.size() > kMaxLine) {
		socket->abort();
	}
}

CollabSession::Doc *CollabSession::docFor(const QString &path)
{
	auto it = m_docs.find(path);
	return it == m_docs.end() ? nullptr : &it.value();
}

CollabSession::Connection *CollabSession::connectionOf(const QString &peerId) const
{
	for (Connection *c : m_connections) {
		if (c->peerId == peerId) {
			return c;
		}
	}
	return nullptr;
}

// ---- host ----------------------------------------------------------------------------------------

bool CollabSession::host(const QString &root, quint16 port, const QString &name, QString *error, bool loopbackOnly)
{
	leave();
	m_server = new QTcpServer(this);
	if (!m_server->listen(loopbackOnly ? QHostAddress::LocalHost : QHostAddress::Any, port)) {
		*error = m_server->errorString();
		delete m_server;
		m_server = nullptr;
		return false;
	}
	m_root = QDir(root).absolutePath();
	m_name = name;
	m_myId = kHostId;
	m_code = makeCode();
	connect(m_server, &QTcpServer::newConnection, this, [this] {
		while (QTcpSocket *socket = m_server->nextPendingConnection()) {
			auto *c = new Connection;
			c->socket = socket;
			c->peerId = QUuid::createUuid().toString(QUuid::WithoutBraces);
			m_connections << c;
			connect(socket, &QTcpSocket::readyRead, this, [this, c] {
				readLines(c->socket, c->buffer, [this, c](const QJsonObject &m) { hostHandle(*c, m); });
			});
			connect(socket, &QTcpSocket::disconnected, this, [this, c] {
				m_connections.removeAll(c);
				const CollabPeer peer = m_peers.take(c->peerId);
				c->socket->deleteLater();
				delete c;
				if (!peer.id.isEmpty()) {
					broadcast(msg("left", { { QStringLiteral("id"), peer.id } }), QString());
					emit peerLeft(peer.name);
					emit peersChanged();
					emit cursorsChanged(peer.path);
				}
			});
		}
	});
	return true;
}

void CollabSession::share(const QString &relativePath, QTextDocument *doc)
{
	if(m_documentFilter && !m_documentFilter(relativePath))return;
	if (!m_server || !doc || m_docs.contains(relativePath)) {
		return;
	}
	Doc d;
	d.path = relativePath;
	d.binding = new DocBinding(doc, this);
	connect(d.binding, &DocBinding::localEdit, this, [this, relativePath](const TextOperation &op) { hostLocalEdit(relativePath, op); });
	connect(doc, &QObject::destroyed, this, [this, relativePath] {
		Doc *gone = docFor(relativePath);
		if (gone) {
			gone->binding->deleteLater();
			m_docs.remove(relativePath);
			broadcast(msg("closed", { { QStringLiteral("path"), relativePath } }), relativePath);
		}
	});
	m_docs.insert(relativePath, d);
	for (const QString &peerId : m_waiting.take(relativePath)) {
		if (Connection *c = connectionOf(peerId)) {
			sendDoc(*c, relativePath);
		}
	}
}

void CollabSession::setDocumentFilter(std::function<bool(const QString &)> filter)
{
	m_documentFilter=std::move(filter);
	if(!isHost()||!m_documentFilter)return;
	QList<QTextDocument*> remove;
	for(const auto &doc:m_docs)if(!m_documentFilter(doc.path)&&doc.binding&&doc.binding->document())remove<<doc.binding->document();
	for(auto *doc:remove)unshare(doc);
}

void CollabSession::unshare(QTextDocument *doc)
{
	for (auto it = m_docs.begin(); it != m_docs.end(); ++it) {
		if (it->binding && it->binding->document() == doc) {
			const QString path = it.key();
			it->binding->deleteLater();
			m_docs.erase(it);
			if (m_server) {
				broadcast(msg("closed", { { QStringLiteral("path"), path } }), path);
			}
			return;
		}
	}
}

void CollabSession::sendDoc(Connection &c, const QString &path)
{
	if(m_documentFilter && !m_documentFilter(path))return;
	Doc *d = docFor(path);
	if (!d) {
		return;
	}
	c.openDocs.insert(path);
	send(c.socket, msg("doc", { { QStringLiteral("path"), path }, { QStringLiteral("rev"), int(d->history.size()) }, { QStringLiteral("text"), d->binding->text() } }));
	// Everyone's cursors in it.
	for (const CollabPeer &p : std::as_const(m_peers)) {
		if (p.path == path && p.id != c.peerId) {
			send(c.socket, msg("cursor", { { QStringLiteral("from"), p.id }, { QStringLiteral("path"), path }, { QStringLiteral("pos"), p.position }, { QStringLiteral("anchor"), p.anchor } }));
		}
	}
}

void CollabSession::admit(const QString &peerId, bool yes)
{
	Connection *c = connectionOf(peerId);
	if (!c) {
		return;
	}
	if (!yes) {
		send(c->socket, msg("denied", { { QStringLiteral("reason"), QStringLiteral("declined") } }));
		c->socket->disconnectFromHost();
		return;
	}
	c->admitted = true;
	CollabPeer &peer = m_peers[peerId];
	peer.color = colorFor(m_nextColor++);
	QJsonArray peers;
	peers.append(QJsonObject { { QStringLiteral("id"), kHostId }, { QStringLiteral("name"), m_name }, { QStringLiteral("color"), QColor(0x9a, 0x9a, 0xa0).name() } });
	for (const CollabPeer &p : std::as_const(m_peers)) {
		peers.append(QJsonObject { { QStringLiteral("id"), p.id }, { QStringLiteral("name"), p.name }, { QStringLiteral("color"), p.color.name() } });
	}
	QJsonArray files;
	for (const QString &path : m_docs.keys()) {
		if(m_documentFilter && !m_documentFilter(path))continue;
		files.append(path);
	}
	send(c->socket, msg("welcome", { { QStringLiteral("id"), peerId }, { QStringLiteral("peers"), peers }, { QStringLiteral("files"), files }, { QStringLiteral("root"), QDir(m_root).dirName() } }));
	broadcast(msg("joined", { { QStringLiteral("id"), peerId }, { QStringLiteral("name"), peer.name }, { QStringLiteral("color"), peer.color.name() } }), QString(), c->socket);
	emit peersChanged();
}

void CollabSession::hostHandle(Connection &c, const QJsonObject &m)
{
	const QString t = type(m);
	if (!c.admitted) {
		if (t != QLatin1String("hello") || m_peers.contains(c.peerId)) {
			return;
		}
		if (m.value(QStringLiteral("v")).toInt() != kProtocol) {
			send(c.socket, msg("denied", { { QStringLiteral("reason"), QStringLiteral("version") } }));
			c.socket->disconnectFromHost();
			return;
		}
		if (str(m, "code").trimmed().toUpper() != m_code) {
			send(c.socket, msg("denied", { { QStringLiteral("reason"), QStringLiteral("code") } }));
			c.socket->disconnectFromHost();
			return;
		}
		CollabPeer peer;
		peer.id = c.peerId;
		peer.name = str(m, "name").left(60).trimmed();
		if (peer.name.isEmpty()) {
			peer.name = tr("Guest");
		}
		m_peers.insert(c.peerId, peer); // not admitted yet: the host decides
		emit joinRequested(c.peerId, peer.name, c.socket->peerAddress().toString());
		return;
	}
	if(t==QLatin1String("view-control")) {
		const qint64 now=QDateTime::currentMSecsSinceEpoch();if(now-c.controlWindow>1000){c.controlWindow=now;c.controlCount=0;}
		const auto action=m.value("action").toObject();
		if(action.value("action")==QLatin1String("request")){if(now-c.lastViewRequest<30000)return;c.lastViewRequest=now;}
		if(++c.controlCount<=120 && QJsonDocument(action).toJson(QJsonDocument::Compact).size()<=4096) emit viewControl(c.peerId,action);
		return;
	}
	if (t == QLatin1String("ai-debate")) {
		const auto payload = m.value("message").toObject();
		const auto now = QDateTime::currentMSecsSinceEpoch();
		if (now - c.debateWindow > 1000) { c.debateWindow = now; c.debateCount = 0; }
		if (++c.debateCount <= 30 && QJsonDocument(payload).toJson(QJsonDocument::Compact).size() <= 256*1024)
			QTimer::singleShot(0,this,[this,id=c.peerId,payload] {
				if (auto *connection=connectionOf(id);connection && connection->admitted) emit debateMessage(id,payload);
			}); // identity comes from the admitted socket; callbacks may leave the session
		return;
	}
	if(t==QLatin1String("unity-project")) {
		const auto payload=m.value("message").toObject();const auto now=QDateTime::currentMSecsSinceEpoch();
		if(now-c.unityWindow>1000){c.unityWindow=now;c.unityCount=0;}
		if(++c.unityCount<=256 && QJsonDocument(payload).toJson(QJsonDocument::Compact).size()<=4*1024*1024)
			QTimer::singleShot(0,this,[this,id=c.peerId,payload]{if(auto *peer=connectionOf(id);peer&&peer->admitted)emit unityMessage(id,payload);});
		return;
	}
	const QString path = str(m, "path");
	if(m_documentFilter && (t=="open"||t=="op"||t=="save") && !m_documentFilter(path))return;
	if (t == QLatin1String("open")) {
		if (!safeRelativePath(path)) {
			return;
		}
		if (m_docs.contains(path)) {
			sendDoc(c, path);
		} else if (!m_waiting.value(path).contains(c.peerId)) {
			m_waiting[path] << c.peerId;
			emit openOnHost(path); // the host's window opens it, then share() sends it
		}
	} else if (t == QLatin1String("close")) {
		c.openDocs.remove(path);
	} else if (t == QLatin1String("op")) {
		Doc *d = docFor(path);
		auto op = TextOperation::fromJson(m.value(QStringLiteral("op")).toArray());
		const int rev = m.value(QStringLiteral("rev")).toInt(-1);
		if (!d || !op || rev < 0 || rev > d->history.size() || !c.openDocs.contains(path)) {
			return;
		}
		for (int r = rev; r < d->history.size() && op; ++r) {
			auto t2 = TextOperation::transform(*op, d->history.at(r));
			op = t2 ? std::optional(t2->first) : std::nullopt;
		}
		if (!op || !d->binding->applyRemote(*op)) {
			// Out of step: send the guest a fresh copy.
			sendDoc(c, path);
			return;
		}
		d->history.append(*op);
		transformCursors(path, *op);
		send(c.socket, msg("ack", { { QStringLiteral("path"), path } }));
		broadcast(msg("op", { { QStringLiteral("path"), path }, { QStringLiteral("op"), op->toJson() }, { QStringLiteral("from"), c.peerId } }), path, c.socket);
		emit cursorsChanged(path);
	} else if (t == QLatin1String("cursor")) {
		CollabPeer &p = m_peers[c.peerId];
		const QString old = p.path;
		p.path = safeRelativePath(path) ? path : QString();
		p.position = m.value(QStringLiteral("pos")).toInt(-1);
		p.anchor = m.value(QStringLiteral("anchor")).toInt(p.position);
		QJsonObject relay = m;
		relay.insert(QStringLiteral("from"), c.peerId);
		broadcast(relay, QString(), c.socket);
		emit cursorsChanged(p.path);
		if (old != p.path) {
			emit cursorsChanged(old);
		}
	} else if (t == QLatin1String("files")) {
		QJsonArray files;
		for (const QString &f : workspaceFiles()) {
			files.append(f);
		}
		send(c.socket, msg("files", { { QStringLiteral("files"), files } }));
	} else if (t == QLatin1String("save")) {
		if (m_docs.contains(path)) {
			emit saveRequested(path);
		}
	}
}

void CollabSession::hostLocalEdit(const QString &path, const TextOperation &op)
{
	if(m_documentFilter && !m_documentFilter(path))return;
	Doc *d = docFor(path);
	if (!d) {
		return;
	}
	d->history.append(op);
	transformCursors(path, op);
	broadcast(msg("op", { { QStringLiteral("path"), path }, { QStringLiteral("op"), op.toJson() }, { QStringLiteral("from"), kHostId } }), path);
}

QStringList CollabSession::workspaceFiles() const
{
	QStringList out;
	static const QSet<QString> skip { QStringLiteral(".git"), QStringLiteral("node_modules"), QStringLiteral(".venv"), QStringLiteral("venv"),
		QStringLiteral("__pycache__"), QStringLiteral("build"), QStringLiteral("dist"), QStringLiteral("target"), QStringLiteral(".ryte") };
	const QDir base(m_root);
	QDirIterator it(m_root, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
	while (it.hasNext() && out.size() < 5000) {
		const QString rel = base.relativeFilePath(it.next());
		bool skipped = false;
		for (const QString &part : rel.split(QLatin1Char('/'))) {
			skipped = skipped || skip.contains(part);
		}
		if (!skipped && it.fileInfo().size() < 8 * 1024 * 1024 && (!m_documentFilter || m_documentFilter(rel))) {
			out << rel;
		}
	}
	out.sort(Qt::CaseInsensitive);
	return out;
}

// ---- guest ---------------------------------------------------------------------------------------

void CollabSession::join(const QString &address, quint16 port, const QString &code, const QString &name)
{
	leave();
	m_name = name;
	m_code = code.trimmed().toUpper();
	m_socket = new QTcpSocket(this);
	connect(m_socket, &QTcpSocket::connected, this, [this] {
		send(m_socket, msg("hello", { { QStringLiteral("v"), kProtocol }, { QStringLiteral("code"), m_code }, { QStringLiteral("name"), m_name } }));
	});
	connect(m_socket, &QTcpSocket::readyRead, this, [this] {
		readLines(m_socket, m_buffer, [this](const QJsonObject &m) { guestHandle(m); });
	});
	connect(m_socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError e) {
		if (e != QAbstractSocket::RemoteHostClosedError && m_myId.isEmpty()) {
			const QString error = m_socket->errorString();
			leave();
			emit failed(error);
		}
	});
	connect(m_socket, &QTcpSocket::disconnected, this, [this] {
		if (!m_myId.isEmpty()) {
			leave();
			emit ended(tr("The host ended the session."));
		}
	});
	m_socket->connectToHost(address, port);
}

void CollabSession::guestHandle(const QJsonObject &m)
{
	if(type(m)==QLatin1String("unity-project")) {
		const auto payload=m.value("message").toObject();
		if(!m_myId.isEmpty() && QJsonDocument(payload).toJson(QJsonDocument::Compact).size()<=4*1024*1024)
			QTimer::singleShot(0,this,[this,socket=QPointer<QTcpSocket>(m_socket),payload]{if(socket&&socket==m_socket&&!m_myId.isEmpty())emit unityMessage(kHostId,payload);});
		return;
	}
	if (type(m) == QLatin1String("ai-debate")) {
		const auto payload = m.value("message").toObject();
		if (!m_myId.isEmpty() && QJsonDocument(payload).toJson(QJsonDocument::Compact).size() <= 256*1024)
			QTimer::singleShot(0,this,[this,transport=QPointer<QTcpSocket>(m_socket),payload] {
				if (transport && transport==m_socket && !m_myId.isEmpty()) emit debateMessage(kHostId,payload);
			});
		return;
	}
	if (type(m) == QLatin1String("view-frame")) { if (!m_myId.isEmpty()) emit viewFrame(m.value("frame").toObject()); return; }
	const QString t = type(m);
	const QString path = str(m, "path");
	if (t == QLatin1String("denied")) {
		const QString reason = str(m, "reason");
		leave();
		emit failed(reason == QLatin1String("code") ? tr("The session code is wrong.")
				: reason == QLatin1String("version")  ? tr("The host runs a different version of RYTE.")
													  : tr("The host didn't let you in."));
	} else if (t == QLatin1String("welcome")) {
		m_myId = str(m, "id");
		m_root = str(m, "root");
		for (const QJsonValue &v : m.value(QStringLiteral("peers")).toArray()) {
			const QJsonObject o = v.toObject();
			CollabPeer p;
			p.id = o.value(QStringLiteral("id")).toString();
			p.name = o.value(QStringLiteral("name")).toString();
			p.color = QColor(o.value(QStringLiteral("color")).toString());
			if (p.id != m_myId) {
				m_peers.insert(p.id, p);
			}
		}
		QStringList files;
		for (const QJsonValue &v : m.value(QStringLiteral("files")).toArray()) {
			if (safeRelativePath(v.toString())) {
				files << v.toString();
			}
		}
		emit peersChanged();
		emit joined(files);
	} else if (t == QLatin1String("joined")) {
		CollabPeer p;
		p.id = str(m, "id");
		p.name = str(m, "name");
		p.color = QColor(str(m, "color"));
		m_peers.insert(p.id, p);
		emit peersChanged();
	} else if (t == QLatin1String("left")) {
		const CollabPeer p = m_peers.take(str(m, "id"));
		emit peerLeft(p.name);
		emit peersChanged();
		emit cursorsChanged(p.path);
	} else if (t == QLatin1String("doc") && safeRelativePath(path)) {
		Doc d;
		d.path = path;
		d.client = OtClient(m.value(QStringLiteral("rev")).toInt());
		d.text = str(m, "text");
		if (Doc *old = docFor(path); old && old->binding) {
			old->binding->deleteLater(); // a fresh copy after getting out of step
		}
		m_docs.insert(path, d);
		emit fileArrived(path, d.text);
	} else if (t == QLatin1String("op")) {
		Doc *d = docFor(path);
		const auto op = TextOperation::fromJson(m.value(QStringLiteral("op")).toArray());
		if (!d || !op) {
			return;
		}
		const auto apply = d->client.remote(*op);
		const bool ok = apply && (d->binding ? d->binding->applyRemote(*apply) : [&] {
			const auto next = apply->apply(d->text);
			if (next) {
				d->text = *next;
			}
			return next.has_value();
		}());
		if (!ok) {
			send(m_socket, msg("open", { { QStringLiteral("path"), path } })); // ask for a fresh copy
			return;
		}
		transformCursors(path, *apply);
		emit cursorsChanged(path);
	} else if (t == QLatin1String("ack")) {
		if (Doc *d = docFor(path)) {
			if (const auto next = d->client.ack()) {
				send(m_socket, msg("op", { { QStringLiteral("path"), path }, { QStringLiteral("rev"), d->client.revision() }, { QStringLiteral("op"), next->toJson() } }));
			}
		}
	} else if (t == QLatin1String("cursor")) {
		const QString from = str(m, "from");
		if (!m_peers.contains(from)) {
			return;
		}
		CollabPeer &p = m_peers[from];
		const QString old = p.path;
		p.path = path;
		int pos = m.value(QStringLiteral("pos")).toInt(-1);
		int anchor = m.value(QStringLiteral("anchor")).toInt(pos);
		if (Doc *d = docFor(path)) {
			pos = d->client.transformIndex(pos); // past my edits the host hasn't seen yet
			anchor = d->client.transformIndex(anchor);
		}
		p.position = pos;
		p.anchor = anchor;
		emit cursorsChanged(path);
		if (old != path) {
			emit cursorsChanged(old);
		}
	} else if (t == QLatin1String("files")) {
		QStringList files;
		for (const QJsonValue &v : m.value(QStringLiteral("files")).toArray()) {
			if (safeRelativePath(v.toString())) {
				files << v.toString();
			}
		}
		emit fileList(files);
	} else if (t == QLatin1String("closed")) {
		if (Doc *d = docFor(path)) {
			if (d->binding) {
				d->binding->deleteLater();
			}
			m_docs.remove(path);
		}
	}
}

void CollabSession::requestFile(const QString &relativePath)
{
	if (m_socket && safeRelativePath(relativePath)) {
		send(m_socket, msg("open", { { QStringLiteral("path"), relativePath } }));
	}
}

void CollabSession::requestFileList()
{
	send(m_socket, msg("files"));
}

void CollabSession::requestSave(const QString &relativePath)
{
	send(m_socket, msg("save", { { QStringLiteral("path"), relativePath } }));
}

void CollabSession::attach(const QString &relativePath, QTextDocument *doc)
{
	Doc *d = docFor(relativePath);
	if (!d || !doc || m_server) {
		return;
	}
	if (DocBinding::documentText(doc) != d->text) {
		// The editor read the file a little differently (a final newline): use the host's text exactly.
		QTextCursor c(doc);
		c.select(QTextCursor::Document);
		c.insertText(d->text);
	}
	d->binding = new DocBinding(doc, this);
	connect(d->binding, &DocBinding::localEdit, this, [this, relativePath](const TextOperation &op) {
		Doc *doc = docFor(relativePath);
		if (!doc) {
			return;
		}
		transformCursors(relativePath, op);
		if (const auto send = doc->client.local(op)) {
			this->send(m_socket, msg("op", { { QStringLiteral("path"), relativePath }, { QStringLiteral("rev"), doc->client.revision() }, { QStringLiteral("op"), send->toJson() } }));
		}
		emit cursorsChanged(relativePath);
	});
	connect(doc, &QObject::destroyed, this, [this, relativePath] {
		if (Doc *gone = docFor(relativePath)) {
			gone->binding->deleteLater();
			m_docs.remove(relativePath);
			send(m_socket, msg("close", { { QStringLiteral("path"), relativePath } }));
		}
	});
}

// ---- both ----------------------------------------------------------------------------------------

void CollabSession::transformCursors(const QString &path, const TextOperation &op)
{
	for (CollabPeer &p : m_peers) {
		if (p.path == path && p.position >= 0) {
			p.position = op.transformIndex(p.position);
			p.anchor = op.transformIndex(p.anchor);
		}
	}
}

void CollabSession::setCursor(const QString &relativePath, int position, int anchor)
{
	if (!isActive()) {
		return;
	}
	m_pendingCursor = msg("cursor", { { QStringLiteral("path"), relativePath }, { QStringLiteral("pos"), position }, { QStringLiteral("anchor"), anchor } });
	if (!m_cursorTimerOn) {
		m_cursorTimerOn = true;
		QTimer::singleShot(100, this, &CollabSession::flushCursor);
	}
}

void CollabSession::flushCursor()
{
	m_cursorTimerOn = false;
	if (m_pendingCursor.isEmpty()) {
		return;
	}
	if (m_server) {
		m_pendingCursor.insert(QStringLiteral("from"), kHostId);
		broadcast(m_pendingCursor, QString());
	} else {
		send(m_socket, m_pendingCursor);
	}
	m_pendingCursor = {};
}

void CollabSession::leave()
{
	const bool wasActive = isActive();
	for (Doc &d : m_docs) {
		if (d.binding) {
			if (d.binding->document()) QObject::disconnect(d.binding->document(), nullptr, this, nullptr);
			d.binding->disconnect(this);
			d.binding->deleteLater();
		}
	}
	m_docs.clear();
	m_peers.clear();
	m_waiting.clear();
	for (Connection *c : std::as_const(m_connections)) {
		c->socket->disconnect(this);
		c->socket->abort();
		c->socket->deleteLater();
		delete c;
	}
	m_connections.clear();
	if (m_server) {
		m_server->close();
		m_server->deleteLater();
		m_server = nullptr;
	}
	if (m_socket) {
		m_socket->disconnect(this);
		m_socket->abort();
		m_socket->deleteLater();
		m_socket = nullptr;
	}
	m_buffer.clear();
	m_myId.clear();
	m_code.clear();
	m_documentFilter = {};
	m_pendingCursor = {};
	if (wasActive) emit sessionClosed();
}

QList<CollabPeer> CollabSession::admittedPeers() const
{
	if (!isHost()) return peers();
	QList<CollabPeer> result;
	for (const auto *connection : m_connections) if (connection->admitted && m_peers.contains(connection->peerId)) result.append(m_peers.value(connection->peerId));
	return result;
}

bool CollabSession::sendDebateMessage(const QJsonObject &message, const QString &recipient)
{
	if (!isActive() || m_myId.isEmpty() || QJsonDocument(message).toJson(QJsonDocument::Compact).size() > 256*1024) return false;
	const auto envelope = msg("ai-debate",{{QStringLiteral("message"),message}});
	if (!isHost()) {
		if ((!recipient.isEmpty() && recipient != kHostId) || !m_socket || m_socket->bytesToWrite() > 1024*1024) return false;
		send(m_socket,envelope); return true;
	}
	bool ok = true, delivered = recipient.isEmpty();
	for (auto *connection : m_connections) if (connection->admitted && (recipient.isEmpty() || recipient == connection->peerId)) {
		delivered = true;
		if (connection->socket->bytesToWrite() > 1024*1024) { ok = false; continue; }
		send(connection->socket,envelope);
	}
	return ok && delivered;
}

bool CollabSession::sendUnityMessage(const QJsonObject &message, const QString &recipient)
{
	if (!isActive() || m_myId.isEmpty() || QJsonDocument(message).toJson(QJsonDocument::Compact).size() > 4*1024*1024) return false;
	const auto envelope = msg("unity-project",{{QStringLiteral("message"),message}});
	if (!isHost()) {
		if ((!recipient.isEmpty() && recipient != kHostId) || !m_socket || m_socket->bytesToWrite() > 1024*1024) return false;
		send(m_socket,envelope); return true;
	}
	bool ok = true, delivered = recipient.isEmpty();
	for (auto *connection : m_connections) if (connection->admitted && (recipient.isEmpty() || recipient == connection->peerId)) {
		delivered = true;
		if (connection->socket->bytesToWrite() > 1024*1024) { ok = false; continue; }
		send(connection->socket,envelope);
	}
	return ok && delivered;
}

void CollabSession::publishView(const QJsonObject &frame)
{
	if(!m_server || QJsonDocument(frame).toJson(QJsonDocument::Compact).size()>1024*1024)return;
	for(auto *connection:std::as_const(m_connections))if(connection->admitted && connection->socket->bytesToWrite()<512*1024)send(connection->socket,msg("view-frame",{{QStringLiteral("frame"),frame}}));
}
void CollabSession::requestViewControl(const QJsonObject &action)
{
	if(m_socket && !m_myId.isEmpty() && QJsonDocument(action).toJson(QJsonDocument::Compact).size()<=4096)send(m_socket,msg("view-control",{{QStringLiteral("action"),action}}));
}
