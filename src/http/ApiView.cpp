#include "http/ApiView.h"

#ifdef RYTE_HAS_WEBSOCKETS
#include <QWebSocket>
#endif

#include "core/Env.h"
#include "theme/ThemeManager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTreeWidget>
#include <QTime>
#include <QVBoxLayout>

namespace {

constexpr int OperationRole = Qt::UserRole;

QByteArray pretty(const QByteArray &body)
{
	QJsonParseError err;
	const QJsonDocument doc = QJsonDocument::fromJson(body, &err);
	return err.error == QJsonParseError::NoError && !doc.isNull() ? doc.toJson(QJsonDocument::Indented) : body;
}

QPlainTextEdit *codeBox(QWidget *parent)
{
	auto *box = new QPlainTextEdit(parent);
	box->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
	box->setLineWrapMode(QPlainTextEdit::NoWrap);
	return box;
}

} // namespace

ApiView::ApiView(const QString &root, const QString &specFile, QWidget *parent)
	: EditorTab(parent)
	, m_root(root)
	, m_network(new QNetworkAccessManager(this))
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 4);

	auto *bar = new QHBoxLayout;
	m_kind = new QComboBox(this);
	m_kind->addItem(tr("OpenAPI / Swagger file"));
	m_kind->addItem(tr("GraphQL endpoint"));
	m_kind->addItem(tr("gRPC server (grpcurl)"));
#ifdef RYTE_HAS_WEBSOCKETS
	m_kind->addItem(tr("WebSocket"));
#endif
	m_source = new QLineEdit(specFile, this);
	m_browse = new QPushButton(RYTE_THEME.icon(QStringLiteral("folder-open")), tr("Browse…"), this);
	m_plaintext = new QCheckBox(tr("Plaintext (no TLS)"), this);
	m_plaintext->setChecked(true);
	auto *loadButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("refresh")), tr("Load"), this);
	m_loadButton = loadButton;
	bar->addWidget(m_kind);
	bar->addWidget(m_source, 1);
	bar->addWidget(m_browse);
	bar->addWidget(m_plaintext);
	bar->addWidget(loadButton);
	layout->addLayout(bar);

	auto *split = new QSplitter(Qt::Horizontal, this);
	m_operations = new QTreeWidget(split);
	m_operations->setHeaderHidden(true);
	m_operations->setUniformRowHeights(true);

	auto *right = new QWidget(split);
	auto *r = new QVBoxLayout(right);
	r->setContentsMargins(6, 0, 0, 0);
	auto *requestRow = new QHBoxLayout;
	m_method = new QComboBox(right);
	m_method->setEditable(true);
	m_method->addItems({ QStringLiteral("GET"), QStringLiteral("POST"), QStringLiteral("PUT"), QStringLiteral("PATCH"), QStringLiteral("DELETE"), QStringLiteral("HEAD"), QStringLiteral("OPTIONS") });
	m_url = new QLineEdit(right);
	m_url->setPlaceholderText(QStringLiteral("https://api.example.com/items"));
	auto *sendButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("play")), tr("Send"), right);
	sendButton->setDefault(true);
	requestRow->addWidget(m_method);
	requestRow->addWidget(m_url, 1);
	requestRow->addWidget(sendButton);
	r->addLayout(requestRow);
	r->addWidget(new QLabel(tr("Headers (one \"Name: value\" a line)"), right));
	m_headers = codeBox(right);
	m_headers->setMaximumHeight(80);
	r->addWidget(m_headers);
	r->addWidget(new QLabel(tr("Body"), right));
	m_body = codeBox(right);
	r->addWidget(m_body, 2);
	m_status = new QLabel(right);
	m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
	r->addWidget(m_status);
	m_answer = codeBox(right);
	m_answer->setReadOnly(true);
	r->addWidget(m_answer, 3);
	split->setStretchFactor(1, 1);
	split->setSizes({ 280, 700 });
	layout->addWidget(split, 1);

	auto *mockRow = new QHBoxLayout;
	mockRow->addWidget(new QLabel(tr("Mock server port"), this));
	m_port = new QSpinBox(this);
	m_port->setRange(1024, 65535);
	m_port->setValue(4010);
	m_mockButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("play")), tr("Start Mock Server"), this);
	m_mockButton->setToolTip(tr("Answer every operation of the loaded OpenAPI file with its example response, on this computer only"));
	m_mockStatus = new QLabel(this);
	m_mockStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
	mockRow->addWidget(m_port);
	mockRow->addWidget(m_mockButton);
	auto *schemaMock = new QPushButton(tr("Mock JSON Schema"), this);
	mockRow->addWidget(schemaMock);
	connect(schemaMock, &QPushButton::clicked, this, [this] {
		QJsonParseError error;
		const auto document = QJsonDocument::fromJson(m_body->toPlainText().toUtf8(), &error);
		if (!document.isObject() || error.error != QJsonParseError::NoError) { m_mockStatus->setText(tr("Paste a JSON Schema object into Body first.")); return; }
		if (m_mock) toggleMock();
		m_kind->setCurrentIndex(OpenApi);
		const auto value = ApiSpec::example(document.object(), document.object());
		QByteArray response = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
		response = response.mid(1, response.size() - 2);
		ApiSpec::Operation operation;
		operation.method = m_method->currentText();
		operation.path = QUrl(m_url->text()).path();
		if (operation.path.isEmpty()) operation.path = QStringLiteral("/");
		operation.summary = tr("Mock JSON Schema");
		operation.response = response;
		m_spec = {}; m_spec.title = operation.summary; m_spec.operations = {operation};
		showOperations(); toggleMock();
	});
	mockRow->addWidget(m_mockStatus, 1);
	layout->addLayout(mockRow);

	connect(m_kind, &QComboBox::currentIndexChanged, this, &ApiView::kindChanged);
	connect(m_browse, &QPushButton::clicked, this, [this] {
		const QString filter = kind() == Grpc ? tr("Protocol Buffers (*.proto)") : tr("OpenAPI (*.yaml *.yml *.json)");
		const QString path = QFileDialog::getOpenFileName(this, tr("Browse…"), m_root, filter);
		if (path.isEmpty()) {
			return;
		}
		if (kind() == Grpc) {
			m_source->setProperty("proto", path);
			m_status->setText(tr("Using %1 instead of server reflection").arg(QFileInfo(path).fileName()));
		} else {
			m_source->setText(path);
			load();
		}
	});
	connect(loadButton, &QPushButton::clicked, this, &ApiView::load);
	connect(m_source, &QLineEdit::returnPressed, this, &ApiView::load);
	connect(m_operations, &QTreeWidget::itemSelectionChanged, this, &ApiView::pick);
	connect(sendButton, &QPushButton::clicked, this, &ApiView::send);
	connect(m_url, &QLineEdit::returnPressed, this, &ApiView::send);
	connect(m_mockButton, &QPushButton::clicked, this, &ApiView::toggleMock);
	kindChanged();
	if (!specFile.isEmpty()) {
		load();
	}
}

ApiView::~ApiView()
{
	if (m_reply) {
		m_reply->abort();
	}
}

ApiView::Kind ApiView::kind() const
{
	return Kind(m_kind->currentIndex());
}

void ApiView::kindChanged()
{
	const Kind k = kind();
#ifdef RYTE_HAS_WEBSOCKETS
	if (k != WebSocket && m_socket) { // left the WebSocket kind: hang up
		m_socket->abort();
		m_socket->deleteLater();
		m_socket = nullptr;
	}
#endif
	m_source->setPlaceholderText(k == OpenApi ? tr("openapi.yaml") : k == GraphQl ? QStringLiteral("https://example.com/graphql")
		: k == WebSocket ? QStringLiteral("wss://example.com/socket") : QStringLiteral("localhost:50051"));
	m_browse->setVisible(k != GraphQl && k != WebSocket);
	m_loadButton->setText(k == WebSocket ? (m_socket ? tr("Disconnect") : tr("Connect")) : tr("Load"));
	m_url->setVisible(k != WebSocket);
	m_method->setVisible(k != WebSocket);
	m_operations->setVisible(k != WebSocket);
	m_browse->setToolTip(k == Grpc ? tr("A .proto file, for servers without reflection") : QString());
	m_plaintext->setVisible(k == Grpc);
	m_method->setEnabled(k == OpenApi);
	m_port->setEnabled(k == OpenApi);
	m_mockButton->setEnabled(k == OpenApi || m_mock);
	m_operations->clear();
	m_spec = ApiSpec::Spec();
}

void ApiView::load()
{
#ifdef RYTE_HAS_WEBSOCKETS
	// A ws:// or wss:// address is a WebSocket, whatever kind was picked.
	const QString source = m_source->text().trimmed();
	if (kind() != WebSocket && (source.startsWith(QLatin1String("ws://")) || source.startsWith(QLatin1String("wss://")))) {
		m_kind->setCurrentIndex(WebSocket);
	}
#endif
	switch (kind()) {
	case OpenApi: loadOpenApi(); break;
	case GraphQl: loadGraphQl(); break;
	case Grpc: loadGrpc(); break;
	case WebSocket: connectSocket(); break;
	}
}

void ApiView::loadOpenApi()
{
	QString path = m_source->text().trimmed();
	if (QFileInfo(path).isRelative() && !m_root.isEmpty()) {
		path = m_root + QLatin1Char('/') + path;
	}
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		m_status->setText(tr("Could not open %1").arg(path));
		return;
	}
	m_spec = ApiSpec::parseOpenApi(QString::fromUtf8(f.readAll()));
	if (!m_spec.error.isEmpty() && m_spec.operations.isEmpty()) {
		m_status->setText(tr("Could not read the file: %1").arg(m_spec.error));
		return;
	}
	m_status->setText(tr("%1: %n operation(s)", nullptr, int(m_spec.operations.size())).arg(m_spec.title.isEmpty() ? QFileInfo(path).fileName() : m_spec.title));
	showOperations();
}

void ApiView::loadGraphQl()
{
	const QUrl url(m_source->text().trimmed());
	if (!url.isValid() || url.scheme().isEmpty()) {
		m_status->setText(tr("Enter the GraphQL endpoint's URL"));
		return;
	}
	QNetworkRequest request(url);
	request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
	const QByteArray body = QJsonDocument(QJsonObject { { QStringLiteral("query"), ApiSpec::introspectionQuery() } }).toJson(QJsonDocument::Compact);
	m_status->setText(tr("Asking the server for its schema…"));
	QNetworkReply *reply = m_network->post(request, body);
	connect(reply, &QNetworkReply::finished, this, [this, reply, url] {
		reply->deleteLater();
		const QJsonObject answer = QJsonDocument::fromJson(reply->readAll()).object();
		m_spec = ApiSpec::parseGraphQl(answer.value(QLatin1String("data")).toObject());
		if (!m_spec.error.isEmpty()) {
			const QJsonArray errors = answer.value(QLatin1String("errors")).toArray();
			const QString why = reply->error() != QNetworkReply::NoError ? reply->errorString()
				: errors.isEmpty() ? QString() : errors.first().toObject().value(QLatin1String("message")).toString();
			m_status->setText(tr("No schema: %1").arg(why.isEmpty() ? m_spec.error : why));
			return;
		}
		m_spec.server = url.toString();
		m_status->setText(tr("%n operation(s)", nullptr, int(m_spec.operations.size())));
		showOperations();
	});
}

QStringList ApiView::grpcBase() const
{
	QStringList args;
	if (m_plaintext->isChecked()) {
		args << QStringLiteral("-plaintext");
	}
	const QString proto = m_source->property("proto").toString();
	if (!proto.isEmpty()) {
		args << QStringLiteral("-import-path") << QFileInfo(proto).absolutePath() << QStringLiteral("-proto") << QFileInfo(proto).fileName();
	}
	return args;
}

void ApiView::loadGrpc()
{
	const QString tool = Env::findTool(QStringLiteral("grpcurl"));
	if (tool.isEmpty()) {
		m_status->setText(tr("grpcurl is not installed. Install it (brew install grpcurl, or from github.com/fullstorydev/grpcurl) to call gRPC servers."));
		return;
	}
	const QString address = m_source->text().trimmed();
	if (address.isEmpty()) {
		m_status->setText(tr("Enter the server's address, e.g. localhost:50051"));
		return;
	}
	m_status->setText(tr("Listing services…"));
	auto *list = new QProcess(this);
	connect(list, &QProcess::finished, this, [this, list, tool, address](int code) {
		list->deleteLater();
		if (code != 0) {
			m_status->setText(tr("grpcurl failed: %1").arg(QString::fromUtf8(list->readAllStandardError()).trimmed()));
			return;
		}
		m_spec = ApiSpec::Spec();
		m_spec.server = address;
		const QStringList services = QString::fromUtf8(list->readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
		for (const QString &service : services) {
			if (service.startsWith(QLatin1String("grpc.reflection."))) {
				continue;
			}
			// shortcut: lists each service's methods synchronously (10 s cap each); fine for a few services.
			QProcess methods;
			methods.start(tool, grpcBase() << address << QStringLiteral("list") << service.trimmed());
			methods.waitForFinished(10000);
			for (const QString &m : QString::fromUtf8(methods.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
				ApiSpec::Operation op;
				op.method = QStringLiteral("RPC");
				op.tag = service.trimmed();
				op.path = m.trimmed().section(QLatin1Char('.'), -1);
				op.body = "{}";
				m_spec.operations << op;
			}
		}
		m_status->setText(tr("%n method(s)", nullptr, int(m_spec.operations.size())));
		showOperations();
	});
	list->start(tool, grpcBase() << address << QStringLiteral("list"));
}

void ApiView::showOperations()
{
	m_operations->clear();
	QHash<QString, QTreeWidgetItem *> groups;
	for (int i = 0; i < m_spec.operations.size(); ++i) {
		const ApiSpec::Operation &op = m_spec.operations.at(i);
		const QString group = op.tag.isEmpty() ? (kind() == GraphQl ? op.method : tr("Operations")) : op.tag;
		QTreeWidgetItem *parent = groups.value(group);
		if (!parent) {
			parent = new QTreeWidgetItem(m_operations, { group });
			parent->setFlags(Qt::ItemIsEnabled);
			parent->setExpanded(true);
			groups.insert(group, parent);
		}
		const QString label = kind() == OpenApi ? op.method + QLatin1Char(' ') + op.path : op.path;
		auto *item = new QTreeWidgetItem(parent, { label });
		item->setToolTip(0, op.summary);
		item->setData(0, OperationRole, i);
	}
	m_operations->expandAll();
}

void ApiView::pick()
{
	const QList<QTreeWidgetItem *> items = m_operations->selectedItems();
	if (items.isEmpty() || !items.first()->data(0, OperationRole).isValid()) {
		return;
	}
	const ApiSpec::Operation &op = m_spec.operations.at(items.first()->data(0, OperationRole).toInt());
	switch (kind()) {
	case OpenApi:
		m_method->setCurrentText(op.method);
		m_url->setText(ApiSpec::url(m_spec.server, op));
		m_headers->setPlainText(op.body.isEmpty() ? QString() : QStringLiteral("Content-Type: application/json"));
		break;
	case GraphQl:
		m_method->setCurrentText(QStringLiteral("POST"));
		m_url->setText(m_spec.server);
		m_headers->setPlainText(QStringLiteral("Content-Type: application/json"));
		break;
	case Grpc:
		m_url->setText(op.tag + QLatin1Char('/') + op.path);
		break;
	}
	m_body->setPlainText(QString::fromUtf8(op.body));
	m_status->setText(op.summary);
}

void ApiView::send()
{
	if (kind() == Grpc) {
		sendGrpc();
		return;
	}
#ifdef RYTE_HAS_WEBSOCKETS
	if (kind() == WebSocket) {
		if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState) {
			m_status->setText(tr("Connect first."));
			return;
		}
		const QString message = m_body->toPlainText();
		m_socket->sendTextMessage(message);
		socketLog(QStringLiteral("→ ") + message);
		return;
	}
#endif
	const QUrl url(m_url->text().trimmed());
	if (!url.isValid() || url.scheme().isEmpty()) {
		m_status->setText(tr("Enter a full URL, with http:// or https://"));
		return;
	}
	if (m_reply) {
		m_reply->abort();
	}
	QNetworkRequest request(url);
	for (const QString &line : m_headers->toPlainText().split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
		const int colon = line.indexOf(QLatin1Char(':'));
		if (colon > 0) {
			request.setRawHeader(line.left(colon).trimmed().toUtf8(), line.mid(colon + 1).trimmed().toUtf8());
		}
	}
	QByteArray body = m_body->toPlainText().toUtf8();
	if (kind() == GraphQl && !body.trimmed().startsWith('{')) {
		body = QJsonDocument(QJsonObject { { QStringLiteral("query"), QString::fromUtf8(body) } }).toJson(QJsonDocument::Compact);
	}
	const QString method = kind() == GraphQl ? QStringLiteral("POST") : m_method->currentText().trimmed().toUpper();
	m_status->setText(tr("Sending…"));
	m_answer->clear();
	m_timer.start();
	m_reply = m_network->sendCustomRequest(request, method.toLatin1(), body);
	QNetworkReply *reply = m_reply;
	connect(reply, &QNetworkReply::finished, this, [this, reply] {
		reply->deleteLater();
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		showAnswer(status, reply->readAll(), m_timer.elapsed(), status ? QString() : reply->errorString());
	});
}

void ApiView::sendGrpc()
{
	const QString tool = Env::findTool(QStringLiteral("grpcurl"));
	if (tool.isEmpty() || m_spec.server.isEmpty()) {
		m_status->setText(tool.isEmpty() ? tr("grpcurl is not installed.") : tr("Load the server's methods first."));
		return;
	}
	auto *call = new QProcess(this);
	m_status->setText(tr("Sending…"));
	m_answer->clear();
	m_timer.start();
	connect(call, &QProcess::finished, this, [this, call](int code) {
		call->deleteLater();
		const QByteArray out = call->readAllStandardOutput();
		showAnswer(code == 0 ? 200 : 0, out.isEmpty() ? call->readAllStandardError() : out, m_timer.elapsed(),
			code == 0 ? QString() : QString::fromUtf8(call->readAllStandardError()).trimmed());
	});
	call->start(tool, grpcBase() << QStringLiteral("-d") << QStringLiteral("@") << m_spec.server << m_url->text().trimmed());
	call->write(m_body->toPlainText().toUtf8());
	call->closeWriteChannel();
}

void ApiView::showAnswer(int status, const QByteArray &body, qint64 ms, const QString &error)
{
	const QString color = RYTE_THEME.theme().color(status >= 200 && status < 400 ? "success" : "error").name();
	const QString head = status ? (kind() == Grpc ? tr("OK") : QStringLiteral("HTTP %1").arg(status)) : tr("Failed");
	m_status->setText(QStringLiteral("<span style=\"color:%1\"><b>%2</b></span> · %3 ms · %4%5")
						  .arg(color, head.toHtmlEscaped())
						  .arg(ms)
						  .arg(QLocale().formattedDataSize(body.size()))
						  .arg(error.isEmpty() ? QString() : QStringLiteral(" · ") + error.toHtmlEscaped()));
	m_answer->setPlainText(QString::fromUtf8(pretty(body)));
}

void ApiView::toggleMock()
{
	if (m_mock) {
		m_mock->close();
		m_mock->deleteLater();
		m_mock = nullptr;
		m_mockButton->setText(tr("Start Mock Server"));
		m_mockButton->setIcon(RYTE_THEME.icon(QStringLiteral("play")));
		m_mockStatus->clear();
		kindChanged();
		return;
	}
	if (m_spec.operations.isEmpty() || kind() != OpenApi) {
		m_mockStatus->setText(tr("Load an OpenAPI file first."));
		return;
	}
	m_mock = new QTcpServer(this);
	if (!m_mock->listen(QHostAddress::LocalHost, quint16(m_port->value()))) {
		m_mockStatus->setText(tr("Could not listen on port %1: %2").arg(m_port->value()).arg(m_mock->errorString()));
		m_mock->deleteLater();
		m_mock = nullptr;
		return;
	}
	connect(m_mock, &QTcpServer::newConnection, this, &ApiView::serveMock);
	m_mockButton->setText(tr("Stop Mock Server"));
	m_mockButton->setIcon(RYTE_THEME.icon(QStringLiteral("stop")));
	m_mockStatus->setText(tr("Answering at %1").arg(QStringLiteral("http://127.0.0.1:%1").arg(m_port->value())));
}

void ApiView::serveMock()
{
	while (QTcpSocket *socket = m_mock ? m_mock->nextPendingConnection() : nullptr) {
		connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
		connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
			QByteArray buffer = socket->property("buffer").toByteArray() + socket->readAll();
			if(buffer.size()>2*1024*1024){socket->abort();return;}
			const int end = buffer.indexOf("\r\n\r\n");
			if (end < 0) {
				socket->setProperty("buffer", buffer);
				return;
			}
			int length = 0;
			for (const QByteArray &line : buffer.left(end).split('\n')) {
				if (line.toLower().startsWith("content-length:")) {
					length = line.mid(15).trimmed().toInt();
				}
			}
			if(length<0||length>2*1024*1024){socket->abort();return;}
			if (buffer.size() < end + 4 + length) {
				socket->setProperty("buffer", buffer);
				return;
			}
			const QList<QByteArray> request = buffer.left(buffer.indexOf("\r\n")).split(' ');
			const QString method = request.value(0).toUpper();
			const QString path = QString::fromUtf8(request.value(1));
			// The spec's server path ("/v1") is part of the URLs clients use.
			const QString base = QUrl(m_spec.server).path();
			const QString local = !base.isEmpty() && path.startsWith(base) ? path.mid(base.size()) : path;
			int status = 404;
			QByteArray body = "{\"error\":\"no operation matches this method and path\"}";
			if (method == QLatin1String("OPTIONS")) {
				status = 204;
				body.clear();
			}
			for (const ApiSpec::Operation &op : std::as_const(m_spec.operations)) {
				if (op.method == method && (ApiSpec::matchPath(op.path, local) || ApiSpec::matchPath(op.path, path))) {
					status = op.status;
					body = op.response;
					break;
				}
			}
			QByteArray answer = "HTTP/1.1 " + QByteArray::number(status) + (status < 300 ? " OK" : " Not Found") + "\r\n";
			answer += "Content-Type: application/json\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Allow-Headers: *\r\nAccess-Control-Allow-Methods: *\r\n";
			answer += "Content-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
			socket->write(answer);
			socket->disconnectFromHost();
			m_mockStatus->setText(tr("Answering at %1").arg(QStringLiteral("http://127.0.0.1:%1").arg(m_port->value())) + QStringLiteral(" · ") + method + QLatin1Char(' ') + path + QStringLiteral(" → ") + QString::number(status));
		});
	}
}

void ApiView::socketLog(const QString &line)
{
	m_answer->appendPlainText(QTime::currentTime().toString(QStringLiteral("HH:mm:ss.zzz  ")) + line);
}

void ApiView::connectSocket()
{
#ifdef RYTE_HAS_WEBSOCKETS
	if (m_socket) {
		m_socket->close();
		m_socket->deleteLater();
		m_socket = nullptr;
		kindChanged();
		return;
	}
	const QUrl url(m_source->text().trimmed());
	if (!url.isValid() || (url.scheme() != QLatin1String("ws") && url.scheme() != QLatin1String("wss"))) {
		m_status->setText(tr("Enter a ws:// or wss:// address."));
		return;
	}
	QNetworkRequest request(url);
	for (const QString &line : m_headers->toPlainText().split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
		const int colon = line.indexOf(QLatin1Char(':'));
		if (colon > 0) request.setRawHeader(line.left(colon).trimmed().toUtf8(), line.mid(colon + 1).trimmed().toUtf8());
	}
	m_socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
	QWebSocket *socket = m_socket;
	connect(socket, &QWebSocket::connected, this, [this] {
		m_status->setText(tr("Connected. Write a message in Body and press Send."));
		socketLog(tr("connected"));
	});
	connect(socket, &QWebSocket::disconnected, this, [this, socket] {
		socketLog(tr("closed (%1)").arg(int(socket->closeCode())));
		if (m_socket == socket) {
			m_socket->deleteLater();
			m_socket = nullptr;
			m_status->setText(tr("Disconnected."));
			kindChanged();
		}
	});
	connect(socket, &QWebSocket::textMessageReceived, this, [this](const QString &message) { socketLog(QStringLiteral("← ") + message); });
	connect(socket, &QWebSocket::binaryMessageReceived, this, [this](const QByteArray &data) {
		socketLog(QStringLiteral("← ") + tr("%n binary byte(s)", nullptr, int(data.size())) + QStringLiteral(": ") + QString::fromLatin1(data.left(64).toHex(' ')));
	});
	connect(socket, &QWebSocket::errorOccurred, this, [this, socket] { socketLog(tr("error: %1").arg(socket->errorString())); });
	m_answer->clear();
	m_status->setText(tr("Connecting…"));
	socket->open(request);
	kindChanged();
#endif
}
