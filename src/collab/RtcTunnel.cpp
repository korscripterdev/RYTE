#include "collab/RtcTunnel.h"

#ifdef RYTE_HAS_WEBENGINE
#include <QWebEnginePage>
#include <QWebEngineProfile>
#endif
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QPointer>
#include <functional>

namespace {
QString json(const QJsonObject &o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }
QJsonObject tokenObject(const QString &token)
{
	if (!token.startsWith(QLatin1String("RYTE-RTC1:")) || token.size() > 256 * 1024) return {};
	return QJsonDocument::fromJson(QByteArray::fromBase64(token.mid(10).toLatin1(), QByteArray::Base64UrlEncoding)).object();
}
#ifdef RYTE_HAS_WEBENGINE
class RtcPage final : public QWebEnginePage
{
public:
	RtcPage(QWebEngineProfile *profile, QObject *parent, std::function<void(QString)> callback)
		: QWebEnginePage(profile, parent), receive(std::move(callback)) {}
	std::function<void(QString)> receive;
	void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel, const QString &message, int, const QString &) override
	{
		if (message.startsWith(QLatin1String("RYTE-RTC:"))) receive(message.mid(9));
	}
	bool acceptNavigationRequest(const QUrl &url, NavigationType, bool) override { return url == QUrl("about:blank") || url.scheme() == QLatin1String("data"); }
};
const char page[] = R"HTML(<!doctype html><meta charset="utf-8"><script>
'use strict';
let pc, channel;
const emit = o => console.log('RYTE-RTC:' + JSON.stringify(o));
function wire(c) {
 channel = c;
 c.onopen = () => emit({kind:'open'});
 c.onclose = () => emit({kind:'closed'});
 c.onerror = () => emit({kind:'error',message:'Data channel error'});
 c.onmessage = e => { if (typeof e.data !== 'string' || e.data.length > 32768) { pc.close(); emit({kind:'error',message:'Invalid data frame'}); } else emit({kind:'data',data:e.data}); };
}
async function start(config) {
 try {
  pc = new RTCPeerConnection({iceServers:config.ice, iceCandidatePoolSize:0});
  pc.onconnectionstatechange = () => { if (pc.connectionState === 'failed') emit({kind:'error',message:'ICE connection failed; configure STUN or TURN and create a new invitation'}); };
  pc.ondatachannel = e => wire(e.channel);
  pc.onicegatheringstatechange = () => { if (pc.iceGatheringState === 'complete') emit({kind:'description',sdp:pc.localDescription.toJSON()}); };
  if (config.remote) { await pc.setRemoteDescription(config.remote); await pc.setLocalDescription(await pc.createAnswer()); }
  else { wire(pc.createDataChannel('ryte-collab', {ordered:true})); await pc.setLocalDescription(await pc.createOffer()); }
 } catch(e) { emit({kind:'error',message:e.message}); }
}
async function accept(sdp) { try { await pc.setRemoteDescription(sdp); } catch(e) { emit({kind:'error',message:e.message}); } }
function send(data) {
 if (!channel || channel.readyState !== 'open') return -1;
 if (channel.bufferedAmount > 262144) return 0;
 channel.send(data); return 1;
}
</script>)HTML";
#endif
}

RtcTunnel::RtcTunnel(QObject *parent) : QObject(parent) {}
RtcTunnel::~RtcTunnel()
{
	close();
#ifdef RYTE_HAS_WEBENGINE
	delete m_page; // the profile must outlive its page, even without another event-loop turn
#endif
}
void RtcTunnel::fail(const QString &message) { if (!m_closed) { close(); emit failed(message); } }
void RtcTunnel::close()
{
	if (m_closed) return;
	m_closed = true;
	if (m_socket) { m_socket->disconnect(this); m_socket->abort(); }
	if (m_server) m_server->close();
#ifdef RYTE_HAS_WEBENGINE
	if (m_page) {
		QPointer<QWebEnginePage> page = m_page;
		page->runJavaScript(QStringLiteral("if (typeof pc !== 'undefined' && pc) pc.close()"), [page](const QVariant &) { if (page) page->deleteLater(); });
	}
#endif
	emit closed();
}
void RtcTunnel::launch(const QString &script)
{
#ifdef RYTE_HAS_WEBENGINE
	auto *profile = new QWebEngineProfile(this); // off-the-record; no cookies, credentials or external pages
	m_page = new RtcPage(profile, this, [this](const QString &s) { handleEvent(s); });
	connect(m_page, &QObject::destroyed, this, [this] { m_page = nullptr; });
	connect(m_page, &QWebEnginePage::loadFinished, this, [this, script](bool ok) {
		if (m_closed || !m_page) return;
		if (!ok) { fail(tr("Could not initialize WebRTC.")); return; }
		m_page->runJavaScript(script);
	});
	m_page->setHtml(QString::fromLatin1(page));
	QTimer::singleShot(300000, this, [this] { if (!m_closed && !m_socket) fail(tr("WebRTC timed out. Create a new invitation and check the ICE servers.")); });
#else
	Q_UNUSED(script)
	QTimer::singleShot(0, this, [this] { fail(tr("This build needs Qt WebEngine for WebRTC.")); });
#endif
}
void RtcTunnel::offer(quint16 port, const QString &code, const QJsonArray &ice)
{
	if (m_started || m_closed) return;
	m_started = true; m_hostPort = port; m_code = code;
	launch(QStringLiteral("start(%1)").arg(json({{"ice",ice}})));
}
void RtcTunnel::answer(const QString &token, const QJsonArray &ice)
{
	if (m_started || m_closed) return;
	const auto o = tokenObject(token);
	const auto sdp = o.value("sdp").toObject();
	if (sdp.value("type") != QLatin1String("offer") || sdp.value("sdp").toString().isEmpty() || o.value("code").toString().isEmpty()) {
		fail(tr("Invalid WebRTC invitation.")); return;
	}
	m_started = true; m_code = o.value("code").toString();
	launch(QStringLiteral("start(%1)").arg(json({{"ice",ice},{"remote",sdp}})));
}
void RtcTunnel::acceptAnswer(const QString &token)
{
	const auto o = tokenObject(token);
	const auto sdp = o.value("sdp").toObject();
	if (!m_hostPort || m_closed || !m_page || m_answerAccepted || o.value("code").toString() != m_code || sdp.value("type") != QLatin1String("answer") || sdp.value("sdp").toString().isEmpty()) {
		fail(tr("Invalid WebRTC answer.")); return;
	}
	m_answerAccepted = true;
#ifdef RYTE_HAS_WEBENGINE
	m_page->runJavaScript(QStringLiteral("accept(%1)").arg(json(sdp)));
#endif
}
void RtcTunnel::handleEvent(const QString &message)
{
	if (m_closed) return;
	const auto o = QJsonDocument::fromJson(message.toUtf8()).object();
	const QString kind = o.value("kind").toString();
	if (kind == QLatin1String("description")) {
		const auto encoded = QJsonDocument(QJsonObject{{"sdp",o.value("sdp")},{"code",m_code}}).toJson(QJsonDocument::Compact).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
		emit description(QStringLiteral("RYTE-RTC1:") + QString::fromLatin1(encoded));
	} else if (kind == QLatin1String("open")) {
		if (m_socket || m_server) return;
		if (m_hostPort) {
			auto *socket = new QTcpSocket(this);
			attach(socket);
			connect(socket, &QTcpSocket::connected, this, [this] { emit ready(0); });
			socket->connectToHost(QHostAddress::LocalHost, m_hostPort);
		} else {
			m_server = new QTcpServer(this);
			connect(m_server, &QTcpServer::newConnection, this, [this] {
				if (m_socket) { m_server->nextPendingConnection()->deleteLater(); return; }
				attach(m_server->nextPendingConnection()); m_server->close();
			});
			if (!m_server->listen(QHostAddress::LocalHost, 0)) { fail(m_server->errorString()); return; }
			emit ready(m_server->serverPort());
		}
	} else if (kind == QLatin1String("data")) {
		const QByteArray data = QByteArray::fromBase64(o.value("data").toString().toLatin1());
		if (!m_socket || data.size() > 16384 || m_socket->bytesToWrite() > 4 * 1024 * 1024 || m_socket->write(data) < 0) fail(tr("WebRTC receive buffer overflow or local connection closed."));
	} else if (kind == QLatin1String("error")) fail(tr("WebRTC: %1").arg(o.value("message").toString()));
	else if (kind == QLatin1String("closed")) close();
}
void RtcTunnel::attach(QTcpSocket *socket)
{
	m_socket = socket;
	socket->setReadBufferSize(256 * 1024);
	connect(socket, &QTcpSocket::readyRead, this, &RtcTunnel::pump);
	connect(socket, &QTcpSocket::errorOccurred, this, [this] { fail(m_socket->errorString()); });
	connect(socket, &QTcpSocket::disconnected, this, &RtcTunnel::close);
}
void RtcTunnel::pump()
{
#ifdef RYTE_HAS_WEBENGINE
	if (m_closed || m_busy || !m_socket || !m_socket->bytesAvailable()) return;
	const QByteArray data = m_socket->peek(12288);
	m_busy = true;
	m_page->runJavaScript(QStringLiteral("send('%1')").arg(QString::fromLatin1(data.toBase64())), [this, size=data.size()](const QVariant &result) {
		m_busy = false;
		if (m_closed) return;
		if (!result.isValid() || result.toInt() < 0) { fail(tr("WebRTC data channel closed.")); return; }
		if (result.toInt() == 1) m_socket->read(size);
		QTimer::singleShot(result.toInt() == 0 ? 10 : 0, this, &RtcTunnel::pump);
	});
#endif
}
